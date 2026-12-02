#include "ForestCampCooler.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"

AForestCampCooler::AForestCampCooler()
{
    PrimaryActorTick.bCanEverTick = false;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(SceneRoot);
    SceneRoot->SetMobility(EComponentMobility::Movable);

    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(SceneRoot);
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Body->SetSimulatePhysics(false);
    Body->SetGenerateOverlapEvents(false);

    LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
    LidHinge->SetupAttachment(SceneRoot);
    LidHinge->SetMobility(EComponentMobility::Movable);
    LidHinge->SetRelativeLocation(HingeLocation);

    Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid"));
    Lid->SetupAttachment(LidHinge);
    Lid->SetMobility(EComponentMobility::Movable);
    Lid->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Lid->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Lid->SetSimulatePhysics(false);
    Lid->SetGenerateOverlapEvents(false);
}

void AForestCampCooler::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ApplyConfiguration();
}

void AForestCampCooler::BeginPlay()
{
    Super::BeginPlay();
    ApplyConfiguration();
}

void AForestCampCooler::ApplyConfiguration()
{
    if (BodyMesh) Body->SetStaticMesh(BodyMesh);
    if (LidMesh) Lid->SetStaticMesh(LidMesh);
    LidHinge->SetRelativeLocation(HingeLocation);
    SetLidAngleDegrees(PreviewOpenAngle);
}

float AForestCampCooler::GetSafeMaxAngle() const
{
    return FMath::IsFinite(MaxOpenAngle) ? FMath::Clamp(MaxOpenAngle, 0.0f, 180.0f) : 105.0f;
}

void AForestCampCooler::SetOpenAmount(float NormalizedAmount)
{
    if (!FMath::IsFinite(NormalizedAmount)) return;
    SetLidAngleDegrees(FMath::Clamp(NormalizedAmount, 0.0f, 1.0f) * GetSafeMaxAngle());
}

void AForestCampCooler::SetLidAngleDegrees(float AngleDegrees)
{
    if (!FMath::IsFinite(AngleDegrees)) return;
    CurrentLidAngleDegrees = FMath::Clamp(AngleDegrees, 0.0f, GetSafeMaxAngle());
    // UE positive roll sends local +Y toward -Z, so negative roll lifts the lid front.
    if (LidHinge) LidHinge->SetRelativeRotation(FRotator(0.0f, 0.0f, -CurrentLidAngleDegrees));
}

float AForestCampCooler::GetOpenAmount() const
{
    const float Maximum = GetSafeMaxAngle();
    return Maximum > KINDA_SMALL_NUMBER ? FMath::Clamp(CurrentLidAngleDegrees / Maximum, 0.0f, 1.0f) : 0.0f;
}
