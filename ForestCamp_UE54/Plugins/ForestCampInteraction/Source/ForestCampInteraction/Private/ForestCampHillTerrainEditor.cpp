// Editor-only repair of the verified constant Layer0 paint omitted by the Hill Datasmith export.
// The caller verifies the four original raw layers, backs up the map, audits, and saves.
#if WITH_EDITOR

#include "CoreMinimal.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "LandscapeEdit.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "Misc/SecureHash.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

namespace ForestCampHillTerrainEditor
{
static const TCHAR* MapPath = TEXT("/Game/Maps/L_Hill");
static const TCHAR* ActorPath = TEXT("/Game/Maps/L_Hill.L_Hill:PersistentLevel.Landscape_0");
static const TCHAR* MaterialPath = TEXT("/Game/Imported/Hill/Hill/Materials/MI_Terrain.MI_Terrain");
static const TCHAR* LayerPackage = TEXT("/Game/Environment/Hill/Terrain/LI_Layer0");
static const TCHAR* LayerPath = TEXT("/Game/Environment/Hill/Terrain/LI_Layer0.LI_Layer0");

struct FReport
{
    TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Errors;
    FString Filename;
    explicit FReport(const FString& InFilename, bool bApply) : Filename(InFilename)
    {
        Json->SetStringField(TEXT("status"), TEXT("FAILED"));
        Json->SetBoolField(TEXT("apply"), bApply);
        Json->SetBoolField(TEXT("saved"), false);
        Json->SetStringField(TEXT("layer_info"), LayerPath);
        Json->SetStringField(TEXT("scope"), ActorPath);
        Json->SetStringField(TEXT("caller_responsibility"), TEXT("Verify original raw layers and backup before apply; audit and save only after APPLIED_UNSAVED. On failure/cancel reload the unsaved map or backup."));
    }
    ~FReport()
    {
        Json->SetArrayField(TEXT("errors"), Errors);
        FString Text;
        FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Text));
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
        const bool bWritten = FFileHelper::SaveStringToFile(Text, *Filename, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp, Display, TEXT("ForestCamp Hill terrain weights: %s; report=%s; written=%d"), *Json->GetStringField(TEXT("status")), *Filename, bWritten);
    }
    bool Require(bool bValid, const FString& Reason)
    {
        if (!bValid)
        {
            Errors.Add(MakeShared<FJsonValueString>(Reason));
            UE_LOG(LogTemp, Error, TEXT("ForestCamp Hill terrain weights: %s"), *Reason);
        }
        return bValid;
    }
};

static FString HeightHash(ULandscapeInfo* Info, int32 X1, int32 Y1, int32 X2, int32 Y2)
{
    TArray<uint16> Values;
    Values.SetNumZeroed((X2 - X1 + 1) * (Y2 - Y1 + 1));
    FLandscapeEditDataInterface Read(Info, false);
    Read.GetHeightDataFast(X1, Y1, X2, Y2, Values.GetData(), 0);
    return FMD5::HashBytes(reinterpret_cast<const uint8*>(Values.GetData()), uint64(Values.Num()) * sizeof(uint16));
}

struct FWeightStats
{
    uint8 Min = 255;
    uint8 Max = 0;
    int64 Nonzero = 0;
    int64 Count = 0;
    TSharedRef<FJsonObject> AsJson() const
    {
        TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
        Result->SetNumberField(TEXT("min"), Min);
        Result->SetNumberField(TEXT("max"), Max);
        Result->SetNumberField(TEXT("nonzero"), Nonzero);
        Result->SetNumberField(TEXT("count"), Count);
        return Result;
    }
};

static FWeightStats ReadWeights(ULandscapeInfo* Info, ULandscapeLayerInfoObject* Layer, int32 X1, int32 Y1, int32 X2, int32 Y2)
{
    FWeightStats Stats;
    Stats.Count = int64(X2 - X1 + 1) * (Y2 - Y1 + 1);
    if (!Layer)
    {
        Stats.Min = 0;
        return Stats;
    }
    TArray<uint8> Values;
    Values.SetNumZeroed(int32(Stats.Count));
    FLandscapeEditDataInterface Read(Info, false);
    Read.GetWeightDataFast(Layer, X1, Y1, X2, Y2, Values.GetData(), 0);
    for (uint8 Value : Values)
    {
        Stats.Min = FMath::Min(Stats.Min, Value);
        Stats.Max = FMath::Max(Stats.Max, Value);
        Stats.Nonzero += Value != 0;
    }
    return Stats;
}

