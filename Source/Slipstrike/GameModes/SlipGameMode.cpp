#include "GameModes/SlipGameMode.h"

#include "Arena/SlipArena.h"
#include "Audio/SlipAudio.h"
#include "Ball/SlipBall.h"
#include "Blueprint/UserWidget.h"
#include "Effects/SlipFx.h"
#include "GameFramework/SpectatorPawn.h"
#include "GameModes/SlipAutotest.h"
#include "GameModes/SlipController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Settings/SlipUserSettings.h"
#include "UI/SlipHud.h"
#include "UI/SlipMenu.h"
#include "Vehicle/SlipCar.h"

static constexpr double Tick120 = 1.0 / 120.0;
static const TCHAR* BotNames[] = {TEXT("Nova"), TEXT("Rivet"), TEXT("Dash"), TEXT("Quill"), TEXT("Echo"), TEXT("Torque"), TEXT("Pixel"), TEXT("Moxie"), TEXT("Static"), TEXT("Juno"), TEXT("Clutch"), TEXT("Breeze")};

ASlipGameMode::ASlipGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PlayerControllerClass = ASlipController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
	CarClass = ASlipCar::StaticClass();
	BallClass = ASlipBall::StaticClass();
	ArenaClass = ASlipArena::StaticClass();
}

void ASlipGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// The Blueprint versions carry the visual settings; plain C++ classes are the fallback.
	auto Prefer = [](auto& Class, const TCHAR* Path) { if (UClass* Found = LoadClass<AActor>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) Class = Found; };
	Prefer(CarClass, TEXT("/Game/Blueprints/BP_Car.BP_Car_C"));
	Prefer(BallClass, TEXT("/Game/Blueprints/BP_Ball.BP_Ball_C"));
	Prefer(ArenaClass, TEXT("/Game/Blueprints/BP_Arena.BP_Arena_C"));
}

void ASlipGameMode::BeginPlay()
{
	Super::BeginPlay();
	UWorld* W = GetWorld();
	Arena = W->SpawnActor<ASlipArena>(ArenaClass);
	Ball = W->SpawnActor<ASlipBall>(BallClass);
	Fx = W->SpawnActor<ASlipFx>();
	Audio = W->SpawnActor<ASlipAudio>();
	Seed = uint64(FDateTime::Now().GetTicks());

	ASlipController* P = Driver();
	Hud = CreateWidget<USlipHud>(P);
	Hud->SetVisibility(ESlateVisibility::HitTestInvisible);
	Hud->AddToViewport(0);
	Menu = CreateWidget<USlipMenu>(P);
	Menu->AddToViewport(10);
	USlipUserSettings::Get()->FirstRun();
	bBallCam = USlipUserSettings::Get()->bStartInBallCamera;
	if (FParse::Param(FCommandLine::Get(), TEXT("SlipTest")))
	{
		Autotest = NewObject<USlipAutotest>(this);
		Autotest->Begin(this);
	}
	GoToMenu();
}

void ASlipGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Menu) Menu->SaveNow();
	Super::EndPlay(Reason);
}

ASlipController* ASlipGameMode::Driver() const { return Cast<ASlipController>(GetWorld()->GetFirstPlayerController()); }
static ASlipCameraManager* Camera(const ASlipGameMode* G) { const ASlipController* P = G->Driver(); return P ? Cast<ASlipCameraManager>(P->PlayerCameraManager) : nullptr; }

