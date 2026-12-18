#include "Weapons/LDSWeaponComponent.h"

#include "Abilities/LDSGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Combat/LDSCombatLibrary.h"
#include "Engine/DataTable.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float MetresToCm = 100.f;
	constexpr float AimSpreadFactor = 0.45f;   // spread while aiming
	constexpr float MoveSpreadMax = 0.6f;      // +60% at 4 m/s and above
	constexpr float MoveSpreadSpeed = 400.f;   // cm/s
	constexpr float MeleeHalfAngleDeg = 30.f;  // 60-degree cone
	constexpr float PointsPerDamage = 1.f / 3.f;

	const FLDSWeaponRow& EmptyRow()
	{
		static const FLDSWeaponRow Row;
		return Row;
	}
}

ULDSWeaponComponent::ULDSWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
	WeaponTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Data/DT_Weapons.DT_Weapons")));
}

void ULDSWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	LoadedTable = WeaponTable.LoadSynchronous();
	if (!LoadedTable)
	{
		UE_LOG(LogTemp, Warning, TEXT("LDSWeaponComponent: weapon table %s not found; run tools/unreal/import_data_tables.py"),
			*WeaponTable.ToString());
	}

	if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		if (const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>())
		{
			BaseFov = Camera->FieldOfView;
		}
	}

	if (GetOwner()->HasAuthority())
	{
		Kit.Reset();
		for (const FName& Key : DefaultLoadout)
		{
			FLDSCarriedWeapon Weapon;
			Weapon.Key = Key;
			const FLDSWeaponRow* Row = FindRow(Key);
			Weapon.Ammo = Row ? Row->Magazine : 0;
			Kit.Add(Weapon);
		}
		CurrentIndex = 0;
	}
}

void ULDSWeaponComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULDSWeaponComponent, Kit);
	DOREPLIFETIME(ULDSWeaponComponent, CurrentIndex);
	DOREPLIFETIME_CONDITION(ULDSWeaponComponent, bAiming, COND_SkipOwner);
}

const FLDSWeaponRow* ULDSWeaponComponent::FindRow(FName Key) const
{
	return LoadedTable ? LoadedTable->FindRow<FLDSWeaponRow>(Key, TEXT("LDSWeaponComponent"), false) : nullptr;
}

const FLDSWeaponRow& ULDSWeaponComponent::GetCurrentRow() const
{
	if (Kit.IsValidIndex(CurrentIndex))
	{
		if (const FLDSWeaponRow* Row = FindRow(Kit[CurrentIndex].Key))
		{
			return *Row;
		}
	}
	return EmptyRow();
}

FLDSCarriedWeapon ULDSWeaponComponent::GetCurrentWeapon() const
{
	return Kit.IsValidIndex(CurrentIndex) ? Kit[CurrentIndex] : FLDSCarriedWeapon();
}

void ULDSWeaponComponent::OnRep_Kit()
{
}

// ---------------------------------------------------------------------------------------- input

void ULDSWeaponComponent::StartFire()
{
	bTriggerHeld = true;
	bFiredThisPress = false;
}

void ULDSWeaponComponent::StopFire()
{
	bTriggerHeld = false;
}

void ULDSWeaponComponent::StartAim()
{
	bAiming = true;
	ServerSetAiming(true);
}

void ULDSWeaponComponent::StopAim()
{
	bAiming = false;
	ServerSetAiming(false);
}

void ULDSWeaponComponent::ServerSetAiming_Implementation(bool bNewAiming)
{
	bAiming = bNewAiming;
}

void ULDSWeaponComponent::Reload()
{
	const FLDSWeaponRow& Row = GetCurrentRow();
	if (Row.IsMelee() || IsReloading() || !Kit.IsValidIndex(CurrentIndex) || Kit[CurrentIndex].Ammo >= Row.Magazine)
	{
		return;
	}
	ReloadTimeLeft = Row.ReloadEffective;
	OnReloadStarted.Broadcast(Kit[CurrentIndex].Ammo <= 0, ReloadTimeLeft);
	ServerReload();
}

void ULDSWeaponComponent::ServerReload_Implementation()
{
	const FLDSWeaponRow& Row = GetCurrentRow();
	if (!Row.IsMelee() && Kit.IsValidIndex(CurrentIndex) && Kit[CurrentIndex].Ammo < Row.Magazine)
	{
		ReloadTimeLeft = Row.ReloadEffective;
	}
}

void ULDSWeaponComponent::FinishReload()
{
	ReloadTimeLeft = 0.f;
	if (GetOwner()->HasAuthority() && Kit.IsValidIndex(CurrentIndex))
	{
		Kit[CurrentIndex].Ammo = GetCurrentRow().Magazine;
	}
}

