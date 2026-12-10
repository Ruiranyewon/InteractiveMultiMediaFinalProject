#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ForestCampConstellations.generated.h"

class AHUD;
class UCanvas;
class UWorld;

UENUM(BlueprintType)
enum class EFCConstellationResult : uint8
{
    Accepted,
    Duplicate,
    Rejected,
    PersistenceFailed
};

USTRUCT(BlueprintType)
struct FORESTCAMPINTERACTION_API FFCConstellation
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Hill|Constellations") FString Id;
    UPROPERTY(BlueprintReadOnly, Category="Hill|Constellations") TArray<FVector2D> Points;
    UPROPERTY(BlueprintReadOnly, Category="Hill|Constellations") TArray<FIntPoint> Edges;
    UPROPERTY(BlueprintReadOnly, Category="Hill|Constellations") FLinearColor Color = FLinearColor::White;
    UPROPERTY(BlueprintReadOnly, Category="Hill|Constellations") FString CreatedAt;
    UPROPERTY(BlueprintReadOnly, Category="Hill|Constellations") bool bSample = false;
};

/** Session-independent visitor drawings. One subsystem survives all OpenLevel calls.
 * Receives data only; it never starts a listener, changes a view, or resets the clock.
 */
UCLASS()
class FORESTCAMPINTERACTION_API UFCHillConstellations : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UFCHillConstellations();
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    UFUNCTION(BlueprintCallable, Category="Hill|Constellations")
    EFCConstellationResult ReceiveConstellationJson(const FString& Json, FString& OutReason);
    UFUNCTION(BlueprintPure, Category="Hill|Constellations") int32 GetUserCount() const;
    UFUNCTION(BlueprintPure, Category="Hill|Constellations") FString GetStorageStatus() const { return StorageStatus; }

    // Index 0 is always the built-in sample. User records retain arrival order.
    const TArray<FFCConstellation>& GetConstellations() const { return Constellations; }
    static bool ParseConstellationJson(const FString& Json, FFCConstellation& OutValue, FString& OutReason);
    static FFCConstellation MakeSample();
    static constexpr int32 MaxUserConstellations = 32;
    static constexpr int32 MaxPoints = 32;
    static constexpr int32 MaxEdges = 48;
    static constexpr int32 MaxJsonBytes = 16384;
    static constexpr int32 MaxDiskBytes = 524288;
    static constexpr int32 MaxVisibleUserConstellations = 4;

private:
    UPROPERTY() TArray<FFCConstellation> Constellations;
    FString StorageFile;
    FString StorageStatus;
    bool bStorageWritable = true;
    // Only the isolated self-test friend can enable this failure injection.
    bool bForceReplaceFailureForTests = false;
    bool LoadFromDisk(FString& OutReason);
    bool SaveToDisk(const TArray<FFCConstellation>& Values, FString& OutReason) const;
    friend FORESTCAMPINTERACTION_API bool RunForestCampConstellationSelfTests(UWorld* World, TArray<FString>& Findings);
};

/** Artistic common-clock rotation: 22:00 = 0, midnight = 30, 02:00 = 60 degrees. */
FORESTCAMPINTERACTION_API double GetHillSkyRotationRadians(double ExhibitionHour);
/** Rotate a normalized base point around the fixed pole in pixel space (no aspect stretching). */
FORESTCAMPINTERACTION_API FVector2D ProjectHillSkyPoint(FVector2D BaseNormalized, FVector2D Viewport, FVector2D PolarisNormalized, double ExhibitionHour);
/** A small round, softly fading star made from batched canvas triangles; no asset or UObject creation. */
FORESTCAMPINTERACTION_API void DrawHillSkyStar(UCanvas* Canvas, FVector2D Pixel, float Radius, FLinearColor Color);
/** A translucent connection quad; unlike canvas line primitives, it preserves Color.A. */
FORESTCAMPINTERACTION_API void DrawHillSkyConnection(UCanvas* Canvas, FVector2D A, FVector2D B, float Width, FLinearColor Color);
/** Hazy elliptical white/colored halo used as the Hill interaction affordance. */
/** A star with a soft core and thin tapering glint rays (twinkle look). */
FORESTCAMPINTERACTION_API void DrawHillSparkleStar(UCanvas* Canvas, FVector2D Pixel, float Radius, FLinearColor Color, float RayLength, float Angle);
FORESTCAMPINTERACTION_API void DrawHillSoftGlow(UCanvas* Canvas, FVector2D Center, FVector2D Radius, FLinearColor Color);
/** Call only in Sky DrawHUD, before controls. The opaque background hides the world;
 * all celestial geometry shares the exhibition clock and excludes the fixed return target.
 */
FORESTCAMPINTERACTION_API void DrawHillConstellationSky(AHUD* HUD, UCanvas* Canvas, const UFCHillConstellations* Store, double ExhibitionHour, FVector2D PolarisNormalized, FVector4 FixedReturnRect);
FORESTCAMPINTERACTION_API bool RunForestCampConstellationSelfTests(UWorld* World, TArray<FString>& Findings);
