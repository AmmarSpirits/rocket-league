#include "UI/SlipMenu.h"

#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "GameModes/SlipController.h"
#include "GameModes/SlipGameMode.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Settings/SlipUserSettings.h"
#include "UI/SlipUi.h"

using namespace SlipUi;

static USlipUserSettings* Prefs() { return USlipUserSettings::Get(); }
ASlipGameMode* USlipMenu::Game() const { return GetWorld()->GetAuthGameMode<ASlipGameMode>(); }

void USlipMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	SetIsFocusable(true);
}

void USlipMenu::Open(ESlipPage NewPage)
{
	if (NewPage == ESlipPage::Settings && Now != ESlipPage::Settings) ReturnTo = Now;
	Now = NewPage;
	Tab = FocusIndex = 0;
	Waiting = NAME_None;
	Age = 0.f;
	LastMouse = FSlateApplication::Get().GetCursorPos();
	const USlipUserSettings* S = Prefs();
	Draft.TeamSize = S->LastTeamSize; Draft.Team = S->LastTeam; Draft.Skill = S->LastSkill;
	GarageSide = S->LastTeam;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Rebuild();
}

void USlipMenu::Close()
{
	Now = ESlipPage::None;
	Root->ClearChildren();
	Buttons.Reset();
	Labels.Reset();
	SetVisibility(ESlateVisibility::Collapsed);
	SaveNow();
}

void USlipMenu::SaveNow()
{
	if (!bSave) return;
	bSave = false;
	Prefs()->SaveSettings();
}

void USlipMenu::Back()
{
	if (Waiting != NAME_None) { Waiting = NAME_None; bRebuild = true; return; }
	SlipUi::Click(this, TEXT("ui_back"));
	switch (Now)
	{
	case ESlipPage::Exhibition: Open(ESlipPage::Main); break;
	case ESlipPage::Garage: Game()->GoToMenu(); break;
	case ESlipPage::Settings: { const ESlipPage To = ReturnTo; Open(To); break; }
	case ESlipPage::Pause: Close(); Game()->SetPaused(false); Game()->Driver()->MenuMode(false); break;
	default: break;
	}
	SaveNow();
}

bool USlipMenu::Press(const FString& Words)
{
	for (int32 i = 0; i < Labels.Num(); ++i)
		if (Labels[i] == Words && Buttons.IsValidIndex(i)) { Buttons[i]->OnClicked.Broadcast(); return true; }
	return false;
}

FString USlipMenu::Focused() const
{
	for (int32 i = 0; i < Buttons.Num(); ++i) if (Buttons[i]->HasKeyboardFocus() && Labels.IsValidIndex(i)) return Labels[i];
	return FString();
}

void USlipMenu::NativeTick(const FGeometry& Geometry, float Dt)
{
	Super::NativeTick(Geometry, Dt);
	if (Now == ESlipPage::None) return;
	Age += Dt;
	Hush -= Dt;
	if (bRebuild) { bRebuild = false; Rebuild(); }
	// Mouse and keys share one marker: it goes to the button the pointer has just moved onto, or to wherever the keys take it.
	const FVector2D Mouse = FSlateApplication::Get().GetCursorPos();
	const bool bMoved = !Mouse.Equals(LastMouse, .5);
	LastMouse = Mouse;
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		if (bMoved && Waiting == NAME_None && Buttons[i]->IsHovered() && Buttons[i]->GetIsEnabled() && !Buttons[i]->HasKeyboardFocus()) Buttons[i]->SetKeyboardFocus();
		Buttons[i]->Refresh(Hush > 0.f);
		if (Buttons[i]->HasKeyboardFocus()) FocusIndex = i;
	}
	Root->SetRenderOpacity(FMath::Clamp(Age / .18f, 0.f, 1.f));
	// Keep something focused so a gamepad or the arrow keys always work.
	if (Buttons.Num() && Waiting == NAME_None && !HasFocusedDescendants()) Buttons[FMath::Clamp(FocusIndex, 0, Buttons.Num() - 1)]->SetKeyboardFocus();
}

