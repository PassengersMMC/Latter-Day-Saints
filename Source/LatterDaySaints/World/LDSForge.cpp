#include "World/LDSForge.h"
#include "Audio/LDSSound.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Progression/LDSProgressionSubsystem.h"
#include "UI/LDSHUDSubsystem.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Weapons/LDSWeaponTypes.h"
#include "World/LDSForgeFinish.h"
#include "World/LDSShopComponent.h"

namespace
{
	const TCHAR* ForgeShapeCube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* ForgeShapeCylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* ForgeShapeCone = TEXT("/Engine/BasicShapes/Cone.Cone");
	const FLinearColor ForgeStone(0.20f, 0.185f, 0.16f);
	const FLinearColor ForgeSoot(0.012f, 0.011f, 0.010f);
	const FLinearColor ForgeSteel(0.09f, 0.09f, 0.10f);
}

UStaticMeshComponent* ALDSForge::Block(const TCHAR* Name, const TCHAR* Shape, const FVector& Loc, const FVector& Scale, const FLinearColor& Colour, float Rough, const FRotator& Rot)
{
	UStaticMeshComponent* C = AddMesh(Name, Shape, Loc, Rot, Scale);
	if (UMaterialInstanceDynamic* M = ULDSForgeLibrary::MakeMetal(this, Colour, Rough, FLinearColor::Black, 0.f, Colour.R < 0.1f && Rough < 0.5f ? 0.8f : 0.f))
	{
		C->SetMaterial(0, M);
	}
	return C;
}

ALDSForge::ALDSForge()
{
	bSnapToFloor = true;
	InteractOffset = FVector(60.f, 0.f, 90.f);
	InteractRadius = 230.f;
	// The browser's metres (x right, y up, z front) become UE cm (Y right, Z up, X front); basic shapes are 100 cm across.
	Block(TEXT("Foot"), ForgeShapeCube, FVector(0, 0, 10), FVector(1.0f, 1.4f, 0.2f), ForgeStone, 0.9f);
	Block(TEXT("PierL"), ForgeShapeCube, FVector(0, -50, 50), FVector(0.86f, 0.30f, 0.62f), ForgeStone, 0.9f);
	Block(TEXT("PierR"), ForgeShapeCube, FVector(0, 50, 50), FVector(0.86f, 0.30f, 0.62f), ForgeStone, 0.9f);
	Block(TEXT("Back"), ForgeShapeCube, FVector(-23, 0, 50), FVector(0.40f, 0.72f, 0.62f), ForgeStone, 0.9f);
	Block(TEXT("Mantel"), ForgeShapeCube, FVector(0, 0, 88), FVector(0.94f, 1.36f, 0.16f), ForgeStone, 0.9f);
	Block(TEXT("Soot"), ForgeShapeCube, FVector(-2, 0, 46), FVector(0.04f, 0.70f, 0.50f), ForgeSoot, 1.f);
	Block(TEXT("Hearth"), ForgeShapeCube, FVector(20, 0, 21.5f), FVector(0.44f, 0.70f, 0.04f), ForgeSoot, 1.f);
	Block(TEXT("Hood"), ForgeShapeCube, FVector(-2, 0, 120), FVector(0.6f, 0.9f, 0.5f), ForgeSteel, 0.45f);
	Block(TEXT("Flue"), ForgeShapeCylinder, FVector(-2, 0, 170), FVector(0.28f, 0.28f, 0.5f), ForgeSteel, 0.45f);
	// anvil with horn
	Block(TEXT("AnvilFoot"), ForgeShapeCube, FVector(10, 98, 6), FVector(0.26f, 0.30f, 0.12f), ForgeSteel, 0.5f);
	Block(TEXT("AnvilWaist"), ForgeShapeCube, FVector(10, 98, 25), FVector(0.14f, 0.16f, 0.26f), ForgeSteel, 0.5f);
	Block(TEXT("AnvilFace"), ForgeShapeCube, FVector(10, 98, 43), FVector(0.18f, 0.44f, 0.10f), FLinearColor(0.35f, 0.35f, 0.37f), 0.25f);
	Block(TEXT("AnvilHorn"), ForgeShapeCone, FVector(10, 130, 43), FVector(0.14f, 0.14f, 0.24f), FLinearColor(0.35f, 0.35f, 0.37f), 0.25f, FRotator(0.f, 0.f, -90.f));
	// coals
	for (int32 i = 0; i < 14; ++i)
	{
		UStaticMeshComponent* C = AddMesh(*FString::Printf(TEXT("Coal%d"), i), ForgeShapeCube, FVector(24 + (i % 2) * 10, -26 + (i % 7) * 8.5f + (i > 6 ? 4 : 0), 25 + (i > 6 ? 7 : 0)),
			FRotator(i * 20.f, i * 33.f, 0.f), FVector(0.09f + (i % 3) * 0.03f));
		C->SetCollisionProfileName(TEXT("NoCollision"));
		Coals.Add(C);
	}
	Ashlar = AddMesh(TEXT("Ashlar"), ForgeShapeCube, FVector(30, 0, 150), FRotator::ZeroRotator, FVector(0.34f));
	Ashlar->SetCollisionProfileName(TEXT("NoCollision"));
	Shaft = AddMesh(TEXT("Shaft"), ForgeShapeCylinder, FVector(30, 0, 1500), FRotator::ZeroRotator, FVector(0.6f, 0.6f, 30.f));
	Shaft->SetCollisionProfileName(TEXT("NoCollision"));
	Shaft->SetCastShadow(false);
	Fire = AddLight(TEXT("Fire"), FVector(40, 0, 140), FLinearColor(1.f, 0.60f, 0.24f), 3.f, 500.f);
}

