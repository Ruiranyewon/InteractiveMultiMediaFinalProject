#include "ForestCampInteraction.h"
#include "ForestCampConstellations.h"
#include "ForestCampVisitorStars.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BillboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OSCManager.h"
#include "OSCServer.h"
#include "OSCStream.h"
#include "Particles/ParticleSystemComponent.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleEmitter.h"
#include "Particles/ParticleLODLevel.h"
#include "Particles/ParticleModuleRequired.h"
#include "UObject/ConstructorHelpers.h"
#include "DrawDebugHelpers.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

AForestCampInteractionDirector::AForestCampInteractionDirector()
{
    PrimaryActorTick.bCanEverTick=true;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    FireParticles=CreateDefaultSubobject<UParticleSystemComponent>(TEXT("InteractiveFire"));
    FireParticles->SetupAttachment(RootComponent);FireParticles->bAutoActivate=false;
    FireLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("InteractiveFireLight"));
    FireLight->SetupAttachment(RootComponent);FireLight->SetMobility(EComponentMobility::Movable);
    FireLight->SetCastShadows(false);FireLight->SetIntensityUnits(ELightUnits::Lumens);FireLight->SetAttenuationRadius(500);
    FireLight->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    LakeFishingLineVisual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LakeFishingLine"));
    LakeFishingLineVisual->SetupAttachment(RootComponent);LakeFishingLineVisual->SetStaticMesh(Cylinder.Object);
    LakeFishingLineVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);LakeFishingLineVisual->SetCastShadow(false);
    LakeFishingLineVisual->SetMobility(EComponentMobility::Movable);LakeFishingLineVisual->SetVisibility(false);
    for(int32 H=0;H<2;++H){
        auto* M=CreateDefaultSubobject<UStaticMeshComponent>(H==0?TEXT("LeftHand"):TEXT("RightHand"));
        M->SetupAttachment(RootComponent);M->SetStaticMesh(Sphere.Object);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCastShadow(false);M->SetWorldScale3D(FVector(.045));HandMarkers.Add(M);
    }
    Hands.SetNum(2);Hands[0].Sample=FVector(.38,.65,.30);Hands[1].Sample=FVector(.62,.65,.30);
    FireColor=FLinearColor(1,.20,.025);FireColorName=TEXT("Warm orange");
    SetDefaultAudioAssets();
}

void AForestCampInteractionDirector::BeginPlay()
{
    Super::BeginPlay();
    // Editor icons (trigger sprites etc.) are editor-only and absent in -game, but some were saved
    // with "hidden in game" off, so they showed up as white shapes during Play-In-Editor.
    for(TActorIterator<AActor> It(GetWorld());It;++It){
        TArray<UBillboardComponent*> Sprites;It->GetComponents(Sprites);
        for(UBillboardComponent* Sprite:Sprites)if(Sprite)Sprite->SetHiddenInGame(true);
    }
    // Explicit map bindings also work in packaged builds; labels are an editor fallback.
    if(!IsValid(SeatActor)){
        const FString SeatLabel=bBaseCamp?TEXT("IA_Chair_01_Connected"):TEXT("IA_Lake_Chair_01_Connected");
        for(TActorIterator<AActor> It(GetWorld());It;++It)
            if(It->GetActorNameOrLabel()==SeatLabel){SeatActor=*It;break;}
    }
    for(auto& Item:Items)if(IsValid(Item.SourceActor)){
        Item.Home=Item.SourceActor->GetActorTransform();FVector C,E;Item.SourceActor->GetActorBounds(false,C,E);
        Item.CenterOffset=C-Item.SourceActor->GetActorLocation();
        auto* M=Item.SourceActor->GetStaticMeshComponent();M->SetMobility(EComponentMobility::Movable);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);Item.Holder=INDEX_NONE;
    }
    for(int32 H=0;H<HandMarkers.Num();++H)if(HandMaterial){
        auto* MID=UMaterialInstanceDynamic::Create(HandMaterial,this);
        MID->SetVectorParameterValue(TEXT("Tint"),H==0?FLinearColor(.04,.8,1):FLinearColor(1,.18,.5));
        HandMarkers[H]->SetMaterial(0,MID);
    }
    if(bBaseCamp){
        if(auto* S=GetGameInstance()->GetSubsystem<UFCSessionState>()){Fuel=S->Fuel;FireColor=S->FireColor;FireColorName=S->ColorName;}
        FireParticles->SetWorldLocation(FirePosition);FireParticles->SetTemplate(FireTemplate);
        if(FireTintMaterial&&FireTemplate){
            FireMID=UMaterialInstanceDynamic::Create(FireTintMaterial,this);
            for(int32 I=0;I<FireTemplate->Emitters.Num();++I){
                auto* Emitter=FireTemplate->Emitters[I].Get();
                if(!Emitter||Emitter->LODLevels.IsEmpty()||!Emitter->LODLevels[0]||!Emitter->LODLevels[0]->RequiredModule)continue;
                auto* Material=Emitter->LODLevels[0]->RequiredModule->Material.Get();
                const FString Name=Material?Material->GetName():TEXT("None");
                UE_LOG(LogTemp,Display,TEXT("FC_FIRE_EMITTER %d material=%s"),I,*Name);
                if(Name.Contains(TEXT("Fire")))FireParticles->SetMaterial(I,FireMID);
            }
        }
        CurrentFireScale=InitialFireScale+FireScalePerLog*FMath::Clamp(Fuel,0,MaximumFuel);
        FireParticles->SetWorldScale3D(FVector(CurrentFireScale));
        FireParticles->ActivateSystem();FireLight->SetWorldLocation(FirePosition+FVector(0,0,70));FireLight->SetVisibility(true);
        for(AActor* A:OldFireLights)if(A){A->SetActorHiddenInGame(true);TArray<ULightComponent*> C;A->GetComponents(C);for(auto* L:C)L->SetVisibility(false);}
    }
    InitializeLakeFishing();
    // Every level's Director configures the shared feed, so stars arriving anywhere are kept for Hill.
    ConfigureVisitorStarFeed();
    bool StartOSC=bUseOSC,StartGyroOSC=bUseGyroOSC;
    if(auto* S=GetGameInstance()->GetSubsystem<UFCSessionState>()){
        if(S->bInputModeInitialized)StartOSC=S->bOSCInputEnabled;
        if(S->bGyroModeInitialized)StartGyroOSC=S->bGyroInputEnabled;
    }
    bUseOSC=false;bUseGyroOSC=false;EnableOSCInput(StartOSC);EnableGyroOSCInput(StartGyroOSC);
    InitializeAudio();
    Say(TEXT("Aim a hand at the chair and hold grab to sit. Open your hand after each view change."),8);
}

