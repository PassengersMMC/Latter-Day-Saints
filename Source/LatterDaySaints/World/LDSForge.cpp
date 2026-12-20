#include "World/LDSForge.h"
#include "Audio/LDSSound.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Async/Async.h"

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
	const FLinearColor ForgeSoot(0.012f, 0.011f, 0.010f);
	const FLinearColor ForgeIron(0.035f, 0.035f, 0.038f);
	const FLinearColor ForgeSteel(0.09f, 0.09f, 0.10f);
	const FLinearColor ForgeWood(0.075f, 0.040f, 0.020f);
	const FLinearColor ForgeLeather(0.05f, 0.028f, 0.016f);
	// the brick of the piers and the grey of the hearth stone and mantel (tints of the world-aligned brick texture)
	const FLinearColor ForgeBrick(0.95f, 0.70f, 0.58f);
	const FLinearColor ForgeGranite(0.30f, 0.29f, 0.28f);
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

UStaticMeshComponent* ALDSForge::StoneBlock(const TCHAR* Name, const TCHAR* Shape, const FVector& Loc, const FVector& Scale, const FLinearColor& Tint, float Tile, const FRotator& Rot)
{
	UStaticMeshComponent* C = AddMesh(Name, Shape, Loc, Rot, Scale);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Forge/M_ForgeStone.M_ForgeStone"));
	UMaterialInstanceDynamic* M = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
	if (M)
	{
		// The constructor runs on the async loading thread in a cooked build, where setting MID parameters asserts
		// (InvalidatePathTracedOutput): set them on the game thread, as LDSForgeFinish does.
		auto Apply = [Tint, Tile](UMaterialInstanceDynamic* D)
		{
			D->SetVectorParameterValue(TEXT("Tint"), Tint);
			D->SetScalarParameterValue(TEXT("Tile"), Tile);
			D->SetScalarParameterValue(TEXT("Roughness"), 0.92f);
		};
		if (IsInGameThread())
		{
			Apply(M);
		}
		else
		{
			AsyncTask(ENamedThreads::GameThread, [W = TWeakObjectPtr<UMaterialInstanceDynamic>(M), Apply]()
			{
				if (UMaterialInstanceDynamic* D = W.Get()) Apply(D);
			});
		}
	}
	else
	{
		// before the material is built (tools/unreal/build_forge_assets.py): a plain stone colour
		M = ULDSForgeLibrary::MakeMetal(this, Tint * 0.12f, 0.9f, FLinearColor::Black, 0.f, 0.f);
	}
	if (M)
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
	StoneBlock(TEXT("Foot"), ForgeShapeCube, FVector(0, 0, 10), FVector(1.0f, 1.4f, 0.2f), ForgeGranite, 0.8f);
	StoneBlock(TEXT("PierL"), ForgeShapeCube, FVector(0, -50, 50), FVector(0.86f, 0.30f, 0.62f), ForgeBrick, 0.7f);
	StoneBlock(TEXT("PierR"), ForgeShapeCube, FVector(0, 50, 50), FVector(0.86f, 0.30f, 0.62f), ForgeBrick, 0.7f);
	StoneBlock(TEXT("Back"), ForgeShapeCube, FVector(-23, 0, 50), FVector(0.40f, 0.72f, 0.62f), ForgeBrick, 0.7f);
	StoneBlock(TEXT("Mantel"), ForgeShapeCube, FVector(0, 0, 88), FVector(0.94f, 1.36f, 0.16f), ForgeGranite, 0.8f);
	Block(TEXT("Soot"), ForgeShapeCube, FVector(-2, 0, 46), FVector(0.04f, 0.70f, 0.50f), ForgeSoot, 1.f);
	Block(TEXT("Hearth"), ForgeShapeCube, FVector(20, 0, 21.5f), FVector(0.44f, 0.70f, 0.04f), ForgeSoot, 1.f);
	// the iron hood and flue, and the little bars across the hearth mouth
	Block(TEXT("Hood"), ForgeShapeCube, FVector(-2, 0, 120), FVector(0.6f, 0.9f, 0.5f), ForgeIron, 0.62f);
	Block(TEXT("Flue"), ForgeShapeCylinder, FVector(-2, 0, 170), FVector(0.28f, 0.28f, 0.5f), ForgeIron, 0.62f);
	// anvil with horn, and a hammer laid across it
	Block(TEXT("AnvilBlock"), ForgeShapeCylinder, FVector(10, 98, 8), FVector(0.30f, 0.30f, 0.16f), ForgeWood, 0.85f);
	Block(TEXT("AnvilFoot"), ForgeShapeCube, FVector(10, 98, 22), FVector(0.26f, 0.30f, 0.12f), ForgeSteel, 0.5f);
	Block(TEXT("AnvilWaist"), ForgeShapeCube, FVector(10, 98, 36), FVector(0.14f, 0.16f, 0.20f), ForgeSteel, 0.5f);
	Block(TEXT("AnvilFace"), ForgeShapeCube, FVector(10, 98, 50), FVector(0.18f, 0.44f, 0.09f), FLinearColor(0.22f, 0.22f, 0.24f), 0.3f);
	Block(TEXT("AnvilHorn"), ForgeShapeCone, FVector(10, 130, 50), FVector(0.14f, 0.14f, 0.24f), FLinearColor(0.22f, 0.22f, 0.24f), 0.3f, FRotator(0.f, 0.f, -90.f));
	Block(TEXT("HammerHandle"), ForgeShapeCylinder, FVector(14, 96, 56), FVector(0.025f, 0.025f, 0.42f), ForgeWood, 0.8f, FRotator(90.f, 0.f, 0.f));
	Block(TEXT("HammerHead"), ForgeShapeCube, FVector(-4, 96, 57), FVector(0.07f, 0.07f, 0.16f), ForgeSteel, 0.4f);
	// a quenching tub behind the anvil
	Block(TEXT("Tub"), ForgeShapeCylinder, FVector(-42, 96, 22), FVector(0.42f, 0.42f, 0.44f), ForgeWood, 0.85f);
	Block(TEXT("TubWater"), ForgeShapeCylinder, FVector(-42, 96, 43.5f), FVector(0.37f, 0.37f, 0.004f), ForgeSoot, 0.08f);
	// bellows on the left: two boards hinged at the nozzle end, a pleated leather body, a lever, and the pipe through the pier
	Block(TEXT("BellowsStand"), ForgeShapeCube, FVector(22, -128, 14), FVector(0.30f, 0.44f, 0.28f), ForgeWood, 0.85f);
	Block(TEXT("BellowsLow"), ForgeShapeCube, FVector(22, -128, 30), FVector(0.34f, 0.52f, 0.025f), ForgeWood, 0.8f);
	Block(TEXT("BellowsHigh"), ForgeShapeCube, FVector(22, -128, 46), FVector(0.34f, 0.52f, 0.025f), ForgeWood, 0.8f, FRotator(0.f, 0.f, -10.f));
	Block(TEXT("BellowsBody"), ForgeShapeCube, FVector(22, -122, 38), FVector(0.31f, 0.44f, 0.11f), ForgeLeather, 0.7f, FRotator(0.f, 0.f, -5.f));
	for (int32 i = 0; i < 3; ++i)
	{
		Block(*FString::Printf(TEXT("BellowsRib%d"), i), ForgeShapeCube, FVector(22, -108.f - i * 16.f, 38.f + i * 1.5f), FVector(0.33f, 0.014f, 0.115f + i * 0.005f), FLinearColor(0.02f, 0.012f, 0.008f), 0.8f, FRotator(0.f, 0.f, -5.f));
	}
	Block(TEXT("BellowsLever"), ForgeShapeCylinder, FVector(22, -166, 70), FVector(0.025f, 0.025f, 0.5f), ForgeWood, 0.8f, FRotator(0.f, 0.f, 24.f));
	Block(TEXT("BellowsPipe"), ForgeShapeCylinder, FVector(22, -78, 36), FVector(0.045f, 0.045f, 0.42f), ForgeIron, 0.6f, FRotator(0.f, 0.f, 90.f));
	// coals
	for (int32 i = 0; i < 14; ++i)
	{
		UStaticMeshComponent* C = AddMesh(*FString::Printf(TEXT("Coal%d"), i), ForgeShapeCube, FVector(24 + (i % 2) * 10, -26 + (i % 7) * 8.5f + (i > 6 ? 4 : 0), 25 + (i > 6 ? 7 : 0)),
			FRotator(i * 20.f, i * 33.f, 0.f), FVector(0.09f + (i % 3) * 0.03f));
		C->SetCollisionProfileName(TEXT("NoCollision"));
		Coals.Add(C);
	}
	Ashlar = AddMesh(TEXT("Ashlar"), ForgeShapeCube, FVector(30, 0, 150), FRotator::ZeroRotator, FVector(0.28f));
	Ashlar->SetCollisionProfileName(TEXT("NoCollision"));
	Shaft = AddMesh(TEXT("Shaft"), ForgeShapeCylinder, FVector(30, 0, 1500), FRotator::ZeroRotator, FVector(0.6f, 0.6f, 30.f));
	Shaft->SetCollisionProfileName(TEXT("NoCollision"));
	Shaft->SetCastShadow(false);
	// A 30 m column read as a white pillar through the smithy roof in daylight; the glow of the coals and the light mark the forge.
	Shaft->SetVisibility(false);
	// The light sat 12 cm off the hood and burnt a white hot-spot into it; it stands out in the room and is a lot gentler.
	Fire = AddLight(TEXT("Fire"), FVector(64, 0, 72), FLinearColor(1.f, 0.55f, 0.20f), 0.9f, 300.f);
}

