#include "Vehicle/SlipCar.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Effects/SlipFx.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"

static const TArray<FVector>& Exits(int32 Car)
{
	static const TArray<TArray<FVector>> E{{{-66, 0, -3}}, {{-66, 17, -5}, {-66, -17, -5}}, {{-68, 0, -2}}};
	return E[Car];
}

ASlipCar::ASlipCar()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>("Root"));
	auto Part = [this](const FName Name) {
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(GetRootComponent());
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		return C;
	};
	Body = Part("Body");
	for (int32 i = 0; i < 4; ++i) Wheels.Add(Part(*FString::Printf(TEXT("Wheel%d"), i)));
	Flame = CreateDefaultSubobject<UPointLightComponent>("Flame");
	Flame->SetupAttachment(GetRootComponent());
	Flame->SetRelativeLocation(FVector(-105, 0, 26));
	Flame->SetCastShadows(false);
	Flame->SetIntensityUnits(ELightUnits::Candelas);
	Flame->SetAttenuationRadius(520.f);
	Flame->SetIntensity(0.f);
	for (int32 i = 0; i < StreamCount; ++i)
	{
		UNiagaraComponent* C = CreateDefaultSubobject<UNiagaraComponent>(*FString::Printf(TEXT("Stream%d"), i));
		C->SetupAttachment(GetRootComponent());
		C->SetAutoActivate(false);
		Streams.Add(C);
	}
}

void ASlipCar::BeginPlay()
{
	Super::BeginPlay();
	for (int32 i = 0; i < StreamCount; ++i)
	{
		SlipStream::Begin(Streams[i], i < Tyre ? BoostEffect : i < Line ? SmokeEffect : TrailEffect, i < Tyre ? TEXT("NS_Boost") : i < Line ? TEXT("NS_TyreSmoke") : TEXT("NS_SpeedTrail"));
		if (i >= Line) Streams[i]->SetRelativeLocation(FVector(-54, i & 1 ? -40 : 40, 14));
	}
}

void ASlipCar::SetLook(const FSlipLook& NewLook, int32 NewTeam)
{
	Look = NewLook;
	Team = NewTeam;
	Look.Car = FMath::Clamp(Look.Car, 0, SlipStyle::Cars().Num() - 1);
	Look.Wheel = FMath::Clamp(Look.Wheel, 0, SlipStyle::Wheels().Num() - 1);
	Look.Paint = FMath::Clamp(Look.Paint, 0, SlipStyle::Paints(Team).Num() - 1);
	Look.Accent = FMath::Clamp(Look.Accent, 0, SlipStyle::Accents().Num() - 1);
	Look.Trail = FMath::Clamp(Look.Trail, 0, SlipStyle::Trails().Num() - 1);
	auto Dress = [this](UStaticMeshComponent* C, UStaticMesh* M) {
		if (!M) return;
		C->EmptyOverrideMaterials();
		C->SetStaticMesh(M);
		const TArray<FName> Slots = C->GetMaterialSlotNames();
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			const FString Slot = Slots[i].ToString();
			if (Slot == TEXT("Paint")) C->CreateDynamicMaterialInstance(i)->SetVectorParameterValue("Color", SlipStyle::Paints(Team)[Look.Paint].Colour);
			else if (Slot == TEXT("Accent")) C->CreateDynamicMaterialInstance(i)->SetVectorParameterValue("Color", SlipStyle::Accents()[Look.Accent].Colour);
			else if (Slot == TEXT("Glow")) C->CreateDynamicMaterialInstance(i)->SetVectorParameterValue("Color", SlipStyle::Trails()[Look.Trail].Cool);
			else if (Slot == TEXT("Tail")) Tail = C->CreateDynamicMaterialInstance(i);
		}
	};
	Dress(Body, SlipUE::Mesh(FString(TEXT("Car_")) + SlipStyle::Cars()[Look.Car]));
	UStaticMesh* W = SlipUE::Mesh(FString(TEXT("Wheel_")) + SlipStyle::Wheels()[Look.Wheel]);
	for (UStaticMeshComponent* C : Wheels) Dress(C, W);
	Flame->SetLightColor(SlipStyle::Trails()[Look.Trail].Cool);
	const TArray<FVector>& E = Exits(Look.Car);
	for (int32 i = 0; i < 2; ++i) Streams[Jet + i]->SetRelativeLocation(E[FMath::Min(i, E.Num() - 1)]);
}

