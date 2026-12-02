#include "ForestCampInteraction.h"
#include "ForestCampCooler.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace ForestCampLakeReview
{
    struct FReviewState
    {
        FVector OriginalSeatEye = FVector::ZeroVector;
        float EntryFieldOfView = 0;
        TWeakObjectPtr<AForestCampCooler> Cooler;
        FTransform BodyHome = FTransform::Identity;
        FTransform LidHome = FTransform::Identity;
        FVector HingeHome = FVector::ZeroVector;
        int32 SignIndex = INDEX_NONE;
        double NextActionTime = 6.0;
    };
    TMap<TWeakObjectPtr<AForestCampInteractionDirector>, FReviewState> States;

    void Capture(const TCHAR* Name)
    {
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("ForestCamp");
        IFileManager::Get().MakeDirectory(*Directory, true);
        FScreenshotRequest::RequestScreenshot(Directory / Name, true, false);
    }

    void Finish(UFCSessionState* Session, const FString& FinalMap)
    {
        FString Json=FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"final_map\": \"%s\",\n  \"checks\": [\n"), Session->AutomationFailures==0?TEXT("true"):TEXT("false"), Session->AutomationFailures, *FinalMap);
        for(int32 Index=0; Index<Session->AutomationResults.Num(); ++Index)
        {
            Json += TEXT("    \"") + Session->AutomationResults[Index].Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")) + TEXT("\"") + (Index+1<Session->AutomationResults.Num()?TEXT(",\n"):TEXT("\n"));
        }
        Json += TEXT("  ],\n  \"screenshots\": [\n    \"Lake_01_Entry.png\",\n    \"Lake_02_Seated.png\",\n    \"Lake_03_Cooler_Open.png\",\n    \"Lake_04_Standing_Closed.png\"\n  ]\n}\n");
        const FString Directory=FPaths::ProjectSavedDir()/TEXT("ForestCamp");
        IFileManager::Get().MakeDirectory(*Directory,true);
        const FString File=Directory/TEXT("lake_interaction_review.json");
        FFileHelper::SaveStringToFile(Json,*File);
        UE_LOG(LogTemp,Display,TEXT("FC_LAKE_REVIEW_COMPLETE failures=%d file=%s"),Session->AutomationFailures,*File);
        FPlatformMisc::RequestExit(false);
    }
}

void AForestCampInteractionDirector::StartLakeReview()
{
    if(!PC || !Player || !GetGameInstance()) return;
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    LakeReviewStart=GetWorld()->GetTimeSeconds();
    for(auto It=ForestCampLakeReview::States.CreateIterator();It;++It)
    {
        if(!It.Key().IsValid()) It.RemoveCurrent();
    }
    if(Session->AutomationTravelStep==50)
    {
        LakeReviewStage=100;
        TestCheck(TEXT("Seated empty-hand hold returns from Lake to BaseCamp"),bBaseCamp && GetWorld()->GetMapName().Contains(TEXT("L_BaseCamp")));
        return;
    }

    LakeReviewStage=0;
    Session->AutomationFailures=0;
    Session->AutomationResults.Reset();
    TestCheck(TEXT("Lake review starts in the independent Lake level"),GetWorld()->GetMapName().Contains(TEXT("L_Lake")) && !bBaseCamp);
    if(!GetWorld()->GetMapName().Contains(TEXT("L_Lake"))) { LakeReviewStage=999; return; }
    auto& State=ForestCampLakeReview::States.FindOrAdd(this);
    State.OriginalSeatEye=SeatEye;
    if(auto* Camera=Player->FindComponentByClass<UCameraComponent>())State.EntryFieldOfView=Camera->FieldOfView;
    for(TActorIterator<AForestCampCooler> It(GetWorld()); It; ++It)
    {
        State.Cooler=*It;
        break;
    }
    auto* Cooler=State.Cooler.Get();
    TestCheck(TEXT("Separate cooler body and hinged lid meshes are assigned"),Cooler && Cooler->Body && Cooler->Body->GetStaticMesh() && Cooler->Lid && Cooler->Lid->GetStaticMesh() && Cooler->LidHinge);
    if(Cooler && Cooler->Body && Cooler->Lid && Cooler->LidHinge)
    {
        State.BodyHome=Cooler->Body->GetComponentTransform();
        State.LidHome=Cooler->Lid->GetComponentTransform();
        State.HingeHome=Cooler->LidHinge->GetComponentLocation();
        TestCheck(TEXT("Cooler begins with its lid closed"),FMath::IsNearlyZero(Cooler->GetOpenAmount(),.001f));
    }
    for(int32 Index=0;Index<TravelSigns.Num();++Index)
    {
        if(TravelSigns[Index].LevelName==FName(TEXT("L_BaseCamp")) && IsValid(TravelSigns[Index].SignActor)) {State.SignIndex=Index;break;}
    }
    TestCheck(TEXT("Lake has an assigned BaseCamp return sign"),State.SignIndex!=INDEX_NONE);
    UE_LOG(LogTemp,Display,TEXT("FC_LAKE_REVIEW_STARTED"));
}

