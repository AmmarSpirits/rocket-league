#include "UI/SlipHud.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameModes/SlipController.h"
#include "GameModes/SlipGameMode.h"
#include "Rendering/DrawElements.h"
#include "Settings/SlipUserSettings.h"
#include "UI/SlipUi.h"

using namespace SlipUi;

namespace
{
enum class EAlign : uint8 { Left, Centre, Right };

// Small painter so the layout below reads as coordinates on a 1080-high screen.
struct FPen
{
	const FGeometry& G;
	FSlateWindowElementList& Out;
	int32 Layer;
	float Alpha = 1.f;

	static FVector2f Size(const FString& S, const FSlateFontInfo& F) { return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F)); }
	FLinearColor Fade(FLinearColor C) const { C.A *= Alpha; return C; }

	void Box(float X, float Y, float W, float H, const FLinearColor& Fill, float Radius = 4.f, float Shear = 0.f, const FLinearColor& EdgeColour = FLinearColor::Transparent, float EdgeWidth = 0.f)
	{
		const FSlateBrush B = Panel(FLinearColor::White, Radius, Fade(EdgeColour), EdgeWidth);
		const FPaintGeometry P = G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y)), FSlateRenderTransform(FShear2f(-Shear, 0.f)), FVector2f(.5f, .5f));
		FSlateDrawElement::MakeBox(Out, Layer++, P, &B, ESlateDrawEffect::None, Fade(Fill));
	}
	FVector2f Text(float X, float Y, const FString& S, const FSlateFontInfo& F, const FLinearColor& C, EAlign A = EAlign::Left, float Scale = 1.f, bool bShadow = true)
	{
		const FVector2f Z = Size(S, F);
		const float Left = X - (A == EAlign::Centre ? Z.X * .5f : A == EAlign::Right ? Z.X : 0.f);
		auto Draw = [&](float Dx, float Dy, const FLinearColor& Pigment) {
			const FPaintGeometry P = G.ToPaintGeometry(Z, FSlateLayoutTransform(FVector2f(Left + Dx, Y + Dy)), FSlateRenderTransform(Scale), FVector2f(.5f, .5f));
			FSlateDrawElement::MakeText(Out, Layer, P, S, F, ESlateDrawEffect::None, Pigment);
		};
		if (bShadow) { Draw(2, 2, Fade(FLinearColor(0, 0, 0, .55f))); ++Layer; }
		Draw(0, 0, Fade(C));
		++Layer;
		return Z;
	}
	void Line(const TArray<FVector2f>& Points, const FLinearColor& C, float Thick) { FSlateDrawElement::MakeLines(Out, Layer++, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, Fade(C), true, Thick); }
	void Arc(const FVector2f& Mid, float R, float From, float To, const FLinearColor& C, float Thick)
	{
		TArray<FVector2f> P;
		const int32 N = FMath::Max(2, FMath::CeilToInt(FMath::Abs(To - From) / 4.f));
		for (int32 i = 0; i <= N; ++i) { const float A = FMath::DegreesToRadians(FMath::Lerp(From, To, float(i) / N)); P.Add(Mid + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
		Line(P, C, Thick);
	}
};
FString ClockText(double T, bool bOver) { const int32 S = bOver ? FMath::FloorToInt(T) : FMath::CeilToInt(T); return FString::Printf(TEXT("%s%d:%02d"), bOver ? TEXT("+") : TEXT(""), S / 60, S % 60); }
int32 Kph(double V) { return FMath::RoundToInt(V * .036 * 2.0); } // cars are half scale, so shown speed is doubled
}

const ASlipGameMode* USlipHud::Game() const { return GetWorld() ? GetWorld()->GetAuthGameMode<ASlipGameMode>() : nullptr; }

void USlipHud::NewMatch()
{
	Age = 99.f; Life = 0.f;
	LastScore[0] = LastScore[1] = 0;
	ScorePop[0] = ScorePop[1] = 0.f;
}

