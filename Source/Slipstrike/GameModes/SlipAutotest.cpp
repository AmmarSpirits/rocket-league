#include "GameModes/SlipAutotest.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Ball/SlipBall.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Effects/SlipFx.h"
#include "Framework/Application/SlateApplication.h"
#include "GameModes/SlipController.h"
#include "GameModes/SlipGameMode.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PipelineStateCache.h"
#include "Settings/SlipUserSettings.h"
#include "Sound/SoundWave.h"
#include "UI/SlipHud.h"
#include "UI/SlipMenu.h"
#include "UnrealClient.h"
#include "Vehicle/SlipCar.h"

using slip::Phase;
static const slip::Arena Walls;
static FString Part() { FString P = TEXT("all"); FParse::Value(FCommandLine::Get(), TEXT("SlipPart="), P); return P; }
static FString Results() { return FString::Printf(TEXT("results_%s.txt"), *Part()); }
static FString Folder() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SlipTest")); }

void USlipAutotest::Begin(ASlipGameMode* InGame)
{
	Game = InGame;
	IFileManager::Get().MakeDirectory(*Folder(), true);
	IFileManager::Get().Delete(*(Folder() / Results()));
	const USlipUserSettings* S = USlipUserSettings::Get();
	Mine = {S->LastTeamSize, S->LastTeam, S->LastSkill};
	const FString P = Part();
	auto Want = [&](const TCHAR* Name) { return P == Name || (P == TEXT("all") && !FString(Name).StartsWith(TEXT("shots")) && FString(Name) != TEXT("sound")); };
	if (Want(TEXT("menus"))) PlanMenus();
	if (Want(TEXT("driving"))) PlanDriving();
	if (Want(TEXT("pad"))) PlanPad();
	if (Want(TEXT("match"))) PlanMatch();
	if (Want(TEXT("effects"))) PlanEffects();
	if (Want(TEXT("speed"))) PlanSpeed();
	if (Want(TEXT("sound"))) PlanSound();
	if (Want(TEXT("shots_menus"))) ShotsMenus();
	if (Want(TEXT("shots_play"))) ShotsPlay();
}

void USlipAutotest::Report(const FString& Line)
{
	Lines.Add(Line);
	UE_LOG(LogSlip, Display, TEXT("SLIPTEST %s"), *Line);
	FFileHelper::SaveStringArrayToFile(Lines, *(Folder() / Results()));
}
void USlipAutotest::Shot(const FString& Name) { FScreenshotRequest::RequestScreenshot(Folder() / (Name + TEXT(".png")), true, false); }

