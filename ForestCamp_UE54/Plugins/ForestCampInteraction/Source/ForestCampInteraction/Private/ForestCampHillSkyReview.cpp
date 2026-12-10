#include "ForestCampInteraction.h"
#include "ForestCampConstellations.h"
#include "ForestCampNight.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include <initializer_list>

namespace ForestCampHillSkyReview
{
struct FRun
{
    double Started=0, SkyStarted=-1;
    int32 Stage=0, NextShot=0, PendingShot=INDEX_NONE, ProcessedShot=INDEX_NONE;
    bool bFinished=false, bProfile=false, bKeepWorld=false;
    bool bSettingsSaved=false, bOriginalSuppressWorld=true, bSawCapturing=false;
    int32 MaximumCaptureFrame=0;
    FString CsvPath, PendingShotPath;
    FDateTime ShotRequestedUtc;
    FDelegateHandle ShotHandle;
    TArray<TSharedPtr<FJsonValue>> Shots;
};
TMap<TWeakObjectPtr<AForestCampInteractionDirector>,FRun> Runs;

TArray<TSharedPtr<FJsonValue>> Numbers(std::initializer_list<double> Values)
{
    TArray<TSharedPtr<FJsonValue>> Result;
    for(double Value:Values)Result.Add(MakeShared<FJsonValueNumber>(Value));
    return Result;
}
}

