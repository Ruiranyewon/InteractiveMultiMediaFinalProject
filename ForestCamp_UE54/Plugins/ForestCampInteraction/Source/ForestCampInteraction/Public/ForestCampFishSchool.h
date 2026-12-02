#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ForestCampFishSchool.generated.h"

class USceneComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** A small, decorative freshwater school. Local +X is the fish mesh's nose direction. */
UCLASS(Blueprintable)
class FORESTCAMPINTERACTION_API AForestCampFishSchool : public AActor
{
    GENERATED_BODY()

public:
    AForestCampFishSchool();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fish School|Components")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fish School|Components")
    TObjectPtr<UInstancedStaticMeshComponent> FishInstances;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Appearance")
    TObjectPtr<UStaticMesh> FishMesh;

    /** Optional override of body material slot 0. Other slots keep the mesh materials. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Appearance")
    TObjectPtr<UMaterialInterface> FishMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Appearance", meta=(ClampMin="0", ClampMax="128"))
    int32 FishCount = 12;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Appearance")
    FVector2D FishScaleRange = FVector2D(0.72, 1.12);

    /** Half-size of the swim volume in actor-local centimeters, including fish geometry. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Movement", meta=(Units="cm"))
    FVector BoxExtent = FVector(500.0, 350.0, 70.0);

    /** Approximate average path speed in centimeters per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Movement", meta=(ClampMin="0.0", ToolTip="Average swim speed in centimeters per second."))
    float SwimSpeed = 35.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Movement", meta=(ClampMin="0.0"))
    float TurnInterpSpeed = 5.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Movement", meta=(ClampMin="0.0", ClampMax="15.0", Units="deg"))
    float BodySwayDegrees = 2.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Movement")
    int32 RandomSeed = 2305;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fish School|Movement")
    bool bPaused = false;

    /** Recreates only this actor's own instances; safe in the editor and at runtime. */
    UFUNCTION(BlueprintCallable, CallInEditor, Category="Fish School")
    void RebuildSchool();

    UFUNCTION(BlueprintCallable, Category="Fish School")
    void SetSwimmingPaused(bool bShouldPause);

private:
    struct FFishPath
    {
        FVector Center = FVector::ZeroVector;
        FVector Radius = FVector::ZeroVector;
        double Phase = 0.0;
        double VerticalPhase = 0.0;
        double SwayPhase = 0.0;
        double Direction = 1.0;
        double SpeedMultiplier = 1.0;
        double Scale = 1.0;
        FQuat Heading = FQuat::Identity;
    };

    TArray<FFishPath> FishPaths;
    TArray<FTransform> InstanceTransforms;
    void UpdateSchool(float DeltaSeconds, bool bInitialize);
};