void USlipAutotest::Key(const FKey& K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	if (bDown) Held.Add(K); else Held.Remove(K);
	Game->Driver()->InputKey(FInputKeyEventArgs::CreateSimulated(K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
}
void USlipAutotest::LetGo()
{
	for (const FKey& K : TSet<FKey>(Held)) Key(K, false);
	for (const FKey& K : TSet<FKey>(PadHeld)) Pad(K, false);
	for (auto& [K, V] : Sticks) V = 0.f;
}

void USlipAutotest::Pad(const FKey& K, bool bDown)
{
	if (bDown == PadHeld.Contains(K)) return;
	if (bDown) PadHeld.Add(K); else PadHeld.Remove(K);
	const IPlatformInputDeviceMapper& Map = IPlatformInputDeviceMapper::Get();
	FSlateApplication& App = FSlateApplication::Get();
	if (bDown) App.OnControllerButtonPressed(K.GetFName(), Map.GetPrimaryPlatformUser(), Map.GetDefaultInputDevice(), false);
	else App.OnControllerButtonReleased(K.GetFName(), Map.GetPrimaryPlatformUser(), Map.GetDefaultInputDevice(), false);
}
void USlipAutotest::Stick(const FKey& K, float To) { Sticks.Add(K, To); }
void USlipAutotest::SendSticks()
{
	// Like the hardware: one reading per stick and frame while it is off centre, and a last one when it comes to rest.
	const IPlatformInputDeviceMapper& Map = IPlatformInputDeviceMapper::Get();
	for (auto It = Sticks.CreateIterator(); It; ++It)
	{
		FSlateApplication::Get().OnControllerAnalog(It->Key.GetFName(), Map.GetPrimaryPlatformUser(), Map.GetDefaultInputDevice(), It->Value);
		if (It->Value == 0.f) It.RemoveCurrent();
	}
}
slip::CarState& USlipAutotest::Me() { return Game->Sim().world.cars[FMath::Max(0, Game->PlayerIndex())]; }

void USlipAutotest::Place(const slip::Vec3& Where, double Yaw, double Speed)
{
	slip::CarState S = slip::CarState::Spawn(Where, Yaw, Game->Sim().world.carTuning);
	S.vel = S.Forward() * Speed;
	S.boost = 100.0;
	Me() = S;
}
void USlipAutotest::BallAt(const slip::Vec3& Where, const slip::Vec3& Vel) { Game->Sim().ResetBall(Where); Game->Sim().world.ball.vel = Vel; }

void USlipAutotest::Step(float Dt)
{
	if (bMeasure && Dt > 0) FrameTimes.Add(Dt);
	SendSticks();
	// Whatever else is going on, the view must never end up inside a wall.
	if (Game->Mode() == ESlipMode::Exhibition || Game->Mode() == ESlipMode::FreePlay)
		bDrove = true, Worst = FMath::Min(Worst, float(Walls.Clearance(SlipUE::S(Game->Driver()->PlayerCameraManager->GetCameraLocation()))));
	if (!Checks.IsValidIndex(At))
	{
		if (At++ != Checks.Num()) return;
		LetGo();
		if (bDrove)
		{
			if (Worst > -1.f) { ++Passed; Report(FString::Printf(TEXT("PASS camera never went through a wall (closest %.0f cm)"), Worst)); } else { ++Failed; Report(FString::Printf(TEXT("FAIL camera went %.0f cm into a wall"), -Worst)); }
		}
		// Starting matches from the menu changes the remembered set-up; give the player's own back.
		USlipUserSettings* S = USlipUserSettings::Get();
		S->LastTeamSize = Mine.TeamSize; S->LastTeam = Mine.Team; S->LastSkill = Mine.Skill;
		S->SaveSettings();
		Report(FString::Printf(TEXT("DONE %d passed, %d failed"), Passed, Failed));
		FPlatformMisc::RequestExit(false);
		return;
	}
	FCheck& C = Checks[At];
	if (!bStarted) { bStarted = true; Since = 0.f; if (C.Start) C.Start(); if (C.Done || C.Seconds > 0.f) return; }
	Since += Dt;
	const bool bGood = C.Done ? C.Done() : Since >= C.Seconds;
	if (!bGood && Since < C.Seconds) return;
	if (C.Done && !C.bQuiet)
	{
		if (bGood) ++Passed; else ++Failed;
		Report(FString::Printf(TEXT("%s %s (%.1f s)"), bGood ? TEXT("PASS") : TEXT("FAIL"), *C.Name, Since));
	}
	++At;
	bStarted = false;
}

// Short names shared by the plans below.
#define SLIP_TEST_HELPERS \
	[[maybe_unused]] auto Sim = [this]() -> slip::Match& { return Game->Sim(); }; \
	[[maybe_unused]] auto Click = [this](const TCHAR* Label) { if (!Game->MenuWidget()->Press(Label)) { ++Failed; Report(FString(TEXT("FAIL no button called ")) + Label); } }; \
	[[maybe_unused]] auto On = [this](ESlipPage P) { return Game->MenuWidget()->Page() == P; }; \
	[[maybe_unused]] auto Speed = [this] { return slip::Length(Me().vel); };

void USlipAutotest::PlanMenus()
{
	SLIP_TEST_HELPERS

	// --- Launch and menus ---
	Check(TEXT("launches to the main menu"), nullptr, [=] { return On(ESlipPage::Main); }, 10);
	Check(TEXT("a computer match plays behind the menu"), [=, this] { Mark = Sim().world.cars[0].pos.x; }, [=, this] { return FMath::Abs(Sim().world.cars[0].pos.x - Mark) > 300.0; }, 15);
	Check(TEXT("exhibition page opens"), [=] { Click(TEXT("EXHIBITION MATCH")); }, [=] { return On(ESlipPage::Exhibition); });
	Check(TEXT("escape goes back"), [=, this] { Game->PausePressed(); }, [=] { return On(ESlipPage::Main); });

	// --- Garage and settings ---
	Check(TEXT("garage opens and changes the car"), [=] { Click(TEXT("GARAGE")); }, [=, this] { return Game->Mode() == ESlipMode::Garage && On(ESlipPage::Garage); });
	Check(TEXT("settings are written to disk and read back"), [=, this] {
		USlipUserSettings* S = USlipUserSettings::Get();
		const FSlipLook Old = S->Look(); const float Volume = S->MusicVolume; const TMap<FName, FName> Keys = S->Keys;
		S->Car = 2; S->Wheel = 3; S->Paint = 5; S->MusicVolume = .35f; S->SetKey("Boost", EKeys::LeftAlt); S->SaveSettings();
		S->Car = S->Wheel = S->Paint = 0; S->MusicVolume = 1.f; S->Keys.Empty();
		GConfig->Flush(true, GGameUserSettingsIni);
		S->LoadSettings(true);
		Count = S->Car == 2 && S->Wheel == 3 && S->Paint == 5 && FMath::IsNearlyEqual(S->MusicVolume, .35f) && S->Key("Boost") == EKeys::LeftAlt;
		S->Car = Old.Car; S->Wheel = Old.Wheel; S->Paint = Old.Paint; S->MusicVolume = Volume; S->Keys = Keys; S->SaveSettings(); // put the player's own choices back
	}, [this] { return Count == 1; }, 1.f);
}

void USlipAutotest::PlanDriving()
{
	SLIP_TEST_HELPERS
	Do(nullptr, .5f);
	Check(TEXT("training starts at once"), [=] { Click(TEXT("TRAINING")); }, [=, this] { return Game->Mode() == ESlipMode::FreePlay && Sim().phase == Phase::Playing && On(ESlipPage::None); });
	Do([this] { Place({-3000, 0, 0}, 0); BallAt({0, 3000, 0}); }, .4f);
	Check(TEXT("W accelerates"), [=, this] { Key(EKeys::W, true); }, [=, this] { return slip::Dot(Me().vel, Me().Forward()) > 1000.0; }, 1.6f);
	Check(TEXT("D steers right"), [=, this] { Key(EKeys::D, true); }, [=, this] { return slip::Dot(Me().spin, Me().Up()) > .9; }, 1.f);
	Check(TEXT("A steers left"), [=, this] { Key(EKeys::D, false); Key(EKeys::A, true); }, [=, this] { return slip::Dot(Me().spin, Me().Up()) < -.9; }, 1.2f);
	Check(TEXT("S brakes, then reverses"), [=, this] { LetGo(); Key(EKeys::S, true); }, [=, this] { return slip::Dot(Me().vel, Me().Forward()) < -300.0; }, 2.5f);
	Do([this] { LetGo(); Place({-3500, 0, 0}, 0, 1300); }, .1f);
	Check(TEXT("Left Ctrl powerslides"), [=, this] { Key(EKeys::W, true); Key(EKeys::D, true); Key(EKeys::LeftControl, true); }, [=, this] { return Me().sliding && FMath::Abs(slip::Dot(Me().vel, Me().Right())) > 250.0; }, 1.5f);
	Do([this] { LetGo(); Game->bInfiniteBoost = false; Place({-4500, 0, 0}, 0); }, .3f);
	Check(TEXT("Left Shift boosts past driving speed and burns fuel"), [=, this] { Key(EKeys::LeftShift, true); }, [=, this] { return Speed() > 1750.0 && Me().boost < 75.0; }, 2.5f);
	Check(TEXT("reaches full speed"), nullptr, [=, this] { return Me().fast; }, 2.5f);
	Do([this] { LetGo(); Game->bInfiniteBoost = true; Place({-2000, 0, 0}, 0); Count = 0; Mark = 0; }, .4f);
	Check(TEXT("Space jumps"), [=, this] { Key(EKeys::SpaceBar, true); }, [=, this] { Mark = FMath::Max(Mark, Me().pos.z); return Me().pos.z > 90.0; }, 1.f);
	Do([this] { Key(EKeys::SpaceBar, false); }, .08f);
	Check(TEXT("Space again double jumps"), [=, this] { Key(EKeys::SpaceBar, true); }, [=, this] { Key(EKeys::SpaceBar, Since < .1f); return Me().usedSecond && Me().dodge < 0 && Me().pos.z > 200.0; }, 1.5f);
	Check(TEXT("lands on its wheels"), [=, this] { LetGo(); }, [=, this] { return Me().Grounded() && Me().Up().z > .98; }, 3.f);
	for (const auto& [K, What] : {TPair<FKey, const TCHAR*>(EKeys::W, TEXT("front")), TPair<FKey, const TCHAR*>(EKeys::S, TEXT("back")), TPair<FKey, const TCHAR*>(EKeys::D, TEXT("side"))})
	{
		Do([this] { LetGo(); Place({-2000, 0, 0}, 0); }, .3f);
		Do([this] { Key(EKeys::SpaceBar, true); }, .1f);
		Do([this, K] { Key(EKeys::SpaceBar, false); Key(K, true); }, .06f);
		Check(FString::Printf(TEXT("%s flip"), What), [=, this] { Key(EKeys::SpaceBar, true); Count = 0; }, [=, this] { if (Me().dodge >= 0) Count = 1; if (Count == 1 && slip::Length(Me().spin) > 8.0) Count = 2; return Count == 2 && Speed() > 380.0; }, 1.f);
		Check(FString::Printf(TEXT("  lands after the %s flip"), What), [=, this] { LetGo(); }, [=, this] { return Me().Grounded() && Me().Up().z > .95; }, 3.5f);
	}
	Do([this] { LetGo(); Place({-3500, 0, 0}, 0, 900); }, .1f);
	Do([this] { Key(EKeys::SpaceBar, true); }, .2f);
	Do([this] { Key(EKeys::S, true); }, .28f);
	Check(TEXT("aerial: boosts up to 9 m"), [=, this] { Key(EKeys::S, false); Key(EKeys::SpaceBar, false); Key(EKeys::LeftShift, true); }, [=, this] { return Me().pos.z > 900.0; }, 3.5f);
	Check(TEXT("E rolls right in the air"), [=, this] { Key(EKeys::LeftShift, false); Key(EKeys::E, true); }, [=, this] { return slip::Dot(Me().spin, Me().Forward()) < -2.0; }, 1.f);
	Check(TEXT("Q rolls left in the air"), [=, this] { Key(EKeys::E, false); Key(EKeys::Q, true); }, [=, this] { return slip::Dot(Me().spin, Me().Forward()) > 2.0; }, 1.f);
	Check(TEXT("drives up the wall"), [=, this] { LetGo(); Place({0, 2000, 0}, UE_HALF_PI, 1200); Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, [=, this] { return Me().Grounded() && Me().pos.z > 900.0 && FMath::Abs(Me().Up().z) < .3; }, 4.f);
	Check(TEXT("and across the ceiling"), nullptr, [=, this] { return Me().Grounded() && Me().Up().z < -.9; }, 4.f);
	Check(TEXT("recovers when upside down"), [=, this] { LetGo(); Place({0, 0, 90}, 0); Me().rot = slip::Quat::FromAxisAngle({1, 0, 0}, UE_PI); }, [=, this] { return Since > .5f && Me().Grounded() && Me().Up().z > .95; }, 5.f);

	// --- Ball ---
	Check(TEXT("car hits the ball away"), [=, this] { Place({-1500, 0, 0}, 0, 1200); BallAt({0, 0, 0}); Key(EKeys::W, true); }, [=, this] { return Sim().world.ball.vel.x > 1300.0; }, 3.f);
	Check(TEXT("R brings the ball in front"), [=, this] { LetGo(); Place({-2000, 500, 0}, 0); Key(EKeys::R, true); }, [=, this] { const slip::Vec3 D = Sim().world.ball.pos - Me().pos; return D.x > 700.0 && D.x < 1000.0 && FMath::Abs(D.y) < 100.0; }, 1.f);
	Check(TEXT("F launches a high ball"), [=, this] { LetGo(); Key(EKeys::F, true); }, [=, this] { return Sim().world.ball.pos.z > 700.0; }, 2.5f);
	Check(TEXT("training goal resets the ball"), [=, this] { LetGo(); BallAt({4900, 0, 0}, {1800, 0, 0}); Count = 0; }, [=, this] { if (Sim().phase == Phase::Goal) Count = 1; return Count == 1 && Sim().phase == Phase::Playing && slip::Length(Sim().world.ball.pos) < 200.0; }, 6.f);
	Check(TEXT("C switches the ball camera"), [=, this] { Count = Game->BallCam(); Key(EKeys::C, true); }, [=, this] { return int32(Game->BallCam()) != Count; }, 1.f);
	Do([this] { Key(EKeys::C, false); }, .1f);
	Do([this] { Key(EKeys::C, true); }, .1f);
	Check(TEXT("escape pauses"), [=, this] { LetGo(); Key(EKeys::Escape, true); }, [=, this] { return Game->IsPaused() && On(ESlipPage::Pause); }, 1.f);
	Check(TEXT("main menu from the pause page"), [=, this] { LetGo(); Click(TEXT("MAIN MENU")); }, [=, this] { return Game->Mode() == ESlipMode::Menu && !Game->IsPaused(); });

}

void USlipAutotest::PlanPad()
{
	SLIP_TEST_HELPERS
	using K = EKeys;
	auto Tap = [this](const FKey& Button) { Do([this, Button] { Pad(Button, true); }, .08f); Do([this, Button] { Pad(Button, false); }, .12f); };
	auto Focus = [this] { return Game->MenuWidget()->Focused(); };

	// --- Menus without mouse or keyboard ---
	Do([this] { Game->GoToMenu(); }, .5f);
	Check(TEXT("the first button is ready for the controller"), nullptr, [=] { return Focus() == TEXT("PLAY"); }, 2.f);
	Tap(K::Gamepad_DPad_Down);
	Check(TEXT("d-pad down moves to the next button"), nullptr, [=] { return Focus() == TEXT("EXHIBITION MATCH"); }, .5f);
	Tap(K::Gamepad_FaceButton_Bottom);
	Check(TEXT("A opens the page"), nullptr, [=] { return On(ESlipPage::Exhibition) && Focus() == TEXT("START MATCH"); }, 1.f);
	Tap(K::Gamepad_DPad_Up);
	Check(TEXT("d-pad up reaches the options"), nullptr, [=] { return Focus().StartsWith(TEXT("TEAM:")); }, .5f);
	Tap(K::Gamepad_FaceButton_Right);
	Check(TEXT("B goes back"), nullptr, [=] { return On(ESlipPage::Main); }, 1.f);
	Tap(K::Gamepad_DPad_Up);
	Check(TEXT("up from the first button wraps round to the last"), nullptr, [=] { return Focus() == TEXT("EXIT GAME"); }, .5f);
	Tap(K::Gamepad_DPad_Down);
	Check(TEXT("and down brings it back"), nullptr, [=] { return Focus() == TEXT("PLAY"); }, .5f);
	Do([this] { Stick(EKeys::Gamepad_LeftY, -1.f); }, .1f);
	Do([this] { Stick(EKeys::Gamepad_LeftY, 0.f); }, .2f);
	Check(TEXT("left stick moves through the menu too"), nullptr, [=] { return Focus() == TEXT("EXHIBITION MATCH"); }, .5f);
	Tap(K::Gamepad_DPad_Down);
	Tap(K::Gamepad_FaceButton_Bottom);
	Check(TEXT("training starts from the controller"), nullptr, [=, this] { return Game->Mode() == ESlipMode::FreePlay && On(ESlipPage::None); }, 1.f);

	// --- Driving ---
	Do([this] { Place({-3000, 0, 0}, 0); BallAt({0, 3000, 0}); }, .4f);
	Check(TEXT("right trigger accelerates"), [=, this] { Stick(K::Gamepad_RightTriggerAxis, 1.f); }, [=, this] { return slip::Dot(Me().vel, Me().Forward()) > 1000.0; }, 1.6f);
	Check(TEXT("left stick steers right"), [=, this] { Stick(K::Gamepad_LeftX, 1.f); }, [=, this] { return slip::Dot(Me().spin, Me().Up()) > .9; }, 1.f);
	Check(TEXT("and left"), [=, this] { Stick(K::Gamepad_LeftX, -1.f); }, [=, this] { return slip::Dot(Me().spin, Me().Up()) < -.9; }, 1.2f);
	Check(TEXT("half stick steers less than full stick"), [=, this] { LetGo(); Place({-3500, 0, 0}, 0, 1000); Stick(K::Gamepad_RightTriggerAxis, 1.f); Stick(K::Gamepad_LeftX, .5f); }, [=, this] { const double Turn = slip::Dot(Me().spin, Me().Up()); return Since > .5f && Turn > .25 && Turn < 1.3; }, .7f);
	Check(TEXT("left trigger brakes, then reverses"), [=, this] { LetGo(); Stick(K::Gamepad_LeftTriggerAxis, 1.f); }, [=, this] { return slip::Dot(Me().vel, Me().Forward()) < -300.0; }, 2.5f);
	Do([this] { LetGo(); Place({-3500, 0, 0}, 0, 1300); }, .1f);
	Check(TEXT("X powerslides"), [=, this] { Stick(K::Gamepad_RightTriggerAxis, 1.f); Stick(K::Gamepad_LeftX, 1.f); Pad(K::Gamepad_FaceButton_Left, true); }, [=, this] { return Me().sliding && FMath::Abs(slip::Dot(Me().vel, Me().Right())) > 250.0; }, 1.5f);
	Do([this] { LetGo(); Place({-4500, 0, 0}, 0); }, .3f);
	Check(TEXT("B boosts"), [=, this] { Pad(K::Gamepad_FaceButton_Right, true); }, [=, this] { return Me().boosting && Speed() > 1700.0 && FMath::Abs(Me().pos.y) < 5.0; }, 2.5f);
	Do([this] { LetGo(); Place({-2000, 0, 0}, 0); }, .4f);
	Check(TEXT("A jumps"), [=, this] { Pad(K::Gamepad_FaceButton_Bottom, true); }, [=, this] { return Me().pos.z > 90.0; }, 1.f);
	Do([this] { Pad(EKeys::Gamepad_FaceButton_Bottom, false); Stick(EKeys::Gamepad_LeftY, 1.f); }, .08f);
	Check(TEXT("stick forward and A flips forward"), [=, this] { Pad(K::Gamepad_FaceButton_Bottom, true); }, [=, this] { return Me().dodge >= 0 && Me().vel.x > 380.0; }, 1.f);
	Do([this] { LetGo(); Place({-2000, 0, 900}, 0); }, .1f);
	Check(TEXT("right bumper rolls right"), [=, this] { Pad(K::Gamepad_RightShoulder, true); }, [=, this] { return slip::Dot(Me().spin, Me().Forward()) < -2.0; }, 1.f);
	Do([this] { LetGo(); Place({-2000, 0, 900}, 0); }, .1f);
	Check(TEXT("left bumper rolls left"), [=, this] { Pad(K::Gamepad_LeftShoulder, true); }, [=, this] { return slip::Dot(Me().spin, Me().Forward()) > 2.0; }, 1.f);
	Do([this] { LetGo(); Place({-2000, 0, 900}, 0); }, .1f);
	Check(TEXT("stick back lifts the nose in the air"), [=, this] { Stick(K::Gamepad_LeftY, -1.f); }, [=, this] { return Me().Forward().z > .3; }, 1.f);
	Do([this] { LetGo(); Place({-2000, 0, 0}, 0); Count = Game->BallCam(); }, .4f);
	Check(TEXT("Y switches the ball camera"), [=, this] { Pad(K::Gamepad_FaceButton_Top, true); }, [=, this] { return int32(Game->BallCam()) != Count; }, 1.f);
	Do([this] { LetGo(); }, .1f);
	Tap(K::Gamepad_FaceButton_Top);
	Check(TEXT("d-pad down brings the ball"), [=, this] { Place({-2000, 500, 0}, 0); Pad(K::Gamepad_DPad_Down, true); }, [=, this] { const slip::Vec3 D = Sim().world.ball.pos - Me().pos; return D.x > 700.0 && D.x < 1000.0 && FMath::Abs(D.y) < 100.0; }, 1.f);
	Check(TEXT("d-pad up launches a high ball"), [=, this] { LetGo(); Pad(K::Gamepad_DPad_Up, true); }, [=, this] { return Sim().world.ball.pos.z > 700.0; }, 2.5f);
	Do([this] { LetGo(); }, .1f);
	Tap(K::Gamepad_Special_Right);
	Check(TEXT("start pauses"), nullptr, [=, this] { return Game->IsPaused() && On(ESlipPage::Pause); }, 1.f);
	Tap(K::Gamepad_Special_Right);
	Check(TEXT("start again resumes"), nullptr, [=, this] { return !Game->IsPaused() && On(ESlipPage::None); }, 1.f);
	Check(TEXT("and the controller drives on"), [=, this] { Place({-3000, 0, 0}, 0); Stick(K::Gamepad_RightTriggerAxis, 1.f); }, [=, this] { return Speed() > 700.0; }, 1.6f);
	Do([this] { LetGo(); Game->GoToMenu(); }, .3f);
}

void USlipAutotest::PlanSound()
{
	SLIP_TEST_HELPERS
	// Records the finished mix, one file per event, for Tools/check_sound.py. Run with -DeterministicAudio: it renders the
	// sound without a loudspeaker and in step with the game clock.
	auto Record = [this](float Seconds, TFunction<void()> Start) { Do([this, Seconds, Start] { UAudioMixerBlueprintLibrary::StartRecordingOutput(Game, 5.f); if (Start) Start(); }, Seconds); };
	auto Save = [this](const FString& Name) { Do([this, Name] { UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(Game, EAudioRecordingExportType::WavFile, Name, Folder() / TEXT("sound")); LetGo(); }, .5f); };
	auto Take = [=](const TCHAR* Name, float Seconds, TFunction<void()> Start) { Record(Seconds, Start); Save(Name); };
	auto Quiet = [this](bool b) { Do([b] { USlipUserSettings* S = USlipUserSettings::Get(); S->MasterVolume = S->EffectsVolume = 1.f; S->MusicVolume = S->CrowdVolume = b ? 0.f : 1.f; }, .1f); }; // never saved
	Do(nullptr, 2.f);
	Quiet(false);
	Take(TEXT("menu_music"), 6.f, nullptr);
	Quiet(true);
	Take(TEXT("menu_ok"), .8f, [=] { Click(TEXT("EXHIBITION MATCH")); });
	Take(TEXT("menu_back"), .8f, [this] { Game->MenuWidget()->Back(); });
	Take(TEXT("menu_move"), .8f, [this] { Pad(EKeys::Gamepad_DPad_Down, true); });

	// One car on its own, so nothing else is heard.
	Do([this] { Game->StartFreePlay(); if (Game->BallCam()) Game->ToggleBallCam(); }, .5f);
	auto Alone = [this](const slip::Vec3& Where, double Speed) { Do([this, Where, Speed] { LetGo(); BallAt({0, 3200, 0}); Place(Where, 0, Speed); }, .7f); };
	Alone({-4000, 0, 0}, 0);
	Take(TEXT("engine_idle"), 1.5f, nullptr);
	Take(TEXT("engine_accelerate"), 2.f, [this] { Key(EKeys::W, true); });
	Take(TEXT("engine_coast"), 1.5f, nullptr);
	Alone({-4500, 0, 0}, 0);
	Take(TEXT("boost"), 1.8f, [this] { Key(EKeys::LeftShift, true); });
	Alone({0, 0, 0}, 0);
	Record(.15f, [this] { Key(EKeys::SpaceBar, true); });
	Do([this] { LetGo(); }, .2f);
	Do([this] { Key(EKeys::SpaceBar, true); }, .1f);
	Do([this] { LetGo(); }, 2.f);
	Save(TEXT("jump_double_land"));
	Alone({0, 0, 0}, 0);
	Do([this] { Key(EKeys::SpaceBar, true); }, .15f);
	Do([this] { LetGo(); Key(EKeys::W, true); }, .1f);
	Take(TEXT("dodge"), .8f, [this] { Key(EKeys::SpaceBar, true); });
	for (const auto& [Name, V] : {TPair<const TCHAR*, double>(TEXT("ball_soft"), 450.0), TPair<const TCHAR*, double>(TEXT("ball_hit"), 1000.0), TPair<const TCHAR*, double>(TEXT("ball_slam"), 2100.0)})
	{
		Alone({-3000, 0, 0}, 0);
		Take(Name, .9f, [this, V] { Place({-V * .25 - 180, 0, 0}, 0, V); BallAt({0, 0, 0}); });
	}
	Alone({-3000, 0, 0}, 0);
	Take(TEXT("skid"), 1.2f, [this] { Place({-3000, 1500, 0}, 0, 1600); Key(EKeys::W, true); Key(EKeys::D, true); Key(EKeys::LeftControl, true); });
	Alone({-3000, 0, 0}, 0);
	Take(TEXT("wind"), 1.2f, [this] { Place({-4500, 0, 0}, 0, 2290); Key(EKeys::W, true); });

	// A match with every other car parked out of the way.
	auto Park = [=, this] { for (slip::CarState& C : Sim().world.cars) if (&C != &Me()) { C.pos = {-4800, 3000.0 * (C.pos.y > 0 ? 1 : -1), 17}; C.vel = {}; C.boost = 0; } };
	Do([this] { FSlipSetup S; S.TeamSize = 1; S.Skill = 0; Game->StartExhibition(S); }, .02f);
	Take(TEXT("countdown"), 4.6f, nullptr);
	Do([=, this] { Park(); BallAt({0, 3000, 0}); Place({-2300, -900, 0}, UE_HALF_PI, 1500); Me().boost = 0; }, .02f);
	Take(TEXT("pad_small"), .9f, nullptr);
	Do([=, this] { Park(); BallAt({0, 3000, 0}); }, .02f);
	Take(TEXT("pad_big"), .9f, [=, this] { for (const slip::BoostPad& P : Sim().pads) if (P.big && P.Ready() && P.pos.x > 0) { Place({P.pos.x - 500, P.pos.y, 0}, 0, 1500); break; } Me().boost = 0; });
	Take(TEXT("crash"), .9f, [=, this] { BallAt({0, 3000, 0}); Place({-600, -1500, 0}, 0, 1500); slip::CarState& C = Sim().world.cars[1]; C = slip::CarState::Spawn({200, -1500, 0}, UE_PI, Sim().world.carTuning); C.vel = C.Forward() * 900.0; });
	Quiet(false);
	Do([=, this] { Park(); BallAt({0, 3000, 0}); }, .3f);
	Take(TEXT("crowd"), 5.f, nullptr);
	Take(TEXT("near_miss"), 2.5f, [=, this] { Park(); Place({2600, 900, 0}, .12, 1900); BallAt({3100, 975, 0}); Key(EKeys::W, true); }); // goes just wide
	Do([=, this] { LetGo(); if (Sim().phase != Phase::Playing) { ++Failed; Report(TEXT("FAIL the near miss went in")); } }, .1f);
	Take(TEXT("goal"), 2.8f, [=, this] { LetGo(); Park(); Place({4300, 0, 0}, 0, 1700); BallAt({4600, 0, 0}, {900, 0, 0}); });
	Quiet(true);
	auto Settle = [=, this](int32 Blue, int32 Orange) { slip::Match& M = Sim(); if (M.phase != Phase::Playing) { M.Kickoff(); M.phase = Phase::Playing; } M.score[0] = Blue; M.score[1] = Orange; M.clock = .05; BallAt({0, 0, 0}); };
	Take(TEXT("overtime"), 2.5f, [=] { Settle(2, 2); });
	for (const bool bWin : {true, false})
	{
		Do([this] { FSlipSetup S; S.TeamSize = 1; S.Skill = 0; Game->StartExhibition(S); }, .3f);
		Take(bWin ? TEXT("win") : TEXT("lose"), 3.5f, [=] { Settle(bWin, !bWin); });
	}

	// Ten seconds of a real 3v3 at the volumes a new player gets.
	Do([this] { USlipUserSettings* S = USlipUserSettings::Get(); S->DefaultVolumes(); FSlipSetup Full; Full.TeamSize = 3; Full.Skill = 2; Game->StartExhibition(Full); }, 6.f);
	Take(TEXT("match_mix"), 12.f, [this] { Key(EKeys::W, true); Key(EKeys::LeftShift, true); });

	// The place where each loop starts over comes 1.5 s into its recording and must not click.
	Do([this] { USlipUserSettings::Get()->MasterVolume = 0.f; Game->GoToMenu(); }, 1.5f);
	for (const TCHAR* Name : {TEXT("engine_loop"), TEXT("boost_loop"), TEXT("skid_loop"), TEXT("wind_loop"), TEXT("crowd_loop"), TEXT("music_menu")})
	{
		Record(3.f, [this, Name] {
			USoundWave* Loop = SlipUE::Asset<USoundWave>(FString(TEXT("/Game/Audio/")) + Name);
			Tune = UGameplayStatics::SpawnSound2D(Game, Loop, .7f, 1.f, FMath::Max(0.f, Loop->Duration - 1.5f));
		});
		Do([this] { if (Tune) Tune->Stop(); });
		Save(FString(TEXT("seam_")) + Name);
	}
	Do([this] { USlipUserSettings::Get()->LoadSettings(true); Game->GoToMenu(); }, .3f);
}

void USlipAutotest::PlanMatch()
{
	SLIP_TEST_HELPERS
	Do([this] { Game->GoToMenu(); }, .5f);
	Do([=] { Click(TEXT("EXHIBITION MATCH")); }, .3f);
	Do([=] { Click(TEXT("PLAYERS:3V3")); }, .3f);
	Do([=] { Click(TEXT("DIFFICULTY:HARD")); }, .3f);
	Do([=] { Click(TEXT("TEAM:BLUE")); }, .3f);
	Check(TEXT("starts a 3v3 with a countdown"), [=] { Click(TEXT("START MATCH")); }, [=, this] { return Game->Mode() == ESlipMode::Exhibition && Sim().world.cars.size() == 6 && Sim().phase == Phase::Countdown; });
	Check(TEXT("cars are held until GO"), [=, this] { Key(EKeys::W, true); Mark = Me().pos.x; Mark2 = Me().pos.y; }, [=, this] { return Since > 2.f && Sim().phase == Phase::Countdown && Me().pos.x == Mark && Me().pos.y == Mark2; }, 2.8f);
	Check(TEXT("then play starts"), [=, this] { LetGo(); }, [=, this] { return Sim().phase == Phase::Playing; }, 3.f);
	Check(TEXT("clock runs in real time"), [=, this] { Mark = Sim().clock; Mark2 = FPlatformTime::Seconds(); Count = Sim().score[0] + Sim().score[1]; }, [=, this] { const double Real = FPlatformTime::Seconds() - Mark2, Ran = Mark - Sim().clock; return Real > 1.5 && FMath::Abs(Ran - Real) < .08; }, 2.f);
	Check(TEXT("boost pad fills the tank and respawns"), [=, this] { Place({-2300, -320, 0}, UE_HALF_PI, 900); Me().boost = 0; Key(EKeys::W, true); Count = 0; }, [=, this] { if (!Count && Me().boost > 11.0) Count = 1; int32 Ready = 0; for (const slip::BoostPad& P : Sim().pads) Ready += P.pos.x == -2300.0 && P.Ready(); return Count == 1 && Ready == 1 && Since > 3.f; }, 9.f);
	Check(TEXT("blue goal: 1 more on the board, scorer credited"), [=, this] { LetGo(); Count = Sim().score[0]; Place({4300, 0, 0}, 0, 1700); BallAt({4600, 0, 0}, {900, 0, 0}); Key(EKeys::W, true); }, [=, this] { return Sim().score[0] == Count + 1 && Sim().players[0].goals >= 1; }, 3.f);
	Do([this] { LetGo(); }, .3f);
	Check(TEXT("kickoff resets ball and cars"), nullptr, [=, this] { return Sim().phase == Phase::Countdown && slip::Length(Sim().world.ball.pos) < 100.0 && slip::Length(Me().vel) < 1.0 && Me().boost == 34.0; }, 5.f);
	Check(TEXT("computer drivers score by themselves"), [=, this] { Count = Sim().score[0] + Sim().score[1]; Mark = Sim().players[0].goals; Game->Skip(100.0); }, [=, this] { return Sim().score[0] + Sim().score[1] > Count; }, 2.f);
	Check(TEXT("level at zero goes to overtime"), [=, this] { slip::Match& M = Sim(); if (M.phase == Phase::Goal) M.Kickoff(); M.phase = Phase::Playing; M.score[0] = M.score[1] = 2; M.clock = .3; BallAt({0, 0, 0}); }, [=, this] { return Sim().overtime; }, 4.f);
	Check(TEXT("overtime clock counts up"), nullptr, [=, this] { return Sim().overtime && Sim().phase == Phase::Playing && Sim().clock > .5; }, 6.f);
	Check(TEXT("next goal ends the match with a result page"), [=, this] { Place({4300, 0, 0}, 0, 1700); BallAt({4600, 0, 0}, {1200, 0, 0}); }, [=, this] { return Sim().phase == Phase::Finished && On(ESlipPage::Result) && Sim().Winner() == 0; }, 7.f);
	Check(TEXT("play again starts a new match"), [=] { Click(TEXT("PLAY AGAIN")); }, [=, this] { return Sim().phase == Phase::Countdown && Sim().score[0] == 0 && On(ESlipPage::None); });
	Do([this] { Game->GoToMenu(); }, .5f);

}

void USlipAutotest::PlanEffects()
{
	SLIP_TEST_HELPERS
	Do([this] { Game->StartFreePlay(); if (Game->BallCam()) Game->ToggleBallCam(); }, .5f);
	TArray<FString> Names = ASlipFx::BurstNames();
	FString Extra; // -SlipFx=NS_Name tries one more effect
	if (FParse::Value(FCommandLine::Get(), TEXT("SlipFx="), Extra)) Names.Add(Extra);
	TArray<FString> Every{TEXT("NS_Boost"), TEXT("NS_TyreSmoke"), TEXT("NS_SpeedTrail"), TEXT("NS_BallTrail")};
	Every.Append(Names);
	for (const FString& Name : Every)
		Check(Name + TEXT(" is ready to run"), [=, this] { const FString P = ASlipFx::Problems(SlipUE::Asset<UNiagaraSystem>(TEXT("/Game/Effects/") + Name), false); Count = P.IsEmpty(); if (!Count) Report(TEXT("INFO ") + Name + TEXT(": ") + P.Left(700)); }, [this] { return Count == 1; }, .1f);
	for (const FString& Name : Names)
	{
		// Where they happen in play: right next to the car, the goal further away. Two pictures: early and a moment later.
		const bool bGoal = Name == TEXT("NS_Goal"), bFloor = Name == TEXT("NS_Dust") || Name == TEXT("NS_Pickup");
		auto Fire = [=, this] {
			LetGo(); Place({-600, 0, 0}, 0); BallAt({0, 4000, 0});
			Probe = Game->Effects()->Burst(Name, bGoal ? FVector(250, 0, 130) : FVector(-430, 60, bFloor ? 6 : 70), bGoal ? FVector::BackwardVector : bFloor ? FVector::UpVector : FVector(-.6, 0, .8), .9f, Name == TEXT("NS_Sparks") ? FLinearColor(1.f, .62f, .22f) : SlipStyle::Team(1));
		};
		Do([=, this] { Place({-600, 0, 0}, 0); }, .4f);
		Check(Name + TEXT(" shows particles"), Fire, [this] { return SlipStream::Particles(Probe) > 0; }, 1.f);
		Do(nullptr, .04f);
		Do([this, Name] { Shot(TEXT("fx_") + Name.RightChop(3)); }, bGoal ? .4f : .13f);
		Do([this, Name] { Shot(TEXT("fx_") + Name.RightChop(3) + TEXT("_late")); }, .1f);
		Check(TEXT("  and ends by itself"), nullptr, [this] { return !IsValid(Probe) || !Probe->IsActive(); }, 6.f);
	}
	using ECar = ASlipCar::EStream;
	auto Burning = [this](ECar Kind) { return Game->CarActor(0)->Particles(Kind); };
	Check(TEXT("nothing burns while the car stands still"), [=, this] { LetGo(); Place({-4500, 0, 0}, 0); }, [=, this] { return Since > .9f && !Burning(ECar::Jet) && !Burning(ECar::Tyre) && !Burning(ECar::Line); }, 2.f);
	Check(TEXT("boost flame"), [=, this] { Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, [=] { return Burning(ECar::Jet) > 25; }, 1.f);
	Check(TEXT("speed lines at full speed"), nullptr, [=] { return Burning(ECar::Line) > 10; }, 3.f);
	Do([this] { Shot(TEXT("fx_Boost")); }, .1f);
	Check(TEXT("flame and lines go out"), [=, this] { LetGo(); Key(EKeys::S, true); }, [=] { return !Burning(ECar::Jet) && !Burning(ECar::Line); }, 2.5f);
	Check(TEXT("tyre smoke in a powerslide"), [=, this] { LetGo(); Place({-3000, 1000, 0}, 0, 1500); Key(EKeys::W, true); Key(EKeys::D, true); Key(EKeys::LeftControl, true); }, [=, this] { return Since > .45f && Burning(ECar::Tyre) > 15; }, 1.5f);
	Do([this] { Shot(TEXT("fx_Smoke")); }, .1f);
	Check(TEXT("trail behind a fast ball"), [=, this] { LetGo(); Place({-1200, -600, 0}, 0); BallAt({-600, 700, 200}, {300, -2900, 350}); }, [this] { return Game->BallActor()->Particles() > 6; }, 1.f);
	Do([this] { Shot(TEXT("fx_Ball")); }, .1f);
}

void USlipAutotest::PlanSpeed()
{
	// Frame times from the very first match on, so that hitches from things seen for the first time show up as well.
	auto Measure = [this](const TCHAR* What, float Seconds, TFunction<void()> Start) {
		Do([this, Start] { if (Start) Start(); FrameTimes.Reset(); bMeasure = true; }, Seconds);
		Do([this, What] {
			bMeasure = false;
			FrameTimes.Sort();
			double Sum = 0;
			for (float T : FrameTimes) Sum += T;
			const int32 N = FMath::Max(1, FrameTimes.Num());
			Report(FString::Printf(TEXT("INFO %s at %dx%d: %.0f fps average, 1%% low %.0f fps, worst frame %.1f ms, %d of %d frames over 25 ms, %u shader pipelines still to compile"), What, GSystemResolution.ResX, GSystemResolution.ResY, N / Sum,
				1.f / FrameTimes[FMath::Clamp(N * 99 / 100, 0, N - 1)], FrameTimes.Last() * 1000.f, FrameTimes.FilterByPredicate([](float T) { return T > .025f; }).Num(), N, PipelineStateCache::NumActivePrecacheRequests()));
		});
	};
	Do(nullptr, 4.f);
	Measure(TEXT("first seconds of a 3v3 match"), 6.f, [this] { FSlipSetup S; S.TeamSize = 3; S.Skill = 2; Game->StartExhibition(S); });
	Measure(TEXT("3v3 match"), 15.f, nullptr);
	Checks.Add({TEXT("play goes on"), nullptr, [this] { return Game->Sim().phase == Phase::Playing; }, 8.f, true});
	Measure(TEXT("goal"), 2.5f, [this] { BallAt({4700, 0, 0}, {2500, 0, 0}); });
}

void USlipAutotest::ShotsMenus()
{
	auto Click = [this](const TCHAR* Label) { Game->MenuWidget()->Press(Label); };
	auto Take = [this](const TCHAR* Name) { Do([this, Name] { Shot(Name); }, .25f); };
	Do(nullptr, 6.f); Take(TEXT("01_menu"));
	Do([=] { Click(TEXT("EXHIBITION MATCH")); }, .6f); Take(TEXT("02_setup"));
	Do([this] { Game->MenuWidget()->Back(); }, .3f);
	Do([=] { Click(TEXT("GARAGE")); }, 2.f); Take(TEXT("03_garage"));
	Do([this] { USlipUserSettings::Get()->Car = 2; Game->GarageTeam(1); }, 1.f); Take(TEXT("04_garage_comet"));
	Do([this] { USlipUserSettings::Get()->Car = 1; Game->GarageTeam(0); }, 1.f); Take(TEXT("05_garage_brute"));
	Do([this] { USlipUserSettings::Get()->Car = 0; Game->GoToMenu(); }, .4f);
	Do([=] { Click(TEXT("SETTINGS")); }, .5f); Take(TEXT("06_video"));
	Do([=] { Click(TEXT(":CONTROLS")); }, .5f); Take(TEXT("07_controls"));
	Do([this] { USlipUserSettings::Get()->Car = 0; Game->GoToMenu(); }, .3f);
}

void USlipAutotest::ShotsPlay()
{
	auto Take = [this](const TCHAR* Name) { Do([this, Name] { Shot(Name); }, .25f); };
	Do(nullptr, 2.f);
	Do([this] { FSlipSetup S; S.TeamSize = 3; S.Team = 0; S.Skill = 1; Game->StartExhibition(S); }, 1.4f); Take(TEXT("08_countdown"));
	Do([this] { Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, 3.1f); Take(TEXT("09_kickoff"));
	Do([this] { LetGo(); }, 4.f); Take(TEXT("10_match"));
	Do([this] { Key(EKeys::Tab, true); }, .3f); Take(TEXT("11_table"));
	Do([this] { LetGo(); }, .1f);
	Do([this] { for (slip::CarState& C : Game->Sim().world.cars) { C.pos.x = -4000; C.vel = {}; } Place({3300, -300, 0}, .1, 2000); BallAt({4300, -150, 0}, {500, 60, 0}); Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, .25f); Take(TEXT("12_shot"));
	Checks.Add({TEXT("goal for the pictures"), nullptr, [this] { return Game->Sim().phase == Phase::Goal; }, 3.f, true});
	Do([this] { LetGo(); }, .12f); Take(TEXT("13_goal"));
	Do(nullptr, .4f); Take(TEXT("14_goal_later"));
	Do([this] { LetGo(); Game->StartFreePlay(); }, .5f);
	Do([this] { if (Game->BallCam()) Game->ToggleBallCam(); Place({-3800, 200, 0}, 0, 1500); BallAt({800, -700, 0}); Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, 1.1f); Take(TEXT("15_boost_carcam"));
	Do([this] { LetGo(); Place({0, 1800, 0}, UE_HALF_PI * .8, 1700); Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, 1.15f); Take(TEXT("16_wall"));
	Do([this] { LetGo(); if (!Game->BallCam()) Game->ToggleBallCam(); Place({1500, 0, 0}, 0, 1200); BallAt({2600, 100, 700}, {200, 0, 500}); }, .1f);
	Do([this] { Key(EKeys::SpaceBar, true); Key(EKeys::S, true); }, .35f);
	Do([this] { LetGo(); Key(EKeys::LeftShift, true); }, .45f); Take(TEXT("17_aerial"));
	Do([this] { LetGo(); Place({-1500, -500, 0}, .3, 1500); Key(EKeys::W, true); Key(EKeys::D, true); Key(EKeys::LeftControl, true); }, .55f); Take(TEXT("18_slide"));
	Do([this] { LetGo(); Game->PausePressed(); }, .5f); Take(TEXT("19_pause"));
	Do([this] { FSlipSetup S; S.TeamSize = 2; S.Team = 1; S.Skill = 0; Game->StartExhibition(S); Game->Skip(80.0); slip::Match& M = Game->Sim(); M.phase = Phase::Playing; M.score[1] = M.score[0] + 1; M.clock = .05; BallAt({0, 0, 0}); }, 1.6f); Take(TEXT("20_result"));
}
