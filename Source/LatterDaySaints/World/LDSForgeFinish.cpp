#include "World/LDSForgeFinish.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Weapons/LDSViewModelComponent.h"
#include "Weapons/LDSWeaponComponent.h"
#include "World/LDSShopComponent.h"
#include "Async/Async.h"

const FLDSFinishLook& ULDSForgeLibrary::LookFor(int32 Level)
{
	const FLinearColor Gold(1.f, 0.76f, 0.33f), None(0.f, 0.f, 0.f);
	static const FLDSFinishLook T[10] = {
		{ { 0.10f, 0.14f, 0.27f }, 0.12f, None, 0.f, None, 0.f, 0 },                                         // 1 blued steel
		{ { 0.60f, 0.60f, 0.60f }, 0.22f, { 0.25f, 0.25f, 0.27f }, 0.8f, None, 0.f, 0 },                   // 2 engraved
		{ { 0.80f, 0.56f, 0.24f }, 0.26f, { 0.35f, 0.20f, 0.08f }, 0.8f, None, 0.f, 0 },                   // 3 brass
		{ { 0.34f, 0.22f, 0.46f }, 0.20f, { 0.85f, 0.45f, 0.12f }, 1.2f, None, 0.f, 0 },                   // 4 case-hardened
		{ { 0.10f, 0.14f, 0.27f }, 0.13f, { 1.f, 0.76f, 0.33f }, 1.4f, None, 0.f, 0 },                     // 5 gold-inlaid on blued
		{ { 0.40f, 0.40f, 0.41f }, 0.27f, { 1.f, 0.76f, 0.33f }, 1.4f, None, 0.f, 0 },                     // 6 Damascus, gold inlay
		{ { 0.022f, 0.021f, 0.021f }, 0.42f, { 0.06f, 0.025f, 0.012f }, 1.f, { 1.f, 0.30f, 0.055f }, 0.15f, 1 }, // 7 ember
		{ { 0.13f, 0.13f, 0.14f }, 0.07f, { 1.f, 0.80f, 0.40f }, 1.6f, None, 0.f, 0 },                     // 8 black chrome, gold
		{ { 0.10f, 0.105f, 0.115f }, 0.34f, { 0.2f, 0.4f, 0.6f }, 1.f, { 0.50f, 0.78f, 1.f }, 0.12f, 2 },    // 9 spectral
		{ { 0.95f, 0.62f, 0.22f }, 0.12f, { 1.f, 0.85f, 0.4f }, 1.f, { 0.62f, 1.f, 0.35f }, 0.025f, 3 },     // 10 Bentley gold
	};
	return T[FMath::Clamp(Level, 1, 10) - 1];
}

UStaticMeshComponent* ULDSForgeLibrary::AddPart(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, const FVector& Loc, const FRotator& Rot, const FVector& Scale, UMaterialInterface* Mat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	C->SetCollisionProfileName(TEXT("NoCollision"));
	C->SetCastShadow(false);
	C->SetupAttachment(Parent ? Parent : Owner->GetRootComponent());
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	if (Mat)
	{
		C->SetMaterial(0, Mat);
	}
	C->RegisterComponent();
	return C;
}

float ULDSForgeLibrary::Beat(int32 Pulse, float T)
{
	switch (Pulse)
	{
	case 1: return FMath::Sin(T * 2.3f) * 0.12f + FMath::Sin(T * 5.1f) * 0.08f + 0.9f;
	case 2: return FMath::Sin(T * 1.1f) * 0.25f + 0.8f;
	case 3: return FMath::Sin(T * 0.8f) * 0.15f + 0.85f;
	default: return 1.f;
	}
}

namespace
{
	/**
	 * Placed actors build their visuals in constructors, and a cooked build constructs them on the async loading
	 * thread. Setting MID parameters there asserts (FRendererModule::InvalidatePathTracedOutput needs the game thread),
	 * so off the game thread the parameters are applied on the next game-thread tick instead.
	 */
	void ApplyMidParams(UMaterialInstanceDynamic* D, TFunction<void(UMaterialInstanceDynamic*)> Fn)
	{
		if (IsInGameThread())
		{
			Fn(D);
			return;
		}
		AsyncTask(ENamedThreads::GameThread, [W = TWeakObjectPtr<UMaterialInstanceDynamic>(D), Fn = MoveTemp(Fn)]()
		{
			if (UMaterialInstanceDynamic* M = W.Get()) { Fn(M); }
		});
	}
}

