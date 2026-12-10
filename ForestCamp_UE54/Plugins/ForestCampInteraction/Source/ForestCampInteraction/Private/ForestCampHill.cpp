#include "ForestCampInteraction.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

void AForestCampInteractionDirector::ResetHillSelection()
{
    PendingHillTarget=INDEX_NONE;PendingHillHand=INDEX_NONE;
    HillHoldTimer=0;HillSelectionProgress=0;
}

void AForestCampInteractionDirector::InitializeHillExperience()
{
    if(!bEnableHillExperience||bBaseCamp||bHillInitialized||!PC||!Player)return;
    if(!IsValid(HillEntryViewActor)||!IsValid(HillDeckViewActor)||!IsValid(HillSkyViewActor)){
        HillHint=TEXT("Hill camera bindings are missing. Assign Entry, Deck and Sky cameras.");
        Say(HillHint,15);return;
    }
    bHillInitialized=true;bSeated=false;
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->GetCharacterMovement()->DisableMovement();
    Player->SetActorEnableCollision(false);
    SetHillView(EFCHillView::Entry,true);
}

void AForestCampInteractionDirector::SetHillView(EFCHillView NewView,bool bImmediate)
{
    if(!bEnableHillExperience||bBaseCamp||!bHillInitialized||!PC||bTravelling)return;
    ACameraActor* Camera=NewView==EFCHillView::Entry?HillEntryViewActor.Get():NewView==EFCHillView::Deck?HillDeckViewActor.Get():HillSkyViewActor.Get();
    if(!IsValid(Camera)||!Camera->GetCameraComponent()){Say(TEXT("The requested Hill camera is not assigned."));return;}
    if(NewView==EFCHillView::Sky&&HillView==EFCHillView::Deck&&PC->PlayerCameraManager){
        HillSavedDeckTransform=FTransform(PC->PlayerCameraManager->GetCameraRotation(),PC->PlayerCameraManager->GetCameraLocation());
        HillSavedDeckFOV=PC->PlayerCameraManager->GetFOVAngle();bHillHasSavedDeckView=true;
    }
    if(NewView==EFCHillView::Deck&&HillView==EFCHillView::Sky&&bHillHasSavedDeckView){
        Camera->SetActorTransform(HillSavedDeckTransform);
        Camera->GetCameraComponent()->SetFieldOfView(HillSavedDeckFOV);
    }
    if(!bImmediate&&NewView!=HillView){
        if(NewView==EFCHillView::Sky){PlayCue(TelescopeSound);PlayCueDelayed(SkyOpenSound,.45f);}
        else if(HillView==EFCHillView::Sky)PlayCue(TelescopeBackSound);
        else if(NewView==EFCHillView::Deck)PlayCue(DeckUpSound);
        else PlayCue(StairsDownSound);
    }
    ResetHandActionGate();HillView=NewView;
    SetHillSkyWorldRendering(NewView==EFCHillView::Sky && bHillSuppressWorldRendering);
    const float Blend=bImmediate?0.f:(FMath::IsFinite(HillTransitionSeconds)?FMath::Clamp(HillTransitionSeconds,0.f,3.f):.6f);
    PC->SetViewTargetWithBlend(Camera,Blend,VTBlend_Cubic,0.f,true);
    bHillTransitioning=Blend>0;HillTransitionEndsAt=GetWorld()->GetTimeSeconds()+Blend;
    if(PC->PlayerCameraManager)PC->PlayerCameraManager->UpdateCamera(0);
    HillHint=NewView==EFCHillView::Entry?TEXT("Choose the DECK to observe, or the BASE sign to return."):
        NewView==EFCHillView::Deck?TEXT("Choose the TELESCOPE for the sky, or the STAIRS for the entry."):
        TEXT("Enjoy the shared constellations. Hold the red arrow to return to the deck.");
    Say(TEXT("View changed. Open your hand before making another selection."),4);
}

void AForestCampInteractionDirector::ReturnHillToEntry()
{
    if(bEnableHillExperience&&!bBaseCamp)SetHillView(EFCHillView::Entry);
}