// A separate opt-in harness: it never changes the exhibition clock, saves a
// game asset, injects a constellation, or participates in the normal tests.
void AForestCampInteractionDirector::TickHillSkyReview(float Dt)
{
    static const bool bReview=FParse::Param(FCommandLine::Get(),TEXT("ForestCampHillSkyReview"));
    static const bool bProfile=FParse::Param(FCommandLine::Get(),TEXT("ForestCampHillSkyProfile"));
    if((!bReview&&!bProfile)||!GetWorld()||!GetWorld()->IsGameWorld()||
       UGameplayStatics::GetCurrentLevelName(this,true)!=TEXT("L_Hill"))return;
    using namespace ForestCampHillSkyReview;
    for(auto It=Runs.CreateIterator();It;++It)if(!It.Key().IsValid()){
        if(It.Value().ShotHandle.IsValid())FScreenshotRequest::OnScreenshotRequestProcessed().Remove(It.Value().ShotHandle);
        It.RemoveCurrent();
    }
    FRun& R=Runs.FindOrAdd(this);
    if(R.bFinished)return;
    const double Now=FPlatformTime::Seconds();
    if(R.Started==0){
        R.Started=Now;R.bProfile=bProfile;
        R.bKeepWorld=FParse::Param(FCommandLine::Get(),TEXT("ForestCampHillSkyKeepWorld"));
    }
    UFCExhibitionClock* Clock=GetGameInstance()?GetGameInstance()->GetSubsystem<UFCExhibitionClock>():nullptr;
    UGameViewportClient* Viewport=GetWorld()->GetGameViewport();
    const FString OutputDir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ForestCamp"));
    auto Finish=[&](bool bSuccess,const FString& Reason){
        R.bFinished=true;
        if(R.ShotHandle.IsValid())FScreenshotRequest::OnScreenshotRequestProcessed().Remove(R.ShotHandle);
        const bool bSuppressedDuringSky=Viewport&&Viewport->bDisableWorldRendering;
        // Normal engine shutdown performs EndPlay. Restore viewport ownership
        // first, so a delayed graceful exit cannot leave a blank world viewport.
        if(bHillInitialized&&PC)SetHillView(EFCHillView::Deck,true);
        CleanupHillExperience();
        if(R.bSettingsSaved)bHillSuppressWorldRendering=R.bOriginalSuppressWorld;
        TSharedRef<FJsonObject> Report=MakeShared<FJsonObject>();
        Report->SetBoolField(TEXT("passed"),bSuccess);
        Report->SetStringField(TEXT("reason"),Reason);
        Report->SetStringField(TEXT("mode"),R.bProfile?TEXT("profile"):TEXT("review"));
        Report->SetStringField(TEXT("map"),TEXT("L_Hill"));
        Report->SetBoolField(TEXT("keep_world"),R.bKeepWorld);
        Report->SetBoolField(TEXT("world_rendering_disabled_during_sky"),bSuppressedDuringSky);
        Report->SetBoolField(TEXT("world_rendering_disabled_after_cleanup"),Viewport&&Viewport->bDisableWorldRendering);
        Report->SetBoolField(TEXT("clock_modified_by_harness"),false);
        Report->SetNumberField(TEXT("wall_seconds"),Now-R.Started);
        Report->SetNumberField(TEXT("sky_seconds"),R.SkyStarted>=0?Now-R.SkyStarted:0);
        Report->SetArrayField(TEXT("screenshots"),R.Shots);
        if(Clock){
            Report->SetNumberField(TEXT("final_clock_hour"),Clock->GetVirtualHour());
            Report->SetNumberField(TEXT("clock_duration_seconds"),Clock->ExhibitionDurationSeconds);
            Report->SetBoolField(TEXT("clock_preview_mode"),Clock->bPreviewMode);
        }
        if(R.bProfile){
            Report->SetStringField(TEXT("csv_file"),R.CsvPath);
            Report->SetNumberField(TEXT("requested_capture_frames"),300);
            Report->SetNumberField(TEXT("maximum_observed_capture_frame"),R.MaximumCaptureFrame);
        }
        FString Json;
        const FString ReportPath=OutputDir/(R.bProfile?TEXT("hill_sky_profile.json"):TEXT("hill_sky_review.json"));
        IFileManager::Get().MakeDirectory(*OutputDir,true);
        const bool bSaved=FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json))&&FFileHelper::SaveStringToFile(Json,*ReportPath);
        UE_LOG(LogTemp,Display,TEXT("FC_HILL_SKY_COMPLETE passed=%d reportSaved=%d reason=%s report=%s"),bSuccess,bSaved,*Reason,*ReportPath);
        FPlatformMisc::RequestExitWithStatus(false,bSuccess&&bSaved?0:1,TEXT("ForestCamp.HillSkyReview"));
    };
    if(bReview&&bProfile){Finish(false,TEXT("Choose review or profile, not both."));return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))){Finish(false,TEXT("Rendered review/profile requires a rendering RHI."));return;}
    if(Now-R.Started>60){Finish(false,TEXT("60-second initialization/capture safety deadline exceeded."));return;}
    if(!bHillInitialized||!bReady||!PC||!Player||!PC->PlayerCameraManager||!Viewport||!Clock||!Clock->bStarted)return;

    if(R.Stage==0){
        R.bOriginalSuppressWorld=bHillSuppressWorldRendering;R.bSettingsSaved=true;
        if(R.bKeepWorld)bHillSuppressWorldRendering=false; // Runtime comparison only.
        SetHillView(EFCHillView::Deck,true);R.Stage=1;
        UE_LOG(LogTemp,Display,TEXT("FC_HILL_SKY_START mode=%s keepWorld=%d clockHour=%.6f"),R.bProfile?TEXT("profile"):TEXT("review"),R.bKeepWorld,Clock->GetVirtualHour());
        return;
    }
    if(R.Stage==1){
        if(HillView!=EFCHillView::Deck||PC->GetViewTarget()!=HillDeckViewActor.Get())return;
        SetHillView(EFCHillView::Sky,true);R.SkyStarted=Now;R.Stage=2;
        return;
    }
    if(HillView!=EFCHillView::Sky||bHillTransitioning||PC->GetViewTarget()!=HillSkyViewActor.Get()){
        Finish(false,TEXT("Sky view changed during the automated capture."));return;
    }
    const double SkyAge=Now-R.SkyStarted;
    if(SkyAge<3)return;
    if(R.bProfile){
#if CSV_PROFILER
        FCsvProfiler* Profiler=FCsvProfiler::Get();
        if(!Profiler){Finish(false,TEXT("CSV profiler unavailable."));return;}
        if(R.Stage==2){
            if(Profiler->IsCapturing()||Profiler->IsWritingFile()||Profiler->IsEndCapturePending()){
                Finish(false,TEXT("An external CSV capture is active; refusing to replace it."));return;
            }
            // No renderer/cap/quality cvars are changed: both comparison runs use
            // the caller's identical command-line configuration.
            IConsoleVariable* Compression=IConsoleManager::Get().FindConsoleVariable(TEXT("csv.CompressionMode"));
            if(Compression&&Compression->GetInt()==1){Finish(false,TEXT("Use -csvCompression=0 for the readable completed-CSV audit."));return;}
            const FString Name=FString::Printf(TEXT("SkyProfile_%s_%s.csv"),R.bKeepWorld?TEXT("KeepWorld"):TEXT("Suppressed"),*FGuid::NewGuid().ToString(EGuidFormats::Digits));
            const FString Folder=OutputDir/TEXT("Profiling");
            IFileManager::Get().MakeDirectory(*Folder,true);R.CsvPath=Folder/Name;
            Profiler->BeginCapture(300,Folder,Name,ECsvProfilerFlags::None);R.Stage=3;
            UE_LOG(LogTemp,Display,TEXT("FC_HILL_SKY_PROFILE_BEGIN frames=300 skyAge=%.3f csv=%s"),SkyAge,*R.CsvPath);
            return;
        }
        if(Profiler->IsCapturing()){
            R.bSawCapturing=true;
            R.MaximumCaptureFrame=FMath::Max(R.MaximumCaptureFrame,Profiler->GetCaptureFrameNumber());
            return;
        }
        if(!R.bSawCapturing||Profiler->IsWritingFile()||Profiler->IsEndCapturePending())return;
        FString Csv;
        if(!FFileHelper::LoadFileToString(Csv,*R.CsvPath))return;
        if(!Csv.Contains(TEXT("[endtimestamp]"),ESearchCase::IgnoreCase)||!Csv.Contains(TEXT("[HasHeaderRowAtEnd],1")))return;
        if(R.MaximumCaptureFrame<299){Finish(false,TEXT("CSV capture ended before the requested 300 frames."));return;}
        Finish(true,TEXT("300-frame Sky capture finalized; analyze the CSV for rendered metrics."));
#else
        Finish(false,TEXT("CSV profiling is disabled in this build."));
#endif
        return;
    }

    if(R.PendingShot!=INDEX_NONE&&R.ProcessedShot==R.PendingShot){
        const bool bSaved=IFileManager::Get().FileSize(*R.PendingShotPath)>8&&
            IFileManager::Get().GetTimeStamp(*R.PendingShotPath)+FTimespan::FromSeconds(2)>=R.ShotRequestedUtc;
        R.Shots.Last()->AsObject()->SetBoolField(TEXT("processed_and_saved"),bSaved);
        if(!bSaved){Finish(false,TEXT("Screenshot processing completed without a fresh image file."));return;}
        R.PendingShot=INDEX_NONE;
    }
    const double CaptureTimes[]={3.,9.,15.,21.};
    if(R.NextShot<UE_ARRAY_COUNT(CaptureTimes)&&R.PendingShot==INDEX_NONE&&SkyAge>=CaptureTimes[R.NextShot]){
        if(FScreenshotRequest::IsScreenshotRequested())return;
        int32 W=0,H=0;PC->GetViewportSize(W,H);
        if(W<1||H<1){Finish(false,TEXT("Screenshot viewport has no drawable area."));return;}
        const double Hour=Clock->GetVirtualHour();
        const FVector2D Pole=ProjectHillSkyPoint(HillPolarisScreenPosition,FVector2D(W,H),HillPolarisScreenPosition,Hour);
        TSharedRef<FJsonObject> Shot=MakeShared<FJsonObject>();
        R.PendingShot=R.NextShot;R.ProcessedShot=INDEX_NONE;
        R.PendingShotPath=OutputDir/FString::Printf(TEXT("SkyReview_%d.png"),R.NextShot);
        R.ShotRequestedUtc=FDateTime::UtcNow();
        Shot->SetStringField(TEXT("file"),R.PendingShotPath);
        Shot->SetNumberField(TEXT("scheduled_sky_seconds"),CaptureTimes[R.NextShot]);
        Shot->SetNumberField(TEXT("request_sky_seconds"),SkyAge);
        Shot->SetNumberField(TEXT("clock_hour_at_request"),Hour);
        Shot->SetNumberField(TEXT("clock_elapsed_seconds"),Clock->GetElapsedSeconds());
        Shot->SetNumberField(TEXT("sky_rotation_degrees"),FMath::RadiansToDegrees(GetHillSkyRotationRadians(Hour)));
        Shot->SetArrayField(TEXT("viewport_pixels"),Numbers({double(W),double(H)}));
        Shot->SetArrayField(TEXT("polaris_normalized"),Numbers({HillPolarisScreenPosition.X,HillPolarisScreenPosition.Y}));
        Shot->SetArrayField(TEXT("polaris_pixels"),Numbers({Pole.X,Pole.Y}));
        Shot->SetArrayField(TEXT("return_rect_normalized"),Numbers({HillReturnScreenRect.X,HillReturnScreenRect.Y,HillReturnScreenRect.Z,HillReturnScreenRect.W}));
        Shot->SetArrayField(TEXT("return_rect_pixels"),Numbers({HillReturnScreenRect.X*W,HillReturnScreenRect.Y*H,HillReturnScreenRect.Z*W,HillReturnScreenRect.W*H}));
        Shot->SetBoolField(TEXT("world_rendering_disabled"),Viewport->bDisableWorldRendering);
        R.Shots.Add(MakeShared<FJsonValueObject>(Shot));
        if(!R.ShotHandle.IsValid()){
            const TWeakObjectPtr<AForestCampInteractionDirector> WeakOwner(this);
            R.ShotHandle=FScreenshotRequest::OnScreenshotRequestProcessed().AddLambda([WeakOwner](){
                if(FRun* Run=Runs.Find(WeakOwner))if(!Run->bFinished)Run->ProcessedShot=Run->PendingShot;
            });
        }
        IFileManager::Get().MakeDirectory(*OutputDir,true);
        FScreenshotRequest::RequestScreenshot(R.PendingShotPath,true,false);
        UE_LOG(LogTemp,Display,TEXT("FC_HILL_SKY_SCREENSHOT index=%d skyAge=%.3f clockHour=%.6f file=%s"),R.NextShot,SkyAge,Hour,*R.PendingShotPath);
        ++R.NextShot;
    }
    if(SkyAge>=24&&R.NextShot==UE_ARRAY_COUNT(CaptureTimes)&&R.PendingShot==INDEX_NONE)
        Finish(true,TEXT("Four Sky screenshots processed; viewport restored for graceful engine shutdown."));
}
