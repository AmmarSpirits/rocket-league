#include "Arena/SlipArena.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/TextureCube.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/SlipUi.h"

static const slip::ArenaDims D;

ASlipArena::ASlipArena()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>("Root"));
	Key = CreateDefaultSubobject<UDirectionalLightComponent>("Key");
	Key->SetupAttachment(GetRootComponent());
	Key->SetMobility(EComponentMobility::Movable);
	Key->SetRelativeRotation(FRotator(-64, 38, 0));
	Sky = CreateDefaultSubobject<USkyLightComponent>("Sky");
	Sky->SetupAttachment(GetRootComponent());
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->SourceType = SLS_SpecifiedCubemap;
	Image = CreateDefaultSubobject<UPostProcessComponent>("Image");
	Image->SetupAttachment(GetRootComponent());
	Image->bUnbound = true;
}

UStaticMeshComponent* ASlipArena::Place(const FString& Name, const FTransform& Where, bool bShadow)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(GetRootComponent());
	C->SetStaticMesh(SlipUE::Mesh(Name));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bShadow);
	C->SetRelativeTransform(Where);
	C->RegisterComponent();
	return C;
}

static UMaterialInstanceDynamic* Skin(UPrimitiveComponent* C, const TCHAR* Slot)
{
	const int32 i = C->GetMaterialIndex(Slot);
	return i == INDEX_NONE ? nullptr : C->CreateDynamicMaterialInstance(i);
}

void ASlipArena::BeginPlay()
{
	Super::BeginPlay();
	for (const TCHAR* N : {TEXT("Arena_Floor"), TEXT("Arena_Wall"), TEXT("Arena_Ribs"), TEXT("Stands_Lower"), TEXT("Stands_Upper"), TEXT("Stands_Parapet"), TEXT("Stands_Parapet2"), TEXT("Stands_Apron"), TEXT("Stands_Roof"), TEXT("Stands_Floods")})
		Place(N, FTransform::Identity, FString(N) != TEXT("Stands_Roof"));
	StripSkin = Skin(Place(TEXT("Arena_Strip"), FTransform::Identity, false), TEXT("Strip"));
	for (const TCHAR* N : {TEXT("Arena_Barrier"), TEXT("Arena_Ceiling")})
	{
		UStaticMeshComponent* C = Place(N, FTransform::Identity, false);
		C->SetMaterial(0, SlipUE::Material(TEXT("M_Barrier")));
		Barriers.Add(C->CreateDynamicMaterialInstance(0));
	}
	for (int32 i = 0; i < 2; ++i)
	{
		const FTransform At(FRotator(0, i ? 0 : 180, 0), FVector(i ? D.halfLength : -D.halfLength, 0, 0));
		UStaticMeshComponent* Frame = Place(TEXT("Goal_Frame"), At);
		if (UMaterialInstanceDynamic* M = Skin(Frame, TEXT("Strip")))
		{
			M->SetScalarParameterValue("ByPosition", 0.f);
			M->SetVectorParameterValue("Color", SlipStyle::Team(i));
			M->SetScalarParameterValue("Intensity", 5.f);
		}
		UMaterialInstanceDynamic* N = Place(TEXT("Goal_Net"), At, false)->CreateDynamicMaterialInstance(0);
		N->SetVectorParameterValue("Color", SlipStyle::Team(i));
		Nets.Add(N);
	}
	Screen = NewObject<UTextureRenderTarget2D>(this);
	Screen->ClearColor = FLinearColor::Black;
	Screen->InitCustomFormat(1344, 512, PF_B8G8R8A8, false);
	const FTransform Hang(FVector(0, 0, D.height + 700.0));
	Place(TEXT("Scoreboard"), Hang, false);
	TArray<UStaticMeshComponent*> Screens{Place(TEXT("Scoreboard_Screen"), Hang, false)};
	for (int32 i = 0; i < 2; ++i) // a big screen in the stand above each goal, always in view during play
		Screens.Add(Place(TEXT("Screen_End"), FTransform(FRotator(0, i ? 180 : 0, 0), FVector((i ? 1 : -1) * (D.halfLength + 2880.0), 0, 2050)), false));
	for (UStaticMeshComponent* S : Screens)
		if (UMaterialInstanceDynamic* M = Skin(S, TEXT("Screen"))) M->SetTextureParameterValue("Screen", Screen);
	Stage = Place(TEXT("Garage_Stage"), FTransform::Identity, false);
	Stage->SetVisibility(false);
	UStaticMeshComponent* Dome = Place(TEXT("Fx_Dome"), FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1600)), false);
	Dome->SetMaterial(0, SlipUE::Material(TEXT("M_Sky")));
	BuildCrowd();
	BuildLights();
}

