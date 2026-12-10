#include "ForestCampInteraction.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "OSCManager.h"
#include "OSCClient.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "UObject/StrongObjectPtr.h"

namespace ForestCampTests
{
    struct FRunState
    {
        TStrongObjectPtr<UOSCClient> Client;
        bool bPumpOSC=false;
        bool bOSCGrip=false;
        double NextOSCPacketTime=0;
        FVector OSCSample=FVector(.5,.5,.3);
        int32 DestinationSign=INDEX_NONE;
    };
    TMap<TWeakObjectPtr<AForestCampInteractionDirector>, FRunState> Runs;

    void Finish(UFCSessionState* Session)
    {
        FString Json=FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"checks\": [\n"),Session->AutomationFailures==0?TEXT("true"):TEXT("false"),Session->AutomationFailures);
        for(int32 Index=0;Index<Session->AutomationResults.Num();++Index)
            Json+=TEXT("    \"")+Session->AutomationResults[Index].Replace(TEXT("\\"),TEXT("\\\\")).Replace(TEXT("\""),TEXT("\\\""))+TEXT("\"")+(Index+1<Session->AutomationResults.Num()?TEXT(",\n"):TEXT("\n"));
        Json+=TEXT("  ]\n}\n");
        const FString Path=FPaths::ProjectSavedDir()/TEXT("ForestCamp/interaction_selftest.json");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);FFileHelper::SaveStringToFile(Json,*Path);
        UE_LOG(LogTemp,Display,TEXT("FC_SELFTEST_COMPLETE failures=%d file=%s"),Session->AutomationFailures,*Path);
        FPlatformMisc::RequestExit(false);
    }
}

