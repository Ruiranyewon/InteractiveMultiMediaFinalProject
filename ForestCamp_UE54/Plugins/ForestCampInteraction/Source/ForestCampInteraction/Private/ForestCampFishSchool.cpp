#include "ForestCampFishSchool.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

AForestCampFishSchool::AForestCampFishSchool()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(SceneRoot);
    SceneRoot->SetMobility(EComponentMobility::Movable);
    FishInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FreshwaterFish"));
    FishInstances->SetupAttachment(SceneRoot);
    FishInstances->SetMobility(EComponentMobility::Movable);
    FishInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FishInstances->SetGenerateOverlapEvents(false);
    FishInstances->SetCanEverAffectNavigation(false);
    FishInstances->SetCastShadow(false);
    FishInstances->SetAffectDistanceFieldLighting(false);
    FishInstances->SetReceivesDecals(false);
}

void AForestCampFishSchool::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RebuildSchool();
}

void AForestCampFishSchool::BeginPlay()
{
    Super::BeginPlay();
    RebuildSchool();
}

void AForestCampFishSchool::RebuildSchool()
{
    if (!FishInstances) return;
    FishInstances->ClearInstances();
    FishPaths.Reset();
    InstanceTransforms.Reset();
    FishInstances->SetStaticMesh(FishMesh);
    FishInstances->SetMaterial(0, FishMaterial ? FishMaterial.Get() : (FishMesh ? FishMesh->GetMaterial(0) : nullptr));
    const int32 Count = FMath::Clamp(FishCount, 0, 128);
    SetActorTickEnabled(FishMesh != nullptr && Count > 0);
    if (!FishMesh || Count == 0) return;

    FRandomStream Random(RandomSeed);
    const double MinScale = FMath::IsFinite(FishScaleRange.X) ? FMath::Clamp(FishScaleRange.X, 0.05, 5.0) : 0.72;
    const double MaxScale = FMath::IsFinite(FishScaleRange.Y) ? FMath::Clamp(FishScaleRange.Y, MinScale, 5.0) : FMath::Max(MinScale, 1.12);
    const FVector SafeExtent = BoxExtent.ContainsNaN() ? FVector(500.0, 350.0, 70.0) : BoxExtent.GetAbs();
    const double MeshRadius = FishMesh->GetBounds().Origin.Size() + FishMesh->GetBounds().BoxExtent.Size();
    FishPaths.Reserve(Count);
    InstanceTransforms.Reserve(Count);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        FFishPath Fish;
        Fish.Scale = FMath::Min(static_cast<double>(Random.FRandRange(MinScale, MaxScale)), SafeExtent.GetMin() / FMath::Max(0.001, MeshRadius));
        // A spherical mesh margin keeps the complete mesh inside the configured volume.
        const double Margin = MeshRadius * Fish.Scale;
        const FVector Available(FMath::Max(0.0, SafeExtent.X - Margin), FMath::Max(0.0, SafeExtent.Y - Margin), FMath::Max(0.0, SafeExtent.Z - Margin));
        Fish.Radius = FVector(Available.X * Random.FRandRange(0.35f, 0.85f), Available.Y * Random.FRandRange(0.35f, 0.85f), Available.Z * Random.FRandRange(0.15f, 0.40f));
        const FVector CenterRange = Available - Fish.Radius;
        Fish.Center = FVector(Random.FRandRange(-CenterRange.X, CenterRange.X), Random.FRandRange(-CenterRange.Y, CenterRange.Y), Random.FRandRange(-CenterRange.Z, CenterRange.Z));
        Fish.Phase = Random.FRandRange(0.0f, 2.0f * PI);
        Fish.VerticalPhase = Random.FRandRange(0.0f, 2.0f * PI);
        Fish.SwayPhase = Random.FRandRange(0.0f, 2.0f * PI);
        Fish.Direction = Random.FRand() < 0.5f ? -1.0 : 1.0;
        Fish.SpeedMultiplier = Random.FRandRange(0.8f, 1.2f);
        FishPaths.Add(Fish);
        InstanceTransforms.Add(FTransform::Identity);
        FishInstances->AddInstance(FTransform::Identity);
    }
    UpdateSchool(0.0f, true);
}

void AForestCampFishSchool::SetSwimmingPaused(bool bShouldPause)
{
    bPaused = bShouldPause;
}

void AForestCampFishSchool::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bPaused || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0f) return;
    UpdateSchool(DeltaSeconds, false);
}

void AForestCampFishSchool::UpdateSchool(float DeltaSeconds, bool bInitialize)
{
    if (!FishInstances || FishPaths.Num() == 0 || FishInstances->GetInstanceCount() != FishPaths.Num()) return;
    const double Speed = FMath::IsFinite(SwimSpeed) ? FMath::Max(0.0f, SwimSpeed) : 0.0;
    const double TurnRate = FMath::IsFinite(TurnInterpSpeed) ? FMath::Max(0.0f, TurnInterpSpeed) : 5.0;
    const double Sway = FMath::IsFinite(BodySwayDegrees) ? FMath::Clamp(BodySwayDegrees, 0.0f, 15.0f) : 2.5;
    const double Alpha = 1.0 - FMath::Exp(-TurnRate * DeltaSeconds);
    for (int32 Index = 0; Index < FishPaths.Num(); ++Index)
    {
        FFishPath& Fish = FishPaths[Index];
        const double MeanRadius = FMath::Max(1.0, (Fish.Radius.X + Fish.Radius.Y) * 0.5);
        const double Omega = Speed * Fish.SpeedMultiplier / MeanRadius;
        Fish.Phase = FMath::Fmod(Fish.Phase + Fish.Direction * Omega * DeltaSeconds, 2.0 * PI);
        Fish.VerticalPhase = FMath::Fmod(Fish.VerticalPhase + Omega * 0.55 * DeltaSeconds, 2.0 * PI);
        Fish.SwayPhase = FMath::Fmod(Fish.SwayPhase + (Speed > 0.0 ? 6.0 * Fish.SpeedMultiplier : 0.0) * DeltaSeconds, 2.0 * PI);
        const FVector Position = Fish.Center + FVector(Fish.Radius.X * FMath::Cos(Fish.Phase), Fish.Radius.Y * FMath::Sin(Fish.Phase), Fish.Radius.Z * FMath::Sin(Fish.VerticalPhase));
        const FVector Tangent(-Fish.Radius.X * FMath::Sin(Fish.Phase) * Fish.Direction, Fish.Radius.Y * FMath::Cos(Fish.Phase) * Fish.Direction, Fish.Radius.Z * 0.55 * FMath::Cos(Fish.VerticalPhase));
        FRotator Facing = Tangent.IsNearlyZero() ? FRotator::ZeroRotator : Tangent.Rotation();
        Facing.Yaw += Sway * FMath::Sin(Fish.SwayPhase);
        const FQuat Target = Facing.Quaternion();
        Fish.Heading = bInitialize || TurnRate <= 0.0 ? Target : FQuat::Slerp(Fish.Heading, Target, Alpha).GetNormalized();
        InstanceTransforms[Index] = FTransform(Fish.Heading, Position, FVector(Fish.Scale));
    }
    FishInstances->BatchUpdateInstancesTransforms(0, InstanceTransforms, false, true, false);
}