FReply USlipMenu::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey K = Event.GetKey();
	if (Waiting != NAME_None) { Captured(K); return FReply::Handled(); }
	if (K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right || (K == EKeys::Gamepad_Special_Right && Now == ESlipPage::Pause)) { Back(); return FReply::Handled(); }
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply USlipMenu::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Waiting != NAME_None) { Captured(Event.GetEffectingButton()); return FReply::Handled(); }
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

void USlipMenu::Captured(const FKey& Key)
{
	const FName Action = Waiting;
	Waiting = NAME_None;
	bRebuild = true;
	if (Key == EKeys::Escape || Key.IsGamepadKey()) return;
	Prefs()->SetKey(Action, Key);
	Game()->Driver()->ApplyBindings();
	SlipUi::Click(this, TEXT("ui_ok"));
	SaveSoon();
}

// --- Building blocks --------------------------------------------------------------------------------
void USlipMenu::Rebuild()
{
	Hush = .15f;
	Root->ClearChildren();
	Buttons.Reset();
	Labels.Reset();
	switch (Now)
	{
	case ESlipPage::Main: BuildMain(); break;
	case ESlipPage::Exhibition: BuildExhibition(); break;
	case ESlipPage::Garage: BuildGarage(); break;
	case ESlipPage::Settings: BuildSettings(); break;
	case ESlipPage::Pause: BuildPause(); break;
	case ESlipPage::Result: BuildResult(); break;
	default: break;
	}
	if (Buttons.Num()) Buttons[FMath::Clamp(FocusIndex, 0, Buttons.Num() - 1)]->SetKeyboardFocus();
}

void USlipMenu::Shade(float Strength, bool bLeftOnly)
{
	UImage* I = WidgetTree->ConstructWidget<UImage>();
	I->SetBrush(Panel(FLinearColor(.003f, .006f, .016f, Strength), 0.f));
	I->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* S = Root->AddChildToCanvas(I);
	S->SetAnchors(bLeftOnly ? FAnchors(0, 0, 0, 1) : FAnchors(0, 0, 1, 1));
	S->SetOffsets(bLeftOnly ? FMargin(-90, -40, 810, -40) : FMargin(-20));
	if (bLeftOnly) I->SetRenderShear(FVector2D(-7, 0));
}

UVerticalBox* USlipMenu::Column(float X, float Y, float Width, bool bCentred)
{
	USizeBox* Sized = WidgetTree->ConstructWidget<USizeBox>();
	Sized->SetWidthOverride(Width);
	UVerticalBox* V = WidgetTree->ConstructWidget<UVerticalBox>();
	Sized->AddChild(V);
	UCanvasPanelSlot* S = Root->AddChildToCanvas(Sized);
	S->SetAutoSize(true);
	S->SetAnchors(bCentred ? FAnchors(.5f, .5f) : FAnchors(0, 0));
	S->SetAlignment(bCentred ? FVector2D(.5, .5) : FVector2D(0, 0));
	S->SetPosition(FVector2D(X, Y));
	// Up from the first button goes to the last and back. This only takes effect on a widget that is already on screen.
	for (const EUINavigation Way : {EUINavigation::Up, EUINavigation::Down}) V->SetNavigationRuleBase(Way, EUINavigationRule::Wrap);
	return V;
}

void USlipMenu::Title(UVerticalBox* In, const FString& Words, const FString& Small)
{
	In->AddChildToVerticalBox(Text(WidgetTree, Words, 58, FLinearColor::White, "Italic", 40));
	UVerticalBoxSlot* S = In->AddChildToVerticalBox(Text(WidgetTree, Small, 19, Dim, "SemiBold", 60));
	S->SetPadding(FMargin(3, -4, 0, 24));
}

