#include "ForestCampConstellations.h"

#include "Containers/Ticker.h"
#include "CanvasItem.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
bool UnitNumber(const TSharedPtr<FJsonValue>& Value, double& Out)
{
    return Value.IsValid() && Value->Type == EJson::Number && Value->TryGetNumber(Out)
        && FMath::IsFinite(Out) && Out >= 0.0 && Out <= 1.0;
}

TSharedRef<FJsonObject> ToJson(const FFCConstellation& Value)
{
    auto Object = MakeShared<FJsonObject>();
    Object->SetNumberField(TEXT("schemaVersion"), 1);
    Object->SetStringField(TEXT("id"), Value.Id);
    Object->SetStringField(TEXT("createdAt"), Value.CreatedAt);
    TArray<TSharedPtr<FJsonValue>> Points, Edges, Color;
    for (const auto& P : Value.Points)
        Points.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(P.X), MakeShared<FJsonValueNumber>(P.Y)}));
    for (const auto& E : Value.Edges)
        Edges.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(E.X), MakeShared<FJsonValueNumber>(E.Y)}));
    for (float V : {Value.Color.R, Value.Color.G, Value.Color.B, Value.Color.A}) Color.Add(MakeShared<FJsonValueNumber>(V));
    Object->SetArrayField(TEXT("points"), Points);
    Object->SetArrayField(TEXT("edges"), Edges);
    Object->SetArrayField(TEXT("color"), Color);
    return Object;
}

