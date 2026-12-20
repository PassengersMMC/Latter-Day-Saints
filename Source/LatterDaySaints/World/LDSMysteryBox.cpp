#include "World/LDSMysteryBox.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DataTable.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Progression/LDSProgressionSubsystem.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Weapons/LDSWeaponTypes.h"
#include "Game/LDSPlayerState.h"
#include "World/LDSShopComponent.h"

namespace
{
	constexpr float RollTime = 1.6f;
	const TCHAR* ChestPath = TEXT("/Game/Imported/BrowserGame/Props/serpentbox/serpentbox/StaticMeshes/chest.chest");
	const TCHAR* CoilPath = TEXT("/Game/Imported/BrowserGame/Props/serpentbox/serpentbox/StaticMeshes/coil.coil");
	const TCHAR* EggPath = TEXT("/Game/Imported/BrowserGame/Props/serpentbox/serpentbox/StaticMeshes/egg.egg");
}

ALDSMysteryBox::ALDSMysteryBox()
{
	bSnapToFloor = true;
	InteractRadius = 230.f;
	InteractOffset = FVector(0.f, 0.f, 50.f);
	Chest = AddMesh(TEXT("Chest"), ChestPath);
	Coil = AddMesh(TEXT("Coil"), CoilPath);
	Egg = AddMesh(TEXT("Egg"), EggPath);
	Coil->SetCollisionProfileName(TEXT("NoCollision"));
	Egg->SetCollisionProfileName(TEXT("NoCollision"));
	Light = AddLight(TEXT("GreenLight"), FVector(0.f, 0.f, 150.f), FLinearColor(0.2f, 1.f, 0.45f), 8.f, 520.f);
	Result = AddText(TEXT("Result"), TEXT(""), FVector(0.f, 0.f, 190.f), FRotator::ZeroRotator, 16.f, FColor(190, 255, 205));
	Result->SetHiddenInGame(true);
}

void ALDSMysteryBox::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSMysteryBox, SpotIndex);
	DOREPLIFETIME(ALDSMysteryBox, bRolling);
	DOREPLIFETIME(ALDSMysteryBox, ResultName);
	DOREPLIFETIME(ALDSMysteryBox, ResultSeq);
}

void ALDSMysteryBox::BeginPlay()
{
	Super::BeginPlay();
	EggBaseZ = Egg->GetRelativeLocation().Z;
	MoveAfter = FMath::RandRange(5, 8);
	// The server picks the spot; a client is moved there by the replicated index.
	if (HasAuthority() && Spots.Num() > 0)
	{
		PlaceAt(FMath::RandRange(0, Spots.Num() - 1));
	}
	else if (SpotIndex >= 0)
	{
		OnRep_Spot();
	}
}

void ALDSMysteryBox::OnRep_Spot()
{
	if (Spots.IsValidIndex(SpotIndex) && !HasAuthority())
	{
		SetActorLocation(Spots[SpotIndex]);
		SetActorRotation(FRotator(0.f, SpotYaws.IsValidIndex(SpotIndex) ? SpotYaws[SpotIndex] : 0.f, 0.f));
		SnapToFloor();
	}
}

void ALDSMysteryBox::OnRep_Rolling()
{
	if (bRolling)
	{
		RollStarted = GetWorld()->GetTimeSeconds();
	}
}

void ALDSMysteryBox::OnRep_ResultSeq()
{
	Result->SetText(FText::FromString(ResultName));
	Result->SetHiddenInGame(false);
	ResultUntil = GetWorld()->GetTimeSeconds() + 3.5f;
}

void ALDSMysteryBox::PlaceAt(int32 Index)
{
	SpotIndex = Index;
	SetActorLocation(Spots[Index]);
	SetActorRotation(FRotator(0.f, SpotYaws.IsValidIndex(Index) ? SpotYaws[Index] : 0.f, 0.f));
	SnapToFloor();
}

void ALDSMysteryBox::MoveOn()
{
	if (Spots.Num() < 2)
	{
		return;
	}
	int32 Next = SpotIndex;
	while (Next == SpotIndex)
	{
		Next = FMath::RandRange(0, Spots.Num() - 1);
	}
	PlaceAt(Next);
	Uses = 0;
	MoveAfter = FMath::RandRange(5, 8);
}