void ULDSWeaponComponent::SelectSlot(int32 Index)
{
	if (!Kit.IsValidIndex(Index) || Index == CurrentIndex)
	{
		return;
	}
	CurrentIndex = Index;   // predicted; the server confirms
	ReloadTimeLeft = 0.f;
	Cooldown = FMath::Max(Cooldown, 0.25f);
	ServerSelectSlot(Index);
}

void ULDSWeaponComponent::CycleWeapon(int32 Direction)
{
	if (Kit.Num() > 0)
	{
		SelectSlot((CurrentIndex + Direction + Kit.Num()) % Kit.Num());
	}
}

void ULDSWeaponComponent::ServerSelectSlot_Implementation(int32 Index)
{
	if (Kit.IsValidIndex(Index))
	{
		CurrentIndex = Index;
		ReloadTimeLeft = 0.f;
	}
}

void ULDSWeaponComponent::GiveWeapon(FName Key)
{
	const FLDSWeaponRow* Row = FindRow(Key);
	if (!Row || !GetOwner()->HasAuthority())
	{
		return;
	}
	// The browser game replaces the weapon in the matching slot (p, s, m) for the rest of the game.
	for (int32 i = 0; i < Kit.Num(); ++i)
	{
		const FLDSWeaponRow* Existing = FindRow(Kit[i].Key);
		if (Existing && Existing->Slot == Row->Slot)
		{
			Kit[i].Key = Key;
			Kit[i].Ammo = Row->Magazine;
			Kit[i].ForgeLevel = 0;
			CurrentIndex = i;
			return;
		}
	}
}

// ---------------------------------------------------------------------------------------- firing

void ULDSWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	Cooldown = FMath::Max(0.f, Cooldown - DeltaTime);
	if (ReloadTimeLeft > 0.f)
	{
		ReloadTimeLeft -= DeltaTime;
		if (ReloadTimeLeft <= 0.f)
		{
			FinishReload();
		}
	}

	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled())
	{
		return;
	}

	if (bTriggerHeld && CanFire())
	{
		const FLDSWeaponRow& Row = GetCurrentRow();
		if (Row.Automatic || !bFiredThisPress)
		{
			FireOnce();
			bFiredThisPress = true;
		}
	}
	ApplyFov(DeltaTime);
}

bool ULDSWeaponComponent::CanFire() const
{
	if (Cooldown > 0.f || IsReloading() || !Kit.IsValidIndex(CurrentIndex))
	{
		return false;
	}
	const FLDSWeaponRow& Row = GetCurrentRow();
	return Row.IsMelee() || Kit[CurrentIndex].Ammo > 0;
}

void ULDSWeaponComponent::GetView(FVector& Origin, FVector& Aim) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	FRotator Rotation = FRotator::ZeroRotator;
	if (const AController* Controller = Pawn ? Pawn->GetController() : nullptr)
	{
		Controller->GetPlayerViewPoint(Origin, Rotation);
	}
	else if (Pawn)
	{
		Pawn->GetActorEyesViewPoint(Origin, Rotation);
	}
	Aim = Rotation.Vector();
}

float ULDSWeaponComponent::ComputeSpread(const FLDSWeaponRow& Row, float MoveFactor) const
{
	const float AimFactor = bAiming ? AimSpreadFactor : 1.f;
	return Row.Spread * AimFactor * (1.f + MoveFactor * MoveSpreadMax);
}

void ULDSWeaponComponent::FireOnce()
{
	const FLDSWeaponRow& Row = GetCurrentRow();
	Cooldown = Row.Rate;

	FVector Origin, Aim;
	GetView(Origin, Aim);
	const int32 Seed = FMath::Rand();
	const bool bMoving = GetOwner()->GetVelocity().Size2D() > 50.f;
	const bool bEmptied = !Row.IsMelee() && Kit[CurrentIndex].Ammo <= 1;

	// Remote clients predict the round; the server (including a listen-server host) spends it in ServerFire.
	if (!Row.IsMelee() && !GetOwner()->HasAuthority())
	{
		Kit[CurrentIndex].Ammo = FMath::Max(0, Kit[CurrentIndex].Ammo - 1);
	}
	OnFired.Broadcast(Kit[CurrentIndex].Key, bEmptied);
	ServerFire(Origin, Aim, Seed, bMoving);

	if (!Row.IsMelee() && Kit[CurrentIndex].Ammo == 0)
	{
		Reload();   // the browser game's auto-reload setting, on by default
	}
}