FString SerializeConstellationJson(const TSharedRef<FJsonObject>& Object)
{
    FString Text;
    FJsonSerializer::Serialize(Object, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    return Text;
}

bool ParseObject(const TSharedPtr<FJsonObject>& Object, FFCConstellation& Out, FString& Reason)
{
    auto Fail = [&Reason](const TCHAR* Message) { Reason = Message; return false; };
    if (!Object.IsValid()) return Fail(TEXT("Expected a JSON object."));
    static const TSet<FString> Allowed = {TEXT("schemaVersion"), TEXT("id"), TEXT("points"), TEXT("edges"), TEXT("color"), TEXT("createdAt")};
    for (const auto& Pair : Object->Values)
        if (!Allowed.Contains(Pair.Key)) return Fail(TEXT("Unsupported field; send only the constellation schema."));
    double Version;
    if (!Object->HasTypedField<EJson::Number>(TEXT("schemaVersion")) || !Object->TryGetNumberField(TEXT("schemaVersion"), Version) || Version != 1.0)
        return Fail(TEXT("schemaVersion must be 1."));
    FFCConstellation Value;
    if (!Object->HasTypedField<EJson::String>(TEXT("id")) || !Object->TryGetStringField(TEXT("id"), Value.Id) || Value.Id.IsEmpty() || Value.Id.Len() > 64)
        return Fail(TEXT("id must contain 1 to 64 ASCII letters, digits, dots, underscores or hyphens."));
    for (TCHAR C : Value.Id)
        if (!((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '.' || C == '_' || C == '-'))
            return Fail(TEXT("id contains an unsupported character."));
    if (Value.Id.StartsWith(TEXT("sample."))) return Fail(TEXT("The sample ID namespace is reserved."));
    FDateTime Timestamp;
    if (!Object->HasTypedField<EJson::String>(TEXT("createdAt")) || !Object->TryGetStringField(TEXT("createdAt"), Value.CreatedAt) || Value.CreatedAt.Len() > 32
        || !Value.CreatedAt.EndsWith(TEXT("Z")) || !FDateTime::ParseIso8601(*Value.CreatedAt, Timestamp))
        return Fail(TEXT("createdAt must be a valid UTC ISO-8601 timestamp ending in Z."));
    Value.CreatedAt = Timestamp.ToIso8601();

    const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
    if (!Object->TryGetArrayField(TEXT("points"), Array) || Array->Num() < 2 || Array->Num() > UFCHillConstellations::MaxPoints)
        return Fail(TEXT("points must contain 2 to 32 [x,y] pairs."));
    for (const auto& Point : *Array)
    {
        const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
        double X, Y;
        if (!Point.IsValid() || !Point->TryGetArray(Pair) || Pair->Num() != 2 || !UnitNumber((*Pair)[0], X) || !UnitNumber((*Pair)[1], Y))
            return Fail(TEXT("Each point needs two finite numbers in [0,1]."));
        Value.Points.Add(FVector2D(X, Y));
    }
    if (!Object->TryGetArrayField(TEXT("edges"), Array) || Array->Num() < 1 || Array->Num() > UFCHillConstellations::MaxEdges)
        return Fail(TEXT("edges must contain 1 to 48 index pairs."));
    TSet<uint64> Seen;
    for (const auto& Edge : *Array)
    {
        const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
        double A, B;
        if (!Edge.IsValid() || !Edge->TryGetArray(Pair) || Pair->Num() != 2
            || (*Pair)[0]->Type != EJson::Number || (*Pair)[1]->Type != EJson::Number
            || !(*Pair)[0]->TryGetNumber(A) || !(*Pair)[1]->TryGetNumber(B)
            || !FMath::IsFinite(A) || !FMath::IsFinite(B) || A < 0 || B < 0
            || A >= Value.Points.Num() || B >= Value.Points.Num() || A != FMath::FloorToDouble(A) || B != FMath::FloorToDouble(B) || A == B)
            return Fail(TEXT("Edges need distinct integer indices within the point array."));
        const int32 IA = static_cast<int32>(A), IB = static_cast<int32>(B);
        const uint64 Key = static_cast<uint64>(FMath::Min(IA, IB)) * 32 + FMath::Max(IA, IB);
        if (Seen.Contains(Key)) return Fail(TEXT("Duplicate edges are not allowed."));
        Seen.Add(Key);
        Value.Edges.Add(FIntPoint(IA, IB));
    }
    if (!Object->TryGetArrayField(TEXT("color"), Array) || (Array->Num() != 3 && Array->Num() != 4))
        return Fail(TEXT("color must be [r,g,b] or [r,g,b,a] in [0,1]."));
    double Colors[4] = {1, 1, 1, 1};
    for (int32 I = 0; I < Array->Num(); ++I)
        if (!UnitNumber((*Array)[I], Colors[I])) return Fail(TEXT("Color components must be finite numbers in [0,1]."));
    if (Colors[3] < 0.25) return Fail(TEXT("Color alpha must be at least 0.25."));
    Value.Color = FLinearColor(Colors[0], Colors[1], Colors[2], Colors[3]);
    Out = MoveTemp(Value);
    Reason.Reset();
    return true;
}

FString SerializeStore(const TArray<FFCConstellation>& Values)
{
    auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("schemaVersion"), 1);
    TArray<TSharedPtr<FJsonValue>> Records;
    for (const auto& C : Values) if (!C.bSample) Records.Add(MakeShared<FJsonValueObject>(ToJson(C)));
    Root->SetArrayField(TEXT("constellations"), Records);
    return SerializeConstellationJson(Root);
}

bool ReadSavedFile(const FString& Path, TArray<FFCConstellation>& OutValues, FString& OutText, FString& Reason)
{
    const int64 Size = IFileManager::Get().FileSize(*Path);
    if (Size < 0 || Size > UFCHillConstellations::MaxDiskBytes)
    { Reason = TEXT("Saved constellation file is missing or oversized."); return false; }
    TSharedPtr<FJsonObject> Root;
    if (!FFileHelper::LoadFileToString(OutText, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(OutText), Root) || !Root.IsValid())
    { Reason = TEXT("Saved constellation file is invalid."); return false; }
    double Version;
    const TArray<TSharedPtr<FJsonValue>>* Records = nullptr;
    if (!Root->HasTypedField<EJson::Number>(TEXT("schemaVersion")) || !Root->TryGetNumberField(TEXT("schemaVersion"), Version)
        || Version != 1 || !Root->TryGetArrayField(TEXT("constellations"), Records) || Records->Num() > UFCHillConstellations::MaxUserConstellations)
    { Reason = TEXT("Saved constellation schema or count is invalid."); return false; }
    TArray<FFCConstellation> Candidate = {UFCHillConstellations::MakeSample()};
    TSet<FString> Seen;
    for (const auto& Record : *Records)
    {
        FFCConstellation Value;
        if (!Record.IsValid() || Record->Type != EJson::Object || !ParseObject(Record->AsObject(), Value, Reason)) return false;
        if (Seen.Contains(Value.Id)) { Reason = TEXT("Saved constellation IDs are duplicated."); return false; }
        Seen.Add(Value.Id); Candidate.Add(MoveTemp(Value));
    }
    OutValues = MoveTemp(Candidate);
    return true;
}

bool WriteVerifiedFile(const FString& Text, const FString& Path)
{
    if (!FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return false;
    TArray<FFCConstellation> Checked;
    FString ReadBack, Reason;
    return ReadSavedFile(Path, Checked, ReadBack, Reason) && ReadBack == Text;
}
}

UFCHillConstellations::UFCHillConstellations()
{
    Constellations.Add(MakeSample());
}

FFCConstellation UFCHillConstellations::MakeSample()
{
    FFCConstellation Sample;
    Sample.Id = TEXT("sample.summer_triangle");
    Sample.bSample = true;
    Sample.CreatedAt = TEXT("2026-12-09T00:00:00Z");
    Sample.Color = FLinearColor(.64f, .82f, 1.f, .86f);
    // A stylized summer-triangle sample, not an astronomical sky-position model.
    Sample.Points = {FVector2D(.19,.21), FVector2D(.82,.37), FVector2D(.45,.87)};
    Sample.Edges = {FIntPoint(0,1), FIntPoint(1,2), FIntPoint(2,0)};
    return Sample;
}

void UFCHillConstellations::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    StorageFile = FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("ForestCamp"), TEXT("Constellations"), TEXT("constellations_v1.json"));
    // Automated input/level-travel tests must never write into exhibition data.
    if (FParse::Param(FCommandLine::Get(), TEXT("ForestCampHillTest")) || FParse::Param(FCommandLine::Get(), TEXT("ForestCampConstellationTest")))
        StorageFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ForestCamp/ConstellationAutomation"), FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".json"));
    bStorageWritable = LoadFromDisk(StorageStatus);
    if (!bStorageWritable) UE_LOG(LogTemp, Warning, TEXT("ForestCamp constellation persistence unavailable: %s"), *StorageStatus);
    static bool bStandaloneTestScheduled = false;
    if (FParse::Param(FCommandLine::Get(), TEXT("ForestCampConstellationTest")) && !bStandaloneTestScheduled)
    {
        bStandaloneTestScheduled = true;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
            TArray<FString> Findings;
            const bool Passed = RunForestCampConstellationSelfTests(nullptr, Findings);
            UE_LOG(LogTemp, Display, TEXT("FC_CONSTELLATION_TEST_COMPLETE passed=%d checks=%d"), Passed, Findings.Num());
            FPlatformMisc::RequestExitWithStatus(false, Passed ? 0 : 1);
            return false;
        }), .1f);
    }
}