void ASlipCar::Effects(float Boost, float Smoke, float Trail, const FVector& Velocity)
{
	const SlipStyle::FTrail& T = SlipStyle::Trails()[Look.Trail];
	const FVector Back = -GetActorForwardVector();
	for (int32 i = 0; i < 2; ++i)
	{
		SlipStream::Feed(Streams[Jet + i], i < Exits(Look.Car).Num() ? Boost : 0.f, Back, Velocity, T.Cool, T.Hot);
		Streams[Tyre + i]->SetWorldLocation(Wheels[2 + i]->GetComponentLocation() - GetActorUpVector() * 9.f);
		SlipStream::Feed(Streams[Tyre + i], Smoke, Back, Velocity, FLinearColor::White, FLinearColor::White);
		SlipStream::Feed(Streams[Line + i], Trail, Back, Velocity, SlipStyle::Team(Team), FLinearColor::White);
	}
}

int32 ASlipCar::Particles(EStream First) const { return SlipStream::Particles(Streams[First]) + SlipStream::Particles(Streams[First + 1]); }

void ASlipCar::Pose(const FVector& Where, const FQuat& Facing, const slip::CarState& S, const slip::CarInput& In, const slip::CarTuning& T, float Dt)
{
	SetActorLocationAndRotation(Where, Facing);
	const float Forward = slip::Dot(S.vel, S.Forward()), Turn = slip::Dot(S.spin, S.Up());
	const float Accel = Dt > 1e-4f ? (Forward - LastForward) / Dt : 0.f;
	LastForward = Forward;

	// Body weight transfer. Purely visual, so it can be expressive without touching the physics.
	const bool bDown = S.Grounded();
	LeanPitch = FMath::FInterpTo(LeanPitch, bDown ? FMath::Clamp(Accel / 1100.f, -2.4f, 2.0f) : 0.f, Dt, 7.f);
	LeanRoll = FMath::FInterpTo(LeanRoll, bDown ? FMath::Clamp(-Turn * Forward / 850.f, -4.f, 4.f) : 0.f, Dt, 8.f);
	Body->SetRelativeLocationAndRotation(FVector(0, 0, -T.RideHeight()), FRotator(LeanPitch * BodyLean, 0, LeanRoll * BodyLean));

	Steer = FMath::FInterpTo(Steer, float(In.steer) * FMath::Lerp(30.f, 12.f, FMath::Clamp(FMath::Abs(Forward) / 2000.f, 0.f, 1.f)), Dt, 14.f);
	for (int32 i = 0; i < 4; ++i)
	{
		const slip::Vec3 Top = T.Wheel(i);
		Drop[i] = FMath::FInterpTo(Drop[i], float(S.wheelDrop[i]), Dt, 28.f);
		const float Rate = S.wheelDown[i] ? Forward : Forward * 0.6f + float(In.throttle) * 900.f;
		Spin[i] = FMath::Fmod(Spin[i] + Rate / float(T.wheelRadius) * Dt, UE_TWO_PI);
		// The styled face of a wheel looks along -Y after import; turn the right-hand pair to face outwards.
		const FQuat Q = FQuat(FVector::UpVector, i < 2 ? FMath::DegreesToRadians(Steer) : 0.f) * FQuat(FVector::RightVector, Spin[i]) * FQuat(FVector::UpVector, (i & 1) ? UE_PI : 0.f);
		Wheels[i]->SetRelativeLocationAndRotation(FVector(Top.x, Top.y, Top.z - Drop[i] + T.wheelRadius), Q);
	}
	FlameLevel = FMath::FInterpTo(FlameLevel, S.boosting ? 1.f : 0.f, Dt, 16.f);
	Flame->SetIntensity(FlameLevel * FlameLight * FMath::FRandRange(0.8f, 1.f));
	if (Tail) Tail->SetScalarParameterValue("Intensity", In.throttle < -0.1 && Forward > 60.f ? BrakeGlow : TailGlow);
}

TArray<FVector> ASlipCar::Nozzles() const
{
	TArray<FVector> Out;
	for (const FVector& E : Exits(Look.Car)) Out.Add(GetActorTransform().TransformPosition(E));
	return Out;
}