UMaterialInstanceDynamic* ULDSForgeLibrary::MakeMetal(UObject* Outer, const FLinearColor& Base, float Roughness, const FLinearColor& Glow, float GlowStrength, float Metallic)
{
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Forge/M_Forge.M_Forge"));
	if (!M)
	{
		M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/M_WorldTint.M_WorldTint"));
	}
	if (!M)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, Outer);
	ApplyMidParams(D, [=](UMaterialInstanceDynamic* M)
	{
		M->SetVectorParameterValue(TEXT("Tint"), Base);
		M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
		M->SetVectorParameterValue(TEXT("GlowColour"), Glow);
		M->SetScalarParameterValue(TEXT("Glow"), GlowStrength);
		M->SetScalarParameterValue(TEXT("Emissive"), GlowStrength);   // M_WorldTint fallback
	});
	return D;
}

UMaterialInstanceDynamic* ULDSForgeLibrary::MakeFinish(UObject* Outer, int32 Level)
{
	const FLDSFinishLook& L = LookFor(Level);
	UMaterialInstanceDynamic* D = MakeMetal(Outer, L.Base, L.Roughness, L.GlowColour, L.GlowStrength);
	if (D)
	{
		ApplyMidParams(D, [Accent = L.Accent, Amount = L.AccentAmount](UMaterialInstanceDynamic* M)
		{
			M->SetVectorParameterValue(TEXT("Accent"), Accent);
			M->SetScalarParameterValue(TEXT("AccentAmount"), Amount);
		});
	}
	return D;
}

UMaterialInstanceDynamic* ULDSForgeLibrary::MakeGlow(UObject* Outer, const FLinearColor& Colour, float Intensity, float Opacity)
{
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Drops/M_DropGlow.M_DropGlow"));
	if (!M)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, Outer);
	ApplyMidParams(D, [=](UMaterialInstanceDynamic* M)
	{
		M->SetVectorParameterValue(TEXT("Tint"), Colour);
		M->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		M->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	});
	return D;
}

bool ULDSForgeFinishSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && W->GetNetMode() != NM_DedicatedServer;
}

void ULDSForgeFinishSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ULDSViewModelComponent* VM = Pawn ? Pawn->FindComponentByClass<ULDSViewModelComponent>() : nullptr;
	USkeletalMeshComponent* Gun = VM ? VM->GetGunMesh() : nullptr;
	if (!Gun || !Gun->GetSkeletalMeshAsset())
	{
		return;
	}
	int32 Level = DebugLevel;
	if (Level < 0)
	{
		Level = 0;
		const ULDSWeaponComponent* Wpn = Pawn->FindComponentByClass<ULDSWeaponComponent>();
		const ULDSShopComponent* Shop = ULDSShopComponent::Get(Pawn);
		if (Wpn && Shop)
		{
			Level = Shop->GetForgeLevel(Wpn->GetCurrentWeapon().Key);
		}
	}
	const int32 Finish = FMath::Clamp(Level, 0, 10);

	// A new mesh (weapon swap): the view model has put its own materials back; forget what we remembered.
	if (Dressed != Gun || DressedAsset.Get() != Gun->GetSkeletalMeshAsset())
	{
		Dressed = Gun;
		DressedAsset = Gun->GetSkeletalMeshAsset();
		Originals.Reset();
		DressedLevel = 0;
	}
	const int32 N = Gun->GetNumMaterials();
	if (Finish == 0)
	{
		if (DressedLevel > 0)
		{
			for (int32 i = 0; i < Originals.Num() && i < N; ++i)
			{
				Gun->SetMaterial(i, Originals[i]);
			}
			Originals.Reset();
			DressedLevel = 0;
		}
		return;
	}
	TObjectPtr<UMaterialInstanceDynamic>& Slot = Mids.FindOrAdd(Finish);
	if (!Slot)
	{
		Slot = ULDSForgeLibrary::MakeFinish(this, Finish);
	}
	if (!Slot)
	{
		return;
	}
	if (Originals.Num() == 0)
	{
		for (int32 i = 0; i < N; ++i)
		{
			Originals.Add(Gun->GetMaterial(i));
		}
	}
	for (int32 i = 0; i < N; ++i)
	{
		if (Gun->GetMaterial(i) != Slot)
		{
			Gun->SetMaterial(i, Slot);
		}
	}
	DressedLevel = Finish;
	const FLDSFinishLook& L = ULDSForgeLibrary::LookFor(Finish);
	if (L.Pulse)
	{
		Slot->SetScalarParameterValue(TEXT("Glow"), L.GlowStrength * ULDSForgeLibrary::Beat(L.Pulse, W->GetTimeSeconds()));
	}
}
