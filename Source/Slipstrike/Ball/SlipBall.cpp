#include "Ball/SlipBall.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/SlipFx.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"

ASlipBall::ASlipBall()
{
	Shell = CreateDefaultSubobject<UStaticMeshComponent>("Shell");
	SetRootComponent(Shell);
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Light = CreateDefaultSubobject<UPointLightComponent>("Light");
	Light->SetupAttachment(Shell);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetAttenuationRadius(900.f);
	Marker = CreateDefaultSubobject<UStaticMeshComponent>("Marker");
	Marker->SetupAttachment(Shell);
	Marker->SetUsingAbsoluteLocation(true);
	Marker->SetUsingAbsoluteRotation(true);
	Marker->SetUsingAbsoluteScale(true);
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetCastShadow(false);
	Trail = CreateDefaultSubobject<UNiagaraComponent>("Trail");
	Trail->SetupAttachment(Shell);
	Trail->SetAutoActivate(false);
}

int32 ASlipBall::Particles() const { return SlipStream::Particles(Trail); }

void ASlipBall::BeginPlay()
{
	Super::BeginPlay();
	SlipStream::Begin(Trail, TrailEffect, TEXT("NS_BallTrail"));
	Shell->SetStaticMesh(SlipUE::Mesh(TEXT("Ball")));
	Skin = Shell->CreateDynamicMaterialInstance(0);
	Marker->SetStaticMesh(SlipUE::Mesh(TEXT("Pad_Small")));
	for (int32 i = 0; i < Marker->GetNumMaterials(); ++i)
	{
		Marker->SetMaterial(i, SlipUE::Material(TEXT("M_Glow")));
		MarkerSkin = Marker->CreateDynamicMaterialInstance(i);
		MarkerSkin->SetScalarParameterValue("Intensity", 1.2f);
	}
}

void ASlipBall::Pose(const FVector& Where, const slip::BallState& S, bool bVisible, float Dt)
{
	SetActorHiddenInGame(!bVisible);
	const FVector W = SlipUE::V(S.spin);
	const FQuat Turn = W.IsNearlyZero() ? FQuat::Identity : FQuat(W.GetSafeNormal(), W.Size() * Dt);
	SetActorLocationAndRotation(Where, (Turn * GetActorQuat()).GetNormalized());
	Flare = FMath::FInterpTo(Flare, 0.f, Dt, 3.f);
	Colour = FMath::CInterpTo(Colour, Wanted, Dt, 7.f);
	if (Skin)
	{
		Skin->SetVectorParameterValue("Color", Colour);
		Skin->SetScalarParameterValue("Intensity", SeamGlow + Flare * HitGlow);
	}
	const FVector V = SlipUE::V(S.vel);
	SlipStream::Feed(Trail, bVisible ? FMath::Clamp((float(V.Size()) - 1500.f) / 1500.f, 0.f, 1.f) : 0.f, -V.GetSafeNormal(), V, Colour, FLinearColor::White);
	Light->SetLightColor(Colour);
	Light->SetIntensity(CastLight * (1.f + Flare * 11.f));
	const float High = FMath::Clamp((Where.Z - 230.f) / 500.f, 0.f, 1.f);
	Marker->SetVisibility(bVisible && High > 0.01f);
	Marker->SetWorldLocation(FVector(Where.X, Where.Y, 1.f));
	Marker->SetWorldScale3D(FVector(FMath::Lerp(1.5f, 0.9f, High), FMath::Lerp(1.5f, 0.9f, High), 0.12f));
}

void ASlipBall::Touched(int32 Team, float Speed)
{
	Wanted = SlipStyle::Team(Team) + FLinearColor(.05f, .05f, .05f);
	Flare = FMath::Max(Flare, FMath::Clamp(Speed / 2600.f, 0.f, 1.f));
}
void ASlipBall::Neutral() { Wanted = FLinearColor(.55f, .85f, 1.f); }
