#pragma once

#include "CoreMinimal.h"
#include "ForestCampLakeTypes.generated.h"

UENUM(BlueprintType)
enum class ELakeFishingState : uint8
{
    EntryView, FishingWait, BiteAlert, CaughtDecision,
    Releasing, StorageReady, HoldingFish, Storing
};

UENUM(BlueprintType)
enum class ELakeStoreGesture : uint8 { ReleaseOrHold, ReleaseOverCooler, HoldOverCooler };

/** All vectors use X=Pitch, Y=Roll, Z=Yaw, in degrees. */
USTRUCT(BlueprintType)
struct FFCRodInputConfig
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector AxisSign = FVector::OneVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector AxisOffsetDegrees = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Gain = FVector::OneVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector MinimumDegrees = FVector(-80,-60,-90);
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector MaximumDegrees = FVector(80,60,90);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float SmoothingSpeed = 12;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.05")) float TrackingTimeout = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float MouseDegreesPerSecond = 45;
};

USTRUCT(BlueprintType)
struct FFCRodInputState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FVector RawDegrees = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) FVector CalibratedDegrees = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) FVector SmoothedDegrees = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) bool bTracked = false;
    UPROPERTY(BlueprintReadOnly) float AngularSpeedDegreesPerSecond = 0;
    double LastSampleTime = -1;
};