int32 UFCHillConstellations::GetUserCount() const { return FMath::Max(0, Constellations.Num() - 1); }

bool UFCHillConstellations::ParseConstellationJson(const FString& Json, FFCConstellation& OutValue, FString& OutReason)
{
    if (Json.Len() > MaxJsonBytes || FTCHARToUTF8(*Json).Length() > MaxJsonBytes)
    { OutReason = TEXT("Constellation JSON exceeds 16384 bytes."); return false; }
    TSharedPtr<FJsonObject> Object;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object))
    { OutReason = TEXT("Malformed constellation JSON."); return false; }
    return ParseObject(Object, OutValue, OutReason);
}

EFCConstellationResult UFCHillConstellations::ReceiveConstellationJson(const FString& Json, FString& OutReason)
{
    if (!IsInGameThread()) { OutReason = TEXT("ReceiveConstellationJson must run on the game thread."); return EFCConstellationResult::Rejected; }
    FFCConstellation Value;
    if (!ParseConstellationJson(Json, Value, OutReason)) return EFCConstellationResult::Rejected;
    if (Constellations.ContainsByPredicate([&Value](const FFCConstellation& C) { return C.Id == Value.Id; }))
    { OutReason = TEXT("Duplicate ID: original record kept."); return EFCConstellationResult::Duplicate; }
    if (GetUserCount() >= MaxUserConstellations)
    { OutReason = TEXT("Constellation storage is full (32 visitor records). No record was removed."); return EFCConstellationResult::Rejected; }
    if (!bStorageWritable || StorageFile.IsEmpty())
    { OutReason = TEXT("Persistence is unavailable; no record was accepted."); return EFCConstellationResult::PersistenceFailed; }
    auto Candidate = Constellations;
    Candidate.Add(MoveTemp(Value));
    if (!SaveToDisk(Candidate, OutReason)) { StorageStatus = OutReason; return EFCConstellationResult::PersistenceFailed; }
    Constellations = MoveTemp(Candidate);
    StorageStatus = TEXT("Saved locally.");
    OutReason = TEXT("Accepted and saved locally.");
    return EFCConstellationResult::Accepted;
}

