#include "ForestCampInteraction.h"
#include "ForestCampCooler.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "OSCManager.h"
#include "OSCServer.h"

namespace
{
void MakeLakeActorMovable(AActor* Actor, bool DisableCollision=false)
{
    if(!IsValid(Actor))return;
    TArray<USceneComponent*> Components;Actor->GetComponents(Components);
    for(USceneComponent* Component:Components){
        Component->SetMobility(EComponentMobility::Movable);
        if(DisableCollision)if(auto* Primitive=Cast<UPrimitiveComponent>(Component)){
            Primitive->SetSimulatePhysics(false);Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }
}
float SafeSeconds(float Value){return FMath::Max(.05f,FMath::IsFinite(Value)?Value:.05f);}
FString LakeStateHint(ELakeFishingState State)
{
    switch(State){
    case ELakeFishingState::FishingWait:return TEXT("Waiting for a bite. Move the rod gently, or choose the return sign.");
    case ELakeFishingState::BiteAlert:return TEXT("Bite! Lift the rod and hold it briefly.");
    case ELakeFishingState::CaughtDecision:return TEXT("Caught! Original pose: release. Horizontal pose: prepare storage.");
    case ELakeFishingState::StorageReady:return TEXT("Storage ready. Open your hand, then grab the fish.");
    case ELakeFishingState::HoldingFish:return TEXT("Move the fish over the cooler. Release or hold as configured.");
    case ELakeFishingState::Releasing:return TEXT("Releasing fish...");
    case ELakeFishingState::Storing:return TEXT("Storing fish...");
    default:return TEXT("Hold grab on the chair to fish, or on the Base sign to return to camp.");
    }
}
}

void AForestCampInteractionDirector::InitializeLakeFishing()
{
    if(!bEnableLakeFishing||bBaseCamp||bLakeInitialized)return;
    bLakeInitialized=true;
    if(IsValid(RodActor)){
        RodHomeTransform=RodActor->GetActorTransform();
        TArray<AActor*> Rig;RodActor->GetAttachedActors(Rig,true,true);Rig.Insert(RodActor,0);
        for(AActor* Actor:Rig){
            MakeLakeActorMovable(Actor);
            const FString Name=Actor->GetActorNameOrLabel();
            bool HideAtRestReplacement=Name==TEXT("SM_FishingLine_Hanging_Rest");
            for(AActor* Parent=Actor;Parent;Parent=Parent->GetAttachParentActor()){
                if(Parent->GetActorNameOrLabel()==TEXT("IA_Fishing_TerminalRig")){HideAtRestReplacement=true;break;}
                if(Parent==RodActor)break;
            }
            if(HideAtRestReplacement){LakeRestRigActors.Add(Actor);LakeRestRigHidden.Add(Actor->IsHidden());}
            if(Name==TEXT("SM_FishingLine_Hanging_Rest"))
                if(auto* MeshActor=Cast<AStaticMeshActor>(Actor))
                    if(auto* Material=MeshActor->GetStaticMeshComponent()->GetMaterial(0))LakeFishingLineVisual->SetMaterial(0,Material);
        }
    }
    if(IsValid(BobberActor)){MakeLakeActorMovable(BobberActor,true);BobberHomeTransform=BobberActor->GetActorTransform();FishingWaterPoint=BobberActor->GetActorLocation();}
    if(IsValid(CaughtFishActor)){MakeLakeActorMovable(CaughtFishActor,true);CaughtFishHomeTransform=CaughtFishActor->GetActorTransform();}
    CleanupLakeFishing();
}

bool AForestCampInteractionDirector::UpdateOSCListener()
{
    if(!bUseOSC&&!bUseGyroOSC&&!bReceiveConstellationsOSC){if(OSCServer)OSCServer->Stop();return true;}
    if(!OSCServer){
        OSCServer=UOSCManager::CreateOSCServer(OSCListenAddress,OSCPort,false,false,TEXT("ForestCampHands"),this);
        if(OSCServer)OSCServer->OnOscMessageReceivedNative.AddUObject(this,&AForestCampInteractionDirector::OnOSC);
    }
    if(OSCServer&&!OSCServer->IsActive())OSCServer->Listen();
    return OSCServer&&OSCServer->IsActive();
}

void AForestCampInteractionDirector::EnableGyroOSCInput(bool Enabled)
{
    if(bReady&&bEnableLakeFishing&&!bBaseCamp)StopLakeFishing();
    bUseGyroOSC=Enabled;
    if(!UpdateOSCListener())bUseGyroOSC=false;
    RodState.bTracked=false;bLakeInputReady=false;RodState.LastSampleTime=-1;
    ResetLakeStableProgress();
    if(auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>()){
        Session->bGyroModeInitialized=true;Session->bGyroInputEnabled=bUseGyroOSC;
    }
    if(bReady)Say(Enabled?(bUseGyroOSC?TEXT("Gyro OSC enabled. Send pitch, roll, yaw, tracked. Home: zero."):TEXT("Gyro OSC could not listen.")):TEXT("Mouse rod input enabled. Arrows / Z X: rod. Home: zero."),5);
}

void AForestCampInteractionDirector::SubmitRodSample(float Pitch,float Roll,float Yaw,bool Tracked)
{
    if(!bEnableLakeFishing||bBaseCamp)return;
    const FVector Raw(Pitch,Roll,Yaw);
    bool Valid=Tracked&&!Raw.ContainsNaN()&&FMath::Abs(Pitch)<=10000&&FMath::Abs(Roll)<=10000&&FMath::Abs(Yaw)<=10000;
    const auto& Config=RodInputConfig;
    Valid=Valid&&!Config.AxisSign.ContainsNaN()&&!Config.AxisOffsetDegrees.ContainsNaN()&&!Config.Gain.ContainsNaN()
        &&!Config.MinimumDegrees.ContainsNaN()&&!Config.MaximumDegrees.ContainsNaN();
    FVector Calibrated=FVector::ZeroVector;
    for(int32 Axis=0;Axis<3&&Valid;++Axis){
        Valid=Config.MinimumDegrees[Axis]<=Config.MaximumDegrees[Axis];
        const double Value=FMath::FindDeltaAngleDegrees(Config.AxisOffsetDegrees[Axis]+RodZeroDegrees[Axis],Raw[Axis])*Config.AxisSign[Axis]*Config.Gain[Axis];
        Valid=Valid&&FMath::IsFinite(Value);
        if(Valid)Calibrated[Axis]=FMath::Clamp(Value,Config.MinimumDegrees[Axis],Config.MaximumDegrees[Axis]);
    }
    RodState.bTracked=Valid;RodState.LastSampleTime=GetWorld()->GetTimeSeconds();
    if(!Valid){bLakeInputReady=false;bLakeCatchArmed=false;ResetLakeStableProgress();return;}
    RodState.RawDegrees=Raw;RodState.CalibratedDegrees=Calibrated;
}

void AForestCampInteractionDirector::ZeroRodInput()
{
    if(!bEnableLakeFishing||bBaseCamp||!RodState.bTracked)return;
    RodZeroDegrees=RodState.RawDegrees-RodInputConfig.AxisOffsetDegrees;
    RodState.CalibratedDegrees=FVector::ZeroVector;RodState.SmoothedDegrees=FVector::ZeroVector;
    RodState.AngularSpeedDegreesPerSecond=0;ResetLakeStableProgress();
    LakeCooldownRemaining=SafeSeconds(PostActionCooldownSeconds);
    Say(TEXT("Rod zero saved. Sensor zero is separate from the authored rod pose."));
}

void AForestCampInteractionDirector::UpdateLakeFishingMouse(float Dt)
{
    if(!bEnableLakeFishing||bBaseCamp||!PC)return;
    if(!bUseGyroOSC){
        const float Step=FMath::Max(1.f,RodInputConfig.MouseDegreesPerSecond)*FMath::Max(0.f,Dt);
        MouseRodDegrees.X+=(PC->IsInputKeyDown(EKeys::Up)?Step:0)-(PC->IsInputKeyDown(EKeys::Down)?Step:0);
        MouseRodDegrees.Y+=(PC->IsInputKeyDown(EKeys::Right)?Step:0)-(PC->IsInputKeyDown(EKeys::Left)?Step:0);
        MouseRodDegrees.Z+=(PC->IsInputKeyDown(EKeys::X)?Step:0)-(PC->IsInputKeyDown(EKeys::Z)?Step:0);
        for(int32 Axis=0;Axis<3;++Axis)MouseRodDegrees[Axis]=FMath::Clamp(MouseRodDegrees[Axis],-180.,180.);
        SubmitRodSample(MouseRodDegrees.X,MouseRodDegrees.Y,MouseRodDegrees.Z,true);
    }
    if(PC->WasInputKeyJustPressed(EKeys::Home))ZeroRodInput();
}

void AForestCampInteractionDirector::UpdateRodInput(float Dt)
{
    const double Now=GetWorld()->GetTimeSeconds();
    bLakeInputReady=RodState.bTracked&&RodState.LastSampleTime>=0&&Now-RodState.LastSampleTime<=SafeSeconds(RodInputConfig.TrackingTimeout);
    if(!bLakeInputReady){
        RodState.bTracked=false;RodState.AngularSpeedDegreesPerSecond=0;bLakeCatchArmed=false;ResetLakeStableProgress();return;
    }
    const FVector Previous=RodState.SmoothedDegrees;
    RodState.SmoothedDegrees=RodInputConfig.SmoothingSpeed>0?
        FMath::VInterpTo(Previous,RodState.CalibratedDegrees,Dt,RodInputConfig.SmoothingSpeed):RodState.CalibratedDegrees;
    RodState.AngularSpeedDegreesPerSecond=Dt>SMALL_NUMBER?(RodState.SmoothedDegrees-Previous).GetAbsMax()/Dt:0;
    if(IsValid(RodActor)&&bSeated&&LakeFishingState!=ELakeFishingState::EntryView){
        const FRotator Home=RodHomeTransform.Rotator();
        const FVector& Degrees=RodState.SmoothedDegrees;
        RodActor->SetActorRotation(FRotator(Home.Pitch+Degrees.X,Home.Yaw+Degrees.Z,Home.Roll+Degrees.Y),ETeleportType::TeleportPhysics);
    }
}

void AForestCampInteractionDirector::ResetLakeStableProgress()
{
    LakeCatchTimer=0;LakeReleaseTimer=0;LakeStorageTimer=0;LakeStoreTimer=0;
    LakeActionProgress=0;LakeStoreProgress=0;
}

void AForestCampInteractionDirector::SetLakeFishingState(ELakeFishingState State)
{
    const ELakeFishingState PreviousState=LakeFishingState;
    LakeFishingState=State;LakeStateSeconds=0;ResetLakeStableProgress();LakeHint=LakeStateHint(State);
    if(State==ELakeFishingState::FishingWait){LakeWaitTimer=0;LakeBiteProgress=0;}
    if(State==ELakeFishingState::BiteAlert){
        LakeBiteProgress=1;
        bLakeCatchArmed=bLakeInputReady&&RodState.CalibratedDegrees.X<CatchLiftDegrees-2
            &&RodState.SmoothedDegrees.X<CatchLiftDegrees-2;
    }
    if(State==ELakeFishingState::StorageReady){HeldFishHand=INDEX_NONE;ResetHandActionGate();}
    // Complete the opening before the committed fish-in / lid-close presentation.
    if(State==ELakeFishingState::Storing&&IsValid(CoolerActor))CoolerActor->SetOpenAmount(1);
    if(PreviousState!=State){
        switch(State){
        case ELakeFishingState::FishingWait:
            if(PreviousState==ELakeFishingState::EntryView)PlayCue(CastSound);
            else if(PreviousState==ELakeFishingState::BiteAlert)PlayCue(FishEscapeSound);
            break;
        case ELakeFishingState::BiteAlert:PlayCue(BiteSound);break;
        case ELakeFishingState::CaughtDecision:PlayCue(CatchSound);break;
        case ELakeFishingState::Releasing:PlayCue(ReleaseSound);break;
        case ELakeFishingState::HoldingFish:PlayCue(CoolerOpenSound);break;
        case ELakeFishingState::StorageReady:if(PreviousState==ELakeFishingState::HoldingFish)PlayCue(CoolerCloseSound);break;
        default:break;
        }
        OnLakeFishingStateChanged(PreviousState,State);
        if(State==ELakeFishingState::BiteAlert)OnLakeBite();
    }
}

void AForestCampInteractionDirector::BeginLakeFishing()
{
    if(!bEnableLakeFishing||bBaseCamp)return;
    InitializeLakeFishing();CleanupLakeFishing();
    SetLakeFishingState(ELakeFishingState::FishingWait);
    LakeCooldownRemaining=0;
    for(int32 Hand=0;Hand<2;++Hand)LakePreviousGrip[Hand]=Hands[Hand].bGrip;
    for(const auto& Actor:LakeRestRigActors)if(Actor.IsValid())Actor->SetActorHiddenInGame(true);
    if(IsValid(BobberActor))BobberActor->SetActorHiddenInGame(false);
}

void AForestCampInteractionDirector::CleanupLakeFishing()
{
    if(!bEnableLakeFishing||bBaseCamp||!bLakeInitialized)return;
    if(IsValid(RodActor))RodActor->SetActorTransform(RodHomeTransform,false,nullptr,ETeleportType::TeleportPhysics);
    if(IsValid(BobberActor)){BobberActor->SetActorTransform(BobberHomeTransform);BobberActor->SetActorHiddenInGame(true);}
    if(IsValid(CaughtFishActor)){CaughtFishActor->SetActorTransform(CaughtFishHomeTransform);CaughtFishActor->SetActorHiddenInGame(true);}
    if(IsValid(CoolerActor))CoolerActor->SetOpenAmount(0);
    LakeFishingLineVisual->SetVisibility(false);
    for(int32 I=0;I<LakeRestRigActors.Num();++I)if(LakeRestRigActors[I].IsValid())LakeRestRigActors[I]->SetActorHiddenInGame(LakeRestRigHidden[I]);
    HeldFishHand=INDEX_NONE;LakeCooldownRemaining=0;LakeStopHand=INDEX_NONE;LakeStopTimer=0;LakeStopProgress=0;
    SetLakeFishingState(ELakeFishingState::EntryView);
    for(int32 Hand=0;Hand<2;++Hand)LakePreviousGrip[Hand]=Hands[Hand].bGrip;
}

void AForestCampInteractionDirector::StopLakeFishing()
{
    if(!bEnableLakeFishing||bBaseCamp)return;
    CleanupLakeFishing();
    if(bSeated)PlayCue(StandSound);
    if(bSeated&&Player&&PC){
        if(auto* Camera=Player->FindComponentByClass<UCameraComponent>())Camera->SetFieldOfView(StandingFieldOfView);
        FVector Position=StandPoint;FHitResult Hit;FCollisionQueryParams Query;Query.AddIgnoredActor(Player);
        if(GetWorld()->LineTraceSingleByChannel(Hit,Position+FVector(0,0,1000),Position-FVector(0,0,1000),ECC_Visibility,Query))
            Position.Z=Hit.ImpactPoint.Z+Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+8;
        Player->SetActorLocation(Position,false,nullptr,ETeleportType::TeleportPhysics);
        Player->SetActorEnableCollision(true);Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        PC->SetControlRotation(LakeEntryFacing);Player->SetActorRotation(FRotator(0,LakeEntryFacing.Yaw,0));
        if(PC->PlayerCameraManager)PC->PlayerCameraManager->UpdateCamera(0);
    }
    bSeated=false;ResetHandActionGate();
    Say(TEXT("Lake entry. Open your hand, then hold grab on the chair or the Base return sign."));
}

bool AForestCampInteractionDirector::IsHandInLakeRect(int32 Hand,const FVector4& Rect)const
{
    if(!Hands.IsValidIndex(Hand)||!Hands[Hand].bTracked)return false;
    const FVector& Sample=Hands[Hand].Sample;
    return Sample.X>=Rect.X&&Sample.X<=Rect.Z&&Sample.Y>=Rect.Y&&Sample.Y<=Rect.W;
}

bool AForestCampInteractionDirector::ProjectLakeBounds(const FVector& Center,const FVector& Extent,FVector4& OutRect)const
{
    return ProjectScreenBounds(Center,Extent,LakeSelectionPadding,OutRect);
}

bool AForestCampInteractionDirector::GetLakeCoolerScreenRect(FVector4& OutRect)const
{
    if(!IsValid(CoolerActor)||!CoolerActor->Body)return false;
    return ProjectLakeBounds(CoolerActor->Body->Bounds.Origin,CoolerActor->Body->Bounds.BoxExtent,OutRect);
}

bool AForestCampInteractionDirector::IsHandOverLakeActor(int32 Hand,AActor* Actor)const
{
    if(!IsValid(Actor)||Actor->IsHidden())return false;
    FVector Center,Extent;Actor->GetActorBounds(false,Center,Extent);
    FVector4 Rect;return ProjectLakeBounds(Center,Extent,Rect)&&IsHandInLakeRect(Hand,Rect);
}

void AForestCampInteractionDirector::UpdateLakeVisuals(float Dt)
{
    if(!bLakeInitialized)return;
    const bool Fishing=bSeated&&(LakeFishingState==ELakeFishingState::FishingWait||LakeFishingState==ELakeFishingState::BiteAlert);
    if(IsValid(BobberActor)){
        BobberActor->SetActorHiddenInGame(!Fishing);
        if(Fishing){
            FVector Offset=FishingWaterPoint-RodHomeTransform.GetLocation();Offset.Z=0;
            Offset=FRotator(0,RodState.SmoothedDegrees.Z,0).RotateVector(Offset);
            const FRotator Home=RodHomeTransform.Rotator();
            FVector Position=RodHomeTransform.GetLocation()+Offset-Home.Vector()*RodState.SmoothedDegrees.X*.8;
            Position+=FRotationMatrix(Home).GetUnitAxis(EAxis::Y)*RodState.SmoothedDegrees.Y*.4;
            const float Time=GetWorld()->GetTimeSeconds();
            Position.Z=FishingWaterPoint.Z+(LakeFishingState==ELakeFishingState::BiteAlert?FMath::Sin(Time*12)*4-2:FMath::Sin(Time*2)*.8);
            BobberActor->SetActorLocation(Position);
        }
    }
    LakeFishingLineVisual->SetVisibility(Fishing&&IsValid(BobberActor)&&IsValid(RodActor));
    if(Fishing&&IsValid(BobberActor)&&IsValid(RodActor)){
        const FVector Start=RodActor->GetActorTransform().TransformPosition(RodTipLocalOffset);
        const FVector End=BobberActor->GetActorLocation(),Direction=End-Start;
        LakeFishingLineVisual->SetWorldLocation((Start+End)*.5);
        LakeFishingLineVisual->SetWorldRotation(FQuat::FindBetweenNormals(FVector::UpVector,Direction.GetSafeNormal()));
        LakeFishingLineVisual->SetWorldScale3D(FVector(.0016,.0016,FMath::Max(1.,Direction.Size())/100.));
    }
    const bool ShowFish=LakeFishingState==ELakeFishingState::CaughtDecision||LakeFishingState==ELakeFishingState::StorageReady
        ||LakeFishingState==ELakeFishingState::HoldingFish||LakeFishingState==ELakeFishingState::Releasing||LakeFishingState==ELakeFishingState::Storing;
    if(IsValid(CaughtFishActor)){
        CaughtFishActor->SetActorHiddenInGame(!ShowFish);
        if(ShowFish&&PC&&PC->PlayerCameraManager){
            FVector Position=CaughtFishActor->GetActorLocation();
            if(LakeFishingState==ELakeFishingState::CaughtDecision||LakeFishingState==ELakeFishingState::StorageReady){
                int32 Width=1,Height=1;PC->GetViewportSize(Width,Height);FVector Origin,Direction;
                if(PC->DeprojectScreenPositionToWorld(FishDisplayScreenPosition.X*Width,FishDisplayScreenPosition.Y*Height,Origin,Direction))
                    Position=PC->PlayerCameraManager->GetCameraLocation()+Direction*FMath::Max(30.f,FishDisplayDepth);
            }else if(LakeFishingState==ELakeFishingState::HoldingFish&&Hands.IsValidIndex(HeldFishHand))Position=Hands[HeldFishHand].WorldPosition;
            else if(LakeFishingState==ELakeFishingState::Releasing)Position=FMath::Lerp(LakeFishActionStart,FishingWaterPoint,FMath::Clamp(LakeStateSeconds/SafeSeconds(ReleaseDurationSeconds),0.f,1.f));
            else if(LakeFishingState==ELakeFishingState::Storing&&IsValid(CoolerActor))
                Position=FMath::Lerp(LakeFishActionStart,CoolerActor->GetActorLocation()+FVector(0,0,12),FMath::Clamp(LakeStateSeconds/(SafeSeconds(StoreDurationSeconds)*.55f),0.f,1.f));
            CaughtFishActor->SetActorLocation(Position);
            CaughtFishActor->SetActorRotation(FRotator(0,PC->GetControlRotation().Yaw+90,0));
        }
    }
    if(IsValid(CoolerActor)){
        if(LakeFishingState==ELakeFishingState::Storing){
            const float StorePhase=FMath::Clamp(LakeStateSeconds/SafeSeconds(StoreDurationSeconds),0.f,1.f);
            CoolerActor->SetOpenAmount(1-FMath::Clamp((StorePhase-.55f)/.45f,0.f,1.f));
        }else{
            const float Target=LakeFishingState==ELakeFishingState::HoldingFish?1.f:0.f;
            CoolerActor->SetOpenAmount(FMath::FInterpConstantTo(CoolerActor->GetOpenAmount(),Target,Dt,2.5f));
        }
    }
}

void AForestCampInteractionDirector::UpdateLakeFishing(float Dt)
{
    if(!bEnableLakeFishing||bBaseCamp||!bLakeInitialized)return;
    UpdateRodInput(Dt);
    bLakePostureConfigValid=FMath::IsFinite(ReleasePitchDegrees)&&FMath::IsFinite(StoragePitchDegrees)
        &&FMath::IsFinite(ReleaseToleranceDegrees)&&FMath::IsFinite(StorageToleranceDegrees)
        &&ReleaseToleranceDegrees>0&&StorageToleranceDegrees>0
        &&FMath::Abs(ReleasePitchDegrees-StoragePitchDegrees)>ReleaseToleranceDegrees+StorageToleranceDegrees;
    LakeHint=LakeStateHint(LakeFishingState);
    if(!bSeated){UpdateLakeVisuals(Dt);return;}
    LakeCooldownRemaining=FMath::Max(0.f,LakeCooldownRemaining-Dt);

    // The stop target remains available even with a lost gyro or a fish in either hand.
    int32 StopCandidate=INDEX_NONE;
    for(int32 Hand=0;Hand<2;++Hand)if(!IsHandAwaitingRelease(Hand)&&Hands[Hand].bGrip&&IsHandInLakeRect(Hand,LakeStopScreenRect)){StopCandidate=Hand;break;}
    if(StopCandidate!=LakeStopHand){LakeStopTimer=0;LakeStopHand=StopCandidate;}
    if(StopCandidate==INDEX_NONE)LakeStopTimer=0;else LakeStopTimer+=Dt;
    LakeStopProgress=FMath::Clamp(LakeStopTimer/SafeSeconds(StopHoldSeconds),0.f,1.f);
    if(LakeStopProgress>=1){PlayCue(SelectConfirmSound);StopLakeFishing();return;}

    // A deliberate empty-hand return selection takes priority over a new bite or catch.
    // Evaluate the live target before UpdateTravel so the first hold frame is protected too.
    if(IsLakeReturnHoldActive()){
        ResetLakeStableProgress();
        LakeHint=TEXT("Returning to BaseCamp. Keep holding grab on the sign.");
        UpdateLakeVisuals(Dt);
        for(int32 Hand=0;Hand<2;++Hand)LakePreviousGrip[Hand]=Hands[Hand].bGrip;
        return;
    }

    const bool Stable=bLakeInputReady&&LakeCooldownRemaining<=0
        &&RodState.AngularSpeedDegreesPerSecond<=FMath::Max(0.f,PostureMaxAngularSpeed);
    const bool LevelRoll=FMath::Abs(RodState.SmoothedDegrees.Y)<=FMath::Max(.1f,PostureRollToleranceDegrees);
    if(!bLakeInputReady)ResetLakeStableProgress();
    switch(LakeFishingState){
    case ELakeFishingState::FishingWait:
        if(bLakeInputReady&&LakeCooldownRemaining<=0){
            LakeWaitTimer+=Dt;LakeStateSeconds+=Dt;LakeBiteProgress=FMath::Clamp(LakeWaitTimer/SafeSeconds(BiteWaitSeconds),0.f,1.f);
            if(LakeWaitTimer>=SafeSeconds(BiteWaitSeconds))SetLakeFishingState(ELakeFishingState::BiteAlert);
        }
        break;
    case ELakeFishingState::BiteAlert:
        if(bLakeInputReady){
            LakeStateSeconds+=Dt;
            // A lagging display angle is not a fresh lowered sensor pose after reconnect.
            if(RodState.CalibratedDegrees.X<CatchLiftDegrees-2&&RodState.SmoothedDegrees.X<CatchLiftDegrees-2)bLakeCatchArmed=true;
            LakeCatchTimer=bLakeCatchArmed&&Stable&&RodState.SmoothedDegrees.X>=CatchLiftDegrees?LakeCatchTimer+Dt:0;
            if(!bLakeCatchArmed)LakeHint=TEXT("Lower the rod, then lift it again for this bite.");
            LakeActionProgress=FMath::Clamp(LakeCatchTimer/SafeSeconds(CatchHoldSeconds),0.f,1.f);
            LakeBiteProgress=FMath::Clamp(1-LakeStateSeconds/SafeSeconds(BiteWindowSeconds),0.f,1.f);
            if(LakeCatchTimer>=SafeSeconds(CatchHoldSeconds))SetLakeFishingState(ELakeFishingState::CaughtDecision);
            else if(LakeStateSeconds>=SafeSeconds(BiteWindowSeconds)){
                SetLakeFishingState(ELakeFishingState::FishingWait);LakeCooldownRemaining=SafeSeconds(PostActionCooldownSeconds);
                LakeHint=TEXT("The bite passed. Waiting for another fish.");
            }
        }
        break;
    case ELakeFishingState::CaughtDecision:
        if(!bLakePostureConfigValid){ResetLakeStableProgress();LakeHint=TEXT("Posture ranges overlap. Separate release and storage ranges in Lake Rules.");break;}
        if(Stable&&LevelRoll){
            const bool Release=FMath::Abs(RodState.SmoothedDegrees.X-ReleasePitchDegrees)<=ReleaseToleranceDegrees;
            const bool Store=FMath::Abs(RodState.SmoothedDegrees.X-StoragePitchDegrees)<=StorageToleranceDegrees;
            LakeReleaseTimer=Release?LakeReleaseTimer+Dt:0;LakeStorageTimer=Store?LakeStorageTimer+Dt:0;
            LakeActionProgress=FMath::Clamp(FMath::Max(LakeReleaseTimer,LakeStorageTimer)/SafeSeconds(PostureHoldSeconds),0.f,1.f);
            if(LakeReleaseTimer>=SafeSeconds(PostureHoldSeconds)){
                LakeFishActionStart=IsValid(CaughtFishActor)?CaughtFishActor->GetActorLocation():FishingWaterPoint;
                SetLakeFishingState(ELakeFishingState::Releasing);
            }else if(LakeStorageTimer>=SafeSeconds(PostureHoldSeconds))SetLakeFishingState(ELakeFishingState::StorageReady);
        }else ResetLakeStableProgress();
        break;
    case ELakeFishingState::Releasing:
        LakeStateSeconds+=Dt;
        if(LakeStateSeconds>=SafeSeconds(ReleaseDurationSeconds)){
            ++ReleasedFishCount;SetLakeFishingState(ELakeFishingState::FishingWait);
            LakeCooldownRemaining=SafeSeconds(PostActionCooldownSeconds);
        }
        break;
    case ELakeFishingState::StorageReady:
        if(bLakeInputReady)for(int32 Hand=0;Hand<2;++Hand){
            if(Hands[Hand].bTracked&&Hands[Hand].bGrip&&!LakePreviousGrip[Hand]&&!IsHandAwaitingRelease(Hand)&&IsHandOverLakeActor(Hand,CaughtFishActor)){
                HeldFishHand=Hand;SetLakeFishingState(ELakeFishingState::HoldingFish);break;
            }
        }
        break;
    case ELakeFishingState::HoldingFish:
        if(!Hands.IsValidIndex(HeldFishHand)||!Hands[HeldFishHand].bTracked){SetLakeFishingState(ELakeFishingState::StorageReady);break;}
        {
            const int32 Hand=HeldFishHand;
            const bool Released=LakePreviousGrip[Hand]&&!Hands[Hand].bGrip;
            FVector4 CoolerRect;
            const bool OverCooler=GetLakeCoolerScreenRect(CoolerRect)&&IsHandInLakeRect(Hand,CoolerRect);
            const bool CanStore=bLakeInputReady&&!IsHandAwaitingRelease(Hand)&&OverCooler;
            const bool ReleaseGesture=StoreGesture!=ELakeStoreGesture::HoldOverCooler;
            const bool HoldGesture=StoreGesture!=ELakeStoreGesture::ReleaseOverCooler;
            LakeStoreTimer=CanStore&&Hands[Hand].bGrip&&HoldGesture?LakeStoreTimer+Dt:0;
            LakeStoreProgress=FMath::Clamp(LakeStoreTimer/SafeSeconds(StoreHoldSeconds),0.f,1.f);
            if((CanStore&&Released&&ReleaseGesture)||LakeStoreProgress>=1){
                LakeFishActionStart=IsValid(CaughtFishActor)?CaughtFishActor->GetActorLocation():FishingWaterPoint;
                HeldFishHand=INDEX_NONE;SetLakeFishingState(ELakeFishingState::Storing);ResetHandActionGate();
            }else if(Released)SetLakeFishingState(ELakeFishingState::StorageReady);
        }
        break;
    case ELakeFishingState::Storing:
        {
            // The fish lands at ~45% of the store motion; the lid closes from 55%.
            const float StoreSeconds=SafeSeconds(StoreDurationSeconds),Before=LakeStateSeconds/StoreSeconds;
            LakeStateSeconds+=Dt;
            const float After=LakeStateSeconds/StoreSeconds;
            if(Before<.45f&&After>=.45f)PlayCue(FishStoreSound);
            if(Before<.6f&&After>=.6f)PlayCue(CoolerCloseSound);
        }
        if(LakeStateSeconds>=SafeSeconds(StoreDurationSeconds)){++StoredFishCount;StopLakeFishing();return;}
        break;
    default:break;
    }
    if(!bLakeInputReady&&LakeFishingState!=ELakeFishingState::Storing&&LakeFishingState!=ELakeFishingState::Releasing)
        LakeHint=TEXT("Rod tracking paused. Reconnect or use F3 for mouse rod input. Stop remains available.");
    UpdateLakeVisuals(Dt);
    for(int32 Hand=0;Hand<2;++Hand)LakePreviousGrip[Hand]=Hands[Hand].bGrip;
}

