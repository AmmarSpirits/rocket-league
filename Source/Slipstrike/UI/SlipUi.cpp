#include "UI/SlipUi.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/SlipUserSettings.h"
#include "Sound/SoundBase.h"

FSlateFontInfo SlipUi::Font(float Size, const FName Face, int32 Spacing)
{
	static TWeakObjectPtr<UFont> Cached;
	if (!Cached.IsValid())
	{
		UFont* F = NewObject<UFont>(GetTransientPackage(), "SlipFont");
		F->FontCacheType = EFontCacheType::Runtime;
		F->AddToRoot();
		for (const TPair<FName, const TCHAR*>& P : {TPair<FName, const TCHAR*>("SemiBold", TEXT("BarlowCondensed-SemiBold")), TPair<FName, const TCHAR*>("Bold", TEXT("BarlowCondensed-Bold")), TPair<FName, const TCHAR*>("Italic", TEXT("BarlowCondensed-BoldItalic"))})
			if (UFontFace* FontFace = SlipUE::Asset<UFontFace>(FString::Printf(TEXT("/Game/Fonts/%s"), P.Value)))
			{
				FTypefaceEntry& E = F->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
				E.Name = P.Key;
				E.Font = FFontData(FontFace);
			}
		Cached = F;
	}
	FSlateFontInfo I(Cached.Get(), Size, Face);
	I.LetterSpacing = Spacing;
	return I;
}

FSlateBrush SlipUi::Panel(const FLinearColor& Fill, float Radius, const FLinearColor& EdgeColour, float EdgeWidth)
{
	return FSlateRoundedBoxBrush(Fill, Radius, EdgeColour, EdgeWidth);
}

UTextBlock* SlipUi::Text(UWidgetTree* Tree, const FString& Words, float Size, const FLinearColor& Colour, const FName Face, int32 Spacing)
{
	UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(Words));
	T->SetFont(Font(Size, Face, Spacing));
	T->SetColorAndOpacity(Colour);
	T->SetVisibility(ESlateVisibility::HitTestInvisible);
	return T;
}

UBorder* SlipUi::Box(UWidgetTree* Tree, const FLinearColor& Fill, const FMargin& Padding, float Radius, const FLinearColor& EdgeColour, float EdgeWidth)
{
	UBorder* B = Tree->ConstructWidget<UBorder>();
	B->SetBrush(Panel(Fill, Radius, EdgeColour, EdgeWidth));
	B->SetPadding(Padding);
	return B;
}

void SlipUi::Click(const UObject* World, const TCHAR* Sound, float Pitch)
{
	const USlipUserSettings* S = USlipUserSettings::Get();
	if (USoundBase* A = SlipUE::Asset<USoundBase>(FString(TEXT("/Game/Audio/")) + Sound)) UGameplayStatics::PlaySound2D(World, A, S->MasterVolume * S->EffectsVolume * .6f, Pitch, 0, nullptr, nullptr, true);
}

void USlipButton::Setup(UWidgetTree* Tree, const FString& Words, float Size, TFunction<void()> OnPress, const FLinearColor& Tint, bool bCentre)
{
	Do = MoveTemp(OnPress);
	Accent = Tint;
	Label = SlipUi::Text(Tree, Words, Size, SlipUi::Bright, "Bold", 40);
	AddChild(Label);
	if (UButtonSlot* S = Cast<UButtonSlot>(Label->Slot))
	{
		S->SetPadding(FMargin(Size * .8f, Size * .22f));
		S->SetHorizontalAlignment(bCentre ? HAlign_Center : HAlign_Left);
		S->SetVerticalAlignment(VAlign_Center);
	}
	OnClicked.AddUniqueDynamic(this, &USlipButton::Pressed);
	Restyle(false);
}

void USlipButton::SetWords(const FString& Words) { if (Label) Label->SetText(FText::FromString(Words)); }
void USlipButton::SetPicked(bool b) { if (bPicked != b) { bPicked = b; Restyle(bWasHot); } }
void USlipButton::SetFill(const FLinearColor& Fill) { Base = Fill; Restyle(bWasHot); }

void USlipButton::Pressed()
{
	SlipUi::Click(this, TEXT("ui_ok"));
	if (Do) Do();
}

void USlipButton::Refresh(bool bSilent)
{
	const bool bHot = GetIsEnabled() && HasKeyboardFocus(); // the menu gives focus to whatever the mouse points at
	if (bHot == bWasHot && bStyled) return;
	if (bHot && !bWasHot && bStyled) { if (!bSilent) SlipUi::Click(this, TEXT("ui_move")); if (OnFocus) OnFocus(); }
	Restyle(bHot);
}

void USlipButton::Restyle(bool bHot)
{
	bWasHot = bHot;
	bStyled = true;
	const bool bSwatch = !(Base == SlipUi::Ink);
	const FLinearColor Fill = bSwatch ? Base : bHot ? FLinearColor(Accent.R * .55f, Accent.G * .55f, Accent.B * .55f, .96f) : bPicked ? FLinearColor(Accent.R * .22f, Accent.G * .22f, Accent.B * .22f, .95f) : Base;
	const FLinearColor Line = bHot ? FLinearColor(1, 1, 1, .95f) : bPicked ? Accent : SlipUi::Edge;
	const FSlateBrush B = SlipUi::Panel(Fill, 5.f, Line, bHot || bPicked ? 2.f : 1.f);
	FButtonStyle S;
	S.SetNormal(B).SetHovered(B).SetPressed(SlipUi::Panel(FLinearColor(Fill.R * 1.5f, Fill.G * 1.5f, Fill.B * 1.5f, 1.f), 5.f, FLinearColor::White, 2.f)).SetDisabled(SlipUi::Panel(FLinearColor(.02f, .025f, .035f, .6f), 5.f)).SetNormalPadding(0).SetPressedPadding(0);
	SetStyle(S);
	SetRenderTransformPivot(FVector2D(0.f, .5f));
	SetRenderScale(FVector2D(bHot && !bSwatch ? 1.03f : 1.f));
	if (Label) Label->SetColorAndOpacity(bHot || bPicked ? FLinearColor::White : SlipUi::Bright);
}

void USlipSlider::Setup(float Min, float Max, float Now, float Step, TFunction<void(float)> OnMove)
{
	SetMinValue(Min);
	SetMaxValue(Max);
	SetStepSize(Step);
	SetValue(Now);
	Do = MoveTemp(OnMove);
	FSliderStyle S;
	const FSlateBrush Bar = SlipUi::Panel(FLinearColor(.06f, .10f, .19f, 1.f), 3.f), Knob = SlipUi::Panel(SlipUi::Cyan, 4.f, FLinearColor::White, 1.5f);
	S.SetNormalBarImage(Bar).SetHoveredBarImage(SlipUi::Panel(FLinearColor(.10f, .18f, .34f, 1.f), 3.f)).SetDisabledBarImage(Bar).SetBarThickness(8.f);
	FSlateBrush K = Knob;
	K.ImageSize = FVector2D(14, 26);
	S.SetNormalThumbImage(K).SetHoveredThumbImage(K).SetDisabledThumbImage(K);
	SetWidgetStyle(S);
	OnValueChanged.AddUniqueDynamic(this, &USlipSlider::Moved);
}
void USlipSlider::Moved(float V) { if (Do) Do(V); }
