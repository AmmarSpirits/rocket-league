#include "Camera/SlipCameraManager.h"

#include "Settings/SlipUserSettings.h"

static const slip::Arena Field;

void ASlipCameraManager::Follow(const FSubject& Car, const FVector& Ball, bool bBallCam)
{
	Subject = Car;
	BallAt = Ball;
	bBall = bBallCam;
}

void ASlipCameraManager::SetView(ESlipView NewView, bool bCut)
{
	if (Mode == NewView && !bCut) return;
	Mode = NewView;
	bSnap = true;
	Orbit = FVector2D::ZeroVector;
	Blend = bCut ? 1.f : 0.f;
	BlendLoc = LastLoc; BlendRot = LastRot; BlendFov = LastFov;
}

// Slides the camera towards the car until it is clear of walls, floor and ceiling.
FVector ASlipCameraManager::KeepInside(const FVector& From, const FVector& Want) const
{
	const double Margin = 34.0;
	const FVector Way = Want - From;
	const double Len = Way.Size();
	if (Len < 1.0) return Want;
	double T = 0.0;
	for (int32 i = 0; i < 48 && T < Len; ++i)
	{
		const double Room = Field.Clearance(SlipUE::S(From + Way * (T / Len))) - Margin;
		if (Room < 0.5) break;
		T += Room;
	}
	FVector P = From + Way * (FMath::Min(T, Len) / Len);
	// Slide along the surface rather than stopping dead: push the wanted spot out of the wall and move towards it.
	FVector Slide = Want;
	for (int32 i = 0; i < 4; ++i)
	{
		const slip::Vec3 At = SlipUE::S(Slide);
		const double C = Field.Clearance(At);
		if (C >= Margin) break;
		Slide += SlipUE::V(Field.Normal(At)) * (Margin - C);
	}
	return Field.Clearance(SlipUE::S(Slide)) >= Margin * .5 ? Slide : P;
}

void ASlipCameraManager::Chase(float Dt, FVector& Loc, FQuat& Rot, float& Fov)
{
	const USlipUserSettings* S = USlipUserSettings::Get();
	const float Speed = Subject.Velocity.Size(), Stiff = FMath::Lerp(4.f, 13.f, S->CameraStiffness);
	const bool bWall = Subject.bGrounded && Subject.Ground.Z < .75f;

	FVector Want, WantUp = FVector::UpVector;
	if (bBall)
	{
		Want = (BallAt - (Subject.At + FVector(0, 0, S->CameraHeight * .75f))).GetSafeNormal();
		const float Flat = Want.Size2D();
		if (Flat < .28f) Want = (FVector(Subject.Forward.X, Subject.Forward.Y, 0).GetSafeNormal() * .28f + FVector(Want.X, Want.Y, Want.Z)).GetSafeNormal(); // ball straight overhead
	}
	else
	{
		const FVector Move = Speed > 260.f && FVector::DotProduct(Subject.Velocity, Subject.Forward) > 0 ? Subject.Velocity / Speed : Subject.Forward;
		Want = bWall ? Subject.Forward : FVector(Move.X, Move.Y, FMath::Clamp(Move.Z * .45, -.45, .45)).GetSafeNormal(UE_SMALL_NUMBER, Dir);
		if (bWall) WantUp = Subject.Ground;
	}
	if (bSnap) { Dir = Want; CamUp = WantUp; Pull = 0.f; bSnap = false; }
	const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Dir, Want), 1.f - FMath::Exp(-Dt * (bBall ? Stiff * 1.7f : Stiff)));
	Dir = Turn.RotateVector(Dir).GetSafeNormal(UE_SMALL_NUMBER, Want);
	CamUp = FMath::VInterpTo(CamUp, WantUp, Dt, 5.f).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

	// Looser when boosting: the car pulls away a little and the view widens.
	Pull = FMath::FInterpTo(Pull, FMath::Clamp(Speed / 2350.f, 0.f, 1.f), Dt, 2.6f);
	FovKick = FMath::FInterpTo(FovKick, (Subject.bFast ? 9.f : 5.f * Pull) + (Subject.bBoosting ? 2.f : 0.f), Dt, 4.f);
	const float Dist = S->CameraDistance * (1.f + .22f * Pull);

	FVector Back = Dir;
	if (bBall) Back = FVector(Dir.X, Dir.Y, FMath::Clamp(Dir.Z, -.55, .35)).GetSafeNormal();
	const FQuat Free = FQuat(FVector::UpVector, FMath::DegreesToRadians(Orbit.X)) * FQuat(FVector::CrossProduct(CamUp, Back).GetSafeNormal(), FMath::DegreesToRadians(-Orbit.Y));
	Back = Free.RotateVector(Back);
	const FVector Pivot = Subject.At + CamUp * S->CameraHeight;
	Loc = KeepInside(Subject.At + FVector(0, 0, 40), Pivot - Back * Dist);

	FVector Aim;
	if (bBall && Orbit.IsNearlyZero(1.0))
	{
		// Look at the ball, but never so far from the car that it leaves the frame.
		const FVector ToBall = (BallAt - Loc).GetSafeNormal(), ToCar = (Subject.At + CamUp * 30 - Loc).GetSafeNormal();
		const float Gap = FMath::Acos(FMath::Clamp(FVector::DotProduct(ToBall, ToCar), -1.0, 1.0)), Most = FMath::DegreesToRadians(17.5f);
		Aim = Gap > Most ? FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ToCar, ToBall), Most / Gap).RotateVector(ToCar) : ToBall;
	}
	else Aim = (Pivot - CamUp * 26 + Back * 420 - Loc).GetSafeNormal();
	Rot = FRotationMatrix::MakeFromXZ(Aim, CamUp).ToQuat();
	Fov = S->CameraFov + FovKick;
}

void ASlipCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float Dt)
{
	Dt = FMath::Min(Dt, .1f);
	Time += Dt;
	IdleLook += Dt;
	FVector Loc = LastLoc;
	FQuat Rot = LastRot;
	float Fov = 90.f;
	switch (Mode)
	{
	case ESlipView::Orbit:
	{
		const float A = Time * .07f + .6f;
		Loc = FVector(FMath::Cos(A) * 3900, FMath::Sin(A) * 2700, 900 + 260 * FMath::Sin(Time * .11f));
		Rot = (FVector(0, 0, 260) - Loc).Rotation().Quaternion();
		Fov = 74.f;
		break;
	}
	case ESlipView::Garage:
	{
		const FVector Focus = Subject.At + FVector(0, 0, 6);
		const FRotator Eye(FMath::Clamp(-13.f - Orbit.Y, -55.f, 4.f), 148.f + Time * (IdleLook > 3.f ? 7.f : 0.f) + Orbit.X, 0);
		if (IdleLook <= 3.f) Time -= Dt; // hold still while the player turns the car
		const FVector View = Eye.Vector();
		Loc = Focus - View * 430.f;
		Loc.Z = FMath::Max(Loc.Z, 22.);
		Rot = FRotationMatrix::MakeFromX(View).ToQuat();
		Loc += Rot.GetRightVector() * -78.f; // leaves room for the panel on the left
		Fov = 46.f;
		break;
	}
	case ESlipView::Celebrate:
	{
		// Glide back and up until the whole goal and the explosion are in view.
		const FVector Stand(BallAt.X > 0 ? 2500.0 : -2500.0, FMath::Clamp(LastLoc.Y * .7, -1700.0, 1700.0), 620.0);
		Loc = KeepInside(LastLoc, FMath::Lerp(LastLoc, Stand, 1.f - FMath::Exp(-Dt * 2.6f)));
		Rot = FQuat::Slerp(LastRot, (BallAt + FVector(0, 0, 220) - Loc).Rotation().Quaternion(), 1.f - FMath::Exp(-Dt * 5.f));
		Fov = FMath::FInterpTo(LastFov, 84.f, Dt, 2.f);
		break;
	}
	default: Chase(Dt, Loc, Rot, Fov);
	}
	if (Mode == ESlipView::Chase && !Orbit.IsNearlyZero() && IdleLook > .6f) Orbit = FMath::Vector2DInterpTo(Orbit, FVector2D::ZeroVector, Dt, 5.f);

	if (Blend < 1.f)
	{
		Blend = FMath::Min(1.f, Blend + Dt / .55f);
		const float T = FMath::SmoothStep(0.f, 1.f, Blend);
		Loc = FMath::Lerp(BlendLoc, Loc, T);
		Rot = FQuat::Slerp(BlendRot, Rot, T);
		Fov = FMath::Lerp(BlendFov, Fov, T);
	}
	LastLoc = Loc; LastRot = Rot; LastFov = Fov;

	const float K = FMath::Square(Trauma) * USlipUserSettings::Get()->CameraShake;
	Trauma = FMath::Max(0.f, Trauma - Dt * 1.6f);
	if (K > 0.f)
	{
		auto N = [this](float Seed) { return FMath::PerlinNoise1D(Time * 21.f + Seed); };
		Rot = Rot * FRotator(N(1) * 3.2f * K, N(20) * 3.2f * K, N(40) * 4.f * K).Quaternion();
		Loc += Rot.RotateVector(FVector(0, N(60), N(80)) * 16.f * K);
	}
	OutVT.POV.Location = Loc;
	OutVT.POV.Rotation = Rot.Rotator();
	OutVT.POV.FOV = Fov;
	OutVT.POV.AspectRatio = 16.f / 9.f;
	OutVT.POV.bConstrainAspectRatio = false;
	OutVT.POV.PerspectiveNearClipPlane = 5.f;
}
