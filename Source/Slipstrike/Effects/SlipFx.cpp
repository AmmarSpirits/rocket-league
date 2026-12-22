#include "Effects/SlipFx.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"

static UNiagaraSystem* Load(const FString& Name) { return SlipUE::Asset<UNiagaraSystem>(TEXT("/Game/Effects/") + Name); }

void SlipStream::Begin(UNiagaraComponent* Stream, UNiagaraSystem* System, const TCHAR* Fallback)
{
	Stream->SetTickBehavior(ENiagaraTickBehavior::ForceTickLast); // after the car has moved, or the flame lags behind
	Stream->SetAsset(System ? System : Load(Fallback));
	Feed(Stream, 0.f, FVector::UpVector, FVector::ZeroVector, FLinearColor::White, FLinearColor::White);
	Stream->Activate(true);
}

void SlipStream::Feed(UNiagaraComponent* Stream, float Strength, const FVector& Way, const FVector& Carry, const FLinearColor& Tint, const FLinearColor& Hot)
{
	Stream->SetVariableFloat("User.Strength", Strength);
	Stream->SetVariableVec3("User.Way", Way);
	Stream->SetVariableVec3("User.Carry", Carry);
	Stream->SetVariableLinearColor("User.Tint", Tint);
	Stream->SetVariableLinearColor("User.Hot", Hot);
}

int32 SlipStream::Particles(const UNiagaraComponent* Stream)
{
	int32 Count = 0;
	if (!IsValid(Stream)) return 0;
	FNiagaraSystemInstanceControllerConstPtr C = Stream->GetSystemInstanceController();
	if (!C.IsValid() || !C->IsValid()) return 0;
	FNiagaraSystemInstance* Instance = C->GetSystemInstance_Unsafe();
	Instance->WaitForConcurrentTickAndFinalize();
	for (const FNiagaraEmitterInstanceRef& E : Instance->GetEmitters()) Count += E->GetNumParticles();
	return Count;
}

FString ASlipFx::Problems(UNiagaraSystem* System, bool bCompile)
{
	if (!System) return TEXT("missing");
#if WITH_EDITOR
	if (bCompile) System->RequestCompile(true);
	System->WaitForCompilationComplete(true, false);
	TArray<UNiagaraScript*> Scripts{System->GetSystemSpawnScript(), System->GetSystemUpdateScript()};
	for (FNiagaraEmitterHandle& H : System->GetEmitterHandles()) if (FVersionedNiagaraEmitterData* D = H.GetEmitterData()) D->GetScripts(Scripts, true);
	for (const UNiagaraScript* X : Scripts)
	{
		if (!X) continue;
		const FNiagaraVMExecutableData& D = X->GetVMExecutableData();
		FString Said = D.ErrorMsg;
		for (const FNiagaraCompileEvent& E : D.LastCompileEvents) if (E.Severity == FNiagaraCompileEventSeverity::Error) Said += TEXT(" ") + E.Message;
		if (D.LastCompileStatus == ENiagaraScriptCompileStatus::NCS_Error || !Said.IsEmpty()) return FString::Printf(TEXT("%s: %s"), *X->GetName(), *Said.Replace(TEXT("\n"), TEXT(" | ")));
	}
#endif
	return System->IsValid() ? System->IsReadyToRun() ? TEXT("") : TEXT("not ready to run") : TEXT("not valid");
}

const TArray<FString>& ASlipFx::BurstNames()
{
	static const TArray<FString> N{TEXT("NS_Sparks"), TEXT("NS_BallHit"), TEXT("NS_Dust"), TEXT("NS_Pickup"), TEXT("NS_Goal")};
	return N;
}

void ASlipFx::BeginPlay()
{
	Super::BeginPlay();
	for (const FString& Name : BurstNames()) Systems.Add(Name, Load(Name));
}

UNiagaraComponent* ASlipFx::Burst(const FString& Name, const FVector& At, const FVector& Way, float Strength, const FLinearColor& Tint)
{
	if (bOff) return nullptr;
	TObjectPtr<UNiagaraSystem>& System = Systems.FindOrAdd(Name);
	if (!System) System = Load(Name);
	if (!System) return nullptr;
	UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, At, FRotator::ZeroRotator, FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	if (!C) return nullptr;
	SlipStream::Feed(C, Strength, Way, FVector::ZeroVector, Tint, Tint);
	Live.RemoveAll([](const UNiagaraComponent* L) { return !IsValid(L) || !L->IsActive(); });
	Live.AddUnique(C);
	return C;
}

void ASlipFx::Clear()
{
	for (UNiagaraComponent* C : Live) if (IsValid(C) && C->IsActive()) C->DeactivateImmediate();
	Live.Reset();
}
