#include "ForestCampInteraction.h"
#include "ForestCampCooler.h"
#include "ForestCampFishSchoolTest.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "OSCClient.h"
#include "OSCManager.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace ForestCampLakeFishingTests
{
    struct FRun
    {
        int32 Stage=0,ReportedStateStage=-1,ReviewStage=-1,Owner=INDEX_NONE,ReviewFrames=0;
        double ReviewCaptureAt=0,ReviewResumeAt=0,ReviewShaderWaitStarted=-1;
        bool bReviewCaptured=false;
        ELakeStoreGesture InitialStoreGesture=ELakeStoreGesture::ReleaseOrHold;
        double Started=0,StageStarted=0,Deadline=0;
        FVector Rod=FVector::ZeroVector;
        bool bPumpRod=true,bRodTracked=true,bPumpHands=true,bPumpUDP=false;
        FVector HandSamples[2]={FVector(.5,.5,.3),FVector(.7,.5,.3)};
        bool Closed[2]={false,false},Tracked[2]={true,true};
        int32 InitialFuel=0,InitialStored=0,InitialReleased=0;
        FString InitialColorName,InitialMap;
        FLinearColor InitialFireColor;
        float ValidStoragePitch=-28,BiteWindowBeforeGuard=.6f;
        TSet<uint8> VisitedStates;
        TStrongObjectPtr<UOSCClient> Client;
        double NextUDPPacket=0;
        FVector UDPDegrees=FVector(17,-9,23);
    };
    TMap<TWeakObjectPtr<AForestCampInteractionDirector>,FRun> Runs;

    void Capture(const TCHAR* Name)
    {
        if(FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))||!FParse::Param(FCommandLine::Get(),TEXT("ForestCampLakeFishingReview")))return;
        const FString Directory=FPaths::ProjectSavedDir()/TEXT("ForestCamp");
        IFileManager::Get().MakeDirectory(*Directory,true);
        FScreenshotRequest::RequestScreenshot(Directory/Name,true,false);
    }
    void Finish(UFCSessionState* Session,const FString& Map,int32 Stored,int32 Released)
    {
        FString Json=FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"final_map\": \"%s\",\n  \"stored_fish\": %d,\n  \"released_fish\": %d,\n  \"checks\": [\n"),Session->AutomationFailures==0?TEXT("true"):TEXT("false"),Session->AutomationFailures,*Map,Stored,Released);
        for(int32 Index=0;Index<Session->AutomationResults.Num();++Index)
            Json+=TEXT("    \"")+Session->AutomationResults[Index].Replace(TEXT("\\"),TEXT("\\\\")).Replace(TEXT("\""),TEXT("\\\""))+TEXT("\"")+(Index+1<Session->AutomationResults.Num()?TEXT(",\n"):TEXT("\n"));
        Json+=TEXT("  ]\n}\n");
        const FString Path=FPaths::ProjectSavedDir()/TEXT("ForestCamp/lake_fishing_selftest.json");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);FFileHelper::SaveStringToFile(Json,*Path);
        UE_LOG(LogTemp,Display,TEXT("FC_LAKE_FISHING_TEST_COMPLETE failures=%d file=%s"),Session->AutomationFailures,*Path);
        FPlatformMisc::RequestExit(false);
    }
}