void ALDSForge::BeginPlay()
{
	Super::BeginPlay();
	for (UStaticMeshComponent* C : Coals)
	{
		if (UMaterialInstanceDynamic* M = ULDSForgeLibrary::MakeMetal(this, FLinearColor(0.02f, 0.01f, 0.006f), 1.f, FLinearColor(1.f, 0.30f, 0.05f), 3.4f, 0.f))
		{
			C->SetMaterial(0, M);
		}
	}
	if (UMaterialInstanceDynamic* M = ULDSForgeLibrary::MakeMetal(this, FLinearColor(0.95f, 0.62f, 0.22f), 0.22f, FLinearColor(1.f, 0.55f, 0.15f), 0.35f))
	{
		Ashlar->SetMaterial(0, M);
	}
	if (UMaterialInstanceDynamic* M = ULDSForgeLibrary::MakeGlow(this, FLinearColor(1.f, 0.69f, 0.38f), 0.7f, 0.07f))
	{
		Shaft->SetMaterial(0, M);
	}
}

void ALDSForge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	Ashlar->SetRelativeRotation(FRotator(8.6f, FMath::RadiansToDegrees(Time * 0.9f), 0.f));
	Ashlar->SetRelativeLocation(FVector(30.f, 0.f, 150.f + FMath::Sin(Time * 2.f) * 5.f));
	Fire->SetIntensity(2.6f + FMath::Sin(Time * 9.f) * 0.5f + FMath::Sin(Time * 5.3f) * 0.3f);
}

bool ALDSForge::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	const ULDSWeaponComponent* Wpn = User ? User->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
	const ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	if (!Wpn || !Shop)
	{
		return false;
	}
	const FName Key = Wpn->GetCurrentWeapon().Key;
	const int32 Next = Shop->GetForgeLevel(Key) + 1;
	OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  The forge  ·  %s points  ·  %s"),
		*Points(ULDSShopComponent::ForgeCost(Next - 1)), *FString(ULDSShopComponent::FinishName(Next)).ToLower()));
	return true;
}

FText ALDSForge::Interact(APawn* User)
{
	ULDSWeaponComponent* Wpn = User ? User->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
	ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	if (!Wpn || !Shop)
	{
		return FText::GetEmpty();
	}
	const FName Key = Wpn->GetCurrentWeapon().Key;
	const int32 Cost = ULDSShopComponent::ForgeCost(Shop->GetForgeLevel(Key));
	if (!Spend(User, Cost))
	{
		return Deny(FString::Printf(TEXT("Not enough points  ·  %s to forge it"), *Points(Cost)));
	}
	const int32 Level = Shop->ForgeWeapon(Key);
	ResultSound = TEXT("perk");
	ULDSSound::PlayNamedAtLocation(this, TEXT("forge_hammer"), GetActorLocation() + FVector(0.f, 0.f, 90.f), ELDSAttenuation::World);
	const FLDSWeaponRow& Row = Wpn->GetCurrentRow();
	const FString Name = Row.DisplayName.ToString().ToLower();
	const bool bMelee = Row.Kind == TEXT("melee");
	const FString Sub = FString::Printf(TEXT("Forge level %d  ·  +%d%% force  ·  %s%s"), Level, 25 * Level, ULDSShopComponent::FinishLine(Level),
		bMelee ? TEXT("") : TEXT(", and a deeper magazine"));
	Shop->ClientNotify(FString::Printf(TEXT("%s %s"), ULDSShopComponent::FinishName(Level), *Name), Sub, NAME_None, 4.5f,
		FString::Printf(TEXT("You forged the %s to level %d."), *Name, Level));
	if (ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this))
	{
		P->BumpStat(TEXT("forged"));
	}
	return FText::GetEmpty();
}
