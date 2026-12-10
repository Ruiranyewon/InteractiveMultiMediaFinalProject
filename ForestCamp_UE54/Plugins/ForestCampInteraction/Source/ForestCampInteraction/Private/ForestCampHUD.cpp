#include "ForestCampInteraction.h"
#include "ForestCampNight.h"
#include "Engine/GameInstance.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"

void AFCInteractionHUD::DrawHUD()
{
    Super::DrawHUD();if(!Canvas)return;
    AForestCampInteractionDirector* D=nullptr;
    for(TActorIterator<AForestCampInteractionDirector> It(GetWorld());It;++It){D=*It;break;}
    if(!D)return;
    const float W=Canvas->SizeX,H=Canvas->SizeY;
    const float S=FMath::Clamp(W/1600.f,.72f,1.25f);
    auto Text=[&](const FString& T,float X,float Y,FLinearColor C=FLinearColor::White,float Scale=1.f){DrawText(T,C,X,Y,GEngine->GetMediumFont(),S*Scale,false);};
    const bool IsLake=!D->bBaseCamp&&D->bEnableLakeFishing;
    const float PanelX=18.f;
    DrawRect(FLinearColor(.015,.025,.025,.87),PanelX,18,610*S,140*S);
    Text(D->bUseOSC?TEXT("FOREST CAMP  /  OSC HAND INPUT"):TEXT("FOREST CAMP  /  MOUSE HAND TEST"),PanelX+12,28,FLinearColor(.8,1,.9),1.1);
    for(int32 I=0;I<D->Hands.Num();++I){const auto& V=D->Hands[I];FLinearColor C=I==0?FLinearColor(.1,.85,1):FLinearColor(1,.25,.6);
        Text(FString::Printf(TEXT("%s %s   X %.2f   Y %.2f   Z %.2f  (%.0f cm)   %s"),I==D->ActiveHand?TEXT(">"):TEXT(" "),I==0?TEXT("LEFT "):TEXT("RIGHT"),V.Sample.X,V.Sample.Y,V.Sample.Z,D->ReachForHand(I),V.bTracked?(V.bGrip?TEXT("CLOSED"):TEXT("OPEN")):TEXT("LOST")),PanelX+12,(65+I*48)*S,C);
        const FString HandHint=D->IsHandAwaitingRelease(I)?TEXT("Open hand to continue"):(IsLake&&D->HeldFishHand==I?TEXT("Holding: freshwater fish"):(D->Items.IsValidIndex(V.HeldItem)?TEXT("Holding: ")+D->Items[V.HeldItem].DisplayName:TEXT("Holding: --")));
        Text(HandHint,PanelX+29,(87+I*48)*S,C,.82);
    }
    if(D->bBaseCamp){DrawRect(FLinearColor(.015,.025,.025,.87),W-260*S,18,242*S,104*S);
        Text(TEXT("CAMPFIRE"),W-246*S,28,FLinearColor(1,.85,.5));
        // Operator-only countdown until the temporary size / color fades back to the original fire.
        Text(FString::Printf(TEXT("Fuel  %d / %d"),D->Fuel,D->MaximumFuel)+(D->FireFuelSecondsLeft>0?FString::Printf(TEXT("   %.0fs"),FMath::CeilToFloat(D->FireFuelSecondsLeft)):FString()),W-246*S,53*S);
        DrawRect(D->FireColor,W-246*S,80*S,17*S,17*S);Text(D->FireColorName+(D->FireColorSecondsLeft>0?FString::Printf(TEXT("   %.0fs"),FMath::CeilToFloat(D->FireColorSecondsLeft)):FString()),W-220*S,78*S);
    }
    if(IsLake){
        FString StateLabel;
        switch(D->LakeFishingState){
        case ELakeFishingState::EntryView:StateLabel=TEXT("CHAIR / BASE SIGN");break;
        case ELakeFishingState::FishingWait:StateLabel=TEXT("WAITING FOR A BITE");break;
        case ELakeFishingState::BiteAlert:StateLabel=TEXT("BITE! LIFT THE ROD");break;
        case ELakeFishingState::CaughtDecision:StateLabel=TEXT("CAUGHT / CHOOSE A POSTURE");break;
        case ELakeFishingState::Releasing:StateLabel=TEXT("RELEASING THE FISH");break;
        case ELakeFishingState::StorageReady:StateLabel=TEXT("READY TO PICK UP THE FISH");break;
        case ELakeFishingState::HoldingFish:StateLabel=TEXT("PLACE THE FISH IN THE COOLER");break;
        case ELakeFishingState::Storing:StateLabel=TEXT("STORING / RETURNING TO ENTRY");break;
        }
        const float X=PanelX,Y=18+140*S+12,PanelW=460*S,PanelH=205*S;
        DrawRect(FLinearColor(.012,.03,.04,.89),X,Y,PanelW,PanelH);
        const FLinearColor StateColor=D->LakeFishingState==ELakeFishingState::BiteAlert?FLinearColor(1,.78,.25):FLinearColor(.65,.95,1);
        Text(TEXT("LAKE  /  ")+StateLabel,X+12,Y+10,StateColor,.93);
        const FVector Rod=D->RodState.SmoothedDegrees;
        Text(FString::Printf(TEXT("ROD  Pitch %+.1f   Roll %+.1f   Yaw %+.1f"),Rod.X,Rod.Y,Rod.Z),X+12,Y+36*S,FLinearColor(.82,.91,.95),.86);
        Text(FString(D->bUseGyroOSC?TEXT("Gyro OSC"):TEXT("Keyboard rod test"))+TEXT("  /  ")+(D->RodState.bTracked?TEXT("signal present"):TEXT("signal paused")),X+12,Y+59*S,D->RodState.bTracked?FLinearColor(.6,.85,.75):FLinearColor(1,.65,.35),.82);
        FString Instruction=D->LakeHint;
        if(!D->bLakePostureConfigValid)Instruction=TEXT("Release and storage posture ranges overlap. Separate them in Lake settings.");
        TArray<FString> Words;Instruction.ParseIntoArrayWS(Words);FString Line;float TextY=Y+84*S;int32 LineCount=0;
        for(const FString& Word:Words){
            const FString Candidate=Line.IsEmpty()?Word:Line+TEXT(" ")+Word;float TW=0,TH=0;GetTextSize(Candidate,TW,TH,GEngine->GetMediumFont(),S*.88f);
            if(TW>PanelW-24&&!Line.IsEmpty()){Text(Line,X+12,TextY,FLinearColor(1,.92,.72),.88);TextY+=21*S;++LineCount;Line=Word;if(LineCount>=3)break;}else Line=Candidate;
        }
        if(!Line.IsEmpty()&&LineCount<3)Text(Line,X+12,TextY,FLinearColor(1,.92,.72),.88);
        const float Progress=D->LakeFishingState==ELakeFishingState::BiteAlert?D->LakeBiteProgress:FMath::Max(D->LakeActionProgress,D->LakeStoreProgress);
        DrawRect(FLinearColor(.04,.09,.1,.95),X+12,Y+160*S,PanelW-24,7*S);
        DrawRect(StateColor,X+12,Y+160*S,(PanelW-24)*FMath::Clamp(Progress,0.f,1.f),7*S);
        Text(FString::Printf(TEXT("Released %d    Stored %d"),D->ReleasedFishCount,D->StoredFishCount),X+12,Y+178*S,FLinearColor(.65,.8,.83),.8);
        // Short, high-contrast status feedback is separate from operator values.
        // It sits below the night clock and left of the rod tip, above the fish.
        FString BannerTitle,BannerDetail,BannerChoice;
        FLinearColor BannerColor(.55,.9,1);
        switch(D->LakeFishingState){
        case ELakeFishingState::EntryView:
            BannerTitle=TEXT("LAKE ENTRY");BannerDetail=TEXT("Choose the chair to fish, or the BASE sign to return.");break;
        case ELakeFishingState::FishingWait:
            BannerTitle=TEXT("WAITING FOR A BITE");BannerDetail=TEXT("Watch the float. Lift the rod when BITE appears.");break;
        case ELakeFishingState::BiteAlert:
            BannerTitle=TEXT("BITE! LIFT THE ROD");BannerDetail=TEXT("Lift now and hold briefly to catch the fish.");BannerColor=FLinearColor(1,.83,.25);break;
        case ELakeFishingState::CaughtDecision:
            BannerTitle=TEXT("FISH CAUGHT");BannerDetail=TEXT("Original pose: RELEASE  |  Horizontal pose: STORE");BannerChoice=TEXT("Hold your chosen posture steady.");BannerColor=FLinearColor(1,.88,.38);break;
        case ELakeFishingState::Releasing:
            BannerTitle=TEXT("RELEASING FISH");BannerDetail=TEXT("The fish is returning to the lake.");BannerColor=FLinearColor(.6,1,.8);break;
        case ELakeFishingState::StorageReady:
            BannerTitle=TEXT("STORAGE READY");BannerDetail=TEXT("Open your hand, then grab the fish.");BannerChoice=TEXT("Release posture is now locked.");BannerColor=FLinearColor(.6,1,.8);break;
        case ELakeFishingState::HoldingFish:
            BannerTitle=TEXT("FISH IN HAND");BannerColor=FLinearColor(.6,1,.8);
            BannerDetail=D->StoreGesture==ELakeStoreGesture::HoldOverCooler?TEXT("Hold your closed hand over the cooler."):
                (D->StoreGesture==ELakeStoreGesture::ReleaseOverCooler?TEXT("Move over the cooler and open your hand."):TEXT("Move over the cooler, then release or hold."));break;
        case ELakeFishingState::Storing:
            BannerTitle=TEXT("STORING FISH");BannerDetail=TEXT("Returning to the Lake entry when storage finishes.");BannerColor=FLinearColor(.6,1,.8);break;
        }
        const float BannerX=W*.33f,BannerY=FMath::Max(18+140*S+12,H*.19f),BannerW=W*.34f,BannerH=(BannerChoice.IsEmpty()?76:96)*S;
        DrawRect(FLinearColor(.006,.015,.022,.96),BannerX,BannerY,BannerW,BannerH);
        DrawRect(BannerColor,BannerX,BannerY,4*S,BannerH);
        DrawRect(BannerColor,BannerX+BannerW-4*S,BannerY,4*S,BannerH);
        auto BannerText=[&](const FString& Message,float YPos,float Scale,FLinearColor Color){
            float TW=0,TH=0;GetTextSize(Message,TW,TH,GEngine->GetMediumFont(),S*Scale);
            // Keep short feedback readable in narrower windows without spilling.
            const float Fit=TW>BannerW-28*S?(BannerW-28*S)/TW:1.f;
            const float XPos=BannerX+(BannerW-TW*Fit)*.5f;
            Text(Message,XPos+S,YPos+S,FLinearColor::Black,Scale*Fit);
            Text(Message,XPos,YPos,Color,Scale*Fit);
        };
        BannerText(BannerTitle,BannerY+10*S,1.7f,BannerColor);
        BannerText(BannerDetail,BannerY+43*S,.98f,FLinearColor::White);
        if(!BannerChoice.IsEmpty())BannerText(BannerChoice,BannerY+68*S,.9f,FLinearColor(.9,.96,1));
        if((D->LakeFishingState==ELakeFishingState::CaughtDecision||D->LakeFishingState==ELakeFishingState::StorageReady)&&IsValid(D->CaughtFishActor)&&!D->CaughtFishActor->IsHidden()){
            FVector Center,Extent;D->CaughtFishActor->GetActorBounds(false,Center,Extent);
            FVector2D Min(1e10,1e10),Max(-1e10,-1e10);int32 ProjectedCorners=0;
            for(int32 Corner=0;Corner<8;++Corner){
                FVector2D Screen;
                if(D->Project(Center+Extent*FVector((Corner&1)?1:-1,(Corner&2)?1:-1,(Corner&4)?1:-1),Screen)){
                    Min.X=FMath::Min(Min.X,Screen.X);Min.Y=FMath::Min(Min.Y,Screen.Y);
                    Max.X=FMath::Max(Max.X,Screen.X);Max.Y=FMath::Max(Max.Y,Screen.Y);++ProjectedCorners;
                }
            }
            if(ProjectedCorners>=4&&Max.X>0&&Min.X<W&&Max.Y>0&&Min.Y<H){
                const float L=FMath::Clamp((float)Min.X-9*S,8.f,W-8.f),T=FMath::Clamp((float)Min.Y-9*S,8.f,H-8.f);
                const float Right=FMath::Clamp((float)Max.X+9*S,8.f,W-8.f),Bottom=FMath::Clamp((float)Max.Y+9*S,8.f,H-8.f);
                const float Arm=FMath::Min(18*S,FMath::Min(Right-L,Bottom-T)*.3f);
                if(D->bShowInteractionDebug){
                    auto CornerLine=[&](float X1,float Y1,float X2,float Y2){DrawLine(X1,Y1,X2,Y2,FLinearColor(.005,.01,.015,.95),5*S);DrawLine(X1,Y1,X2,Y2,BannerColor,2.2f*S);};
                    CornerLine(L,T,L+Arm,T);CornerLine(L,T,L,T+Arm);
                    CornerLine(Right,T,Right-Arm,T);CornerLine(Right,T,Right,T+Arm);
                    CornerLine(L,Bottom,L+Arm,Bottom);CornerLine(L,Bottom,L,Bottom-Arm);
                    CornerLine(Right,Bottom,Right-Arm,Bottom);CornerLine(Right,Bottom,Right,Bottom-Arm);
                }
                const FString FishLabel=D->LakeFishingState==ELakeFishingState::StorageReady?TEXT("CAUGHT - GRAB THIS FISH"):TEXT("CAUGHT FISH");
                float TW=0,TH=0;GetTextSize(FishLabel,TW,TH,GEngine->GetMediumFont(),S*1.05f);
                const float LabelX=FMath::Clamp((L+Right-TW)*.5f,8.f,W-TW-8.f),LabelY=FMath::Max(8.f,T-30*S);
                DrawRect(FLinearColor(.005,.015,.022,.96),LabelX-6*S,LabelY-3*S,TW+12*S,TH+7*S);
                Text(FishLabel,LabelX,LabelY,BannerColor,1.05f);
            }
        }
        if(D->bSeated){
            const FVector4 R=D->LakeStopScreenRect;const float BX=R.X*W,BY=R.Y*H,BW=(R.Z-R.X)*W,BH=(R.W-R.Y)*H;
            bool Hover=false;for(const auto& Hand:D->Hands)if(Hand.bTracked&&Hand.Sample.X>=R.X&&Hand.Sample.X<=R.Z&&Hand.Sample.Y>=R.Y&&Hand.Sample.Y<=R.W)Hover=true;
            DrawRect(Hover?FLinearColor(.16,.19,.16,.95):FLinearColor(.025,.045,.055,.91),BX,BY,BW,BH);
            Text(TEXT("STOP FISHING"),BX+12,BY+8,FLinearColor(1,.88,.65),.97);
            Text(TEXT("Hold grab: return to Lake entry"),BX+12,BY+30*S,FLinearColor(.8,.88,.9),.76);
            DrawRect(FLinearColor(.95,.76,.35),BX,BY+BH-5,BW*FMath::Clamp(D->LakeStopProgress,0.f,1.f),5);
        }
        if(D->LakeFishingState==ELakeFishingState::HoldingFish){
            FVector4 R;if(D->GetLakeCoolerScreenRect(R)){
                const float L=FMath::Clamp((float)R.X,0.f,1.f)*W,T=FMath::Clamp((float)R.Y,0.f,1.f)*H,Right=FMath::Clamp((float)R.Z,0.f,1.f)*W,Bottom=FMath::Clamp((float)R.W,0.f,1.f)*H;
                const FLinearColor C(.4,1,.65);
                if(D->bShowInteractionDebug){DrawLine(L,T,Right,T,C,2);DrawLine(Right,T,Right,Bottom,C,2);DrawLine(Right,Bottom,L,Bottom,C,2);DrawLine(L,Bottom,L,T,C,2);}
                Text(TEXT("COOLER"),L,T-23*S,C,.85);
            }
        }
    }
    const FString Controls=TEXT("TAB hand  |  Mouse X/Y  |  Wheel depth  |  LMB hold / release  |  G latch grip");
    DrawRect(FLinearColor(.015,.025,.025,.88),W*.12,H-95*S,W*.76,83*S);
    Text(Controls,W*.14,H-86*S,FLinearColor(.9,.96,.95),.9);
    Text(IsLake?TEXT("Arrows: rod pitch / roll | Z/X: yaw | HOME: zero | RMB: look | E: stand | F2/F3: hand/rod OSC"):TEXT("WASD walk | Hold RMB: look | Hold grab on CHAIR: sit | E: stand | R reset | F2 mouse / OSC"),W*.14,H-61*S,FLinearColor(.7,.8,.78),.82);
    FString Hint=D->HoverLabel.IsEmpty()?D->Status:D->HoverLabel;
    if(IsLake&&D->bSeated&&D->HoverLabel.IsEmpty())Hint=TEXT("Rod posture chooses release or storage. Use STOP FISHING to return to the Lake entry.");
    if(Hint.IsEmpty()){
        if(!D->bSeated)Hint=IsLake?TEXT("Hold grab on the CHAIR to fish, or the BASE sign to return."):TEXT("Move near the chair, aim a hand at it, then hold grab to sit.");
        else Hint=D->bBaseCamp?TEXT("Grab firewood / powder, or hold grab on a sign to travel."):TEXT("Aim an empty hand at the return sign and hold grab to travel.");
    }
    Text(Hint,W*.14,H-36*S,FLinearColor(1,.86,.45),.9);
    const bool TravelHold=D->TravelProgress>0;
    const float Progress=TravelHold?D->TravelProgress:D->SeatProgress;
    if(Progress>0){DrawRect(FLinearColor(.04,.05,.05,.9),W*.35,H*.45,W*.30,18);DrawRect(FLinearColor(.3,1,.65),W*.35,H*.45,W*.30*Progress,18);Text(TravelHold?(IsLake&&!D->bSeated?TEXT("Hold to return to Base..."):TEXT("Hold to travel...")):TEXT("Hold to sit..."),W*.43,H*.45-25);}
    if(D->bSeated)Text(TEXT("SEATED"),W*.48,24,FLinearColor(.7,1,.8));
    if(auto* Clock=GetGameInstance()->GetSubsystem<UFCExhibitionClock>())if(Clock->bStarted){
        const FString Label=(Clock->IsNextDay()?TEXT("DAY +1  "):TEXT("NIGHT  "))+Clock->GetTimeLabel()+(Clock->bPreviewMode?TEXT("  PREVIEW"):TEXT(""));
        Text(Label,W*.46,54,FLinearColor(.75,.85,1),1.05);
    }
    // Hand cursors last, so they sit above every panel. Fixed screen size:
    // an outlined ring while the hand is open, a filled disc while gripping.
    const float CursorRadius=16.f*S;
    auto Ring=[&](const FVector2D& P,float R,const FLinearColor& C,float Thickness){
        constexpr int32 Segments=40;FVector2D Prev(P.X+R,P.Y);
        for(int32 K=1;K<=Segments;++K){const float A=2.f*PI*K/Segments;const FVector2D Next(P.X+R*FMath::Cos(A),P.Y+R*FMath::Sin(A));
            DrawLine(Prev.X,Prev.Y,Next.X,Next.Y,C,Thickness);Prev=Next;}
    };
    for(int32 I=0;I<D->Hands.Num();++I){const auto& Hand=D->Hands[I];
        if(!Hand.bTracked)continue;
        const FLinearColor Color=I==0?FLinearColor(.1,.85,1):FLinearColor(1,.25,.6);
        const FVector2D P(Hand.Sample.X*W,Hand.Sample.Y*H);
        if(Hand.bGrip){
            Canvas->K2_DrawPolygon(nullptr,P,FVector2D(CursorRadius),40,FLinearColor(Color.R,Color.G,Color.B,.9f));
            Ring(P,CursorRadius,FLinearColor(0,0,0,.75f),2.f*S);
        }else{
            Ring(P,CursorRadius,FLinearColor(0,0,0,.6f),5.f*S);
            Ring(P,CursorRadius,Color,2.5f*S);
            DrawRect(Color,P.X-1.5f*S,P.Y-1.5f*S,3*S,3*S);
        }
    }
}