void ALDSMysteryBox::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bRoll = bRolling && Now - RollStarted < RollTime;
	Coil->AddLocalRotation(FRotator(0.f, (bRoll ? 20.f : 0.7f) * 60.f * DeltaSeconds / 3.f, 0.f));
	const float Bob = bRoll ? FMath::Abs(FMath::Sin(Now * 16.f)) * 12.f : FMath::Sin(Now * 1.4f) * 2.f;
	Egg->SetRelativeLocation(FVector(0.f, 0.f, EggBaseZ + Bob));
	Light->SetIntensity(bRoll ? 30.f : 8.f + FMath::Sin(Now * 2.f) * 2.f);
	if (bRolling && !bRoll)
	{
		bRolling = false;
		if (HasAuthority())
		{
			Grant();
		}
	}
	if (Result->bHiddenInGame == false && Now > ResultUntil)
	{
		Result->SetHiddenInGame(true);
	}
	// Face the player's text.
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		FVector Eye; FRotator R;
		PC->GetPlayerViewPoint(Eye, R);
		Result->SetWorldRotation((-R.Vector()).Rotation());
	}
}

bool ALDSMysteryBox::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	if (bRolling)
	{
		return false;
	}
	OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  The serpent's egg  ·  %s points  ·  a weapon by chance"), *Points(Cost)));
	return true;
}

FText ALDSMysteryBox::Interact(APawn* User)
{
	if (bRolling)
	{
		return FText::GetEmpty();
	}
	if (!HasAnythingToGive(ULDSShopComponent::Get(User)))
	{
		return Deny(TEXT("The serpent has nothing left to give you"));
	}
	if (!Spend(User, Cost))
	{
		return Deny(FString::Printf(TEXT("Not enough points  ·  %s for the egg"), *Points(Cost)));
	}
	ResultSound = TEXT("mystery");
	Buyer = User;
	bRolling = true;
	RollStarted = GetWorld()->GetTimeSeconds();
	++Uses;
	if (ULDSProgressionSubsystem* Prog = ULDSProgressionSubsystem::Get(this))
	{
		Prog->BumpStat(TEXT("eggs"));
	}
	return FText::FromString(TEXT("The serpent turns"));
}

bool ALDSMysteryBox::HasAnythingToGive(const ULDSShopComponent* Shop) const
{
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Weapons.DT_Weapons"));
	if (!Shop || !Table)
	{
		return true;   // let the draw itself decide
	}
	for (const FName& Row : Table->GetRowNames())
	{
		if (Row != TEXT("trowel") && !Shop->HasWeapon(Row))
		{
			return true;
		}
	}
	return false;
}

void ALDSMysteryBox::RefundBuyer()
{
	if (APawn* User = Buyer.Get())
	{
		if (ALDSPlayerState* PS = User->GetPlayerState<ALDSPlayerState>())
		{
			const double Coin = PS->DoublePointsUntil;
			PS->DoublePointsUntil = 0.0;   // a refund is not an earning
			PS->AddPoints(Cost);
			PS->DoublePointsUntil = Coin;
		}
	}
	--Uses;
}

void ALDSMysteryBox::ResetBox()
{
	bRolling = false;
	Buyer.Reset();
	Uses = 0;
	MoveAfter = FMath::RandRange(5, 8);
	Result->SetHiddenInGame(true);
}

void ALDSMysteryBox::Grant()
{
	APawn* User = Buyer.Get();
	ULDSShopComponent* Shop = ULDSShopComponent::Get(User);
	ULDSWeaponComponent* Weapons = User ? User->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
	UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Weapons.DT_Weapons"));
	if (!Shop || !Weapons || !Table)
	{
		RefundBuyer();   // the buyer fell or left during the roll: the egg gives the points back
		return;
	}
	TArray<FName> Pool;
	for (const FName& Row : Table->GetRowNames())
	{
		if (Row != TEXT("trowel") && !Shop->HasWeapon(Row))
		{
			Pool.Add(Row);
		}
	}
	if (Pool.IsEmpty())
	{
		RefundBuyer();
		return;
	}
	const FName Key = ForcedKey.IsNone() ? Pool[FMath::RandRange(0, Pool.Num() - 1)] : ForcedKey;
	ForcedKey = NAME_None;
	const FLDSWeaponRow* Row = Table->FindRow<FLDSWeaponRow>(Key, TEXT("Box"));
	if (!Row)
	{
		RefundBuyer();
		return;
	}
	Weapons->GiveWeapon(Key);
	Shop->RecordWeapon(Key, Row->Slot);
	ResultName = Row->DisplayName.ToString();
	++ResultSeq;
	OnRep_ResultSeq();
	UE_LOG(LogTemp, Log, TEXT("[box] drew %s"), *Key.ToString());
	if (Uses >= MoveAfter)
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, this, &ALDSMysteryBox::MoveOn, 3.8f);
	}
}
