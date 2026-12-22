#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SlipTypes.h"
#include "SlipBall.generated.h"

class UStaticMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UMaterialInstanceDynamic;

UCLASS()
class SLIPSTRIKE_API ASlipBall : public AActor
{
	GENERATED_BODY()

public:
	ASlipBall();
	virtual void BeginPlay() override;
	// Seams take the colour of the last team to touch the ball and flare on hard hits.
	void Pose(const FVector& Where, const slip::BallState& State, bool bVisible, float DeltaTime);
	void Touched(int32 Team, float Speed);
	void Neutral();

	// Look, adjustable in the BP_Ball Blueprint.
	UPROPERTY(EditAnywhere, Category = "Look") float SeamGlow = 5.f;
	UPROPERTY(EditAnywhere, Category = "Look") float HitGlow = 30.f;
	UPROPERTY(EditAnywhere, Category = "Look") float CastLight = 45.f;
	UPROPERTY(EditAnywhere, Category = "Look") TObjectPtr<UNiagaraSystem> TrailEffect; // empty means NS_BallTrail
	int32 Particles() const;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	UPROPERTY() TObjectPtr<UNiagaraComponent> Trail;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Marker; // ring on the floor under a high ball
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Skin;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MarkerSkin;
	FLinearColor Colour = FLinearColor::White, Wanted = FLinearColor(.55f, .85f, 1.f);
	float Flare = 0.f;
};
