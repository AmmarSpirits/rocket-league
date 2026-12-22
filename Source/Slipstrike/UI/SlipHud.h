// In-match display, painted directly: score and clock, boost dial, announcements, name plates,
// ball pointer, player table and training help.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "SlipTypes.h"
#include "SlipHud.generated.h"

class ASlipGameMode;

UCLASS()
class SLIPSTRIKE_API USlipHud : public UUserWidget
{
	GENERATED_BODY()

public:
	void NewMatch();
	void Countdown(int32 Number); // 0 means go
	void Goal(int32 Team, int32 Scorer, int32 Assister, float Speed);
	void Overtime();
	bool Announcing() const { return Age < Life; }

protected:
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	const ASlipGameMode* Game() const;
	void Announce(const FString& Big, const FString& Small, const FLinearColor& Colour, float Seconds, bool bBand);

	FString Headline, Detail;
	FLinearColor Tint = FLinearColor::White;
	float Age = 99.f, Life = 0.f, BoostShown = 0.f, SpeedShown = 0.f, Rush = 0.f, Clock = 0.f, ScorePop[2] = {0.f, 0.f};
	int32 LastScore[2] = {0, 0};
	bool bBand = false;
};
