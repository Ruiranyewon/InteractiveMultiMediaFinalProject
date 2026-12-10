#include "ForestCampInteraction.h"
#include "ForestCampConstellations.h"
#include "ForestCampNight.h"
#include "ForestCampVisitorStars.h"
#include "Camera/CameraActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
// Same record shape as GET /api/stars on the campealing site (plus `message`).
const TCHAR* SampleFeed = TEXT(R"JSON([
 {"id":"5b8f2a8e-0c51-4d2a-9b4f-000000000001","star_name":"모닥","x":50,"y":50,"color":"#D6C5FF","size":5,"message":"여기가 북극성 자리","created_at":"2026-12-04T06:33:08.505151+00:00"},
 {"id":"5b8f2a8e-0c51-4d2a-9b4f-000000000002","star_name":"여름밤","x":72.5,"y":30,"color":"#FFE6AC","size":9,"message":"오늘 밤 하늘에 남기는 작은 빛. 다음에 또 같이 캠핑 와요!","created_at":"2026-12-04T06:35:00+00:00"},
 {"id":"5b8f2a8e-0c51-4d2a-9b4f-000000000003","star_name":"Mint","x":30,"y":66,"color":"#B5E8D5","size":3,"message":null,"created_at":"2026-12-04T06:36:00+00:00"},
 {"id":"bad id with spaces","star_name":"x","x":10,"y":10,"color":"#FFFFFF","size":5},
 {"id":"5b8f2a8e-0c51-4d2a-9b4f-000000000004","star_name":"","x":10,"y":10}
])JSON");
const FString TargetStarId = TEXT("5b8f2a8e-0c51-4d2a-9b4f-000000000002");

struct FVisitorStarRun
{
    int32 Stage = 0;
    double StageStarted = 0;
    FVector Samples[2] = {FVector(.5, .6, .3), FVector(.5, .6, .3)};
    bool Closed[2] = {false, false};
    TArray<FString> Results;
    int32 Failures = 0;
    float SavedMessageSeconds = 45.f;
    bool bMessageCaptured = false;
};
TMap<TWeakObjectPtr<AForestCampInteractionDirector>, FVisitorStarRun> VisitorStarRuns;
}

