#include "ForestCampInteraction.h"
#include "ForestCampNight.h"
#include "ForestCampConstellations.h"
#include "ForestCampVisitorStars.h"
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
    float S=FMath::Clamp(W/1600.f,.72f,1.25f);
    auto Text=[&](const FString& T,float X,float Y,FLinearColor C=FLinearColor::White,float Scale=1.f){DrawText(T,C,X,Y,GEngine->GetMediumFont(),S*Scale,false);};
    const bool IsLake=!D->bBaseCamp&&D->bEnableLakeFishing;
    const bool IsHill=!D->bBaseCamp&&D->bEnableHillExperience;
    const bool IsHillSky=IsHill&&D->HillView==EFCHillView::Sky;
    if(IsHillSky)S=FMath::Clamp(W/1600.f,.30f,1.25f);
    if(IsHillSky){
        const auto* Clock=GetGameInstance()->GetSubsystem<UFCExhibitionClock>();
        DrawHillConstellationSky(this,Canvas,GetGameInstance()->GetSubsystem<UFCHillConstellations>(),Clock&&Clock->bStarted?Clock->GetVirtualHour():22.0,D->HillPolarisScreenPosition,D->HillReturnScreenRect);
        // Visitor stars from the web share the same Polaris and exhibition-clock rotation.
        DrawHillVisitorStars(Canvas,GetGameInstance()->GetSubsystem<UFCVisitorStars>(),D->MakeVisitorStarSkyParams(FVector2D(W,H)),D->ShownVisitorStarId);
    }
    // Soft white glow on the currently aimable Hill target (no visitor-facing words).
    if(IsHill&&D->bHillHighlightActive){
        const FVector4 R=D->HillHighlightRect;
        const FVector2D C((R.X+R.Z)*.5f*W,(R.Y+R.W)*.5f*H);
        const float Spread=FMath::Clamp(D->HillHighlightSpread,1.f,3.f);
        const FVector2D Radius(FMath::Max(34.f*S,(R.Z-R.X)*.5f*W*Spread),FMath::Max(34.f*S,(R.W-R.Y)*.5f*H*Spread));
        const float Pulse=.82f+.18f*FMath::Sin(GetWorld()->GetRealTimeSeconds()*3.2f);
        // HillHighlightStrength is the peak opacity (default 10%): pulse and hold progress stay at or below it,
        // so the glow never turns into a milky haze over the scene.
        const float Strength=FMath::Clamp(D->HillHighlightStrength,0.f,1.f)*Pulse*(.85f+.15f*FMath::Clamp(D->HillSelectionProgress,0.f,1.f));
        FLinearColor G=D->HillHighlightColor;G.A=FMath::Clamp(Strength,0.f,1.f);
        // In the sky, keep the hover halo faint and warm so the red stars stay the focus.
        if(D->HillHighlightTarget==3){G=FLinearColor(1.f,.62f,.56f,FMath::Clamp(Strength,0.f,1.f));}
        if(D->HillHighlightTarget>=AForestCampInteractionDirector::HillVisitorStarTargetBase){
            const auto* Stars=GetGameInstance()->GetSubsystem<UFCVisitorStars>();const int32 Index=D->HillHighlightTarget-AForestCampInteractionDirector::HillVisitorStarTargetBase;
            const FLinearColor StarColor=Stars&&Stars->GetStars().IsValidIndex(Index)?Stars->GetStars()[Index].Color:FLinearColor::White;
            G=FLinearColor(StarColor.R,StarColor.G,StarColor.B,FMath::Clamp(Strength,0.f,1.f));
        }
        DrawHillSoftGlow(Canvas,C,Radius,G);
    }
    const float PanelX=IsHillSky?FMath::Max(18.f,W-18.f-610*S):18.f;
    DrawRect(FLinearColor(.015,.025,.025,IsHillSky?.64f:.87f),PanelX,18,610*S,140*S);
    Text((IsHillSky?FString(TEXT("HILL SKY  /  ")):FString(TEXT("FOREST CAMP  /  ")))+(D->bUseOSC?TEXT("OSC HAND INPUT"):TEXT("MOUSE HAND TEST")),PanelX+12,IsHillSky?18+10*S:28,FLinearColor(.8,1,.9),1.1);
    for(int32 I=0;I<D->Hands.Num();++I){const auto& V=D->Hands[I];FLinearColor C=I==0?FLinearColor(.1,.85,1):FLinearColor(1,.25,.6);
        Text(FString::Printf(TEXT("%s %s   X %.2f   Y %.2f   Z %.2f  (%.0f cm)   %s"),I==D->ActiveHand?TEXT(">"):TEXT(" "),I==0?TEXT("LEFT "):TEXT("RIGHT"),V.Sample.X,V.Sample.Y,V.Sample.Z,D->ReachForHand(I),V.bTracked?(V.bGrip?TEXT("CLOSED"):TEXT("OPEN")):TEXT("LOST")),PanelX+12,IsHillSky?18+(47+I*48)*S:(65+I*48)*S,C);
        const FString HandHint=D->IsHandAwaitingRelease(I)?TEXT("Open hand to continue"):(IsLake&&D->HeldFishHand==I?TEXT("Holding: freshwater fish"):(D->Items.IsValidIndex(V.HeldItem)?TEXT("Holding: ")+D->Items[V.HeldItem].DisplayName:TEXT("Holding: --")));
        Text(HandHint,PanelX+29,IsHillSky?18+(69+I*48)*S:(87+I*48)*S,C,.82);
    }
    if(IsHillSky)if(const auto* Stars=GetGameInstance()->GetSubsystem<UFCVisitorStars>()){
        // Operator-only feed health line under the hand panel (not a visitor caption).
        DrawRect(FLinearColor(.015,.025,.025,.55f),PanelX,18+140*S+6,610*S,26*S);
        Text(FString::Printf(TEXT("WEB STARS %d  |  %s"),Stars->GetStarCount(),*Stars->GetFeedStatus()),PanelX+12,18+140*S+10,FLinearColor(.7,.8,.95),.72);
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
    if(IsHill){
        const FString ViewName=D->HillView==EFCHillView::Entry?TEXT("ENTRY"):D->HillView==EFCHillView::Deck?TEXT("DECK"):TEXT("SKY");
        const float Y=18+140*S+12;
        if(!IsHillSky){
            DrawRect(FLinearColor(.012,.025,.05,.88),PanelX,Y,440*S,65*S);
            Text(TEXT("HILL / ")+ViewName+(D->bHillTransitioning?TEXT(" / MOVING"):TEXT("")),PanelX+12,Y+10,FLinearColor(.7,.86,1),1.05);
            Text(D->bHillTransitioning?TEXT("Open your hand after the view settles."):TEXT("Aim at a target and hold grab to choose."),PanelX+12,Y+36*S,FLinearColor(.88,.93,1),.82);
        }
        // Floating target captions (DECK / TELESCOPE / STAIRS) were removed: the glow above
        // appears only while a hand is over an interactable target.
        if(D->HillView==EFCHillView::Sky){
            const FVector4 R=D->HillReturnScreenRect;const float X=R.X*W,Y0=R.Y*H,RW=(R.Z-R.X)*W,RH=(R.W-R.Y)*H;
            // An irregular six-star asterism, kept in screen space independently of celestial rotation.
            const float GW=FMath::Min(RW,RH*1.75f),GH=GW*.55f,GX=X+(RW-GW)*.5f;
            const FVector2D Shape[]={FVector2D(.13,.50),FVector2D(.40,.04),FVector2D(.38,.96),FVector2D(.47,.48),FVector2D(.70,.40),FVector2D(.90,.25)};
            FVector2D P[6];for(int32 I=0;I<6;++I)P[I]=FVector2D(GX+Shape[I].X*GW,Y0+(RH-GH)*.5f+Shape[I].Y*GH);
            bool Hover=false;for(const auto& Hand:D->Hands)if(Hand.bTracked&&Hand.Sample.X>=R.X&&Hand.Sample.X<=R.Z&&Hand.Sample.Y>=R.Y&&Hand.Sample.Y<=R.W)Hover=true;
            // Red "back" asterism in the night-sky mood: small twinkling red stars joined by a
            // faint trail of red star dust (no caption, no hard lines). Brighter while hovered.
            const float Now=GetWorld()->GetRealTimeSeconds();
            const FLinearColor C=Hover?FLinearColor(1,.32,.28,1):FLinearColor(1,.10,.08,1);
            const float StarScale=FMath::Clamp(D->HillReturnArrowStarScale,.5f,4.f);
            DrawHillSoftGlow(Canvas,FVector2D(GX+GW*.5f,Y0+RH*.5f),FVector2D(GW*.62f,GH*.85f),FLinearColor(C.R,C.G*.6f,C.B*.6f,Hover?.20f:.11f));
            static const int32 Pairs[][2]={{0,1},{0,2},{0,3},{3,4},{4,5}};
            FRandomStream Dust(91731);
            for(const auto& Pair:Pairs){
                const FVector2D A=P[Pair[0]],B=P[Pair[1]],Side=FVector2D(-(B-A).Y,(B-A).X).GetSafeNormal();
                for(int32 K=1;K<12;++K){
                    const float T=K/12.f+Dust.FRandRange(-.03f,.03f);
                    const FVector2D Q=FMath::Lerp(A,B,T)+Side*Dust.FRandRange(-2.2f,2.2f)*S;
                    const float Tw=.55f+.45f*FMath::Sin(Now*(1.6f+Dust.FRand())+Dust.FRandRange(0,6.28f));
                    DrawHillSkyStar(Canvas,Q,Dust.FRandRange(.45f,.85f)*S,FLinearColor(C.R,C.G,C.B,(.35f+.4f*Tw)*(Hover?1.f:.85f)));
                }
            }
            for(int32 I=0;I<6;++I){
                const float Tw=.5f+.5f*FMath::Sin(Now*(1.7f+.23f*I)+I*1.9f);
                const float Rad=(I==0?2.6f:1.9f)*S*StarScale*(.92f+.12f*Tw);
                DrawHillSparkleStar(Canvas,P[I],Rad,C,Rad*(3.0f+2.2f*Tw),.18f*I);
            }
        }
    }
    const FString Controls=TEXT("TAB hand  |  Mouse X/Y  |  Wheel depth  |  LMB hold / release  |  G latch grip");
    if(!IsHillSky){
        DrawRect(FLinearColor(.015,.025,.025,.88),W*.12,H-95*S,W*.76,83*S);
        Text(Controls,W*.14,H-86*S,FLinearColor(.9,.96,.95),.9);
        Text(IsHill?TEXT("Hold grab: DECK / TELESCOPE / RETURN | F2: hand OSC | E: Hill entry"):IsLake?TEXT("Arrows: rod pitch / roll | Z/X: yaw | HOME: zero | RMB: look | E: stand | F2/F3: hand/rod OSC"):TEXT("WASD walk | Hold RMB: look | Hold grab on CHAIR: sit | E: stand | R reset | F2 mouse / OSC"),W*.14,H-61*S,FLinearColor(.7,.8,.78),.82);
    }else{
        DrawRect(FLinearColor(.008,.015,.034,.65),W*.12,H-62*S,W*.76,50*S);
        Text(TEXT("TAB hand | Mouse X/Y | Wheel depth | LMB hold/release | G latch | F2 OSC | E entry"),W*.14,H-54*S,FLinearColor(.7,.78,.88),.82);
    }
    FString Hint=D->HoverLabel.IsEmpty()?D->Status:D->HoverLabel;
    if(IsHill&&D->HoverLabel.IsEmpty())Hint=D->HillHint;
    if(IsLake&&D->bSeated&&D->HoverLabel.IsEmpty())Hint=TEXT("Rod posture chooses release or storage. Use STOP FISHING to return to the Lake entry.");
    if(Hint.IsEmpty()){
        if(!D->bSeated)Hint=IsLake?TEXT("Hold grab on the CHAIR to fish, or the BASE sign to return."):TEXT("Move near the chair, aim a hand at it, then hold grab to sit.");
        else Hint=D->bBaseCamp?TEXT("Grab firewood / powder, or hold grab on a sign to travel."):TEXT("Aim an empty hand at the return sign and hold grab to travel.");
    }
    Text(Hint,W*.14,H-(IsHillSky?31:36)*S,FLinearColor(1,.86,.45),IsHillSky?.82f:.9f);
    const bool TravelHold=D->TravelProgress>0;
    const float Progress=TravelHold?D->TravelProgress:IsHill?D->HillSelectionProgress:D->SeatProgress;
    if(Progress>0){
        if(IsHillSky&&D->HillHighlightTarget>=AForestCampInteractionDirector::HillVisitorStarTargetBase&&D->bHillHighlightActive){
            const FVector4 R=D->HillHighlightRect;const float X=R.X*W,Y=R.W*H+10*S,Width=FMath::Max(40.f*S,float((R.Z-R.X)*W));
            DrawRect(FLinearColor(.03,.04,.09,.9),X,Y,Width,4*S);DrawRect(FLinearColor(.85,.92,1),X,Y,Width*Progress,4*S);
        }else if(IsHillSky){const FVector4 R=D->HillReturnScreenRect;const float X=R.X*W,Y=R.W*H+15*S,Width=(R.Z-R.X)*W;
            DrawRect(FLinearColor(.09,.025,.045,.9),X,Y,Width,4*S);DrawRect(FLinearColor(1,.38,.45),X,Y,Width*Progress,4*S);
        }else{DrawRect(FLinearColor(.04,.05,.05,.9),W*.35,H*.45,W*.30,18);DrawRect(FLinearColor(.3,1,.65),W*.35,H*.45,W*.30*Progress,18);Text(TravelHold?(IsLake&&!D->bSeated?TEXT("Hold to return to Base..."):TEXT("Hold to travel...")):(IsHill?TEXT("Hold to choose..."):TEXT("Hold to sit...")),W*.43,H*.45-25);}
    }
    if(D->bSeated)Text(TEXT("SEATED"),W*.48,24,FLinearColor(.7,1,.8));
    if(auto* Clock=GetGameInstance()->GetSubsystem<UFCExhibitionClock>())if(Clock->bStarted){
        const FString Label=(Clock->IsNextDay()?TEXT("DAY +1  "):TEXT("NIGHT  "))+Clock->GetTimeLabel()+(Clock->bPreviewMode?TEXT("  PREVIEW"):TEXT(""));
        Text(Label,W*(IsHillSky?.36f:.46f),IsHillSky?24:54,FLinearColor(.75,.85,1),1.05);
    }
    // Visitor star card: the star's name and message for VisitorStarMessageSeconds (default 45 s).
    if(IsHillSky&&!D->ShownVisitorStarId.IsEmpty()){
        const auto* Stars=GetGameInstance()->GetSubsystem<UFCVisitorStars>();
        const int32 Index=Stars?Stars->FindStarIndex(D->ShownVisitorStarId):INDEX_NONE;
        if(Index!=INDEX_NONE){
            const FFCVisitorStar& Star=Stars->GetStars()[Index];
            const FVector2D P=ProjectVisitorStar(Star.WebPosition,D->MakeVisitorStarSkyParams(FVector2D(W,H)));
            const float Total=FMath::Max(1.f,D->VisitorStarMessageSeconds),Left=D->VisitorStarMessageRemaining,Shown=Total-Left;
            const float Fade=FMath::Clamp(FMath::Min(Shown/.5f,Left/1.5f),0.f,1.f);
            UFont* Font=GEngine->GetMediumFont();
            const float CardW=FMath::Min(W*.30f,520.f*S),Pad=16*S,NameScale=1.25f,BodyScale=.98f;
            // Character-level wrap: Korean messages may contain long runs without spaces.
            TArray<FString> Lines;FString Line;
            for(const TCHAR C:Star.Message){
                const FString Candidate=Line+C;float TW=0,TH=0;GetTextSize(Candidate,TW,TH,Font,S*BodyScale);
                if(TW>CardW-2*Pad&&!Line.IsEmpty()){
                    int32 Space=INDEX_NONE;Line.FindLastChar(TEXT(' '),Space);
                    if(Space>Line.Len()/2){Lines.Add(Line.Left(Space));Line=Line.Mid(Space+1)+C;}else{Lines.Add(Line);Line=FString()+C;}
                    Line.TrimStartInline();
                }else Line=Candidate;
            }
            if(!Line.IsEmpty())Lines.Add(Line);
            float NW=0,NH=0,LW=0,LH=0;GetTextSize(Star.Name,NW,NH,Font,S*NameScale);GetTextSize(TEXT("Ag"),LW,LH,Font,S*BodyScale);
            const float CardH=Pad*2+NH+(Lines.IsEmpty()?0.f:8*S+Lines.Num()*(LH+4*S));
            // Beside the star, flipped/clamped to stay on screen and clear of the operator panel.
            float CX=P.X+28*S,CY=P.Y-CardH*.5f;
            if(CX+CardW>W-16*S)CX=P.X-28*S-CardW;
            CX=FMath::Clamp(CX,16.f*S,W-CardW-16*S);CY=FMath::Clamp(CY,180.f*S,H-CardH-80*S);
            const FLinearColor StarColor=Star.Color;
            DrawRect(FLinearColor(.01f,.015f,.04f,.80f*Fade),CX,CY,CardW,CardH);
            DrawRect(FLinearColor(StarColor.R,StarColor.G,StarColor.B,.9f*Fade),CX,CY,3*S,CardH);
            const FVector2D Anchor(CX<P.X?CX+CardW:CX,FMath::Clamp(float(P.Y),CY+8*S,CY+CardH-8*S));
            DrawLine(P.X,P.Y,Anchor.X,Anchor.Y,FLinearColor(StarColor.R,StarColor.G,StarColor.B,.35f*Fade),1.2f*S);
            DrawText(Star.Name,FLinearColor(StarColor.R,StarColor.G,StarColor.B,Fade),CX+Pad,CY+Pad,Font,S*NameScale,false);
            float TextY=CY+Pad+NH+8*S;
            for(const FString& Row:Lines){DrawText(Row,FLinearColor(.93f,.95f,1.f,Fade),CX+Pad,TextY,Font,S*BodyScale,false);TextY+=LH+4*S;}
            // Thin countdown line so the operator can see when the card will close.
            DrawRect(FLinearColor(StarColor.R,StarColor.G,StarColor.B,.45f*Fade),CX,CY+CardH-2*S,CardW*FMath::Clamp(Left/Total,0.f,1.f),2*S);
        }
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
