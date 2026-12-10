#include "ForestCampVisitorStars.h"
#include "ForestCampConstellations.h"

#include "CanvasItem.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
bool IsAutomationRun()
{
    static const TCHAR* Flags[] = {TEXT("ForestCampHillTest"), TEXT("ForestCampConstellationTest"), TEXT("ForestCampVisitorStarTest"),
        TEXT("ForestCampSelfTest"), TEXT("ForestCampLakeFishingTest"), TEXT("ForestCampReturnTest"), TEXT("ForestCampNightSelfTest"),
        TEXT("ForestCampHillSkyReview"), TEXT("ForestCampHillSkyProfile"), TEXT("ForestCampHillLayoutReview")};
    for (const TCHAR* Flag : Flags) if (FParse::Param(FCommandLine::Get(), Flag)) return true;
    return false;
}

FString CleanText(const FString& In, int32 MaxChars)
{
    FString Out;
    Out.Reserve(FMath::Min(In.Len(), MaxChars));
    for (TCHAR C : In)
    {
        if (C == TEXT('\n') || C == TEXT('\r') || C == TEXT('\t')) C = TEXT(' ');
        if (C < 32 || C == 127) continue;
        Out.AppendChar(C);
    }
    Out.TrimStartAndEndInline();
    // Collapse runs of spaces so the HUD wrap stays tidy.
    while (Out.ReplaceInline(TEXT("  "), TEXT(" ")) > 0) {}
    if (Out.Len() > MaxChars) Out = Out.Left(MaxChars);
    return Out;
}

bool SameStar(const FFCVisitorStar& A, const FFCVisitorStar& B)
{
    return A.Id == B.Id && A.Name == B.Name && A.Message == B.Message && A.WebPosition.Equals(B.WebPosition, 1.e-4)
        && FMath::IsNearlyEqual(A.Size, B.Size) && A.ColorHex == B.ColorHex && A.CreatedAt == B.CreatedAt;
}

TSharedRef<FJsonObject> StarToJson(const FFCVisitorStar& Star)
{
    auto Object = MakeShared<FJsonObject>();
    Object->SetStringField(TEXT("id"), Star.Id);
    Object->SetStringField(TEXT("star_name"), Star.Name);
    Object->SetStringField(TEXT("message"), Star.Message);
    Object->SetNumberField(TEXT("x"), Star.WebPosition.X);
    Object->SetNumberField(TEXT("y"), Star.WebPosition.Y);
    Object->SetStringField(TEXT("color"), Star.ColorHex);
    Object->SetNumberField(TEXT("size"), Star.Size);
    Object->SetStringField(TEXT("created_at"), Star.CreatedAt);
    return Object;
}
}

void UFCVisitorStars::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const bool bAutomation = IsAutomationRun();
    bCacheEnabled = !bAutomation;
    CacheFile = FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("ForestCamp"), TEXT("VisitorStars"), TEXT("visitor_stars_cache_v1.json"));
    if (bCacheEnabled) LoadCache();

    FString Override;
    if (FParse::Value(FCommandLine::Get(), TEXT("ForestCampStarFeed="), Override, false))
    {
        bCommandLineOverride = true;
        if (Override.Equals(TEXT("off"), ESearchCase::IgnoreCase)) { FeedUrl.Reset(); bFeedEnabled = false; FeedStatus = TEXT("Visitor star feed disabled by -ForestCampStarFeed=off."); }
        else { FeedUrl = Override; bFeedEnabled = true; NextPollAt = 0; FeedStatus = TEXT("Waiting for the first visitor star response."); }
    }
    else if (bAutomation)
    {
        // Automated tests must not depend on a network service or read live visitor data.
        bCommandLineOverride = true;
        bFeedEnabled = false;
        FeedStatus = TEXT("Visitor star feed disabled during automated tests.");
    }
    TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UFCVisitorStars::Tick), .25f);
}