bool UFCHillConstellations::SaveToDisk(const TArray<FFCConstellation>& Values, FString& OutReason) const
{
    const FString Text = SerializeStore(Values);
    if (FTCHARToUTF8(*Text).Length() > MaxDiskBytes)
    { OutReason = TEXT("Local constellation file exceeds its size budget."); return false; }
    auto& Files = IFileManager::Get();
    if (!Files.MakeDirectory(*FPaths::GetPath(StorageFile), true))
    { OutReason = TEXT("Cannot create the constellation storage directory."); return false; }
    const FString Temporary = StorageFile + TEXT(".pending");
    const FString Backup = StorageFile + TEXT(".bak");
    FString Previous = SerializeStore(Constellations);
    if (Files.FileExists(*StorageFile))
    {
        TArray<FFCConstellation> Checked;
        if (!ReadSavedFile(StorageFile, Checked, Previous, OutReason)) return false;
    }
    if (!WriteVerifiedFile(Text, Temporary) || !WriteVerifiedFile(Previous, Backup))
    {
        Files.Delete(*Temporary,false,false,true);
        OutReason = TEXT("Cannot verify the new file and rollback backup; existing primary was not replaced.");
        return false;
    }
    // UE IFileManager::Move may delete Dest before the rename. The verified backup
    // must remain available until the replacement and read-back both succeed.
    bool Replaced = false;
    if (bForceReplaceFailureForTests) Files.Delete(*StorageFile,false,false,true);
    else Replaced = Files.Move(*StorageFile,*Temporary,true,false,false,true);
    TArray<FFCConstellation> Checked;
    FString ReadBack, CheckReason;
    if (!Replaced || !ReadSavedFile(StorageFile,Checked,ReadBack,CheckReason) || ReadBack != Text)
    {
        const bool Restored = WriteVerifiedFile(Previous,StorageFile);
        Files.Delete(*Temporary,false,false,true);
        OutReason = Restored ? TEXT("Replacement failed; previous disk and memory state restored.")
            : TEXT("Replacement failed; previous data remains in the verified .bak for startup recovery.");
        return false;
    }
    return true;
}

bool UFCHillConstellations::LoadFromDisk(FString& OutReason)
{
    auto& Files = IFileManager::Get();
    const FString Backup = StorageFile + TEXT(".bak");
    if (Files.FileSize(*StorageFile)<0 && Files.FileSize(*Backup)<0)
    { OutReason = TEXT("No saved visitor constellations yet."); return true; }
    TArray<FFCConstellation> Candidate;
    FString Text;
    if (ReadSavedFile(StorageFile,Candidate,Text,OutReason))
    {
        Constellations=MoveTemp(Candidate);
        OutReason=TEXT("Loaded saved visitor constellations.");
        return true;
    }
    if (ReadSavedFile(Backup,Candidate,Text,OutReason))
    {
        Constellations=MoveTemp(Candidate);
        if (WriteVerifiedFile(Text,StorageFile))
        { OutReason=TEXT("Recovered the previous valid constellation backup."); return true; }
        OutReason=TEXT("Recovered backup in memory; primary write failed. Backup retained, new submissions disabled.");
        return false;
    }
    OutReason=TEXT("Neither primary nor backup is valid; files and memory were left untouched.");
    return false;
}