void USlipHud::Announce(const FString& Big, const FString& Small, const FLinearColor& Colour, float Seconds, bool bWide)
{
	Headline = Big; Detail = Small; Tint = Colour; Life = Seconds; Age = 0.f; bBand = bWide;
}
void USlipHud::Countdown(int32 N) { if (N > 0) Announce(FString::FromInt(N), FString(), Bright, .95f, false); else Announce(TEXT("GO!"), FString(), Gold, .8f, false); }
void USlipHud::Overtime() { Announce(TEXT("OVERTIME"), TEXT("NEXT GOAL WINS"), Gold, 2.6f, true); }

void USlipHud::Goal(int32 Team, int32 Scorer, int32 Assister, float Speed)
{
	const ASlipGameMode* G = Game();
	auto Name = [&](int32 i) { return G && G->Seats().IsValidIndex(i) ? G->Seats()[i].Name.ToUpper() : FString(); };
	FString Line = Scorer >= 0 ? Name(Scorer) : TEXT("OWN GOAL");
	Line += FString::Printf(TEXT("   %d KM/H"), Kph(Speed));
	if (Assister >= 0) Line += TEXT("   ASSIST ") + Name(Assister);
	Announce(TEXT("GOAL!"), Line, SlipStyle::Team(Team), 2.8f, true);
}

void USlipHud::NativeTick(const FGeometry& Geometry, float Dt)
{
	Super::NativeTick(Geometry, Dt);
	const ASlipGameMode* G = Game();
	if (!G) return;
	// NativePaint draws nothing outside a match. Hiding the widget would also stop this tick for good.
	if (G->IsPaused() || (G->Mode() != ESlipMode::Exhibition && G->Mode() != ESlipMode::FreePlay)) return;
	Clock += Dt;
	Age += Dt;
	for (int32 i = 0; i < 2; ++i)
	{
		ScorePop[i] = FMath::Max(0.f, ScorePop[i] - Dt * 1.4f);
		if (G->Sim().score[i] != LastScore[i]) { LastScore[i] = G->Sim().score[i]; ScorePop[i] = 1.f; }
	}
	if (G->PlayerIndex() >= 0)
	{
		const slip::CarState& C = G->Sim().world.cars[G->PlayerIndex()];
		BoostShown = FMath::FInterpTo(BoostShown, float(C.boost), Dt, 14.f);
		SpeedShown = FMath::FInterpTo(SpeedShown, float(slip::Length(C.vel)), Dt, 12.f);
		Rush = FMath::FInterpTo(Rush, C.fast ? 1.f : 0.f, Dt, 5.f);
	}
}

