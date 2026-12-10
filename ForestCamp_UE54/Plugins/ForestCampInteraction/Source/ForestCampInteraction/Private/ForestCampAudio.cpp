#include "ForestCampInteraction.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

// Verbose by default; enable with -LogCmds="LogForestCampAudio Verbose" to trace cues.
DEFINE_LOG_CATEGORY_STATIC(LogForestCampAudio,Log,All);

namespace
{
// Imported by the ForestCamp sound import step into /Game/ForestCamp/Audio/<Name>.
USoundBase* FindForestCampSound(const TCHAR* Name)
{
    // FObjectFinder resolves immediately, while the path string is still alive.
    const FString Path=FString::Printf(TEXT("/Game/ForestCamp/Audio/%s.%s"),Name,Name);
    ConstructorHelpers::FObjectFinder<USoundBase> Finder(*Path);
    return Finder.Object;
}

FFCSoundCue MakeCue(std::initializer_list<const TCHAR*> Names,float Volume,float PitchJitter=0)
{
    FFCSoundCue Cue;Cue.Volume=Volume;Cue.PitchJitter=PitchJitter;
    for(const TCHAR* Name:Names)if(USoundBase* Sound=FindForestCampSound(Name))Cue.Sounds.Add(Sound);
    return Cue;
}
}

void AForestCampInteractionDirector::SetDefaultAudioAssets()
{
    ForestAmbience=FindForestCampSound(TEXT("A1_forest_wind"));
    InsectAmbience=FindForestCampSound(TEXT("A2_crickets"));
    LakeAmbience=FindForestCampSound(TEXT("A4_lake_shore"));
    CampfireLoop=FindForestCampSound(TEXT("A5_campfire_loop"));
    HillWindAmbience=FindForestCampSound(TEXT("A6_hill_wind"));
    // SkyAmbience (A7) stays empty until its own recording is ready.

    SelectConfirmSound=MakeCue({TEXT("C3_select_confirm")},.55f);
    TravelSound=MakeCue({TEXT("T1_level_travel")},.6f);
    SitSound=MakeCue({TEXT("B1_chair_sit")},.8f);
    StandSound=MakeCue({TEXT("B2_chair_stand")},.6f);
    FirewoodPickSound=MakeCue({TEXT("B3_wood_pick_01"),TEXT("B3_wood_pick_02"),TEXT("B3_wood_pick_03")},.7f,.04f);
    PowderPickSound=MakeCue({TEXT("B4_powder_pick_01"),TEXT("B4_powder_pick_02")},.7f,.04f);
    FirewoodDropSound=MakeCue({TEXT("B5_wood_drop_fire_01"),TEXT("B5_wood_drop_fire_02"),TEXT("B5_wood_drop_fire_03")},.85f,.04f);
    FireWhooshSound=MakeCue({TEXT("B6_fire_whoosh")},.6f,.03f);
    TealPowderSound=MakeCue({TEXT("B7_powder_teal")},.8f);
    RosePowderSound=MakeCue({TEXT("B7_powder_rose")},.8f);
    VioletPowderSound=MakeCue({TEXT("B7_powder_violet")},.8f);
    CastSound=MakeCue({TEXT("L1_cast")},.7f,.03f);
    BiteSound=MakeCue({TEXT("L4_bite")},1.f);
    CatchSound=MakeCue({TEXT("L5_catch_splash")},.85f);
    ReleaseSound=MakeCue({TEXT("L7_release")},.75f);
    FishEscapeSound=MakeCue({TEXT("L11_fish_escape")},.55f);
    CoolerOpenSound=MakeCue({TEXT("L8_cooler_open")},.7f);
    FishStoreSound=MakeCue({TEXT("L9_fish_store")},.8f);
    CoolerCloseSound=MakeCue({TEXT("L10_cooler_close")},.7f);
    DeckUpSound=MakeCue({TEXT("H1_deck_up")},.65f);
    StairsDownSound=MakeCue({TEXT("H2_stairs_down")},.65f);
    TelescopeSound=MakeCue({TEXT("H3_telescope")},.75f);
    SkyOpenSound=MakeCue({TEXT("H4_sky_open")},.7f);
    TelescopeBackSound=MakeCue({TEXT("H5_telescope_back")},.7f);
    ConstellationArriveSound=MakeCue({TEXT("H7_constellation_arrive")},.85f);
}

void AForestCampInteractionDirector::PlayCue(const FFCSoundCue& Cue,bool bPersistAcrossLevels)
{
    UWorld* World=GetWorld();
    if(!World||!World->IsGameWorld()||Cue.Sounds.IsEmpty())return;
    TArray<USoundBase*,TInlineAllocator<4>> Valid;
    for(USoundBase* Sound:Cue.Sounds)if(Sound)Valid.Add(Sound);
    if(Valid.IsEmpty())return;
    USoundBase* Sound=Valid[FMath::RandRange(0,Valid.Num()-1)];
    const float Volume=FMath::Max(0.f,Cue.Volume*EffectsVolume);
    const float Jitter=FMath::Clamp(Cue.PitchJitter,0.f,.2f);
    const float Pitch=1+(Jitter>0?FMath::FRandRange(-Jitter,Jitter):0.f);
    if(Volume<=0)return;
    UE_LOG(LogForestCampAudio,Verbose,TEXT("FC_AUDIO_CUE %s vol=%.2f pitch=%.2f persist=%d"),*Sound->GetName(),Volume,Pitch,bPersistAcrossLevels?1:0);
    if(bPersistAcrossLevels)UGameplayStatics::SpawnSound2D(this,Sound,Volume,Pitch,0,nullptr,true,true);
    else UGameplayStatics::PlaySound2D(this,Sound,Volume,Pitch);
}