namespace
{
FVector2D SafePole(FVector2D Pole)
{
    return FVector2D(FMath::IsFinite(Pole.X) ? FMath::Clamp(Pole.X,0.,1.) : .5,
                     FMath::IsFinite(Pole.Y) ? FMath::Clamp(Pole.Y,0.,1.) : .48);
}

FVector2D RotateSkyPixel(FVector2D Pixel, FVector2D Center, double Cos, double Sin)
{
    const FVector2D Offset=Pixel-Center;
    return Center+FVector2D(Offset.X*Cos-Offset.Y*Sin,Offset.X*Sin+Offset.Y*Cos);
}

// Obtain Engine's default white canvas texture through its public constructor.
// This does not load/create a texture asset or require a direct RenderCore global.
const FTexture* SkyWhiteTexture()
{
    static FCanvasTileItem White(FVector2D::ZeroVector,FVector2D(1,1),FLinearColor::White);
    return White.Texture;
}

FCanvasTriangleItem& SkyStarBatch()
{
    static FCanvasTriangleItem Batch(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,SkyWhiteTexture());
    Batch.BlendMode=SE_BLEND_Translucent;
    return Batch;
}

void AppendSkyStar(TArray<FCanvasUVTri>& Triangles,FVector2D Pixel,float Radius,FLinearColor Color)
{
    if(!FMath::IsFinite(Pixel.X)||!FMath::IsFinite(Pixel.Y)||!FMath::IsFinite(Radius)||Radius<=0)return;
    constexpr int32 Sides=10;
    static const TArray<FVector2D> Ring=[] {
        TArray<FVector2D> Points;Points.Reserve(Sides+1);
        for(int32 I=0;I<=Sides;++I){const double A=2.0*PI*I/Sides;Points.Emplace(FMath::Cos(A),FMath::Sin(A));}
        return Points;
    }();
    Color.A=FMath::Clamp(Color.A,0.f,1.f);
    const FLinearColor Transparent(Color.R,Color.G,Color.B,0);
    for(int32 Layer=0;Layer<2;++Layer){
        const float R=Radius*(Layer==0?3.2f:1.25f);
        FLinearColor CenterColor=Color;CenterColor.A*=Layer==0?.14f:1.f;
        for(int32 I=0;I<Sides;++I){
            FCanvasUVTri& Tri=Triangles.AddDefaulted_GetRef();
            Tri.V0_Pos=Pixel;Tri.V1_Pos=Pixel+Ring[I]*R;Tri.V2_Pos=Pixel+Ring[I+1]*R;
            Tri.V0_Color=CenterColor;Tri.V1_Color=Transparent;Tri.V2_Color=Transparent;
        }
    }
}

void AppendSkyLine(TArray<FCanvasUVTri>& Triangles,FVector2D A,FVector2D B,float Width,FLinearColor Color)
{
    if(!FMath::IsFinite(A.X)||!FMath::IsFinite(A.Y)||!FMath::IsFinite(B.X)||!FMath::IsFinite(B.Y)||!FMath::IsFinite(Width)||Width<=0)return;
    const FVector2D Delta=B-A;const double Length=Delta.Size();if(Length<1.e-6)return;
    const FVector2D Offset=FVector2D(-Delta.Y,Delta.X)*(Width*.5/Length);
    Color.A=FMath::Clamp(Color.A,0.f,1.f);
    FCanvasUVTri& First=Triangles.AddDefaulted_GetRef();
    First.V0_Pos=A-Offset;First.V1_Pos=A+Offset;First.V2_Pos=B+Offset;
    First.V0_Color=Color;First.V1_Color=Color;First.V2_Color=Color;
    FCanvasUVTri& Second=Triangles.AddDefaulted_GetRef();
    Second.V0_Pos=A-Offset;Second.V1_Pos=B+Offset;Second.V2_Pos=B-Offset;
    Second.V0_Color=Color;Second.V1_Color=Color;Second.V2_Color=Color;
}

// Four (optionally eight) thin tapering rays: a soft "glint" so bright stars read as
// twinkling light rather than flat 2D discs. Rays fade to transparent at their tips.
void AppendSkySparkle(TArray<FCanvasUVTri>& Triangles,FVector2D Pixel,float Radius,float RayLength,FLinearColor Color,float Angle,bool bDiagonals)
{
    if(!FMath::IsFinite(Pixel.X)||!FMath::IsFinite(Pixel.Y)||Radius<=0||RayLength<=0)return;
    Color.A=FMath::Clamp(Color.A,0.f,1.f);
    const FLinearColor Tip(Color.R,Color.G,Color.B,0);
    const int32 Rays=bDiagonals?8:4;
    for(int32 I=0;I<Rays;++I){
        const bool Minor=I%2==1&&bDiagonals;
        const float A=Angle+(bDiagonals?I*PI*.25f:I*PI*.5f);
        const FVector2D Dir(FMath::Cos(A),FMath::Sin(A)),Side(-Dir.Y,Dir.X);
        const float Len=RayLength*(Minor?.45f:1.f),Half=Radius*(Minor?.22f:.34f);
        FLinearColor Base=Color;Base.A*=Minor?.45f:.85f;
        FCanvasUVTri& T=Triangles.AddDefaulted_GetRef();
        T.V0_Pos=Pixel+Side*Half;T.V1_Pos=Pixel-Side*Half;T.V2_Pos=Pixel+Dir*Len;
        T.V0_Color=Base;T.V1_Color=Base;T.V2_Color=Tip;
    }
}

bool SegmentHitsSkyRect(FVector2D A,FVector2D B,const FVector4& Rect)
{
    double Near=0,Far=1;
    const FVector2D Delta=B-A;
    for(int32 Axis=0;Axis<2;++Axis){
        const double Start=Axis==0?A.X:A.Y,D=Axis==0?Delta.X:Delta.Y;
        const double Min=Axis==0?Rect.X:Rect.Y,Max=Axis==0?Rect.Z:Rect.W;
        if(FMath::Abs(D)<1.e-9){if(Start<Min||Start>Max)return false;}
        else {double T0=(Min-Start)/D,T1=(Max-Start)/D;if(T0>T1)Swap(T0,T1);Near=FMath::Max(Near,T0);Far=FMath::Min(Far,T1);if(Near>Far)return false;}
    }
    return true;
}
}

