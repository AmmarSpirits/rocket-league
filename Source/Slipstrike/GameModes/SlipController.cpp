#include "GameModes/SlipController.h"

#include "Camera/SlipCameraManager.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameModes/SlipGameMode.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Settings/SlipUserSettings.h"

ASlipController::ASlipController()
{
	PlayerCameraManagerClass = ASlipCameraManager::StaticClass();
	bShouldPerformFullTickWhenPaused = true;
	bAutoManageActiveCameraTarget = false;
}

UInputAction* ASlipController::Make(const TCHAR* Name, bool bAxis)
{
	UInputAction* A = NewObject<UInputAction>(this, Name);
	A->ValueType = bAxis ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean;
	A->bTriggerWhenPaused = true;
	Actions.Add(Name, A);
	return A;
}

void ASlipController::SetupInputComponent()
{
	Super::SetupInputComponent();
	for (const USlipUserSettings::FBinding& B : USlipUserSettings::Bindings()) Make(*B.Name.ToString());
	Make(TEXT("Pause"));
	for (const TCHAR* N : {TEXT("PadGas"), TEXT("PadBrake"), TEXT("PadSteer"), TEXT("PadPitch"), TEXT("LookX"), TEXT("LookY"), TEXT("MouseX"), TEXT("MouseY")}) Make(N, true);
	Map = NewObject<UInputMappingContext>(this, "Keyboard");
	PadMap = NewObject<UInputMappingContext>(this, "Gamepad");

	auto Pad = [this](const TCHAR* Name, const FKey& Key) { PadMap->MapKey(Actions[Name], Key); };
	auto Stick = [this](const TCHAR* Name, const FKey& Key) {
		FEnhancedActionKeyMapping& M = PadMap->MapKey(Actions[Name], Key);
		UInputModifierDeadZone* Dead = NewObject<UInputModifierDeadZone>(PadMap);
		Dead->LowerThreshold = .12f;
		Dead->Type = EDeadZoneType::Axial;
		M.Modifiers.Add(Dead);
	};
	Pad(TEXT("PadGas"), EKeys::Gamepad_RightTriggerAxis);
	Pad(TEXT("PadBrake"), EKeys::Gamepad_LeftTriggerAxis);
	Stick(TEXT("PadSteer"), EKeys::Gamepad_LeftX);
	Stick(TEXT("PadPitch"), EKeys::Gamepad_LeftY);
	Stick(TEXT("LookX"), EKeys::Gamepad_RightX);
	Stick(TEXT("LookY"), EKeys::Gamepad_RightY);
	Pad(TEXT("Jump"), EKeys::Gamepad_FaceButton_Bottom);
	Pad(TEXT("Boost"), EKeys::Gamepad_FaceButton_Right);
	Pad(TEXT("Slide"), EKeys::Gamepad_FaceButton_Left);
	Pad(TEXT("BallCam"), EKeys::Gamepad_FaceButton_Top);
	Pad(TEXT("RollLeft"), EKeys::Gamepad_LeftShoulder);
	Pad(TEXT("RollRight"), EKeys::Gamepad_RightShoulder);
	Pad(TEXT("Scores"), EKeys::Gamepad_Special_Left);
	Pad(TEXT("Pause"), EKeys::Gamepad_Special_Right);
	Pad(TEXT("ResetBall"), EKeys::Gamepad_DPad_Down);
	Pad(TEXT("PlaceBall"), EKeys::Gamepad_DPad_Up);
	PadMap->MapKey(Actions["MouseX"], EKeys::MouseX);
	PadMap->MapKey(Actions["MouseY"], EKeys::MouseY);

	UEnhancedInputComponent* In = CastChecked<UEnhancedInputComponent>(InputComponent);
	auto On = [&](const TCHAR* Name, void (ASlipGameMode::*Do)()) {
		In->BindActionValueLambda(Actions[Name], ETriggerEvent::Started, [this, Do](const FInputActionValue&) { if (ASlipGameMode* G = GetWorld()->GetAuthGameMode<ASlipGameMode>()) (G->*Do)(); });
	};
	On(TEXT("Pause"), &ASlipGameMode::PausePressed);
	On(TEXT("BallCam"), &ASlipGameMode::ToggleBallCam);
	On(TEXT("ResetBall"), &ASlipGameMode::ResetBallPressed);
	On(TEXT("PlaceBall"), &ASlipGameMode::LaunchBallPressed);
}

