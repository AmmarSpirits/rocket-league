#include "Settings/SlipUserSettings.h"

#include "Engine/Engine.h"

USlipUserSettings::USlipUserSettings() { SlipDefaults(); }
USlipUserSettings* USlipUserSettings::Get() { return CastChecked<USlipUserSettings>(GEngine->GetGameUserSettings()); }

void USlipUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	SlipDefaults();
}

void USlipUserSettings::FirstRun()
{
	if (bTuned) return;
	RunHardwareBenchmark();
	const int32 Level = FMath::Clamp(ScalabilityQuality.GetMinQualityLevel(), 0, 3);
	UE_LOG(LogSlip, Display, TEXT("first run: graphics level %d (CPU %.0f, GPU %.0f)"), Level, GetLastCPUBenchmarkResult(), GetLastGPUBenchmarkResult());
	SetOverallScalabilityLevel(Level);
	SetFrameRateLimit(240.f);
	bTuned = true;
	ApplySettings(false);
	SaveSettings();
}

void USlipUserSettings::DefaultVolumes() { MasterVolume = 1.f; EffectsVolume = 0.9f; MusicVolume = 0.55f; CrowdVolume = 0.6f; }

void USlipUserSettings::SlipDefaults()
{
	DefaultVolumes();
	CameraDistance = 300.f; CameraHeight = 118.f; CameraFov = 102.f; CameraStiffness = 0.55f; CameraShake = 0.6f; MouseSensitivity = 1.f;
	bStartInBallCamera = true;
	Keys.Empty();
	Car = Wheel = Paint = Accent = Trail = 0;
	LastTeamSize = 2; LastTeam = 0; LastSkill = 1;
}

const TArray<USlipUserSettings::FBinding>& USlipUserSettings::Bindings()
{
	static const TArray<FBinding> List{
		{"Forward", TEXT("Accelerate"), EKeys::W}, {"Back", TEXT("Brake / Reverse"), EKeys::S}, {"Left", TEXT("Steer left"), EKeys::A}, {"Right", TEXT("Steer right"), EKeys::D},
		{"Jump", TEXT("Jump / Double jump"), EKeys::SpaceBar}, {"Boost", TEXT("Rocket boost"), EKeys::LeftShift}, {"Slide", TEXT("Powerslide"), EKeys::LeftControl},
		{"RollLeft", TEXT("Air roll left"), EKeys::Q}, {"RollRight", TEXT("Air roll right"), EKeys::E}, {"BallCam", TEXT("Toggle ball camera"), EKeys::C},
		{"Scores", TEXT("Scoreboard"), EKeys::Tab}, {"ResetBall", TEXT("Reset ball (free play)"), EKeys::R}, {"PlaceBall", TEXT("Launch ball (free play)"), EKeys::F}};
	return List;
}

FKey USlipUserSettings::Key(FName Action) const
{
	if (const FName* Custom = Keys.Find(Action)) return FKey(*Custom);
	for (const FBinding& B : Bindings()) if (B.Name == Action) return B.Default;
	return EKeys::Invalid;
}

void USlipUserSettings::SetKey(FName Action, const FKey& NewKey)
{
	const FKey Old = Key(Action);
	for (const FBinding& B : Bindings()) if (B.Name != Action && Key(B.Name) == NewKey) Keys.Add(B.Name, Old.GetFName());
	Keys.Add(Action, NewKey.GetFName());
}
