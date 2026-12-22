// The stadium: field, goals, stands, crowd, lights, boost pads and the hanging scoreboard.
// Collision lives in the simulation core; everything here is for the eyes.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SlipTypes.h"
#include "SlipArena.generated.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;
class UPointLightComponent;
class USpotLightComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class UPostProcessComponent;

struct FSlipBoard
{
	int32 Score[2] = {0, 0};
	FString Clock, Line;
	bool operator==(const FSlipBoard& O) const { return Score[0] == O.Score[0] && Score[1] == O.Score[1] && Clock == O.Clock && Line == O.Line; }
};

UCLASS()
class SLIPSTRIKE_API ASlipArena : public AActor
{
	GENERATED_BODY()

public:
	ASlipArena();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	void SetPads(const std::vector<slip::BoostPad>& Pads);
	void PadTaken(int32 Index);
	void SetFocus(const FVector& Ball, const FVector& Car); // lights up the barrier near these
	void Celebrate(int32 Team);
	void Excite(float Amount) { Excitement = FMath::Max(Excitement, Amount); }
	void ShowBoard(const FSlipBoard& Board);
	void ShowStage(bool bShow); // turntable under the garage car

	// Look, adjustable in the BP_Arena Blueprint.
	UPROPERTY(EditAnywhere, Category = "Look|Light") float KeyIntensity = 5.0f;
	UPROPERTY(EditAnywhere, Category = "Look|Light") FLinearColor KeyColour = FLinearColor(0.80f, 0.90f, 1.0f);
	UPROPERTY(EditAnywhere, Category = "Look|Light") float SkyIntensity = 1.1f;
	UPROPERTY(EditAnywhere, Category = "Look|Light") float FloodIntensity = 5200.f;
	UPROPERTY(EditAnywhere, Category = "Look|Light") float GoalLight = 1500.f;
	UPROPERTY(EditAnywhere, Category = "Look|Light") float BeamStrength = 0.028f;
	UPROPERTY(EditAnywhere, Category = "Look|Image") float Exposure = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look|Image") float Bloom = 0.55f;
	UPROPERTY(EditAnywhere, Category = "Look|Crowd", meta = (ClampMin = 0, ClampMax = 1)) float CrowdFill = 0.72f;

private:
	UStaticMeshComponent* Place(const FString& MeshName, const FTransform& Where = FTransform::Identity, bool bShadow = true);
	void BuildCrowd();
	void BuildLights();

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Key;
	UPROPERTY() TObjectPtr<USkyLightComponent> Sky;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Image;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Barriers;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Nets;   // 0 = -X goal, 1 = +X goal
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Crowds; // fans of blue, fans of orange
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BeamSkins;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StripSkin;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> GoalLights;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Movers;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Beams;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pickups;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PadBases;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Screen;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Stage;

	struct FPadView { FVector At; bool bBig = false, bReady = true; float Shown = 1.f, Pop = 0.f; };
	TArray<FPadView> PadViews;
	FSlipBoard Drawn;
	float Excitement = 0.f, Party = 0.f, Clock = 0.f;
	int32 PartyTeam = 0;
};