double GetHillSkyRotationRadians(double ExhibitionHour)
{
    if(!FMath::IsFinite(ExhibitionHour))return 0;
    const double Hour=FMath::Fmod(FMath::Fmod(ExhibitionHour,24.0)+24.0,24.0);
    const double Since22=FMath::Fmod(Hour-22.0+24.0,24.0);
    return FMath::DegreesToRadians(Since22*15.0);
}

FVector2D ProjectHillSkyPoint(FVector2D BaseNormalized,FVector2D Viewport,FVector2D PolarisNormalized,double ExhibitionHour)
{
    if(!FMath::IsFinite(Viewport.X)||!FMath::IsFinite(Viewport.Y)||Viewport.X<=0||Viewport.Y<=0)return FVector2D::ZeroVector;
    const FVector2D Pole=SafePole(PolarisNormalized),Center(Pole.X*Viewport.X,Pole.Y*Viewport.Y);
    if(!FMath::IsFinite(BaseNormalized.X)||!FMath::IsFinite(BaseNormalized.Y))return Center;
    const double Angle=GetHillSkyRotationRadians(ExhibitionHour);
    return RotateSkyPixel(FVector2D(BaseNormalized.X*Viewport.X,BaseNormalized.Y*Viewport.Y),Center,FMath::Cos(Angle),FMath::Sin(Angle));
}

void DrawHillSkyStar(UCanvas* Canvas,FVector2D Pixel,float Radius,FLinearColor Color)
{
    if(!Canvas||!Canvas->Canvas)return;
    FCanvasTriangleItem& Batch=SkyStarBatch();Batch.TriangleList.Reset();
    AppendSkyStar(Batch.TriangleList,Pixel,Radius,Color);
    if(!Batch.TriangleList.IsEmpty())Canvas->DrawItem(Batch);
}

void DrawHillSparkleStar(UCanvas* Canvas,FVector2D Pixel,float Radius,FLinearColor Color,float RayLength,float Angle)
{
    if(!Canvas||!Canvas->Canvas)return;
    FCanvasTriangleItem& Batch=SkyStarBatch();Batch.TriangleList.Reset();
    AppendSkyStar(Batch.TriangleList,Pixel,Radius,Color);
    AppendSkySparkle(Batch.TriangleList,Pixel,Radius,RayLength,Color,Angle,true);
    if(!Batch.TriangleList.IsEmpty())Canvas->DrawItem(Batch);
}

void DrawHillSoftGlow(UCanvas* Canvas,FVector2D Center,FVector2D Radius,FLinearColor Color)
{
    if(!Canvas||!Canvas->Canvas||!FMath::IsFinite(Center.X)||!FMath::IsFinite(Center.Y)||Radius.X<=0||Radius.Y<=0)return;
    static FCanvasTriangleItem GlowBatch(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,SkyWhiteTexture());
    GlowBatch.BlendMode=SE_BLEND_Translucent;GlowBatch.TriangleList.Reset();
    constexpr int32 Sides=48;
    // Radial falloff rings (normalized radius, relative alpha): a hazy, edge-less halo.
    static const float Rings[][2]={{0.f,1.f},{.35f,.78f},{.62f,.42f},{.82f,.16f},{1.f,0.f}};
    const float A=FMath::Clamp(Color.A,0.f,1.f);
    for(int32 Ring=0;Ring<4;++Ring)for(int32 I=0;I<Sides;++I){
        const double A0=2.0*PI*I/Sides,A1=2.0*PI*(I+1)/Sides;
        const FVector2D D0(FMath::Cos(A0)*Radius.X,FMath::Sin(A0)*Radius.Y),D1(FMath::Cos(A1)*Radius.X,FMath::Sin(A1)*Radius.Y);
        const float R0=Rings[Ring][0],R1=Rings[Ring+1][0];
        const FLinearColor C0(Color.R,Color.G,Color.B,A*Rings[Ring][1]),C1(Color.R,Color.G,Color.B,A*Rings[Ring+1][1]);
        FCanvasUVTri& T0=GlowBatch.TriangleList.AddDefaulted_GetRef();
        T0.V0_Pos=Center+D0*R0;T0.V1_Pos=Center+D0*R1;T0.V2_Pos=Center+D1*R1;T0.V0_Color=C0;T0.V1_Color=C1;T0.V2_Color=C1;
        if(Ring>0){FCanvasUVTri& T1=GlowBatch.TriangleList.AddDefaulted_GetRef();
            T1.V0_Pos=Center+D0*R0;T1.V1_Pos=Center+D1*R1;T1.V2_Pos=Center+D1*R0;T1.V0_Color=C0;T1.V1_Color=C1;T1.V2_Color=C0;}
    }
    Canvas->DrawItem(GlowBatch);
}