void AForestCampInteractionDirector::InitializePlayer()
{
    PC=UGameplayStatics::GetPlayerController(this,0);Player=Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    if(!PC||!Player)return;
    PC->ClientSetHUD(AFCInteractionHUD::StaticClass());PC->bShowMouseCursor=false;
    Player->GetCharacterMovement()->MaxWalkSpeed=300;
    PC->ResetIgnoreLookInput();PC->SetIgnoreLookInput(true);bLookEnabled=false;
    // A newly focused game window can have a queued mouse delta from cursor capture.
    // Start each visit facing the actual spawn point before hand control takes over.
    PC->RotationInput=FRotator::ZeroRotator;
    if(AActor* Start=PC->StartSpot.Get()){
        const FRotator Facing=Start->GetActorRotation();
        PC->SetControlRotation(Facing);Player->SetActorRotation(FRotator(0,Facing.Yaw,0));
        if(PC->PlayerCameraManager)PC->PlayerCameraManager->UpdateCamera(0);
    }
    for(int32 H=0;H<2;++H){Hands[H].WorldPosition=PositionForSample(Hands[H].Sample);Hands[H].LastSampleTime=GetWorld()->GetTimeSeconds();}
    bReady=true;
    if(bEnableHillExperience&&!bBaseCamp)InitializeHillExperience();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampVisualReview"))&&bBaseCamp){ToggleSeat();Fuel=3;FireColor=FLinearColor(.02,1,.55);FireColorName=TEXT("Teal");ReviewStart=GetWorld()->GetTimeSeconds();}
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampSelfTest")))StartSelfTest();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampLakeReview")))StartLakeReview();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampLakeFishingTest")))StartLakeFishingTest();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampReturnTest")))StartReturnTest();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampHillTest")))StartHillTest();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampVisitorStarTest")))StartVisitorStarTest();
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestCampFireResetTest"))&&bBaseCamp)StartFireResetTest();
}

void AForestCampInteractionDirector::Tick(float Dt)
{
    Super::Tick(Dt);if(!bReady)InitializePlayer();if(!PC||!Player||bTravelling)return;
    if(SelfTestStage<0&&LakeReviewStart<0&&!bLakeFishingTestRunning&&!bReturnTestRunning&&!bHillTestRunning&&!bHillLayoutReviewRunning&&!bVisitorStarTestRunning){UpdateMouse();UpdateLakeFishingMouse(Dt);}
    if(bSeated)AnchorSeatedCamera();
    UpdateHands(Dt);UpdateFire(Dt);UpdateAudio();UpdateSeatSelection(Dt);UpdateLakeFishing(Dt);UpdateHillExperience(Dt);UpdateTravel(Dt);
    TickHillSkyReview(Dt);
    TickHillLayoutReview(Dt);
    if(bTravelling)return;
    const double Now=GetWorld()->GetTimeSeconds();
    for(int32 I=0;I<Items.Num();++I)if(Items[I].ReturnAt>0&&Now>=Items[I].ReturnAt)ReturnItem(I);
    if(Now>StatusUntil)Status.Empty();
    if(SelfTestStage>=0)TickSelfTest();
    if(LakeReviewStart>=0)TickLakeReview();
    if(bLakeFishingTestRunning)TickLakeFishingTest();
    if(bReturnTestRunning)TickReturnTest(Dt);
    if(bHillTestRunning)TickHillTest(Dt);
    if(bVisitorStarTestRunning)TickVisitorStarTest(Dt);
    if(bFireResetTestRunning)TickFireResetTest();
    if(ReviewStart>=0){
        const double Elapsed=Now-ReviewStart;
        if(ReviewStage==0&&Elapsed>6){FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ForestCamp/Review_Teal_Fuel3.png"),true,false);ReviewStage=1;}
        else if(ReviewStage==1&&Elapsed>8){Fuel=0;FireColor=FLinearColor(1,.20,.025);FireColorName=TEXT("Warm orange");ReviewStage=2;}
        else if(ReviewStage==2&&Elapsed>13){FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ForestCamp/Review_Orange_Fuel0.png"),true,false);ReviewStage=3;}
        else if(ReviewStage==3&&Elapsed>15)FPlatformMisc::RequestExit(false);
    }
}

void AForestCampInteractionDirector::UpdateMouse()
{
    const bool Look=!(bEnableHillExperience&&!bBaseCamp)&&PC->IsInputKeyDown(EKeys::RightMouseButton);
    if(Look!=bLookEnabled){PC->ResetIgnoreLookInput();PC->SetIgnoreLookInput(!Look);bLookEnabled=Look;}
    if(PC->WasInputKeyJustPressed(EKeys::Tab))ActiveHand=1-ActiveHand;
    if(PC->WasInputKeyJustPressed(EKeys::E)){
        if(bEnableHillExperience&&!bBaseCamp)ReturnHillToEntry();
        else if(bSeated)ToggleSeat();
        else Say(TEXT("Aim a hand at the chair, then hold grab to sit."));
    }
    if(PC->WasInputKeyJustPressed(EKeys::R))ResetCamp();
    if(PC->WasInputKeyJustPressed(EKeys::F2))EnableOSCInput(!bUseOSC);
    if(PC->WasInputKeyJustPressed(EKeys::F3)&&bEnableLakeFishing)EnableGyroOSCInput(!bUseGyroOSC);
    if(bUseOSC)return;
    if(PC->WasInputKeyJustPressed(EKeys::G))GripLatch[ActiveHand]=!GripLatch[ActiveHand];
    float DX=0,DY=0;PC->GetInputMouseDelta(DX,DY);
    FVector Sample=Hands[ActiveHand].Sample;
    if(!Look){Sample.X=FMath::Clamp(Sample.X+DX*MouseSensitivity,.02, .98);Sample.Y=FMath::Clamp(Sample.Y-DY*MouseSensitivity,.02,.98);}
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))Sample.Z+=.035;
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))Sample.Z-=.035;
    for(int32 H=0;H<2;++H){
        const FVector V=H==ActiveHand?Sample:Hands[H].Sample;
        SubmitHandSample(H,V.X,V.Y,FMath::Clamp(V.Z,0.,1.),GripLatch[H]||(H==ActiveHand&&PC->IsInputKeyDown(EKeys::LeftMouseButton)),true);
    }
}

void AForestCampInteractionDirector::SubmitHandSample(int32 Hand,float X,float Y,float Depth,bool Closed,bool Tracked)
{
    SetHandSample(Hand,X,Y,Depth,Closed,Tracked,true);
}