// --- Modes ------------------------------------------------------------------------------------------
void ASlipGameMode::Begin(const slip::MatchRules& Rules, bool bPlayer, int32 Skill)
{
	SetPaused(false);
	++Seed;
	Match.Start(Rules, Seed);
	Bots.Reset(Seed);
	Me = bPlayer ? (Rules.freePlay ? 0 : Current.Team * Rules.teamSize) : -1;
	FRandomStream Rand(int32(Seed & 0x7fffffff));
	TArray<int32> Names;
	for (int32 i = 0; i < UE_ARRAY_COUNT(BotNames); ++i) Names.Insert(i, Rand.RandRange(0, Names.Num()));
	Drivers.Reset();
	for (int32 i = 0; i < int32(Match.players.size()); ++i)
	{
		FSlipSeat D;
		D.Team = Match.players[i].team;
		D.bHuman = i == Me;
		D.Name = D.bHuman ? TEXT("You") : BotNames[Names[i % Names.Num()]];
		D.Look = {Rand.RandRange(0, 2), Rand.RandRange(0, 3), Rand.RandRange(0, 7), Rand.RandRange(0, 7), Rand.RandRange(0, 5)};
		if (D.bHuman) D.Look = USlipUserSettings::Get()->Look();
		else Bots.Add(i, slip::Skill(Skill));
		Drivers.Add(D);
	}
	while (Cars.Num() < Drivers.Num()) Cars.Add(GetWorld()->SpawnActor<ASlipCar>(CarClass));
	for (int32 i = 0; i < Cars.Num(); ++i)
	{
		Cars[i]->SetActorHiddenInGame(i >= Drivers.Num());
		Cars[i]->Effects(0.f, 0.f, 0.f, FVector::ZeroVector);
		if (i < Drivers.Num()) Cars[i]->SetLook(Drivers[i].Look, Drivers[i].Team);
	}
	Arena->ShowStage(false);
	Fx->Clear();
	Audio->SilenceCars();
	Ball->Neutral();
	Arena->SetPads(Match.pads);
	Owed = 0.0;
	Remember();
	Hud->NewMatch();
}

void ASlipGameMode::GoToMenu()
{
	Now = ESlipMode::Menu;
	slip::MatchRules R;
	R.teamSize = 2;
	Begin(R, false, 2); // an AI match plays behind the menu
	Menu->Open(ESlipPage::Main);
	Driver()->MenuMode(true);
	if (ASlipCameraManager* C = Camera(this)) C->SetView(ESlipView::Orbit, true);
}

void ASlipGameMode::StartExhibition(const FSlipSetup& NewSetup)
{
	Current = NewSetup;
	Now = ESlipMode::Exhibition;
	slip::MatchRules R;
	R.teamSize = FMath::Clamp(Current.TeamSize, 1, 3);
	Begin(R, true, Current.Skill);
	Menu->Close();
	Driver()->MenuMode(false);
	if (ASlipCameraManager* C = Camera(this)) C->SetView(ESlipView::Chase, true);
}

void ASlipGameMode::StartFreePlay()
{
	Now = ESlipMode::FreePlay;
	slip::MatchRules R;
	R.teamSize = 1;
	R.freePlay = true;
	R.startBoost = 100.0;
	R.goalPause = 1.6;
	Begin(R, true, 1);
	Menu->Close();
	Driver()->MenuMode(false);
	if (ASlipCameraManager* C = Camera(this)) C->SetView(ESlipView::Chase, true);
}

void ASlipGameMode::OpenGarage()
{
	Now = ESlipMode::Garage;
	slip::MatchRules R;
	R.freePlay = true;
	Begin(R, true, 1);
	Match.world.ballActive = false;
	Match.world.cars[0] = slip::CarState::Spawn({0, 0, 0}, 0.0, Match.world.carTuning);
	Arena->ShowStage(true);
	GarageSide = USlipUserSettings::Get()->LastTeam;
	Remember();
	RefreshLook();
	Driver()->MenuMode(true);
	if (ASlipCameraManager* C = Camera(this)) C->SetView(ESlipView::Garage, true);
}

void ASlipGameMode::RefreshLook() { if (Now == ESlipMode::Garage && Cars.Num()) Cars[0]->SetLook(USlipUserSettings::Get()->Look(), GarageSide); }
void ASlipGameMode::GarageTeam(int32 Team) { GarageSide = Team; RefreshLook(); }
void ASlipGameMode::Rematch() { if (Now == ESlipMode::FreePlay) StartFreePlay(); else StartExhibition(Current); }

void ASlipGameMode::Skip(double Seconds)
{
	const ESlipMode Was = Now;
	Fx->bOff = true;
	for (double T = 0; T < Seconds && Was == Now && Match.phase != slip::Phase::Finished; T += Tick120) StepOnce();
	Fx->bOff = false;
	Fx->Clear();
}

