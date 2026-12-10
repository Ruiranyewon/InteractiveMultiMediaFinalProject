#include "ForestCampConstellations.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
FString Fixture(const FString& Id, int32 PointCount = 3, int32 EdgeCount = 2)
{
    FString Points, Edges;
    for (int32 I = 0; I < PointCount; ++I)
    {
        if (I) Points += TEXT(",");
        Points += FString::Printf(TEXT("[%.5f,%.5f]"), I / static_cast<double>(FMath::Max(1, PointCount-1)), (I%3)/2.0);
    }
    int32 Count = 0;
    for (int32 A = 0; A < PointCount && Count < EdgeCount; ++A)
        for (int32 B = A+1; B < PointCount && Count < EdgeCount; ++B)
        {
            if (Count++) Edges += TEXT(",");
            Edges += FString::Printf(TEXT("[%d,%d]"),A,B);
        }
    return FString::Printf(TEXT("{\"schemaVersion\":1,\"id\":\"%s\",\"points\":[%s],\"edges\":[%s],\"color\":[0.6,0.8,1.0,1.0],\"createdAt\":\"2026-12-09T12:00:00Z\"}"),*Id,*Points,*Edges);
}
}

bool RunForestCampConstellationSelfTests(UWorld* World, TArray<FString>& Findings)
{
    // Isolated objects/files only. No active GameInstance subsystem is mutated.
    TStrongObjectPtr<UGameInstance> Owner(NewObject<UGameInstance>());
    TStrongObjectPtr<UFCHillConstellations> Store(NewObject<UFCHillConstellations>(Owner.Get()));
    const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ForestCamp/ConstellationTests"), FGuid::NewGuid().ToString(EGuidFormats::Digits));
    IFileManager::Get().MakeDirectory(*Directory, true);
    struct FCleanup { FString Path; ~FCleanup() { IFileManager::Get().DeleteDirectory(*Path,false,true); } } Cleanup{Directory};
    Store->StorageFile = FPaths::Combine(Directory,TEXT("records.json"));
    int32 Failures = 0;
    TArray<FString> Results;
    auto Check = [&](const TCHAR* Name, bool Passed) {
        FString Result = FString(Passed?TEXT("PASS: "):TEXT("FAIL: "))+Name;
        Findings.Add(Result); Results.Add(Result); if (!Passed) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("FC_CONSTELLATION_TEST %s"),*Result);
    };
    FString Reason;
    FFCConstellation Parsed;
    const FString Valid = Fixture(TEXT("test-001"));
    Check(TEXT("The sample is available before any visitor submission"),Store->GetConstellations().Num()==1 && Store->GetConstellations()[0].bSample && Store->GetUserCount()==0);
    Check(TEXT("Valid normalized points, edges, color and UTC timestamp parse"),UFCHillConstellations::ParseConstellationJson(Valid,Parsed,Reason) && Parsed.Points.Num()==3 && Parsed.Edges.Num()==2 && Parsed.Id==TEXT("test-001"));
    auto Reject = [&](const TCHAR* Name,const FString& Json) { Check(Name,!UFCHillConstellations::ParseConstellationJson(Json,Parsed,Reason)); };
    Reject(TEXT("Malformed JSON is rejected"),TEXT("{\"id\":"));
    Reject(TEXT("Wrong schema version is rejected"),Valid.Replace(TEXT("\"schemaVersion\":1"),TEXT("\"schemaVersion\":2")));
    Reject(TEXT("String schema version is not coerced to a number"),Valid.Replace(TEXT("\"schemaVersion\":1"),TEXT("\"schemaVersion\":\"1\"")));
    Reject(TEXT("A missing required field is rejected"),Valid.Replace(TEXT("\"createdAt\":\"2026-12-09T12:00:00Z\""),TEXT("\"other\":1")));
    Reject(TEXT("Unsupported personal-data fields are rejected"),Valid.LeftChop(1)+TEXT(",\"email\":\"example@example.invalid\"}"));
    Reject(TEXT("Path-like IDs cannot become file paths"),Fixture(TEXT("../../another-file")));
    Reject(TEXT("Reserved sample IDs cannot be replaced"),Fixture(TEXT("sample.summer_triangle")));
    Reject(TEXT("Overlong IDs are rejected"),Fixture(FString::ChrN(65,'a')));
    Reject(TEXT("Non-finite literal coordinates are rejected"),Valid.Replace(TEXT("0.00000"),TEXT("NaN")));
    Reject(TEXT("Overflow coordinates are rejected"),Valid.Replace(TEXT("0.00000"),TEXT("1e999")));
    Reject(TEXT("String coordinates are not coerced"),Valid.Replace(TEXT("0.00000"),TEXT("\"0.0\"")));
    Reject(TEXT("Coordinates outside [0,1] are rejected"),Valid.Replace(TEXT("0.50000"),TEXT("1.01")));
    Reject(TEXT("One-point drawings are rejected"),Fixture(TEXT("one-point"),1,0));
    Reject(TEXT("Point count above 32 is rejected"),Fixture(TEXT("too-many-points"),33,2));
    Reject(TEXT("Edge count above 48 is rejected"),Fixture(TEXT("too-many-edges"),16,49));
    Check(TEXT("Exactly 32 points and 48 edges are accepted"),UFCHillConstellations::ParseConstellationJson(Fixture(TEXT("at-caps"),32,48),Parsed,Reason));
    Reject(TEXT("Missing line geometry is rejected"),Fixture(TEXT("no-edges"),3,0));
    Reject(TEXT("Out-of-range edge indices are rejected"),Valid.Replace(TEXT("[0,1]"),TEXT("[0,3]")));
    Reject(TEXT("Fractional edge indices are rejected"),Valid.Replace(TEXT("[0,1]"),TEXT("[0,1.5]")));
    Reject(TEXT("String edge indices are rejected"),Valid.Replace(TEXT("[0,1]"),TEXT("[0,\"1\"]")));
    Reject(TEXT("Self-edges are rejected"),Valid.Replace(TEXT("[0,1]"),TEXT("[0,0]")));
    Reject(TEXT("Reversed duplicate edges are rejected"),Valid.Replace(TEXT("[0,2]"),TEXT("[1,0]")));
    Reject(TEXT("Invalid color ranges are rejected"),Valid.Replace(TEXT("[0.6,0.8,1.0,1.0]"),TEXT("[2,0,0,1]")));
    Reject(TEXT("Nearly invisible alpha is rejected"),Valid.Replace(TEXT("[0.6,0.8,1.0,1.0]"),TEXT("[1,1,1,0.1]")));
    Reject(TEXT("Invalid dates are rejected"),Valid.Replace(TEXT("2026-12-09T12:00:00Z"),TEXT("not-a-dateZ")));
    Reject(TEXT("Non-UTC timestamps are rejected"),Valid.Replace(TEXT("2026-12-09T12:00:00Z"),TEXT("2026-12-09T12:00:00+09:00")));
    Reject(TEXT("Oversized network payloads are rejected"),FString::ChrN(UFCHillConstellations::MaxJsonBytes+1,' '));
    Check(TEXT("A valid submission is persisted and appended once"),Store->ReceiveConstellationJson(Valid,Reason)==EFCConstellationResult::Accepted && Store->GetUserCount()==1 && IFileManager::Get().FileSize(*Store->StorageFile)>0);
    FString OriginalFile; FFileHelper::LoadFileToString(OriginalFile,*Store->StorageFile);
    Check(TEXT("Repeated IDs are idempotent even if a sender changes the payload"),Store->ReceiveConstellationJson(Fixture(TEXT("test-001"),4,3),Reason)==EFCConstellationResult::Duplicate && Store->GetUserCount()==1 && Store->GetConstellations()[1].Points.Num()==3);
    FString AfterDuplicate; FFileHelper::LoadFileToString(AfterDuplicate,*Store->StorageFile);
    Check(TEXT("Deduplication does not rewrite the saved file"),OriginalFile==AfterDuplicate);
    TStrongObjectPtr<UFCHillConstellations> Reloaded(NewObject<UFCHillConstellations>(Owner.Get()));
    Reloaded->StorageFile=Store->StorageFile;
    Check(TEXT("Fresh subsystem reload restores records and keeps one sample"),Reloaded->LoadFromDisk(Reason) && Reloaded->GetUserCount()==1 && Reloaded->GetConstellations()[1].Id==TEXT("test-001") && Reloaded->GetConstellations().Num()==2);
    Check(TEXT("Rejected submissions leave the accepted state unchanged"),Store->ReceiveConstellationJson(TEXT("{}"),Reason)==EFCConstellationResult::Rejected && Store->GetUserCount()==1);

    // A corrupt file is never replaced by an empty or newly submitted data set.
    IFileManager::Get().Delete(*(Reloaded->StorageFile+TEXT(".bak")),false,false,true);
    FFileHelper::SaveStringToFile(TEXT("broken test file"),*Reloaded->StorageFile);
    Reloaded->bStorageWritable=Reloaded->LoadFromDisk(Reason);
    Check(TEXT("Corrupt persistent data preserves current memory and blocks replacement"),!Reloaded->bStorageWritable && Reloaded->GetUserCount()==1 && Reloaded->ReceiveConstellationJson(Fixture(TEXT("after-corruption")),Reason)==EFCConstellationResult::PersistenceFailed);
    FString CorruptFile; FFileHelper::LoadFileToString(CorruptFile,*Reloaded->StorageFile);
    Check(TEXT("Corrupt persistent file remains untouched for recovery"),CorruptFile==TEXT("broken test file"));

    TStrongObjectPtr<UFCHillConstellations> Replacing(NewObject<UFCHillConstellations>(Owner.Get()));
    Replacing->StorageFile=FPaths::Combine(Directory,TEXT("replacement.json"));
    Check(TEXT("Replacement fixture accepts the first record"),Replacing->ReceiveConstellationJson(Valid,Reason)==EFCConstellationResult::Accepted);
    FString BeforeFailure; FFileHelper::LoadFileToString(BeforeFailure,*Replacing->StorageFile);
    // Reproduce the dangerous IFileManager::Move failure point: destination has
    // been deleted, then the replacement fails. Only this isolated store uses it.
    Replacing->bForceReplaceFailureForTests=true;
    Check(TEXT("Failure after deleting destination rejects the new record"),Replacing->ReceiveConstellationJson(Fixture(TEXT("replace-failure")),Reason)==EFCConstellationResult::PersistenceFailed && Replacing->GetUserCount()==1);
    FString AfterFailure; FFileHelper::LoadFileToString(AfterFailure,*Replacing->StorageFile);
    Check(TEXT("Failed replacement restores the previous primary file exactly"),BeforeFailure==AfterFailure);
    Replacing->bForceReplaceFailureForTests=false;
    Check(TEXT("A successful second write retains the prior version backup"),Replacing->ReceiveConstellationJson(Fixture(TEXT("recovery-second")),Reason)==EFCConstellationResult::Accepted && Replacing->GetUserCount()==2);
    IFileManager::Get().Delete(*Replacing->StorageFile,false,false,true);
    TStrongObjectPtr<UFCHillConstellations> Recovered(NewObject<UFCHillConstellations>(Owner.Get()));
    Recovered->StorageFile=Replacing->StorageFile;
    Check(TEXT("Missing primary recovers validated previous-version backup"),Recovered->LoadFromDisk(Reason) && Recovered->GetUserCount()==1 && Recovered->GetConstellations()[1].Id==TEXT("test-001"));
    FString RecoveredText; FFileHelper::LoadFileToString(RecoveredText,*Recovered->StorageFile);
    Check(TEXT("Startup recovery writes a valid primary without removing backup"),RecoveredText==BeforeFailure && IFileManager::Get().FileSize(*(Recovered->StorageFile+TEXT(".bak")))>0);
    FFileHelper::SaveStringToFile(TEXT("damaged primary"),*Recovered->StorageFile);
    Check(TEXT("Corrupt primary also recovers the validated backup"),Recovered->LoadFromDisk(Reason) && Recovered->GetUserCount()==1);
    FFileHelper::LoadFileToString(RecoveredText,*Recovered->StorageFile);
    Check(TEXT("Corrupt primary recovery restores the previous valid content"),RecoveredText==BeforeFailure);

    const FString BlockedParent=FPaths::Combine(Directory,TEXT("not-a-directory"));
    FFileHelper::SaveStringToFile(TEXT("test obstruction"),*BlockedParent);
    Store->StorageFile=FPaths::Combine(BlockedParent,TEXT("records.json"));
    Check(TEXT("Disk write failure does not claim an accepted record"),Store->ReceiveConstellationJson(Fixture(TEXT("disk-failure")),Reason)==EFCConstellationResult::PersistenceFailed && Store->GetUserCount()==1);
    Store->StorageFile=FPaths::Combine(Directory,TEXT("capacity.json"));
    bool Filled=true;
    for (int32 I=1; I<UFCHillConstellations::MaxUserConstellations; ++I)
        Filled &= Store->ReceiveConstellationJson(Fixture(FString::Printf(TEXT("capacity-%02d"),I)),Reason)==EFCConstellationResult::Accepted;
    Check(TEXT("Storage accepts 32 visitor records plus one sample"),Filled && Store->GetUserCount()==32 && Store->GetConstellations().Num()==33);
    Check(TEXT("Full storage rejects new records without evicting existing work"),Store->ReceiveConstellationJson(Fixture(TEXT("overflow")),Reason)==EFCConstellationResult::Rejected && Store->GetConstellations()[1].Id==TEXT("test-001") && Store->GetUserCount()==32);
    Check(TEXT("Duplicate retry remains idempotent when storage is full"),Store->ReceiveConstellationJson(Valid,Reason)==EFCConstellationResult::Duplicate);
    Check(TEXT("Rendering caps visible visitor records independently of storage"),UFCHillConstellations::MaxVisibleUserConstellations==4 && UFCHillConstellations::MaxVisibleUserConstellations<Store->GetUserCount());
    FFileHelper::SaveStringToFile(FString::ChrN(UFCHillConstellations::MaxDiskBytes+1,'x'),*Reloaded->StorageFile);
    Check(TEXT("Oversized disk files are rejected before parsing"),!Reloaded->LoadFromDisk(Reason) && Reloaded->GetUserCount()==1);

    auto Report=MakeShared<FJsonObject>();
    Report->SetBoolField(TEXT("passed"),Failures==0);
    Report->SetNumberField(TEXT("failures"),Failures);
    Report->SetBoolField(TEXT("isolated_from_exhibition_data"),true);
    TArray<TSharedPtr<FJsonValue>> Checks;
    for (const auto& R:Results) Checks.Add(MakeShared<FJsonValueString>(R));
    Report->SetArrayField(TEXT("checks"),Checks);
    FString ReportText; FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&ReportText));
    const FString ReportPath=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("ForestCamp/constellation_selftest.json"));
    if (!FFileHelper::SaveStringToFile(ReportText,*ReportPath))
    { Findings.Add(TEXT("FAIL: Cannot write constellation self-test report")); return false; }
    return Failures==0;
}
