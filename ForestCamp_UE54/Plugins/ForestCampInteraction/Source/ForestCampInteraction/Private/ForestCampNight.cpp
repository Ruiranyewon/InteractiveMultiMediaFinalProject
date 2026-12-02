#include "ForestCampNight.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/GameInstance.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace ForestCampNight
{
    constexpr double DefaultDuration = 8.0 * 60.0 * 60.0;
    double WrapHour(double Hour)
    {
        const double Wrapped = FMath::Fmod(Hour, 24.0);
        return Wrapped < 0.0 ? Wrapped + 24.0 : Wrapped;
    }
    FString TimeLabel(double Hour)
    {
        const int32 Minutes = FMath::FloorToInt(WrapHour(Hour) * 60.0 + 0.000001) % 1440;
        return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
    }
}

bool UFCExhibitionClock::StartIfNeeded(double DurationSeconds, double InStartHour, double InNightSpanHours, bool PreviewMode)
{
    if (bStarted) return false;
    ExhibitionDurationSeconds = FMath::IsFinite(DurationSeconds) && DurationSeconds > 0.0 ? DurationSeconds : ForestCampNight::DefaultDuration;
    StartHour = ForestCampNight::WrapHour(FMath::IsFinite(InStartHour) ? InStartHour : 22.0);
    NightSpanHours = FMath::IsFinite(InNightSpanHours) && InNightSpanHours > 0.0 ? InNightSpanHours : 4.0;
    bPreviewMode = PreviewMode;
    StartTimeSeconds = FPlatformTime::Seconds();
    bStarted = true;
    UE_LOG(LogTemp, Display, TEXT("FC_NIGHT_CLOCK_STARTED duration=%.0f real seconds start=%.2f span=%.2f preview=%d"), ExhibitionDurationSeconds, StartHour, NightSpanHours, bPreviewMode ? 1 : 0);
    return true;
}

void UFCExhibitionClock::ResetExhibition()
{
    StartTimeSeconds = FPlatformTime::Seconds();
    bStarted = true;
}

double UFCExhibitionClock::GetElapsedSeconds() const
{
    return bStarted ? FMath::Max(0.0, FPlatformTime::Seconds() - StartTimeSeconds) : 0.0;
}

double UFCExhibitionClock::ProgressAtElapsed(double ElapsedSeconds, double DurationSeconds)
{
    if (!FMath::IsFinite(ElapsedSeconds)) return 0.0;
    const double Duration = FMath::IsFinite(DurationSeconds) && DurationSeconds > 0.0 ? DurationSeconds : ForestCampNight::DefaultDuration;
    return FMath::Clamp(ElapsedSeconds / Duration, 0.0, 1.0);
}

double UFCExhibitionClock::HourAtElapsed(double ElapsedSeconds, double DurationSeconds, double InStartHour, double InNightSpanHours)
{
    return ForestCampNight::WrapHour(InStartHour + ProgressAtElapsed(ElapsedSeconds, DurationSeconds) * InNightSpanHours);
}

double UFCExhibitionClock::GetProgress() const { return ProgressAtElapsed(GetElapsedSeconds(), ExhibitionDurationSeconds); }
double UFCExhibitionClock::GetVirtualHour() const { return HourAtElapsed(GetElapsedSeconds(), ExhibitionDurationSeconds, StartHour, NightSpanHours); }
FString UFCExhibitionClock::GetTimeLabel() const { return ForestCampNight::TimeLabel(GetVirtualHour()); }
bool UFCExhibitionClock::IsNextDay() const { return StartHour + GetProgress() * NightSpanHours >= 24.0; }
bool UFCExhibitionClock::IsFinished() const { return bStarted && GetProgress() >= 1.0; }

void UFCExhibitionClock::Check(const FString& Description, bool Passed)
{
    TestResults.Add((Passed ? TEXT("PASS ") : TEXT("FAIL ")) + Description);
    if (!Passed) ++TestFailures;
    UE_LOG(LogTemp, Display, TEXT("FC_NIGHT_SELFTEST %s %s"), Passed ? TEXT("PASS") : TEXT("FAIL"), *Description);
}

