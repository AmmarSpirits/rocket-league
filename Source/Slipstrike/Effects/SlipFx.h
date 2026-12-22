// Niagara effects from /Game/Effects, which Tools/unreal/effects.py builds. One-shot bursts are spawned by
// ASlipFx; flames, tyre smoke and trails are streams that belong to the car and the ball.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SlipTypes.h"
#include "SlipFx.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

namespace SlipStream
{
// Starts a stream that emits nothing until it is fed. Uses the given system, or the one called Fallback in /Game/Effects.
void Begin(UNiagaraComponent* Stream, UNiagaraSystem* System, const TCHAR* Fallback);
// Strength 0..1 sets how much it emits, Way where it goes, Carry the velocity of whatever emits it.
void Feed(UNiagaraComponent* Stream, float Strength, const FVector& Way, const FVector& Carry, const FLinearColor& Tint, const FLinearColor& Hot);
int32 Particles(const UNiagaraComponent* Stream);
}

UCLASS()
class SLIPSTRIKE_API ASlipFx : public AActor
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	UNiagaraComponent* Burst(const FString& Name, const FVector& At, const FVector& Way, float Strength, const FLinearColor& Tint);
	void Clear();

	void Sparks(const FVector& At, const FVector& Normal, float Strength, const FLinearColor& Colour) { Burst(TEXT("NS_Sparks"), At, Normal, Strength, Colour); }
	void BallHit(const FVector& At, const FVector& Direction, float Strength, const FLinearColor& Colour) { Burst(TEXT("NS_BallHit"), At, Direction, Strength, Colour); }
	void Dust(const FVector& At, const FVector& Up, float Strength) { Burst(TEXT("NS_Dust"), At, Up, Strength, FLinearColor::White); }
	void Pickup(const FVector& At, bool bBig) { Burst(TEXT("NS_Pickup"), At, FVector::UpVector, bBig ? 1.f : 0.f, FLinearColor(1.f, .62f, .12f)); }
	void Goal(const FVector& At, const FLinearColor& Colour) { Burst(TEXT("NS_Goal"), At, FVector(At.X > 0 ? -1 : 1, 0, 0), 1.f, Colour); }

	static const TArray<FString>& BurstNames();
	// What stops a system from running, or nothing. The content script compiles through this, because systems
	// edited by script are otherwise saved with their old code.
	UFUNCTION(BlueprintCallable, Category = "Slipstrike") static FString Problems(UNiagaraSystem* System, bool bCompile);
	bool bOff = false; // while the simulation is played ahead without drawing

private:
	UPROPERTY() TMap<FString, TObjectPtr<UNiagaraSystem>> Systems;
	UPROPERTY() TArray<TObjectPtr<UNiagaraComponent>> Live;
};
