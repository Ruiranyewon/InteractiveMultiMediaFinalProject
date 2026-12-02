#include "ForestCampInteraction.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Particles/ParticleSystemComponent.h"
#include "UnrealClient.h"

namespace ForestCampReturnTests
{
struct FRun
{
    int32 Stage=0,Sign=INDEX_NONE,ReviewFrames=0,PriorityItem=INDEX_NONE;
    double StageStart=0,Deadline=0,Started=0;
    bool bReview=false,bSignCaptured=false,bFinalCaptured=false;
    bool bBaseHoldChecked=false,bPrioritySwitch=false,bPriorityChecked=false;
    FVector Samples[2]={FVector(.5,.5,.3),FVector(.75,.5,.3)};
    bool Closed[2]={true,true},Tracked[2]={true,true};
    TArray<int32> PickupIndices;
};
TMap<TWeakObjectPtr<AForestCampInteractionDirector>,FRun> Runs;
void Capture(const TCHAR* Name)
{
    if(FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))return;
    const FString Directory=FPaths::ProjectSavedDir()/TEXT("ForestCamp");IFileManager::Get().MakeDirectory(*Directory,true);
    FScreenshotRequest::RequestScreenshot(Directory/Name,true,false);
}
void Finish(UFCSessionState* Session,const FString& Map)
{
    FString Json=FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"final_map\": \"%s\",\n  \"fuel\": %d,\n  \"color\": \"%s\",\n  \"checks\": [\n"),Session->AutomationFailures==0?TEXT("true"):TEXT("false"),Session->AutomationFailures,*Map,Session->Fuel,*Session->ColorName);
    for(int32 I=0;I<Session->AutomationResults.Num();++I)Json+=TEXT("    \"")+Session->AutomationResults[I].Replace(TEXT("\\"),TEXT("\\\\")).Replace(TEXT("\""),TEXT("\\\""))+TEXT("\"")+(I+1<Session->AutomationResults.Num()?TEXT(",\n"):TEXT("\n"));
    Json+=TEXT("  ]\n}\n");const FString Path=FPaths::ProjectSavedDir()/TEXT("ForestCamp/return_selftest.json");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);FFileHelper::SaveStringToFile(Json,*Path);
    UE_LOG(LogTemp,Display,TEXT("FC_RETURN_TEST_COMPLETE failures=%d file=%s"),Session->AutomationFailures,*Path);FPlatformMisc::RequestExit(false);
}
}