static void Run(const TArray<FString>& Args, UWorld* World)
{
    const FString Mode = Args.Num() ? Args[0].ToLower() : TEXT("dryrun");
    const bool bApply = Mode == TEXT("apply");
    const FString ReportFile = Args.Num() > 1 ? Args[1].TrimQuotes() : FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ForestCamp/hill_terrain_layer0_repair.json"));
    FReport Report(ReportFile, bApply);
    if (!Report.Require(Args.Num() <= 2 && (Mode == TEXT("dryrun") || bApply), TEXT("Usage: ForestCamp.HillTerrainWeights [dryrun|apply] [report.json]"))) return;
    if (!Report.Require(World && World->WorldType == EWorldType::Editor && World->GetOutermost()->GetName() == MapPath, TEXT("Only the non-PIE editor world /Game/Maps/L_Hill is permitted."))) return;

    ALandscape* Terrain = nullptr;
    int32 ProxyCount = 0;
    for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
    {
        ++ProxyCount;
        if (It->GetPathName() == ActorPath) Terrain = Cast<ALandscape>(*It);
    }
    if (!Report.Require(ProxyCount == 1 && Terrain, TEXT("Expected exactly one ALandscape, Landscape_0, with no streaming proxies."))) return;
    if (!Report.Require(Terrain->LandscapeComponents.Num() == 289 && Terrain->ComponentSizeQuads == 255 && Terrain->NumSubsections == 1 && Terrain->SubsectionSizeQuads == 255 && !Terrain->HasLayersContent(), TEXT("Expected unlayered 17x17 landscape, 255 quads per component."))) return;
    if (!Report.Require(Terrain->GetActorLocation().Equals(FVector(-216750, -216750, -130), 0.01) && Terrain->GetActorScale3D().Equals(FVector(100), 0.001) && Terrain->GetActorRotation().IsNearlyZero(0.001), TEXT("Landscape transform differs from the verified official heightmap import."))) return;
    UMaterialInterface* Material = Terrain->GetLandscapeMaterial();
    if (!Report.Require(Material && Material->GetPathName() == MaterialPath, TEXT("Unexpected landscape material; no replacement is allowed."))) return;
    const TArray<FName>& MaterialLayers = ALandscapeProxy::GetLayersFromMaterial(Material);
    if (!Report.Require(MaterialLayers.Num() == 4, TEXT("Expected exactly four material paint layers."))) return;
    for (int32 Index = 0; Index < 4; ++Index)
        if (!Report.Require(MaterialLayers.Contains(FName(*FString::Printf(TEXT("Layer%d"), Index))), TEXT("Missing expected Layer0..3 material layer."))) return;
    TSet<FIntPoint> ComponentBases;
    for (ULandscapeComponent* Component : Terrain->LandscapeComponents)
    {
        if (!Report.Require(Component && Component->GetLandscapeMaterial() == Material && Component->ComponentSizeQuads == 255, TEXT("Component material or grid differs from the verified terrain."))) return;
        ComponentBases.Add(Component->GetSectionBase());
        for (const FWeightmapLayerAllocationInfo& Allocation : Component->GetWeightmapLayerAllocations())
            if (!Report.Require(Allocation.LayerInfo && MaterialLayers.Contains(Allocation.LayerInfo->LayerName), TEXT("Unexpected paint/visibility allocation; refusing to alter it."))) return;
    }
    if (!Report.Require(ComponentBases.Num() == 289, TEXT("Duplicate landscape component grid coordinates."))) return;
    ULandscapeInfo* Info = Terrain->GetLandscapeInfo();
    int32 X1 = 0, Y1 = 0, X2 = 0, Y2 = 0;
    if (!Report.Require(Info && Info->GetLandscapeExtent(X1, Y1, X2, Y2) && X1 == 0 && Y1 == 0 && X2 == 4335 && Y2 == 4335, TEXT("Expected padded 4336x4336 vertex extent [0,4335]."))) return;
    Report.Json->SetNumberField(TEXT("components"), Terrain->LandscapeComponents.Num());
    Report.Json->SetNumberField(TEXT("vertices"), int64(4336) * 4336);
    Report.Json->SetStringField(TEXT("material"), Material->GetPathName());

    FScopedSlowTask Progress(22, FText::FromString(TEXT("Verify/restore Hill's original Layer0 paint")));
    Progress.MakeDialog(true);
    Progress.EnterProgressFrame(1, FText::FromString(TEXT("Read all original landscape heights and paint weights")));
    if (Progress.ShouldCancel()) { Report.Json->SetStringField(TEXT("status"), TEXT("CANCELLED_UNSAVED")); return; }
    const FString BeforeHash = HeightHash(Info, X1, Y1, X2, Y2);
    Report.Json->SetStringField(TEXT("height_md5_before"), BeforeHash);
    TSharedRef<FJsonObject> BeforeWeights = MakeShared<FJsonObject>();
    FWeightStats Layer0Stats;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FName LayerName(*FString::Printf(TEXT("Layer%d"), Index));
        const FWeightStats Stats = ReadWeights(Info, Info->GetLayerInfoByName(LayerName), X1, Y1, X2, Y2);
        BeforeWeights->SetObjectField(LayerName.ToString(), Stats.AsJson());
        if (Index == 0) Layer0Stats = Stats;
        else if (!Report.Require(Stats.Max == 0, TEXT("An originally empty Layer1..3 now contains paint; preserving user changes and stopping."))) return;
    }
    Report.Json->SetObjectField(TEXT("weights_before"), BeforeWeights);
    ULandscapeLayerInfoObject* Layer = Info->GetLayerInfoByName(TEXT("Layer0"));
    if (!Report.Require(!Layer || (Layer->GetPathName() == LayerPath && !Layer->bNoWeightBlend), TEXT("Layer0 is assigned to another layer info or uses non-weight blending."))) return;
    UObject* Existing = LoadObject<UObject>(nullptr, LayerPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Report.Require(!Existing || (Cast<ULandscapeLayerInfoObject>(Existing) && Cast<ULandscapeLayerInfoObject>(Existing)->LayerName == TEXT("Layer0") && !Cast<ULandscapeLayerInfoObject>(Existing)->bNoWeightBlend), TEXT("Owned layer asset path contains an incompatible object."))) return;
    if (!Report.Require(Layer0Stats.Max == 0 || Layer0Stats.Min == 255, TEXT("Layer0 has nonconstant paint; refusing to overwrite changes."))) return;
    if (Layer0Stats.Min == 255)
    {
        Report.Json->SetStringField(TEXT("height_md5_after"), BeforeHash);
        Report.Json->SetObjectField(TEXT("weights_after"), BeforeWeights);
        Report.Json->SetStringField(TEXT("status"), TEXT("ALREADY_CORRECT"));
        return;
    }
    if (!bApply) { Report.Json->SetStringField(TEXT("status"), TEXT("DRY_RUN_READY")); return; }
    if (Progress.ShouldCancel()) { Report.Json->SetStringField(TEXT("status"), TEXT("CANCELLED_UNSAVED")); return; }

    FScopedTransaction Transaction(FText::FromString(TEXT("Restore original Hill terrain Layer0 paint")));
    Terrain->Modify();
    Info->Modify();
    if (!Layer) Layer = Cast<ULandscapeLayerInfoObject>(Existing);
    if (!Layer)
    {
        UPackage* Package = CreatePackage(LayerPackage);
        // Match the Landscape editor's creation pattern: set transactional after creation.
        Layer = NewObject<ULandscapeLayerInfoObject>(Package, TEXT("LI_Layer0"), RF_Public | RF_Standalone);
        Layer->SetFlags(RF_Transactional);
        Layer->LayerName = TEXT("Layer0");
        Layer->bNoWeightBlend = false;
        FAssetRegistryModule::AssetCreated(Layer);
        Package->MarkPackageDirty();
    }
    Layer->Modify();
    const int32 LayerIndex = Info->GetLayerInfoIndex(TEXT("Layer0"), Terrain);
    if (LayerIndex == INDEX_NONE) Info->Layers.Add(FLandscapeInfoLayerSettings(Layer, Terrain));
    else Info->Layers[LayerIndex].LayerInfoObj = Layer;
    Info->CreateLayerEditorSettingsFor(Layer);
    Info->UpdateLayerInfoMap(Terrain);
    for (ULandscapeComponent* Component : Terrain->LandscapeComponents)
    {
        Component->Modify();
        if (ULandscapeHeightfieldCollisionComponent* Collision = Component->GetCollisionComponent()) Collision->Modify();
        for (UTexture2D* Texture : Component->GetWeightmapTextures()) if (Texture) Texture->Modify();
    }
    bool bCancelled = false;
    {
        FAlphamapAccessor<false, false> Paint(Info, Layer);
        TArray<uint8> Row;
        Row.Init(255, 4336 * 256);
        for (int32 RowIndex = 0; RowIndex < 17; ++RowIndex)
        {
            Progress.EnterProgressFrame(1, FText::FromString(FString::Printf(TEXT("Restore component row %d / 17"), RowIndex + 1)));
            if (Progress.ShouldCancel()) { bCancelled = true; break; }
            Paint.SetData(0, RowIndex * 255, 4335, (RowIndex + 1) * 255, Row.GetData(), ELandscapeLayerPaintingRestriction::None);
        }
        Paint.Flush();
    }
    if (bCancelled)
    {
        Report.Json->SetStringField(TEXT("status"), TEXT("CANCELLED_UNSAVED"));
        Report.Errors.Add(MakeShared<FJsonValueString>(TEXT("Partial in-memory paint only; do not save. Undo or reload the backed-up map.")));
        return;
    }
    Progress.EnterProgressFrame(4, FText::FromString(TEXT("Verify every height and all four paint layers")));
    const FString AfterHash = HeightHash(Info, X1, Y1, X2, Y2);
    Report.Json->SetStringField(TEXT("height_md5_after"), AfterHash);
    bool bVerified = Report.Require(BeforeHash == AfterHash, TEXT("Full landscape height hash changed; do not save."));
    TSharedRef<FJsonObject> AfterWeights = MakeShared<FJsonObject>();
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FName LayerName(*FString::Printf(TEXT("Layer%d"), Index));
        const FWeightStats Stats = ReadWeights(Info, Info->GetLayerInfoByName(LayerName), X1, Y1, X2, Y2);
        AfterWeights->SetObjectField(LayerName.ToString(), Stats.AsJson());
        bVerified &= Report.Require(Index == 0 ? Stats.Min == 255 : Stats.Max == 0, FString::Printf(TEXT("Unexpected final weight data for %s; do not save."), *LayerName.ToString()));
    }
    Report.Json->SetObjectField(TEXT("weights_after"), AfterWeights);
    bVerified &= Report.Require(Terrain->GetLandscapeMaterial() == Material, TEXT("Landscape material changed unexpectedly; do not save."));
    if (Progress.ShouldCancel())
    {
        Report.Json->SetStringField(TEXT("status"), TEXT("CANCELLED_UNSAVED"));
        Report.Errors.Add(MakeShared<FJsonValueString>(TEXT("Cancelled during final verification; do not save. Undo or reload the backed-up map.")));
        return;
    }
    if (bVerified) Report.Json->SetStringField(TEXT("status"), TEXT("APPLIED_UNSAVED"));
}

static FAutoConsoleCommandWithWorldAndArgs Command(
    TEXT("ForestCamp.HillTerrainWeights"),
    TEXT("Editor-only Hill Layer0 repair. [dryrun|apply] [report.json]. Caller must verify source, back up, audit, then save."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Run));
}
#endif // WITH_EDITOR