void ASlipArena::BuildCrowd()
{
	FRandomStream Rand(20260);
	const double L = D.halfLength, W = D.halfWidth, C = D.cornerRadius, Pitch = 80.0;
	TArray<FTransform> Sit[2], Up[2];
	auto Row = [&](double Out, double Z)
	{
		const double End = 2 * (W - C), Side = 2 * (L - C), Arc = (C + Out) * UE_DOUBLE_PI / 2, Total = 2 * (End + Side + 2 * Arc);
		const int32 Seats = int32(Total / Pitch);
		for (int32 k = 0; k < Seats; ++k)
		{
			double S = (k + .5) * Pitch;
			if (FMath::Fmod(S, 2400.0) < 150.0 || Rand.FRand() > CrowdFill) continue; // aisles and empty seats
			double Angle = 0; FVector2D P = FVector2D::ZeroVector;
			for (int32 q = 0; q < 4; ++q)
			{
				const double Straight = (q % 2) ? Side : End, A0 = q * UE_DOUBLE_PI / 2;
				const FVector2D N(FMath::RoundToDouble(FMath::Cos(A0)), FMath::RoundToDouble(FMath::Sin(A0))), T(-N.Y, N.X);
				if (S < Straight) { const double Far = ((q % 2) ? W : L) + Out; P = N * Far + T * (S - Straight / 2); Angle = A0; break; }
				S -= Straight;
				if (S < Arc) { Angle = A0 + S / (C + Out); P = FVector2D(((q == 0 || q == 3) ? 1 : -1) * (L - C), (q < 2 ? 1 : -1) * (W - C)) + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (C + Out); break; }
				S -= Arc;
			}
			// Mostly the home colour at each end, mixed along the sides.
			const int32 Team = P.X + Rand.FRandRange(-2600.f, 2600.f) < 0 ? 0 : 1;
			const FTransform At(FRotator(0, FMath::RadiansToDegrees(Angle) + 180 + Rand.FRandRange(-14.f, 14.f), 0), FVector(P.X, P.Y, Z), FVector(Rand.FRandRange(.92f, 1.06f)));
			(Rand.FRand() < .30f ? Up : Sit)[Team].Add(At);
		}
	};
	for (int32 k = 0; k < 17; ++k) Row(1080 + 105 * k, 200 + 62 * k);
	for (int32 k = 0; k < 15; ++k) Row(3180 + 105 * k, 1800 + 85 * k);
	int32 Count = 0;
	for (int32 Team = 0; Team < 2; ++Team)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(SlipUE::Material(TEXT("M_Crowd")), this);
		M->SetVectorParameterValue("Home", Team ? FLinearColor(.62f, .13f, .012f) : FLinearColor(.02f, .12f, .60f));
		Crowds.Add(M);
		for (int32 Pose = 0; Pose < 2; ++Pose)
		{
			UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
			I->SetMobility(EComponentMobility::Movable);
			I->SetupAttachment(GetRootComponent());
			I->SetStaticMesh(SlipUE::Mesh(Pose ? TEXT("Fan_Cheer") : TEXT("Fan_Sit")));
			I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			I->SetCastShadow(false);
			I->SetAffectDistanceFieldLighting(false);
			I->SetMaterial(I->GetMaterialIndex("Body"), M);
			I->RegisterComponent();
			I->AddInstances(Pose ? Up[Team] : Sit[Team], false);
			Count += I->GetInstanceCount();
		}
	}
	UE_LOG(LogSlip, Display, TEXT("crowd of %d"), Count);
}

