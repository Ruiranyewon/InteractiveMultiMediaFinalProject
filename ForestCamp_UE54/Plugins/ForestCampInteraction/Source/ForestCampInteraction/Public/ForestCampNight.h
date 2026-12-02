#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ForestCampNight.generated.h"

class ADirectionalLight;
class ASkyLight;
class APostProcessVolume;

/** One clock for the whole play/exhibition session, including level loads. */
UCLASS()
class FORESTCAMPINTERACTION_API UFCExhibitionClock : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly, Category="Exhibition|Clock") bool bStarted = false;
    UPROPERTY(BlueprintReadOnly, Category="Exhibition|Clock") bool bPreviewMode = false;
    UPROPERTY(BlueprintReadOnly, Category="Exhibition|Clock") double ExhibitionDurationSeconds = 28800.0;
    UPROPERTY(BlueprintReadOnly, Category="Exhibition|Clock") double StartHour = 22.0;
    UPROPERTY(BlueprintReadOnly, Category="Exhibition|Clock") double NightSpanHours = 4.0;

    /** Does nothing after the first call, so OpenLevel cannot restart the exhibition. */
    UFUNCTION(BlueprintCallable, Category="Exhibition|Clock")
    bool StartIfNeeded(double DurationSeconds=28800.0, double InStartHour=22.0, double InNightSpanHours=4.0, bool PreviewMode=false);
    UFUNCTION(BlueprintCallable, Category="Exhibition|Clock") void ResetExhibition();
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") double GetElapsedSeconds() const;
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") double GetProgress() const;
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") double GetVirtualHour() const;
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") FString GetTimeLabel() const;
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") bool IsNextDay() const;
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") bool IsFinished() const;

    // Deterministic mapping shared by production clock and boundary tests.
    static double ProgressAtElapsed(double ElapsedSeconds, double DurationSeconds);
    static double HourAtElapsed(double ElapsedSeconds, double DurationSeconds, double InStartHour=22.0, double InNightSpanHours=4.0);
    void RunSelfTests(const FString& WorldName, bool NewlyStarted);

private:
    double StartTimeSeconds = 0.0;
    double TestedStartTimeSeconds = 0.0;
    bool bSelfTestsStarted = false;
    int32 TestFailures = 0;
    TArray<FString> TestResults;
    TArray<FString> VisitedTestWorlds;
    void Check(const FString& Description, bool Passed);
    void WriteSelfTestReport() const;
};

/** Artistic 22:00--02:00 moon arc; runtime time is supplied by the shared clock. */
UCLASS(Blueprintable)
class FORESTCAMPINTERACTION_API AForestCampNightDirector : public AActor
{
    GENERATED_BODY()
public:
    AForestCampNightDirector();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Clock", meta=(ClampMin="1.0", UIMin="60.0", UIMax="28800.0", Units="s"))
    double ExhibitionDurationSeconds = 28800.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Clock", meta=(ClampMin="0.0", ClampMax="23.999"))
    double StartHour = 22.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Clock", meta=(ClampMin="0.01", ClampMax="24.0"))
    double NightSpanHours = 4.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Preview", meta=(ClampMin="0.0", ClampMax="1.0"))
    float EditorPreviewProgress = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights") TObjectPtr<ADirectionalLight> MoonLight;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights") TObjectPtr<ASkyLight> SkyLight;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights") TObjectPtr<APostProcessVolume> ExposureVolume;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights", meta=(ClampMin="0.0", Units="lx")) float MoonIntensity = 2.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights", meta=(ClampMin="0.0")) float SkyIntensity = 0.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights", meta=(ClampMin="0.0", ClampMax="1.0")) float MidnightIntensityMultiplier = 0.7f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights") float ExposureEV100 = 4.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Lights") FLinearColor MoonColor = FLinearColor(0.48f,0.62f,1.0f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Moon arc") FRotator MoonStartRotation = FRotator(-30.0f,-70.0f,0.0f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Moon arc") FRotator MoonMidnightRotation = FRotator(-55.0f,-10.0f,0.0f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Exhibition|Moon arc") FRotator MoonEndRotation = FRotator(-35.0f,50.0f,0.0f);

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Exhibition|State") FString CurrentTimeLabel = TEXT("22:00");
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Exhibition|State") double CurrentProgress = 0.0;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Exhibition|State") bool bNextDay = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Exhibition|State") bool bFinished = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Exhibition|State") bool bPreviewMode = false;

    UFUNCTION(BlueprintCallable, Category="Exhibition|Clock") void ResetExhibition();
    UFUNCTION(BlueprintPure, Category="Exhibition|Clock") UFCExhibitionClock* GetExhibitionClock() const;
    UFUNCTION(BlueprintCallable, CallInEditor, Category="Exhibition|Preview") void ApplyEditorPreview();

private:
    void ApplyLighting(double Progress);
};