void AForestCampInteractionDirector::TickLakeReview()
{
    if(!PC || !Player || !GetGameInstance()) return;
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    const double Elapsed=GetWorld()->GetTimeSeconds()-LakeReviewStart;
    if(LakeReviewStage==100 || LakeReviewStage==999)
    {
        if(Elapsed<1.0) return;
        LakeReviewStart=-1;
        ForestCampLakeReview::Finish(Session,GetWorld()->GetMapName());
        return;
    }
    auto& State=ForestCampLakeReview::States.FindOrAdd(this);
    if(Elapsed<State.NextActionTime) return;
    auto* Cooler=State.Cooler.Get();
    AActor* Sign=TravelSigns.IsValidIndex(State.SignIndex)?TravelSigns[State.SignIndex].SignActor.Get():nullptr;
    auto OpenBoth=[&](){for(int32 Hand=0;Hand<2;++Hand)SubmitHandSample(Hand,Hands[Hand].Sample.X,Hands[Hand].Sample.Y,Hands[Hand].Sample.Z,false,true);};
    auto Grip=[&](){SubmitHandSample(0,Hands[0].Sample.X,Hands[0].Sample.Y,Hands[0].Sample.Z,true,true);};
    auto PointAt=[&](AActor* Actor,bool Closed){FVector Center,Extent;Actor->GetActorBounds(false,Center,Extent);TestHandAtWorld(0,Center,Closed);};
    auto FullMeshInFrame=[&](UStaticMeshComponent* Mesh){
        int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);
        if(!Mesh||!Mesh->GetStaticMesh()||Width<=0||Height<=0)return false;
        FVector BoundsMin,BoundsMax;Mesh->GetLocalBounds(BoundsMin,BoundsMax);
        const FTransform Transform=Mesh->GetComponentTransform();
        // Project each component's oriented local box, not its larger world AABB.
        // This checks clipping; screenshots still establish visual occlusion/readability.
        for(int32 Corner=0;Corner<8;++Corner){
            const FVector Local((Corner&1)?BoundsMax.X:BoundsMin.X,(Corner&2)?BoundsMax.Y:BoundsMin.Y,(Corner&4)?BoundsMax.Z:BoundsMin.Z);
            FVector2D Screen;
            if(!Project(Transform.TransformPosition(Local),Screen)||Screen.X<0||Screen.X>Width||Screen.Y<0||Screen.Y>Height)return false;
        }
        return true;
    };
    auto FailAndFinish=[&](const FString& Why){TestCheck(Why,false);LakeReviewStart=-1;ForestCampLakeReview::Finish(Session,GetWorld()->GetMapName());};
    State.NextActionTime=Elapsed+.5;

    if(LakeReviewStage==0)
    {
        int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);
        FVector2D Screen;FVector Center,Extent;
        bool Projected=false,InRange=false;
        if(Sign)
        {
            Sign->GetActorBounds(false,Center,Extent);
            Projected=Project(Center,Screen) && Width>0 && Height>0 && Screen.X>=0 && Screen.X<=Width && Screen.Y>=0 && Screen.Y<=Height;
            InRange=PC->PlayerCameraManager && FVector::Dist(Center,PC->PlayerCameraManager->GetCameraLocation())<=2200.0;
        }
        TestCheck(TEXT("Return sign is inside the initial entry frame"),Projected);
        TestCheck(TEXT("Return sign is within the 22 m interaction range"),InRange);
        ForestCampLakeReview::Capture(TEXT("Lake_01_Entry.png"));
        State.NextActionTime=Elapsed+1.0;
    }
    else if(LakeReviewStage==1)
    {
        TestCheck(TEXT("Lake seating is enabled outside BaseCamp"),bEnableSeatOutsideBaseCamp);
        TestCheck(TEXT("Chair can be reached from the entry position"),FVector::DistSquaredXY(Player->GetActorLocation(),SeatEye)<=FMath::Square(SeatReach));
        if(!IsValid(SeatActor)||!Sign){FailAndFinish(TEXT("Lake chair and return sign must be assigned"));return;}
        TestCheck(TEXT("Lake entry requires a fresh open hand"),!bSeated&&IsHandAwaitingRelease(0));
        OpenBoth();PointAt(SeatActor,false);
    }
    else if(LakeReviewStage==2)
    {
        Grip();State.NextActionTime=FMath::Max(12.0,Elapsed+SeatHoldSeconds+.35);
    }
    else if(LakeReviewStage==3)
    {
        auto* Camera=Player->FindComponentByClass<UCameraComponent>();
        TestCheck(TEXT("Hand hold selects the Lake chair and anchors its seated eye"),bSeated && Camera && FVector::Dist(Camera->GetComponentLocation(),SeatEye)<5.0);
        TestCheck(TEXT("Sitting disables walking and capsule collision"),bSeated && Player->GetCharacterMovement()->MovementMode==MOVE_None && !Player->GetActorEnableCollision());
        if(!bSeated){FailAndFinish(TEXT("Lake chair hand selection completed"));return;}
        TestCheck(TEXT("Seated view requires the held hand to open again"),IsHandAwaitingRelease(0));
        const float ExpectedSeatFOV=FMath::Clamp(SeatFieldOfView,60.f,110.f);
        TestCheck(TEXT("Lake seated camera uses its configured field of view"),Camera&&FMath::IsNearlyEqual(Camera->FieldOfView,ExpectedSeatFOV,.05f)&&FMath::IsNearlyEqual(PC->PlayerCameraManager->GetFOVAngle(),ExpectedSeatFOV,.05f));
        const FRotator Turned=SeatFacing+FRotator(5.0f,15.0f,0.0f);
        PC->SetControlRotation(Turned);AnchorSeatedCamera();
        TestCheck(TEXT("Seated view permits turning while its eye anchor stays fixed"),PC->GetControlRotation().Equals(Turned,.01) && Camera && FVector::Dist(Camera->GetComponentLocation(),SeatEye)<5.0);
        PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();OpenBoth();
        int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);FVector Center,Extent;FVector2D Screen;
        Sign->GetActorBounds(false,Center,Extent);PC->PlayerCameraManager->UpdateCamera(0);
        PC->SetControlRotation((Center-SeatEye).Rotation());AnchorSeatedCamera();
        TestCheck(TEXT("Seated look toward the entrance reveals the return sign"),Project(Center,Screen)&&Screen.X>=0&&Screen.X<=Width&&Screen.Y>=0&&Screen.Y<=Height&&FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),SeatEye)<5);
        PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();
        if(Cooler&&Cooler->Body){
            const FVector CoolerCenter=Cooler->Body->Bounds.Origin;
            TestCheck(TEXT("Cooler is visible in front-left of the default seated view"),Project(CoolerCenter,Screen)&&Screen.X>=0&&Screen.X<Width*.5&&Screen.Y>=0&&Screen.Y<=Height);
        }
        TestCheck(TEXT("All eight cooler body bounds corners fit the default seated frame"),Cooler&&FullMeshInFrame(Cooler->Body));
        TestCheck(TEXT("All eight closed lid bounds corners fit the default seated frame"),Cooler&&Cooler->GetOpenAmount()<.001f&&FullMeshInFrame(Cooler->Lid));
        ForestCampLakeReview::Capture(TEXT("Lake_02_Seated.png"));
        State.NextActionTime=Elapsed+1.0;
    }
    else if(LakeReviewStage==4)
    {
        if(Cooler && Cooler->Body && Cooler->Lid && Cooler->LidHinge)
        {
            Cooler->SetOpenAmount(1.0f);
            TestCheck(TEXT("Opening the cooler keeps its body fixed"),Cooler->Body->GetComponentTransform().Equals(State.BodyHome,.01));
            TestCheck(TEXT("Cooler lid rotates around a stationary rear hinge"),Cooler->LidHinge->GetComponentLocation().Equals(State.HingeHome,.01) && Cooler->Lid->GetComponentQuat().AngularDistance(State.LidHome.GetRotation())>FMath::DegreesToRadians(45.0));
            TestCheck(TEXT("Cooler reaches its configured full-open angle"),FMath::IsNearlyEqual(Cooler->GetOpenAmount(),1.0f,.001f));
            SeatEye=Cooler->GetActorLocation()+FVector(65.0,80.0,105.0);
            const FVector Target=Cooler->GetActorLocation()+FVector(0.0,0.0,20.0);
            PC->SetControlRotation((Target-SeatEye).Rotation());AnchorSeatedCamera();
        }
        State.NextActionTime=FMath::Max(18.0,Elapsed+2.0);
    }
    else if(LakeReviewStage==5)
    {
        ForestCampLakeReview::Capture(TEXT("Lake_03_Cooler_Open.png"));
        State.NextActionTime=Elapsed+1.0;
    }
    else if(LakeReviewStage==6)
    {
        if(Cooler && Cooler->Body && Cooler->Lid && Cooler->LidHinge)
        {
            Cooler->SetOpenAmount(0.0f);
            TestCheck(TEXT("Closing restores the exact lid transform"),Cooler->Lid->GetComponentTransform().Equals(State.LidHome,.01) && FMath::IsNearlyZero(Cooler->GetOpenAmount(),.001f));
            TestCheck(TEXT("Body and hinge remain fixed after an open-close cycle"),Cooler->Body->GetComponentTransform().Equals(State.BodyHome,.01) && Cooler->LidHinge->GetComponentLocation().Equals(State.HingeHome,.01));
        }
        SeatEye=State.OriginalSeatEye;PC->SetControlRotation(SeatFacing);
        if(bSeated){AnchorSeatedCamera();ToggleSeat();}
        TestCheck(TEXT("Standing restores walking and collision in Lake"),!bSeated && Player->GetActorEnableCollision() && Player->GetCharacterMovement()->MovementMode==MOVE_Walking);
        State.NextActionTime=Elapsed+1.0;
    }
    else if(LakeReviewStage==7)
    {
        auto* Camera=Player->FindComponentByClass<UCameraComponent>();
        TestCheck(TEXT("Standing restores the original entry field of view"),!bSeated&&State.EntryFieldOfView>0&&Camera&&FMath::IsNearlyEqual(Camera->FieldOfView,State.EntryFieldOfView,.05f)&&FMath::IsNearlyEqual(PC->PlayerCameraManager->GetFOVAngle(),State.EntryFieldOfView,.05f));
        ForestCampLakeReview::Capture(TEXT("Lake_04_Standing_Closed.png"));
    }
    else if(LakeReviewStage==8)
    {
        OpenBoth();PointAt(Sign,false);
    }
    else if(LakeReviewStage==9)
    {
        Grip();State.NextActionTime=Elapsed+SignHoldSeconds+.35;
    }
    else if(LakeReviewStage==10)
    {
        TestCheck(TEXT("Standing hand hold cannot execute the Lake return sign"),!bSeated&&!bTravelling&&TravelProgress==0);
        OpenBoth();PointAt(SeatActor,false);
    }
    else if(LakeReviewStage==11)
    {
        Grip();State.NextActionTime=Elapsed+SeatHoldSeconds+.35;
    }
    else if(LakeReviewStage==12)
    {
        TestCheck(TEXT("A second chair hold returns to the seated Lake view"),bSeated&&IsHandAwaitingRelease(0));
        if(!bSeated){FailAndFinish(TEXT("Lake reseating completed"));return;}
        PointAt(Sign,true);State.NextActionTime=Elapsed+SignHoldSeconds+.35;
    }
    else if(LakeReviewStage==13)
    {
        TestCheck(TEXT("Seating fist cannot immediately activate the return sign"),!bTravelling&&IsHandAwaitingRelease(0)&&TravelProgress==0);
        OpenBoth();
    }
    else if(LakeReviewStage==14)
    {
        PointAt(Sign,false);
    }
    else if(LakeReviewStage==15)
    {
        TestCheck(TEXT("Fresh open empty hand targets the BaseCamp return sign"),bSeated&&!IsHandAwaitingRelease(0)&&Hands[0].HeldItem==INDEX_NONE&&FindSign(0)==State.SignIndex);
        Session->AutomationTravelStep=50;Grip();State.NextActionTime=Elapsed+SignHoldSeconds+3.0;
    }
    else if(LakeReviewStage==16)
    {
        FailAndFinish(TEXT("Seated return sign completed a real level transition before timeout"));return;
    }
    ++LakeReviewStage;
}