void UFCExhibitionClock::RunSelfTests(const FString& WorldName, bool NewlyStarted)
{
    if (!bSelfTestsStarted)
    {
        bSelfTestsStarted = true;
        TestedStartTimeSeconds = StartTimeSeconds;
        const double ExpectedHours[] = {22.0, 23.0, 0.0, 1.0, 2.0};
        for (int32 Index = 0; Index < 5; ++Index)
        {
            const double RealSeconds = Index * 7200.0;
            const double Actual = HourAtElapsed(RealSeconds, 28800.0);
            Check(FString::Printf(TEXT("%d real hours map to %s"), Index * 2, *ForestCampNight::TimeLabel(ExpectedHours[Index])), FMath::IsNearlyEqual(Actual, ExpectedHours[Index], 0.0000001));
        }
        Check(TEXT("Negative elapsed time clamps to 22:00"), FMath::IsNearlyEqual(HourAtElapsed(-30.0, 28800.0), 22.0));
        Check(TEXT("After eight hours the clock holds 02:00"), FMath::IsNearlyEqual(HourAtElapsed(999999.0, 28800.0), 2.0));
        Check(TEXT("One real second advances half a virtual second"), FMath::IsNearlyEqual((HourAtElapsed(1.0, 28800.0)-22.0)*3600.0, 0.5, 0.000001));
        Check(TEXT("Midnight occurs after four real hours"), ForestCampNight::TimeLabel(HourAtElapsed(14400.0, 28800.0)) == TEXT("00:00"));
        Check(TEXT("Invalid duration falls back to eight hours"), FMath::IsNearlyEqual(HourAtElapsed(14400.0, 0.0), 0.0));
        const double ExistingDuration = ExhibitionDurationSeconds;
        const double ExistingStart = StartTimeSeconds;
        const bool Changed = StartIfNeeded(60.0, 9.0, 2.0, true);
        Check(TEXT("Repeated StartIfNeeded preserves session start and duration"), !Changed && ExistingDuration == ExhibitionDurationSeconds && ExistingStart == StartTimeSeconds);
    }
    if (!VisitedTestWorlds.Contains(WorldName))
    {
        Check(TEXT("Clock available in ") + WorldName, bStarted && FMath::IsFinite(GetElapsedSeconds()));
        if (!VisitedTestWorlds.IsEmpty()) Check(TEXT("Clock persists across level load into ") + WorldName, !NewlyStarted && StartTimeSeconds == TestedStartTimeSeconds);
        VisitedTestWorlds.Add(WorldName);
    }
    WriteSelfTestReport();
}

void UFCExhibitionClock::WriteSelfTestReport() const
{
    FString Json = FString::Printf(TEXT("{\n  \"passed\": %s,\n  \"failures\": %d,\n  \"configured_duration_seconds\": %.3f,\n  \"preview_mode\": %s,\n  \"levels_visited\": %d,\n  \"checks\": [\n"), TestFailures == 0 ? TEXT("true") : TEXT("false"), TestFailures, ExhibitionDurationSeconds, bPreviewMode ? TEXT("true") : TEXT("false"), VisitedTestWorlds.Num());
    for (int32 Index=0; Index<TestResults.Num(); ++Index)
    {
        Json += TEXT("    \"") + TestResults[Index].Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")) + TEXT("\"") + (Index+1<TestResults.Num() ? TEXT(",\n") : TEXT("\n"));
    }
    Json += TEXT("  ]\n}\n");
    const FString Path=FPaths::ProjectSavedDir()/TEXT("ForestCamp/night_clock_selftest.json");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    FFileHelper::SaveStringToFile(Json, *Path);
}

AForestCampNightDirector::AForestCampNightDirector()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickInterval = 0.1f;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AForestCampNightDirector::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (!GetWorld() || !GetWorld()->IsGameWorld()) ApplyEditorPreview();
}