void AForestCampInteractionDirector::StartSelfTest()
{
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    for(auto It=ForestCampTests::Runs.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    ForestCampTests::Runs.FindOrAdd(this);
    SelfTestStage=Session->AutomationTravelStep>0?100:0;
    NextTestTime=GetWorld()->GetTimeSeconds()+1.0;
}
void AForestCampInteractionDirector::TestCheck(const FString& Name,bool Passed)
{
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    Session->AutomationResults.Add((Passed?TEXT("PASS "):TEXT("FAIL "))+Name);
    if(!Passed)++Session->AutomationFailures;
    UE_LOG(LogTemp,Display,TEXT("FC_SELFTEST %s %s"),Passed?TEXT("PASS"):TEXT("FAIL"),*Name);
}
void AForestCampInteractionDirector::TestHandAtWorld(int32 Hand,const FVector& World,bool Grip)
{
    // Stage 34 projects two separate hands in one fixed camera view.
    if(SelfTestStage!=34)
    {
        // ToggleSeat can move the pawn during this very test tick. Refresh the
        // cached view before aiming, then account for the first-person eye offset.
        PC->PlayerCameraManager->UpdateCamera(0);
        for(int32 Pass=0;Pass<2;++Pass)
        {
            PC->SetControlRotation((World-PC->PlayerCameraManager->GetCameraLocation()).Rotation());
            if(bSeated)AnchorSeatedCamera();
            else Player->SetActorRotation(FRotator(0,PC->GetControlRotation().Yaw,0));
            PC->PlayerCameraManager->UpdateCamera(0);
        }
    }
    int32 Width=1280,Height=720;PC->GetViewportSize(Width,Height);FVector2D Screen;
    if(!Project(World,Screen)){TestCheck(TEXT("World projection"),false);return;}
    const float Depth=(FVector::Dist(World,PC->PlayerCameraManager->GetCameraLocation())-MinimumReach)/(MaximumReach-MinimumReach);
    SubmitHandSample(Hand,Screen.X/FMath::Max(Width,1),Screen.Y/FMath::Max(Height,1),Depth,Grip,true);
}
void AForestCampInteractionDirector::TickSelfTest()
{
    auto* Session=GetGameInstance()->GetSubsystem<UFCSessionState>();
    auto& Run=ForestCampTests::Runs.FindOrAdd(this);
    if(Run.bPumpOSC && Run.Client.IsValid() && FPlatformTime::Seconds()>=Run.NextOSCPacketTime)
    {
        Run.NextOSCPacketTime=FPlatformTime::Seconds()+.01;
        FOSCMessage Message;Message.SetAddress(FOSCAddress(LeftOSCAddress));
        UOSCManager::AddFloat(Message,Run.OSCSample.X);UOSCManager::AddFloat(Message,Run.OSCSample.Y);UOSCManager::AddFloat(Message,Run.OSCSample.Z);
        UOSCManager::AddFloat(Message,Run.bOSCGrip?1.0f:0.0f);UOSCManager::AddFloat(Message,1.0f);Run.Client->SendOSCMessage(Message);
    }
    const double Now=GetWorld()->GetTimeSeconds();if(Now<NextTestTime)return;
    NextTestTime=Now+.35;
    auto OpenBoth=[&](){for(int32 Hand=0;Hand<2;++Hand)SubmitHandSample(Hand,Hands[Hand].Sample.X,Hands[Hand].Sample.Y,Hands[Hand].Sample.Z,false,true);};
    auto Grip=[&](int32 Hand){SubmitHandSample(Hand,Hands[Hand].Sample.X,Hands[Hand].Sample.Y,Hands[Hand].Sample.Z,true,true);};
    auto Center=[](AActor* Actor){FVector Position=FVector::ZeroVector,Extent=FVector::ZeroVector;if(Actor)Actor->GetActorBounds(false,Position,Extent);return Position;};
    auto FindDestination=[&](const TCHAR* Destination)->int32{for(int32 Index=0;Index<TravelSigns.Num();++Index)if(TravelSigns[Index].LevelName==FName(Destination)&&IsValid(TravelSigns[Index].SignActor))return Index;return INDEX_NONE;};
    auto TraceOSC=[&](const TCHAR* Stage){
        FVector SeatCenter=FVector::ZeroVector,Extent;FVector2D SeatScreen=FVector2D::ZeroVector;
        if(SeatActor){SeatActor->GetActorBounds(false,SeatCenter,Extent);Project(SeatCenter,SeatScreen);}
        UE_LOG(LogTemp,Display,TEXT("FC_OSC_TEST_TRACE %s seated=%d tracked=%d grip=%d gate=%d overSeat=%d seatProgress=%.3f age=%.3f range=%.2f sample=%s seatScreen=%s player=%s camera=%s"),Stage,bSeated,Hands[0].bTracked,Hands[0].bGrip,IsHandAwaitingRelease(0),IsHandOverSeat(0),SeatProgress,Now-Hands[0].LastSampleTime,FVector::DistXY(Player->GetActorLocation(),SeatEye),*Hands[0].Sample.ToString(),*SeatScreen.ToString(),*Player->GetActorLocation().ToString(),*PC->PlayerCameraManager->GetCameraLocation().ToString());
    };
    auto FailAndFinish=[&](const FString& Why){TestCheck(Why,false);Run.bPumpOSC=false;SelfTestStage=-1;ForestCampTests::Finish(Session);};
    auto PointAtSeat=[&](bool Closed){if(!IsValid(SeatActor)){FailAndFinish(TEXT("Assigned chair actor is required for hand selection"));return false;}TestHandAtWorld(0,Center(SeatActor),Closed);return true;};
    auto Visible=[&](AActor* Actor,bool FullBounds){
        int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);if(!Actor||Width<=0||Height<=0)return false;
        FVector Position,Extent;Actor->GetActorBounds(false,Position,Extent);
        if(!FullBounds){FVector2D Point;return Project(Position,Point)&&Point.X>=0&&Point.X<=Width&&Point.Y>=0&&Point.Y<=Height;}
        for(int32 X:{-1,1})for(int32 Y:{-1,1})for(int32 Z:{-1,1}){FVector2D Point;if(!Project(Position+Extent*FVector(X,Y,Z),Point)||Point.X<Width*.035||Point.X>Width*.965||Point.Y<Height*.185||Point.Y>Height*.89)return false;}return true;
    };

    // Each destination is reached by the real seated sign-hold path, including the return from Lake.
    if(SelfTestStage>=100)
    {
        const int32 Step=Session->AutomationTravelStep;
        const FString Map=GetWorld()->GetMapName();
        const TCHAR* ExpectedMap=Step==1?TEXT("L_Lake"):Step==3?TEXT("L_Hill"):TEXT("L_BaseCamp");
        if(SelfTestStage==100)
        {
            TestCheck(FString::Printf(TEXT("Actual sign transition step %d reaches %s"),Step,ExpectedMap),Map.Contains(ExpectedMap));
            if(!Map.Contains(ExpectedMap)){FailAndFinish(TEXT("Unexpected level transition"));return;}
            TestCheck(TEXT("Shared fire remains Violet with three logs after travel"),Session->Fuel==3&&Session->ColorName==TEXT("Violet")&&Session->FireColor.Equals(FLinearColor(.38,.035,1),.001f));
            if(bBaseCamp)TestCheck(TEXT("Returning BaseCamp restores Violet flame and fuel three"),Fuel==3&&FireColorName==TEXT("Violet")&&FireColor.Equals(FLinearColor(.38,.035,1),.001f));
            if(Step==4){SelfTestStage=-1;ForestCampTests::Finish(Session);return;}
            TestCheck(TEXT("New level begins standing and requires a fresh hand release"),!bSeated&&IsHandAwaitingRelease(0));
            if(Step==3){
                TestCheck(TEXT("Final Hill begins in Entry with independent camera navigation"),bEnableHillExperience&&bHillInitialized&&HillView==EFCHillView::Entry&&CanTravelTo(TEXT("L_BaseCamp")));
                Run.DestinationSign=FindDestination(TEXT("L_BaseCamp"));
                if(Run.DestinationSign==INDEX_NONE){FailAndFinish(TEXT("Final Hill Base return sign is bound"));return;}
                TestHandAtWorld(0,Center(TravelSigns[Run.DestinationSign].SignActor),true);
                SelfTestStage=150;NextTestTime=Now+SignHoldSeconds+.35;return;
            }
            if(!PointAtSeat(true))return;
            NextTestTime=Now+SeatHoldSeconds+.35;
        }
        else if(SelfTestStage==101)
        {
            TestCheck(TEXT("A carried closed hand cannot select the next level's chair"),!bSeated&&IsHandAwaitingRelease(0));
            OpenBoth();if(!PointAtSeat(false))return;
        }
        else if(SelfTestStage==102){Grip(0);NextTestTime=Now+SeatHoldSeconds+.35;}
        else if(SelfTestStage==103)
        {
            TestCheck(TEXT("Fresh open then closed hold selects the destination chair"),bSeated&&IsHandAwaitingRelease(0));
            if(!bSeated){FailAndFinish(TEXT("Destination chair selection did not complete"));return;}
            Run.DestinationSign=FindDestination(Step==2?TEXT("L_Hill"):TEXT("L_BaseCamp"));
            TestCheck(TEXT("Required seated destination sign is assigned"),Run.DestinationSign!=INDEX_NONE);
            if(Run.DestinationSign==INDEX_NONE){FailAndFinish(TEXT("Cannot test a missing destination sign"));return;}
            TestHandAtWorld(0,Center(TravelSigns[Run.DestinationSign].SignActor),true);
            TestCheck(TEXT("Destination sign is visible after looking toward it while seated"),Visible(TravelSigns[Run.DestinationSign].SignActor,false));
            TestCheck(TEXT("Looking toward a destination sign preserves the seated eye anchor"),FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),SeatEye)<5);
            NextTestTime=Now+SignHoldSeconds+.35;
        }
        else if(SelfTestStage==104)
        {
            TestCheck(TEXT("Seating transition requires release before a sign can execute"),!bTravelling&&IsHandAwaitingRelease(0)&&TravelProgress==0);
            OpenBoth();
        }
        else if(SelfTestStage==105){TestHandAtWorld(0,Center(TravelSigns[Run.DestinationSign].SignActor),false);}
        else if(SelfTestStage==106){Session->AutomationTravelStep=Step+1;Grip(0);NextTestTime=Now+SignHoldSeconds+2.0;}
        else if(SelfTestStage==107){FailAndFinish(TEXT("Seated sign hold completed a level transition before timeout"));return;}
        else if(SelfTestStage==150){
            TestCheck(TEXT("Carried fist cannot activate the final Hill entry return"),!bTravelling&&IsHandAwaitingRelease(0)&&TravelProgress==0);
            OpenBoth();TestHandAtWorld(0,Center(TravelSigns[Run.DestinationSign].SignActor),false);
        }
        else if(SelfTestStage==151){Session->AutomationTravelStep=4;Grip(0);NextTestTime=Now+SignHoldSeconds+2;}
        else if(SelfTestStage==152){FailAndFinish(TEXT("Final Hill entry sign completes the Base return"));return;}
        ++SelfTestStage;return;
    }

    if(SelfTestStage==0)
    {
        ResetCamp();OpenBoth();
        TestCheck(TEXT("Six original pickup meshes assigned"),Items.Num()==6);
        TestCheck(TEXT("Fire VFX and tint material assigned"),FireTemplate&&FireTintMaterial&&(FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))||FireParticles->IsActive()));
        if(Items.Num()!=6){FailAndFinish(TEXT("Missing test pickup bindings"));return;}
        TestCheck(TEXT("Standing blocks even a direct firewood grab request"),!GrabItem(0,0)&&Hands[0].HeldItem==INDEX_NONE);
        TestHandAtWorld(0,Center(Items[0].SourceActor),false);
    }
    else if(SelfTestStage==1){Grip(0);}
    else if(SelfTestStage==2)
    {
        TestCheck(TEXT("Standing closed hand cannot grab firewood"),!bSeated&&Hands[0].HeldItem==INDEX_NONE&&Fuel==0);
        OpenBoth();Run.DestinationSign=FindDestination(TEXT("L_Lake"));
        if(Run.DestinationSign==INDEX_NONE){FailAndFinish(TEXT("Lake sign binding exists"));return;}
        TestHandAtWorld(0,Center(TravelSigns[Run.DestinationSign].SignActor),false);
    }
    else if(SelfTestStage==3){Grip(0);NextTestTime=Now+SignHoldSeconds+.35;}
    else if(SelfTestStage==4)
    {
        TestCheck(TEXT("Standing closed hold cannot activate a travel sign"),!bSeated&&!bTravelling&&TravelProgress==0);
        OpenBoth();if(!PointAtSeat(false))return;
    }
    else if(SelfTestStage==5){Grip(0);NextTestTime=Now+SeatHoldSeconds+.35;}
    else if(SelfTestStage==6)
    {
        auto* Camera=Player->FindComponentByClass<UCameraComponent>();
        TestCheck(TEXT("Mouse-path hand hold selects chair and anchors its eye position"),bSeated&&Player->GetCharacterMovement()->MovementMode==MOVE_None&&Camera&&FVector::Dist(Camera->GetComponentLocation(),SeatEye)<5);
        if(!bSeated){FailAndFinish(TEXT("Initial chair hand selection completed"));return;}
        TestHandAtWorld(0,Center(Items[0].SourceActor),true);
    }
    else if(SelfTestStage==7)
    {
        TestCheck(TEXT("Seating keeps a held fist locked until it opens again"),IsHandAwaitingRelease(0)&&Hands[0].HeldItem==INDEX_NONE);
        OpenBoth();PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();
    }
    else if(SelfTestStage==8)
    {
        auto* Camera=Player->FindComponentByClass<UCameraComponent>();
        TestCheck(TEXT("Fresh open hand unlocks seated interaction"),!IsHandAwaitingRelease(0)&&!IsHandAwaitingRelease(1));
        TestCheck(TEXT("Initial flame uses the configured small size"),FMath::IsNearlyEqual(CurrentFireScale,InitialFireScale,.005f)&&FireParticles->GetComponentScale().Equals(FVector(InitialFireScale),.005));
        for(const auto& Item:Items){TestCheck(TEXT("Full seated view: ")+Item.DisplayName,Visible(Item.SourceActor,true));TestCheck(TEXT("Seated hand reaches: ")+Item.DisplayName,Item.SourceActor&&FVector::Dist(SeatEye,Item.SourceActor->GetActorLocation()+Item.CenterOffset)<MaximumReach);}
        for(const auto& Sign:TravelSigns)TestCheck(TEXT("Unobstructed seated sign frame: ")+Sign.DisplayName,Visible(Sign.SignActor,true));
        TestCheck(TEXT("Seated hand reaches fire"),FVector::Dist(SeatEye,FirePosition+FVector(0,0,55))<MaximumReach);
        const FRotator Turned=SeatFacing+FRotator(5,15,0);PC->SetControlRotation(Turned);AnchorSeatedCamera();
        TestCheck(TEXT("Seated camera turns without moving the eye anchor"),PC->GetControlRotation().Equals(Turned,.01)&&Camera&&FVector::Dist(Camera->GetComponentLocation(),SeatEye)<5);
        PC->SetControlRotation(SeatFacing);AnchorSeatedCamera();
    }
    else if(SelfTestStage>=9 && SelfTestStage<=32)
    {
        const int32 Round=(SelfTestStage-9)/4,Phase=(SelfTestStage-9)%4;
        const int32 Indices[]={0,3,4,5,1,2};const int32 Item=Indices[Round],Hand=Round%2;
        if(!Items.IsValidIndex(Item)||!Items[Item].SourceActor){FailAndFinish(TEXT("All pickup sources remain valid"));return;}
        if(Phase==0)
        {
            if(Round==1)TestCheck(TEXT("First firewood increases fuel (dropped with a mismatched hand depth)"),Fuel==1);
            if(Round==2)TestCheck(TEXT("Teal powder changes the flame"),FireColorName==TEXT("Teal"));
            if(Round==3)TestCheck(TEXT("Rose powder changes the flame"),FireColorName==TEXT("Rose"));
            if(Round==4)TestCheck(TEXT("Violet powder changes the flame"),FireColorName==TEXT("Violet"));
            if(Round==5)TestCheck(TEXT("Second firewood increases fuel"),Fuel==2);
            TestHandAtWorld(Hand,Center(Items[Item].SourceActor),false);
            // Round 0 uses a deliberately wrong hand depth: being over the item on screen is enough.
            if(Round==0)SubmitHandSample(Hand,Hands[Hand].Sample.X,Hands[Hand].Sample.Y,Hands[Hand].Sample.Z<.5f?.95f:.05f,false,true);
        }
        if(Phase==1)Grip(Hand);
        if(Phase==2){
            TestCheck(TEXT("Seated hand grabs ")+Items[Item].DisplayName,Hands[Hand].HeldItem==Item);
            if(Round==0)TestCheck(TEXT("Screen-space grab ignores a mismatched hand depth"),Hands[Hand].HeldItem==Item);
            const FVector Before=Items[Item].SourceActor?Items[Item].SourceActor->GetActorLocation()+Items[Item].CenterOffset:FVector::ZeroVector;
            TestHandAtWorld(Hand,FirePosition+FVector(0,0,55),true);
            if(Round==0){
                SubmitHandSample(Hand,Hands[Hand].Sample.X,Hands[Hand].Sample.Y,Hands[Hand].Sample.Z<.5f?.95f:.05f,true,true);
                TestCheck(TEXT("Held item keeps its grab distance instead of jumping to hand depth"),Items[Item].SourceActor&&FMath::IsNearlyEqual(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),Before),Hands[Hand].HeldDistance,1.f));
            }
            NextTestTime=Now+.55;
        }
        if(Phase==3)SubmitHandSample(Hand,Hands[Hand].Sample.X,Hands[Hand].Sample.Y,Hands[Hand].Sample.Z,false,true);
    }
    else if(SelfTestStage==33)
    {
        TestCheck(TEXT("Three real wood drops preserve Violet powder color"),Fuel==3&&FireColorName==TEXT("Violet"));NextTestTime=Now+1.2;
    }
    else if(SelfTestStage==34)
    {
        TestCheck(TEXT("Three logs grow the initially small flame"),FMath::IsNearlyEqual(CurrentFireScale,InitialFireScale+FireScalePerLog*3,.02f));
        const FVector Mid=(Center(Items[1].SourceActor)+Center(Items[2].SourceActor))*.5;
        PC->SetControlRotation((Mid-SeatEye).Rotation());AnchorSeatedCamera();PC->PlayerCameraManager->UpdateCamera(0);
        TestHandAtWorld(0,Center(Items[1].SourceActor),false);TestHandAtWorld(1,Center(Items[2].SourceActor),false);
    }
    else if(SelfTestStage==35){Grip(0);Grip(1);}
    else if(SelfTestStage==36)
    {
        TestCheck(TEXT("Independent simultaneous left and right grabs"),Hands[0].HeldItem==1&&Hands[1].HeldItem==2);
        ReleaseHand(0,true);TestCheck(TEXT("Releasing left preserves right grip"),Hands[0].HeldItem==INDEX_NONE&&Hands[1].HeldItem==2);ReleaseHand(1,true);OpenBoth();
        ToggleSeat();TestCheck(TEXT("Standing restores walking and collision"),!bSeated&&Player->GetActorEnableCollision()&&Player->GetCharacterMovement()->MovementMode==MOVE_Walking);
        if(!PointAtSeat(false))return;
        Run.OSCSample=Hands[0].Sample;EnableOSCInput(true);
        TestCheck(TEXT("Enabling OSC requires an explicit new open packet"),IsHandAwaitingRelease(0));TraceOSC(TEXT("OSC setup"));
        Run.Client.Reset(UOSCManager::CreateOSCClient(TEXT("127.0.0.1"),OSCPort,TEXT("ForestCampSelfTest"),this));Run.bOSCGrip=false;Run.bPumpOSC=true;NextTestTime=Now+.5;
    }
    else if(SelfTestStage==37)
    {
        TraceOSC(TEXT("Open received"));
        TestCheck(TEXT("Real UDP OSC position reaches the common hand input"),bUseOSC&&Hands[0].bTracked&&Hands[0].Sample.Equals(Run.OSCSample,.005));
        TestCheck(TEXT("OSC open hand clears its action release gate"),!IsHandAwaitingRelease(0));Run.bOSCGrip=true;NextTestTime=Now+SeatHoldSeconds+.5;
    }
    else if(SelfTestStage==38)
    {
        TraceOSC(TEXT("Closed hold elapsed"));
        TestCheck(TEXT("Continuous real UDP closed-hand hold selects the chair"),bSeated&&IsHandAwaitingRelease(0));
        if(!bSeated){FailAndFinish(TEXT("OSC chair selection completed"));return;}
        NextTestTime=Now+.4;
    }
    else if(SelfTestStage==39)
    {
        TestCheck(TEXT("Continued OSC fist remains gated after seated view transition"),IsHandAwaitingRelease(0)&&Hands[0].HeldItem==INDEX_NONE);Run.bOSCGrip=false;NextTestTime=Now+.5;
    }
    else if(SelfTestStage==40)
    {
        TestCheck(TEXT("A fresh OSC open packet unlocks the seated view"),!IsHandAwaitingRelease(0));Run.bPumpOSC=false;Run.Client.Reset();
        SubmitHandSample(0,2,-1,.5,false,true);TestCheck(TEXT("Normalized input clamps safely"),Hands[0].Sample.Equals(FVector(1,0,.5),.001));NextTestTime=Now+TrackingTimeout+.4;
    }
    else if(SelfTestStage==41)
    {
        TestCheck(TEXT("OSC tracking timeout cancels tracking safely"),!Hands[0].bTracked&&Hands[0].HeldItem==INDEX_NONE);EnableOSCInput(false);OpenBoth();
        const int32 SavedFuel=Fuel;const FLinearColor SavedColor=FireColor;const FString SavedName=FireColorName;
        ResetCamp();TestCheck(TEXT("Reset clears fuel and returns all pickups"),Fuel==0&&FireColorName==TEXT("Warm orange")&&Hands[0].HeldItem==INDEX_NONE&&Hands[1].HeldItem==INDEX_NONE);
        Fuel=SavedFuel;FireColor=SavedColor;FireColorName=SavedName;SaveFireState();OpenBoth();
        TestCheck(TEXT("Round-trip fixture restores the previously achieved Violet fuel-three state"),Fuel==3&&FireColorName==TEXT("Violet"));
        Run.DestinationSign=FindDestination(TEXT("L_Lake"));
        if(Run.DestinationSign==INDEX_NONE){FailAndFinish(TEXT("Lake destination remains bound"));return;}
        TestHandAtWorld(0,Center(TravelSigns[Run.DestinationSign].SignActor),false);
    }
    else if(SelfTestStage==42){Session->AutomationTravelStep=1;Grip(0);NextTestTime=Now+SignHoldSeconds+2.0;}
    else if(SelfTestStage==43){FailAndFinish(TEXT("Initial seated Lake sign hold transitions before timeout"));return;}
    ++SelfTestStage;
}