void AForestCampInteractionDirector::SetHandSample(int32 Hand,float X,float Y,float Depth,bool Closed,bool Tracked,bool GripWasSampled)
{
    if(Hand<0||Hand>=2||!Hands.IsValidIndex(Hand)||!FMath::IsFinite(X)||!FMath::IsFinite(Y)||!FMath::IsFinite(Depth))return;
    auto& H=Hands[Hand];H.Sample=FVector(FMath::Clamp(X,0.f,1.f),FMath::Clamp(Y,0.f,1.f),FMath::Clamp(Depth,0.f,1.f));
    H.bGrip=Closed;H.bTracked=Tracked;H.LastSampleTime=GetWorld()->GetTimeSeconds();
    // Only an explicit, tracked OPEN sample unlocks an action after a transition.
    if(Tracked&&GripWasSampled&&!Closed)HandNeedsRelease[Hand]=false;
    if(!Tracked){ReleaseHand(Hand,true);H.bGrip=false;PreviousGrip[Hand]=false;HandNeedsRelease[Hand]=true;}
}

bool AForestCampInteractionDirector::IsHandAwaitingRelease(int32 Hand)const
{
    return Hand<0||Hand>=2||!Hands.IsValidIndex(Hand)||HandNeedsRelease[Hand];
}

void AForestCampInteractionDirector::ResetHandActionGate()
{
    for(int32 H=0;H<2;++H){ReleaseHand(H,true);HandNeedsRelease[H]=true;PreviousGrip[H]=Hands[H].bGrip;}
    PendingSign=INDEX_NONE;PendingSignHand=INDEX_NONE;SignTimer=0;TravelProgress=0;
    PendingSeatHand=INDEX_NONE;SeatTimer=0;SeatProgress=0;bHoverSeat=false;
    HoverItem=INDEX_NONE;HoverLabel.Empty();
    ResetHillSelection();
}

float AForestCampInteractionDirector::ReachForHand(int32 Hand)const{return Hands.IsValidIndex(Hand)?FMath::Lerp(MinimumReach,MaximumReach,(float)Hands[Hand].Sample.Z):0;}
FVector AForestCampInteractionDirector::PositionForSample(const FVector& S)const
{
    return PositionOnCursorRay(S,FMath::Lerp(MinimumReach,MaximumReach,(float)S.Z));
}
FVector AForestCampInteractionDirector::PositionOnCursorRay(const FVector& S,float Distance)const
{
    if(!PC||!PC->PlayerCameraManager)return FVector::ZeroVector;
    int32 W=1280,H=720;PC->GetViewportSize(W,H);W=FMath::Max(W,1);H=FMath::Max(H,1);
    FVector O,D;if(PC->DeprojectScreenPositionToWorld(S.X*W,S.Y*H,O,D))return PC->PlayerCameraManager->GetCameraLocation()+D*Distance;
    return PC->PlayerCameraManager->GetCameraLocation()+PC->PlayerCameraManager->GetCameraRotation().Vector()*Distance;
}
bool AForestCampInteractionDirector::Project(const FVector& W,FVector2D& Screen)const{return PC&&PC->ProjectWorldLocationToScreen(W,Screen);}

bool AForestCampInteractionDirector::ProjectScreenBounds(const FVector& Center,const FVector& Extent,float Padding,FVector4& OutRect)const
{
    if(!PC)return false;int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);if(Width<1||Height<1)return false;
    FVector2D Minimum(1e10,1e10),Maximum(-1e10,-1e10);int32 Valid=0;
    for(int32 Corner=0;Corner<8;++Corner){
        FVector2D Screen;
        if(Project(Center+Extent*FVector((Corner&1)?1:-1,(Corner&2)?1:-1,(Corner&4)?1:-1),Screen)){
            Minimum.X=FMath::Min(Minimum.X,Screen.X);Minimum.Y=FMath::Min(Minimum.Y,Screen.Y);
            Maximum.X=FMath::Max(Maximum.X,Screen.X);Maximum.Y=FMath::Max(Maximum.Y,Screen.Y);++Valid;
        }
    }
    if(Valid<4)return false;
    Padding=FMath::Clamp(Padding,0.f,.1f);
    OutRect=FVector4(FMath::Clamp(Minimum.X/Width-Padding,0.,1.),FMath::Clamp(Minimum.Y/Height-Padding,0.,1.),
                    FMath::Clamp(Maximum.X/Width+Padding,0.,1.),FMath::Clamp(Maximum.Y/Height+Padding,0.,1.));
    return OutRect.Z-OutRect.X>.002&&OutRect.W-OutRect.Y>.002;
}

// Pickups are chosen by what the cursor covers on screen, not by 3D hand depth.
int32 AForestCampInteractionDirector::FindNearbyItem(int32 H)const
{
    if(!PC||!Hands.IsValidIndex(H)||!Hands[H].bTracked)return INDEX_NONE;
    int32 W=1,VH=1;PC->GetViewportSize(W,VH);W=FMath::Max(W,1);VH=FMath::Max(VH,1);
    const FVector2D Cursor(Hands[H].Sample.X*W,Hands[H].Sample.Y*VH);
    // Small powder jars still get a finger-sized target, matching the sign selection.
    const float MinimumHitRadius=FMath::Max(34.f,W*.022f);
    const FVector Camera=PC->PlayerCameraManager?PC->PlayerCameraManager->GetCameraLocation():FVector::ZeroVector;
    int32 Best=INDEX_NONE;bool BestInside=false;float BestScreen=TNumericLimits<float>::Max(),BestCamera=TNumericLimits<float>::Max();
    for(int32 I=0;I<Items.Num();++I){const auto& Item=Items[I];
        if(!IsValid(Item.SourceActor)||Item.SourceActor->IsHidden()||Item.Holder!=INDEX_NONE||Item.ReturnAt>0)continue;
        FVector C,E;Item.SourceActor->GetActorBounds(false,C,E);FVector2D S;
        if(!Project(C,S))continue;
        FVector4 Rect;
        const bool Inside=ProjectScreenBounds(C,E,ItemSelectionPadding,Rect)&&Hands[H].Sample.X>=Rect.X&&Hands[H].Sample.X<=Rect.Z&&Hands[H].Sample.Y>=Rect.Y&&Hands[H].Sample.Y<=Rect.W;
        const float ScreenDistance=FVector2D::Distance(S,Cursor);
        if(!Inside&&ScreenDistance>=MinimumHitRadius)continue;
        // Prefer a cursor inside the item's outline, then the closest projected center, then the nearer item.
        const float CameraDistance=FVector::Dist(Camera,C);
        const bool Better=Inside!=BestInside?Inside:(!FMath::IsNearlyEqual(ScreenDistance,BestScreen,1.f)?ScreenDistance<BestScreen:CameraDistance<BestCamera);
        if(Best==INDEX_NONE||Better){Best=I;BestInside=Inside;BestScreen=ScreenDistance;BestCamera=CameraDistance;}
    }
    return Best;
}