USlipButton* USlipMenu::Add(UVerticalBox* In, const FString& Words, TFunction<void()> Do, float Size, const FLinearColor& Tint)
{
	USlipButton* B = WidgetTree->ConstructWidget<USlipButton>();
	B->Setup(WidgetTree, Words, Size, MoveTemp(Do), Tint);
	UVerticalBoxSlot* S = In->AddChildToVerticalBox(B);
	S->SetPadding(FMargin(0, 5));
	S->SetHorizontalAlignment(HAlign_Fill);
	Buttons.Add(B);
	Labels.Add(Words);
	return B;
}

void USlipMenu::Choice(UVerticalBox* In, const FString& Name, const TArray<FString>& Options, int32 Current, TFunction<void(int32)> Pick, float LabelWidth)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	USizeBox* L = WidgetTree->ConstructWidget<USizeBox>();
	L->SetWidthOverride(LabelWidth);
	L->AddChild(Text(WidgetTree, Name, 20, Dim, "Bold", 60));
	Row->AddChildToHorizontalBox(L)->SetVerticalAlignment(VAlign_Center);
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		USlipButton* B = WidgetTree->ConstructWidget<USlipButton>();
		B->Setup(WidgetTree, Options[i], 19, [this, Pick, i] { FocusIndex = Buttons.IndexOfByPredicate([](const USlipButton* X) { return X->HasKeyboardFocus(); }); Pick(i); bRebuild = true; }, Cyan, true);
		B->SetPicked(i == Current);
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(B);
		S->SetPadding(FMargin(0, 0, 8, 0));
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Buttons.Add(B);
		Labels.Add(Name + TEXT(":") + Options[i]);
	}
	In->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 7));
}

void USlipMenu::Slide(UVerticalBox* In, const FString& Name, float Min, float Max, float Value, float Step, TFunction<FString(float)> Show, TFunction<void(float)> Set)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	USizeBox* L = WidgetTree->ConstructWidget<USizeBox>();
	L->SetWidthOverride(250);
	L->AddChild(Text(WidgetTree, Name, 20, Dim, "Bold", 60));
	Row->AddChildToHorizontalBox(L)->SetVerticalAlignment(VAlign_Center);
	UTextBlock* Out = Text(WidgetTree, Show(Value), 20, Bright, "Bold");
	USlipSlider* Bar = WidgetTree->ConstructWidget<USlipSlider>();
	Bar->Setup(Min, Max, Value, Step, [this, Out, Show, Set](float V) { Out->SetText(FText::FromString(Show(V))); Set(V); SaveSoon(); });
	UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Bar);
	S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	S->SetVerticalAlignment(VAlign_Center);
	USizeBox* R = WidgetTree->ConstructWidget<USizeBox>();
	R->SetWidthOverride(110);
	R->AddChild(Out);
	UHorizontalBoxSlot* Rs = Row->AddChildToHorizontalBox(R);
	Rs->SetPadding(FMargin(20, 0, 0, 0));
	Rs->SetVerticalAlignment(VAlign_Center);
	In->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 11));
}

void USlipMenu::Stepper(UVerticalBox* In, const FString& Name, const TArray<FString>& Options, int32 Current, TFunction<void(int32)> Pick)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	USizeBox* L = WidgetTree->ConstructWidget<USizeBox>();
	L->SetWidthOverride(250);
	L->AddChild(Text(WidgetTree, Name, 20, Dim, "Bold", 60));
	Row->AddChildToHorizontalBox(L)->SetVerticalAlignment(VAlign_Center);
	auto Arrow = [&](const TCHAR* Sign, int32 To)
	{
		USlipButton* B = WidgetTree->ConstructWidget<USlipButton>();
		B->Setup(WidgetTree, Sign, 19, [this, Pick, To] { FocusIndex = Buttons.IndexOfByPredicate([](const USlipButton* X) { return X->HasKeyboardFocus(); }); Pick(To); bRebuild = true; }, Cyan, true);
		B->SetIsEnabled(Options.IsValidIndex(To));
		USizeBox* S = WidgetTree->ConstructWidget<USizeBox>();
		S->SetWidthOverride(90);
		S->AddChild(B);
		Row->AddChildToHorizontalBox(S);
		Buttons.Add(B);
		Labels.Add(Name + TEXT(":") + Sign);
	};
	Arrow(TEXT("<"), Current - 1);
	UTextBlock* Value = Text(WidgetTree, Options.IsValidIndex(Current) ? Options[Current] : TEXT("-"), 21, Bright, "Bold", 20);
	UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Value);
	S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	S->SetHorizontalAlignment(HAlign_Center);
	S->SetVerticalAlignment(VAlign_Center);
	Arrow(TEXT(">"), Current + 1);
	In->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 7));
}

