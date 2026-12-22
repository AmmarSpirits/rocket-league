// The game's own interface kit, built on UMG: fonts, slanted panels, buttons, sliders and choice rows.
#pragma once

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "CoreMinimal.h"
#include "SlipTypes.h"
#include "SlipUi.generated.h"

class UBorder;
class UHorizontalBox;
class USlipButton;

namespace SlipUi
{
SLIPSTRIKE_API FSlateFontInfo Font(float Size, const FName Face = "SemiBold", int32 Spacing = 0);
FSlateBrush Panel(const FLinearColor& Fill, float Radius = 6.f, const FLinearColor& Edge = FLinearColor::Transparent, float EdgeWidth = 0.f);
UTextBlock* Text(UWidgetTree* Tree, const FString& Words, float Size, const FLinearColor& Colour = FLinearColor::White, const FName Face = "SemiBold", int32 Spacing = 0);
UBorder* Box(UWidgetTree* Tree, const FLinearColor& Fill, const FMargin& Padding, float Radius = 6.f, const FLinearColor& Edge = FLinearColor::Transparent, float EdgeWidth = 0.f);
void Click(const UObject* World, const TCHAR* Sound, float Pitch = 1.f);

inline const FLinearColor Ink(.010f, .016f, .034f, .90f), Deep(.004f, .007f, .016f, .94f), Edge(.10f, .20f, .42f, .55f), Dim(.50f, .60f, .76f, 1.f), Bright(.86f, .93f, 1.f, 1.f), Cyan(.10f, .62f, 1.f, 1.f), Gold(1.f, .62f, .10f, 1.f);
}

// Button with a lambda. Lights up for the mouse and for gamepad or keyboard focus alike.
UCLASS()
class SLIPSTRIKE_API USlipButton : public UButton
{
	GENERATED_BODY()

public:
	void Setup(UWidgetTree* Tree, const FString& Words, float Size, TFunction<void()> OnPress, const FLinearColor& Tint = SlipUi::Cyan, bool bCentre = false);
	void SetWords(const FString& Words);
	void SetPicked(bool bNewPicked); // stays lit, for tabs and swatches
	void SetFill(const FLinearColor& Fill); // swatches
	void Refresh(bool bSilent = false); // called every frame by the owning screen
	TFunction<void()> OnFocus;

private:
	UFUNCTION() void Pressed();
	void Restyle(bool bHot);
	UPROPERTY() TObjectPtr<UTextBlock> Label;
	TFunction<void()> Do;
	FLinearColor Accent = FLinearColor::White, Base = SlipUi::Ink;
	bool bPicked = false, bWasHot = false, bStyled = false;
};

UCLASS()
class SLIPSTRIKE_API USlipSlider : public USlider
{
	GENERATED_BODY()

public:
	void Setup(float Min, float Max, float Now, float Step, TFunction<void(float)> OnMove);

private:
	UFUNCTION() void Moved(float V);
	TFunction<void(float)> Do;
};