bool AForestCampInteractionDirector::IsHandOverFire(int32 H)const
{
    if(!Hands.IsValidIndex(H))return false;
    FVector4 Rect;
    if(!ProjectScreenBounds(FirePosition+FireDropCenterOffset,FVector(FireDropRadius,FireDropRadius,FireDropHalfHeight),0,Rect))return false;
    const FVector& S=Hands[H].Sample;
    return S.X>=Rect.X&&S.X<=Rect.Z&&S.Y>=Rect.Y&&S.Y<=Rect.W;
}

void AForestCampInteractionDirector::UpdateHands(float Dt)
{
    const double Now=GetWorld()->GetTimeSeconds();
    for(int32 H=0;H<2;++H){auto& Hand=Hands[H];
        if(bUseOSC&&Now-Hand.LastSampleTime>TrackingTimeout){Hand.bTracked=false;Hand.bGrip=false;ReleaseHand(H,true);HandNeedsRelease[H]=true;}
        // A held item keeps its grab distance and follows the cursor ray, so depth noise cannot push it around.
        const FVector Target=Items.IsValidIndex(Hand.HeldItem)?PositionOnCursorRay(Hand.Sample,Hand.HeldDistance):PositionForSample(Hand.Sample);
        Hand.WorldPosition=FMath::VInterpTo(Hand.WorldPosition,Target,Dt,HandSmoothing);
        HandMarkers[H]->SetWorldLocation(Hand.WorldPosition);HandMarkers[H]->SetVisibility(false); // the HUD draws the hand cursor in screen space
        HandMarkers[H]->SetWorldScale3D(FVector(Hand.bGrip?.06:.04));
        // Screen-space signs take priority over a pickup near the lagging 3D hand.
        if(Hand.bTracked&&Hand.bGrip&&!PreviousGrip[H]&&!HandNeedsRelease[H]&&bSeated&&bBaseCamp&&FindSign(H)==INDEX_NONE)GrabItem(H,FindNearbyItem(H));
        if(!Hand.bGrip&&PreviousGrip[H])ReleaseHand(H);
        if(Items.IsValidIndex(Hand.HeldItem)&&Items[Hand.HeldItem].SourceActor)Items[Hand.HeldItem].SourceActor->SetActorLocation(Hand.WorldPosition-Items[Hand.HeldItem].CenterOffset);
        PreviousGrip[H]=Hand.bGrip;
    }
    HoverItem=bSeated&&bBaseCamp&&Hands[ActiveHand].bTracked&&FindSign(ActiveHand)==INDEX_NONE?FindNearbyItem(ActiveHand):INDEX_NONE;
    HoverLabel=Items.IsValidIndex(HoverItem)?Items[HoverItem].DisplayName:TEXT("");
    if(bShowInteractionDebug&&Items.IsValidIndex(HoverItem)){FVector C,E;Items[HoverItem].SourceActor->GetActorBounds(false,C,E);DrawDebugBox(GetWorld(),C,E+FVector(3),FColor::Cyan,false,0,0,1);}
    if(bShowInteractionDebug&&bSeated&&bBaseCamp&&(Hands[0].HeldItem!=INDEX_NONE||Hands[1].HeldItem!=INDEX_NONE))DrawDebugBox(GetWorld(),FirePosition+FireDropCenterOffset,FVector(FireDropRadius,FireDropRadius,FireDropHalfHeight),FColor(255,190,65),false,0,0,1);
}

bool AForestCampInteractionDirector::IsHandOverSeat(int32 H)const
{
    if(!PC||!Player||!IsValid(SeatActor)||!Hands.IsValidIndex(H))return false;
    if(FVector::DistSquaredXY(Player->GetActorLocation(),SeatEye)>FMath::Square(SeatReach))return false;
    FVector C,E;SeatActor->GetActorBounds(false,C,E);FVector2D Center;
    if(!Project(C,Center))return false;
    int32 W=1,VH=1;PC->GetViewportSize(W,VH);
    FVector2D HalfSize(36,36);
    for(int32 Corner=0;Corner<8;++Corner){
        const FVector P=C+E*FVector((Corner&1)?1:-1,(Corner&2)?1:-1,(Corner&4)?1:-1);
        FVector2D Screen;if(Project(P,Screen)){
            HalfSize.X=FMath::Max(HalfSize.X,FMath::Abs(Screen.X-Center.X));
            HalfSize.Y=FMath::Max(HalfSize.Y,FMath::Abs(Screen.Y-Center.Y));
        }
    }
    HalfSize.X=FMath::Min(HalfSize.X+8,W*.15);HalfSize.Y=FMath::Min(HalfSize.Y+8,VH*.22);
    const FVector2D Cursor(Hands[H].Sample.X*W,Hands[H].Sample.Y*VH);
    return FMath::Abs(Cursor.X-Center.X)<=HalfSize.X&&FMath::Abs(Cursor.Y-Center.Y)<=HalfSize.Y;
}

void AForestCampInteractionDirector::UpdateSeatSelection(float Dt)
{
    bHoverSeat=false;
    if((bEnableHillExperience&&!bBaseCamp)||bSeated||bTravelling||(!bBaseCamp&&!bEnableSeatOutsideBaseCamp)){
        SeatProgress=0;SeatTimer=0;PendingSeatHand=INDEX_NONE;return;
    }
    int32 Candidate=INDEX_NONE;bool Closed=false;
    for(int32 H=0;H<2;++H)if(Hands[H].bTracked&&Hands[H].HeldItem==INDEX_NONE&&IsHandOverSeat(H)){
        Candidate=H;Closed=Hands[H].bGrip&&!HandNeedsRelease[H];if(Closed)break;
    }
    if(Candidate!=INDEX_NONE){
        bHoverSeat=true;
        HoverLabel=HandNeedsRelease[Candidate]?TEXT("CHAIR | open your hand first"):TEXT("CHAIR | hold grab to sit");
        if(bShowInteractionDebug){FVector C,E;SeatActor->GetActorBounds(false,C,E);DrawDebugBox(GetWorld(),C,E+FVector(3),FColor::Cyan,false,0,0,1.5f);}
    }
    if(Candidate!=PendingSeatHand||!Closed){SeatTimer=0;PendingSeatHand=Candidate;}
    if(Candidate!=INDEX_NONE&&Closed)SeatTimer+=Dt;
    SeatProgress=FMath::Clamp(SeatTimer/FMath::Max(.2f,SeatHoldSeconds),0.f,1.f);
    if(SeatProgress>=1){PlayCue(SelectConfirmSound);ToggleSeat();}
}