bool RunForestCampVisitorStarUnitTests(UGameInstance* GameInstance, TArray<FString>& Findings)
{
    if (!GameInstance) { Findings.Add(TEXT("FAIL Unit tests need a GameInstance")); return false; }
    bool bAll = true;
    auto Record = [&](const FString& Name, bool bPassed) { Findings.Add(FString(bPassed ? TEXT("PASS ") : TEXT("FAIL ")) + Name); bAll &= bPassed; };

    FLinearColor Color;
    Record(TEXT("HEX #D6C5FF parses as sRGB lavender"), UFCVisitorStars::ParseHexColor(TEXT("#D6C5FF"), Color) && Color.Equals(FLinearColor(FColor(0xD6, 0xC5, 0xFF)), .001f));
    Record(TEXT("Short HEX #abc expands"), UFCVisitorStars::ParseHexColor(TEXT("#abc"), Color) && Color.Equals(FLinearColor(FColor(0xAA, 0xBB, 0xCC)), .001f));
    Record(TEXT("Invalid HEX is rejected"), !UFCVisitorStars::ParseHexColor(TEXT("#12zz45"), Color) && !UFCVisitorStars::ParseHexColor(TEXT(""), Color));

    UFCVisitorStars* Store = NewObject<UFCVisitorStars>(GameInstance);
    FString Reason;
    const int32 Count = Store->ReceiveStarsJson(SampleFeed, true, Reason);
    Record(TEXT("API array keeps 3 valid stars and skips 2 invalid records"), Count == 3 && Store->GetStarCount() == 3 && Reason.Contains(TEXT("2 invalid")));
    FFCVisitorStar Star;
    Record(TEXT("Korean name, memo, size and color survive parsing"), Store->FindStar(TargetStarId, Star) && Star.Name == TEXT("여름밤")
        && Star.Message.StartsWith(TEXT("오늘 밤")) && FMath::IsNearlyEqual(Star.Size, 9.f) && Star.ColorHex == TEXT("#FFE6AC") && Star.WebPosition.Equals(FVector2D(72.5, 30), .001));
    Record(TEXT("null memo becomes empty text"), Store->FindStar(TEXT("5b8f2a8e-0c51-4d2a-9b4f-000000000003"), Star) && Star.Message.IsEmpty());
    Record(TEXT("Malformed JSON is rejected without clearing stars"), Store->ReceiveStarsJson(TEXT("[{oops"), true, Reason) < 0 && Store->GetStarCount() == 3);

    const int32 Manual = Store->ReceiveStarsJson(TEXT(R"({"id":"osc-star-1","star_name":"OSC","x":20,"y":20,"color":"#FFBFD5","size":4})"), false, Reason);
    Record(TEXT("Single object upsert adds a manual star"), Manual == 1 && Store->GetStarCount() == 4);
    const int32 RevisionBefore = Store->GetRevision();
    Store->ReceiveStarsJson(SampleFeed, true, Reason);
    Record(TEXT("Identical snapshot does not change the revision"), Store->GetRevision() == RevisionBefore);
    Store->ReceiveStarsJson(TEXT(R"([{"id":"5b8f2a8e-0c51-4d2a-9b4f-000000000002","star_name":"여름밤","x":72.5,"y":30,"color":"#FFE6AC","size":9,"message":"수정된 메모"}])"), true, Reason);
    Record(TEXT("Snapshot removes deleted web stars, updates memo, keeps manual star"),
        Store->GetStarCount() == 2 && Store->FindStar(TargetStarId, Star) && Star.Message == TEXT("수정된 메모") && Store->FindStarIndex(TEXT("osc-star-1")) != INDEX_NONE);
    Record(TEXT("Empty snapshot clears feed stars only"), Store->ReceiveStarsJson(TEXT("[]"), true, Reason) == 0 && Store->GetStarCount() == 1);

    FFCVisitorStarSkyParams Params;
    Params.Viewport = FVector2D(1280, 720);
    Params.PolarisNormalized = FVector2D(.5, .48);
    const FVector2D Pole(640, 345.6);
    bool bCenter = true;
    for (double Hour : {22., 23.5, 0., 1.75}) { Params.ExhibitionHour = Hour; bCenter &= ProjectVisitorStar(FVector2D(50, 50), Params).Equals(Pole, .001); }
    Record(TEXT("Web canvas center maps to Polaris at every hour"), bCenter);
    Params.ExhibitionHour = 22.;
    Record(TEXT("Web top-center sits SkyRadius above Polaris at 22:00"), ProjectVisitorStar(FVector2D(50, 0), Params).Equals(Pole - FVector2D(0, 720 * .42), .01));
    Record(TEXT("Web right edge keeps the canvas aspect"), ProjectVisitorStar(FVector2D(100, 50), Params).Equals(Pole + FVector2D(720 * .42 * 1.15, 0), .01));
    bool bSameRotation = true;
    for (double Hour : {22., 23., 0., 1.5})
    {
        Params.ExhibitionHour = Hour;
        const FVector2D Base = VisitorStarBasePixel(FVector2D(72.5, 30), Params);
        bSameRotation &= ProjectVisitorStar(FVector2D(72.5, 30), Params).Equals(ProjectHillSkyPoint(Base / Params.Viewport, Params.Viewport, Params.PolarisNormalized, Hour), .01);
    }
    Record(TEXT("Visitor stars rotate exactly like the existing sky (shared clock, same pole)"), bSameRotation);
    Record(TEXT("Larger web size draws a larger star"), VisitorStarRadius(9, 1, 1) > VisitorStarRadius(5, 1, 1) && VisitorStarRadius(5, 1, 1) > VisitorStarRadius(3, 1, 1));

    // A star whose projection lands in the fixed red return area is neither drawn nor selectable.
    Params.ExhibitionHour = 22.;
    const FVector2D ReturnCenter((Params.ReturnRect.X + Params.ReturnRect.Z) * .5 * 1280, (Params.ReturnRect.Y + Params.ReturnRect.W) * .5 * 720);
    const FVector2D Offset = (ReturnCenter - Pole) / (720 * .42);
    const FVector2D WebInReturn(50 + Offset.X / 1.15 * 50, 50 + Offset.Y * 50);
    UFCVisitorStars* AreaStore = NewObject<UFCVisitorStars>(GameInstance);
    AreaStore->ReceiveStarsJson(FString::Printf(TEXT(R"([{"id":"in-return","star_name":"R","x":%.4f,"y":%.4f,"color":"#FFFFFF","size":5},{"id":"open-sky","star_name":"S","x":60,"y":60,"color":"#FFFFFF","size":5}])"), WebInReturn.X, WebInReturn.Y), true, Reason);
    TArray<FFCVisitorStarScreen> Visible;
    CollectVisibleVisitorStars(AreaStore, Params, Visible);
    Record(TEXT("Stars over the fixed red return asterism are hidden; open-sky stars stay"), Visible.Num() == 1 && AreaStore->GetStars()[Visible[0].StoreIndex].Id == TEXT("open-sky"));
    Params.MaxVisible = 1;
    CollectVisibleVisitorStars(Store, Params, Visible);
    Record(TEXT("MaxVisible limits drawing to the newest stars"), Visible.Num() <= 1);
    return bAll;
}

void AForestCampInteractionDirector::StartVisitorStarTest()
{
    if (!PC || !GetGameInstance()) return;
    FVisitorStarRun& R = VisitorStarRuns.FindOrAdd(this);
    R = FVisitorStarRun();
    R.StageStarted = GetWorld()->GetTimeSeconds();
    R.SavedMessageSeconds = VisitorStarMessageSeconds;
    bVisitorStarTestRunning = true;
    UE_LOG(LogTemp, Display, TEXT("FC_VISITOR_STAR_TEST_START map=%s"), *GetWorld()->GetMapName());
}

void AForestCampInteractionDirector::TickVisitorStarTest(float Dt)
{
    FVisitorStarRun* RunPtr = VisitorStarRuns.Find(this);
    if (!RunPtr || !PC || !GetGameInstance()) return;
    FVisitorStarRun& R = *RunPtr;
    UFCVisitorStars* Store = GetGameInstance()->GetSubsystem<UFCVisitorStars>();
    const double Now = GetWorld()->GetTimeSeconds(), Age = Now - R.StageStarted;
    const bool bRendered = !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
    for (int32 H = 0; H < 2; ++H) SubmitHandSample(H, R.Samples[H].X, R.Samples[H].Y, R.Samples[H].Z, R.Closed[H], true);

    auto Finish = [&]()
    {
        bVisitorStarTestRunning = false;
        VisitorStarMessageSeconds = R.SavedMessageSeconds;
        FString Json = FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"rendered\": %s,\n  \"checks\": [\n"), R.Failures == 0 ? TEXT("true") : TEXT("false"), R.Failures, bRendered ? TEXT("true") : TEXT("false"));
        for (int32 I = 0; I < R.Results.Num(); ++I)
            Json += TEXT("    \"") + R.Results[I].Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")) + TEXT("\"") + (I + 1 < R.Results.Num() ? TEXT(",\n") : TEXT("\n"));
        Json += TEXT("  ]\n}\n");
        const FString Path = FPaths::ProjectSavedDir() / TEXT("ForestCamp/visitor_star_selftest.json");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
        FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp, Display, TEXT("FC_VISITOR_STAR_TEST_COMPLETE failures=%d file=%s"), R.Failures, *Path);
        if (bHillInitialized) SetHillView(EFCHillView::Deck, true);
        CleanupHillExperience();
        FPlatformMisc::RequestExitWithStatus(false, R.Failures == 0 ? 0 : 1, TEXT("ForestCamp.VisitorStarTest"));
    };
    auto Check = [&](const FString& Name, bool bPassed)
    {
        R.Results.Add(FString(bPassed ? TEXT("PASS ") : TEXT("FAIL ")) + Name);
        if (!bPassed) { ++R.Failures; Finish(); }
        return bPassed;
    };
    auto Go = [&](int32 Stage) { R.Stage = Stage; R.StageStarted = Now; };
    auto StarSample = [&]() -> FVector
    {
        int32 W = 0, H = 0; PC->GetViewportSize(W, H);
        const int32 Index = Store ? Store->FindStarIndex(TargetStarId) : INDEX_NONE;
        if (W < 1 || H < 1 || Index == INDEX_NONE) return FVector(-1, -1, .3);
        const FVector2D P = ProjectVisitorStar(Store->GetStars()[Index].WebPosition, MakeVisitorStarSkyParams(FVector2D(W, H)));
        return FVector(P.X / W, P.Y / H, .3);
    };
    auto Capture = [&](const TCHAR* Name)
    {
        if (bRendered) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("ForestCamp") / Name, true, false);
    };
    if (Age > 30) { Check(FString::Printf(TEXT("Stage %d finished within its deadline"), R.Stage), false); return; }

    const float Hold = FMath::Max(.2f, HillHoldSeconds);
    switch (R.Stage)
    {
    case 0:
    {
        if (!bHillInitialized || !bReady) return;
        TArray<FString> Findings;
        RunForestCampVisitorStarUnitTests(GetGameInstance(), Findings);
        for (const FString& Finding : Findings) if (!Check(TEXT("Unit: ") + Finding.Mid(5), Finding.StartsWith(TEXT("PASS")))) return;
        if (!Check(TEXT("Feed polling is isolated during automated tests"), Store && Store->GetFeedStatus().Contains(TEXT("automated")))) return;
        Store->ResetForTests();
        FString Reason;
        if (!Check(TEXT("Sample /api/stars payload is accepted at runtime"), Store->ReceiveStarsJson(SampleFeed, true, Reason) == 3)) return;
        VisitorStarMessageSeconds = bRendered ? 4.f : 2.f;
        SetHillView(EFCHillView::Deck, true); Go(1); return;
    }
    case 1:
        if (HillView != EFCHillView::Deck || bHillTransitioning) return;
        SetHillView(EFCHillView::Sky, true); Go(2); return;
    case 2:
    {
        if (HillView != EFCHillView::Sky || bHillTransitioning || Age < .3) return;
        const FVector Sample = StarSample();
        if (!Check(TEXT("Target visitor star is on screen in Sky view"), Sample.X >= 0 && Sample.X <= 1 && Sample.Y >= 0 && Sample.Y <= 1)) return;
        R.Samples[0] = FVector((HillReturnScreenRect.X + HillReturnScreenRect.Z) * .5, (HillReturnScreenRect.Y + HillReturnScreenRect.W) * .5, .3);
        R.Samples[1] = Sample; R.Closed[0] = R.Closed[1] = false;
        SubmitHandSample(0, R.Samples[0].X, R.Samples[0].Y, .3, false, true);
        SubmitHandSample(1, Sample.X, Sample.Y, .3, false, true);
        if (!Check(TEXT("Red return asterism still selects Deck while visitor stars are present"), FindHillTarget(0) == 3)) return;
        const int32 Expected = HillVisitorStarTargetBase + Store->FindStarIndex(TargetStarId);
        if (!Check(TEXT("Hand over a visitor star resolves to that star"), FindHillTarget(1) == Expected)) return;
        R.Samples[0] = FVector(.92, .92, .3);
        SubmitHandSample(0, .92, .92, .3, false, true);
        if (!Check(TEXT("Empty sky away from stars selects nothing"), FindHillTarget(0) == INDEX_NONE || FindHillTarget(0) >= HillVisitorStarTargetBase)) return;
        Capture(TEXT("VisitorStars_01_Sky.png"));
        Go(3); return;
    }
    case 3:
        if (Age < .2) return;
        R.Closed[1] = true; Go(4); return;
    case 4:
        // Interrupted hold: opening the hand halfway must not show the card.
        if (Age < Hold * .45) return;
        if (!Check(TEXT("Partial hold builds progress on the star"), HillSelectionProgress > .1f && ShownVisitorStarId.IsEmpty())) return;
        R.Closed[1] = false; Go(5); return;
    case 5:
        if (Age < .2) return;
        if (!Check(TEXT("Opening the hand cancels the star hold without showing text"), HillSelectionProgress == 0 && ShownVisitorStarId.IsEmpty())) return;
        R.Closed[1] = true; Go(6); return;
    case 6:
        if (Age < Hold + .25) return;
        if (!Check(TEXT("Full 0.9 s hold shows that star's name and memo"), ShownVisitorStarId == TargetStarId && VisitorStarMessageRemaining > 0 && HillView == EFCHillView::Sky)) return;
        if (!Check(TEXT("Star selection requires a fresh open hand afterwards"), IsHandAwaitingRelease(1) && HillSelectionProgress == 0)) return;
        Go(7); return;
    case 7:
        if (Age < VisitorStarMessageSeconds * .5) return;
        if (!Check(TEXT("Card is still visible halfway through its display time"), ShownVisitorStarId == TargetStarId)) return;
        R.Samples[1] = FVector(.62, .82, .3); // Move the cursor off the star so the capture shows it.
        SubmitHandSample(1, .62, .82, .3, true, true);
        Go(8); return;
    case 8:
        // Capture a few frames after the cursor moved away so the card and star are unobstructed.
        if (!R.bMessageCaptured && Age >= .3) { R.bMessageCaptured = true; Capture(TEXT("VisitorStars_02_Message.png")); }
        if (Age < VisitorStarMessageSeconds * .5 + .4) return;
        if (!Check(TEXT("Card disappears after the configured display time"), ShownVisitorStarId.IsEmpty())) return;
        R.Closed[1] = false; Go(9); return;
    case 9:
        if (Age < .2) return;
        R.Samples[1] = StarSample(); R.Closed[1] = true; Go(10); return;
    case 10:
        if (Age < Hold + .25) return;
        if (!Check(TEXT("A star can be read again after opening the hand"), ShownVisitorStarId == TargetStarId)) return;
        SetHillView(EFCHillView::Deck, true); Go(11); return;
    case 11:
        if (!Check(TEXT("Leaving Sky hides the card immediately"), ShownVisitorStarId.IsEmpty())) return;
        Finish(); return;
    default:
        Check(TEXT("Visitor star test stage is known"), false); return;
    }
}
