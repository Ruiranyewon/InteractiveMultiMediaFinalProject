#include "ForestCampInteraction.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Opt-in harness (-ForestCampFireResetTest on L_BaseCamp): shortened timers check that
// firewood size and powder color hold, then fade back gradually to the original fire.
namespace
{
struct FFireResetRun { int32 Stage = 0; double T0 = 0; TArray<FString> Results; int32 Failures = 0; float SavedHold = 40, SavedFade = 6; };
TMap<TWeakObjectPtr<AForestCampInteractionDirector>, FFireResetRun> FireResetRuns;
const FLinearColor Violet(.38f, .035f, 1.f), Warm(1.f, .20f, .025f);
}

void AForestCampInteractionDirector::StartFireResetTest()
{
    FFireResetRun& R = FireResetRuns.FindOrAdd(this);
    R = FFireResetRun(); R.SavedHold = FireEffectHoldSeconds; R.SavedFade = FireResetFadeSeconds;
    bFireResetTestRunning = true;
    UE_LOG(LogTemp, Display, TEXT("FC_FIRE_RESET_TEST_START"));
}

void AForestCampInteractionDirector::TickFireResetTest()
{
    FFireResetRun* Run = FireResetRuns.Find(this);
    if (!Run || !GetGameInstance()) return;
    FFireResetRun& R = *Run;
    auto* S = GetGameInstance()->GetSubsystem<UFCSessionState>();
    const double Now = FPlatformTime::Seconds(), Age = Now - R.T0;
    const float Hold = 1.5f, Fade = 1.2f;
    const float Full = InitialFireScale + FireScalePerLog * 3;
    auto Finish = [&]()
    {
        bFireResetTestRunning = false; FireEffectHoldSeconds = R.SavedHold; FireResetFadeSeconds = R.SavedFade;
        FString Json = FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"checks\": [\n"), R.Failures == 0 ? TEXT("true") : TEXT("false"), R.Failures);
        for (int32 I = 0; I < R.Results.Num(); ++I) Json += TEXT("    \"") + R.Results[I] + TEXT("\"") + (I + 1 < R.Results.Num() ? TEXT(",\n") : TEXT("\n"));
        Json += TEXT("  ]\n}\n");
        const FString Path = FPaths::ProjectSavedDir() / TEXT("ForestCamp/fire_reset_selftest.json");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
        FFileHelper::SaveStringToFile(Json, *Path);
        UE_LOG(LogTemp, Display, TEXT("FC_FIRE_RESET_TEST_COMPLETE failures=%d file=%s"), R.Failures, *Path);
        FPlatformMisc::RequestExitWithStatus(false, R.Failures == 0 ? 0 : 1, TEXT("ForestCamp.FireResetTest"));
    };
    auto Check = [&](const FString& Name, bool bPassed)
    {
        R.Results.Add(FString(bPassed ? TEXT("PASS ") : TEXT("FAIL ")) + Name);
        if (!bPassed) { ++R.Failures; Finish(); }
        return bPassed;
    };
    auto Apply = [&]()
    {
        Fuel = 3; FireColor = Violet; FireColorName = TEXT("Violet");
        StartFireEffectTimer(true); StartFireEffectTimer(false); SaveFireState();
        R.T0 = FPlatformTime::Seconds();
    };
    if (R.Stage > 0 && Age > 20) { Check(FString::Printf(TEXT("Stage %d within deadline"), R.Stage), false); return; }
    switch (R.Stage)
    {
    case 0:
        if (!bReady || !S) return;
        FireEffectHoldSeconds = Hold; FireResetFadeSeconds = Fade;
        Apply(); R.Stage = 1; return;
    case 1:
        if (Age < 1.0) return;
        if (!Check(TEXT("Before the hold time ends, fuel 3 and violet stay"), Fuel == 3 && FireColor.Equals(Violet, .001f) && FireColorName == TEXT("Violet") && FireFuelSecondsLeft > 0 && FireColorSecondsLeft > 0)) return;
        if (!Check(TEXT("Flame has grown toward the 3-log size"), CurrentFireScale > InitialFireScale + FireScalePerLog * 2)) return;
        R.Stage = 2; return;
    case 2:
    {
        if (Age < Hold + Fade * .5) return;
        const bool bColorBetween = !FireColor.Equals(Violet, .01f) && !FireColor.Equals(Warm, .01f) && FireColor.R > Violet.R && FireColor.R < Warm.R;
        if (!Check(TEXT("After the hold: fuel resets to 0 and the session saves it"), Fuel == 0 && S->Fuel == 0)) return;
        if (!Check(TEXT("Mid-fade: flame size is between 3-log and original (gradual shrink)"), CurrentFireScale < Full - .01f && CurrentFireScale > InitialFireScale + .01f)) return;
        if (!Check(TEXT("Mid-fade: color is between violet and the original warm orange"), bColorBetween)) return;
        R.Stage = 3; return;
    }
    case 3:
        if (Age < Hold + Fade + .4) return;
        if (!Check(TEXT("After the fade: original warm orange and name restored"), FireColor.Equals(Warm, .001f) && FireColorName == TEXT("Warm orange") && S->ColorName == TEXT("Warm orange"))) return;
        if (!Check(TEXT("After the fade: flame is back to the original size"), FMath::IsNearlyEqual(CurrentFireScale, InitialFireScale, .01f) && FireFuelSecondsLeft == 0 && FireColorSecondsLeft == 0)) return;
        Apply(); R.Stage = 4; return;
    case 4:
        if (Age < Hold + Fade * .4) return;
        // A visitor adds a log during the fade: fading stops and a fresh 40 s (here 1.5 s) starts.
        Fuel = 1; StartFireEffectTimer(true); SaveFireState();
        if (!Check(TEXT("New firewood during the fade restarts the hold timer"), !bFireFuelFading && S->FireFuelExpiresAt > Now)) return;
        R.Stage = 5; R.T0 = Now; return;
    case 5:
        if (Age < .6) return;
        if (!Check(TEXT("Restarted fire keeps the new log size"), Fuel == 1 && CurrentFireScale > InitialFireScale + FireScalePerLog * .5f)) return;
        Finish(); return;
    default: return;
    }
}
