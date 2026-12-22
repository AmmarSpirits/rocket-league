// Everything the player can change, saved to GameUserSettings.ini.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "SlipTypes.h"
#include "SlipUserSettings.generated.h"

UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class SLIPSTRIKE_API USlipUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	USlipUserSettings();
	static USlipUserSettings* Get();
	virtual void SetToDefaults() override;
	void DefaultVolumes();
	void FirstRun(); // picks a graphics level for this computer, once

	struct FBinding { FName Name; const TCHAR* Label; FKey Default; };
	static const TArray<FBinding>& Bindings();
	FKey Key(FName Action) const;
	void SetKey(FName Action, const FKey& NewKey); // swaps with whichever action already used that key

	FSlipLook Look() const { return {Car, Wheel, Paint, Accent, Trail}; }

	UPROPERTY(config) float MasterVolume;
	UPROPERTY(config) float EffectsVolume;
	UPROPERTY(config) float MusicVolume;
	UPROPERTY(config) float CrowdVolume;
	UPROPERTY(config) float CameraDistance;
	UPROPERTY(config) float CameraHeight;
	UPROPERTY(config) float CameraFov;
	UPROPERTY(config) float CameraStiffness;
	UPROPERTY(config) float CameraShake;
	UPROPERTY(config) float MouseSensitivity;
	UPROPERTY(config) bool bStartInBallCamera;
	UPROPERTY(config) TMap<FName, FName> Keys;
	UPROPERTY(config) int32 Car;
	UPROPERTY(config) int32 Wheel;
	UPROPERTY(config) int32 Paint;
	UPROPERTY(config) int32 Accent;
	UPROPERTY(config) int32 Trail;
	UPROPERTY(config) int32 LastTeamSize;
	UPROPERTY(config) int32 LastTeam;
	UPROPERTY(config) int32 LastSkill;
	UPROPERTY(config) bool bTuned = false;

private:
	void SlipDefaults();
};
