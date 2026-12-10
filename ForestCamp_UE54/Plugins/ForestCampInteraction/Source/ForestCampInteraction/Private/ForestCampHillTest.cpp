#include "ForestCampInteraction.h"
#include "ForestCampConstellations.h"
#include "ForestCampNight.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "OSCClient.h"
#include "OSCManager.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

namespace ForestCampHillTests
{
struct FRun
{
    int32 Stage=0;
    double Started=0,Deadline=0,NextPacket=0;
    double ViewStableSince=-1;
    FVector Samples[2]={FVector(.38,.65,.3),FVector(.62,.65,.3)};
    bool Closed[2]={false,false},Tracked[2]={true,true};
    TStrongObjectPtr<UOSCClient> Client;
    bool bSendConstellation=false;
    bool bPumpHands=true;
    bool bSendSplitHand=false;
    bool bSendMixedHand=false;
    bool bInvalidProbeTimeoutOverride=false;
    float SavedTrackingTimeout=0;
    double InvalidProbeLastSampleTime=0;
    FVector InvalidProbeSample=FVector::ZeroVector;
    int32 PendingTrackingPacket=INDEX_NONE;
};
TMap<TWeakObjectPtr<AForestCampInteractionDirector>,FRun> Runs;
double InitialElapsed=0;
FTransform DeckView;
float DeckFOV=80;
bool InitialWorldRenderingDisabled=false;

// Exercise the public renderer projection without advancing/resetting the shared
// exhibition clock. Expected angles are independent fixtures, in display pixels.
bool CheckSkyGeometry(TArray<FString>& Findings)
{
    bool Passed=true;
    auto Record=[&](const FString& Name,bool Valid){
        Findings.Add(FString(Valid?TEXT("PASS: "):TEXT("FAIL: "))+Name);Passed&=Valid;
    };
    const double Hours[]={22.,23.,24.,0.,25.,26.,2.};
    const double Degrees[]={0.,15.,30.,30.,45.,60.,60.};
    for(int32 I=0;I<UE_ARRAY_COUNT(Hours);++I){
        const double Angle=GetHillSkyRotationRadians(Hours[I]);
        Record(FString::Printf(TEXT("Sky hour %.0f has the expected %.0f-degree exhibition phase"),Hours[I],Degrees[I]),
               FMath::IsFinite(Angle)&&FMath::IsNearlyEqual(Angle,FMath::DegreesToRadians(Degrees[I]),1.e-8));
    }
    const FVector2D Viewports[]={FVector2D(1280,960),FVector2D(1600,900),FVector2D(1280,800),FVector2D(2100,900)};
    const FVector2D Polaris(.5,.48),A(.62,.33),B(.39,.55);
    for(const FVector2D& Viewport:Viewports){
        const FString Label=FString::Printf(TEXT("%.0fx%.0f"),Viewport.X,Viewport.Y);
        const FVector2D PolePixels(Polaris.X*Viewport.X,Polaris.Y*Viewport.Y);
        const FVector2D APixels(A.X*Viewport.X,A.Y*Viewport.Y),BPixels(B.X*Viewport.X,B.Y*Viewport.Y);
        const FVector2D OriginalA=APixels-PolePixels,OriginalB=BPixels-PolePixels;
        bool FixedPole=true,PreservedRadii=true,PreservedLine=true,ExpectedRotation=true;
        Record(Label+TEXT(" starts at the original normalized star positions at 22:00"),
            ProjectHillSkyPoint(A,Viewport,Polaris,22.).Equals(APixels,.001)&&ProjectHillSkyPoint(B,Viewport,Polaris,22.).Equals(BPixels,.001));
        for(int32 I=0;I<UE_ARRAY_COUNT(Hours);++I){
            const FVector2D Pole=ProjectHillSkyPoint(Polaris,Viewport,Polaris,Hours[I]);
            const FVector2D PA=ProjectHillSkyPoint(A,Viewport,Polaris,Hours[I]);
            const FVector2D PB=ProjectHillSkyPoint(B,Viewport,Polaris,Hours[I]);
            const FVector2D DeltaA=PA-PolePixels,DeltaB=PB-PolePixels;
            FixedPole&=Pole.Equals(PolePixels,.001);
            PreservedRadii&=FMath::IsNearlyEqual(DeltaA.Size(),OriginalA.Size(),.001)&&FMath::IsNearlyEqual(DeltaB.Size(),OriginalB.Size(),.001);
            PreservedLine&=FMath::IsNearlyEqual(FVector2D::Distance(PA,PB),FVector2D::Distance(APixels,BPixels),.001);
            const double ActualAngle=FMath::Atan2(OriginalA.X*DeltaA.Y-OriginalA.Y*DeltaA.X,FVector2D::DotProduct(OriginalA,DeltaA));
            ExpectedRotation&=FMath::IsFinite(ActualAngle)&&FMath::IsNearlyEqual(ActualAngle,FMath::DegreesToRadians(Degrees[I]),1.e-8);
        }
        Record(Label+TEXT(" keeps Polaris fixed for every tested hour"),FixedPole);
        Record(Label+TEXT(" preserves each star's pixel radius around Polaris"),PreservedRadii);
        Record(Label+TEXT(" preserves constellation edge length across rotation"),PreservedLine);
        Record(Label+TEXT(" rotates all tested star positions by the expected common angle"),ExpectedRotation);
        const FVector2D Before=ProjectHillSkyPoint(A,Viewport,Polaris,23.999)-PolePixels;
        const FVector2D After=ProjectHillSkyPoint(A,Viewport,Polaris,.001)-PolePixels;
        const double MidnightDelta=FMath::Atan2(Before.X*After.Y-Before.Y*After.X,FVector2D::DotProduct(Before,After));
        Record(Label+TEXT(" crosses midnight continuously by 0.03 degrees"),FMath::IsFinite(MidnightDelta)&&FMath::IsNearlyEqual(MidnightDelta,FMath::DegreesToRadians(.03),1.e-8));
    }
    return Passed;
}
const FString TestId=TEXT("hill-journey-osc-001");
const FString Payload=TEXT("{\"schemaVersion\":1,\"id\":\"hill-journey-osc-001\",\"points\":[[0.2,0.3],[0.45,0.6],[0.7,0.25]],\"edges\":[[0,1],[1,2]],\"color\":[0.55,0.8,1,1],\"createdAt\":\"2026-12-09T12:00:00Z\"}");
void Finish(UFCSessionState* Session,const FString& Map)
{
    FString Json=FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"final_map\": \"%s\",\n  \"checks\": [\n"),Session->AutomationFailures==0?TEXT("true"):TEXT("false"),Session->AutomationFailures,*Map);
    for(int32 I=0;I<Session->AutomationResults.Num();++I)Json+=TEXT("    \"")+Session->AutomationResults[I].Replace(TEXT("\\"),TEXT("\\\\")).Replace(TEXT("\""),TEXT("\\\""))+TEXT("\"")+(I+1<Session->AutomationResults.Num()?TEXT(",\n"):TEXT("\n"));
    Json+=TEXT("  ]\n}\n");const FString Path=FPaths::ProjectSavedDir()/TEXT("ForestCamp/hill_selftest.json");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);FFileHelper::SaveStringToFile(Json,*Path);
    UE_LOG(LogTemp,Display,TEXT("FC_HILL_TEST_COMPLETE failures=%d file=%s"),Session->AutomationFailures,*Path);FPlatformMisc::RequestExit(false);
}
}