void USlipMenu::Swatches(UVerticalBox* In, const FString& Name, const TArray<FLinearColor>& Colours, int32 Current, TFunction<void(int32)> Pick)
{
	In->AddChildToVerticalBox(Text(WidgetTree, Name, 18, Dim, "Bold", 80))->SetPadding(FMargin(0, 9, 0, 4));
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (int32 i = 0; i < Colours.Num(); ++i)
	{
		USlipButton* B = WidgetTree->ConstructWidget<USlipButton>();
		B->Setup(WidgetTree, TEXT(" "), 20, [this, Pick, i] { FocusIndex = Buttons.IndexOfByPredicate([](const USlipButton* X) { return X->HasKeyboardFocus(); }); Pick(i); bRebuild = true; }, FLinearColor::White, true);
		B->SetFill(Colours[i]);
		B->SetPicked(i == Current);
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(B);
		S->SetPadding(FMargin(0, 0, 8, 0));
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Buttons.Add(B);
		Labels.Add(FString::Printf(TEXT("%s:%d"), *Name, i));
	}
	In->AddChildToVerticalBox(Row);
}

// --- Pages ------------------------------------------------------------------------------------------
void USlipMenu::BuildMain()
{
	Shade(.80f, true);
	UVerticalBox* V = Column(92, 96, 470);
	V->AddChildToVerticalBox(Text(WidgetTree, TEXT("SLIPSTRIKE"), 104, FLinearColor::White, "Italic", 30));
	UTextBlock* Tag = Text(WidgetTree, TEXT("ROCKET CARS. ONE BALL. TWO GOALS."), 20, Cyan, "Bold", 130);
	V->AddChildToVerticalBox(Tag)->SetPadding(FMargin(6, -12, 0, 52));
	Add(V, TEXT("PLAY"), [this] { Game()->StartExhibition(Draft); }, 38, Gold);
	Add(V, TEXT("EXHIBITION MATCH"), [this] { Open(ESlipPage::Exhibition); }, 26);
	Add(V, TEXT("TRAINING"), [this] { Game()->StartFreePlay(); }, 26);
	Add(V, TEXT("GARAGE"), [this] { Game()->OpenGarage(); Open(ESlipPage::Garage); }, 26);
	Add(V, TEXT("SETTINGS"), [this] { Open(ESlipPage::Settings); }, 26);
	Add(V, TEXT("EXIT GAME"), [this] { UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); }, 26, FLinearColor(1.f, .25f, .15f));
	static const TCHAR* Skills[] = {TEXT("EASY"), TEXT("NORMAL"), TEXT("HARD")};
	UTextBlock* Hint = Text(WidgetTree, FString::Printf(TEXT("Play starts a %dv%d match on %s, on the %s team"), Draft.TeamSize, Draft.TeamSize, Skills[FMath::Clamp(Draft.Skill, 0, 2)], Draft.Team ? TEXT("orange") : TEXT("blue")), 17, Dim);
	V->AddChildToVerticalBox(Hint)->SetPadding(FMargin(4, 20, 0, 0));
}

