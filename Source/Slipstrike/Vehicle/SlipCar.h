// What a car looks like. All movement comes from the simulation core.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SlipTypes.h"
#include "SlipCar.generated.h"

class UStaticMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UMaterialInstanceDynamic;

UCLASS()
class SLIPSTRIKE_API ASlipCar : public AActor
{
	GENERATED_BODY()

public:
	ASlipCar();
	virtual void BeginPlay() override;
	void SetLook(const FSlipLook& NewLook, int32 NewTeam);
	void Pose(const FVector& Where, const FQuat& Facing, const slip::CarState& State, const slip::CarInput& Input, const slip::CarTuning& Tuning, float DeltaTime);
	void Effects(float Boost, float Smoke, float Trail, const FVector& Velocity); // each 0..1
	TArray<FVector> Nozzles() const; // world positions of the rocket exits
	enum EStream { Jet = 0, Tyre = 2, Line = 4, StreamCount = 6 }; // two of each
	int32 Particles(EStream First) const;

	// Look, adjustable in the BP_Car Blueprint.
	UPROPERTY(EditAnywhere, Category = "Look") float FlameLight = 34.f;
	UPROPERTY(EditAnywhere, Category = "Look") float BodyLean = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") float TailGlow = 7.f;
	UPROPERTY(EditAnywhere, Category = "Look") float BrakeGlow = 26.f;
	// Replace these to restyle the effects; empty means the ones from /Game/Effects.
	UPROPERTY(EditAnywhere, Category = "Look") TObjectPtr<UNiagaraSystem> BoostEffect;
	UPROPERTY(EditAnywhere, Category = "Look") TObjectPtr<UNiagaraSystem> SmokeEffect;
	UPROPERTY(EditAnywhere, Category = "Look") TObjectPtr<UNiagaraSystem> TrailEffect;

	FSlipLook Look;
	int32 Team = 0;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY() TArray<TObjectPtr<UNiagaraComponent>> Streams;
	UPROPERTY() TObjectPtr<UPointLightComponent> Flame;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Tail;
	float Spin[4] = {0, 0, 0, 0}, Drop[4] = {30, 30, 30, 30};
	float Steer = 0.f, LeanPitch = 0.f, LeanRoll = 0.f, LastForward = 0.f, FlameLevel = 0.f;
};
