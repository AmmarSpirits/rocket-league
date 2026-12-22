// Car camera, ball camera, menu orbit and garage turntable.
#pragma once

#include "Camera/PlayerCameraManager.h"
#include "CoreMinimal.h"
#include "SlipTypes.h"
#include "SlipCameraManager.generated.h"

UENUM()
enum class ESlipView : uint8 { Orbit, Chase, Garage, Celebrate };

UCLASS()
class SLIPSTRIKE_API ASlipCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	struct FSubject // the car being followed, interpolated for this frame
	{
		FVector At = FVector::ZeroVector, Velocity = FVector::ZeroVector, Forward = FVector::ForwardVector, Up = FVector::UpVector, Ground = FVector::UpVector;
		bool bGrounded = true, bFast = false, bBoosting = false;
	};
	void Follow(const FSubject& Car, const FVector& Ball, bool bBallCam);
	void SetView(ESlipView NewView, bool bCut = false);
	void Shake(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }
	void Look(const FVector2D& Delta) { Orbit += Delta; IdleLook = 0.f; }
	ESlipView View() const { return Mode; }

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	void Chase(float Dt, FVector& Loc, FQuat& Rot, float& Fov);
	FVector KeepInside(const FVector& From, const FVector& Want) const;

	FSubject Subject;
	FVector BallAt = FVector::ZeroVector, Dir = FVector::ForwardVector, CamUp = FVector::UpVector, LastLoc = FVector::ZeroVector;
	FQuat LastRot = FQuat::Identity;
	FVector2D Orbit = FVector2D::ZeroVector;
	bool bBall = true, bSnap = true;
	ESlipView Mode = ESlipView::Orbit;
	float Trauma = 0.f, Pull = 0.f, FovKick = 0.f, IdleLook = 10.f, Time = 0.f, Blend = 1.f, LastFov = 90.f;
	FVector BlendLoc = FVector::ZeroVector;
	FQuat BlendRot = FQuat::Identity;
	float BlendFov = 90.f;
};
