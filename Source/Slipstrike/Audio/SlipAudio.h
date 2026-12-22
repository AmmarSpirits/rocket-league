// Plays one-shots and owns the looping sounds. Volumes follow the player's settings live.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SlipTypes.h"
#include "SlipAudio.generated.h"

class UAudioComponent;
class USoundBase;
class USoundAttenuation;

UCLASS()
class SLIPSTRIKE_API ASlipAudio : public AActor
{
	GENERATED_BODY()

public:
	ASlipAudio();
	virtual void BeginPlay() override;
	void Play(const FString& Name, const FVector& At, float Volume = 1.f, float Pitch = 1.f);
	void PlayFlat(const FString& Name, float Volume = 1.f, float Pitch = 1.f);

	// Called every frame for each car that is on the pitch.
	void CarLoops(int32 Index, const FVector& At, const slip::CarState& State, const slip::CarInput& Input, bool bPlayer, bool bAudible);
	void Ambience(float CrowdLevel, bool bMusic, bool bWorldAudible, float DeltaTime);
	void SilenceCars();
	float World = 1.f; // loudness of everything that happens on the pitch; low while a match only plays behind the menu

private:
	struct FCarLoop { TObjectPtr<UAudioComponent> Engine, Boost, Skid; float Rev = 0.6f; bool bWasBoosting = false; };
	USoundBase* Find(const FString& Name);
	UAudioComponent* Loop(const FString& Name, bool bSpatial);

	UPROPERTY() TMap<FString, TObjectPtr<USoundBase>> Sounds;
	UPROPERTY() TObjectPtr<USoundAttenuation> Falloff;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Owned;
	TArray<FCarLoop> Cars;
	UAudioComponent* Crowd = nullptr;
	UAudioComponent* Music = nullptr;
	UAudioComponent* Wind = nullptr;
	float MusicLevel = 0.f, CrowdLevelNow = 0.f;
};
