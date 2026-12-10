#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HUD.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OSCMessage.h"
#include "ForestCampLakeTypes.h"
#include "ForestCampInteraction.generated.h"

class AStaticMeshActor;
class ACharacter;
class UOSCServer;
class UParticleSystem;
class UParticleSystemComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AForestCampCooler;
class ACameraActor;
class UGameViewportClient;
struct FFCVisitorStarSkyParams;
class USoundBase;
class UAudioComponent;

/** One feedback sound: a random variant is chosen per play. */
USTRUCT(BlueprintType)
struct FFCSoundCue
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<TObjectPtr<USoundBase>> Sounds;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="4")) float Volume = 1;
    /** Random pitch range (+/-) so repeated variants do not sound identical. Keep 0 for tonal chimes. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="0.2")) float PitchJitter = 0;
};

UENUM(BlueprintType)
enum class EFCHillView : uint8 { Entry, Deck, Sky };

UENUM(BlueprintType)
enum class EFCItemKind : uint8 { Firewood, TealPowder, RosePowder, VioletPowder };

USTRUCT(BlueprintType)
struct FFCHandState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FVector Sample = FVector(.5,.6,.3);
    UPROPERTY(BlueprintReadOnly) bool bGrip = false;
    UPROPERTY(BlueprintReadOnly) bool bTracked = true;
    UPROPERTY(BlueprintReadOnly) FVector WorldPosition = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) int32 HeldItem = INDEX_NONE;
    // Camera distance captured when an item is grabbed; the item stays on the cursor ray at this distance.
    float HeldDistance = 0;
    double LastSampleTime = 0;
};

USTRUCT(BlueprintType)
struct FFCItemBinding
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AStaticMeshActor> SourceActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EFCItemKind Kind = EFCItemKind::Firewood;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString DisplayName;
    FTransform Home;
    FVector CenterOffset = FVector::ZeroVector;
    int32 Holder = INDEX_NONE;
    double ReturnAt = 0;
};

USTRUCT(BlueprintType)
struct FFCTravelBinding
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AActor> SignActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName LevelName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString DisplayName;
};

UCLASS()
class FORESTCAMPINTERACTION_API UFCSessionState : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Fuel = 0;
    UPROPERTY() FLinearColor FireColor = FLinearColor(1.f,.20f,.025f);
    UPROPERTY() FString ColorName = TEXT("Warm orange");
    UPROPERTY() bool bInputModeInitialized = false;
    UPROPERTY() bool bOSCInputEnabled = false;
    UPROPERTY() bool bGyroModeInitialized = false;
    UPROPERTY() bool bGyroInputEnabled = false;
    UPROPERTY() int32 AutomationTravelStep = 0;
    UPROPERTY() int32 AutomationFailures = 0;
    UPROPERTY() TArray<FString> AutomationResults;
    // Platform-clock deadlines (seconds) for the temporary fire effects; survive OpenLevel. 0 = no timer.
    double FireFuelExpiresAt = 0;
    double FireColorExpiresAt = 0;
};

UCLASS(Blueprintable)
class FORESTCAMPINTERACTION_API AForestCampInteractionDirector : public AActor
{
    GENERATED_BODY()
public:
    AForestCampInteractionDirector();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Scene") bool bBaseCamp = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Presentation", meta=(ToolTip="Show target bounds, fish/cooler outlines, and the fire drop ring for editor debugging. Leave off for exhibition.")) bool bShowInteractionDebug = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Scene") TArray<FFCItemBinding> Items;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Scene") TArray<FFCTravelBinding> TravelSigns;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Scene") TArray<TObjectPtr<AActor>> OldFireLights;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat") TObjectPtr<AActor> SeatActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat") FVector SeatEye = FVector(-1193.3,269,168);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat") FVector StandPoint = FVector(-1193.3,119,150);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat") FRotator SeatFacing = FRotator(-16.5,90,0);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat") float SeatReach = 450;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat", meta=(ClampMin="60", ClampMax="110")) float SeatFieldOfView = 90;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat", meta=(ClampMin="0.2")) float SeatHoldSeconds = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Seat") bool bEnableSeatOutsideBaseCamp = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") FVector FirePosition = FVector(-1200,500,86);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") float FireDropRadius = 95;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") int32 MaximumFuel = 6;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire", meta=(ClampMin="0.05")) float InitialFireScale = .35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire", meta=(ClampMin="0.0")) float FireScalePerLog = .16f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") float BaseFireLumens = 420;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") float LumensPerFirewood = 90;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") TObjectPtr<UParticleSystem> FireTemplate;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") TObjectPtr<UMaterialInterface> FireTintMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Hands") TObjectPtr<UMaterialInterface> HandMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Hands") float MinimumReach = 40;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Hands") float MaximumReach = 450;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Hands", meta=(ClampMin="0", ClampMax="0.1", ToolTip="Screen-space margin (fraction of the viewport) added around each pickup's projected bounds. The cursor only has to be over the item on screen; hand depth is ignored.")) float ItemSelectionPadding = .015f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire", meta=(ToolTip="Releasing a held item counts as a drop when the cursor is over this fire volume as seen on screen (half extents around FirePosition + FireDropCenterOffset).")) FVector FireDropCenterOffset = FVector(0,0,67.5);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire") float FireDropHalfHeight = 112.5f;
    /** Firewood size and powder color last this long after the visitor's last firewood / powder, then fade back. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire", meta=(ClampMin="1", ClampMax="3600", Units="s")) float FireEffectHoldSeconds = 40.f;
    /** Duration of the gradual return to the original warm, small fire. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Fire", meta=(ClampMin="0", ClampMax="60", Units="s")) float FireResetFadeSeconds = 6.f;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") float FireFuelSecondsLeft = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") float FireColorSecondsLeft = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Hands") float MouseSensitivity = .0018f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Hands") float HandSmoothing = 18;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") bool bUseOSC = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") FString OSCListenAddress = TEXT("127.0.0.1");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") int32 OSCPort = 9000;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") FString LeftOSCAddress = TEXT("/forest/hand/left");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") FString RightOSCAddress = TEXT("/forest/hand/right");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") FVector InputMinimum = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") FVector InputMaximum = FVector::OneVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") bool bMirrorX = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") bool bInvertY = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|OSC") float TrackingTimeout = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp|Travel") float SignHoldSeconds = .9f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") bool bEnableLakeFishing = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") TObjectPtr<AActor> RodActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") TObjectPtr<AActor> BobberActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") TObjectPtr<AActor> CaughtFishActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") TObjectPtr<AForestCampCooler> CoolerActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") FRotator LakeEntryFacing = FRotator::ZeroRotator;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") FVector FishingWaterPoint = FVector(4250,-150,14);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") FVector RodTipLocalOffset = FVector(204,0,-3);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene") FVector2D FishDisplayScreenPosition = FVector2D(.50,.48);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Scene", meta=(ClampMin="30")) float FishDisplayDepth = 100;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Gyro") bool bUseGyroOSC = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Gyro") FString RodOSCAddress = TEXT("/forest/rod/rotation");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Gyro") FFCRodInputConfig RodInputConfig;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float BiteWaitSeconds = 8;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float BiteWindowSeconds = 8;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules") float CatchLiftDegrees = 25;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float CatchHoldSeconds = .2f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float PostureHoldSeconds = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0")) float PostureMaxAngularSpeed = 14;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules") float ReleasePitchDegrees = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules") float StoragePitchDegrees = -28;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.1")) float ReleaseToleranceDegrees = 8;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.1")) float StorageToleranceDegrees = 8;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.1")) float PostureRollToleranceDegrees = 12;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float ReleaseDurationSeconds = .8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float StoreDurationSeconds = .8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.05")) float PostActionCooldownSeconds = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules") ELakeStoreGesture StoreGesture = ELakeStoreGesture::ReleaseOrHold;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.1")) float StoreHoldSeconds = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Rules", meta=(ClampMin="0.1")) float StopHoldSeconds = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Selection") FVector4 LakeStopScreenRect = FVector4(.80,.70,.98,.79);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake|Selection", meta=(ClampMin="0", ClampMax="0.1")) float LakeSelectionPadding = .02f;

    UPROPERTY(BlueprintReadOnly, Category="Lake|State") ELakeFishingState LakeFishingState = ELakeFishingState::EntryView;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") FFCRodInputState RodState;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") FVector RodZeroDegrees = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") bool bLakeInputReady = false;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") bool bLakePostureConfigValid = true;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") float LakeActionProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") float LakeBiteProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") float LakeStopProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") float LakeStoreProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") float LakeStateSeconds = 0;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") FString LakeHint;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") int32 HeldFishHand = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") int32 StoredFishCount = 0;
    UPROPERTY(BlueprintReadOnly, Category="Lake|State") int32 ReleasedFishCount = 0;

    // Explicit bindings keep Hill camera navigation independent of Base/Lake seating.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Scene") bool bEnableHillExperience = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Constellations") bool bReceiveConstellationsOSC = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Views") TObjectPtr<ACameraActor> HillEntryViewActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Views") TObjectPtr<ACameraActor> HillDeckViewActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Views") TObjectPtr<ACameraActor> HillSkyViewActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Scene") TObjectPtr<AActor> HillDeckTarget;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Scene") TObjectPtr<AActor> HillTelescopeTarget;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Scene") TObjectPtr<AActor> HillStairsTarget;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Selection", meta=(ClampMin="0.2")) float HillHoldSeconds = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Views", meta=(ClampMin="0", ClampMax="3")) float HillTransitionSeconds = .6f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Selection", meta=(ClampMin="0", ClampMax="0.1")) float HillSelectionPadding = .02f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Selection", meta=(ClampMin="100")) float HillTargetMaxDistance = 2200;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Selection") FVector4 HillReturnScreenRect = FVector4(.04,.08,.19,.19);
    // Visitor-facing affordance: a soft white glow replaces floating target labels.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Presentation") FLinearColor HillHighlightColor = FLinearColor(1.f,.98f,.92f,1.f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Presentation", meta=(ClampMin="0", ClampMax="1", ToolTip="Peak opacity of the soft hover glow. 0.10 = 10%; pulse and hold progress never exceed it.")) float HillHighlightStrength = .10f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Presentation", meta=(ClampMin="1", ClampMax="3")) float HillHighlightSpread = 1.45f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Presentation", meta=(ClampMin="0.5", ClampMax="4")) float HillReturnArrowStarScale = 1.8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Sky") FVector2D HillPolarisScreenPosition = FVector2D(.5,.48);
    /** Skip the hidden 3D scene only during the full-screen sky; restore the prior viewport flag on exit. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|Sky") bool bHillSuppressWorldRendering = true;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") EFCHillView HillView = EFCHillView::Entry;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") bool bHillTransitioning = false;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") float HillSelectionProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") FString HillHint;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") bool bHillHighlightActive = false;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") int32 HillHighlightTarget = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly, Category="Hill|State") FVector4 HillHighlightRect = FVector4(0,0,0,0);
    UFUNCTION(BlueprintCallable, Category="Hill|Actions") void ReturnHillToEntry();
    UFUNCTION(BlueprintPure, Category="Hill|Selection") bool GetHillTargetScreenRect(AActor* Target, FVector4& OutRect) const;

    // Visitor stars from the campealing web page (GET /api/stars). Operator-tunable without code changes.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ToolTip="Poll the web star API. -ForestCampStarFeed=<url|off> on the command line overrides this and the URL.")) bool bPollVisitorStars = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars") FString VisitorStarFeedUrl = TEXT("https://campealing-gucz.vercel.app/api/stars");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="1", ClampMax="600", Units="s")) float VisitorStarPollSeconds = 5.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="0.05", ClampMax="2", ToolTip="Distance from Polaris to the web canvas top/bottom edge, as a fraction of the shorter screen side.")) float VisitorStarSkyRadius = .42f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="0.2", ClampMax="5", ToolTip="Web placement canvas width / height. Phone layout is about 1.15.")) float VisitorStarWebAspect = 1.15f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="0.2", ClampMax="5")) float VisitorStarSizeScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="0.005", ClampMax="0.2", ToolTip="Hand pick radius around a star, as a fraction of the shorter screen side.")) float VisitorStarPickRadius = .035f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="1", ClampMax="600", Units="s")) float VisitorStarMessageSeconds = 45.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hill|VisitorStars", meta=(ClampMin="0", ClampMax="500")) int32 MaxVisibleVisitorStars = 120;
    /** Id of the visitor star whose name/message is currently shown (empty when none). */
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") FString ShownVisitorStarId;
    UPROPERTY(BlueprintReadOnly, Category="Hill|VisitorStars") float VisitorStarMessageRemaining = 0.f;
    UFUNCTION(BlueprintCallable, Category="Hill|VisitorStars") void ShowVisitorStarMessage(const FString& StarId);
    UFUNCTION(BlueprintCallable, Category="Hill|VisitorStars") void HideVisitorStarMessage();
    /** Visitor-star placement for the current viewport/clock, shared by HUD drawing and hand picking. */
    FFCVisitorStarSkyParams MakeVisitorStarSkyParams(FVector2D Viewport) const;
    static constexpr int32 HillVisitorStarTargetBase = 100;
    // Ambience: quiet camp noise instead of music. Defaults load from /Game/ForestCamp/Audio.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="2")) float AmbienceVolume = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0")) float AmbienceFadeSeconds = 2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience") TObjectPtr<USoundBase> ForestAmbience;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float ForestAmbienceVolume = .6f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience") TObjectPtr<USoundBase> InsectAmbience;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float InsectAmbienceVolume = .35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience") TObjectPtr<USoundBase> LakeAmbience;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float LakeAmbienceVolume = .7f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience") TObjectPtr<USoundBase> HillWindAmbience;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float HillWindVolume = .6f;
    /** Plays only in the Hill sky view. When empty, the hill wind is lowered instead. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience") TObjectPtr<USoundBase> SkyAmbience;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float SkyAmbienceVolume = .6f;
    /** 3D loop at FirePosition; louder as firewood is added. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience") TObjectPtr<USoundBase> CampfireLoop;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float CampfireMinVolume = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0", ClampMax="4")) float CampfireMaxVolume = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="0")) float CampfireInnerRadius = 300;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Ambience", meta=(ClampMin="1")) float CampfireFalloffDistance = 1800;

    // Feedback effects. Each cue may hold several variants.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects", meta=(ClampMin="0", ClampMax="2")) float EffectsVolume = .8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Common") FFCSoundCue SelectConfirmSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Common") FFCSoundCue TravelSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue SitSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue StandSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue FirewoodPickSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue PowderPickSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue FirewoodDropSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue FireWhooshSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue TealPowderSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue RosePowderSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Camp") FFCSoundCue VioletPowderSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue CastSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue BiteSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue CatchSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue ReleaseSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue FishEscapeSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue CoolerOpenSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue FishStoreSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Lake") FFCSoundCue CoolerCloseSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Hill") FFCSoundCue DeckUpSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Hill") FFCSoundCue StairsDownSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Hill") FFCSoundCue TelescopeSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Hill") FFCSoundCue SkyOpenSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Hill") FFCSoundCue TelescopeBackSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Audio|Effects|Hill") FFCSoundCue ConstellationArriveSound;
    /** Plays a cue in 2D. Persisting sounds keep playing through a level change. */
    UFUNCTION(BlueprintCallable, Category="Audio") void PlayCue(const FFCSoundCue& Cue, bool bPersistAcrossLevels=false);

    UPROPERTY(BlueprintReadOnly, Category="Camp|State") TArray<FFCHandState> Hands;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") int32 ActiveHand = 1;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") int32 Fuel = 0;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") FLinearColor FireColor;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") FString FireColorName;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") bool bSeated = false;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") FString Status;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") float TravelProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") float SeatProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") bool bHoverSeat = false;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") FString HoverLabel;
    UPROPERTY(BlueprintReadOnly, Category="Camp|State") int32 HoverItem = INDEX_NONE;

    UFUNCTION(BlueprintCallable, Category="Camp|Input") void SubmitHandSample(int32 Hand, float X, float Y, float Depth, bool bClosed, bool bTracked=true);
    UFUNCTION(BlueprintCallable, Category="Camp|Input") void EnableOSCInput(bool bEnabled);
    UFUNCTION(BlueprintCallable, Category="Lake|Input") void SubmitRodSample(float Pitch, float Roll, float Yaw, bool bTracked=true);
    UFUNCTION(BlueprintCallable, Category="Lake|Input") void ZeroRodInput();
    UFUNCTION(BlueprintCallable, Category="Lake|Input") void EnableGyroOSCInput(bool bEnabled);
    UFUNCTION(BlueprintCallable, Category="Lake|Actions") void StopLakeFishing();
    UFUNCTION(BlueprintPure, Category="Lake|Selection") bool GetLakeCoolerScreenRect(FVector4& OutRect) const;
    UFUNCTION(BlueprintImplementableEvent, Category="Lake|Events") void OnLakeBite();
    UFUNCTION(BlueprintImplementableEvent, Category="Lake|Events") void OnLakeFishingStateChanged(ELakeFishingState PreviousState, ELakeFishingState NewState);
    UFUNCTION(BlueprintPure, Category="Camp|Input") bool IsHandAwaitingRelease(int32 Hand) const;
    UFUNCTION(BlueprintCallable, Category="Camp|Actions") void ToggleSeat();
    UFUNCTION(BlueprintCallable, Category="Camp|Actions") void ResetCamp();
    UFUNCTION(BlueprintCallable, Category="Camp|Actions") bool GrabItem(int32 Hand, int32 Item);
    UFUNCTION(BlueprintCallable, Category="Camp|Actions") void ReleaseHand(int32 Hand, bool bCancel=false);
    UFUNCTION(BlueprintCallable, Category="Camp|Actions") void ReturnToBaseCamp();
    UFUNCTION(BlueprintPure, Category="Camp|Travel") bool CanTravelTo(FName LevelName) const;
    UFUNCTION(BlueprintCallable, Category="Camp|Test") void StartSelfTest();
    bool Project(const FVector& World, FVector2D& Screen) const;
    float ReachForHand(int32 Hand) const;

