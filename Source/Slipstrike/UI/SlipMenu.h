// Every full-screen page: main menu, match setup, garage, settings, pause and results.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "SlipTypes.h"
#include "SlipMenu.generated.h"

class ASlipGameMode;
class UCanvasPanel;
class UPanelWidget;
class USlipButton;
class UVerticalBox;

UENUM()
enum class ESlipPage : uint8 { None, Main, Exhibition, Garage, Settings, Pause, Result };

UCLASS()
class SLIPSTRIKE_API USlipMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(ESlipPage NewPage);
	void Close();
	void Back();
	void SaveNow(); // writes changes made on this page, also when the window is closed while it is open
	ESlipPage Page() const { return Now; }
	// Used by the automatic test: click the button with this label; label of the button a controller would press now.
	bool Press(const FString& Words);
	FString Focused() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	void Rebuild();
	void BuildMain();
	void BuildExhibition();
	void BuildGarage();
	void BuildSettings();
	void BuildPause();
	void BuildResult();

	UVerticalBox* Column(float X, float Y, float Width, bool bCentred = false);
	void Shade(float Strength, bool bLeftOnly);
	void Title(UVerticalBox* In, const FString& Words, const FString& Small);
	USlipButton* Add(UVerticalBox* In, const FString& Words, TFunction<void()> Do, float Size = 24.f, const FLinearColor& Tint = FLinearColor(.10f, .62f, 1.f));
	void Choice(UVerticalBox* In, const FString& Name, const TArray<FString>& Options, int32 Current, TFunction<void(int32)> Pick, float LabelWidth = 250.f);
	void Slide(UVerticalBox* In, const FString& Name, float Min, float Max, float Now, float Step, TFunction<FString(float)> Show, TFunction<void(float)> Set);
	void Stepper(UVerticalBox* In, const FString& Name, const TArray<FString>& Options, int32 Current, TFunction<void(int32)> Pick);
	void Swatches(UVerticalBox* In, const FString& Name, const TArray<FLinearColor>& Colours, int32 Current, TFunction<void(int32)> Pick);
	ASlipGameMode* Game() const;
	void SaveSoon() { bSave = true; }
	void Captured(const FKey& Key);

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TArray<TObjectPtr<USlipButton>> Buttons;
	TArray<FString> Labels;
	FSlipSetup Draft;
	ESlipPage Now = ESlipPage::None, ReturnTo = ESlipPage::Main;
	int32 Tab = 0, FocusIndex = 0, GarageSide = 0;
	FName Waiting; // action whose new key we are listening for
	bool bSave = false, bRebuild = false;
	FVector2D LastMouse = FVector2D::ZeroVector;
	float Age = 0.f, Hush = 0.f; // Hush: a page that was just built stays silent, the click that opened it is enough
};