void ASlipArena::BuildLights()
{
	Key->SetIntensity(KeyIntensity);
	Key->SetLightColor(KeyColour);
	Sky->SetCubemap(SlipUE::Asset<UTextureCube>(TEXT("/Game/Textures/T_SkyCube")));
	Sky->SetIntensity(SkyIntensity);
	Sky->SetLightColor(FLinearColor(.55f, .70f, 1.f));

	FPostProcessSettings& P = Image->Settings;
	P.bOverride_AutoExposureMethod = true; P.AutoExposureMethod = AEM_Manual;
	P.bOverride_AutoExposureApplyPhysicalCameraExposure = true; P.AutoExposureApplyPhysicalCameraExposure = false;
	P.bOverride_AutoExposureBias = true; P.AutoExposureBias = Exposure;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = Bloom;
	P.bOverride_VignetteIntensity = true; P.VignetteIntensity = .32f;
	P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = .18f;
	P.bOverride_ColorContrast = true; P.ColorContrast = FVector4(1.06, 1.06, 1.06, 1);
	P.bOverride_ColorSaturation = true; P.ColorSaturation = FVector4(1.10, 1.10, 1.10, 1);

	auto Spot = [this](const FVector& At, const FVector& To, const FLinearColor& Colour, float Candelas, float Outer, float Reach)
	{
		USpotLightComponent* S = NewObject<USpotLightComponent>(this);
		S->SetMobility(EComponentMobility::Movable);
		S->SetupAttachment(GetRootComponent());
		S->SetRelativeLocationAndRotation(At, (To - At).Rotation());
		S->SetIntensityUnits(ELightUnits::Candelas);
		S->SetIntensity(Candelas);
		S->SetLightColor(Colour);
		S->SetInnerConeAngle(Outer * .55f);
		S->SetOuterConeAngle(Outer);
		S->SetAttenuationRadius(Reach);
		S->SetCastShadows(false);
		S->RegisterComponent();
		return S;
	};
	for (const FVector2D C : {FVector2D(1, 1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(-1, -1)})
		Spot(FVector(C.X * 5200, C.Y * 4700, 3900), FVector(C.X * 1700, C.Y * 900, 0), FLinearColor(.93f, .97f, 1.f), FloodIntensity, 48, 11000);
	for (int32 i = 0; i < 2; ++i)
	{
		const float X = i ? 1.f : -1.f;
		UPointLightComponent* G = NewObject<UPointLightComponent>(this);
		G->SetMobility(EComponentMobility::Movable);
		G->SetupAttachment(GetRootComponent());
		G->SetRelativeLocation(FVector(X * (D.halfLength + 420), 0, 480));
		G->SetIntensityUnits(ELightUnits::Candelas);
		G->SetIntensity(GoalLight);
		G->SetLightColor(SlipStyle::Team(i));
		G->SetAttenuationRadius(3200);
		G->SetCastShadows(false);
		G->RegisterComponent();
		GoalLights.Add(G);
		for (float Y : {-1.f, 1.f}) Spot(FVector(X * 2600, Y * 1500, 2900), FVector(X * 5600, Y * 2300, 300), SlipStyle::Team(i), FloodIntensity * .8f, 44, 7000);
	}
	// Sweeping show lights: a real spotlight plus a visible beam.
	for (int32 i = 0; i < 8; ++i)
	{
		const float A = (i + .5f) / 8 * UE_TWO_PI;
		const FVector At(FMath::Cos(A) * 7300, FMath::Sin(A) * 5900, 3950);
		Movers.Add(Spot(At, FVector::ZeroVector, SlipStyle::Team(At.X > 0), FloodIntensity * .55f, 9, 13000));
		UStaticMeshComponent* B = Place(TEXT("Fx_Cone"), FTransform(At), false);
		B->SetMaterial(0, SlipUE::Material(TEXT("M_Beam")));
		UMaterialInstanceDynamic* M = B->CreateDynamicMaterialInstance(0);
		M->SetVectorParameterValue("Color", SlipStyle::Team(At.X > 0));
		Beams.Add(B);
		BeamSkins.Add(M);
	}
}

void ASlipArena::SetPads(const std::vector<slip::BoostPad>& Pads)
{
	if (PadViews.Num() != int32(Pads.size()))
	{
		for (UStaticMeshComponent* C : Pickups) C->DestroyComponent();
		for (UStaticMeshComponent* C : PadBases) C->DestroyComponent();
		Pickups.Reset(); PadBases.Reset(); PadViews.Reset();
		for (const slip::BoostPad& P : Pads)
		{
			FPadView V; V.At = SlipUE::V(P.pos); V.bBig = P.big; PadViews.Add(V);
			UStaticMeshComponent* Base = Place(P.big ? TEXT("Pad_Big") : TEXT("Pad_Small"), FTransform(V.At), false);
			UStaticMeshComponent* Cell = Place(P.big ? TEXT("Pickup_Big") : TEXT("Pickup_Small"), FTransform(V.At), false);
			for (UStaticMeshComponent* C : {Base, Cell})
				if (UMaterialInstanceDynamic* M = Skin(C, TEXT("Glow"))) { M->SetVectorParameterValue("Color", FLinearColor(1.f, .52f, .06f)); M->SetScalarParameterValue("Intensity", C == Base ? 3.f : 9.f); }
			PadBases.Add(Base); Pickups.Add(Cell);
		}
	}
	for (int32 i = 0; i < PadViews.Num(); ++i) PadViews[i].bReady = Pads[i].Ready();
}

void ASlipArena::ShowStage(bool bShow) { if (Stage) Stage->SetVisibility(bShow); }
void ASlipArena::PadTaken(int32 Index) { if (PadViews.IsValidIndex(Index)) PadViews[Index].Pop = 1.f; }

void ASlipArena::SetFocus(const FVector& Ball, const FVector& Car)
{
	for (UMaterialInstanceDynamic* M : Barriers)
	{
		M->SetVectorParameterValue("BallPos", FLinearColor(Ball));
		M->SetVectorParameterValue("CarPos", FLinearColor(Car));
	}
}

void ASlipArena::Celebrate(int32 Team)
{
	Party = 1.f;
	PartyTeam = Team;
	Excitement = 1.f;
}

void ASlipArena::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	Party = FMath::Max(0.f, Party - Dt / 4.f);
	Excitement = FMath::FInterpTo(Excitement, .12f, Dt, .45f);
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bHappy = Party > 0.f && PartyTeam == i;
		Crowds[i]->SetScalarParameterValue("Excite", bHappy ? 1.f : Party > 0.f ? .08f : Excitement);
		// The net that was scored on belongs to the other team.
		const float Flash = PartyTeam != i ? FMath::Square(Party) * (.6f + .4f * FMath::Sin(Clock * 22.f)) : 0.f;
		Nets[i]->SetScalarParameterValue("Flash", Flash);
		GoalLights[i]->SetIntensity(GoalLight * (1.f + 4.f * Flash));
	}
	if (StripSkin)
	{
		StripSkin->SetScalarParameterValue("ByPosition", Party > .05f ? 0.f : 1.f);
		StripSkin->SetVectorParameterValue("Color", SlipStyle::Team(PartyTeam));
		StripSkin->SetScalarParameterValue("Intensity", 4.f + Party * 5.f * (1.f + FMath::Sin(Clock * 14.f)));
	}
	for (int32 i = 0; i < Movers.Num(); ++i)
	{
		const float S = Clock * (Party > 0.f ? 1.6f : .32f) + i * 1.7f;
		const FVector At = Movers[i]->GetRelativeLocation(), To(FMath::Sin(S) * 4300, FMath::Cos(S * .83f) * 3000, 0), Way = To - At;
		const FLinearColor Colour = Party > 0.f ? SlipStyle::Team(PartyTeam) : SlipStyle::Team(At.X > 0);
		Movers[i]->SetRelativeRotation(Way.Rotation());
		Movers[i]->SetLightColor(Colour);
		// The engine cone points up with its tip at +50; hang it from the lamp.
		const float Len = Way.Size(), Wide = Len * FMath::Tan(FMath::DegreesToRadians(8.f)) / 50.f;
		Beams[i]->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(-Way).ToQuat(), At + Way * .5f, FVector(Wide, Wide, Len / 100.f)));
		BeamSkins[i]->SetVectorParameterValue("Color", Colour);
		BeamSkins[i]->SetScalarParameterValue("Strength", BeamStrength * (1.f + 1.5f * Party));
	}
	for (int32 i = 0; i < PadViews.Num(); ++i)
	{
		FPadView& V = PadViews[i];
		V.Shown = FMath::FInterpTo(V.Shown, V.bReady ? 1.f : 0.f, Dt, V.bReady ? 7.f : 22.f);
		V.Pop = FMath::Max(0.f, V.Pop - Dt * 4.f);
		const float Size = V.Shown + V.Pop * .8f;
		Pickups[i]->SetVisibility(Size > .02f);
		if (Size > .02f)
			Pickups[i]->SetRelativeTransform(FTransform(FRotator(0, Clock * 80 + i * 40, V.bBig ? 0 : 0), V.At + FVector(0, 0, (V.bBig ? 95 : 52) + 7 * FMath::Sin(Clock * 2.4f + i)), FVector(Size)));
	}
}