bool AForestCampInteractionDirector::GrabItem(int32 H,int32 I)
{
    if(!bSeated||!bBaseCamp||bTravelling||IsHandAwaitingRelease(H)||!Items.IsValidIndex(I)||Hands[H].HeldItem!=INDEX_NONE)return false;
    auto& Item=Items[I];if(!IsValid(Item.SourceActor)||Item.Holder!=INDEX_NONE||Item.ReturnAt>0)return false;
    Item.Holder=H;Hands[H].HeldItem=I;
    // Pick the item up where it is: the hand jumps to it and keeps that camera distance while held.
    const FVector ItemCenter=Item.SourceActor->GetActorLocation()+Item.CenterOffset;
    Hands[H].WorldPosition=ItemCenter;
    Hands[H].HeldDistance=PC&&PC->PlayerCameraManager?FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),ItemCenter):FMath::Lerp(MinimumReach,MaximumReach,(float)Hands[H].Sample.Z);
    PlayCue(Item.Kind==EFCItemKind::Firewood?FirewoodPickSound:PowderPickSound);
    Say(Item.DisplayName+TEXT(" grabbed. Move over the campfire and release."));return true;
}

void AForestCampInteractionDirector::ReleaseHand(int32 H,bool Cancel)
{
    if(!Hands.IsValidIndex(H))return;int32 I=Hands[H].HeldItem;if(!Items.IsValidIndex(I))return;
    Hands[H].HeldItem=INDEX_NONE;Items[I].Holder=INDEX_NONE;
    // Dropping is judged on screen as well: release with the cursor over the fire.
    if(!Cancel&&bSeated&&bBaseCamp&&!bTravelling&&IsHandOverFire(H))Consume(I);
    else {ReturnItem(I);Say(Cancel?TEXT("Tracking interrupted: object returned safely."):TEXT("Outside fire: object returned to its table."));}
}

