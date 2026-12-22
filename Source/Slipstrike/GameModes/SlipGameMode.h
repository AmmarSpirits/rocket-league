// Runs the simulation at a fixed 120 Hz, draws it smoothly at any frame rate and moves between menu,
// exhibition, free play and garage. One map, no loading screens.
#pragma once

#include "Camera/SlipCameraManager.h"
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SlipTypes.h"
#include "SlipGameMode.generated.h"

class ASlipArena;
class ASlipAudio;
class ASlipBall;
class ASlipCar;
class ASlipController;
class ASlipFx;
class USlipHud;
class USlipMenu;
class USlipAutotest;

struct FSlipSeat // one driver
{
	FString Name;
	int32 Team = 0;
	bool bHuman = false;
	FSlipLook Look;
};

UCLASS()
class SLIPSTRIKE_API ASlipGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASlipGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	void GoToMenu();
	void StartExhibition(const FSlipSetup& NewSetup);
	void StartFreePlay();
	void OpenGarage();
	void Rematch();
	void SetPaused(bool bNewPaused);
	void RefreshLook(); // the garage changed something
	void GarageTeam(int32 Team);
	void Skip(double Seconds); // plays ahead without drawing, for the automatic test

	void PausePressed();
	void ToggleBallCam();
	void ResetBallPressed();
	void LaunchBallPressed();

	ESlipMode Mode() const { return Now; }
	bool IsPaused() const { return bPaused; }
	bool BallCam() const { return bBallCam; }
	const slip::Match& Sim() const { return Match; }
	slip::Match& Sim() { return Match; }
	const slip::BotController& BotBrain() const { return Bots; }
	int32 PlayerIndex() const { return Me; }
	const TArray<FSlipSeat>& Seats() const { return Drivers; }
	const FSlipSetup& Setup() const { return Current; }
	FVector ShownBall() const { return BallShown; }
	FVector ShownCar(int32 Index) const { return CarsShown.IsValidIndex(Index) ? CarsShown[Index] : FVector::ZeroVector; }
	ASlipController* Driver() const;
	USlipHud* HudWidget() const { return Hud; }
	USlipMenu* MenuWidget() const { return Menu; }
	ASlipFx* Effects() const { return Fx; }
	ASlipCar* CarActor(int32 Index) const { return Cars[Index]; }
	ASlipBall* BallActor() const { return Ball; }
	bool bInfiniteBoost = true; // free play
	const slip::CarInput* ForcedInput = nullptr; // used by the automatic test
	double MaxStepsPerFrame = 24;

	// Blueprint classes to use for the visible objects; the defaults are the BP_ versions in /Game/Blueprints.
	UPROPERTY(EditDefaultsOnly, Category = "Slipstrike") TSubclassOf<ASlipCar> CarClass;
	UPROPERTY(EditDefaultsOnly, Category = "Slipstrike") TSubclassOf<ASlipBall> BallClass;
	UPROPERTY(EditDefaultsOnly, Category = "Slipstrike") TSubclassOf<ASlipArena> ArenaClass;

private:
	struct FPose { FVector At = FVector::ZeroVector; FQuat Facing = FQuat::Identity; };
	void Begin(const slip::MatchRules& Rules, bool bPlayer, int32 Skill);
	void Remember();
	void StepOnce();
	void HandleEvents();
	void ShowFrame(float Alpha, float Dt);
	void Board();

	slip::Match Match;
	slip::BotController Bots;
	FSlipSetup Current;
	TArray<FSlipSeat> Drivers;
	ESlipMode Now = ESlipMode::Menu;
	int32 Me = -1, GarageSide = 0;
	double Owed = 0.0;
	bool bPaused = false, bBallCam = true;
	TArray<FPose> Before;
	FVector BallBefore = FVector::ZeroVector, BallShown = FVector::ZeroVector;
	TArray<FVector> CarsShown;
	float NearMiss = 0.f, BoardWait = 0.f;
	uint64 Seed = 1;

	UPROPERTY() TObjectPtr<ASlipArena> Arena;
	UPROPERTY() TObjectPtr<ASlipBall> Ball;
	UPROPERTY() TArray<TObjectPtr<ASlipCar>> Cars;
	UPROPERTY() TObjectPtr<ASlipFx> Fx;
	UPROPERTY() TObjectPtr<ASlipAudio> Audio;
	UPROPERTY() TObjectPtr<USlipHud> Hud;
	UPROPERTY() TObjectPtr<USlipMenu> Menu;
	UPROPERTY() TObjectPtr<USlipAutotest> Autotest;
};