void AForestCampInteractionDirector::StartLakeFishingTest()
{
    if(!PC||!Player||!GetGameInstance())return;
    for(auto It=ForestCampLakeFishingTests::Runs.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    auto& R=ForestCampLakeFishingTests::Runs.FindOrAdd(this);
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    Session->AutomationFailures=0;Session->AutomationResults.Reset();
    R.InitialFuel=Session->Fuel;R.InitialColorName=Session->ColorName;R.InitialFireColor=Session->FireColor;
    R.InitialStored=StoredFishCount;R.InitialReleased=ReleasedFishCount;R.InitialMap=GetWorld()->GetMapName();
    R.ValidStoragePitch=StoragePitchDegrees;R.InitialStoreGesture=StoreGesture;
    R.Started=R.StageStarted=GetWorld()->GetTimeSeconds();R.Deadline=R.Started+5;
    // Only timing/calibration settings change. All state transitions use real inputs.
    const bool Review=FParse::Param(FCommandLine::Get(),TEXT("ForestCampLakeFishingReview"))&&!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"));
    BiteWaitSeconds=Review?6.f:3.f;BiteWindowSeconds=Review?2.f:.6f;CatchHoldSeconds=.12f;PostureHoldSeconds=Review?.65f:.3f;
    ReleaseDurationSeconds=.2f;StoreDurationSeconds=.2f;PostActionCooldownSeconds=Review?.9f:.3f;
    StopHoldSeconds=.2f;StoreHoldSeconds=Review?.65f:.25f;RodInputConfig.SmoothingSpeed=50;
    StoreGesture=ELakeStoreGesture::ReleaseOverCooler;
    EnableGyroOSCInput(false);EnableOSCInput(false);
    SubmitRodSample(0,0,0,true);ZeroRodInput();
    bLakeFishingTestRunning=true;
    UE_LOG(LogTemp,Display,TEXT("FC_LAKE_FISHING_TEST_STARTED"));
}

void AForestCampInteractionDirector::TickLakeFishingTest()
{
    if(!PC||!Player||!GetGameInstance())return;
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    auto& R=ForestCampLakeFishingTests::Runs.FindOrAdd(this);
    const double Now=GetWorld()->GetTimeSeconds(),Elapsed=Now-R.StageStarted;
    R.VisitedStates.Add(static_cast<uint8>(LakeFishingState));
    if(R.bPumpRod)SubmitRodSample(R.Rod.X,R.Rod.Y,R.Rod.Z,R.bRodTracked);
    if(R.bPumpHands)for(int32 H=0;H<2;++H)SubmitHandSample(H,R.HandSamples[H].X,R.HandSamples[H].Y,R.HandSamples[H].Z,R.Closed[H],R.Tracked[H]);
    if(R.bPumpUDP&&R.Client.IsValid()&&FPlatformTime::Seconds()>=R.NextUDPPacket){
        R.NextUDPPacket=FPlatformTime::Seconds()+.01;
        FOSCMessage Message;Message.SetAddress(FOSCAddress(RodOSCAddress));
        UOSCManager::AddFloat(Message,R.UDPDegrees.X);UOSCManager::AddFloat(Message,R.UDPDegrees.Y);UOSCManager::AddFloat(Message,R.UDPDegrees.Z);UOSCManager::AddFloat(Message,1.f);
        R.Client->SendOSCMessage(Message);
    }
    auto Finish=[&](){R.bPumpUDP=false;R.Client.Reset();bLakeFishingTestRunning=false;ForestCampLakeFishingTests::Finish(Session,GetWorld()->GetMapName(),StoredFishCount,ReleasedFishCount);};
    auto Require=[&](const FString& Label,bool Passed){TestCheck(Label,Passed);if(!Passed)Finish();return Passed;};
    auto Go=[&](int32 Stage,double Timeout=5){R.Stage=Stage;R.StageStarted=Now;R.Deadline=Now+Timeout;UE_LOG(LogTemp,Display,TEXT("FC_LAKE_FISHING_TEST_STAGE %d state=%d"),Stage,static_cast<int32>(LakeFishingState));};
    auto WaitFor=[&](ELakeFishingState Expected,const TCHAR* Label){
        if(LakeFishingState==Expected){if(R.ReportedStateStage!=R.Stage){TestCheck(Label,true);R.ReportedStateStage=R.Stage;}return true;}
        if(Now>R.Deadline){TestCheck(FString::Printf(TEXT("%s (timeout: expected %d, actual %d)"),Label,static_cast<int32>(Expected),static_cast<int32>(LakeFishingState)),false);Finish();}
        return false;
    };
    auto ReviewCapture=[&](const TCHAR* Name){
        if(!FParse::Param(FCommandLine::Get(),TEXT("ForestCampLakeFishingReview"))||FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))return true;
        if(R.ReviewStage!=R.Stage){R.ReviewStage=R.Stage;R.ReviewCaptureAt=Now+.35;R.bReviewCaptured=false;R.ReviewFrames=0;R.ReviewShaderWaitStarted=-1;return false;}
#if WITH_EDITOR
        // FishingWait advances toward a bite and must not be suspended for shaders.
        // Entry, CaughtDecision, HoldingFish, and StoredEntry are stable input poses.
        if(R.Stage!=2&&GShaderCompilingManager&&GShaderCompilingManager->IsCompiling()){
            const double WallNow=FPlatformTime::Seconds();
            if(R.ReviewShaderWaitStarted<0)R.ReviewShaderWaitStarted=WallNow;
            R.ReviewCaptureAt=Now+.35;R.ReviewFrames=0;R.bReviewCaptured=false;
            if(WallNow-R.ReviewShaderWaitStarted>60){
                TestCheck(FString::Printf(TEXT("Shader compilation finishes within 60 seconds for review stage %d"),R.Stage),false);Finish();
            }
            return false;
        }
#endif
        ++R.ReviewFrames;
        if(!R.bReviewCaptured){if(Now<R.ReviewCaptureAt||R.ReviewFrames<3)return false;ForestCampLakeFishingTests::Capture(Name);R.bReviewCaptured=true;R.ReviewResumeAt=Now+.25;R.ReviewFrames=0;return false;}
        return Now>=R.ReviewResumeAt&&R.ReviewFrames>=2;
    };
    auto FirePreserved=[&](){return Session->Fuel==R.InitialFuel&&Session->ColorName==R.InitialColorName&&Session->FireColor.Equals(R.InitialFireColor,.0001f);};
    auto SetHand=[&](int32 H,const FVector& Sample,bool Closed,bool Tracked=true){R.HandSamples[H]=Sample;R.Closed[H]=Closed;R.Tracked[H]=Tracked;SubmitHandSample(H,Sample.X,Sample.Y,Sample.Z,Closed,Tracked);};
    auto OpenBoth=[&](){for(int32 H=0;H<2;++H)SetHand(H,R.HandSamples[H],false,true);};
    auto Grip=[&](int32 H){SetHand(H,R.HandSamples[H],true,true);};
    auto PointChair=[&](){
        if(!IsValid(SeatActor))return Require(TEXT("Lake chair reference is valid"),false);
        R.Rod=FVector::ZeroVector;R.bRodTracked=true;R.bPumpRod=true;SubmitRodSample(0,0,0,true);ZeroRodInput();
        OpenBoth();FVector Center,Extent;SeatActor->GetActorBounds(false,Center,Extent);TestHandAtWorld(0,Center,false);R.HandSamples[0]=Hands[0].Sample;return true;
    };
    auto PointFish=[&](int32 H,bool Closed){
        if(!IsValid(CaughtFishActor))return Require(TEXT("Caught freshwater fish actor remains valid"),false);
        FVector Center,Extent;CaughtFishActor->GetActorBounds(false,Center,Extent);FVector2D Screen;int32 W=0,Height=0;PC->GetViewportSize(W,Height);
        if(!Project(Center,Screen)||W<=0||Height<=0)return Require(TEXT("Caught fish projects into the current view"),false);
        const float Depth=(FVector::Dist(Center,PC->PlayerCameraManager->GetCameraLocation())-MinimumReach)/(MaximumReach-MinimumReach);
        SetHand(H,FVector(Screen.X/W,Screen.Y/Height,Depth),Closed);return true;
    };
    auto PointCooler=[&](int32 H,bool Closed){FVector4 Rect;if(!GetLakeCoolerScreenRect(Rect))return Require(TEXT("Cooler offers a projected selection region"),false);SetHand(H,FVector((Rect.X+Rect.Z)*.5,(Rect.Y+Rect.W)*.5,.4),Closed);return true;};
    auto PointStop=[&](bool Closed){SetHand(0,FVector((LakeStopScreenRect.X+LakeStopScreenRect.Z)*.5,(LakeStopScreenRect.Y+LakeStopScreenRect.W)*.5,.3),Closed);};
    auto Lift=[&](){R.Rod=FVector(CatchLiftDegrees+12,0,0);};
    const double WatchdogSeconds=FParse::Param(FCommandLine::Get(),TEXT("ForestCampLakeFishingReview"))?420.:120.;
    if(Now-R.Started>WatchdogSeconds){Require(TEXT("Lake fishing regression finishes within its test watchdog"),false);return;}

    switch(R.Stage)
    {
    case 0:
        if(Elapsed<.7)return;
        if(!ReviewCapture(TEXT("FishingReview_01_Entry.png")))return;
        if(!Require(TEXT("Fishing regression starts at the Lake entry"),bEnableLakeFishing&&!bBaseCamp&&!bSeated&&LakeFishingState==ELakeFishingState::EntryView&&R.InitialMap.Contains(TEXT("L_Lake"))))return;
        if(!Require(TEXT("Rod, bobber, freshwater fish, and cooler references are assigned"),IsValid(RodActor)&&IsValid(BobberActor)&&IsValid(CaughtFishActor)&&IsValid(CoolerActor)))return;
        if(!Require(TEXT("Default storage accepts release or a deliberate hold"),R.InitialStoreGesture==ELakeStoreGesture::ReleaseOrHold))return;
        if(!Require(TEXT("Initial release/storage posture ranges do not overlap"),bLakePostureConfigValid))return;
        {
            const FVector ValidRaw=RodState.RawDegrees;SubmitRodSample(std::numeric_limits<float>::quiet_NaN(),0,0,true);
            if(!Require(TEXT("Non-finite rod input never enters the rotation state"),!RodState.RawDegrees.ContainsNaN()&&RodState.RawDegrees.Equals(ValidRaw,.001)))return;
            SubmitRodSample(359,0,359,true);ZeroRodInput();SubmitRodSample(0,0,0,true);
            const float ExpectedPitch=FMath::Clamp((float)(RodInputConfig.AxisSign.X*RodInputConfig.Gain.X),(float)RodInputConfig.MinimumDegrees.X,(float)RodInputConfig.MaximumDegrees.X);
            const float ExpectedYaw=FMath::Clamp((float)(RodInputConfig.AxisSign.Z*RodInputConfig.Gain.Z),(float)RodInputConfig.MinimumDegrees.Z,(float)RodInputConfig.MaximumDegrees.Z);
            if(!Require(TEXT("Zero calibration wraps 359 to 0 as a one-degree change"),FMath::IsNearlyEqual((float)RodState.CalibratedDegrees.X,ExpectedPitch,.001f)&&FMath::IsNearlyEqual((float)RodState.CalibratedDegrees.Z,ExpectedYaw,.001f)))return;
        }
        if(!PointChair())return;Go(1);return;
    case 1:if(Elapsed<.2)return;Grip(0);Go(2);return;
    case 2:
        if(!WaitFor(ELakeFishingState::FishingWait,TEXT("Chair hand hold enters fishing wait")))return;
        if(!ReviewCapture(TEXT("FishingReview_02_SeatedWait.png")))return;
        if(!Require(TEXT("Fishing starts seated and requires a fresh hand release"),bSeated&&IsHandAwaitingRelease(0)))return;
        PointStop(true);Go(3);return;
    case 3:
        if(Elapsed<StopHoldSeconds+.2)return;
        if(!Require(TEXT("Chair-selection fist cannot immediately execute stop"),bSeated&&LakeFishingState==ELakeFishingState::FishingWait&&IsHandAwaitingRelease(0)))return;
        PointStop(false);Go(4);return;
    case 4:if(Elapsed<.1)return;Grip(0);Go(5);return;
    case 5:
        if(!WaitFor(ELakeFishingState::EntryView,TEXT("Stop hand hold works before catching a fish")))return;
        if(!Require(TEXT("Stop returns to Lake entry without changing level or Base fire"),!bSeated&&GetWorld()->GetMapName()==R.InitialMap&&FirePreserved()&&StoredFishCount==R.InitialStored&&ReleasedFishCount==R.InitialReleased))return;
        BiteWaitSeconds=.28f;if(!PointChair())return;Go(6);return;
    case 6:if(Elapsed<.2)return;Grip(0);Go(7);return;
    case 7:if(!WaitFor(ELakeFishingState::FishingWait,TEXT("Chair can start a second fishing session")))return;OpenBoth();Go(8);return;
    case 8:
        if(!WaitFor(ELakeFishingState::BiteAlert,TEXT("Waiting produces a visible bite window")))return;
        Go(9);return;
    case 9:
        if(!WaitFor(ELakeFishingState::FishingWait,TEXT("An unhandled bite expires without awarding a fish")))return;
        if(!Require(TEXT("Missing a bite preserves release and store counters"),StoredFishCount==R.InitialStored&&ReleasedFishCount==R.InitialReleased))return;
        Go(10);return;
    case 10:
        if(!WaitFor(ELakeFishingState::BiteAlert,TEXT("Fishing resumes after a missed bite")))return;
        // Allow enough of this bite window to exercise both interruption cases.
        // Five seconds remains below the normal eight-second gameplay window.
        R.BiteWindowBeforeGuard=BiteWindowSeconds;BiteWindowSeconds=5;
        R.bPumpRod=false;Go(81,RodInputConfig.TrackingTimeout+2);return;
    case 81:
        if(Elapsed<RodInputConfig.TrackingTimeout+.2)return;
        if(!Require(TEXT("Gyro timeout pauses a bite without capturing a fish"),LakeFishingState==ELakeFishingState::BiteAlert&&!RodState.bTracked&&!bLakeInputReady))return;
        R.bPumpRod=true;R.bRodTracked=true;Lift();Go(82);return;
    case 82:
        if(Elapsed<CatchHoldSeconds+.35)return;
        if(!Require(TEXT("Reconnecting above the catch angle cannot auto-capture after timeout"),LakeFishingState==ELakeFishingState::BiteAlert&&bLakeInputReady&&RodState.SmoothedDegrees.X>=CatchLiftDegrees))return;
        R.Rod=FVector::ZeroVector;Go(83);return;
    case 83:
        if(Elapsed<.25)return;
        if(!Require(TEXT("Lowering the rod restores a valid pre-lift pose"),LakeFishingState==ELakeFishingState::BiteAlert&&RodState.SmoothedDegrees.X<CatchLiftDegrees-2))return;
        R.bPumpRod=false;SubmitRodSample(std::numeric_limits<float>::quiet_NaN(),0,0,true);Go(84);return;
    case 84:
        if(Elapsed<.15)return;
        if(!Require(TEXT("Invalid gyro data pauses and disarms an active bite"),LakeFishingState==ELakeFishingState::BiteAlert&&!RodState.bTracked&&!bLakeInputReady&&!RodState.RawDegrees.ContainsNaN()))return;
        R.bPumpRod=true;R.bRodTracked=true;Lift();Go(85);return;
    case 85:
        if(Elapsed<CatchHoldSeconds+.35)return;
        if(!Require(TEXT("High-angle recovery from invalid gyro input cannot auto-capture"),LakeFishingState==ELakeFishingState::BiteAlert&&bLakeInputReady&&RodState.SmoothedDegrees.X>=CatchLiftDegrees))return;
        R.Rod=FVector::ZeroVector;Go(86);return;
    case 86:
        if(Elapsed<.25)return;
        if(!Require(TEXT("A fresh lowered pose is required after the second interruption"),LakeFishingState==ELakeFishingState::BiteAlert&&RodState.SmoothedDegrees.X<CatchLiftDegrees-2))return;
        Lift();Go(11);return;
    case 11:
        if(!WaitFor(ELakeFishingState::CaughtDecision,TEXT("Lowering then lifting re-arms capture after gyro interruptions")))return;
        BiteWindowSeconds=R.BiteWindowBeforeGuard;
        if(!ReviewCapture(TEXT("FishingReview_03_Caught.png")))return;
        R.bRodTracked=false;Go(12);return;
    case 12:
        if(Elapsed<.25)return;
        if(!Require(TEXT("Lost gyro tracking preserves the caught fish without awarding a branch"),LakeFishingState==ELakeFishingState::CaughtDecision&&StoredFishCount==R.InitialStored&&ReleasedFishCount==R.InitialReleased&&!bLakeInputReady))return;
        R.bRodTracked=true;Lift();Go(13);return;
    case 13:if(Elapsed<.25)return;R.bPumpRod=false;Go(14,RodInputConfig.TrackingTimeout+2);return;
    case 14:
        if(Elapsed<RodInputConfig.TrackingTimeout+.2)return;
        if(!Require(TEXT("Stale rod packets pause the caught decision safely"),!RodState.bTracked&&LakeFishingState==ELakeFishingState::CaughtDecision&&StoredFishCount==R.InitialStored&&ReleasedFishCount==R.InitialReleased))return;
        R.bPumpRod=true;R.bRodTracked=true;StoragePitchDegrees=ReleasePitchDegrees;R.Rod=FVector(ReleasePitchDegrees,0,0);Go(15);return;
    case 15:
        if(Elapsed<PostureHoldSeconds+.5)return;
        if(!Require(TEXT("Overlapping release and storage postures are blocked"),!bLakePostureConfigValid&&LakeFishingState==ELakeFishingState::CaughtDecision&&StoredFishCount==R.InitialStored&&ReleasedFishCount==R.InitialReleased))return;
        StoragePitchDegrees=R.ValidStoragePitch;Lift();Go(16);return;
    case 16:if(Elapsed<.3)return;R.Rod=FVector(ReleasePitchDegrees,0,0);Go(17);return;
    case 17:
        if(Elapsed<PostureHoldSeconds*.35)return;
        if(!Require(TEXT("Briefly passing through a release posture does not release"),LakeFishingState==ELakeFishingState::CaughtDecision))return;
        Lift();Go(18);return;
    case 18:if(Elapsed<.25)return;R.Rod=FVector(ReleasePitchDegrees,0,0);Go(19);return;
    case 19:
        if(!WaitFor(ELakeFishingState::Releasing,TEXT("Stable release posture enters the release branch")))return;
        BiteWaitSeconds=.05f;Go(20);return;
    case 20:
        if(!WaitFor(ELakeFishingState::FishingWait,TEXT("Release returns to fishing")))return;
        if(!Require(TEXT("One release is awarded and no storage is awarded"),ReleasedFishCount==R.InitialReleased+1&&StoredFishCount==R.InitialStored))return;
        Go(21);return;
    case 21:
        if(Elapsed<PostActionCooldownSeconds*.5)return;
        if(!Require(TEXT("Post-action cooldown prevents a new bite even after the shorter bite-wait interval"),LakeFishingState==ELakeFishingState::FishingWait&&ReleasedFishCount==R.InitialReleased+1))return;
        BiteWaitSeconds=.28f;Go(22);return;
    case 22:if(!WaitFor(ELakeFishingState::BiteAlert,TEXT("A new bite follows the release cooldown")))return;Lift();Go(23);return;
    case 23:
        if(!WaitFor(ELakeFishingState::CaughtDecision,TEXT("A second fish can be captured after release")))return;
        Grip(0);Grip(1);R.Rod=FVector(StoragePitchDegrees,0,0);Go(24);return;
    case 24:
        if(!WaitFor(ELakeFishingState::StorageReady,TEXT("Stable horizontal posture selects storage readiness")))return;
        if(!Require(TEXT("Storage readiness requires a fresh hand release"),IsHandAwaitingRelease(0)&&IsHandAwaitingRelease(1)))return;
        R.Rod=FVector(ReleasePitchDegrees,0,0);Go(25);return;
    case 25:
        if(Elapsed<PostureHoldSeconds+.5)return;
        if(!Require(TEXT("Storage readiness locks out the release posture"),LakeFishingState==ELakeFishingState::StorageReady&&ReleasedFishCount==R.InitialReleased+1))return;
        if(!PointFish(0,true))return;Go(26);return;
    case 26:
        if(Elapsed<.2)return;
        if(!Require(TEXT("Carried fist cannot grab the fish after the storage view transition"),LakeFishingState==ELakeFishingState::StorageReady&&HeldFishHand==INDEX_NONE))return;
        OpenBoth();if(!PointFish(0,false)||!PointFish(1,false))return;Go(27);return;
    case 27:if(Elapsed<.2)return;Grip(0);Grip(1);Go(28);return;
    case 28:
        if(!WaitFor(ELakeFishingState::HoldingFish,TEXT("Fresh fish grab enters the holding state")))return;
        if(!Require(TEXT("Simultaneous hands assign exactly one fish owner"),(HeldFishHand==0||HeldFishHand==1)&&StoredFishCount==R.InitialStored))return;
        R.Owner=HeldFishHand;SetHand(1-R.Owner,R.HandSamples[1-R.Owner],false,true);Go(29);return;
    case 29:
        if(Elapsed<.45)return;
        if(!ReviewCapture(TEXT("FishingReview_04_HoldingCooler.png")))return;
        if(!Require(TEXT("Holding the fish opens the cooler"),CoolerActor&&CoolerActor->GetOpenAmount()>.8f))return;
        Grip(1-R.Owner);Go(80);return;
    case 80:
        if(Elapsed<.2)return;
        if(!Require(TEXT("A fresh grab by the other hand cannot steal an owned fish"),LakeFishingState==ELakeFishingState::HoldingFish&&HeldFishHand==R.Owner))return;
        SetHand(R.Owner,R.HandSamples[R.Owner],true,false);Go(30);return;
    case 30:
        if(!WaitFor(ELakeFishingState::StorageReady,TEXT("Lost holding hand safely returns the same fish to readiness")))return;
        if(!Require(TEXT("Tracking loss cannot award storage, release, or transfer ownership"),HeldFishHand==INDEX_NONE&&StoredFishCount==R.InitialStored&&ReleasedFishCount==R.InitialReleased+1&&CaughtFishActor&&!CaughtFishActor->IsHidden()))return;
        OpenBoth();if(!PointFish(0,false))return;Go(31);return;
    case 31:if(Elapsed<.2)return;Grip(0);Go(32);return;
    case 32:
        if(!WaitFor(ELakeFishingState::HoldingFish,TEXT("Recovered tracking allows a fresh fish grab")))return;
        if(!PointCooler(0,true))return;Go(33);return;
    case 33:
        if(Elapsed<.3)return;
        if(!Require(TEXT("Release gesture does not store while the hand stays closed"),LakeFishingState==ELakeFishingState::HoldingFish&&StoredFishCount==R.InitialStored))return;
        SetHand(0,R.HandSamples[0],false,true);Go(34);return;
    case 34:
        if(!WaitFor(ELakeFishingState::Storing,TEXT("Opening the owning hand over the cooler starts storage")))return;
        Go(35);return;
    case 35:
        if(!WaitFor(ELakeFishingState::EntryView,TEXT("Completed storage returns to the Lake entry")))return;
        if(!ReviewCapture(TEXT("FishingReview_05_StoredEntry.png")))return;
        if(!Require(TEXT("Storage awards once, stays in Lake, and preserves Base fire"),!bSeated&&StoredFishCount==R.InitialStored+1&&ReleasedFishCount==R.InitialReleased+1&&GetWorld()->GetMapName()==R.InitialMap&&FirePreserved()))return;
        StoreGesture=ELakeStoreGesture::HoldOverCooler;if(!PointChair())return;Go(36);return;
    case 36:if(Elapsed<.2)return;Grip(0);Go(37);return;
    case 37:if(!WaitFor(ELakeFishingState::FishingWait,TEXT("Hold-to-store session starts from the same chair")))return;OpenBoth();Go(38);return;
    case 38:if(!WaitFor(ELakeFishingState::BiteAlert,TEXT("Hold-to-store session receives a bite")))return;Lift();Go(39);return;
    case 39:
        if(!WaitFor(ELakeFishingState::CaughtDecision,TEXT("Hold-to-store session captures its fish")))return;
        Grip(0);Grip(1);R.Rod=FVector(StoragePitchDegrees,0,0);Go(40);return;
    case 40:
        if(!WaitFor(ELakeFishingState::StorageReady,TEXT("Second storage readiness confirms horizontal hold")))return;
        OpenBoth();if(!PointFish(1,false))return;Go(41);return;
    case 41:if(Elapsed<.2)return;Grip(1);Go(42);return;
    case 42:
        if(!WaitFor(ELakeFishingState::HoldingFish,TEXT("The right hand can independently own the fish")))return;
        if(!Require(TEXT("Fish ownership belongs to the right hand"),HeldFishHand==1))return;
        if(!PointCooler(1,true))return;Go(43);return;
    case 43:if(Elapsed<StoreHoldSeconds*.25)return;SetHand(1,R.HandSamples[1],false,true);Go(44);return;
    case 44:
        if(!WaitFor(ELakeFishingState::StorageReady,TEXT("Opening in hold-to-store mode returns the fish without storing")))return;
        if(!Require(TEXT("Only the configured storage gesture can award a stored fish"),StoredFishCount==R.InitialStored+1&&ReleasedFishCount==R.InitialReleased+1))return;
        OpenBoth();if(!PointFish(1,false))return;Go(45);return;
    case 45:if(Elapsed<.2)return;Grip(1);Go(46);return;
    case 46:
        if(!WaitFor(ELakeFishingState::HoldingFish,TEXT("A new right-hand grip recovers the fish for hold storage")))return;
        if(!PointCooler(1,true))return;Go(47);return;
    case 47:
        if(!WaitFor(ELakeFishingState::Storing,TEXT("Sustained closed hand over the cooler starts hold storage")))return;
        Go(48);return;
    case 48:
        if(!WaitFor(ELakeFishingState::EntryView,TEXT("Hold storage finishes at the Lake entry")))return;
        if(!Require(TEXT("Both store gestures award once and never auto-travel to Base"),!bSeated&&StoredFishCount==R.InitialStored+2&&ReleasedFishCount==R.InitialReleased+1&&GetWorld()->GetMapName()==R.InitialMap&&FirePreserved()))return;
        StoreGesture=ELakeStoreGesture::ReleaseOrHold;if(!PointChair())return;Go(49);return;
    case 49:if(Elapsed<.2)return;Grip(0);Go(50);return;
    case 50:if(!WaitFor(ELakeFishingState::FishingWait,TEXT("Default dual-gesture storage session starts")))return;OpenBoth();Go(51);return;
    case 51:if(!WaitFor(ELakeFishingState::BiteAlert,TEXT("Default storage session receives a bite")))return;Lift();Go(52);return;
    case 52:
        if(!WaitFor(ELakeFishingState::CaughtDecision,TEXT("Default storage session captures a fish")))return;
        Grip(0);Grip(1);R.Rod=FVector(StoragePitchDegrees,0,0);Go(53);return;
    case 53:
        if(!WaitFor(ELakeFishingState::StorageReady,TEXT("Default storage session reaches horizontal readiness")))return;
        OpenBoth();if(!PointFish(0,false))return;Go(54);return;
    case 54:if(Elapsed<.2)return;Grip(0);Go(55);return;
    case 55:
        if(!WaitFor(ELakeFishingState::HoldingFish,TEXT("Default storage session picks up the fish")))return;
        if(!PointCooler(0,true))return;Go(56);return;
    case 56:
        if(!WaitFor(ELakeFishingState::Storing,TEXT("Default release-or-hold mode accepts a deliberate closed hold")))return;
        Go(57);return;
    case 57:
        if(!WaitFor(ELakeFishingState::EntryView,TEXT("Default storage mode returns to Lake entry exactly once")))return;
        if(!Require(TEXT("Default storage increments one fish and preserves the other session state"),StoredFishCount==R.InitialStored+3&&ReleasedFishCount==R.InitialReleased+1&&!bSeated&&FirePreserved()&&GetWorld()->GetMapName()==R.InitialMap))return;
        R.bPumpRod=false;EnableGyroOSCInput(true);
        if(!Require(TEXT("Gyro OSC can be enabled independently of mouse hand input"),bUseGyroOSC&&!bUseOSC))return;
        R.Client.Reset(UOSCManager::CreateOSCClient(TEXT("127.0.0.1"),OSCPort,TEXT("LakeFishingRodTest"),this));R.bPumpUDP=true;Go(58,4);return;
    case 58:
        if(!RodState.bTracked||!RodState.RawDegrees.Equals(R.UDPDegrees,.01)){
            if(Now>R.Deadline)Require(TEXT("Real UDP gyro OSC reaches the common rod sample path"),false);return;
        }
        TestCheck(TEXT("Real UDP gyro OSC reaches the common rod sample path"),true);
        R.bPumpUDP=false;R.Client.Reset();EnableGyroOSCInput(false);
        if(!Require(TEXT("All eight fishing states were reached through actual input branches"),R.VisitedStates.Num()==8))return;
        if(!Require(TEXT("Complete fishing test preserves the Base session's fire values"),FirePreserved()))return;
        {
            TArray<FString> Findings;const bool SchoolPassed=ValidateLakeFishSchool(GetWorld(),Findings);
            for(const FString& Finding:Findings)TestCheck(TEXT("Fish school: ")+Finding.Mid(5),Finding.StartsWith(TEXT("PASS ")));
            TestCheck(TEXT("Placed fish-school movement, pause, bounds, and reseeding validation"),SchoolPassed);
        }
        Finish();return;
    default:Require(TEXT("Fishing test stage is recognized"),false);return;
    }
}