void ULDSWeaponComponent::ServerFire_Implementation(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Aim, int32 Seed, bool bMoving)
{
	if (!Kit.IsValidIndex(CurrentIndex) || IsReloading())
	{
		return;
	}
	const FLDSWeaponRow& Row = GetCurrentRow();
	const float Now = GetWorld()->GetTimeSeconds();
	// Lenient rate check: tolerate network jitter but stop rapid-fire cheats.
	if (LastServerFireTime >= 0.f && Now - LastServerFireTime < Row.Rate * 0.75f)
	{
		return;
	}
	if (!Row.IsMelee() && Kit[CurrentIndex].Ammo <= 0)
	{
		return;
	}
	// The shot must start near the shooter's own eyes.
	FVector ServerOrigin, ServerAim;
	GetView(ServerOrigin, ServerAim);
	if (FVector::DistSquared(ServerOrigin, Origin) > FMath::Square(150.f))
	{
		Origin = ServerOrigin;
	}
	LastServerFireTime = Now;

	if (Row.IsMelee())
	{
		MeleeSwing(Row, Origin, Aim, true);
		return;
	}
	Kit[CurrentIndex].Ammo = FMath::Max(0, Kit[CurrentIndex].Ammo - 1);
	const float MoveFactor = bMoving ? FMath::Min(1.f, GetOwner()->GetVelocity().Size2D() / MoveSpreadSpeed) : 0.f;
	TraceShot(Row, Origin, Aim, Seed, MoveFactor, true);
}

void ULDSWeaponComponent::TraceShot(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim, int32 Seed,
	float MoveFactor, bool bApplyDamage)
{
	UWorld* World = GetWorld();
	APawn* Shooter = Cast<APawn>(GetOwner());
	FRandomStream Stream(Seed);
	const float Spread = ComputeSpread(Row, MoveFactor);
	const float RangeCm = (Row.Range > 0.f ? Row.Range : 130.f) * MetresToCm;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWeaponTrace), false, GetOwner());
	Params.bReturnPhysicalMaterial = true;

	const FGameplayTag DamageType = Row.Kind == TEXT("energy") ? LDSTags::Damage_Energy
		: Row.Kind == TEXT("flame") ? LDSTags::Damage_Fire
		: Row.IsProjectile() ? LDSTags::Damage_Explosive
		: LDSTags::Damage_Bullet;

	for (int32 Pellet = 0; Pellet < FMath::Max(1, Row.Pellets); ++Pellet)
	{
		FVector Dir = Aim + FVector(Stream.FRandRange(-Spread, Spread), Stream.FRandRange(-Spread, Spread),
			Stream.FRandRange(-Spread, Spread));
		Dir.Normalize();

		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Origin, Origin + Dir * RangeCm, ECC_Visibility, Params))
		{
			continue;
		}
		AActor* Target = Hit.GetActor();
		if (!bApplyDamage || !Target || !UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target))
		{
			continue;
		}
		const FGameplayTag Zone = ULDSCombatLibrary::HitZoneFromBone(Hit.BoneName);
		const float Damage = Row.Damage * ULDSCombatLibrary::HitZoneMultiplier(Zone, Row.HeadMultiplier);
		if (Row.BurnDps > 0.f)
		{
			ULDSCombatLibrary::ApplyBurn(Shooter, GetOwner(), Target, Row.BurnDps, Row.BurnDuration);
		}
		if (ULDSCombatLibrary::ApplyDamage(Shooter, GetOwner(), Target, Damage, DamageType, Zone))
		{
			OnHit.Broadcast(Target, Damage);
			if (ALDSPlayerState* PS = Shooter ? Shooter->GetPlayerState<ALDSPlayerState>() : nullptr)
			{
				PS->AddPoints(FMath::RoundToInt(Damage * PointsPerDamage));
			}
		}
	}
}

void ULDSWeaponComponent::MeleeSwing(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim, bool bApplyDamage)
{
	UWorld* World = GetWorld();
	APawn* Shooter = Cast<APawn>(GetOwner());
	const float ReachCm = Row.MeleeReach * MetresToCm;

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSMelee), false, GetOwner());
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(ReachCm), Params);

	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(MeleeHalfAngleDeg));
	TSet<AActor*> Struck;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!Target || Struck.Contains(Target) || !UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target))
		{
			continue;
		}
		const FVector To = (Target->GetActorLocation() - Origin).GetSafeNormal();
		if (FVector::DotProduct(To, Aim) < CosHalf)
		{
			continue;
		}
		Struck.Add(Target);
		if (bApplyDamage && ULDSCombatLibrary::ApplyDamage(Shooter, GetOwner(), Target, Row.Damage,
			LDSTags::Damage_Melee, LDSTags::HitZone_Chest))
		{
			OnHit.Broadcast(Target, Row.Damage);
			if (ALDSPlayerState* PS = Shooter ? Shooter->GetPlayerState<ALDSPlayerState>() : nullptr)
			{
				PS->AddPoints(FMath::RoundToInt(Row.Damage * PointsPerDamage));
			}
		}
	}
}

void ULDSWeaponComponent::ApplyFov(float DeltaTime)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Camera)
	{
		return;
	}
	const FLDSWeaponRow& Row = GetCurrentRow();
	const float Target = BaseFov * (bAiming && !Row.IsMelee() ? Row.AdsZoom : 1.f);
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, Target, DeltaTime, 14.f));
}