void DrawHillSkyConnection(UCanvas* Canvas,FVector2D A,FVector2D B,float Width,FLinearColor Color)
{
    if(!Canvas||!Canvas->Canvas)return;
    // Independent scratch storage: drawing a HUD connection never resets the sky/star batch.
    static FCanvasTriangleItem LineBatch(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,SkyWhiteTexture());
    LineBatch.BlendMode=SE_BLEND_Translucent;LineBatch.TriangleList.Reset();
    AppendSkyLine(LineBatch.TriangleList,A,B,Width,Color);
    if(!LineBatch.TriangleList.IsEmpty())Canvas->DrawItem(LineBatch);
}

void DrawHillConstellationSky(AHUD* HUD,UCanvas* Canvas,const UFCHillConstellations* Store,double ExhibitionHour,FVector2D PolarisNormalized,FVector4 FixedReturnRect)
{
    if(!HUD||!Canvas||!Canvas->Canvas||Canvas->SizeX<=0||Canvas->SizeY<=0)return;
    const FVector2D Viewport(Canvas->SizeX,Canvas->SizeY);
    const double Unit=FMath::Min(Viewport.X,Viewport.Y);
    const float Scale=FMath::Clamp(float(Unit/720.0),.65f,2.f);
    const FVector2D Pole=SafePole(PolarisNormalized),Center(Pole.X*Viewport.X,Pole.Y*Viewport.Y);
    const double Angle=GetHillSkyRotationRadians(ExhibitionHour),Cos=FMath::Cos(Angle),Sin=FMath::Sin(Angle);
    auto Project=[&](FVector2D BasePixel){return RotateSkyPixel(BasePixel,Center,Cos,Sin);};

    // One truly opaque full-screen tile: no landscape/trees can show through Sky.
    FCanvasTileItem Background(FVector2D::ZeroVector,Viewport,FLinearColor(.0022f,.0020f,.0145f,1));
    Background.BlendMode=SE_BLEND_Opaque;Canvas->DrawItem(Background);

    const float Margin=12*Scale;
    const FVector4 ReturnBox(FixedReturnRect.X*Viewport.X-Margin,FixedReturnRect.Y*Viewport.Y-Margin,
                            FixedReturnRect.Z*Viewport.X+Margin,FixedReturnRect.W*Viewport.Y+Margin);
    const bool HasReturnBox=FMath::IsFinite(ReturnBox.X)&&FMath::IsFinite(ReturnBox.Y)&&FMath::IsFinite(ReturnBox.Z)&&FMath::IsFinite(ReturnBox.W)&&ReturnBox.X<ReturnBox.Z&&ReturnBox.Y<ReturnBox.W;
    auto StarVisible=[&](FVector2D P,float Radius){
        const float Extent=Radius*3.2f;
        if(P.X+Extent<0||P.Y+Extent<0||P.X-Extent>Viewport.X||P.Y-Extent>Viewport.Y)return false;
        return !HasReturnBox||P.X+Extent<ReturnBox.X||P.X-Extent>ReturnBox.Z||P.Y+Extent<ReturnBox.Y||P.Y-Extent>ReturnBox.W;
    };
    struct FBackdropStar {FVector2D Base;float Radius;FLinearColor Color;float Phase;};
    // Uniform disk, seeded once. Its enclosing radius covers every screen corner at
    // every rotation, so a wide viewport never reveals an empty rotated boundary.
    static const TArray<FBackdropStar> Stars=[] {
        FRandomStream Random(20261209);TArray<FBackdropStar> Values;Values.Reserve(600);
        for(int32 I=0;I<600;++I){
            const double DiskRadius=FMath::Sqrt(double(Random.FRand()));
            const double DiskAngle=Random.FRandRange(0,2*PI);
            FBackdropStar Star;Star.Base=FVector2D(FMath::Cos(DiskAngle),FMath::Sin(DiskAngle))*DiskRadius;
            const float Bright=FMath::Pow(Random.FRand(),2.f);
            // Use the existing brightness draw so seed positions/rotation stay unchanged.
            // Exactly the top eight percent of its uniform source receive larger points.
            Star.Radius=Bright>.8464f?1.5f+(FMath::Sqrt(Bright)-.92f)*10.f:.4f+Bright*.95f;
            Star.Color=Random.FRand()<.12f?FLinearColor(1,.89f,.75f,1):FLinearColor(.75f,.85f,1,1);
            Star.Color.A=.30f+.65f*Bright;Star.Phase=Random.FRandRange(0,2*PI);Values.Add(Star);
        }
        return Values;
    }();
    double CoverRadius=0;
    for(const FVector2D Corner:{FVector2D::ZeroVector,FVector2D(Viewport.X,0),FVector2D(0,Viewport.Y),Viewport})
        CoverRadius=FMath::Max(CoverRadius,(Corner-Center).Size());
    CoverRadius+=12*Scale;
    FCanvasTriangleItem& Batch=SkyStarBatch();Batch.TriangleList.Reset();Batch.TriangleList.Reserve(16000);
    // Real time affects brightness only; all positions use the single exhibition clock.
    const double TwinkleTime=FPlatformTime::Seconds()*.72;
    for(const FBackdropStar& Star:Stars){
        const FVector2D P=Project(Center+Star.Base*CoverRadius);
        const float Radius=Star.Radius*Scale;if(!StarVisible(P,Radius))continue;
        // Gentle scintillation: brightness breathes, and the brightest stars carry a faint glint
        // whose rays lengthen/shorten slowly instead of a uniform flat dot.
        const float Breath=.5f+.5f*FMath::Sin(TwinkleTime*(1.f+.6f*FMath::Frac(Star.Phase))+Star.Phase);
        FLinearColor Color=Star.Color;Color.A*=.78f+.22f*Breath;
        AppendSkyStar(Batch.TriangleList,P,Radius,Color);
        if(Star.Radius>1.5f){
            FLinearColor Glint=Color;Glint.A*=.55f;
            AppendSkySparkle(Batch.TriangleList,P,Radius*.9f,Radius*(3.2f+3.f*Breath),Glint,.12f+Star.Phase*.02f,Star.Radius>2.f);
        }
    }

    // Small, square drawing areas preserve visitors' shapes at every window aspect.
    // These are offsets in isotropic sky units, not screen-axis-scaled rectangles.
    static const FVector2D Centers[]={FVector2D(.25,-.15),FVector2D(-.29,-.12),FVector2D(.24,.24),FVector2D(-.25,.25),FVector2D(.04,.35)};
    if(Store){
        const auto& Values=Store->GetConstellations();
        auto Draw=[&](const FFCConstellation& Value,int32 AreaIndex){
            const FVector2D BaseCenter=Center+Centers[AreaIndex]*Unit;
            const double Size=Unit*(AreaIndex==0?.16:.14);
            TArray<FVector2D,TInlineAllocator<32>> Points;
            for(const FVector2D& P:Value.Points)Points.Add(Project(BaseCenter+(P-FVector2D(.5,.5))*Size));
            FLinearColor LineColor=Value.Color;LineColor.A*=.37f;
            for(const FIntPoint& Edge:Value.Edges){
                if(!Points.IsValidIndex(Edge.X)||!Points.IsValidIndex(Edge.Y))continue;
                const FVector2D A=Points[Edge.X],B=Points[Edge.Y];
                if(HasReturnBox&&SegmentHitsSkyRect(A,B,ReturnBox))continue;
                if(FMath::Max(A.X,B.X)<0||FMath::Max(A.Y,B.Y)<0||FMath::Min(A.X,B.X)>Viewport.X||FMath::Min(A.Y,B.Y)>Viewport.Y)continue;
                AppendSkyLine(Batch.TriangleList,A,B,.85f*Scale,LineColor);
            }
            for(const FVector2D& P:Points)if(StarVisible(P,1.45f*Scale))AppendSkyStar(Batch.TriangleList,P,1.45f*Scale,Value.Color);
        };
        if(!Values.IsEmpty())Draw(Values[0],0);
        const int32 Begin=FMath::Max(1,Values.Num()-UFCHillConstellations::MaxVisibleUserConstellations);
        for(int32 I=Begin;I<Values.Num();++I)Draw(Values[I],1+I-Begin);
    }
    // Polaris is the fixed rotation axis, deliberately brighter than the other stars.
    const bool ShowPolaris=StarVisible(Center,3.4f*Scale);
    if(ShowPolaris){
        const float Breath=.5f+.5f*FMath::Sin(TwinkleTime*1.3f);
        AppendSkyStar(Batch.TriangleList,Center,3.0f*Scale,FLinearColor(.92f,.96f,1,1));
        AppendSkySparkle(Batch.TriangleList,Center,2.6f*Scale,(10.f+5.f*Breath)*Scale,FLinearColor(.85f,.92f,1,.75f),.0f,true);
    }
    if(!Batch.TriangleList.IsEmpty())Canvas->DrawItem(Batch);
    // The Polaris star stays as the rotation axis; its caption is intentionally not drawn.
}