void ASlipGameMode::SetPaused(bool bNew)
{
	bPaused = bNew;
	UGameplayStatics::SetGamePaused(this, bNew);
	if (bNew && Audio) Audio->SilenceCars();
}

void ASlipGameMode::PausePressed()
{
	if (Now == ESlipMode::Menu || Now == ESlipMode::Garage || bPaused) { Menu->Back(); return; }
	if (Match.phase == slip::Phase::Finished) return;
	SetPaused(true);
	Menu->Open(ESlipPage::Pause);
	Driver()->MenuMode(true);
}
void ASlipGameMode::ToggleBallCam() { if (!bPaused && Me >= 0) { bBallCam = !bBallCam; Audio->PlayFlat(TEXT("ui_move"), .35f, bBallCam ? 1.15f : .9f); } }

void ASlipGameMode::ResetBallPressed()
{
	if (Now != ESlipMode::FreePlay || bPaused) return;
	// Straight ahead of the car, close enough to hit at once.
	const slip::CarState& C = Match.world.cars[0];
	slip::Vec3 At = C.pos + slip::Normalized(slip::Vec3(C.Forward().x, C.Forward().y, 0), {1, 0, 0}) * 900.0;
	At.x = slip::Clamp(At.x, -4600.0, 4600.0); At.y = slip::Clamp(At.y, -3100.0, 3100.0); At.z = 0;
	Match.ResetBall(At);
	if (Match.phase == slip::Phase::Goal) Match.Kickoff();
	BallBefore = SlipUE::V(Match.world.ball.pos);
	Ball->Neutral();
	Audio->PlayFlat(TEXT("ui_ok"), .4f);
}

void ASlipGameMode::LaunchBallPressed()
{
	if (Now != ESlipMode::FreePlay || bPaused || !Match.world.ballActive) return;
	// Aerial practice: a high ball that drops in front of the attacking goal.
	const slip::CarState& C = Match.world.cars[0];
	FRandomStream Rand(int32(Seed++ & 0x7fffffff));
	Match.ResetBall({slip::Clamp(C.pos.x + 900.0, -3500.0, 3000.0), slip::Clamp(C.pos.y + Rand.FRandRange(-900.f, 900.f), -2600.0, 2600.0), 60});
	Match.world.ball.vel = {Rand.FRandRange(350.f, 800.f), Rand.FRandRange(-250.f, 250.f), Rand.FRandRange(1150.f, 1400.f)};
	BallBefore = SlipUE::V(Match.world.ball.pos);
	Ball->Neutral();
	Audio->PlayFlat(TEXT("ui_ok"), .4f, 1.2f);
}

// --- Simulation -------------------------------------------------------------------------------------
void ASlipGameMode::Remember()
{
	Before.SetNum(int32(Match.world.cars.size()));
	for (int32 i = 0; i < Before.Num(); ++i) Before[i] = {SlipUE::V(Match.world.cars[i].pos), SlipUE::Q(Match.world.cars[i].rot)};
	BallBefore = SlipUE::V(Match.world.ball.pos);
}

void ASlipGameMode::StepOnce()
{
	Remember();
	if (Now == ESlipMode::Menu || Now == ESlipMode::Exhibition) Bots.Update(Match, Tick120);
	if (Me >= 0)
	{
		slip::CarInput In;
		if (Match.phase != slip::Phase::Finished && Now != ESlipMode::Garage)
			In = ForcedInput ? *ForcedInput : Driver()->Read(Match.world.cars[Me].Grounded());
		Match.world.inputs[Me] = In;
		if (Now == ESlipMode::FreePlay && bInfiniteBoost) Match.world.cars[Me].boost = 100.0;
	}
	if (Now == ESlipMode::Garage) { Match.world.Step(Tick120); return; }
	Match.Step(Tick120);
	HandleEvents();
}