void AForestCampInteractionDirector::StartReturnTest()
{
    if(!PC||!Player||!GetGameInstance())return;
    for(auto It=ForestCampReturnTests::Runs.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    auto& R=ForestCampReturnTests::Runs.FindOrAdd(this);auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    const int32 Step=Session->AutomationTravelStep;
    if(Step==0&&bBaseCamp){Session->AutomationFailures=0;Session->AutomationResults.Reset();}
    R.Stage=Step==710?100:Step==711?200:Step==712?300:Step==713?400:0;
    R.Started=R.StageStart=GetWorld()->GetTimeSeconds();R.Deadline=R.Started+6;
    R.bReview=FParse::Param(FCommandLine::Get(),TEXT("ForestCampReturnReview"))&&!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"));
    if(R.bReview&&!bBaseCamp)SignHoldSeconds=1.8f;
    bReturnTestRunning=true;
    const bool ExpectedLake=Step==710||Step==712;
    if(ExpectedLake?bBaseCamp:!bBaseCamp){TestCheck(TEXT("Return regression arrives in its expected level"),false);bReturnTestRunning=false;ForestCampReturnTests::Finish(Session,GetWorld()->GetMapName());return;}
    UE_LOG(LogTemp,Display,TEXT("FC_RETURN_TEST_START map=%s step=%d"),*GetWorld()->GetMapName(),Step);
}

void AForestCampInteractionDirector::TickReturnTest(float Dt)
{
    if(!PC||!Player||!GetGameInstance())return;
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();auto& R=ForestCampReturnTests::Runs.FindOrAdd(this);
    const double Now=GetWorld()->GetTimeSeconds(),Elapsed=Now-R.StageStart;
    for(int32 H=0;H<2;++H)SubmitHandSample(H,R.Samples[H].X,R.Samples[H].Y,R.Samples[H].Z,R.Closed[H],R.Tracked[H]);
    if(bEnableLakeFishing&&!bBaseCamp)SubmitRodSample(0,0,0,true);
    auto Finish=[&](){bReturnTestRunning=false;ForestCampReturnTests::Finish(Session,GetWorld()->GetMapName());};
    auto Check=[&](const FString& Name,bool Passed){TestCheck(Name,Passed);if(!Passed)Finish();return Passed;};
    auto Go=[&](int32 Stage,double Timeout=6){R.Stage=Stage;R.StageStart=Now;R.Deadline=Now+Timeout;};
    auto SetHand=[&](int32 H,const FVector& Sample,bool Closed,bool Tracked=true){R.Samples[H]=Sample;R.Closed[H]=Closed;R.Tracked[H]=Tracked;SubmitHandSample(H,Sample.X,Sample.Y,Sample.Z,Closed,Tracked);};
    auto Open=[&](){for(int32 H=0;H<2;++H)SetHand(H,R.Samples[H],false,true);};
    auto Grip=[&](int32 H){SetHand(H,R.Samples[H],true,true);};
    auto Center=[](AActor* Actor){FVector C=FVector::ZeroVector,E;if(Actor)Actor->GetActorBounds(false,C,E);return C;};
    auto Aim=[&](int32 H,const FVector& Target,bool Closed){TestHandAtWorld(H,Target,Closed);R.Samples[H]=Hands[H].Sample;R.Closed[H]=Closed;R.Tracked[H]=true;};
    auto FindDestination=[&](FName Map)->int32{for(int32 I=0;I<TravelSigns.Num();++I)if(TravelSigns[I].LevelName==Map&&IsValid(TravelSigns[I].SignActor))return I;return INDEX_NONE;};
    auto Chair=[&](){if(!Check(TEXT("Chair reference is valid for hand selection"),IsValid(SeatActor)))return false;Open();Aim(0,Center(SeatActor),false);return true;};
    auto FireState=[&](){return Session->Fuel==3&&Session->ColorName==TEXT("Violet")&&Session->FireColor.Equals(FLinearColor(.38,.035,1),.001f);};
    auto CheckBaseFire=[&](){
        return Check(TEXT("Actual Base fire restores three logs and Violet color"),bBaseCamp&&Fuel==3&&FireColorName==TEXT("Violet")&&FireColor.Equals(FLinearColor(.38,.035,1),.001f)&&FireState())
            &&Check(TEXT("Restored fire uses the three-log size"),FireParticles&&FMath::IsNearlyEqual(CurrentFireScale,InitialFireScale+FireScalePerLog*3,.025f)&&FireParticles->GetComponentScale().Equals(FVector(CurrentFireScale),.005))
            &&Check(TEXT("Restored fire effect remains assigned and active when rendered"),FireTemplate&&FireTintMaterial&&FireParticles&&(FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))||FireParticles->IsActive()));
    };
    auto WaitSeated=[&](){if(bSeated)return true;if(Now>R.Deadline)Check(TEXT("Hand hold seats the player before timeout"),false);return false;};
    auto Sign=[&](FName Map,bool Closed,bool OffCenter){
        R.Sign=FindDestination(Map);if(!Check(TEXT("Required destination sign is assigned"),R.Sign!=INDEX_NONE))return false;
        AActor* Actor=TravelSigns[R.Sign].SignActor;
        const bool NaturalBase=bBaseCamp&&bSeated;
        if(NaturalBase){
            // Restore the authored seat view after the fire-pickup test. Never aim
            // toward the sign: the same visible arrow must work without RMB/look.
            PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();PC->PlayerCameraManager->UpdateCamera(0);
        }
        if(NaturalBase||(!bBaseCamp&&bEnableLakeFishing&&!bSeated&&LakeFishingState==ELakeFishingState::EntryView)){
            PC->PlayerCameraManager->UpdateCamera(0);
            FVector2D Screen;int32 W=0,H=0;PC->GetViewportSize(W,H);const FVector Target=Center(Actor);
            if(!Check(NaturalBase?TEXT("Lake arrow is visible from the authored Base seated view without aiming the camera"):TEXT("Base sign is visible from the natural Lake entry camera"),W>0&&H>0&&Project(Target,Screen)&&Screen.X>=0&&Screen.X<=W&&Screen.Y>=0&&Screen.Y<=H))return false;
            const float Depth=NaturalBase?.3f:(FVector::Dist(Target,PC->PlayerCameraManager->GetCameraLocation())-MinimumReach)/(MaximumReach-MinimumReach);
            SetHand(0,FVector(Screen.X/W,Screen.Y/H,Depth),Closed);
        }else Aim(0,Center(Actor),Closed);
        if(OffCenter||NaturalBase){
            FVector C,E;Actor->GetActorBounds(false,C,E);FVector2D Min(1e10,1e10),Max(-1e10,-1e10);
            int32 Count=0,W=0,H=0;PC->GetViewportSize(W,H);
            for(int32 Corner=0;Corner<8;++Corner){FVector2D S;if(Project(C+E*FVector((Corner&1)?1:-1,(Corner&2)?1:-1,(Corner&4)?1:-1),S)){Min.X=FMath::Min(Min.X,S.X);Min.Y=FMath::Min(Min.Y,S.Y);Max.X=FMath::Max(Max.X,S.X);Max.Y=FMath::Max(Max.Y,S.Y);++Count;}}
            if(!Check(TEXT("Visible arrow bounds support an interior edge selection"),Count>=4&&W>0&&H>0))return false;
            // The same arrow can be partially clipped in a tall embedded PIE view.
            // Choose a visible point reachable by the real mouse's .02--.98 range.
            const FVector2D VisibleMin(FMath::Max(Min.X,W*.02),FMath::Max(Min.Y,H*.02));
            const FVector2D VisibleMax(FMath::Min(Max.X,W*.98),FMath::Min(Max.Y,H*.98));
            if(!Check(TEXT("Arrow has a nonempty visible intersection inside the mouse range"),VisibleMax.X>VisibleMin.X&&VisibleMax.Y>VisibleMin.Y))return false;
            // In Base's +Y-facing seat view the Lake arrow tip projects to the left.
            const FVector2D Point(FMath::Lerp(VisibleMin.X,VisibleMax.X,NaturalBase?.12:.82),FMath::Lerp(VisibleMin.Y,VisibleMax.Y,.5));
            if(!Check(TEXT("Arrow interior target stays inside the visible viewport"),Point.X>=0&&Point.X<=W&&Point.Y>=0&&Point.Y<=H))return false;
            SetHand(0,FVector(Point.X/W,Point.Y/H,NaturalBase?.3:R.Samples[0].Z),Closed);
            const int32 Hit=FindSign(0);
            const TCHAR* Reason=!CanTravelTo(Map)?TEXT("state_gate"):!Hands[0].bTracked?TEXT("untracked"):IsHandAwaitingRelease(0)?TEXT("needs_open"):Hands[0].HeldItem!=INDEX_NONE?TEXT("holding_item"):Hit!=R.Sign?TEXT("target_miss"):!Closed?TEXT("hover_open"):TEXT("eligible_hold");
            UE_LOG(LogTemp,Display,TEXT("FC_RETURN_SIGN_TARGET map=%s stage=%d viewport=%dx%d pixel=(%.2f,%.2f) depth=%.3f expected=%d hit=%d reason=%s nearbyPickup=%d held=%d facing=%s"),*GetWorld()->GetMapName(),R.Stage,W,H,Point.X,Point.Y,Hands[0].Sample.Z,R.Sign,Hit,Reason,FindNearbyItem(0),Hands[0].HeldItem,*PC->GetControlRotation().ToString());
            if(!Check(NaturalBase?TEXT("Natural seated Lake arrow tip resolves with default mouse depth 0.3"):TEXT("Off-center arrow point resolves to the Base sign"),FindSign(0)==R.Sign&&(!NaturalBase||FMath::IsNearlyEqual(Hands[0].Sample.Z,.3,.0001))))return false;
            if(NaturalBase&&!Check(TEXT("Selecting the Base arrow leaves SeatFacing and the seated eye unchanged"),PC->GetControlRotation().Equals(SeatFacing,.01)&&FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),SeatEye)<5))return false;
        }
        return true;
    };
    if(bBaseCamp&&bSeated&&(R.Stage==28||R.Stage==204)){
        if(R.bPrioritySwitch&&!R.bPriorityChecked){
            if(!Check(TEXT("A quick powder-to-sign grip cannot pick up the powder with its lagging 3D hand"),Hands[0].HeldItem==INDEX_NONE&&FindSign(0)==R.Sign))return;
            R.bPriorityChecked=true;
        }
        if(!R.bBaseHoldChecked&&TravelProgress>.2f&&TravelProgress<.9f){
            if(!Check(TEXT("Natural Base arrow hold progresses without holding an item or turning the camera"),Hands[0].HeldItem==INDEX_NONE&&PC->GetControlRotation().Equals(SeatFacing,.01)&&FMath::IsNearlyEqual(Hands[0].Sample.Z,.3,.0001)))return;
            R.bBaseHoldChecked=true;
            if(R.bReview)ForestCampReturnTests::Capture(Session->AutomationTravelStep==710?TEXT("ReturnReview_04_BaseOutboundTip.png"):TEXT("ReturnReview_05_BasePowderToSign.png"));
        }
    }
    if(R.bReview&&!bBaseCamp&&!bSeated&&LakeFishingState==ELakeFishingState::EntryView&&TravelProgress>.3f&&TravelProgress<.95f&&!R.bSignCaptured){
        ForestCampReturnTests::Capture(Session->AutomationTravelStep==713?TEXT("ReturnReview_02_AfterStopBaseHold.png"):TEXT("ReturnReview_01_LakeEntryBaseHold.png"));R.bSignCaptured=true;
    }
    if(Now-R.Started>90){Check(TEXT("Return regression completes this level within its watchdog"),false);return;}

    if(R.Stage>=10&&R.Stage<=25){
        const int32 Round=(R.Stage-10)/4,Phase=(R.Stage-10)%4,Item=R.PickupIndices[Round];
        if(Phase==0){Open();Aim(0,Center(Items[Item].SourceActor),false);Go(R.Stage+1);return;}
        if(Phase==1){if(Elapsed<.25)return;Grip(0);Go(R.Stage+1);return;}
        if(Phase==2){if(Elapsed<.25)return;if(!Check(TEXT("A real hand grip holds ")+Items[Item].DisplayName,Hands[0].HeldItem==Item))return;Aim(0,FirePosition+FVector(0,0,55),true);Go(R.Stage+1);return;}
        if(Elapsed<.55)return;Open();Go(R.Stage+1);return;
    }
    switch(R.Stage){
    case 0:
        if(Elapsed<.8)return;
        if(!Check(TEXT("Return regression starts at BaseCamp"),bBaseCamp&&!bSeated&&Session->AutomationTravelStep==0))return;
        if(!Check(TEXT("Existing Base Blueprint instance keeps interaction target outlines hidden by default"),!bShowInteractionDebug))return;
        ResetCamp();Open();if(!Check(TEXT("Base standing travel remains forbidden"),!CanTravelTo(TEXT("L_Lake"))))return;
        if(!Sign(TEXT("L_Lake"),false,false))return;Go(1);return;
    case 1:if(Elapsed<.2)return;Grip(0);Go(2);return;
    case 2:
        if(Elapsed<SignHoldSeconds+.2)return;
        if(!Check(TEXT("Standing Base sign hold cannot travel"),!bSeated&&!bTravelling&&TravelProgress==0))return;
        if(!Chair())return;Go(3);return;
    case 3:if(Elapsed<.2)return;Grip(0);Go(4);return;
    case 4:
        if(!WaitSeated())return;Open();
        for(int32 I=0;I<Items.Num()&&R.PickupIndices.Num()<3;++I)if(Items[I].Kind==EFCItemKind::Firewood&&IsValid(Items[I].SourceActor))R.PickupIndices.Add(I);
        for(int32 I=0;I<Items.Num();++I)if(Items[I].Kind==EFCItemKind::VioletPowder&&IsValid(Items[I].SourceActor)){R.PickupIndices.Add(I);break;}
        if(!Check(TEXT("Three wood sources and Violet powder are assigned"),R.PickupIndices.Num()==4))return;Go(10);return;
    case 26:
        if(Elapsed<1.3)return;if(!CheckBaseFire())return;
        if(!Sign(TEXT("L_Lake"),false,false))return;Go(27);return;
    case 27:if(Elapsed<.2)return;Session->AutomationTravelStep=710;Grip(0);Go(28,SignHoldSeconds+3);return;
    case 28:if(Now>R.Deadline)Check(TEXT("Base sign completes the first actual Lake transition"),false);return;

    case 100:
        if(Elapsed<.8)return;
        if(!Check(TEXT("First Lake arrival is standing at EntryView with the original Base fire saved"),!bSeated&&LakeFishingState==ELakeFishingState::EntryView&&FireState()))return;
        if(!Check(TEXT("Lake Entry allows only the Base return destination"),CanTravelTo(TEXT("L_BaseCamp"))&&!CanTravelTo(TEXT("L_Hill_Test"))))return;
        if(!Sign(TEXT("L_BaseCamp"),true,false))return;Go(101);return;
    case 101:
        if(Elapsed<SignHoldSeconds+.2)return;
        if(!Check(TEXT("Carried fist cannot activate the entry return sign"),!bTravelling&&TravelProgress==0&&IsHandAwaitingRelease(0)))return;
        Open();if(!Sign(TEXT("L_BaseCamp"),false,true))return;SetHand(1,R.Samples[0],false);Go(102);return;
    case 102:if(Elapsed<.2)return;Grip(0);Go(103);return;
    case 103:
        if(Elapsed<SignHoldSeconds*.6)return;
        if(!Check(TEXT("First hand starts a visible entry return hold"),TravelProgress>.35f&&TravelProgress<1))return;
        SetHand(0,R.Samples[0],false);Grip(1);Go(104);return;
    case 104:
        if(Elapsed<SignHoldSeconds*.6)return;
        if(!Check(TEXT("Switching hands cannot combine two partial return holds"),!bTravelling&&TravelProgress>0&&TravelProgress<.8f))return;
        Open();Go(105);return;
    case 105:if(Elapsed<.15)return;Grip(0);Go(106);return;
    case 106:if(Elapsed<SignHoldSeconds*.35)return;SetHand(0,R.Samples[0],true,false);Go(107);return;
    case 107:
        if(Elapsed<.15)return;
        if(!Check(TEXT("Tracking loss cancels the return hold and requires a new open hand"),TravelProgress==0&&!bTravelling&&IsHandAwaitingRelease(0)))return;
        SetHand(0,R.Samples[0],true,true);Go(108);return;
    case 108:
        if(Elapsed<SignHoldSeconds+.2)return;
        if(!Check(TEXT("Closed-hand reconnection cannot resume an interrupted return hold"),!bTravelling&&TravelProgress==0&&IsHandAwaitingRelease(0)))return;
        Open();if(!Sign(TEXT("L_BaseCamp"),false,true))return;R.bSignCaptured=false;Go(109);return;
    case 109:if(Elapsed<.2)return;Session->AutomationTravelStep=711;Grip(0);Go(110,SignHoldSeconds+3);return;
    case 110:if(Now>R.Deadline)Check(TEXT("Off-center entry arrow hold completes the actual Base return"),false);return;

    case 200:
        if(Elapsed<1.3)return;if(!CheckBaseFire())return;
        if(!Check(TEXT("First standing-entry return reached BaseCamp"),GetWorld()->GetMapName().Contains(TEXT("L_BaseCamp"))))return;
        if(!Chair())return;Go(201);return;
    case 201:if(Elapsed<.2)return;Grip(0);Go(202);return;
    case 202:{
        if(!WaitSeated())return;Open();
        PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();PC->PlayerCameraManager->UpdateCamera(0);
        for(int32 I=0;I<Items.Num();++I)if(Items[I].Kind==EFCItemKind::TealPowder&&IsValid(Items[I].SourceActor)){R.PriorityItem=I;break;}
        if(!Check(TEXT("A restored powder is available for the quick sign-selection regression"),Items.IsValidIndex(R.PriorityItem)))return;
        const FVector Target=Center(Items[R.PriorityItem].SourceActor);FVector2D Screen;int32 W=0,H=0;PC->GetViewportSize(W,H);
        if(!Check(TEXT("Powder hover projects in the unchanged seated Base view"),W>0&&H>0&&Project(Target,Screen)&&Screen.X>=0&&Screen.X<=W&&Screen.Y>=0&&Screen.Y<=H))return;
        const float Depth=(FVector::Dist(Target,PC->PlayerCameraManager->GetCameraLocation())-MinimumReach)/(MaximumReach-MinimumReach);
        SetHand(0,FVector(Screen.X/W,Screen.Y/H,Depth),false);Go(203);return;
    }
    case 203:
        if(Elapsed<.3)return;
        if(!Check(TEXT("Open hand actually hovers within powder pickup range before moving to the sign"),Hands[0].HeldItem==INDEX_NONE&&!IsHandAwaitingRelease(0)&&FindNearbyItem(0)==R.PriorityItem))return;
        if(!Sign(TEXT("L_Lake"),true,false))return;
        if(!Check(TEXT("Immediate sign grip is sampled while its 3D hand still remains near the powder"),Hands[0].bGrip&&FindNearbyItem(0)==R.PriorityItem))return;
        R.bPrioritySwitch=true;Session->AutomationTravelStep=712;Go(204,SignHoldSeconds+3);return;
    case 204:if(Now>R.Deadline)Check(TEXT("Base sign completes the second actual Lake transition"),false);return;

    case 300:
        if(Elapsed<.8)return;if(!Check(TEXT("Second Lake arrival preserves Violet and three logs"),FireState()&&!bSeated&&LakeFishingState==ELakeFishingState::EntryView))return;
        BiteWaitSeconds=3;BiteWindowSeconds=3;if(!Chair())return;Go(301);return;
    case 301:if(Elapsed<.2)return;Grip(0);Go(302);return;
    case 302:
        if(!WaitSeated())return;Open();if(!Sign(TEXT("L_BaseCamp"),false,false))return;Go(303);return;
    case 303:
        if(Elapsed<.15)return;
        if(!Check(TEXT("Seated waiting can use the Base sign"),LakeFishingState==ELakeFishingState::FishingWait&&CanTravelTo(TEXT("L_BaseCamp"))))return;
        BiteWaitSeconds=.05f;BiteWindowSeconds=.08f;Grip(0);Go(304);return;
    case 304:
        if(Elapsed<SignHoldSeconds*.45)return;
        if(!Check(TEXT("Valid Base sign hold pauses the wait-to-bite boundary"),LakeFishingState==ELakeFishingState::FishingWait&&TravelProgress>.2f&&!bTravelling))return;
        Open();Go(305);return;
    case 305:
        if(LakeFishingState!=ELakeFishingState::BiteAlert){if(Now>R.Deadline)Check(TEXT("Releasing the return hold resumes bite timing"),false);return;}
        if(!Check(TEXT("BiteAlert remains eligible for Base return"),CanTravelTo(TEXT("L_BaseCamp"))))return;
        Grip(0);Go(306);return;
    case 306:
        if(Elapsed<SignHoldSeconds*.45)return;
        if(!Check(TEXT("Valid Base sign hold also pauses bite expiration"),LakeFishingState==ELakeFishingState::BiteAlert&&TravelProgress>.2f&&!bTravelling))return;
        Open();BiteWaitSeconds=3;BiteWindowSeconds=3;
        SetHand(0,FVector((LakeStopScreenRect.X+LakeStopScreenRect.Z)*.5,(LakeStopScreenRect.Y+LakeStopScreenRect.W)*.5,.3),false);Go(307);return;
    case 307:if(Elapsed<.15)return;Grip(0);Go(308);return;
    case 308:
        if(bSeated||LakeFishingState!=ELakeFishingState::EntryView){if(Now>R.Deadline)Check(TEXT("Stop target returns fishing to Lake entry"),false);return;}
        if(!Check(TEXT("Stop returns to EntryView without altering Base fire"),FireState()&&CanTravelTo(TEXT("L_BaseCamp"))))return;
        if(!Sign(TEXT("L_BaseCamp"),true,true))return;Go(309);return;
    case 309:
        if(Elapsed<SignHoldSeconds+.2)return;
        if(!Check(TEXT("Stop-selection fist cannot immediately return to Base"),IsHandAwaitingRelease(0)&&TravelProgress==0&&!bTravelling))return;
        Open();if(!Sign(TEXT("L_BaseCamp"),false,true))return;R.bSignCaptured=false;Go(310);return;
    case 310:if(Elapsed<.2)return;Session->AutomationTravelStep=713;Grip(0);Go(311,SignHoldSeconds+3);return;
    case 311:if(Now>R.Deadline)Check(TEXT("Post-stop entry hold completes the actual Base return"),false);return;

    case 400:
        if(Elapsed<1.3)return;if(!CheckBaseFire())return;
        if(!Check(TEXT("Two actual Lake entry returns finish in BaseCamp"),GetWorld()->GetMapName().Contains(TEXT("L_BaseCamp"))&&Session->AutomationTravelStep==713))return;
        if(!R.bReview){Finish();return;}
        if(!Chair())return;Go(401);return;
    case 401:if(Elapsed<.2)return;Grip(0);Go(402);return;
    case 402:
        if(!WaitSeated())return;Open();PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();R.ReviewFrames=0;Go(403);return;
    case 403:
        ++R.ReviewFrames;if(Elapsed<.5||R.ReviewFrames<3)return;
        ForestCampReturnTests::Capture(TEXT("ReturnReview_03_BaseFireRestored.png"));Go(404);return;
    case 404:if(Elapsed<.5)return;if(!CheckBaseFire())return;Finish();return;
    default:Check(TEXT("Return regression stage is recognized"),false);return;
    }
}