private:
    UPROPERTY(Transient) TObjectPtr<APlayerController> PC;
    UPROPERTY(Transient) TObjectPtr<ACharacter> Player;
    UPROPERTY(Transient) TObjectPtr<UOSCServer> OSCServer;
    UPROPERTY(Transient) TObjectPtr<UParticleSystemComponent> FireParticles;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FireLight;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FireMID;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> HandMarkers;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LakeFishingLineVisual;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> ForestAudio;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> InsectAudio;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> SceneAudio;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> SkyAudio;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> FireAudio;
    float SceneAudioLevel = 1;
    float SkyAudioLevel = 0;
    float FireAudioLevel = -1;
    void SetDefaultAudioAssets();
    void InitializeAudio();
    void UpdateAudio();
    UAudioComponent* StartAmbience(USoundBase* Sound, float Volume, float InitialLevel, bool bSpatial=false, const FVector& Location=FVector::ZeroVector);
    void PlayCueDelayed(const FFCSoundCue& Cue, float DelaySeconds);
    bool PreviousGrip[2] = {false,false};
    bool GripLatch[2] = {false,false};
    bool OSCTrackedState[2] = {true,true};
    bool HandNeedsRelease[2] = {true,true};
    bool bLookEnabled = true;
    bool bReady = false;
    float CurrentFireScale = .35f;
    double StatusUntil = 0;
    int32 PendingSign = INDEX_NONE;
    int32 PendingSignHand = INDEX_NONE;
    float SignTimer = 0;
    int32 PendingSeatHand = INDEX_NONE;
    float SeatTimer = 0;
    float StandingFieldOfView = 90;
    bool bTravelling = false;
    int32 SelfTestStage = -1;
    double NextTestTime = 0;
    double ReviewStart = -1;
    int32 ReviewStage = 0;
    double LakeReviewStart = -1;
    int32 LakeReviewStage = 0;
    bool bLakeFishingTestRunning = false;
    bool bReturnTestRunning = false;
    bool bHillTestRunning = false;
    bool bHillLayoutReviewRunning = false;
    bool bHillInitialized = false;
    double HillTransitionEndsAt = 0;
    int32 PendingHillTarget = INDEX_NONE;
    int32 PendingHillHand = INDEX_NONE;
    float HillHoldTimer = 0;
    FTransform HillSavedDeckTransform;
    float HillSavedDeckFOV = 80;
    bool bHillHasSavedDeckView = false;
    TWeakObjectPtr<UGameViewportClient> HillSkyRenderingViewport;
    bool bHillSavedDisableWorldRendering = false;
    bool bHillOwnsWorldRenderingOverride = false;
    bool bLakeInitialized = false;
    bool bLakeCatchArmed = false;
    bool LakePreviousGrip[2] = {false,false};
    FTransform RodHomeTransform;
    FTransform BobberHomeTransform;
    FTransform CaughtFishHomeTransform;
    FVector MouseRodDegrees = FVector::ZeroVector;
    FVector LakeFishActionStart = FVector::ZeroVector;
    TArray<TWeakObjectPtr<AActor>> LakeRestRigActors;
    TArray<bool> LakeRestRigHidden;
    float LakeWaitTimer = 0;
    float LakeCatchTimer = 0;
    float LakeReleaseTimer = 0;
    float LakeStorageTimer = 0;
    float LakeStopTimer = 0;
    float LakeStoreTimer = 0;
    float LakeCooldownRemaining = 0;
    int32 LakeStopHand = INDEX_NONE;
    TArray<FString> TestResults;
    int32 TestFailures = 0;
    void InitializePlayer();
    void AnchorSeatedCamera();
    void UpdateMouse();
    void UpdateHands(float Dt);
    void UpdateSeatSelection(float Dt);
    void UpdateFire(float Dt);
    void UpdateTravel(float Dt);
    void Consume(int32 Item);
    void ReturnItem(int32 Item);
    void SaveFireState();
    void ResetHandActionGate();
    void SetHandSample(int32 Hand, float X, float Y, float Depth, bool bClosed, bool bTracked, bool bGripWasSampled);
    bool IsHandOverSeat(int32 Hand) const;
    void TravelTo(FName LevelName);
    void Say(const FString& Message, float Seconds=3);
    int32 FindNearbyItem(int32 Hand) const;
    int32 FindSign(int32 Hand, bool bRequireEligible=true) const;
    FVector PositionForSample(const FVector& Sample) const;
    FVector PositionOnCursorRay(const FVector& Sample, float Distance) const;
    bool ProjectScreenBounds(const FVector& Center, const FVector& Extent, float Padding, FVector4& OutRect) const;
    bool IsHandOverFire(int32 Hand) const;
    void OnOSC(const FOSCMessage& Message, const FString& IP, uint16 Port);
    void TickSelfTest();
    void StartLakeReview();
    void TickLakeReview();
    void StartLakeFishingTest();
    void TickLakeFishingTest();
    void StartReturnTest();
    void TickReturnTest(float Dt);
    void InitializeLakeFishing();
    void UpdateLakeFishingMouse(float Dt);
    void UpdateLakeFishing(float Dt);
    void UpdateRodInput(float Dt);
    void BeginLakeFishing();
    void CleanupLakeFishing();
    void SetLakeFishingState(ELakeFishingState State);
    void ResetLakeStableProgress();
    void UpdateLakeVisuals(float Dt);
    bool IsHandOverLakeActor(int32 Hand, AActor* Actor) const;
    bool IsHandInLakeRect(int32 Hand, const FVector4& Rect) const;
    bool ProjectLakeBounds(const FVector& Center, const FVector& Extent, FVector4& OutRect) const;
    bool UpdateOSCListener();
    bool IsLakeReturnHoldActive() const;
    void InitializeHillExperience();
    void UpdateHillExperience(float Dt);
    void SetHillView(EFCHillView NewView, bool bImmediate=false);
    void ResetHillSelection();
    void CleanupHillExperience();
    void SetHillSkyWorldRendering(bool bSuppress);
    int32 FindHillTarget(int32 Hand) const;
    void StartHillTest();
    void TickHillTest(float Dt);
    void TickHillSkyReview(float Dt);
    void TickHillLayoutReview(float Dt);
    void UpdateHillHighlight(int32 Target);
    int32 FindVisitorStarTarget(int32 Hand) const;
    void UpdateVisitorStarMessage(float Dt);
    void ConfigureVisitorStarFeed();
    void StartVisitorStarTest();
    void TickVisitorStarTest(float Dt);
    bool bVisitorStarTestRunning = false;
    double VisitorStarMessageEndsAt = 0;
    bool bFireFuelFading = false;
    bool bFireColorFading = false;
    double FireFuelFadeStart = 0;
    double FireColorFadeStart = 0;
    float FireScaleFadeFrom = .35f;
    FLinearColor FireColorFadeFrom = FLinearColor(1.f,.20f,.025f);
    void StartFireEffectTimer(bool bFuel);
    void ClearFireEffectTimers();
    void StartFireResetTest();
    void TickFireResetTest();
    bool bFireResetTestRunning = false;
    void TestCheck(const FString& Name, bool bPassed);
    void TestHandAtWorld(int32 Hand,const FVector& World,bool Grip);
};

UCLASS()
class FORESTCAMPINTERACTION_API AFCInteractionHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
