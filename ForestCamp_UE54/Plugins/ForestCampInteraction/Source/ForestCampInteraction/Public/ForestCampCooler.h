#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ForestCampCooler.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UStaticMesh;

/** Cooler with an independently editable body and a lid pivoted at its rear edge. */
UCLASS(Blueprintable)
class FORESTCAMPINTERACTION_API AForestCampCooler : public AActor
{
    GENERATED_BODY()

public:
    AForestCampCooler();
    virtual void BeginPlay() override;
    virtual void OnConstruction(const FTransform& Transform) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooler|Meshes")
    TObjectPtr<UStaticMesh> BodyMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooler|Meshes")
    TObjectPtr<UStaticMesh> LidMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooler|Components")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooler|Components")
    TObjectPtr<UStaticMeshComponent> Body;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooler|Components")
    TObjectPtr<USceneComponent> LidHinge;

    /** Mesh origin is the rear hinge; the closed lid extends toward local +Y. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooler|Components")
    TObjectPtr<UStaticMeshComponent> Lid;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooler|Lid", meta=(ClampMin="0.0", ClampMax="105.0", Units="deg"))
    float PreviewOpenAngle = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooler|Lid", meta=(Units="cm"))
    FVector HingeLocation = FVector(0.0, -14.5, 24.5);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooler|Lid", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
    float MaxOpenAngle = 105.0f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooler|State")
    float CurrentLidAngleDegrees = 0.0f;

    /** 0 closes the lid; 1 opens it to MaxOpenAngle. */
    UFUNCTION(BlueprintCallable, Category="Cooler|Lid")
    void SetOpenAmount(float NormalizedAmount);

    UFUNCTION(BlueprintCallable, Category="Cooler|Lid")
    void SetLidAngleDegrees(float AngleDegrees);

    UFUNCTION(BlueprintPure, Category="Cooler|Lid")
    float GetOpenAmount() const;

private:
    void ApplyConfiguration();
    float GetSafeMaxAngle() const;
};