void ASlipArena::ShowBoard(const FSlipBoard& B)
{
	if (!Screen || (B == Drawn && !Drawn.Clock.IsEmpty())) return;
	Drawn = B;
	UCanvas* C = nullptr;
	FVector2D Size;
	FDrawToRenderTargetContext Context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Screen, C, Size, Context);
	if (C)
	{
		auto Box = [&](float X, float Y, float W, float H, const FLinearColor& Colour) { FCanvasTileItem T(FVector2D(X, Y), FVector2D(W, H), Colour); T.BlendMode = SE_BLEND_Opaque; C->DrawItem(T); };
		auto Text = [&](const FString& S, float X, float Y, float Points, const FLinearColor& Colour) { FCanvasTextItem T(FVector2D(X, Y), FText::FromString(S), SlipUi::Font(Points, "Bold"), Colour); T.bCentreX = T.bCentreY = true; C->DrawItem(T); };
		Box(0, 0, Size.X, Size.Y, FLinearColor(.004f, .007f, .016f));
		Box(0, 0, 420, 400, SlipStyle::Team(0) * .55f);
		Box(Size.X - 420, 0, 420, 400, SlipStyle::Team(1) * .55f);
		Box(0, 400, Size.X, 6, FLinearColor(.5f, .7f, 1.f));
		Text(FString::FromInt(B.Score[0]), 300, 190, 210, FLinearColor::White);
		Text(FString::FromInt(B.Score[1]), Size.X - 300, 190, 210, FLinearColor::White);
		Text(B.Clock, Size.X / 2, 185, 172, FLinearColor::White);
		Text(B.Line, Size.X / 2, 456, 74, FLinearColor(.75f, .88f, 1.f));
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
}