void AForestCampInteractionDirector::Consume(int32 I)
{
    auto& Item=Items[I];
    if(Item.Kind==EFCItemKind::Firewood){PlayCue(FirewoodDropSound);PlayCueDelayed(FireWhooshSound,.15f);Fuel=FMath::Min(Fuel+1,MaximumFuel);StartFireEffectTimer(true);Say(FString::Printf(TEXT("Firewood added | fuel %d / %d"),Fuel,MaximumFuel));}
    else {
        PlayCue(Item.Kind==EFCItemKind::TealPowder?TealPowderSound:Item.Kind==EFCItemKind::RosePowder?RosePowderSound:VioletPowderSound);
        if(Item.Kind==EFCItemKind::TealPowder){FireColor=FLinearColor(.02,1,.55);FireColorName=TEXT("Teal");}
        if(Item.Kind==EFCItemKind::RosePowder){FireColor=FLinearColor(1,.035,.2);FireColorName=TEXT("Rose");}
        if(Item.Kind==EFCItemKind::VioletPowder){FireColor=FLinearColor(.38,.035,1);FireColorName=TEXT("Violet");}
        StartFireEffectTimer(false);
        Say(FireColorName+TEXT(" powder added | flame color changed"));
    }
    if(Item.SourceActor)Item.SourceActor->SetActorHiddenInGame(true);
    Item.ReturnAt=GetWorld()->GetTimeSeconds()+.8;SaveFireState();
}
void AForestCampInteractionDirector::ReturnItem(int32 I)
{
    if(!Items.IsValidIndex(I))return;auto& Item=Items[I];if(Item.SourceActor){Item.SourceActor->SetActorTransform(Item.Home);Item.SourceActor->SetActorHiddenInGame(false);}Item.ReturnAt=0;Item.Holder=INDEX_NONE;
}
void AForestCampInteractionDirector::SaveFireState(){if(bBaseCamp)if(auto* S=GetGameInstance()->GetSubsystem<UFCSessionState>()){S->Fuel=Fuel;S->FireColor=FireColor;S->ColorName=FireColorName;}}
namespace { const FLinearColor DefaultFireColor(1.f,.20f,.025f); }
void AForestCampInteractionDirector::StartFireEffectTimer(bool bFuel)
{
    auto* S=GetGameInstance()?GetGameInstance()->GetSubsystem<UFCSessionState>():nullptr;if(!S)return;
    const double Hold=FMath::IsFinite(FireEffectHoldSeconds)?FMath::Clamp(FireEffectHoldSeconds,1.f,3600.f):40.0;
    // Each new log / powder restarts its own 40 s; a running fade is cancelled from the current look.
    if(bFuel){S->FireFuelExpiresAt=FPlatformTime::Seconds()+Hold;bFireFuelFading=false;}
    else {S->FireColorExpiresAt=FPlatformTime::Seconds()+Hold;bFireColorFading=false;}
}
void AForestCampInteractionDirector::ClearFireEffectTimers()
{
    if(auto* S=GetGameInstance()?GetGameInstance()->GetSubsystem<UFCSessionState>():nullptr){S->FireFuelExpiresAt=0;S->FireColorExpiresAt=0;}
    bFireFuelFading=false;bFireColorFading=false;FireFuelSecondsLeft=0;FireColorSecondsLeft=0;
}
void AForestCampInteractionDirector::UpdateFire(float Dt)
{
    if(!bBaseCamp)return;
    auto* S=GetGameInstance()?GetGameInstance()->GetSubsystem<UFCSessionState>():nullptr;
    const double Now=FPlatformTime::Seconds();
    const float Fade=FMath::IsFinite(FireResetFadeSeconds)?FMath::Clamp(FireResetFadeSeconds,0.f,60.f):6.f;
    auto FadeAlpha=[&](double Start){return Fade<=0?1.f:FMath::SmoothStep(0.f,1.f,FMath::Clamp(float((Now-Start)/Fade),0.f,1.f));};
    // Time is up: fuel returns to zero now, while the flame shrinks gradually over FireResetFadeSeconds.
    if(S&&S->FireFuelExpiresAt>0&&Now>=S->FireFuelExpiresAt){
        S->FireFuelExpiresAt=0;
        if(Fuel>0){Fuel=0;bFireFuelFading=true;FireFuelFadeStart=Now;FireScaleFadeFrom=CurrentFireScale;SaveFireState();}
    }
    if(S&&S->FireColorExpiresAt>0&&Now>=S->FireColorExpiresAt){
        S->FireColorExpiresAt=0;
        if(!FireColor.Equals(DefaultFireColor,.001f)){bFireColorFading=true;FireColorFadeStart=Now;FireColorFadeFrom=FireColor;}
    }
    FireFuelSecondsLeft=S&&S->FireFuelExpiresAt>0?float(S->FireFuelExpiresAt-Now):0.f;
    FireColorSecondsLeft=S&&S->FireColorExpiresAt>0?float(S->FireColorExpiresAt-Now):0.f;
    const float TargetScale=InitialFireScale+FireScalePerLog*FMath::Clamp(Fuel,0,MaximumFuel);
    if(bFireFuelFading){
        const float A=FadeAlpha(FireFuelFadeStart);
        CurrentFireScale=FMath::Lerp(FireScaleFadeFrom,TargetScale,A);
        if(A>=1.f)bFireFuelFading=false;
    }else CurrentFireScale=FMath::FInterpTo(CurrentFireScale,TargetScale,Dt,3);
    if(bFireColorFading){
        const float A=FadeAlpha(FireColorFadeStart);
        FireColor=FMath::Lerp(FireColorFadeFrom,DefaultFireColor,A);
        if(A>=1.f){FireColor=DefaultFireColor;FireColorName=TEXT("Warm orange");bFireColorFading=false;}
        SaveFireState();
    }
    FireParticles->SetWorldScale3D(FVector(CurrentFireScale,CurrentFireScale,CurrentFireScale));
    if(FireMID)FireMID->SetVectorParameterValue(TEXT("FireTint"),FireColor);
    // Light follows the visible flame size, so it dims together with the gradual shrink.
    const float VisibleFuel=FireScalePerLog>KINDA_SMALL_NUMBER?FMath::Clamp((CurrentFireScale-InitialFireScale)/FireScalePerLog,0.f,float(MaximumFuel)):float(Fuel);
    FireLight->SetLightColor(FireColor);FireLight->SetIntensity((BaseFireLumens+VisibleFuel*LumensPerFirewood)*(1+.06f*FMath::Sin(GetWorld()->GetTimeSeconds()*11)));
}
void AForestCampInteractionDirector::ToggleSeat()
{
    if((bEnableHillExperience&&!bBaseCamp)||!Player||!PC||bTravelling||(!bBaseCamp&&!bEnableSeatOutsideBaseCamp))return;
    if(bSeated&&bEnableLakeFishing&&!bBaseCamp){StopLakeFishing();return;}
    if(!bSeated&&FVector::DistSquaredXY(Player->GetActorLocation(),SeatEye)>FMath::Square(SeatReach)){Say(TEXT("Move closer to the chair, then aim a hand and hold grab."));return;}
    ResetHandActionGate();
    if(!bSeated){
        if(auto* Camera=Player->FindComponentByClass<UCameraComponent>()){StandingFieldOfView=Camera->FieldOfView;Camera->SetFieldOfView(FMath::Clamp(SeatFieldOfView,60.f,110.f));}
        bSeated=true;Player->GetCharacterMovement()->StopMovementImmediately();Player->GetCharacterMovement()->DisableMovement();
        Player->SetActorEnableCollision(false);PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();PlayCue(SitSound);Say(TEXT("Seated. Open your hand before grabbing or choosing a sign. E: stand."),5);
        if(bEnableLakeFishing&&!bBaseCamp)BeginLakeFishing();
    }else{
        if(auto* Camera=Player->FindComponentByClass<UCameraComponent>())Camera->SetFieldOfView(StandingFieldOfView);
        FVector P=StandPoint;FHitResult Hit;FCollisionQueryParams Q;Q.AddIgnoredActor(Player);
        if(GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,1000),P-FVector(0,0,1000),ECC_Visibility,Q))P.Z=Hit.ImpactPoint.Z+Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+8;
        Player->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);Player->SetActorEnableCollision(true);
        Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);bSeated=false;PlayCue(StandSound);Say(TEXT("Standing. Open your hand, then choose the chair to sit again."));
    }
}
void AForestCampInteractionDirector::AnchorSeatedCamera()
{
    if(!Player||!PC)return;
    Player->SetActorRotation(FRotator(0,PC->GetControlRotation().Yaw,0));
    if(auto* Cam=Player->FindComponentByClass<UCameraComponent>()){
        const FVector Offset=Cam->GetComponentLocation()-Player->GetActorLocation();
        Player->SetActorLocation(SeatEye-Offset,false,nullptr,ETeleportType::TeleportPhysics);
    }
    if(PC->PlayerCameraManager)PC->PlayerCameraManager->UpdateCamera(0);
}
void AForestCampInteractionDirector::ResetCamp()
{
    if(bEnableHillExperience&&!bBaseCamp){ReturnHillToEntry();return;}
    if(bEnableLakeFishing&&!bBaseCamp){StopLakeFishing();return;}
    ResetHandActionGate();
    for(int32 I=0;I<Items.Num();++I)ReturnItem(I);
    if(bBaseCamp){Fuel=0;FireColor=FLinearColor(1,.20,.025);FireColorName=TEXT("Warm orange");ClearFireEffectTimers();SaveFireState();}
    Say(bBaseCamp?TEXT("Objects and fire reset. Open your hand to continue."):TEXT("Objects reset. Open your hand to continue."));
}
bool AForestCampInteractionDirector::CanTravelTo(FName LevelName)const
{
    if(bTravelling||LevelName.IsNone())return false;
    if(bEnableHillExperience&&!bBaseCamp)return bHillInitialized&&!bHillTransitioning&&HillView==EFCHillView::Entry&&LevelName==FName(TEXT("L_BaseCamp"));
    if(bEnableLakeFishing&&!bBaseCamp){
        if(LevelName!=FName(TEXT("L_BaseCamp"))||HeldFishHand!=INDEX_NONE)return false;
        if(LakeFishingState==ELakeFishingState::EntryView)return !bSeated;
        return bSeated&&(LakeFishingState==ELakeFishingState::FishingWait||LakeFishingState==ELakeFishingState::BiteAlert);
    }
    // BaseCamp and Hill retain their seated-only sign interaction.
    return bSeated;
}