bool AForestCampInteractionDirector::GetHillTargetScreenRect(AActor* Target,FVector4& OutRect)const
{
    if(!PC||!PC->PlayerCameraManager||!IsValid(Target)||Target->IsHidden())return false;
    FVector Center,Extent;Target->GetActorBounds(false,Center,Extent);
    if(FVector::DistSquared(Center,PC->PlayerCameraManager->GetCameraLocation())>FMath::Square(FMath::Max(100.f,HillTargetMaxDistance)))return false;
    int32 W=0,H=0;PC->GetViewportSize(W,H);if(W<1||H<1)return false;
    FVector2D Min(1e10,1e10),Max(-1e10,-1e10);int32 Count=0;
    Extent=Extent.ComponentMax(FVector(2));
    for(int32 Corner=0;Corner<8;++Corner){
        FVector2D Point;
        if(Project(Center+Extent*FVector((Corner&1)?1:-1,(Corner&2)?1:-1,(Corner&4)?1:-1),Point)){
            Min.X=FMath::Min(Min.X,Point.X);Min.Y=FMath::Min(Min.Y,Point.Y);
            Max.X=FMath::Max(Max.X,Point.X);Max.Y=FMath::Max(Max.Y,Point.Y);++Count;
        }
    }
    if(Count<4)return false;
    const double Pad=FMath::Clamp(HillSelectionPadding,0.f,.1f);
    OutRect=FVector4(FMath::Clamp(Min.X/W-Pad,0.,1.),FMath::Clamp(Min.Y/H-Pad,0.,1.),
                    FMath::Clamp(Max.X/W+Pad,0.,1.),FMath::Clamp(Max.Y/H+Pad,0.,1.));
    return OutRect.Z-OutRect.X>.002&&OutRect.W-OutRect.Y>.002;
}

int32 AForestCampInteractionDirector::FindHillTarget(int32 Hand)const
{
    if(!bEnableHillExperience||bBaseCamp||!bHillInitialized||bHillTransitioning||bTravelling||!Hands.IsValidIndex(Hand)||!Hands[Hand].bTracked)return INDEX_NONE;
    if(HillView==EFCHillView::Sky)return IsHandInLakeRect(Hand,HillReturnScreenRect)?3:INDEX_NONE;
    if(HillView==EFCHillView::Entry&&FindSign(Hand)!=INDEX_NONE)return INDEX_NONE;
    AActor* Targets[3]={HillDeckTarget.Get(),HillTelescopeTarget.Get(),HillStairsTarget.Get()};
    for(int32 Index=0;Index<3;++Index){
        if((HillView==EFCHillView::Entry&&Index!=0)||(HillView==EFCHillView::Deck&&Index==0))continue;
        FVector4 Rect;if(GetHillTargetScreenRect(Targets[Index],Rect)&&IsHandInLakeRect(Hand,Rect))return Index;
    }
    return INDEX_NONE;
}

void AForestCampInteractionDirector::UpdateHillHighlight(int32 Target)
{
    bHillHighlightActive=false;HillHighlightTarget=INDEX_NONE;HillHighlightRect=FVector4(0,0,0,0);
    if(!bEnableHillExperience||bBaseCamp||!bHillInitialized||bHillTransitioning||bTravelling)return;
    FVector4 Rect;
    if(Target==3){Rect=HillReturnScreenRect;HillHighlightTarget=3;bHillHighlightActive=true;HillHighlightRect=Rect;return;}
    AActor* Targets[3]={HillDeckTarget.Get(),HillTelescopeTarget.Get(),HillStairsTarget.Get()};
    if(Target>=0&&Target<3){
        // The deck selection volume is a thin floor marker: glow around the visible deck instead.
        AActor* Visual=Targets[Target];
        if(Visual&&GetHillTargetScreenRect(Visual,Rect)){HillHighlightTarget=Target;bHillHighlightActive=true;HillHighlightRect=Rect;}
        return;
    }
    if(HillView!=EFCHillView::Entry)return;
    for(int32 Index=0;Index<Hands.Num();++Index){
        if(!Hands[Index].bTracked||Hands[Index].HeldItem!=INDEX_NONE)continue;
        const int32 Sign=FindSign(Index);if(!TravelSigns.IsValidIndex(Sign)||!IsValid(TravelSigns[Sign].SignActor))continue;
        FVector C,E;TravelSigns[Sign].SignActor->GetActorBounds(false,C,E);
        if(ProjectLakeBounds(C,E,Rect)){HillHighlightTarget=4;bHillHighlightActive=true;HillHighlightRect=Rect;}
        return;
    }
}