void ALDSForge::BeginPlay()
{
	Super::BeginPlay();
	for (UStaticMeshComponent* C : Coals)
	{
		if (UMaterialInstanceDynamic* M = ULDSForgeLibrary::MakeMetal(this, FLinearColor(0.02f, 0.01f, 0.006f), 1.f, FLinearColor(1.f, 0.24f, 0.035f), 0.6f, 0.f))
		{
			C->SetMaterial(0, M);
		}
	}
	if (UMaterialInstanceDynamic* M = ULDSForgeLibrary::MakeMetal(this, FLinearColor(0.46f, 0.26f, 0.07f), 0.36f, FLinearColor(1.f, 0.5f, 0.12f), 0.07f))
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
	Fire->SetIntensity(0.9f + FMath::Sin(Time * 9.f) * 0.18f + FMath::Sin(Time * 5.3f) * 0.11f);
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
	{
		// the quench follows the hammer: the blade goes into the tub
		TWeakObjectPtr<ALDSForge> WeakThis(this);
		FTimerHandle QuenchTimer;
		GetWorldTimerManager().SetTimer(QuenchTimer, FTimerDelegate::CreateLambda([WeakThis]()
		{
			if (ALDSForge* F = WeakThis.Get())
			{
				ULDSSound::PlayNamedAtLocation(F, TEXT("forge_quench"), F->GetActorLocation() + FVector(0.f, 0.f, 60.f), ELDSAttenuation::World);
			}
		}), 0.9f, false);
	}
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
