#include "ForestCampInteraction.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

// Opt-in rendered layout review (-ForestCampHillLayoutReview). It captures the Entry,
// Deck and Sky framings with and without the hover glow and records target rectangles.
// It never saves assets, changes the exhibition clock or participates in normal tests.
namespace ForestCampHillLayoutReview
{
struct FRun{double StageStarted=-1;int32 Stage=0;bool bDone=false;TSharedRef<FJsonObject> Json=MakeShared<FJsonObject>();TArray<TSharedPtr<FJsonValue>> Shots;};
static TMap<TWeakObjectPtr<AForestCampInteractionDirector>,FRun> Runs;
static TArray<TSharedPtr<FJsonValue>> Vec4(const FVector4& V){return {MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z),MakeShared<FJsonValueNumber>(V.W)};}
}

void AForestCampInteractionDirector::TickHillLayoutReview(float Dt)
{
    static const bool bReview=FParse::Param(FCommandLine::Get(),TEXT("ForestCampHillLayoutReview"));
    if(!bReview||!GetWorld()||!GetWorld()->IsGameWorld()||UGameplayStatics::GetCurrentLevelName(this,true)!=TEXT("L_Hill")||!bHillInitialized||!PC)return;
    using namespace ForestCampHillLayoutReview;
    FRun& R=Runs.FindOrAdd(this);if(R.bDone)return;
    bHillLayoutReviewRunning=true;
    const double Now=GetWorld()->GetRealTimeSeconds();
    if(R.StageStarted<0)R.StageStarted=Now;
    const double Age=Now-R.StageStarted;
    auto Next=[&](){++R.Stage;R.StageStarted=Now;};
    auto Park=[&](){for(int32 H=0;H<Hands.Num();++H)SubmitHandSample(H,.02f,.62f,.3f,false,H==0);};
    auto AimRect=[&](const FVector4& Rect){SubmitHandSample(0,(Rect.X+Rect.Z)*.5f,(Rect.Y+Rect.W)*.5f,.3f,false,true);if(Hands.Num()>1)SubmitHandSample(1,.985f,.985f,.3f,false,false);};
    auto ActorRect=[&](AActor* Actor,FVector4& Rect)->bool{if(!IsValid(Actor))return false;FVector C,E;Actor->GetActorBounds(false,C,E);return ProjectLakeBounds(C,E,Rect);};
    auto Shot=[&](const FString& Name){
        const FString Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ForestCamp/HillLayout"));
        FScreenshotRequest::RequestScreenshot(Dir/Name,true,false);
        TSharedRef<FJsonObject> O=MakeShared<FJsonObject>();O->SetStringField(TEXT("file"),Name);O->SetNumberField(TEXT("view"),(int32)HillView);
        O->SetBoolField(TEXT("highlight"),bHillHighlightActive);O->SetNumberField(TEXT("highlight_target"),HillHighlightTarget);O->SetArrayField(TEXT("highlight_rect"),Vec4(HillHighlightRect));
        if(PC->PlayerCameraManager){const FVector L=PC->PlayerCameraManager->GetCameraLocation();const FRotator Rot=PC->PlayerCameraManager->GetCameraRotation();
            O->SetStringField(TEXT("camera"),FString::Printf(TEXT("%s | %s | fov %.1f"),*L.ToString(),*Rot.ToString(),PC->PlayerCameraManager->GetFOVAngle()));}
        FVector4 Rect;
        if(TravelSigns.Num()&&ActorRect(TravelSigns[0].SignActor,Rect))O->SetArrayField(TEXT("sign_board_rect"),Vec4(Rect));
        if(GetHillTargetScreenRect(HillDeckTarget,Rect))O->SetArrayField(TEXT("deck_target_rect"),Vec4(Rect));
        if(GetHillTargetScreenRect(HillTelescopeTarget,Rect))O->SetArrayField(TEXT("telescope_rect"),Vec4(Rect));
        if(GetHillTargetScreenRect(HillStairsTarget,Rect))O->SetArrayField(TEXT("stairs_rect"),Vec4(Rect));
        R.Shots.Add(MakeShared<FJsonValueObject>(O));
    };
    const bool Settled=!bHillTransitioning;
    FVector4 Rect;
    switch(R.Stage){
    case 0:Park();if(Age>6&&Settled){Shot(TEXT("01_Entry.png"));Next();}return;
    case 1:if(GetHillTargetScreenRect(HillDeckTarget,Rect))AimRect(Rect);if(Age>1.5){Shot(TEXT("02_Entry_DeckGlow.png"));Next();}return;
    case 2:if(TravelSigns.Num()&&ActorRect(TravelSigns[0].SignActor,Rect))AimRect(Rect);if(Age>1.5){Shot(TEXT("03_Entry_SignGlow.png"));Park();SetHillView(EFCHillView::Deck,true);Next();}return;
    case 3:Park();if(Age>4&&Settled){Shot(TEXT("04_Deck.png"));Next();}return;
    case 4:if(GetHillTargetScreenRect(HillTelescopeTarget,Rect))AimRect(Rect);if(Age>1.5){Shot(TEXT("05_Deck_TelescopeGlow.png"));Next();}return;
    case 5:if(GetHillTargetScreenRect(HillStairsTarget,Rect))AimRect(Rect);if(Age>1.5){Shot(TEXT("06_Deck_StairsGlow.png"));Park();SetHillView(EFCHillView::Sky,true);Next();}return;
    case 6:Park();if(Age>3&&Settled){Shot(TEXT("07_Sky.png"));Next();}return;
    case 7:AimRect(HillReturnScreenRect);if(Age>1.5){Shot(TEXT("08_Sky_ReturnHover.png"));Next();}return;
    case 8:
        if(Age<2)return;
        R.bDone=true;R.Json->SetArrayField(TEXT("shots"),R.Shots);
        {FString Text;FJsonSerializer::Serialize(R.Json,TJsonWriterFactory<>::Create(&Text));
         FFileHelper::SaveStringToFile(Text,*(FPaths::ProjectSavedDir()/TEXT("ForestCamp/HillLayout/hill_layout_review.json")));}
        SetHillView(EFCHillView::Deck,true);CleanupHillExperience();
        PC->ConsoleCommand(TEXT("quit"));return;
    }
}