void AForestCampNightDirector::ApplyEditorPreview()
{
    CurrentProgress = FMath::Clamp((double)EditorPreviewProgress, 0.0, 1.0);
    CurrentTimeLabel = ForestCampNight::TimeLabel(StartHour + CurrentProgress * NightSpanHours);
    bNextDay = StartHour + CurrentProgress * NightSpanHours >= 24.0;
    bFinished = CurrentProgress >= 1.0;
    ApplyLighting(CurrentProgress);
}

UFCExhibitionClock* AForestCampNightDirector::GetExhibitionClock() const
{
    const UGameInstance* Instance = GetGameInstance();
    return Instance ? Instance->GetSubsystem<UFCExhibitionClock>() : nullptr;
}

void AForestCampNightDirector::BeginPlay()
{
    Super::BeginPlay();
    UFCExhibitionClock* Clock = GetExhibitionClock();
    if (!Clock) return;
    double Duration = ExhibitionDurationSeconds;
    double PreviewDuration = 0.0;
    const bool Preview = FParse::Value(FCommandLine::Get(), TEXT("ForestCampNightPreview="), PreviewDuration) && FMath::IsFinite(PreviewDuration) && PreviewDuration > 0.0;
    if (Preview) Duration = PreviewDuration;
    const bool NewlyStarted = Clock->StartIfNeeded(Duration, StartHour, NightSpanHours, Preview);
    bPreviewMode = Clock->bPreviewMode;
    if (MoonLight && MoonLight->GetLightComponent()) MoonLight->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    if (SkyLight && SkyLight->GetLightComponent()) SkyLight->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    if (FParse::Param(FCommandLine::Get(), TEXT("ForestCampNightSelfTest"))) Clock->RunSelfTests(GetWorld()->GetMapName(), NewlyStarted);
    Tick(0.0f);
}

void AForestCampNightDirector::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (UFCExhibitionClock* Clock = GetExhibitionClock())
    {
        CurrentProgress = Clock->GetProgress();
        CurrentTimeLabel = Clock->GetTimeLabel();
        bNextDay = Clock->IsNextDay();
        bFinished = Clock->IsFinished();
        bPreviewMode = Clock->bPreviewMode;
        ApplyLighting(CurrentProgress);
    }
}

void AForestCampNightDirector::ResetExhibition()
{
    if (UFCExhibitionClock* Clock=GetExhibitionClock())
    {
        Clock->ResetExhibition();
        Tick(0.0f);
    }
    else { EditorPreviewProgress=0.0f; ApplyEditorPreview(); }
}

void AForestCampNightDirector::ApplyLighting(double Progress)
{
    const float T = (float)FMath::Clamp(Progress, 0.0, 1.0);
    const float HalfT = T<=0.5f ? T*2.0f : (T-0.5f)*2.0f;
    const FQuat From = (T<=0.5f ? MoonStartRotation : MoonMidnightRotation).Quaternion();
    const FQuat To = (T<=0.5f ? MoonMidnightRotation : MoonEndRotation).Quaternion();
    const float Dimmer=FMath::Lerp(1.0f,FMath::Clamp(MidnightIntensityMultiplier,0.0f,1.0f),FMath::Sin(T*PI));
    if (MoonLight)
    {
        MoonLight->SetActorRotation(FQuat::Slerp(From, To, HalfT));
        if (ULightComponent* Light=MoonLight->GetLightComponent())
        {
            Light->SetIntensity(FMath::Max(0.0f,MoonIntensity)*Dimmer);
            Light->SetLightColor(MoonColor, false);
        }
    }
    if (SkyLight && SkyLight->GetLightComponent()) SkyLight->GetLightComponent()->SetIntensity(FMath::Max(0.0f,SkyIntensity)*Dimmer);
    if (ExposureVolume)
    {
        ExposureVolume->bUnbound = true;
        auto& Settings=ExposureVolume->Settings;
        Settings.bOverride_AutoExposureMinBrightness = true;
        Settings.bOverride_AutoExposureMaxBrightness = true;
        Settings.AutoExposureMinBrightness = ExposureEV100;
        Settings.AutoExposureMaxBrightness = ExposureEV100;
    }
}