void USlipMenu::BuildExhibition()
{
	Shade(.80f, true);
	UVerticalBox* V = Column(92, 130, 540);
	Title(V, TEXT("EXHIBITION"), TEXT("Five-minute match against computer drivers"));
	auto Keep = [this] { USlipUserSettings* S = Prefs(); S->LastTeamSize = Draft.TeamSize; S->LastTeam = Draft.Team; S->LastSkill = Draft.Skill; SaveSoon(); };
	Choice(V, TEXT("PLAYERS"), {TEXT("1V1"), TEXT("2V2"), TEXT("3V3")}, Draft.TeamSize - 1, [this, Keep](int32 i) { Draft.TeamSize = i + 1; Keep(); }, 170);
	Choice(V, TEXT("DIFFICULTY"), {TEXT("EASY"), TEXT("NORMAL"), TEXT("HARD")}, Draft.Skill, [this, Keep](int32 i) { Draft.Skill = i; Keep(); }, 170);
	Choice(V, TEXT("TEAM"), {TEXT("BLUE"), TEXT("ORANGE")}, Draft.Team, [this, Keep](int32 i) { Draft.Team = i; Keep(); }, 170);
	V->AddChildToVerticalBox(Text(WidgetTree, TEXT(" "), 10));
	Add(V, TEXT("START MATCH"), [this] { Game()->StartExhibition(Draft); }, 32, Gold);
	Add(V, TEXT("BACK"), [this] { Back(); }, 22);
	if (!FocusIndex) FocusIndex = Buttons.Num() - 2;
}

void USlipMenu::BuildGarage()
{
	Shade(.80f, true);
	UVerticalBox* V = Column(92, 74, 560);
	Title(V, TEXT("GARAGE"), TEXT("Drag with the mouse to turn the car"));
	USlipUserSettings* S = Prefs();
	auto Names = [](const TArray<const TCHAR*>& From) { TArray<FString> Out; for (const TCHAR* N : From) Out.Add(FString(N).ToUpper()); return Out; };
	auto Set = [this](int32& Field, int32 V2) { Field = V2; SaveSoon(); Game()->RefreshLook(); };
	Choice(V, TEXT("CAR"), Names(SlipStyle::Cars()), S->Car, [=, this](int32 i) { Set(Prefs()->Car, i); }, 120);
	Choice(V, TEXT("WHEELS"), Names(SlipStyle::Wheels()), S->Wheel, [=, this](int32 i) { Set(Prefs()->Wheel, i); }, 120);
	Choice(V, TEXT("TEAM"), {TEXT("BLUE"), TEXT("ORANGE")}, GarageSide, [this](int32 i) { GarageSide = i; Game()->GarageTeam(i); }, 120);
	TArray<FLinearColor> P, A, T;
	for (const auto& C : SlipStyle::Paints(GarageSide)) P.Add(C.Colour);
	for (const auto& C : SlipStyle::Accents()) A.Add(C.Colour);
	for (const auto& C : SlipStyle::Trails()) T.Add(FMath::Lerp(C.Cool, C.Hot, .25f));
	Swatches(V, FString::Printf(TEXT("PAINT   %s"), *FString(SlipStyle::Paints(GarageSide)[S->Paint].Name).ToUpper()), P, S->Paint, [=, this](int32 i) { Set(Prefs()->Paint, i); });
	Swatches(V, FString::Printf(TEXT("ACCENT   %s"), *FString(SlipStyle::Accents()[S->Accent].Name).ToUpper()), A, S->Accent, [=, this](int32 i) { Set(Prefs()->Accent, i); });
	Swatches(V, FString::Printf(TEXT("BOOST TRAIL   %s"), *FString(SlipStyle::Trails()[S->Trail].Name).ToUpper()), T, S->Trail, [=, this](int32 i) { Set(Prefs()->Trail, i); });
	V->AddChildToVerticalBox(Text(WidgetTree, TEXT(" "), 10));
	Add(V, TEXT("DONE"), [this] { Back(); }, 26, Gold);
}