int32 AForestCampInteractionDirector::FindSign(int32 H,bool RequireEligible)const
{
    if(!PC||!PC->PlayerCameraManager||!Hands.IsValidIndex(H))return INDEX_NONE;
    int32 W=1,VH=1;PC->GetViewportSize(W,VH);const FVector2D Cursor(Hands[H].Sample.X*W,Hands[H].Sample.Y*VH);
    const float MinimumHitRadius=FMath::Max(34.f,W*.022f);
    float Best=TNumericLimits<float>::Max();int32 Index=INDEX_NONE;
    for(int32 I=0;I<TravelSigns.Num();++I){
        AActor* Sign=TravelSigns[I].SignActor;
        if(!IsValid(Sign)||Sign->IsHidden()||(RequireEligible&&!CanTravelTo(TravelSigns[I].LevelName)))continue;
        FVector C,E;Sign->GetActorBounds(false,C,E);FVector2D S;
        if(FVector::Dist(C,PC->PlayerCameraManager->GetCameraLocation())>2200||!Project(C,S))continue;
        const float Distance=FVector2D::Distance(S,Cursor);
        // All destinations use their visible arrow, independent of hand depth.
        // Retain the small center target for signs that project very small at a distance.
        FVector4 Rect;
        const bool OverArrow=ProjectLakeBounds(C,E,Rect)&&IsHandInLakeRect(H,Rect);
        if(!OverArrow&&Distance>=MinimumHitRadius)continue;
        if(Distance<Best){Best=Distance;Index=I;}
    }
    return Index;
}

bool AForestCampInteractionDirector::IsLakeReturnHoldActive()const
{
    if(!bEnableLakeFishing||bBaseCamp||!bSeated||!CanTravelTo(TEXT("L_BaseCamp")))return false;
    for(int32 H=0;H<Hands.Num();++H){
        if(!Hands[H].bTracked||!Hands[H].bGrip||Hands[H].HeldItem!=INDEX_NONE||IsHandAwaitingRelease(H))continue;
        const int32 Sign=FindSign(H);
        if(TravelSigns.IsValidIndex(Sign)&&TravelSigns[Sign].LevelName==FName(TEXT("L_BaseCamp")))return true;
    }
    return false;
}

void AForestCampInteractionDirector::UpdateTravel(float Dt)
{
    if(bEnableHillExperience&&!bBaseCamp&&(bHillTransitioning||HillView!=EFCHillView::Entry)){PendingSign=INDEX_NONE;PendingSignHand=INDEX_NONE;SignTimer=0;TravelProgress=0;return;}
    auto ExplainBlockedSign=[&](){
        if(bTravelling||bHoverSeat)return;
        for(int32 Pass=0;Pass<2;++Pass){
            const int32 H=Pass==0?ActiveHand:1-ActiveHand;
            if(!Hands[H].bTracked)continue;
            const int32 S=FindSign(H,false);if(!TravelSigns.IsValidIndex(S))continue;
            const FString Name=TravelSigns[S].DisplayName;
            if(bEnableHillExperience&&!bBaseCamp)HoverLabel=Name+TEXT(" | return to the Hill entry first");
            else if(!bSeated&&(bBaseCamp||!bEnableLakeFishing))HoverLabel=Name+TEXT(" | sit on the chair first");
            else if(Hands[H].HeldItem!=INDEX_NONE||HeldFishHand==H)HoverLabel=Name+TEXT(" | use an empty hand");
            else if(!CanTravelTo(TravelSigns[S].LevelName))HoverLabel=Name+TEXT(" | finish fishing or choose STOP FISHING first");
            else if(IsHandAwaitingRelease(H))HoverLabel=Name+TEXT(" | open your hand first");
            return;
        }
    };
    bool AnyEligible=false;
    for(const auto& Sign:TravelSigns)if(IsValid(Sign.SignActor)&&CanTravelTo(Sign.LevelName)){AnyEligible=true;break;}
    if(!AnyEligible){PendingSign=INDEX_NONE;PendingSignHand=INDEX_NONE;SignTimer=0;TravelProgress=0;ExplainBlockedSign();return;}
    int32 Candidate=INDEX_NONE,CandidateHand=INDEX_NONE;bool Closed=false;
    for(int32 H=0;H<2;++H)if(Hands[H].bTracked&&Hands[H].HeldItem==INDEX_NONE){
        const int32 S=FindSign(H);if(S!=INDEX_NONE){Candidate=S;CandidateHand=H;Closed=Hands[H].bGrip&&!HandNeedsRelease[H];if(Closed)break;}
    }
    if(Candidate!=INDEX_NONE){
        HoverLabel=TravelSigns[Candidate].DisplayName+(HandNeedsRelease[CandidateHand]?TEXT(" | open your hand first"):TEXT(" | hold grab to travel"));
        if(bShowInteractionDebug){FVector C,E;TravelSigns[Candidate].SignActor->GetActorBounds(false,C,E);DrawDebugBox(GetWorld(),C,E+FVector(3),FColor::Cyan,false,0,0,1.5f);}
    }else ExplainBlockedSign();
    if(Candidate!=PendingSign||CandidateHand!=PendingSignHand||!Closed){SignTimer=0;PendingSign=Candidate;PendingSignHand=CandidateHand;}
    if(Candidate!=INDEX_NONE&&Closed)SignTimer+=Dt;
    TravelProgress=FMath::Clamp(SignTimer/FMath::Max(.2f,SignHoldSeconds),0.f,1.f);
    if(TravelProgress>=1){PlayCue(SelectConfirmSound,true);TravelTo(TravelSigns[Candidate].LevelName);}
}
void AForestCampInteractionDirector::TravelTo(FName LevelName)
{
    if(!CanTravelTo(LevelName))return;
    if(bEnableLakeFishing&&!bBaseCamp)CleanupLakeFishing();
    if(bEnableHillExperience&&!bBaseCamp)CleanupHillExperience();
    // Persisting 2D sound bridges the level load.
    PlayCue(TravelSound,true);
    bTravelling=true;SaveFireState();ResetHandActionGate();
    if(OSCServer)OSCServer->Stop();
    UGameplayStatics::OpenLevel(this,LevelName);
}
void AForestCampInteractionDirector::ReturnToBaseCamp(){TravelTo(TEXT("L_BaseCamp"));}
void AForestCampInteractionDirector::Say(const FString& S,float Seconds){Status=S;StatusUntil=GetWorld()->GetTimeSeconds()+Seconds;}

