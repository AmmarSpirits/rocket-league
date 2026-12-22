// Shared helpers between the simulation core and Unreal, plus the garage catalogue.
#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Slip/Bots.h"

DECLARE_LOG_CATEGORY_EXTERN(LogSlip, Log, All);

enum class ESlipMode : uint8 { Menu, Exhibition, FreePlay, Garage };

struct FSlipSetup
{
	int32 TeamSize = 2;
	int32 Team = slip::Blue;
	int32 Skill = 1; // 0 easy, 1 normal, 2 hard
};

struct FSlipLook
{
	int32 Car = 0, Wheel = 0, Paint = 0, Accent = 0, Trail = 0;
};

namespace SlipUE
{
inline FVector V(const slip::Vec3& A) { return FVector(A.x, A.y, A.z); }
inline FQuat Q(const slip::Quat& A) { return FQuat(A.x, A.y, A.z, A.w); }
inline slip::Vec3 S(const FVector& A) { return slip::Vec3(A.X, A.Y, A.Z); }

template <class T> T* Asset(const FString& Path)
{
	T* Found = LoadObject<T>(nullptr, *Path);
	UE_CLOG(!Found, LogSlip, Error, TEXT("missing asset %s"), *Path);
	return Found;
}
inline UStaticMesh* Mesh(const FString& Name) { return Asset<UStaticMesh>(TEXT("/Game/Meshes/") + Name); }
inline UMaterialInterface* Material(const FString& Name) { return Asset<UMaterialInterface>(TEXT("/Game/Materials/") + Name); }
}

namespace SlipStyle
{
struct FNamedColour { const TCHAR* Name; FLinearColor Colour; };
struct FTrail { const TCHAR* Name; FLinearColor Hot, Cool; };

inline FLinearColor Team(int32 T) { return T == slip::Blue ? FLinearColor(0.02f, 0.24f, 1.0f) : FLinearColor(1.0f, 0.20f, 0.015f); }
inline const TArray<const TCHAR*>& Cars() { static const TArray<const TCHAR*> N{TEXT("Vanta"), TEXT("Brute"), TEXT("Comet")}; return N; }
inline const TArray<const TCHAR*>& Wheels() { static const TArray<const TCHAR*> N{TEXT("Blade"), TEXT("Turbine"), TEXT("Dish"), TEXT("Lattice")}; return N; }
inline const TArray<FNamedColour>& Paints(int32 T)
{
	static const TArray<FNamedColour> Blue{{TEXT("Cobalt"), {.02f, .14f, .85f}}, {TEXT("Sky"), {.02f, .42f, .95f}}, {TEXT("Midnight"), {.012f, .035f, .22f}}, {TEXT("Lagoon"), {.0f, .45f, .55f}}, {TEXT("Indigo"), {.10f, .07f, .70f}}, {TEXT("Glacier"), {.32f, .62f, .92f}}, {TEXT("Steel"), {.05f, .20f, .36f}}, {TEXT("Violet"), {.20f, .035f, .65f}}};
	static const TArray<FNamedColour> Orange{{TEXT("Flare"), {1.f, .17f, .01f}}, {TEXT("Amber"), {1.f, .36f, .015f}}, {TEXT("Magma"), {.62f, .035f, .008f}}, {TEXT("Apricot"), {1.f, .46f, .18f}}, {TEXT("Rust"), {.42f, .085f, .015f}}, {TEXT("Gold"), {1.f, .60f, .06f}}, {TEXT("Scarlet"), {.78f, .015f, .02f}}, {TEXT("Coral"), {.95f, .22f, .12f}}};
	return T == slip::Blue ? Blue : Orange;
}
inline const TArray<FNamedColour>& Accents()
{
	static const TArray<FNamedColour> N{{TEXT("White"), {.78f, .80f, .84f}}, {TEXT("Black"), {.012f, .012f, .015f}}, {TEXT("Silver"), {.38f, .40f, .43f}}, {TEXT("Gold"), {.80f, .48f, .08f}}, {TEXT("Lime"), {.30f, .80f, .03f}}, {TEXT("Magenta"), {.80f, .02f, .38f}}, {TEXT("Cyan"), {.02f, .70f, .80f}}, {TEXT("Red"), {.70f, .01f, .01f}}};
	return N;
}
inline const TArray<FTrail>& Trails()
{
	static const TArray<FTrail> N{{TEXT("Plasma"), {.55f, .85f, 1.f}, {.02f, .25f, 1.f}}, {TEXT("Ember"), {1.f, .80f, .35f}, {1.f, .12f, .01f}}, {TEXT("Frost"), {1.f, 1.f, 1.f}, {.20f, .75f, .95f}}, {TEXT("Toxin"), {.85f, 1.f, .35f}, {.08f, .75f, .04f}}, {TEXT("Nebula"), {1.f, .55f, .95f}, {.42f, .03f, .90f}}, {TEXT("Solar"), {1.f, .95f, .70f}, {1.f, .50f, .02f}}};
	return N;
}
}