void USlipMenu::BuildSettings()
{
	Shade(.86f, false);
	UVerticalBox* V = Column(0, 0, 1080, true);
	Title(V, TEXT("SETTINGS"), TEXT("Changes are saved automatically"));
	USlipUserSettings* S = Prefs();
	Choice(V, TEXT(""), {TEXT("VIDEO"), TEXT("AUDIO"), TEXT("CAMERA"), TEXT("CONTROLS")}, Tab, [this](int32 i) { Tab = i; }, 1);
	V->AddChildToVerticalBox(Text(WidgetTree, TEXT(" "), 8));
	auto Percent = [](float X) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(X * 100)); };
	auto Whole = [](float X) { return FString::Printf(TEXT("%d"), FMath::RoundToInt(X)); };
	auto Apply = [this] { Prefs()->ApplySettings(false); SaveSoon(); };
	if (Tab == 0)
	{
		const int32 Level = S->GetOverallScalabilityLevel();
		Choice(V, TEXT("GRAPHICS QUALITY"), {TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC"), TEXT("CINEMATIC")}, Level, [Apply](int32 i) { Prefs()->SetOverallScalabilityLevel(i); Apply(); });
		const EWindowMode::Type Mode = S->GetFullscreenMode();
		Choice(V, TEXT("DISPLAY MODE"), {TEXT("FULLSCREEN"), TEXT("BORDERLESS"), TEXT("WINDOWED")}, int32(Mode), [Apply](int32 i) {
			USlipUserSettings* P = Prefs();
			P->SetFullscreenMode(EWindowMode::Type(i));
			P->SetScreenResolution(i == 2 ? FIntPoint(1600, 900) : P->GetDesktopResolution());
			Apply(); });
		TArray<FIntPoint> All;
		if (Mode == EWindowMode::Windowed) UKismetSystemLibrary::GetConvenientWindowedResolutions(All);
		else if (Mode == EWindowMode::Fullscreen) UKismetSystemLibrary::GetSupportedFullscreenResolutions(All);
		// Borderless always fills the desktop, so there is nothing to choose.
		const FIntPoint Cur = Mode == EWindowMode::WindowedFullscreen ? S->GetDesktopResolution() : S->GetScreenResolution();
		All.AddUnique(Cur);
		All.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		TArray<FString> Words;
		for (const FIntPoint& P : All) Words.Add(FString::Printf(TEXT("%d x %d"), P.X, P.Y));
		Stepper(V, TEXT("RESOLUTION"), Words, All.IndexOfByKey(Cur), [Apply, All](int32 i) { Prefs()->SetScreenResolution(All[i]); Apply(); });
		Choice(V, TEXT("VSYNC"), {TEXT("OFF"), TEXT("ON")}, S->IsVSyncEnabled() ? 1 : 0, [Apply](int32 i) { Prefs()->SetVSyncEnabled(i == 1); Apply(); });
		static const float Limits[] = {60, 120, 144, 240, 0};
		int32 L = 4;
		for (int32 i = 0; i < 5; ++i) if (FMath::IsNearlyEqual(S->GetFrameRateLimit(), Limits[i], .5f)) L = i;
		Choice(V, TEXT("FRAME RATE LIMIT"), {TEXT("60"), TEXT("120"), TEXT("144"), TEXT("240"), TEXT("NONE")}, L, [Apply](int32 i) { Prefs()->SetFrameRateLimit(Limits[i]); Apply(); });
	}
	else if (Tab == 1)
	{
		Slide(V, TEXT("MASTER VOLUME"), 0, 1, S->MasterVolume, .05f, Percent, [](float X) { Prefs()->MasterVolume = X; });
		Slide(V, TEXT("EFFECTS"), 0, 1, S->EffectsVolume, .05f, Percent, [](float X) { Prefs()->EffectsVolume = X; });
		Slide(V, TEXT("MUSIC"), 0, 1, S->MusicVolume, .05f, Percent, [](float X) { Prefs()->MusicVolume = X; });
		Slide(V, TEXT("CROWD"), 0, 1, S->CrowdVolume, .05f, Percent, [](float X) { Prefs()->CrowdVolume = X; });
	}
	else if (Tab == 2)
	{
		Slide(V, TEXT("DISTANCE"), 200, 460, S->CameraDistance, 10, Whole, [](float X) { Prefs()->CameraDistance = X; });
		Slide(V, TEXT("HEIGHT"), 60, 200, S->CameraHeight, 5, Whole, [](float X) { Prefs()->CameraHeight = X; });
		Slide(V, TEXT("FIELD OF VIEW"), 80, 112, S->CameraFov, 1, Whole, [](float X) { Prefs()->CameraFov = X; });
		Slide(V, TEXT("STIFFNESS"), 0, 1, S->CameraStiffness, .05f, Percent, [](float X) { Prefs()->CameraStiffness = X; });
		Slide(V, TEXT("SHAKE"), 0, 1, S->CameraShake, .05f, Percent, [](float X) { Prefs()->CameraShake = X; });
		Choice(V, TEXT("START MATCHES IN"), {TEXT("BALL CAMERA"), TEXT("CAR CAMERA")}, S->bStartInBallCamera ? 0 : 1, [this](int32 i) { Prefs()->bStartInBallCamera = i == 0; SaveSoon(); });
	}
	else
	{
		Slide(V, TEXT("MOUSE SENSITIVITY"), .2f, 3, S->MouseSensitivity, .1f, [](float X) { return FString::Printf(TEXT("%.1f"), X); }, [](float X) { Prefs()->MouseSensitivity = X; });
		// Two columns of bindings.
		UHorizontalBox* Both = WidgetTree->ConstructWidget<UHorizontalBox>();
		UVerticalBox* Cols[2] = {WidgetTree->ConstructWidget<UVerticalBox>(), WidgetTree->ConstructWidget<UVerticalBox>()};
		for (UVerticalBox* C : Cols) { UHorizontalBoxSlot* H = Both->AddChildToHorizontalBox(C); H->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); H->SetPadding(FMargin(0, 0, 18, 0)); }
		const TArray<USlipUserSettings::FBinding>& List = USlipUserSettings::Bindings();
		for (int32 i = 0; i < List.Num(); ++i)
		{
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
			UHorizontalBoxSlot* L = Row->AddChildToHorizontalBox(Text(WidgetTree, List[i].Label, 19, Dim));
			L->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			L->SetVerticalAlignment(VAlign_Center);
			USizeBox* Sized = WidgetTree->ConstructWidget<USizeBox>();
			Sized->SetWidthOverride(190);
			USlipButton* B = WidgetTree->ConstructWidget<USlipButton>();
			const FName Action = List[i].Name;
			const bool bMine = Waiting == Action;
			B->Setup(WidgetTree, bMine ? TEXT("PRESS A KEY") : S->Key(Action).GetDisplayName().ToString().ToUpper(), 17, [this, Action, i] { FocusIndex = Buttons.IndexOfByPredicate([](const USlipButton* X) { return X->HasKeyboardFocus(); }); Waiting = Action; bRebuild = true; }, bMine ? Gold : Cyan, true);
			B->SetPicked(bMine);
			Sized->AddChild(B);
			Row->AddChildToHorizontalBox(Sized);
			Cols[i < (List.Num() + 1) / 2 ? 0 : 1]->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 4));
			Buttons.Add(B);
			Labels.Add(FString(TEXT("KEY:")) + Action.ToString());
		}
		V->AddChildToVerticalBox(Both)->SetPadding(FMargin(0, 6));
		V->AddChildToVerticalBox(Text(WidgetTree, TEXT("Gamepad: triggers drive, left stick steers, A jump, B boost, X powerslide, Y ball camera, bumpers air roll"), 16, Dim))->SetPadding(FMargin(0, 8, 0, 4));
		Add(V, TEXT("RESET KEYS"), [this] { Prefs()->Keys.Empty(); Game()->Driver()->ApplyBindings(); SaveSoon(); bRebuild = true; }, 18);
	}
	V->AddChildToVerticalBox(Text(WidgetTree, TEXT(" "), 8));
	Add(V, TEXT("BACK"), [this] { Back(); }, 24, Gold);
}

