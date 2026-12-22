#include "Audio/SlipAudio.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/SlipUserSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

ASlipAudio::ASlipAudio() { SetRootComponent(CreateDefaultSubobject<USceneComponent>("Root")); }

static constexpr float Headroom = .75f; // everything at once on full volume (a goal) stays below clipping
static float Fx() { const USlipUserSettings* S = USlipUserSettings::Get(); return Headroom * S->MasterVolume * S->EffectsVolume; }

void ASlipAudio::BeginPlay()
{
	Super::BeginPlay();
	Falloff = NewObject<USoundAttenuation>(this);
	Falloff->Attenuation.bAttenuate = Falloff->Attenuation.bSpatialize = true;
	Falloff->Attenuation.AttenuationShapeExtents = FVector(700, 0, 0);
	Falloff->Attenuation.FalloffDistance = 7500.f;
	Crowd = Loop(TEXT("crowd_loop"), false);
	Music = Loop(TEXT("music_menu"), false);
	Wind = Loop(TEXT("wind_loop"), false);
}

USoundBase* ASlipAudio::Find(const FString& Name)
{
	if (const TObjectPtr<USoundBase>* S = Sounds.Find(Name)) return *S;
	return Sounds.Add(Name, SlipUE::Asset<USoundBase>(TEXT("/Game/Audio/") + Name));
}

UAudioComponent* ASlipAudio::Loop(const FString& Name, bool bSpatial)
{
	UAudioComponent* C = NewObject<UAudioComponent>(this);
	C->bAutoDestroy = false;
	C->bAllowSpatialization = bSpatial;
	if (bSpatial) C->AttenuationSettings = Falloff;
	C->SetupAttachment(GetRootComponent());
	C->SetUsingAbsoluteLocation(true);
	C->RegisterComponent();
	C->SetSound(Find(Name));
	C->SetVolumeMultiplier(0.f);
	C->Play();
	Owned.Add(C);
	return C;
}

void ASlipAudio::Play(const FString& Name, const FVector& At, float Volume, float Pitch)
{
	if (USoundBase* S = Find(Name)) UGameplayStatics::PlaySoundAtLocation(this, S, At, FRotator::ZeroRotator, Volume * World * Fx(), Pitch, 0.f, Falloff);
}
void ASlipAudio::PlayFlat(const FString& Name, float Volume, float Pitch)
{
	if (USoundBase* S = Find(Name)) UGameplayStatics::PlaySound2D(this, S, Volume * Fx(), Pitch);
}

void ASlipAudio::CarLoops(int32 Index, const FVector& At, const slip::CarState& S, const slip::CarInput& In, bool bPlayer, bool bAudible)
{
	while (Cars.Num() <= Index)
	{
		FCarLoop L;
		L.Engine = Loop(TEXT("engine_loop"), true); L.Boost = Loop(TEXT("boost_loop"), true); L.Skid = Loop(TEXT("skid_loop"), true);
		Cars.Add(L);
	}
	FCarLoop& L = Cars[Index];
	const float Speed = FMath::Clamp(float(slip::Length(S.vel)) / 2350.f, 0.f, 1.f), Dt = GetWorld()->GetDeltaSeconds();
	const float Load = S.boosting ? 1.f : FMath::Abs(float(In.throttle)), K = bAudible ? Fx() * (bPlayer ? 1.f : .6f) : 0.f;
	// Pitch rises quickly on throttle and falls slower off it, which reads as accelerating and decelerating.
	const float Want = .55f + Speed * 1.25f + Load * (S.Grounded() ? .22f : .5f);
	L.Rev = FMath::FInterpTo(L.Rev, Want, Dt, Want > L.Rev ? 7.f : 3.2f);
	for (UAudioComponent* C : {L.Engine.Get(), L.Boost.Get(), L.Skid.Get()}) C->SetWorldLocation(At);
	L.Engine->SetPitchMultiplier(L.Rev);
	L.Engine->SetVolumeMultiplier(K * (.16f + .22f * Load + .14f * Speed));
	L.Boost->SetVolumeMultiplier(S.boosting ? K * .55f : 0.f);
	L.Boost->SetPitchMultiplier(.92f + .2f * Speed);
	L.Skid->SetVolumeMultiplier(S.sliding && S.Grounded() ? K * .45f * FMath::Clamp(Speed * 2.f, 0.f, 1.f) : 0.f);
	if (S.boosting && !L.bWasBoosting && bAudible) Play(TEXT("boost_start"), At, bPlayer ? .5f : .3f);
	L.bWasBoosting = S.boosting;
	if (bPlayer) Wind->SetVolumeMultiplier(K * FMath::Square(FMath::Clamp((Speed - .7f) / .3f, 0.f, 1.f)) * .9f);
}

void ASlipAudio::SilenceCars()
{
	for (FCarLoop& L : Cars) for (UAudioComponent* C : {L.Engine.Get(), L.Boost.Get(), L.Skid.Get()}) C->SetVolumeMultiplier(0.f);
	Wind->SetVolumeMultiplier(0.f);
}

void ASlipAudio::Ambience(float Level, bool bMusic, bool bWorldAudible, float Dt)
{
	const USlipUserSettings* S = USlipUserSettings::Get();
	CrowdLevelNow = FMath::FInterpTo(CrowdLevelNow, bWorldAudible ? Level : Level * .25f, Dt, 1.8f);
	MusicLevel = FMath::FInterpTo(MusicLevel, bMusic ? 1.f : 0.f, Dt, 1.5f);
	Crowd->SetVolumeMultiplier(Headroom * S->MasterVolume * S->CrowdVolume * (.25f + CrowdLevelNow));
	Music->SetVolumeMultiplier(Headroom * S->MasterVolume * S->MusicVolume * MusicLevel);
}