void ASlipController::BeginPlay()
{
	Super::BeginPlay();
	ApplyBindings();
}

void ASlipController::ApplyBindings()
{
	const USlipUserSettings* S = USlipUserSettings::Get();
	Map->UnmapAll();
	for (const USlipUserSettings::FBinding& B : USlipUserSettings::Bindings()) if (const FKey K = S->Key(B.Name); K.IsValid()) Map->MapKey(Actions[B.Name], K);
	Map->MapKey(Actions["Pause"], EKeys::Escape);
	if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Sub->ClearAllMappings();
		Sub->AddMappingContext(Map, 0);
		Sub->AddMappingContext(PadMap, 0);
	}
}

bool ASlipController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Key.IsGamepadKey()) { if (!Params.Key.IsAnalog() || FMath::Abs(Params.AmountDepressed) > .3f) bPad = true; }
	else if (!Params.Key.IsAnalog()) bPad = false;
	return Super::InputKey(Params);
}

bool ASlipController::Down(const UInputAction* A) const
{
	const UEnhancedPlayerInput* P = Cast<UEnhancedPlayerInput>(PlayerInput);
	return P && P->GetActionValue(A).Get<bool>();
}
float ASlipController::Axis(const UInputAction* A) const
{
	const UEnhancedPlayerInput* P = Cast<UEnhancedPlayerInput>(PlayerInput);
	return P ? P->GetActionValue(A).Get<float>() : 0.f;
}

slip::CarInput ASlipController::Read(bool bGrounded) const
{
	auto Key = [this](const TCHAR* N) { return Down(Actions[N]) ? 1.0 : 0.0; };
	slip::CarInput In;
	const double Stick = Axis(Actions["PadSteer"]), StickY = Axis(Actions["PadPitch"]);
	In.throttle = FMath::Clamp(Key(TEXT("Forward")) - Key(TEXT("Back")) + Axis(Actions["PadGas"]) - Axis(Actions["PadBrake"]), -1.0, 1.0);
	In.steer = FMath::Clamp(Key(TEXT("Right")) - Key(TEXT("Left")) + Stick, -1.0, 1.0);
	In.pitch = FMath::Clamp(Key(TEXT("Forward")) - Key(TEXT("Back")) + StickY, -1.0, 1.0);
	In.yaw = In.steer;
	In.roll = FMath::Clamp(Key(TEXT("RollRight")) - Key(TEXT("RollLeft")), -1.0, 1.0);
	In.jump = Down(Actions["Jump"]);
	In.boost = Down(Actions["Boost"]);
	In.slide = Down(Actions["Slide"]);
	// Holding powerslide in the air turns the steering into air roll.
	if (!bGrounded && In.slide && In.roll == 0.0) { In.roll = In.steer; In.yaw = 0.0; }
	return In;
}

FVector2D ASlipController::ReadLook() const
{
	const USlipUserSettings* S = USlipUserSettings::Get();
	const float Dt = GetWorld()->GetDeltaSeconds();
	return FVector2D(Axis(Actions["MouseX"]) * 2.f + Axis(Actions["LookX"]) * 150.f * Dt, Axis(Actions["MouseY"]) * 2.f + Axis(Actions["LookY"]) * 100.f * Dt) * S->MouseSensitivity;
}
bool ASlipController::ScoresHeld() const { return Down(Actions["Scores"]); }

void ASlipController::MenuMode(bool bMenu)
{
	SetShowMouseCursor(bMenu);
	if (bMenu) { FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); M.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock); SetInputMode(M); }
	else { SetInputMode(FInputModeGameOnly()); FlushPressedKeys(); }
}