int32 USlipHud::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Cull, Out, Layer, Style, bEnabled);
	const ASlipGameMode* G = Game();
	if (!G || G->IsPaused() || (G->Mode() != ESlipMode::Exhibition && G->Mode() != ESlipMode::FreePlay)) return Layer;
	const slip::Match& M = G->Sim();
	const bool bMatch = G->Mode() == ESlipMode::Exhibition;
	const int32 Me = G->PlayerIndex();
	if (Me < 0 || M.phase == slip::Phase::Finished) return Layer;
	const slip::CarState& Car = M.world.cars[Me];
	const float W = Geometry.GetLocalSize().X, H = Geometry.GetLocalSize().Y, Cx = W * .5f;
	FPen P{Geometry, Out, Layer + 1};

	// --- Rush lines at full speed ---
	if (Rush > .02f)
	{
		FRandomStream R(int32(Clock * 24.f));
		for (int32 i = 0; i < 26; ++i)
		{
			const float A = R.FRandRange(0.f, UE_TWO_PI), Near = R.FRandRange(.62f, .80f), Len = R.FRandRange(.08f, .22f);
			const FVector2f Mid(Cx, H * .5f), Dir(FMath::Cos(A) * W * .62f, FMath::Sin(A) * H * .72f);
			P.Line({Mid + Dir * Near, Mid + Dir * (Near + Len)}, FLinearColor(.8f, .9f, 1.f, R.FRandRange(.05f, .20f) * Rush), R.FRandRange(1.f, 2.5f));
		}
	}

	// --- Name plates and ball pointer ---
	APlayerController* Pc = GetOwningPlayer();
	for (int32 i = 0; i < G->Seats().Num(); ++i)
	{
		if (i == Me) continue;
		FVector2D At;
		const FVector World = G->ShownCar(i) + FVector(0, 0, 105);
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Pc, World, At, true)) continue;
		const float Far = FVector::Dist(World, Pc->PlayerCameraManager->GetCameraLocation());
		P.Alpha = FMath::Clamp(1.25f - Far / 9000.f, .25f, 1.f);
		const FSlipSeat& S = G->Seats()[i];
		const FLinearColor C = FMath::Lerp(SlipStyle::Team(S.Team), FLinearColor::White, .25f);
		P.Text(At.X, At.Y - 24, S.Name.ToUpper(), Font(15, "Bold", 60), C, EAlign::Centre);
		if (S.Team == G->Seats()[Me].Team) { P.Box(At.X - 34, At.Y, 68, 6, FLinearColor(0, 0, 0, .6f), 3); P.Box(At.X - 33, At.Y + 1, FMath::Max(2.f, 66.f * float(M.world.cars[i].boost) / 100.f), 4, Gold, 2); }
		P.Alpha = 1.f;
	}
	if (!G->BallCam() && M.world.ballActive)
	{
		FVector CamAt; FRotator CamRot;
		Pc->GetPlayerViewPoint(CamAt, CamRot);
		const FVector L = CamRot.UnrotateVector(G->ShownBall() - CamAt);
		FVector2D At;
		const bool bSeen = L.X > 0 && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Pc, G->ShownBall(), At, true) && At.X > 60 && At.X < W - 60 && At.Y > 60 && At.Y < H - 60;
		if (!bSeen)
		{
			const FVector2f D = FVector2f(L.Y, L.X < 0 ? FMath::Max(.35f * FMath::Abs(float(L.Y)) + 200.f, -float(L.Z)) : -float(L.Z)).GetSafeNormal(), N(-D.Y, D.X);
			const FVector2f Tip = FVector2f(Cx, H * .5f) + FVector2f(D.X * (W * .5f - 150), D.Y * (H * .5f - 130));
			P.Line({Tip - D * 26 + N * 20, Tip, Tip - D * 26 - N * 20}, Bright, 6);
			P.Text(Tip.X - D.X * 58, Tip.Y - D.Y * 58 - 12, TEXT("BALL"), Font(15, "Bold", 80), Bright, EAlign::Centre);
		}
	}

	// --- Score and clock ---
	if (bMatch)
	{
		const bool bLast = !M.overtime && M.clock <= 10.0 && M.phase == slip::Phase::Playing;
		for (int32 i = 0; i < 2; ++i)
		{
			const float S = i ? 1.f : -1.f, X = i ? Cx + 92 : Cx - 92 - 150;
			const FLinearColor T = SlipStyle::Team(i);
			P.Box(X, 26, 150, 66, FLinearColor(T.R * .62f, T.G * .62f, T.B * .62f, .94f), 5, -S * .16f);
			P.Box(X + (i ? 142 : 0), 26, 8, 66, FMath::Lerp(T, FLinearColor::White, .35f), 3, -S * .16f);
			P.Text(Cx + S * 167, 24, FString::FromInt(M.score[i]), Font(42, "Bold"), FLinearColor::White, EAlign::Centre, 1.f + .7f * ScorePop[i]);
			P.Text(Cx + S * 262, 46, i == G->Seats()[Me].Team ? TEXT("YOU") : TEXT(""), Font(17, "Bold", 80), Bright, i ? EAlign::Left : EAlign::Right);
		}
		P.Box(Cx - 96, 20, 192, 78, Deep, 6, 0, bLast ? FLinearColor(1, .12f, .05f, .9f) : Edge, 1.5f);
		P.Text(Cx, 27, ClockText(M.clock, M.overtime), Font(40, "Bold", 20), bLast ? FLinearColor(1.f, .25f, .12f) : FLinearColor::White, EAlign::Centre, bLast ? 1.f + .08f * FMath::Max(0.f, FMath::Sin(Clock * 9.f)) : 1.f);
		if (M.overtime) { P.Box(Cx - 74, 104, 148, 30, FLinearColor(Gold.R * .8f, Gold.G * .7f, Gold.B, .95f), 4, .12f); P.Text(Cx, 106, TEXT("OVERTIME"), Font(17, "Bold", 120), FLinearColor(.03f, .02f, 0.f), EAlign::Centre, 1.f, false); }
	}
	else
	{
		P.Box(Cx - 120, 24, 240, 46, Deep, 6, .10f, Edge, 1.5f);
		P.Text(Cx, 29, TEXT("FREE PLAY"), Font(24, "Bold", 160), Bright, EAlign::Centre);
		const USlipUserSettings* S = USlipUserSettings::Get();
		const bool bPad = G->Driver() && G->Driver()->UsingGamepad();
		const TPair<FString, FString> Rows[] = {{bPad ? TEXT("D-PAD DOWN") : S->Key("ResetBall").GetDisplayName(false).ToString().ToUpper(), TEXT("Bring the ball in front of you")}, {bPad ? TEXT("D-PAD UP") : S->Key("PlaceBall").GetDisplayName(false).ToString().ToUpper(), TEXT("Launch a high ball for an aerial")}, {bPad ? TEXT("Y") : S->Key("BallCam").GetDisplayName(false).ToString().ToUpper(), TEXT("Ball camera on or off")}, {bPad ? TEXT("START") : TEXT("ESC"), TEXT("Pause, boost options")}};
		P.Box(34, H - 226, 412, 182, Ink, 8, 0, Edge, 1);
		P.Text(56, H - 216, TEXT("TRAINING"), Font(18, "Bold", 140), Cyan);
		for (int32 i = 0; i < 4; ++i)
		{
			P.Box(56, H - 180 + i * 32, 96, 26, FLinearColor(.05f, .09f, .18f, 1), 4, 0, Edge, 1);
			P.Text(104, H - 179 + i * 32, Rows[i].Key, Font(bPad ? 12 : 15, "Bold", 20), Bright, EAlign::Centre, 1.f, false);
			P.Text(166, H - 180 + i * 32, Rows[i].Value, Font(16), Bright);
		}
	}

	// --- Boost dial ---
	{
		const FVector2f Mid(W - 150, H - 152);
		const float B = BoostShown / 100.f, From = 135.f, Sweep = 270.f;
		const bool bFree = !bMatch && G->bInfiniteBoost;
		P.Box(Mid.X - 122, Mid.Y - 122, 244, 244, FLinearColor(.004f, .008f, .02f, .66f), 122);
		P.Arc(Mid, 98, From, From + Sweep, FLinearColor(.06f, .09f, .17f, .95f), 17);
		const FLinearColor Low(1.f, .16f, .03f), High(1.f, .74f, .16f);
		const int32 Bits = 27;
		for (int32 i = 0; i < Bits; ++i)
		{
			const float A = float(i) / Bits, E = float(i + 1) / Bits, Part = FMath::Clamp((B - A) / (E - A), 0.f, 1.f);
			if (Part > .02f) P.Arc(Mid, 98, From + Sweep * A + .7f, From + Sweep * (A + (E - A) * Part) - .7f, FMath::Lerp(Low, High, A) * (Car.boosting ? 1.35f + .25f * FMath::Sin(Clock * 40.f) : 1.f), 15);
		}
		P.Text(Mid.X, Mid.Y - 53, bFree ? FString(TEXT("MAX")) : FString::FromInt(FMath::RoundToInt(BoostShown)), Font(bFree ? 38 : 50, "Bold"), B < .13f && !bFree ? FLinearColor(1.f, .35f, .2f) : FLinearColor::White, EAlign::Centre);
		P.Text(Mid.X, Mid.Y + 23, TEXT("BOOST"), Font(14, "Bold", 200), Dim, EAlign::Centre);
		P.Text(Mid.X, Mid.Y + 74, FString::Printf(TEXT("%d KM/H"), Kph(SpeedShown)), Font(22, "Bold", 30), Car.fast ? Gold : Bright, EAlign::Centre);
	}
	// --- Camera pill ---
	if (bMatch)
	{
		P.Box(34, H - 78, 176, 38, Ink, 6, .10f, G->BallCam() ? Cyan : Edge, 1.5f);
		P.Text(122, H - 74, G->BallCam() ? TEXT("BALL CAM") : TEXT("CAR CAM"), Font(19, "Bold", 100), G->BallCam() ? Bright : Dim, EAlign::Centre);
	}

	// --- Announcements ---
	if (Age < Life)
	{
		const float In = FMath::Clamp(Age / .16f, 0.f, 1.f), Leave = FMath::Clamp((Life - Age) / .22f, 0.f, 1.f), Y = H * .30f;
		P.Alpha = FMath::Min(In, Leave);
		if (bBand)
		{
			const float Slide = (1.f - FMath::InterpEaseOut(0.f, 1.f, In, 3.f)) * -W * .25f;
			P.Box(-80 + Slide, Y - 18, W + 160, 178, FLinearColor(Tint.R * .30f, Tint.G * .30f, Tint.B * .30f, .82f), 0, .10f);
			P.Box(-80 - Slide, Y - 26, W + 160, 6, Tint, 0);
			P.Box(-80 - Slide, Y + 162, W + 160, 6, Tint, 0);
			P.Text(Cx + Slide * .3f, Y - 22, Headline, Font(92, "Italic", 60), FLinearColor::White, EAlign::Centre, 1.f + .5f * (1.f - In));
			P.Text(Cx - Slide * .3f, Y + 106, Detail, Font(28, "Bold", 90), Bright, EAlign::Centre);
		}
		else P.Text(Cx, Y - 40, Headline, Font(150, "Italic"), Tint, EAlign::Centre, 1.55f - .55f * FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Age / .28f, 0.f, 1.f), 3.f));
		P.Alpha = 1.f;
	}

	// --- Player table while the scoreboard key is held ---
	if (bMatch && G->Driver() && G->Driver()->ScoresHeld())
	{
		const int32 N = M.rules.teamSize;
		const float Bw = 860, Row = 46, Bh = 96 + 2 * (N * Row + 54), X = Cx - Bw / 2, Y0 = H * .5f - Bh / 2;
		P.Box(X, Y0, Bw, Bh, Deep, 10, 0, Edge, 1.5f);
		P.Text(X + 32, Y0 + 20, TEXT("SCOREBOARD"), Font(26, "Bold", 160), Bright);
		const float Cols[] = {X + 520, X + 640, X + 770};
		const TCHAR* Heads[] = {TEXT("GOALS"), TEXT("ASSISTS"), TEXT("TOUCHES")};
		for (int32 k = 0; k < 3; ++k) P.Text(Cols[k], Y0 + 28, Heads[k], Font(16, "Bold", 100), Dim, EAlign::Centre);
		float Y = Y0 + 74;
		for (int32 Team = 0; Team < 2; ++Team)
		{
			const FLinearColor T = SlipStyle::Team(Team);
			P.Box(X + 20, Y, Bw - 40, 42, FLinearColor(T.R * .45f, T.G * .45f, T.B * .45f, .95f), 5);
			P.Text(X + 38, Y + 6, Team ? TEXT("ORANGE") : TEXT("BLUE"), Font(22, "Bold", 140), FLinearColor::White);
			P.Text(X + Bw - 44, Y + 2, FString::FromInt(M.score[Team]), Font(27, "Bold"), FLinearColor::White, EAlign::Right);
			Y += 48;
			for (int32 i = 0; i < G->Seats().Num(); ++i)
			{
				const FSlipSeat& S = G->Seats()[i];
				if (S.Team != Team) continue;
				if (S.bHuman) P.Box(X + 20, Y, Bw - 40, Row - 4, FLinearColor(.08f, .14f, .28f, .9f), 4);
				P.Text(X + 38, Y + 8, S.Name, Font(20, S.bHuman ? "Bold" : "SemiBold", 20), Bright);
				const int32 V[] = {M.players[i].goals, M.players[i].assists, M.players[i].touches};
				for (int32 k = 0; k < 3; ++k) P.Text(Cols[k], Y + 8, FString::FromInt(V[k]), Font(20, "Bold"), Bright, EAlign::Centre);
				Y += Row;
			}
			Y += 6;
		}
	}
	return P.Layer;
}
