#include "World/LDSPerkMachine.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* Cylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
}

FString ALDSPerkMachine::PerkName(ELDSPerk P)
{
	switch (P)
	{
	case ELDSPerk::Tonic: return TEXT("Tyler's Tonic");
	case ELDSPerk::Fizz: return TEXT("Fellowcraft Fizz");
	case ELDSPerk::Punch: return TEXT("Plumb Line Punch");
	case ELDSPerk::Ale: return TEXT("Acacia Ale");
	case ELDSPerk::Lager: return TEXT("Level Lager");
	default: return TEXT("Keystone Kola");
	}
}

FString ALDSPerkMachine::PerkEffect(ELDSPerk P)
{
	switch (P)
	{
	case ELDSPerk::Tonic: return TEXT("A good deal more health");
	case ELDSPerk::Fizz: return TEXT("Reload twice as fast");
	case ELDSPerk::Punch: return TEXT("Every hit lands harder");
	case ELDSPerk::Ale: return TEXT("Health returns sooner and faster");
	case ELDSPerk::Lager: return TEXT("Quicker on your feet");
	default: return TEXT("Bigger magazines");
	}
}

int32 ALDSPerkMachine::PerkCost(ELDSPerk P)
{
	switch (P)
	{
	case ELDSPerk::Tonic: return 2500;
	case ELDSPerk::Fizz: return 2000;
	case ELDSPerk::Punch: return 2000;
	case ELDSPerk::Ale: return 1500;
	case ELDSPerk::Lager: return 1800;
	default: return 1500;
	}
}

FLinearColor ALDSPerkMachine::PerkColour(ELDSPerk P)
{
	switch (P)
	{
	case ELDSPerk::Tonic: return FLinearColor::FromSRGBColor(FColor(0xc0, 0x39, 0x2b));
	case ELDSPerk::Fizz: return FLinearColor::FromSRGBColor(FColor(0x2e, 0x86, 0xde));
	case ELDSPerk::Punch: return FLinearColor::FromSRGBColor(FColor(0xd9, 0xae, 0x52));
	case ELDSPerk::Ale: return FLinearColor::FromSRGBColor(FColor(0x3f, 0xa3, 0x4d));
	case ELDSPerk::Lager: return FLinearColor::FromSRGBColor(FColor(0x8e, 0x5b, 0xd6));
	default: return FLinearColor::FromSRGBColor(FColor(0xe6, 0x7e, 0x22));
	}
}

ALDSPerkMachine::ALDSPerkMachine()
{
	bSnapToFloor = true;
	InteractOffset = FVector(40.f, 0.f, 90.f);
	// Cube/cylinder/sphere basic shapes are 100 cm across.
	Body = AddMesh(TEXT("Body"), Cube, FVector(0.f, 0.f, 95.f), FRotator::ZeroRotator, FVector(0.80f, 0.62f, 1.80f));
	AddMesh(TEXT("Plinth"), Cube, FVector(0.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.92f, 0.74f, 0.12f));
	Cap = AddMesh(TEXT("Cap"), Cube, FVector(0.f, 0.f, 188.f), FRotator::ZeroRotator, FVector(0.90f, 0.72f, 0.12f));
	Window = AddMesh(TEXT("Window"), Cube, FVector(40.f, 0.f, 112.f), FRotator::ZeroRotator, FVector(0.04f, 0.46f, 0.62f));
	Bottle = AddMesh(TEXT("Bottle"), Cylinder, FVector(43.f, 0.f, 108.f), FRotator::ZeroRotator, FVector(0.17f, 0.17f, 0.46f));
	Lamp = AddMesh(TEXT("Lamp"), Sphere, FVector(0.f, 0.f, 204.f), FRotator::ZeroRotator, FVector(0.26f));
	AddMesh(TEXT("Slot"), Cube, FVector(40.f, 0.f, 36.f), FRotator::ZeroRotator, FVector(0.04f, 0.5f, 0.18f));
	Window->SetCollisionProfileName(TEXT("NoCollision"));
	Bottle->SetCollisionProfileName(TEXT("NoCollision"));
	Lamp->SetCollisionProfileName(TEXT("NoCollision"));
	Title = AddText(TEXT("Title"), TEXT(""), FVector(41.f, 0.f, 168.f), FRotator(0.f, 0.f, 0.f), 9.f, FColor(250, 240, 215));
	Glow = AddLight(TEXT("Glow"), FVector(60.f, 0.f, 150.f), FLinearColor::White, 7.f, 450.f);
}

void ALDSPerkMachine::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor C = PerkColour(Perk);
	Tint(Body, C * 0.42f, 0.f, 0.45f);
	Tint(Cap, C * 0.2f, 0.f, 0.5f);
	Tint(Window, FLinearColor(0.02f, 0.02f, 0.02f), 0.f, 0.15f);
	Tint(Bottle, C, 0.6f, 0.2f);
	Tint(Lamp, C, 5.f, 0.3f);
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* M : Meshes)
	{
		if (M->GetName() == TEXT("Plinth") || M->GetName() == TEXT("Slot"))
		{
			Tint(M, FLinearColor(0.03f, 0.03f, 0.03f), 0.f, 0.7f);
		}
	}
	Title->SetText(FText::FromString(PerkName(Perk).ToUpper()));
	Glow->SetLightColor(C);
}

void ALDSPerkMachine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	Glow->SetIntensity(6.f + FMath::Sin(Time * 3.f + GetActorLocation().X) * 1.5f);
}

bool ALDSPerkMachine::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	const ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	if (Shop && Shop->HasPerk(Perk))
	{
		OutPrompt = FText::FromString(FString::Printf(TEXT("%s  ·  already drunk"), *PerkName(Perk)));
	}
	else
	{
		OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  %s  ·  %s points  ·  %s"), *PerkName(Perk), *Points(PerkCost(Perk)), *PerkEffect(Perk)));
	}
	return true;
}

FText ALDSPerkMachine::Interact(APawn* User)
{
	ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	if (!Shop)
	{
		return FText::GetEmpty();
	}
	if (Shop->HasPerk(Perk))
	{
		return Deny(TEXT("You have already had that one"));
	}
	if (!Spend(User, PerkCost(Perk)))
	{
		return Deny(FString::Printf(TEXT("Not enough points  ·  %s for the drink"), *Points(PerkCost(Perk))));
	}
	ResultSound = TEXT("perk");
	Shop->GrantPerk(Perk);
	return FText::FromString(FString::Printf(TEXT("%s  ·  %s"), *PerkName(Perk), *PerkEffect(Perk)));
}