void AForestCampInteractionDirector::StartHillTest()
{
    if(!PC||!Player||!GetGameInstance())return;
    for(auto It=ForestCampHillTests::Runs.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    auto& R=ForestCampHillTests::Runs.FindOrAdd(this);
    R.Stage=Session->AutomationTravelStep==901?100:Session->AutomationTravelStep==902?200:0;
    if(R.Stage==0){Session->AutomationFailures=0;Session->AutomationResults.Reset();}
    else {R.Closed[0]=true;R.Closed[1]=true;}
    R.Started=GetWorld()->GetTimeSeconds();R.Deadline=R.Started+8;bHillTestRunning=true;
    UE_LOG(LogTemp,Display,TEXT("FC_HILL_TEST_START map=%s stage=%d"),*GetWorld()->GetMapName(),R.Stage);
}

void AForestCampInteractionDirector::TickHillTest(float Dt)
{
    if(!PC||!Player||!GetGameInstance())return;
    using namespace ForestCampHillTests;
    auto& R=Runs.FindOrAdd(this);auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    auto* Store=GetGameInstance()->GetSubsystem<UFCHillConstellations>();
    auto* Clock=GetGameInstance()->GetSubsystem<UFCExhibitionClock>();
    UGameViewportClient* Viewport=GetGameInstance()->GetGameViewportClient();
    const double Now=GetWorld()->GetTimeSeconds(),Age=Now-R.Started;
    if(R.bPumpHands)for(int32 H=0;H<2;++H)SubmitHandSample(H,R.Samples[H].X,R.Samples[H].Y,R.Samples[H].Z,R.Closed[H],R.Tracked[H]);
    if(R.bSendConstellation&&R.Client.IsValid()&&Now>=R.NextPacket){
        R.NextPacket=Now+.1;FOSCMessage Message;Message.SetAddress(FOSCAddress(TEXT("/forestcamp/constellation")));
        UOSCManager::AddString(Message,Payload);R.Client->SendOSCMessage(Message);
    }
    if(R.bSendSplitHand&&R.Client.IsValid()&&Now>=R.NextPacket){
        R.NextPacket=Now+.03;
        if(R.PendingTrackingPacket!=INDEX_NONE){FOSCMessage Message;Message.SetAddress(FOSCAddress(LeftOSCAddress+TEXT("/tracked")));UOSCManager::AddBool(Message,R.PendingTrackingPacket!=0);R.Client->SendOSCMessage(Message);R.PendingTrackingPacket=INDEX_NONE;}
        FOSCMessage Position;Position.SetAddress(FOSCAddress(LeftOSCAddress+TEXT("/position")));
        UOSCManager::AddFloat(Position,R.Samples[0].X);UOSCManager::AddFloat(Position,R.Samples[0].Y);UOSCManager::AddFloat(Position,R.Samples[0].Z);R.Client->SendOSCMessage(Position);
        FOSCMessage GripMessage;GripMessage.SetAddress(FOSCAddress(LeftOSCAddress+TEXT("/grip")));UOSCManager::AddInt32(GripMessage,R.Closed[0]?1:0);R.Client->SendOSCMessage(GripMessage);
    }
    if(R.bSendMixedHand&&R.Client.IsValid()&&Now>=R.NextPacket){
        R.NextPacket=Now+.03;FOSCMessage Message;Message.SetAddress(FOSCAddress(LeftOSCAddress));
        UOSCManager::AddFloat(Message,.25f);UOSCManager::AddInt32(Message,0);UOSCManager::AddFloat(Message,.3f);
        UOSCManager::AddBool(Message,false);UOSCManager::AddInt32(Message,1);R.Client->SendOSCMessage(Message);
    }
    auto End=[&](){R.bSendConstellation=false;R.bSendSplitHand=false;R.bSendMixedHand=false;R.Client.Reset();if(R.bInvalidProbeTimeoutOverride)TrackingTimeout=R.SavedTrackingTimeout;bHillTestRunning=false;Finish(Session,GetWorld()->GetMapName());};
    auto Check=[&](const FString& Name,bool Passed){TestCheck(Name,Passed);if(!Passed)End();return Passed;};
    auto Go=[&](int32 Stage,double Timeout=8){R.Stage=Stage;R.Started=Now;R.Deadline=Now+Timeout;R.ViewStableSince=-1;};
    auto Hand=[&](int32 H,const FVector& P,bool Closed,bool Tracked=true){R.Samples[H]=P;R.Closed[H]=Closed;R.Tracked[H]=Tracked;SubmitHandSample(H,P.X,P.Y,P.Z,Closed,Tracked);};
    auto Open=[&](){for(int32 H=0;H<2;++H)Hand(H,R.Samples[H],false);};
    auto Grip=[&](int32 H){Hand(H,R.Samples[H],true);};
    auto AimActor=[&](int32 H,AActor* Actor){
        if(!Check(TEXT("Journey target actor is assigned"),IsValid(Actor)))return false;
        FVector C,E;Actor->GetActorBounds(false,C,E);TestHandAtWorld(H,C,false);
        R.Samples[H]=Hands[H].Sample;R.Closed[H]=false;R.Tracked[H]=true;return true;
    };
    auto HillTarget=[&](int32 H,AActor* Actor,int32 Expected,bool Closed=false){
        FVector4 Rect;if(!Check(TEXT("Hill target is visible in its authored camera"),GetHillTargetScreenRect(Actor,Rect)))return false;
        Hand(H,FVector((Rect.X+Rect.Z)*.5,(Rect.Y+Rect.W)*.5,.3),Closed);
        int32 W=0,VH=0;PC->GetViewportSize(W,VH);
        UE_LOG(LogTemp,Display,TEXT("FC_HILL_TARGET stage=%d hand=%d target=%d sample=%s rect=(%.4f,%.4f,%.4f,%.4f) viewport=%dx%d sign=%d transitioning=%d initialized=%d tracked=%d"),R.Stage,H,Expected,*R.Samples[H].ToString(),Rect.X,Rect.Y,Rect.Z,Rect.W,W,VH,FindSign(H),bHillTransitioning,bHillInitialized,Hands[H].bTracked);
        for(const auto& Binding:TravelSigns)if(IsValid(Binding.SignActor)){
            FVector Center,Extent;Binding.SignActor->GetActorBounds(false,Center,Extent);FVector4 SignRect(0,0,0,0);FVector2D Screen;
            const bool BoundsVisible=ProjectLakeBounds(Center,Extent,SignRect),CenterVisible=Project(Center,Screen);
            const float Distance=CenterVisible?FVector2D::Distance(Screen,FVector2D(Hands[H].Sample.X*W,Hands[H].Sample.Y*VH)):-1.f;
            UE_LOG(LogTemp,Display,TEXT("FC_HILL_SIGN_DIAGNOSTIC name=%s boundsCenter=%s extent=%s rectVisible=%d rect=(%.4f,%.4f,%.4f,%.4f) centerDistancePx=%.3f"),*Binding.SignActor->GetActorNameOrLabel(),*Center.ToString(),*Extent.ToString(),BoundsVisible,SignRect.X,SignRect.Y,SignRect.Z,SignRect.W,Distance);
        }
        return Check(TEXT("Visible target resolves to the correct state-specific action"),FindHillTarget(H)==Expected);
    };
    auto Capture=[&](const TCHAR* Name){if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))){
        UE_LOG(LogTemp,Display,TEXT("FC_HILL_RENDER_CAPTURE stage=%d view=%d moving=%d stableSeconds=%.3f file=%s"),R.Stage,(int32)HillView,bHillTransitioning,Now-R.ViewStableSince,Name);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ForestCamp")/Name,true,false);
    }};
    auto Sign=[&](FName Map)->AActor*{for(const auto& Binding:TravelSigns)if(Binding.LevelName==Map)return Binding.SignActor;return nullptr;};
    auto HasPayload=[&](){return Store&&Store->GetConstellations().ContainsByPredicate([](const FFCConstellation& Item){return Item.Id==TestId;});};
    auto FireSaved=[&](){return Session->Fuel==3&&Session->ColorName==TEXT("Violet")&&Session->FireColor.Equals(FLinearColor(.38,.035,1),.001f);};
    auto WaitView=[&](EFCHillView View){
        if(HillView==View&&!bHillTransitioning){
            // NullRHI keeps the original fast logic checks. Rendered review must
            // observe the final camera for two seconds before requesting an
            // asynchronous screenshot or measuring the next target rectangle.
            if(FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))return true;
            const ACameraActor* Expected=View==EFCHillView::Entry?HillEntryViewActor.Get():View==EFCHillView::Deck?HillDeckViewActor.Get():HillSkyViewActor.Get();
            const APlayerCameraManager* Manager=PC->PlayerCameraManager.Get();
            const bool Settled=IsValid(Expected)&&Expected->GetCameraComponent()&&Manager&&PC->GetViewTarget()==Expected
                &&Manager->GetCameraLocation().Equals(Expected->GetActorLocation(),.5)
                &&Manager->GetCameraRotation().Equals(Expected->GetActorRotation(),.1)
                &&FMath::IsNearlyEqual(Manager->GetFOVAngle(),Expected->GetCameraComponent()->FieldOfView,.1f);
            if(Settled){
                if(R.ViewStableSince<0){
                    R.ViewStableSince=Now;
                    UE_LOG(LogTemp,Display,TEXT("FC_HILL_RENDER_SETTLE stage=%d view=%d eye=%s facing=%s fov=%.2f"),R.Stage,(int32)View,*Manager->GetCameraLocation().ToString(),*Manager->GetCameraRotation().ToString(),Manager->GetFOVAngle());
                }
                if(Now-R.ViewStableSince>=2.0)return true;
            }else R.ViewStableSince=-1;
        }else R.ViewStableSince=-1;
        if(Now>R.Deadline)Check(TEXT("Requested Hill camera transition completes before timeout"),false);return false;
    };
    if(Now>R.Deadline){Check(TEXT("Hill journey stage completes before timeout"),false);return;}
    switch(R.Stage){
    case 0:
        if(Age<.5)return;
        if(!Check(TEXT("Hill journey starts in Base with Hill feature disabled"),bBaseCamp&&!bEnableHillExperience))return;
        if(!Check(TEXT("Constellation store and shared exhibition clock are present"),Store&&Clock&&Clock->bStarted))return;
        if(!Check(TEXT("Hill journey has a viewport with world rendering initially enabled"),Viewport&&!Viewport->bDisableWorldRendering))return;
        InitialWorldRenderingDisabled=Viewport->bDisableWorldRendering;
        {
            TArray<FString> Findings;const bool Passed=CheckSkyGeometry(Findings);
            for(const auto& Finding:Findings)TestCheck(TEXT("Sky geometry: ")+Finding,!Finding.StartsWith(TEXT("FAIL")));
            if(!Check(TEXT("Polar sky projection passes all aspect, phase and rigidity fixtures"),Passed))return;
        }
        {
            TArray<FString> Findings;const bool Passed=RunForestCampConstellationSelfTests(GetWorld(),Findings);
            for(const auto& Finding:Findings)TestCheck(TEXT("Constellation: ")+Finding,!Finding.StartsWith(TEXT("FAIL")));
            if(!Check(TEXT("Constellation schema, bounded storage, deduplication and persistence checks pass"),Passed))return;
        }
        InitialElapsed=Clock->GetElapsedSeconds();
        EnableOSCInput(false);Open();
        if(!Check(TEXT("Constellation receiving is independent of mouse hand mode"),bReceiveConstellationsOSC&&!bUseOSC))return;
        R.Client.Reset(UOSCManager::CreateOSCClient(TEXT("127.0.0.1"),OSCPort,TEXT("HillJourneyTest"),this));
        R.bSendConstellation=true;Go(1);return;
    case 1:
        if(!HasPayload())return;
        if(!Check(TEXT("Real UDP constellation message is stored while still in Base"),HasPayload()))return;
        R.bSendConstellation=false;R.Client.Reset();Open();if(!AimActor(0,SeatActor))return;Go(2);return;
    case 2:if(Age<.15)return;Grip(0);Go(3);return;
    case 3:
        if(!bSeated)return;
        if(!Check(TEXT("Base chair still requires a fresh open hand after seating"),IsHandAwaitingRelease(0)))return;
        Fuel=3;FireColor=FLinearColor(.38,.035,1);FireColorName=TEXT("Violet");SaveFireState();
        Open();if(!AimActor(0,Sign(TEXT("L_Hill"))))return;Go(4);return;
    case 4:if(Age<.2)return;Session->AutomationTravelStep=901;Grip(0);Go(5,SignHoldSeconds+4);return;
    case 5:return; // The real sign hold loads Hill and restarts this test there.
    case 100:
        if(Age<.5)return;
        if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))&&!WaitView(EFCHillView::Entry))return;
        if(!Check(TEXT("Actual Base sign opens final L_Hill Entry without seating"),GetWorld()->GetMapName().Contains(TEXT("L_Hill"))&&bEnableHillExperience&&bHillInitialized&&!bSeated&&HillView==EFCHillView::Entry))return;
        if(!Check(TEXT("Hill Entry allows Base return and retains fire, clock and received constellation"),CanTravelTo(TEXT("L_BaseCamp"))&&FireSaved()&&Clock&&Clock->GetElapsedSeconds()>=InitialElapsed&&HasPayload()))return;
        if(!Check(TEXT("Hill Entry preserves the prior viewport world-rendering state"),Viewport&&Viewport->bDisableWorldRendering==InitialWorldRenderingDisabled))return;
        Capture(TEXT("HillReview_01_Entry.png"));
        if(!HillTarget(0,HillDeckTarget,0,true))return;Grip(0);Go(101,HillHoldSeconds+4);return;
    case 101:
        if(Age<HillHoldSeconds+.2)return;
        if(!Check(TEXT("Carried fist cannot leave the Hill entry"),HillView==EFCHillView::Entry&&IsHandAwaitingRelease(0)&&HillSelectionProgress==0))return;
        EnableOSCInput(true);R.bPumpHands=false;R.Closed[0]=false;
        R.Client.Reset(UOSCManager::CreateOSCClient(TEXT("127.0.0.1"),OSCPort,TEXT("HillSplitHandTest"),this));
        R.bSendSplitHand=true;R.PendingTrackingPacket=0;Go(1001);return;
    case 1001:
        if(Age<.3)return;
        if(!Check(TEXT("Real split OSC tracked=0 survives position and open-grip packets"),bUseOSC&&!Hands[0].bTracked&&IsHandAwaitingRelease(0)&&HillSelectionProgress==0))return;
        R.Closed[0]=true;Go(1002,HillHoldSeconds+4);return;
    case 1002:
        if(Age<HillHoldSeconds+.2)return;
        if(!Check(TEXT("Split OSC cannot trigger Hill selection until explicit tracking recovery"),!Hands[0].bTracked&&HillView==EFCHillView::Entry&&HillSelectionProgress==0))return;
        R.PendingTrackingPacket=1;Go(1003);return;
    case 1003:
        if(Age<.3)return;
        if(!Check(TEXT("Explicit bool tracking recovery with an int grip still requires open"),Hands[0].bTracked&&Hands[0].bGrip&&IsHandAwaitingRelease(0)&&HillView==EFCHillView::Entry&&HillSelectionProgress==0))return;
        R.bSendSplitHand=false;
        // Isolate invalid-packet handling from the ordinary tracking timeout,
        // including slow rendered frames; restore the setting before resuming.
        R.SavedTrackingTimeout=TrackingTimeout;TrackingTimeout=FMath::Max(TrackingTimeout,3.f);R.bInvalidProbeTimeoutOverride=true;
        Go(10030);return;
    case 10030:
        if(Age<.15)return; // Let the final valid split packets drain first.
        R.InvalidProbeLastSampleTime=Hands[0].LastSampleTime;R.InvalidProbeSample=Hands[0].Sample;
        for(float Invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
            for(const TCHAR* Suffix:{TEXT("/grip"),TEXT("/tracked")}){
                FOSCMessage Message;Message.SetAddress(FOSCAddress(LeftOSCAddress+Suffix));UOSCManager::AddFloat(Message,Invalid);R.Client->SendOSCMessage(Message);
            }
            for(bool InvalidGrip:{true,false}){
                FOSCMessage Message;Message.SetAddress(FOSCAddress(LeftOSCAddress));
                UOSCManager::AddFloat(Message,.17f);UOSCManager::AddFloat(Message,.81f);UOSCManager::AddFloat(Message,.4f);
                if(InvalidGrip){UOSCManager::AddFloat(Message,Invalid);UOSCManager::AddBool(Message,false);}
                else {UOSCManager::AddBool(Message,false);UOSCManager::AddFloat(Message,Invalid);}
                R.Client->SendOSCMessage(Message);
            }
        }
        Go(10031);return;
    case 10031:
        if(Age<.3)return;
        if(!Check(TEXT("Real UDP NaN/Inf split and packed optional fields cannot refresh or alter the hand"),Hands[0].LastSampleTime==R.InvalidProbeLastSampleTime&&Hands[0].Sample.Equals(R.InvalidProbeSample,.000001)&&Hands[0].bTracked&&Hands[0].bGrip&&OSCTrackedState[0]))return;
        if(!Check(TEXT("Invalid OSC grip/tracked never unlocks the fresh-open gate or starts selection"),IsHandAwaitingRelease(0)&&HillSelectionProgress==0&&HillView==EFCHillView::Entry))return;
        TrackingTimeout=R.SavedTrackingTimeout;R.bInvalidProbeTimeoutOverride=false;
        R.bSendMixedHand=true;R.NextPacket=Now;
        {
            FOSCMessage Empty;Empty.SetAddress(FOSCAddress(TEXT("/forestcamp/constellation")));R.Client->SendOSCMessage(Empty);
            FOSCMessage WrongType;WrongType.SetAddress(FOSCAddress(TEXT("/forestcamp/constellation")));
            UOSCManager::AddInt32(WrongType,7);UOSCManager::AddString(WrongType,Payload.Replace(*TestId,TEXT("hill-invalid-first-arg")));R.Client->SendOSCMessage(WrongType);
        }
        Go(1004);return;
    case 1004:
        if(Age<.3)return;
        if(!Check(TEXT("Real packed float/int/bool OSC keeps argument order and accepts explicit open"),Hands[0].bTracked&&!Hands[0].bGrip&&!IsHandAwaitingRelease(0)&&Hands[0].Sample.Equals(FVector(.25,0,.3),.001)))return;
        if(!Check(TEXT("Empty or non-string first constellation arguments cannot create a record"),Store&&!Store->GetConstellations().ContainsByPredicate([](const FFCConstellation& Item){return Item.Id==TEXT("hill-invalid-first-arg");})))return;
        R.bSendMixedHand=false;R.Client.Reset();R.bPumpHands=true;EnableOSCInput(false);
        Open();Go(102);return;
    case 102:if(Age<.15)return;Grip(0);Go(103);return;
    case 103:
        if(Age<HillHoldSeconds*.60)return;
        if(!Check(TEXT("First hand starts a partial deck hold"),HillView==EFCHillView::Entry&&HillSelectionProgress>.1f&&HillSelectionProgress<.9f))return;
        Hand(0,R.Samples[0],false);Hand(1,R.Samples[0],false);Grip(1);Go(104);return;
    case 104:
        if(Age<HillHoldSeconds*.60)return;
        if(!Check(TEXT("Switching hands cannot combine partial Hill holds"),HillView==EFCHillView::Entry&&PendingHillHand==1&&HillSelectionProgress<.9f))return;
        Hand(1,R.Samples[1],true,false);Go(105);return;
    case 105:
        if(Age<.15)return;
        if(!Check(TEXT("Lost tracking cancels the Hill hold and raises the release gate"),HillSelectionProgress==0&&IsHandAwaitingRelease(1)))return;
        Hand(1,R.Samples[1],true,true);Go(106,HillHoldSeconds+4);return;
    case 106:
        if(Age<HillHoldSeconds+.2)return;
        if(!Check(TEXT("Reconnection with a closed hand cannot resume the interrupted action"),HillView==EFCHillView::Entry&&HillSelectionProgress==0))return;
        Open();Go(107);return;
    case 107:if(Age<.15)return;Grip(1);Go(108,HillHoldSeconds+HillTransitionSeconds+4);return;
    case 108:
        if(!WaitView(EFCHillView::Deck))return;
        if(!Check(TEXT("Deck navigation disables Base travel and requires release after the blend"),!CanTravelTo(TEXT("L_BaseCamp"))&&IsHandAwaitingRelease(1)&&!bSeated))return;
        DeckView=FTransform(PC->PlayerCameraManager->GetCameraRotation(),PC->PlayerCameraManager->GetCameraLocation());DeckFOV=PC->PlayerCameraManager->GetFOVAngle();
        Capture(TEXT("HillReview_02_Deck.png"));
        if(!HillTarget(1,HillTelescopeTarget,1,true))return;
        Grip(1);Go(109,HillHoldSeconds+4);return;
    case 109:
        if(Age<HillHoldSeconds+.2)return;
        if(!Check(TEXT("A carried deck-selection fist cannot also select the telescope"),HillView==EFCHillView::Deck&&HillSelectionProgress==0))return;
        Open();Go(1095);return;
    case 1095:if(Age<.15)return;Grip(1);Go(1096);return;
    case 1096:
        if(Age<HillHoldSeconds*.35)return;
        if(!Check(TEXT("Telescope hold has partial progress before an input-mode change"),HillView==EFCHillView::Deck&&HillSelectionProgress>.1f))return;
        EnableOSCInput(false);
        if(!Check(TEXT("Input-mode selection cancels partial Hill progress without changing the view"),HillView==EFCHillView::Deck&&HillSelectionProgress==0&&IsHandAwaitingRelease(1)))return;
        Open();Go(110);return;
    case 110:if(Age<.15)return;Grip(1);Go(111,HillHoldSeconds+HillTransitionSeconds+4);return;
    case 111:
        if(!WaitView(EFCHillView::Sky))return;
        if(!Check(TEXT("Sky uses a broad authored view and forbids Base/scene travel"),PC->PlayerCameraManager->GetFOVAngle()>=70&&!CanTravelTo(TEXT("L_BaseCamp"))&&FindSign(0)==INDEX_NONE))return;
        if(!Check(TEXT("Sky suppresses world geometry rendering while preserving the viewport for HUD"),bHillSuppressWorldRendering&&Viewport&&Viewport->bDisableWorldRendering))return;
        {
            const FVector4 Rect=HillReturnScreenRect;
            if(!Check(TEXT("Saved Hill return target is a small upper-left screen area"),Rect.X>=0&&Rect.Y>=0&&Rect.Z<=.25&&Rect.W<=.30&&Rect.Z-Rect.X>.02&&Rect.W-Rect.Y>.02))return;
            const double CX=(Rect.X+Rect.Z)*.5,CY=(Rect.Y+Rect.W)*.5,Inset=.001;
            const FVector Inside[]={FVector(CX,CY,.3),FVector(Rect.X+Inset,Rect.Y+Inset,.3),FVector(Rect.Z-Inset,Rect.Y+Inset,.3),FVector(Rect.X+Inset,Rect.W-Inset,.3),FVector(Rect.Z-Inset,Rect.W-Inset,.3)};
            bool InsideMatches=true;
            for(const FVector& Point:Inside){Hand(0,Point,false);InsideMatches&=FindHillTarget(0)==3;}
            if(!Check(TEXT("Upper-left return constellation center and all four inset corners select Deck"),InsideMatches))return;
            const FVector Outside[]={FVector(Rect.X-Inset,CY,.3),FVector(Rect.Z+Inset,CY,.3),FVector(CX,Rect.Y-Inset,.3),FVector(CX,Rect.W+Inset,.3),FVector(.88,.30,.3),FVector(HillPolarisScreenPosition.X,HillPolarisScreenPosition.Y,.3)};
            bool OutsideRejected=true;
            for(const FVector& Point:Outside){Hand(0,Point,false);OutsideRejected&=FindHillTarget(0)==INDEX_NONE;}
            if(!Check(TEXT("Return target rejects every outside edge, old right-hand arrow position and Polaris"),OutsideRejected))return;
        }
        Capture(TEXT("HillReview_03_Sky.png"));
        Hand(0,FVector(.5,.5,.3),false);
        if(!Check(TEXT("Sky cannot select deck, telescope or stairs through the background"),FindHillTarget(0)==INDEX_NONE))return;
        Hand(1,FVector((HillReturnScreenRect.X+HillReturnScreenRect.Z)*.5,(HillReturnScreenRect.Y+HillReturnScreenRect.W)*.5,.3),true);
        Go(112,HillHoldSeconds+4);return;
    case 112:
        if(Age<HillHoldSeconds+.2)return;
        if(!Check(TEXT("Sky return also requires an explicit new open hand"),HillView==EFCHillView::Sky&&HillSelectionProgress==0&&IsHandAwaitingRelease(1)))return;
        Open();Go(113);return;
    case 113:if(Age<.15)return;Grip(1);Go(114,HillHoldSeconds+HillTransitionSeconds+4);return;
    case 114:
        if(!WaitView(EFCHillView::Deck))return;
        if(!Check(TEXT("Red return constellation restores the exact previous Deck eye, rotation and FOV"),PC->PlayerCameraManager->GetCameraLocation().Equals(DeckView.GetLocation(),.5)&&PC->PlayerCameraManager->GetCameraRotation().Equals(DeckView.Rotator(),.1)&&FMath::IsNearlyEqual(PC->PlayerCameraManager->GetFOVAngle(),DeckFOV,.1f)))return;
        if(!Check(TEXT("Sky-to-Deck restores the viewport's previous world-rendering state"),Viewport&&Viewport->bDisableWorldRendering==InitialWorldRenderingDisabled))return;
        Open();if(!HillTarget(0,HillStairsTarget,2))return;Go(115);return;
    case 115:if(Age<.15)return;Grip(0);Go(116,HillHoldSeconds+HillTransitionSeconds+4);return;
    case 116:
        if(!WaitView(EFCHillView::Entry))return;
        if(!Check(TEXT("Stairs restore Hill Entry while shared fire and constellation remain intact"),CanTravelTo(TEXT("L_BaseCamp"))&&FireSaved()&&HasPayload()))return;
        if(!Check(TEXT("Returned Hill Entry still renders the original world"),Viewport&&Viewport->bDisableWorldRendering==InitialWorldRenderingDisabled))return;
        // Re-enter with real hand holds, then use the same API as E. This covers
        // the direct Sky-to-Entry restoration path independently of Deck return.
        Open();if(!HillTarget(0,HillDeckTarget,0))return;Go(1161);return;
    case 1161:if(Age<.15)return;Grip(0);Go(1162,HillHoldSeconds+HillTransitionSeconds+4);return;
    case 1162:
        if(!WaitView(EFCHillView::Deck))return;
        Open();if(!HillTarget(0,HillTelescopeTarget,1))return;Go(1163);return;
    case 1163:if(Age<.15)return;Grip(0);Go(1164,HillHoldSeconds+HillTransitionSeconds+4);return;
    case 1164:
        if(!WaitView(EFCHillView::Sky))return;
        if(!Check(TEXT("A second Sky entry suppresses world rendering without resetting the shared clock"),Viewport&&Viewport->bDisableWorldRendering&&Clock&&Clock->GetElapsedSeconds()>=InitialElapsed))return;
        ReturnHillToEntry();Go(1165,HillTransitionSeconds+4);return;
    case 1165:
        if(!WaitView(EFCHillView::Entry))return;
        if(!Check(TEXT("E's direct Sky-to-Entry API restores world rendering and fresh-open gating"),Viewport&&Viewport->bDisableWorldRendering==InitialWorldRenderingDisabled&&IsHandAwaitingRelease(0)&&CanTravelTo(TEXT("L_BaseCamp"))))return;
        Open();if(!AimActor(0,Sign(TEXT("L_BaseCamp"))))return;Go(117);return;
    case 117:if(Age<.15)return;Session->AutomationTravelStep=902;Grip(0);Go(118,SignHoldSeconds+4);return;
    case 118:return;
    case 200:
        if(Age<.8)return;
        if(!Check(TEXT("Actual Hill entry sign returns to BaseCamp"),bBaseCamp&&GetWorld()->GetMapName().Contains(TEXT("L_BaseCamp"))))return;
        if(!Check(TEXT("Hill round trip preserves the actual Base fire color and fuel"),FireSaved()&&Fuel==3&&FireColorName==TEXT("Violet")&&FireColor.Equals(Session->FireColor,.001f)))return;
        if(!Check(TEXT("Hill round trip preserves saved constellation and exhibition clock"),HasPayload()&&Clock&&Clock->GetElapsedSeconds()>=InitialElapsed))return;
        if(!Check(TEXT("Base returns standing with a fresh input gate and original mouse mode"),!bSeated&&IsHandAwaitingRelease(0)&&!bUseOSC))return;
        if(!Check(TEXT("Actual OpenLevel back to Base retains normal world rendering after Hill cleanup"),Viewport&&Viewport->bDisableWorldRendering==InitialWorldRenderingDisabled))return;
        End();return;
    default:Check(TEXT("Hill journey stage is recognized"),false);return;
    }
}
