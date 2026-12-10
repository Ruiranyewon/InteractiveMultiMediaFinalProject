#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ForestCampVisitorStars.generated.h"

class FJsonObject;
class UCanvas;
class UGameInstance;

/** One visitor star made on the campealing web page (Supabase `stars` row). */
USTRUCT(BlueprintType)
struct FORESTCAMPINTERACTION_API FFCVisitorStar
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FString Id;
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FString Name;
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FString Message;
    /** Web canvas position in percent: (0,0) top-left, (50,50) canvas center = Polaris, (100,100) bottom-right. */
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FVector2D WebPosition = FVector2D(50, 50);
    /** Web slider value (3..9 on the current page). */
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") float Size = 5.f;
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FLinearColor Color = FLinearColor::White;
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FString ColorHex;
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FString CreatedAt;
    /** True when the record came from the HTTP snapshot; snapshots replace only these records. */
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") bool bFromFeed = false;
};

/** Screen placement of a visible visitor star for one frame. */
struct FORESTCAMPINTERACTION_API FFCVisitorStarScreen
{
    int32 StoreIndex = INDEX_NONE;
    FVector2D Pixel = FVector2D::ZeroVector;
    float Radius = 1.f;
};

/** Everything that decides where/how big visitor stars appear. Shared by HUD drawing and hand picking. */
struct FORESTCAMPINTERACTION_API FFCVisitorStarSkyParams
{
    FVector2D Viewport = FVector2D(1280, 720);
    FVector2D PolarisNormalized = FVector2D(.5, .48);
    double ExhibitionHour = 22.0;
    /** Sky distance, as a fraction of min(viewport W,H), from Polaris to the web canvas top/bottom edge. */
    float SkyRadius = .42f;
    /** Web canvas width / height. Keeps the visitor's placement shape instead of stretching it. */
    float WebAspect = 1.15f;
    float SizeScale = 1.f;
    FVector4 ReturnRect = FVector4(.04, .08, .19, .19);
    int32 MaxVisible = 120;
};

/** Keeps visitor stars across OpenLevel and polls the campealing web API.
 * The web feed is the source of truth: a successful snapshot replaces earlier feed records,
 * so a star removed from the database also disappears from the exhibition sky.
 * A failed/invalid response never clears what is already shown.
 */
UCLASS()
class FORESTCAMPINTERACTION_API UFCVisitorStars : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    /** Start/stop polling. Calling again with the same values keeps the running timer. */
    UFUNCTION(BlueprintCallable, Category="Hill|VisitorStars")
    void ConfigureFeed(const FString& Url, float IntervalSeconds, bool bEnabled);
    UFUNCTION(BlueprintCallable, Category="Hill|VisitorStars") void RequestRefreshNow();

    /** A JSON array is treated as a full snapshot (like GET /api/stars); a single object is added/updated.
     * Returns the number of usable stars in the payload, or -1 when the payload was rejected. */
    UFUNCTION(BlueprintCallable, Category="Hill|VisitorStars")
    int32 ReceiveStarsJson(const FString& Json, bool bTreatArrayAsSnapshot, FString& OutReason);

    UFUNCTION(BlueprintPure, Category="Hill|VisitorStars") int32 GetStarCount() const { return Stars.Num(); }
    UFUNCTION(BlueprintPure, Category="Hill|VisitorStars") FString GetFeedStatus() const { return FeedStatus; }
    UFUNCTION(BlueprintPure, Category="Hill|VisitorStars") FString GetFeedUrl() const { return FeedUrl; }
    UFUNCTION(BlueprintPure, Category="Hill|VisitorStars") bool FindStar(const FString& Id, FFCVisitorStar& OutStar) const;

    const TArray<FFCVisitorStar>& GetStars() const { return Stars; }
    int32 FindStarIndex(const FString& Id) const;
    /** Monotonic counter that increases whenever the star list changes. */
    int32 GetRevision() const { return Revision; }
    /** Test-only: clear records without touching the cache file. */
    void ResetForTests() { Stars.Reset(); ++Revision; }

    static bool ParseStarObject(const TSharedPtr<FJsonObject>& Object, FFCVisitorStar& Out, FString& OutReason);
    static bool ParseHexColor(const FString& Hex, FLinearColor& OutColor);

    static constexpr int32 MaxStars = 500;
    static constexpr int32 MaxNameChars = 40;
    static constexpr int32 MaxMessageChars = 200;
    static constexpr int32 MaxResponseBytes = 1048576;

private:
    UPROPERTY() TArray<FFCVisitorStar> Stars;
    FString FeedUrl;
    FString FeedStatus = TEXT("Visitor star feed not configured.");
    FString CacheFile;
    float PollSeconds = 5.f;
    bool bFeedEnabled = false;
    bool bRequestInFlight = false;
    bool bCacheEnabled = true;
    bool bCommandLineOverride = false;
    int32 Revision = 0;
    double NextPollAt = 0;
    FTSTicker::FDelegateHandle TickerHandle;

    bool Tick(float DeltaSeconds);
    void SendRequest();
    void HandleResponse(bool bSucceeded, int32 HttpCode, const FString& Body);
    bool ApplySnapshot(const TArray<FFCVisitorStar>& Incoming);
    void SaveCache() const;
    void LoadCache();
};

/** Base (unrotated) sky pixel for a web position: canvas center goes to Polaris. */
FORESTCAMPINTERACTION_API FVector2D VisitorStarBasePixel(FVector2D WebPercent, const FFCVisitorStarSkyParams& Params);
/** Final screen pixel: base pixel rotated about Polaris with the same exhibition clock as the rest of the sky. */
FORESTCAMPINTERACTION_API FVector2D ProjectVisitorStar(FVector2D WebPercent, const FFCVisitorStarSkyParams& Params);
FORESTCAMPINTERACTION_API float VisitorStarRadius(float WebSize, float CanvasScale, float SizeScale);
/** Stars that are on screen and outside the fixed red return area, newest MaxVisible records only. */
FORESTCAMPINTERACTION_API void CollectVisibleVisitorStars(const UFCVisitorStars* Store, const FFCVisitorStarSkyParams& Params, TArray<FFCVisitorStarScreen>& Out);
/** Draw visitor stars (call in Sky DrawHUD after DrawHillConstellationSky). SelectedId gets a soft ring. */
FORESTCAMPINTERACTION_API void DrawHillVisitorStars(UCanvas* Canvas, const UFCVisitorStars* Store, const FFCVisitorStarSkyParams& Params, const FString& SelectedId);
/** Pure parsing/mapping checks. Scratch stores are created inside GameInstance (subsystem ClassWithin). */
FORESTCAMPINTERACTION_API bool RunForestCampVisitorStarUnitTests(UGameInstance* GameInstance, TArray<FString>& Findings);