void UFCVisitorStars::Deinitialize()
{
    if (TickerHandle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
    TickerHandle.Reset();
    Super::Deinitialize();
}

void UFCVisitorStars::ConfigureFeed(const FString& Url, float IntervalSeconds, bool bEnabled)
{
    // A command-line URL (exhibition launcher) or test isolation wins over map/Blueprint values.
    if (bCommandLineOverride) return;
    const FString CleanUrl = Url.TrimStartAndEnd();
    const float Interval = FMath::IsFinite(IntervalSeconds) ? FMath::Clamp(IntervalSeconds, 1.f, 600.f) : 5.f;
    const bool bNowEnabled = bEnabled && (CleanUrl.StartsWith(TEXT("http://")) || CleanUrl.StartsWith(TEXT("https://")));
    if (bNowEnabled == bFeedEnabled && CleanUrl == FeedUrl && FMath::IsNearlyEqual(Interval, PollSeconds)) return;
    const bool bUrlChanged = CleanUrl != FeedUrl;
    FeedUrl = CleanUrl; PollSeconds = Interval; bFeedEnabled = bNowEnabled;
    if (!bFeedEnabled) FeedStatus = bEnabled ? TEXT("Visitor star feed URL must start with http:// or https://.") : TEXT("Visitor star feed is off.");
    else if (bUrlChanged || NextPollAt == 0) { NextPollAt = 0; FeedStatus = TEXT("Waiting for the first visitor star response."); }
}

void UFCVisitorStars::RequestRefreshNow() { NextPollAt = 0; }

bool UFCVisitorStars::Tick(float)
{
    if (!bFeedEnabled || bRequestInFlight || FeedUrl.IsEmpty()) return true;
    const double Now = FPlatformTime::Seconds();
    if (Now < NextPollAt) return true;
    NextPollAt = Now + PollSeconds;
    SendRequest();
    return true;
}

void UFCVisitorStars::SendRequest()
{
    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(FeedUrl);
    Request->SetVerb(TEXT("GET"));
    Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
    Request->SetHeader(TEXT("Cache-Control"), TEXT("no-cache"));
    Request->SetTimeout(FMath::Clamp(PollSeconds, 2.f, 10.f));
    TWeakObjectPtr<UFCVisitorStars> Weak(this);
    Request->OnProcessRequestComplete().BindLambda([Weak](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceeded)
    {
        UFCVisitorStars* Self = Weak.Get();
        if (!Self) return;
        Self->bRequestInFlight = false;
        const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
        FString Body;
        if (Response.IsValid() && Response->GetContentLength() <= MaxResponseBytes) Body = Response->GetContentAsString();
        Self->HandleResponse(bSucceeded && Response.IsValid(), Code, Body);
    });
    bRequestInFlight = Request->ProcessRequest();
    if (!bRequestInFlight) FeedStatus = TEXT("Could not start the visitor star request.");
}

void UFCVisitorStars::HandleResponse(bool bSucceeded, int32 HttpCode, const FString& Body)
{
    const FString Time = FDateTime::Now().ToString(TEXT("%H:%M:%S"));
    if (!bSucceeded) { FeedStatus = FString::Printf(TEXT("%s offline: kept %d stars (no response)."), *Time, Stars.Num()); return; }
    if (HttpCode < 200 || HttpCode >= 300) { FeedStatus = FString::Printf(TEXT("%s HTTP %d: kept %d stars."), *Time, HttpCode, Stars.Num()); return; }
    FString Reason;
    const int32 Count = ReceiveStarsJson(Body, true, Reason);
    FeedStatus = Count < 0 ? FString::Printf(TEXT("%s rejected: %s Kept %d stars."), *Time, *Reason, Stars.Num())
                           : FString::Printf(TEXT("%s OK: %d stars. %s"), *Time, Stars.Num(), *Reason);
}

int32 UFCVisitorStars::FindStarIndex(const FString& Id) const
{
    return Stars.IndexOfByPredicate([&Id](const FFCVisitorStar& S) { return S.Id == Id; });
}

bool UFCVisitorStars::FindStar(const FString& Id, FFCVisitorStar& OutStar) const
{
    const int32 Index = FindStarIndex(Id);
    if (Index == INDEX_NONE) return false;
    OutStar = Stars[Index];
    return true;
}

bool UFCVisitorStars::ParseHexColor(const FString& InHex, FLinearColor& OutColor)
{
    FString Hex = InHex.TrimStartAndEnd();
    if (Hex.StartsWith(TEXT("#"))) Hex.RightChopInline(1);
    if (Hex.Len() == 3) Hex = FString::Printf(TEXT("%c%c%c%c%c%c"), Hex[0], Hex[0], Hex[1], Hex[1], Hex[2], Hex[2]);
    if (Hex.Len() != 6 && Hex.Len() != 8) return false;
    for (TCHAR C : Hex) if (!FChar::IsHexDigit(C)) return false;
    // Web colors are sRGB; FLinearColor(FColor) converts them for UE's linear canvas pipeline.
    const FColor Srgb = FColor::FromHex(Hex);
    OutColor = FLinearColor(FColor(Srgb.R, Srgb.G, Srgb.B, 255));
    return true;
}

bool UFCVisitorStars::ParseStarObject(const TSharedPtr<FJsonObject>& Object, FFCVisitorStar& Out, FString& OutReason)
{
    auto Fail = [&OutReason](const TCHAR* Message) { OutReason = Message; return false; };
    if (!Object.IsValid()) return Fail(TEXT("Expected a star object."));
    FFCVisitorStar Star;
    // Supabase returns a UUID string; numeric ids are accepted for other senders.
    double NumericId = 0;
    if (!Object->TryGetStringField(TEXT("id"), Star.Id))
    {
        if (!Object->TryGetNumberField(TEXT("id"), NumericId) || !FMath::IsFinite(NumericId)) return Fail(TEXT("Star id is missing."));
        Star.Id = FString::Printf(TEXT("%lld"), static_cast<int64>(NumericId));
    }
    Star.Id.TrimStartAndEndInline();
    if (Star.Id.IsEmpty() || Star.Id.Len() > 64) return Fail(TEXT("Star id must be 1 to 64 characters."));
    for (TCHAR C : Star.Id)
        if (!(FChar::IsAlnum(C) && C < 128) && C != '-' && C != '_' && C != '.') return Fail(TEXT("Star id contains an unsupported character."));

    FString Name;
    if (!Object->TryGetStringField(TEXT("star_name"), Name)) Object->TryGetStringField(TEXT("name"), Name);
    Star.Name = CleanText(Name, MaxNameChars);
    if (Star.Name.IsEmpty()) return Fail(TEXT("Star name is empty."));
    FString Message;
    if (Object->TryGetStringField(TEXT("message"), Message)) Star.Message = CleanText(Message, MaxMessageChars);

    double X = 0, Y = 0;
    if (!Object->TryGetNumberField(TEXT("x"), X) || !Object->TryGetNumberField(TEXT("y"), Y) || !FMath::IsFinite(X) || !FMath::IsFinite(Y))
        return Fail(TEXT("Star x/y must be numbers."));
    if (X < -1 || X > 101 || Y < -1 || Y > 101) return Fail(TEXT("Star x/y must be web percentages (0..100)."));
    Star.WebPosition = FVector2D(FMath::Clamp(X, 0., 100.), FMath::Clamp(Y, 0., 100.));

    double Size = 5;
    if (Object->TryGetNumberField(TEXT("size"), Size) && FMath::IsFinite(Size)) Star.Size = FMath::Clamp(float(Size), 1.f, 20.f);

    FString Hex;
    Object->TryGetStringField(TEXT("color"), Hex);
    if (!ParseHexColor(Hex, Star.Color)) { Star.Color = FLinearColor(FColor(0xB9, 0xD9, 0xFF)); Hex = TEXT("#B9D9FF"); }
    Star.ColorHex = Hex.TrimStartAndEnd().ToUpper();
    if (!Star.ColorHex.StartsWith(TEXT("#"))) Star.ColorHex = TEXT("#") + Star.ColorHex;

    FString Created;
    if (Object->TryGetStringField(TEXT("created_at"), Created) || Object->TryGetStringField(TEXT("createdAt"), Created))
        Star.CreatedAt = Created.Left(40);
    Out = MoveTemp(Star);
    OutReason.Reset();
    return true;
}

int32 UFCVisitorStars::ReceiveStarsJson(const FString& Json, bool bTreatArrayAsSnapshot, FString& OutReason)
{
    if (!IsInGameThread()) { OutReason = TEXT("ReceiveStarsJson must run on the game thread."); return -1; }
    if (Json.Len() > MaxResponseBytes) { OutReason = TEXT("Payload is larger than 1 MB."); return -1; }
    TSharedPtr<FJsonValue> Root;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
    { OutReason = TEXT("Malformed JSON."); return -1; }

    if (Root->Type == EJson::Object)
    {
        FFCVisitorStar Star;
        if (!ParseStarObject(Root->AsObject(), Star, OutReason)) return -1;
        Star.bFromFeed = false;
        const int32 Index = FindStarIndex(Star.Id);
        if (Index != INDEX_NONE)
        {
            Star.bFromFeed = Stars[Index].bFromFeed;
            if (!SameStar(Stars[Index], Star)) { Stars[Index] = Star; ++Revision; }
            OutReason = TEXT("Star updated.");
            return 1;
        }
        if (Stars.Num() >= MaxStars) { OutReason = TEXT("Visitor star limit reached; oldest stars were kept."); return -1; }
        Stars.Add(MoveTemp(Star)); ++Revision;
        OutReason = TEXT("Star added.");
        return 1;
    }
    if (Root->Type != EJson::Array) { OutReason = TEXT("Expected a star array or a star object."); return -1; }

    TArray<FFCVisitorStar> Incoming;
    TSet<FString> Seen;
    int32 Skipped = 0;
    for (const TSharedPtr<FJsonValue>& Value : Root->AsArray())
    {
        FFCVisitorStar Star;
        FString Reason;
        if (!Value.IsValid() || Value->Type != EJson::Object || !ParseStarObject(Value->AsObject(), Star, Reason) || Seen.Contains(Star.Id)) { ++Skipped; continue; }
        Seen.Add(Star.Id);
        Star.bFromFeed = true;
        Incoming.Add(MoveTemp(Star));
    }
    // Newest records win when the database grows past the local limit.
    if (Incoming.Num() > MaxStars) { Skipped += Incoming.Num() - MaxStars; Incoming.RemoveAt(0, Incoming.Num() - MaxStars); }
    if (bTreatArrayAsSnapshot)
    {
        if (ApplySnapshot(Incoming)) SaveCache();
    }
    else
    {
        for (FFCVisitorStar& Star : Incoming)
        {
            const int32 Index = FindStarIndex(Star.Id);
            if (Index != INDEX_NONE) { if (!SameStar(Stars[Index], Star)) { Stars[Index] = Star; ++Revision; } }
            else if (Stars.Num() < MaxStars) { Stars.Add(Star); ++Revision; }
        }
    }
    OutReason = Skipped > 0 ? FString::Printf(TEXT("%d invalid records skipped."), Skipped) : FString();
    return Incoming.Num();
}

bool UFCVisitorStars::ApplySnapshot(const TArray<FFCVisitorStar>& Incoming)
{
    TArray<FFCVisitorStar> Next;
    Next.Reserve(Incoming.Num() + 8);
    // Manually injected (OSC/Blueprint) stars that are not in the feed stay; feed records follow the snapshot.
    TSet<FString> FeedIds;
    for (const FFCVisitorStar& Star : Incoming) FeedIds.Add(Star.Id);
    // Feed order (created_at ascending) first, manual stars after, so a repeated snapshot is a no-op.
    Next.Append(Incoming);
    for (const FFCVisitorStar& Star : Stars) if (!Star.bFromFeed && !FeedIds.Contains(Star.Id)) Next.Add(Star);
    if (Next.Num() > MaxStars) Next.SetNum(MaxStars);
    bool bChanged = Next.Num() != Stars.Num();
    for (int32 I = 0; !bChanged && I < Next.Num(); ++I) bChanged = !SameStar(Next[I], Stars[I]) || Next[I].bFromFeed != Stars[I].bFromFeed;
    if (!bChanged) return false;
    Stars = MoveTemp(Next);
    ++Revision;
    return true;
}

void UFCVisitorStars::SaveCache() const
{
    if (!bCacheEnabled || CacheFile.IsEmpty()) return;
    TArray<TSharedPtr<FJsonValue>> Values;
    for (const FFCVisitorStar& Star : Stars) if (Star.bFromFeed) Values.Add(MakeShared<FJsonValueObject>(StarToJson(Star)));
    FString Text;
    FJsonSerializer::Serialize(Values, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(CacheFile), true);
    const FString Temporary = CacheFile + TEXT(".pending");
    // Write-then-move so a crash mid-write never leaves a half cache behind.
    if (FFileHelper::SaveStringToFile(Text, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        IFileManager::Get().Move(*CacheFile, *Temporary, true, true, false, true);
}

void UFCVisitorStars::LoadCache()
{
    if (IFileManager::Get().FileSize(*CacheFile) <= 0 || IFileManager::Get().FileSize(*CacheFile) > MaxResponseBytes) return;
    FString Text, Reason;
    if (!FFileHelper::LoadFileToString(Text, *CacheFile)) return;
    const int32 Count = ReceiveStarsJson(Text, true, Reason);
    FeedStatus = Count >= 0 ? FString::Printf(TEXT("Loaded %d cached visitor stars."), Stars.Num()) : TEXT("Visitor star cache was invalid and ignored.");
}

// ---------------------------------------------------------------------------
// Sky placement and drawing

FVector2D VisitorStarBasePixel(FVector2D WebPercent, const FFCVisitorStarSkyParams& P)
{
    const FVector2D Pole(FMath::Clamp(P.PolarisNormalized.X, 0., 1.) * P.Viewport.X, FMath::Clamp(P.PolarisNormalized.Y, 0., 1.) * P.Viewport.Y);
    const double Unit = FMath::Min(P.Viewport.X, P.Viewport.Y);
    const double Radius = Unit * (FMath::IsFinite(P.SkyRadius) ? FMath::Clamp(P.SkyRadius, .05f, 2.f) : .42f);
    const double Aspect = FMath::IsFinite(P.WebAspect) ? FMath::Clamp(P.WebAspect, .2f, 5.f) : 1.15f;
    // Web (50,50) is the canvas center -> Polaris. Screen Y grows downward like the web canvas.
    const FVector2D Offset((WebPercent.X - 50.) / 50. * Aspect, (WebPercent.Y - 50.) / 50.);
    return Pole + Offset * Radius;
}

FVector2D ProjectVisitorStar(FVector2D WebPercent, const FFCVisitorStarSkyParams& P)
{
    const FVector2D Pole(FMath::Clamp(P.PolarisNormalized.X, 0., 1.) * P.Viewport.X, FMath::Clamp(P.PolarisNormalized.Y, 0., 1.) * P.Viewport.Y);
    const FVector2D Offset = VisitorStarBasePixel(WebPercent, P) - Pole;
    // Identical rotation to DrawHillConstellationSky: one exhibition clock for every celestial point.
    const double Angle = GetHillSkyRotationRadians(P.ExhibitionHour), Cos = FMath::Cos(Angle), Sin = FMath::Sin(Angle);
    return Pole + FVector2D(Offset.X * Cos - Offset.Y * Sin, Offset.X * Sin + Offset.Y * Cos);
}

float VisitorStarRadius(float WebSize, float CanvasScale, float SizeScale)
{
    const float Size = FMath::IsFinite(WebSize) ? WebSize : 5.f;
    const float Scale = FMath::IsFinite(SizeScale) ? FMath::Clamp(SizeScale, .2f, 5.f) : 1.f;
    // Web slider 3..9 -> clearly above the brightest backdrop stars (~2.4), largest a bit over Polaris (3.0).
    return CanvasScale * Scale * FMath::GetMappedRangeValueClamped(FVector2f(3.f, 9.f), FVector2f(2.3f, 4.2f), Size);
}

void CollectVisibleVisitorStars(const UFCVisitorStars* Store, const FFCVisitorStarSkyParams& P, TArray<FFCVisitorStarScreen>& Out)
{
    Out.Reset();
    if (!Store || P.Viewport.X <= 0 || P.Viewport.Y <= 0) return;
    const auto& Stars = Store->GetStars();
    const double Unit = FMath::Min(P.Viewport.X, P.Viewport.Y);
    const float CanvasScale = FMath::Clamp(float(Unit / 720.0), .65f, 2.f);
    const float Margin = 12 * CanvasScale;
    const FVector4 Box(P.ReturnRect.X * P.Viewport.X - Margin, P.ReturnRect.Y * P.Viewport.Y - Margin, P.ReturnRect.Z * P.Viewport.X + Margin, P.ReturnRect.W * P.Viewport.Y + Margin);
    const bool HasBox = Box.X < Box.Z && Box.Y < Box.W;
    const int32 Begin = FMath::Max(0, Stars.Num() - FMath::Max(0, P.MaxVisible));
    for (int32 I = Begin; I < Stars.Num(); ++I)
    {
        FFCVisitorStarScreen Screen;
        Screen.StoreIndex = I;
        Screen.Pixel = ProjectVisitorStar(Stars[I].WebPosition, P);
        Screen.Radius = VisitorStarRadius(Stars[I].Size, CanvasScale, P.SizeScale);
        const float Extent = Screen.Radius * 4.2f;
        if (Screen.Pixel.X + Extent < 0 || Screen.Pixel.Y + Extent < 0 || Screen.Pixel.X - Extent > P.Viewport.X || Screen.Pixel.Y - Extent > P.Viewport.Y) continue;
        // The red return asterism is fixed on screen; visitor stars never draw over it or steal its selection.
        if (HasBox && Screen.Pixel.X + Extent >= Box.X && Screen.Pixel.X - Extent <= Box.Z && Screen.Pixel.Y + Extent >= Box.Y && Screen.Pixel.Y - Extent <= Box.W) continue;
        Out.Add(Screen);
    }
}

namespace
{
const FTexture* VisitorWhiteTexture()
{
    static FCanvasTileItem White(FVector2D::ZeroVector, FVector2D(1, 1), FLinearColor::White);
    return White.Texture;
}

void AppendDisc(TArray<FCanvasUVTri>& Tris, FVector2D Center, float Radius, FLinearColor Inner, FLinearColor Outer, int32 Sides = 14)
{
    for (int32 I = 0; I < Sides; ++I)
    {
        const double A0 = 2. * PI * I / Sides, A1 = 2. * PI * (I + 1) / Sides;
        FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
        T.V0_Pos = Center; T.V1_Pos = Center + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * Radius; T.V2_Pos = Center + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * Radius;
        T.V0_Color = Inner; T.V1_Color = Outer; T.V2_Color = Outer;
    }
}

void AppendRays(TArray<FCanvasUVTri>& Tris, FVector2D Center, float Width, float Length, FLinearColor Color, float Angle)
{
    const FLinearColor Tip(Color.R, Color.G, Color.B, 0);
    for (int32 I = 0; I < 8; ++I)
    {
        const bool Minor = I % 2 == 1;
        const float A = Angle + I * PI * .25f;
        const FVector2D Dir(FMath::Cos(A), FMath::Sin(A)), Side(-Dir.Y, Dir.X);
        FLinearColor Base = Color; Base.A *= Minor ? .4f : .85f;
        FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
        T.V0_Pos = Center + Side * Width * (Minor ? .22f : .34f); T.V1_Pos = Center - Side * Width * (Minor ? .22f : .34f); T.V2_Pos = Center + Dir * Length * (Minor ? .45f : 1.f);
        T.V0_Color = Base; T.V1_Color = Base; T.V2_Color = Tip;
    }
}

void AppendRing(TArray<FCanvasUVTri>& Tris, FVector2D Center, float Radius, float Width, FLinearColor Color)
{
    constexpr int32 Sides = 40;
    for (int32 I = 0; I < Sides; ++I)
    {
        const double A0 = 2. * PI * I / Sides, A1 = 2. * PI * (I + 1) / Sides;
        const FVector2D D0(FMath::Cos(A0), FMath::Sin(A0)), D1(FMath::Cos(A1), FMath::Sin(A1));
        FCanvasUVTri& T0 = Tris.AddDefaulted_GetRef();
        T0.V0_Pos = Center + D0 * (Radius - Width); T0.V1_Pos = Center + D0 * Radius; T0.V2_Pos = Center + D1 * Radius;
        T0.V0_Color = T0.V1_Color = T0.V2_Color = Color;
        FCanvasUVTri& T1 = Tris.AddDefaulted_GetRef();
        T1.V0_Pos = Center + D0 * (Radius - Width); T1.V1_Pos = Center + D1 * Radius; T1.V2_Pos = Center + D1 * (Radius - Width);
        T1.V0_Color = T1.V1_Color = T1.V2_Color = Color;
    }
}
}

void DrawHillVisitorStars(UCanvas* Canvas, const UFCVisitorStars* Store, const FFCVisitorStarSkyParams& Params, const FString& SelectedId)
{
    if (!Canvas || !Canvas->Canvas || !Store) return;
    TArray<FFCVisitorStarScreen> Visible;
    CollectVisibleVisitorStars(Store, Params, Visible);
    if (Visible.IsEmpty()) return;
    static FCanvasTriangleItem Batch(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, VisitorWhiteTexture());
    Batch.BlendMode = SE_BLEND_Translucent;
    Batch.TriangleList.Reset();
    Batch.TriangleList.Reserve(Visible.Num() * 46);
    const double Time = FPlatformTime::Seconds() * .72;
    const auto& Stars = Store->GetStars();
    for (const FFCVisitorStarScreen& Screen : Visible)
    {
        const FFCVisitorStar& Star = Stars[Screen.StoreIndex];
        // Per-star phase from the id keeps each visitor star twinkling on its own rhythm.
        const float Phase = float(GetTypeHash(Star.Id) % 6283) / 1000.f;
        const float Breath = .5f + .5f * FMath::Sin(Time * (1.1f + .5f * FMath::Frac(Phase)) + Phase);
        FLinearColor Color = Star.Color; Color.A = .82f + .18f * Breath;
        const FLinearColor Clear(Color.R, Color.G, Color.B, 0);
        // A wide tinted halo makes pastel web colors read as colored light, not white dots.
        FLinearColor Halo = Color; Halo.A *= .24f + .08f * Breath;
        AppendDisc(Batch.TriangleList, Screen.Pixel, Screen.Radius * 4.2f, Halo, Clear, 20);
        AppendDisc(Batch.TriangleList, Screen.Pixel, Screen.Radius * 1.3f, Color, Clear);
        FLinearColor Core = FMath::Lerp(Color, FLinearColor::White, .55f); Core.A = Color.A;
        AppendDisc(Batch.TriangleList, Screen.Pixel, Screen.Radius * .55f, Core, Color, 8);
        FLinearColor Glint = Color; Glint.A *= .55f;
        AppendRays(Batch.TriangleList, Screen.Pixel, Screen.Radius * .9f, Screen.Radius * (2.6f + 1.8f * Breath), Glint, .2f + Phase * .05f);
        if (!SelectedId.IsEmpty() && Star.Id == SelectedId)
        {
            FLinearColor RingColor = Color; RingColor.A = .55f + .25f * Breath;
            AppendRing(Batch.TriangleList, Screen.Pixel, Screen.Radius * 5.2f, FMath::Max(1.2f, Screen.Radius * .35f), RingColor);
        }
    }
    Canvas->DrawItem(Batch);
}