void AForestCampInteractionDirector::UpdateHillExperience(float Dt)
{
    if(!bEnableHillExperience||bBaseCamp){SetHillSkyWorldRendering(false);bHillHighlightActive=false;return;}
    if(!bHillInitialized||bTravelling){bHillHighlightActive=false;return;}
    SetHillSkyWorldRendering(HillView==EFCHillView::Sky && bHillSuppressWorldRendering);
    if(bHillTransitioning){
        ResetHillSelection();bHillHighlightActive=false;HillHighlightTarget=INDEX_NONE;
        if(GetWorld()->GetTimeSeconds()>=HillTransitionEndsAt){bHillTransitioning=false;ResetHandActionGate();}
        return;
    }
    int32 Target=INDEX_NONE,Hand=INDEX_NONE;bool Closed=false;
    for(int32 Index=0;Index<Hands.Num();++Index){
        if(!Hands[Index].bTracked||Hands[Index].HeldItem!=INDEX_NONE)continue;
        const int32 Found=FindHillTarget(Index);if(Found==INDEX_NONE)continue;
        Target=Found;Hand=Index;Closed=Hands[Index].bGrip&&!IsHandAwaitingRelease(Index);if(Closed)break;
    }
    if(Target!=INDEX_NONE){
        const TCHAR* Names[]={TEXT("DECK"),TEXT("TELESCOPE"),TEXT("STAIRS / ENTRY"),TEXT("RED ARROW / DECK")};
        HoverLabel=FString(Names[Target])+(IsHandAwaitingRelease(Hand)?TEXT(" | open your hand first"):TEXT(" | hold grab to choose"));
    }
    UpdateHillHighlight(Target);
    if(Target!=PendingHillTarget||Hand!=PendingHillHand||!Closed){HillHoldTimer=0;PendingHillTarget=Target;PendingHillHand=Hand;}
    if(Target!=INDEX_NONE&&Closed)HillHoldTimer+=FMath::Max(0.f,Dt);
    const float Hold=FMath::IsFinite(HillHoldSeconds)?FMath::Max(.2f,HillHoldSeconds):.9f;
    HillSelectionProgress=FMath::Clamp(HillHoldTimer/Hold,0.f,1.f);
    if(HillSelectionProgress>=1)PlayCue(SelectConfirmSound);
    if(HillSelectionProgress>=1)SetHillView(Target==0||Target==3?EFCHillView::Deck:Target==1?EFCHillView::Sky:EFCHillView::Entry);
}

void AForestCampInteractionDirector::CleanupHillExperience()
{
    SetHillSkyWorldRendering(false);
    ResetHillSelection();bHillTransitioning=false;
    // Level travel destroys the old pawn/cameras; authored scene assets stay untouched.
}

void AForestCampInteractionDirector::SetHillSkyWorldRendering(bool bSuppress)
{
    if (bSuppress && !bBaseCamp && bEnableHillExperience && GetWorld() && GetWorld()->IsGameWorld())
    {
        UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
        // The flag belongs to the shared viewport. Do not blank another local player's view.
        if (!Viewport || !GetGameInstance() || GetGameInstance()->GetNumLocalPlayers()!=1)
        { SetHillSkyWorldRendering(false); return; }
        if (bHillOwnsWorldRenderingOverride && HillSkyRenderingViewport.Get()==Viewport) return;
        SetHillSkyWorldRendering(false);
        HillSkyRenderingViewport = Viewport;
        bHillSavedDisableWorldRendering = Viewport->bDisableWorldRendering;
        bHillOwnsWorldRenderingOverride = true;
        Viewport->bDisableWorldRendering = true;
    }
    else if (bHillOwnsWorldRenderingOverride)
    {
        if (UGameViewportClient* Viewport = HillSkyRenderingViewport.Get())
            Viewport->bDisableWorldRendering = bHillSavedDisableWorldRendering;
        HillSkyRenderingViewport.Reset();
        bHillOwnsWorldRenderingOverride = false;
    }
}