void ASlipGameMode::HandleEvents()
{
	const slip::MatchEvents& E = Match.events;
	const slip::PhysicsWorld& W = Match.world;
	const bool bShow = Now != ESlipMode::Menu;
	Audio->World = bShow ? 1.f : .25f;
	ASlipCameraManager* Cam = Camera(this);
	auto Near = [&](int32 i) { return i == Me ? 1.f : .55f; };

	for (size_t i = 0; i < W.cars.size(); ++i)
	{
		const slip::CarEvents& C = W.carEvents[i];
		const FVector At = SlipUE::V(W.cars[i].pos), Up = SlipUE::V(W.cars[i].Up());
		const int32 k = int32(i);
		if (C.jump) { Audio->Play(TEXT("jump"), At, Near(k)); Fx->Dust(At - Up * 24, Up, .35f); }
		if (C.secondJump) Audio->Play(TEXT("double_jump"), At, Near(k));
		if (C.dodge) Audio->Play(TEXT("dodge"), At, Near(k));
		if (C.secondJump || C.dodge) for (const FVector& N : Cars[k]->Nozzles()) Fx->Sparks(N, -Up, .15f, SlipStyle::Trails()[Drivers[k].Look.Trail].Cool);
		if (C.landed && C.landSpeed > 180)
		{
			const float Hard = FMath::Clamp(float(C.landSpeed) / 1200.f, .1f, 1.f);
			Audio->Play(TEXT("land"), At, Near(k) * Hard);
			Fx->Dust(At - Up * 26, SlipUE::V(W.cars[i].ground), Hard);
			if (k == Me && Cam) Cam->Shake(Hard * .25f);
		}
		if (C.hullImpact > 260)
		{
			const float Hard = FMath::Clamp(float(C.hullImpact) / 1600.f, .12f, 1.f);
			Audio->Play(FString::Printf(TEXT("crash_%d"), FMath::RandRange(1, 3)), At, Near(k) * Hard * .8f);
			Fx->Sparks(SlipUE::V(C.hullPoint), SlipUE::V(C.hullNormal), Hard * .8f, FLinearColor(1.f, .62f, .22f));
			if (k == Me && Cam) Cam->Shake(Hard * .35f);
		}
	}
	for (const slip::ContactEvent& C : W.contacts)
	{
		const FVector At = SlipUE::V(C.point), N = SlipUE::V(C.normal);
		if (C.b < 0)
		{
			const float K = FMath::Clamp(float(C.speed) / 2800.f, 0.f, 1.f);
			Ball->Touched(Match.players[C.a].team, float(C.speed));
			if (C.speed > 90) Audio->Play(C.speed > 1700 ? TEXT("ball_slam") : C.speed > 600 ? TEXT("ball_hit") : TEXT("ball_soft"), At, FMath::Clamp(.25f + K, .2f, 1.f), FMath::FRandRange(.95f, 1.06f));
			if (C.speed > 350) Fx->BallHit(At, N, FMath::Max(.12f, K), SlipStyle::Team(Match.players[C.a].team));
			if (C.a == Me && Cam && C.speed > 700) Cam->Shake(K * .4f);
			// The crowd reacts to dangerous shots.
			const slip::BallState& B = W.ball;
			if (bShow && C.speed > 800 && FMath::Abs(B.pos.x + B.vel.x * 1.4) > 5400 && FMath::Abs(B.pos.y + B.vel.y * 1.4) < 1500 && NearMiss <= 0.f) { NearMiss = 4.f; Arena->Excite(.6f); Audio->PlayFlat(TEXT("crowd_ooh"), .5f); }
		}
		else if (C.speed > 180)
		{
			const float K = FMath::Clamp(float(C.speed) / 2600.f, .1f, 1.f);
			Audio->Play(FString::Printf(TEXT("crash_%d"), FMath::RandRange(1, 3)), At, .35f + .65f * K);
			Fx->Sparks(At, FVector::UpVector, K, FLinearColor(1.f, .7f, .3f));
			if ((C.a == Me || C.b == Me) && Cam) Cam->Shake(K * .6f);
		}
	}
	if (W.ballImpact.speed > 260)
	{
		const float K = FMath::Clamp(float(W.ballImpact.speed) / 2600.f, .08f, 1.f);
		Audio->Play(TEXT("ball_soft"), SlipUE::V(W.ball.pos), K, .85f);
		if (K > .35f) Fx->Dust(SlipUE::V(W.ballImpact.point), SlipUE::V(W.ballImpact.normal), K);
	}
	for (const auto& [Car, Pad] : E.pickups)
	{
		const slip::BoostPad& P = Match.pads[Pad];
		Arena->PadTaken(Pad);
		Fx->Pickup(SlipUE::V(P.pos), P.big);
		Audio->Play(P.big ? TEXT("pad_big") : TEXT("pad_small"), SlipUE::V(P.pos), Car == Me ? .8f : .3f);
	}
	if (E.countdown && bShow) { Audio->PlayFlat(TEXT("count"), .7f); Hud->Countdown(E.countdown); }
	if (E.countdown == int32(Match.rules.countdown)) { Remember(); Ball->Neutral(); if (Cam && bShow) Cam->SetView(ESlipView::Chase, true); }
	if (E.go && bShow) { Audio->PlayFlat(TEXT("go"), .8f); Hud->Countdown(0); }
	if (E.overtime && bShow) { Audio->PlayFlat(TEXT("overtime"), .9f); Hud->Overtime(); Arena->Excite(.8f); }
	if (E.goalTeam >= 0)
	{
		const FVector At = SlipUE::V(E.goalPos);
		Fx->Goal(At, SlipStyle::Team(E.goalTeam));
		Arena->Celebrate(E.goalTeam);
		if (bShow)
		{
			Audio->PlayFlat(TEXT("goal"), 1.f);
			Audio->PlayFlat(TEXT("crowd_cheer"), .8f);
			if (Now == ESlipMode::Exhibition) Hud->Goal(E.goalTeam, E.scorer, E.assister, float(E.goalSpeed));
			if (Cam) { Cam->Shake(FMath::Clamp(1.1f - FVector::Dist(At, ShownCar(FMath::Max(Me, 0))) / 9000.f, .25f, .9f)); if (Now == ESlipMode::Exhibition) Cam->SetView(ESlipView::Celebrate); }
		}
	}
	if (E.finished)
	{
		if (Now == ESlipMode::Menu) { GoToMenu(); return; }
		const bool bWon = Match.Winner() == Current.Team;
		Audio->PlayFlat(bWon ? TEXT("win") : TEXT("lose"), .9f);
		Audio->PlayFlat(TEXT("crowd_cheer"), .6f);
		Arena->Celebrate(FMath::Max(0, Match.Winner()));
		Menu->Open(ESlipPage::Result);
		Driver()->MenuMode(true);
	}
}

void ASlipGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Autotest) Autotest->Step(Dt);
	if (!Arena || Match.world.cars.empty()) return;
	NearMiss -= Dt;
	if (!bPaused)
	{
		// A long hitch slows the match down instead of letting it jump ahead.
		Owed = FMath::Min(Owed + Dt, Tick120 * MaxStepsPerFrame);
		const ESlipMode Was = Now;
		while (Owed >= Tick120 && Was == Now) { Owed -= Tick120; StepOnce(); }
	}
	ShowFrame(float(FMath::Clamp(Owed / Tick120, 0.0, 1.0)), bPaused ? 0.f : Dt);
	const bool bMenuMusic = Now == ESlipMode::Menu || Now == ESlipMode::Garage;
	const float Level = Match.phase == slip::Phase::Goal ? 1.f : .35f + .35f * FMath::Clamp(FMath::Abs(float(Match.world.ball.pos.x)) / 5400.f, 0.f, 1.f);
	Audio->Ambience(bPaused ? .1f : Level, bMenuMusic, !bMenuMusic && !bPaused, GetWorld()->GetRealTimeSeconds() > 0 ? FMath::Max(Dt, .001f) : 0.f);
	Board();
}

void ASlipGameMode::ShowFrame(float Alpha, float Dt)
{
	const slip::PhysicsWorld& W = Match.world;
	CarsShown.SetNum(int32(W.cars.size()));
	const bool bAudible = !bPaused && (Now == ESlipMode::Exhibition || Now == ESlipMode::FreePlay) && Match.phase != slip::Phase::Finished;
	for (int32 i = 0; i < CarsShown.Num(); ++i)
	{
		const slip::CarState& S = W.cars[i];
		const slip::CarInput& In = W.inputs[i];
		CarsShown[i] = FMath::Lerp(Before[i].At, SlipUE::V(S.pos), Alpha);
		const FQuat Facing = FQuat::Slerp(Before[i].Facing, SlipUE::Q(S.rot), Alpha);
		Cars[i]->Pose(CarsShown[i], Facing, S, In, W.carTuning, Dt);
		Audio->CarLoops(i, CarsShown[i], S, In, i == Me, bAudible);
		if (Dt <= 0.f) continue;
		const FVector Vel = SlipUE::V(S.vel);
		const bool bSlide = S.sliding && S.Grounded(), bLaunch = S.Grounded() && In.throttle > .8 && Vel.Size() < 500 && Vel.Size() > 20;
		Cars[i]->Effects(S.boosting && Match.phase != slip::Phase::Countdown ? 1.f : 0.f, bSlide ? 1.f : bLaunch ? .6f : 0.f, S.fast ? 1.f : 0.f, Vel);
	}
	BallShown = FMath::Lerp(BallBefore, SlipUE::V(W.ball.pos), Alpha);
	Ball->Pose(BallShown, W.ball, W.ballActive, Dt);

	const int32 Focus = FMath::Max(Me, 0);
	Arena->SetPads(Match.pads);
	Arena->SetFocus(W.ballActive ? BallShown : FVector(0, 0, -9999), Me >= 0 && Now != ESlipMode::Garage ? CarsShown[Focus] : FVector(0, 0, -9999));
	if (ASlipCameraManager* C = Camera(this))
	{
		const slip::CarState& S = W.cars[Focus];
		ASlipCameraManager::FSubject F;
		F.At = CarsShown[Focus]; F.Velocity = SlipUE::V(S.vel);
		F.Forward = Cars[Focus]->GetActorForwardVector(); F.Up = Cars[Focus]->GetActorUpVector(); F.Ground = SlipUE::V(S.ground);
		F.bGrounded = S.Grounded(); F.bFast = S.fast; F.bBoosting = S.boosting;
		C->Follow(F, BallShown, bBallCam && (W.ballActive || Match.phase == slip::Phase::Goal));
		if (!bPaused && Me >= 0)
		{
			FVector2D Look = Driver()->ReadLook();
			if (Now == ESlipMode::Garage && !Driver()->IsInputKeyDown(EKeys::LeftMouseButton) && !Driver()->UsingGamepad()) Look = FVector2D::ZeroVector;
			if (!Look.IsNearlyZero(.02)) C->Look(Look);
		}
	}
}

void ASlipGameMode::Board()
{
	BoardWait -= FMath::Max(GetWorld()->GetDeltaSeconds(), .001f);
	if (BoardWait > 0.f) return;
	BoardWait = .1f;
	FSlipBoard B;
	B.Score[0] = Match.score[0];
	B.Score[1] = Match.score[1];
	const int32 T = Match.overtime ? FMath::FloorToInt(Match.clock) : FMath::CeilToInt(Match.clock);
	if (Now == ESlipMode::FreePlay || Now == ESlipMode::Garage) { B.Clock = TEXT("FREE"); B.Line = TEXT("TRAINING"); }
	else
	{
		B.Clock = FString::Printf(TEXT("%s%d:%02d"), Match.overtime ? TEXT("+") : TEXT(""), T / 60, T % 60);
		B.Line = Match.phase == slip::Phase::Goal ? (Match.lastGoal == slip::Blue ? TEXT("BLUE SCORES") : TEXT("ORANGE SCORES")) : Match.phase == slip::Phase::Finished ? TEXT("FULL TIME") : Match.overtime ? TEXT("OVERTIME") : TEXT("SLIPSTRIKE");
	}
	Arena->ShowBoard(B);
}