void AForestCampInteractionDirector::PlayCueDelayed(const FFCSoundCue& Cue,float DelaySeconds)
{
    if(DelaySeconds<=0||!GetWorld()){PlayCue(Cue);return;}
    // Cues are members of this actor, so the weak lambda never outlives the referenced cue.
    FTimerHandle Handle;
    GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(this,[this,&Cue](){PlayCue(Cue);}),DelaySeconds,false);
}

UAudioComponent* AForestCampInteractionDirector::StartAmbience(USoundBase* Sound,float Volume,float InitialLevel,bool bSpatial,const FVector& Location)
{
    if(!Sound||!GetWorld()||!GetWorld()->IsGameWorld())return nullptr;
    UAudioComponent* Audio=NewObject<UAudioComponent>(this);
    Audio->SetupAttachment(RootComponent);
    Audio->bAutoActivate=false;Audio->bAutoDestroy=false;
    Audio->bAllowSpatialization=bSpatial;
    if(bSpatial){
        Audio->bOverrideAttenuation=true;
        Audio->AttenuationOverrides.bAttenuate=true;
        Audio->AttenuationOverrides.bSpatialize=true;
        Audio->AttenuationOverrides.AttenuationShape=EAttenuationShape::Sphere;
        Audio->AttenuationOverrides.AttenuationShapeExtents=FVector(FMath::Max(0.f,CampfireInnerRadius),0,0);
        Audio->AttenuationOverrides.FalloffDistance=FMath::Max(1.f,CampfireFalloffDistance);
    }
    Audio->RegisterComponent();
    Audio->SetWorldLocation(Location);
    Audio->SetSound(Sound);
    Audio->SetVolumeMultiplier(FMath::Max(0.f,Volume*AmbienceVolume));
    // Start each loop at a random point so the same seam is not heard on every visit.
    // GetDuration() reports looping waves as indefinite; the stored Duration is the real length.
    const float Duration=Sound->Duration;
    const float StartTime=Duration>10&&Duration<INDEFINITELY_LOOPING_DURATION?FMath::FRandRange(0.f,Duration*.8f):0.f;
    Audio->FadeIn(FMath::Max(0.f,AmbienceFadeSeconds),FMath::Clamp(InitialLevel,0.f,1.f),StartTime);
    UE_LOG(LogForestCampAudio,Verbose,TEXT("FC_AUDIO_AMBIENCE %s spatial=%d start=%.1f"),*Sound->GetName(),bSpatial?1:0,StartTime);
    return Audio;
}

void AForestCampInteractionDirector::InitializeAudio()
{
    const bool bLake=bEnableLakeFishing&&!bBaseCamp;
    const bool bHill=bEnableHillExperience&&!bBaseCamp;
    if(!bHill)ForestAudio=StartAmbience(ForestAmbience,ForestAmbienceVolume,1);
    InsectAudio=StartAmbience(InsectAmbience,InsectAmbienceVolume,1);
    if(bLake)SceneAudio=StartAmbience(LakeAmbience,LakeAmbienceVolume,1);
    if(bHill){
        SceneAudio=StartAmbience(HillWindAmbience,HillWindVolume,1);
        SkyAudio=StartAmbience(SkyAmbience,SkyAmbienceVolume,0);
    }
    if(bBaseCamp){
        FireAudioLevel=MaximumFuel>0?FMath::Clamp((float)Fuel/MaximumFuel,0.f,1.f):0.f;
        FireAudio=StartAmbience(CampfireLoop,1,1,true,FirePosition+FVector(0,0,40));
        if(FireAudio)FireAudio->SetVolumeMultiplier(FMath::Lerp(CampfireMinVolume,CampfireMaxVolume,FireAudioLevel)*AmbienceVolume);
    }
}

void AForestCampInteractionDirector::UpdateAudio()
{
    if(FireAudio){
        const float Level=MaximumFuel>0?FMath::Clamp((float)Fuel/MaximumFuel,0.f,1.f):0.f;
        if(!FMath::IsNearlyEqual(Level,FireAudioLevel)){
            FireAudioLevel=Level;
            // The fade level is capped at 1, so the fuel range is applied through the volume multiplier.
            FireAudio->SetVolumeMultiplier(FMath::Lerp(CampfireMinVolume,CampfireMaxVolume,Level)*AmbienceVolume);
        }
    }
    if(bEnableHillExperience&&!bBaseCamp){
        const bool bSky=bHillInitialized&&HillView==EFCHillView::Sky;
        // The sky view is quieter: the hill wind recedes while the sky ambience rises.
        const float SceneTarget=bSky?(SkyAudio?.35f:.55f):1.f;
        const float SkyTarget=bSky?1.f:0.f;
        if(SceneAudio&&!FMath::IsNearlyEqual(SceneTarget,SceneAudioLevel)){SceneAudioLevel=SceneTarget;SceneAudio->AdjustVolume(1.5f,SceneTarget);}
        if(SkyAudio&&!FMath::IsNearlyEqual(SkyTarget,SkyAudioLevel)){SkyAudioLevel=SkyTarget;SkyAudio->AdjustVolume(1.5f,SkyTarget);}
    }
}
