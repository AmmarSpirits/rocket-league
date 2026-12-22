// Drives the real game with simulated key presses and checks what happens. Works in any build:
//   Slipstrike.exe -SlipTest                  run every check, write Saved/SlipTest/results_all.txt, then quit
//   Slipstrike.exe -SlipTest -SlipPart=match  only one part: menus, driving, pad, match, effects, speed,
//                                             sound, shots_menus, shots_play (the last three only record; "all" leaves them out)
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "SlipTypes.h"
#include "UObject/Object.h"
#include "SlipAutotest.generated.h"

class ASlipGameMode;
class UAudioComponent;
class UNiagaraComponent;

UCLASS()
class SLIPSTRIKE_API USlipAutotest : public UObject
{
	GENERATED_BODY()

public:
	void Begin(ASlipGameMode* InGame);
	void Step(float Dt);

private:
	struct FCheck
	{
		FString Name;
		TFunction<void()> Start;
		TFunction<bool()> Done; // empty: just wait for Seconds
		float Seconds = 5.f;
		bool bQuiet = false; // set-up, not reported unless it fails
	};
	void PlanMenus();
	void PlanDriving();
	void PlanPad();
	void PlanSound();
	void PlanMatch();
	void PlanEffects();
	void PlanSpeed();
	void ShotsMenus();
	void ShotsPlay();
	void Check(const FString& Name, TFunction<void()> Start, TFunction<bool()> Done, float Seconds = 5.f) { Checks.Add({Name, MoveTemp(Start), MoveTemp(Done), Seconds, false}); }
	void Do(TFunction<void()> Start, float Seconds = 0.f) { Checks.Add({TEXT("set-up"), MoveTemp(Start), nullptr, Seconds, true}); }
	void Shot(const FString& Name);
	void Key(const FKey& K, bool bDown);
	void LetGo();
	void Pad(const FKey& K, bool bDown); // a controller button, sent the way the Xbox driver sends it
	void Stick(const FKey& K, float To); // a stick or trigger; stays there until changed
	void SendSticks();
	void Place(const slip::Vec3& At, double Yaw, double Speed = 0.0);
	void BallAt(const slip::Vec3& At, const slip::Vec3& Vel = slip::Vec3());
	void Report(const FString& Line);
	slip::CarState& Me();

	UPROPERTY() TObjectPtr<ASlipGameMode> Game;
	UPROPERTY() TObjectPtr<UNiagaraComponent> Probe;
	UPROPERTY() TObjectPtr<UAudioComponent> Tune;
	TArray<FCheck> Checks;
	TArray<FString> Lines;
	FSlipSetup Mine;
	TSet<FKey> Held, PadHeld;
	TMap<FKey, float> Sticks;
	int32 At = 0, Passed = 0, Failed = 0;
	float Since = 0.f, Worst = 1e9f;
	TArray<float> FrameTimes;
	bool bStarted = false, bMeasure = false, bDrove = false;
	double Mark = 0.0, Mark2 = 0.0;
	int32 Count = 0;
};
