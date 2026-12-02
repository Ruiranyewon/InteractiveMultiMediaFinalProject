#include "ForestCampFishSchoolTest.h"

#include "ForestCampFishSchool.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
    bool CaptureSchool(const UInstancedStaticMeshComponent* Instances, TArray<FTransform>& Out)
    {
        Out.Reset();
        if (!Instances) return false;
        for (int32 Index = 0; Index < Instances->GetInstanceCount(); ++Index)
        {
            FTransform Transform;
            if (!Instances->GetInstanceTransform(Index, Transform, false) || Transform.ContainsNaN()) return false;
            Out.Add(Transform);
        }
        return true;
    }

    bool SameSchool(const TArray<FTransform>& A, const TArray<FTransform>& B)
    {
        if (A.Num() != B.Num()) return false;
        for (int32 Index = 0; Index < A.Num(); ++Index)
            if (!A[Index].Equals(B[Index], 0.0001)) return false;
        return true;
    }

    bool FullMeshesInsideSchool(const AForestCampFishSchool* School)
    {
        if (!School || !School->FishMesh || !School->FishInstances) return false;
        const FBoxSphereBounds MeshBounds = School->FishMesh->GetBounds();
        const FVector Limit = School->BoxExtent.GetAbs() + FVector(0.1);
        for (int32 Index = 0; Index < School->FishInstances->GetInstanceCount(); ++Index)
        {
            FTransform InstanceWorld;
            if (!School->FishInstances->GetInstanceTransform(Index, InstanceWorld, true) || InstanceWorld.ContainsNaN()) return false;
            for (int32 Corner = 0; Corner < 8; ++Corner)
            {
                const FVector Sign((Corner & 1) ? 1.0 : -1.0, (Corner & 2) ? 1.0 : -1.0, (Corner & 4) ? 1.0 : -1.0);
                const FVector MeshPoint = MeshBounds.Origin + MeshBounds.BoxExtent * Sign;
                const FVector ActorPoint = School->GetActorTransform().InverseTransformPosition(InstanceWorld.TransformPosition(MeshPoint));
                if (ActorPoint.ContainsNaN() || FMath::Abs(ActorPoint.X) > Limit.X || FMath::Abs(ActorPoint.Y) > Limit.Y || FMath::Abs(ActorPoint.Z) > Limit.Z) return false;
            }
        }
        return true;
    }

    struct FRestoreFishSchool
    {
        TWeakObjectPtr<AForestCampFishSchool> School;
        bool bWasPaused = false;
        bool bWasTickEnabled = false;
        explicit FRestoreFishSchool(AForestCampFishSchool* InSchool)
            : School(InSchool), bWasPaused(InSchool->bPaused), bWasTickEnabled(InSchool->IsActorTickEnabled()) {}
        ~FRestoreFishSchool()
        {
            if (AForestCampFishSchool* Current = School.Get())
            {
                Current->SetSwimmingPaused(bWasPaused);
                Current->RebuildSchool();
                Current->SetActorTickEnabled(bWasTickEnabled);
            }
        }
    };
}

bool ValidateLakeFishSchool(UWorld* World, TArray<FString>& Findings)
{
    bool bPassed = true;
    auto Check = [&Findings, &bPassed](bool bCondition, const TCHAR* Message)
    {
        Findings.Add(FString(bCondition ? TEXT("PASS FishSchool: ") : TEXT("FAIL FishSchool: ")) + Message);
        bPassed &= bCondition;
        return bCondition;
    };
    if (!Check(IsValid(World), TEXT("runtime world is valid"))) return false;

    AForestCampFishSchool* School = nullptr;
    int32 SchoolCount = 0;
    for (TActorIterator<AForestCampFishSchool> It(World); It; ++It)
    {
        if (!School) School = *It;
        ++SchoolCount;
    }
    if (!Check(SchoolCount == 1 && IsValid(School), TEXT("exactly one placed school exists"))) return false;
    if (!Check(IsValid(School->FishMesh) && IsValid(School->FishInstances), TEXT("fish mesh and instance component are assigned"))) return false;
    FRestoreFishSchool Restore(School);
    Check(School->FishInstances->GetStaticMesh() == School->FishMesh, TEXT("instance component uses configured fish mesh"));
    Check(School->FishCount == 12 && School->FishInstances->GetInstanceCount() == 12, TEXT("placed school has twelve fish instances"));
    Check(School->FishInstances->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !School->FishInstances->GetGenerateOverlapEvents(), TEXT("fish have no collision or overlap events"));
    Check(!School->FishInstances->CastShadow, TEXT("fish do not cast shadows"));

    School->SetSwimmingPaused(false);
    School->RebuildSchool();
    TArray<FTransform> Initial, Moved, Paused, Resumed, Rebuilt;
    if (!Check(CaptureSchool(School->FishInstances, Initial) && Initial.Num() == 12, TEXT("seeded initial transforms are finite"))) return false;
    bool bBounded = FullMeshesInsideSchool(School);
    for (int32 Step = 0; Step < 50; ++Step)
    {
        School->Tick(0.1f);
        bBounded &= FullMeshesInsideSchool(School);
    }
    Check(CaptureSchool(School->FishInstances, Moved) && !SameSchool(Initial, Moved), TEXT("real Tick moves the school over five simulated seconds"));
    Check(bBounded, TEXT("all eight mesh-bounds corners stay inside swim volume at every sample"));

    School->SetSwimmingPaused(true);
    for (int32 Step = 0; Step < 5; ++Step) School->Tick(0.1f);
    Check(CaptureSchool(School->FishInstances, Paused) && SameSchool(Moved, Paused), TEXT("pause preserves every instance transform"));
    School->SetSwimmingPaused(false);
    School->Tick(0.1f);
    Check(CaptureSchool(School->FishInstances, Resumed) && !SameSchool(Paused, Resumed), TEXT("resume restores movement"));
    Check(FullMeshesInsideSchool(School), TEXT("resumed fish remain fully bounded"));

    School->RebuildSchool();
    Check(CaptureSchool(School->FishInstances, Rebuilt) && SameSchool(Initial, Rebuilt), TEXT("same-seed rebuild reproduces all initial transforms"));
    return bPassed;
}
