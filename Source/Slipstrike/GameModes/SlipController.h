// Turns keyboard, mouse and gamepad into CarInput through Enhanced Input.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SlipTypes.h"
#include "SlipController.generated.h"

class UInputAction;
class UInputMappingContext;
class ASlipGameMode;

UCLASS()
class SLIPSTRIKE_API ASlipController : public APlayerController
{
	GENERATED_BODY()

public:
	ASlipController();
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	slip::CarInput Read(bool bGrounded) const; // what the player is holding right now
	FVector2D ReadLook() const;
	bool ScoresHeld() const;
	void ApplyBindings(); // after a key was changed in the settings
	void MenuMode(bool bMenu);
	bool UsingGamepad() const { return bPad; }
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

private:
	UInputAction* Make(const TCHAR* Name, bool bAxis = false);
	bool Down(const UInputAction* A) const;
	float Axis(const UInputAction* A) const;

	UPROPERTY() TMap<FName, TObjectPtr<UInputAction>> Actions;
	UPROPERTY() TObjectPtr<UInputMappingContext> Map;
	UPROPERTY() TObjectPtr<UInputMappingContext> PadMap;
	bool bPad = false;
};