void USlipMenu::BuildPause()
{
	Shade(.62f, false);
	UVerticalBox* V = Column(0, 0, 440, true);
	Title(V, TEXT("PAUSED"), Game()->Mode() == ESlipMode::FreePlay ? TEXT("Free play") : TEXT("Exhibition match"));
	Add(V, TEXT("RESUME"), [this] { Back(); }, 28, Gold);
	if (Game()->Mode() == ESlipMode::FreePlay) Add(V, Game()->bInfiniteBoost ? TEXT("UNLIMITED BOOST: ON") : TEXT("UNLIMITED BOOST: OFF"), [this] { Game()->bInfiniteBoost = !Game()->bInfiniteBoost; bRebuild = true; }, 22);
	Add(V, TEXT("RESTART"), [this] { Game()->Rematch(); }, 22);
	Add(V, TEXT("SETTINGS"), [this] { Open(ESlipPage::Settings); }, 22);
	Add(V, TEXT("MAIN MENU"), [this] { Game()->GoToMenu(); }, 22, FLinearColor(1.f, .25f, .15f));
}

void USlipMenu::BuildResult()
{
	const ASlipGameMode* G = Game();
	const slip::Match& M = G->Sim();
	const bool bWon = M.Winner() == G->Setup().Team;
	const FLinearColor C = SlipStyle::Team(FMath::Max(0, M.Winner()));
	Shade(.70f, false);
	UVerticalBox* V = Column(0, 0, 760, true);
	auto Middle = [&](UWidget* W, const FMargin& Pad) { UVerticalBoxSlot* S = V->AddChildToVerticalBox(W); S->SetHorizontalAlignment(HAlign_Center); S->SetPadding(Pad); };
	Middle(Text(WidgetTree, bWon ? TEXT("VICTORY") : TEXT("DEFEAT"), 112, bWon ? FMath::Lerp(C, FLinearColor::White, .10f) : Dim, "Italic", 60), FMargin(0, 0, 0, -18));
	Middle(Text(WidgetTree, FString::Printf(TEXT("%d  -  %d"), M.score[0], M.score[1]), 76, FLinearColor::White, "Bold"), FMargin(0));
	Middle(Text(WidgetTree, M.overtime ? TEXT("WON IN OVERTIME") : TEXT("FULL TIME"), 20, Dim, "Bold", 140), FMargin(0, -6, 0, 16));
	int32 Best = 0;
	auto Worth = [&](int32 i) { return M.players[i].goals * 100 + M.players[i].assists * 60 + M.players[i].touches * 2 + (M.players[i].team == M.Winner() ? 100000 : 0); }; // always someone on the winning side
	for (int32 i = 1; i < G->Seats().Num(); ++i) if (Worth(i) > Worth(Best)) Best = i;
	for (int32 i = 0; i < G->Seats().Num(); ++i)
	{
		const FSlipSeat& S = G->Seats()[i];
		const FLinearColor T = SlipStyle::Team(S.Team);
		UBorder* Row = Box(WidgetTree, FLinearColor(T.R * .22f, T.G * .22f, T.B * .22f, S.bHuman ? .98f : .80f), FMargin(18, 5), 5, S.bHuman ? FLinearColor(1, 1, 1, .7f) : FLinearColor::Transparent, S.bHuman ? 1.5f : 0);
		UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->AddChild(H);
		UHorizontalBoxSlot* N = H->AddChildToHorizontalBox(Text(WidgetTree, S.Name + (i == Best ? TEXT("     MOST VALUABLE") : TEXT("")), 21, i == Best ? Gold : Bright, "Bold", 20));
		N->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		const slip::PlayerInfo& P = M.players[i];
		H->AddChildToHorizontalBox(Text(WidgetTree, FString::Printf(TEXT("%d goals    %d assists    %d touches"), P.goals, P.assists, P.touches), 19, Bright));
		V->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 3));
	}
	V->AddChildToVerticalBox(Text(WidgetTree, TEXT(" "), 8));
	Add(V, TEXT("PLAY AGAIN"), [this] { Game()->Rematch(); }, 28, Gold);
	Add(V, TEXT("MAIN MENU"), [this] { Game()->GoToMenu(); }, 22);
}