void AForestCampInteractionDirector::EnableOSCInput(bool Enabled)
{
    if(bReady&&bEnableLakeFishing&&!bBaseCamp)StopLakeFishing();
    ResetHandActionGate();
    OSCTrackedState[0]=true;OSCTrackedState[1]=true;
    bUseOSC=Enabled;
    if(!UpdateOSCListener())bUseOSC=false;
    if(Enabled){
        if(!bUseOSC)Say(TEXT("OSC could not listen. Mouse mode remains active."),6);
        else {for(auto& H:Hands)H.bTracked=false;Say(TEXT("OSC mode: waiting for hand packets. F2 returns to mouse."),6);}
    }else{for(auto& H:Hands)H.bTracked=true;Say(TEXT("Mouse hand input enabled."));}
    if(auto* S=GetGameInstance()->GetSubsystem<UFCSessionState>()){S->bInputModeInitialized=true;S->bOSCInputEnabled=bUseOSC;}
}
void AForestCampInteractionDirector::OnOSC(const FOSCMessage& M,const FString& IP,uint16 Port)
{
    const FString Address=M.GetAddress().GetFullPath();
    FString TypeTags;bool TagsRead=false;
    auto ArgumentTag=[&](int32 Index)->TCHAR{
        if(!TagsRead){
            TagsRead=true;
            // UE 5.4 exposes no public argument-count API. Inspect the packet's
            // public wire representation once, only after a subscribed route
            // requests an argument; never probe missing indices with GetFloat.
            const auto& Packet=M.GetPacket();
            if(!Packet.IsValid()||!Packet->IsMessage())return 0;
            FOSCStream Encoded;Packet->WriteData(Encoded);
            if(Encoded.GetLength()<8||Encoded.GetLength()>65507)return 0;
            FOSCStream Reader(Encoded.GetData(),Encoded.GetLength());
            Reader.ReadString();
            if(Reader.HasReachedEnd())return 0;
            TypeTags=Reader.ReadString();
            if(!TypeTags.StartsWith(TEXT(",")))TypeTags.Empty();
        }
        return Index>=0&&Index<TypeTags.Len()-1?TypeTags[Index+1]:0;
    };
    auto Number=[&](int32 Index,float& V){
        switch(ArgumentTag(Index)){
        case 'f':return UOSCManager::GetFloat(M,Index,V)&&FMath::IsFinite(V);
        case 'i':{int32 Value;if(!UOSCManager::GetInt32(M,Index,Value))return false;V=Value;return true;}
        case 'T':case 'F':{bool Value;if(!UOSCManager::GetBool(M,Index,Value))return false;V=Value?1.f:0.f;return true;}
        default:return false;
        }
    };
    if(Address==RodOSCAddress){
        if(!bUseGyroOSC)return;
        float Pitch,Roll,Yaw,Tracked=1;
        if(!Number(0,Pitch)||!Number(1,Roll)||!Number(2,Yaw)){SubmitRodSample(0,0,0,false);return;}
        if(ArgumentTag(3)!=0&&!Number(3,Tracked)){SubmitRodSample(0,0,0,false);return;}
        SubmitRodSample(Pitch,Roll,Yaw,Tracked>=.5f);return;
    }
    if(Address==TEXT("/forestcamp/constellation")){
        if(!bReceiveConstellationsOSC)return;
        FString Json,Reason;if(ArgumentTag(0)!='s'||!UOSCManager::GetString(M,0,Json))return;
        if(auto* Store=GetGameInstance()->GetSubsystem<UFCHillConstellations>()){
            const EFCConstellationResult Result=Store->ReceiveConstellationJson(Json,Reason);
            // A new visitor constellation is audible only where it appears: the Hill sky.
            if(Result==EFCConstellationResult::Accepted&&bEnableHillExperience&&!bBaseCamp&&bHillInitialized&&HillView==EFCHillView::Sky)PlayCue(ConstellationArriveSound);
            Say(Result==EFCConstellationResult::Accepted?TEXT("Constellation received and saved."):
                Result==EFCConstellationResult::Duplicate?TEXT("This constellation is already saved."):TEXT("Constellation was not accepted. Check the sender data."),4);
        }
        return;
    }
    if(Address==TEXT("/forestcamp/star")){
        // Optional bridge path (e.g. TouchDesigner): one JSON string holding a star object
        // or an array of /api/stars records. Upserts only; the HTTP feed remains the snapshot source.
        if(!bReceiveConstellationsOSC)return;
        FString Json,Reason;if(ArgumentTag(0)!='s'||!UOSCManager::GetString(M,0,Json))return;
        if(auto* Stars=GetGameInstance()->GetSubsystem<UFCVisitorStars>()){
            const int32 Count=Stars->ReceiveStarsJson(Json,false,Reason);
            if(Count<0)UE_LOG(LogTemp,Warning,TEXT("ForestCamp visitor star OSC rejected: %s"),*Reason);
        }
        return;
    }
    if(!bUseOSC)return;
    int32 H=INDEX_NONE;FString Base;
    for(int32 I=0;I<2;++I){const FString B=I==0?LeftOSCAddress:RightOSCAddress;if(Address==B||Address.StartsWith(B+TEXT("/"))){H=I;Base=B;break;}}
    if(H==INDEX_NONE)return;
    FVector V=Hands[H].Sample;bool Grip=Hands[H].bGrip,Tracked=OSCTrackedState[H],GripWasSampled=false;float X,Y,Z,G,T;
    if(Address==Base||Address==Base+TEXT("/position")){
        if(!Number(0,X)||!Number(1,Y)||!Number(2,Z))return;
        const FVector Raw(X,Y,Z);for(int32 A=0;A<3;++A){const double Range=InputMaximum[A]-InputMinimum[A];V[A]=FMath::Abs(Range)>KINDA_SMALL_NUMBER?(Raw[A]-InputMinimum[A])/Range:Raw[A];}
        if(bMirrorX)V.X=1-V.X;if(bInvertY)V.Y=1-V.Y;
        const bool HasGrip=ArgumentTag(3)!=0,HasTracked=ArgumentTag(4)!=0;
        // Missing optional fields retain their previous/default values. A present
        // but invalid field rejects the entire sample before any latch changes.
        if((HasGrip&&!Number(3,G))||(HasTracked&&!Number(4,T)))return;
        if(HasGrip){Grip=G>=.5f;GripWasSampled=true;}if(HasTracked){Tracked=T>=.5f;OSCTrackedState[H]=Tracked;}
    }else if(Address==Base+TEXT("/grip")){if(!Number(0,G))return;Grip=G>=.5f;GripWasSampled=true;}
    else if(Address==Base+TEXT("/tracked")){if(!Number(0,T))return;Tracked=T>=.5f;OSCTrackedState[H]=Tracked;}
    else return;
    SetHandSample(H,V.X,V.Y,V.Z,Grip,Tracked,GripWasSampled);
}
void AForestCampInteractionDirector::EndPlay(const EEndPlayReason::Type Reason)
{
    if(bEnableLakeFishing&&!bBaseCamp)CleanupLakeFishing();
    CleanupHillExperience();
    if(OSCServer)OSCServer->Stop();if(PC)PC->ResetIgnoreLookInput();Super::EndPlay(Reason);
}
