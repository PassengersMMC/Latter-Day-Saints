#include "World/LDSWallBuy.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Weapons/LDSWeaponTypes.h"
#include "World/LDSShopComponent.h"

ALDSWallBuy::ALDSWallBuy()
{
	InteractRadius = 170.f;   // the browser's chalk reach
	Drawing = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Drawing"));
	Drawing->SetupAttachment(Root);
	Drawing->SetCollisionProfileName(TEXT("NoCollision"));
	Drawing->SetCastShadow(false);
	Drawing->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Label = AddText(TEXT("Label"), TEXT(""), FVector(3.f, 0.f, -78.f), FRotator(0.f, 180.f, 0.f), 13.f, FColor(235, 230, 214));
}

void ALDSWallBuy::BeginPlay()
{
	Super::BeginPlay();
	UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Weapons.DT_Weapons"));
	const FLDSWeaponRow* Row = Table ? Table->FindRow<FLDSWeaponRow>(WeaponKey, TEXT("WallBuy")) : nullptr;
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("[wallbuy] no weapon row %s"), *WeaponKey.ToString());
		return;
	}
	DisplayName = Row->DisplayName.ToString();
	Slot = Row->Slot;
	Label->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  %s"), *DisplayName, *Points(Cost))));
	BuildDrawing(*Row);
}

void ALDSWallBuy::BuildDrawing(const FLDSWeaponRow& Row)
{
	const FString VM = Row.ViewModel.ToString();
	const FString Path = FString::Printf(TEXT("/Game/Imported/BrowserGame/Viewmodels/%s/%s/SkeletalMeshes/%s.%s"), *VM, *VM,
		*Row.ViewModelMesh.ToString(), *Row.ViewModelMesh.ToString());
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *Path);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[wallbuy] no mesh %s"), *Path);
		return;
	}
	Drawing->SetSkeletalMesh(Mesh);
	const FBoxSphereBounds B = Mesh->GetBounds();
	const FVector E = B.BoxExtent;
	// Axis ranking of the mesh: longest runs along the wall, shortest points out of it, the other is up.
	int32 Order[3] = { 0, 1, 2 };
	Algo::Sort(Order, [&E](int32 A, int32 C) { return E[A] > E[C]; });
	const int32 L = Order[0], M = Order[1], S = Order[2];
	FVector Col[3];
	Col[L] = FVector(0, 1, 0);
	Col[S] = FVector(1, 0, 0);
	Col[M] = FVector(0, 0, 1);
	if (((Col[0] ^ Col[1]) | Col[2]) < 0.f)
	{
		Col[S] = -Col[S];
	}
	const FQuat Spin(FVector(1, 0, 0), FMath::DegreesToRadians(DrawingRoll));
	const FQuat Q = Spin * FBasisVectorMatrix(Col[0], Col[1], Col[2], FVector::ZeroVector).ToQuat();
	const float Fit = DrawingLength / FMath::Max(1.f, 2.f * E[L]);
	FVector Scale(Fit);
	Scale[S] = Fit * 0.04f;   // flat against the wall
	Drawing->SetRelativeRotation(Q);
	Drawing->SetRelativeScale3D(Scale);
	Drawing->SetRelativeLocation(FVector(2.f, 0.f, 14.f) - Q.RotateVector(B.Origin * Scale));

	if (UMaterialInterface* Chalk = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/M_Chalk.M_Chalk")))
	{
		for (int32 i = 0; i < Drawing->GetNumMaterials(); ++i)
		{
			Drawing->SetMaterial(i, Chalk);
		}
	}
}

bool ALDSWallBuy::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	if (DisplayName.IsEmpty())
	{
		return false;
	}
	const ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	if (Shop && Shop->HasWeapon(WeaponKey))
	{
		OutPrompt = FText::FromString(FString::Printf(TEXT("%s  ·  you carry it"), *DisplayName));
	}
	else
	{
		OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  Take the %s off the wall  ·  %s points"), *DisplayName.ToLower(), *Points(Cost)));
	}
	return true;
}

FText ALDSWallBuy::Interact(APawn* User)
{
	ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	ULDSWeaponComponent* Weapons = User ? User->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
	if (!Shop || !Weapons)
	{
		return FText::GetEmpty();
	}
	if (Shop->HasWeapon(WeaponKey))
	{
		return Deny(TEXT("You carry it already"));
	}
	if (!Spend(User, Cost))
	{
		return FText::FromString(FString::Printf(TEXT("Not enough points  ·  %s for the %s"), *Points(Cost), *DisplayName.ToLower()));
	}
	ResultSound = TEXT("purchase");
	Weapons->GiveWeapon(WeaponKey);
	Shop->RecordWeapon(WeaponKey, Slot);
	return FText::FromString(FString::Printf(TEXT("%s  ·  off the wall"), *DisplayName));
}
