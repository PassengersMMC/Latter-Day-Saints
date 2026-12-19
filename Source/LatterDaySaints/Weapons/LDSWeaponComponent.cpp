#include "Weapons/LDSWeaponComponent.h"
#include "Menu/LDSMenuSettings.h"

#include "Audio/LDSSound.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"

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
#include "Abilities/LDSAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Weapons/LDSProjectile.h"
#include "World/LDSShopComponent.h"
#include "Weapons/LDSViewModelComponent.h"
#include "Weapons/LDSWeaponFX.h"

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

	ResetLoadout();
}

void ULDSWeaponComponent::ResetLoadout()
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	Kit.Reset();
	for (const FName& Key : DefaultLoadout)
	{
		FLDSCarriedWeapon Weapon;
		Weapon.Key = Key;
		const FLDSWeaponRow* Row = FindRow(Key);
		Weapon.Ammo = Row ? MagazineFor(*Row, Key) : 0;
		Kit.Add(Weapon);
	}
	CurrentIndex = 0;
	ReloadTimeLeft = 0.f;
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

ULDSShopComponent* ULDSWeaponComponent::GetShop() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->GetPlayerState() ? ULDSShopComponent::Get(Pawn->GetPlayerState()) : nullptr;
}

int32 ULDSWeaponComponent::MagazineFor(const FLDSWeaponRow& Row, FName Key) const
{
	if (Row.Magazine <= 0)
	{
		return Row.Magazine;
	}
	const ULDSShopComponent* Shop = GetShop();
	const float Mult = Shop ? Shop->GetMagazineMultiplier() * Shop->GetForgeMagazineMultiplier(Key) : 1.f;
	return FMath::Max(1, FMath::RoundToInt(Row.Magazine * Mult));
}

float ULDSWeaponComponent::DamageMultiplierFor(const FLDSWeaponRow& Row, FName Key) const
{
	const ULDSShopComponent* Shop = GetShop();
	if (!Shop)
	{
		return 1.f;
	}
	return Shop->GetDamageMultiplier() * Shop->GetForgeDamageMultiplier(Key) * (Row.IsMelee() ? Shop->GetMeleeDamageMultiplier() : 1.f);
}

float ULDSWeaponComponent::ReloadTimeFor(const FLDSWeaponRow& Row) const
{
	const ULDSShopComponent* Shop = GetShop();
	return Row.ReloadEffective * (Shop ? Shop->GetReloadTimeMultiplier() : 1.f);
}

bool ULDSWeaponComponent::HasWeapon(FName Key) const
{
	for (const FLDSCarriedWeapon& W : Kit)
	{
		if (W.Key == Key)
		{
			return true;
		}
	}
	return false;
}

int32 ULDSWeaponComponent::GetMagazineSize() const
{
	return Kit.IsValidIndex(CurrentIndex) ? MagazineFor(GetCurrentRow(), Kit[CurrentIndex].Key) : 0;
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

void ULDSWeaponComponent::SetWeaponsSafe(bool bSafe)
{
	bWeaponsSafe = bSafe;
	if (bSafe)
	{
		StopFire();
		if (bAiming) { StopAim(); }
	}
}

void ULDSWeaponComponent::StartFire()
{
	if (bWeaponsSafe) { return; }
	bTriggerHeld = true;
	bFiredThisPress = false;
	bDryPlayed = false;
}

void ULDSWeaponComponent::StopFire()
{
	bTriggerHeld = false;
	SetFireLoop(NAME_None);
}

void ULDSWeaponComponent::StartAim()
{
	if (bWeaponsSafe) { return; }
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
	if (bWeaponsSafe) { return; }
	const FLDSWeaponRow& Row = GetCurrentRow();
	if (Row.IsMelee() || IsReloading() || InfiniteMagazine() || !Kit.IsValidIndex(CurrentIndex) || Kit[CurrentIndex].Ammo >= MagazineFor(Row, Kit[CurrentIndex].Key))
	{
		return;
	}
	ReloadTimeLeft = ReloadTimeFor(Row);
	OnReloadStarted.Broadcast(Kit[CurrentIndex].Ammo <= 0, ReloadTimeLeft);
	PlayReloadSounds(Row);
	ServerReload();
}

void ULDSWeaponComponent::ServerReload_Implementation()
{
	const FLDSWeaponRow& Row = GetCurrentRow();
	if (!Row.IsMelee() && Kit.IsValidIndex(CurrentIndex) && Kit[CurrentIndex].Ammo < MagazineFor(Row, Kit[CurrentIndex].Key))
	{
		ReloadTimeLeft = ReloadTimeFor(Row);
	}
}

void ULDSWeaponComponent::FinishReload()
{
	ReloadTimeLeft = 0.f;
	if (GetOwner()->HasAuthority() && Kit.IsValidIndex(CurrentIndex))
	{
		Kit[CurrentIndex].Ammo = MagazineFor(GetCurrentRow(), Kit[CurrentIndex].Key);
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
			Kit[i].Ammo = MagazineFor(*Row, Key);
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
	if (GetOwner()->HasAuthority())
	{
		if (const ULDSShopComponent* Shop = GetShop())
		{
			for (FLDSCarriedWeapon& Slot : Kit)
			{
				const int32 Level = Shop->GetForgeLevel(Slot.Key);
				if (Level > Slot.ForgeLevel)
				{
					// a forge upgrade refills the magazine to its new size (browser forgeUse)
					if (const FLDSWeaponRow* R = FindRow(Slot.Key)) { Slot.Ammo = MagazineFor(*R, Slot.Key); }
					UE_LOG(LogTemp, Log, TEXT("LDSMod: forge %s level %d -> %d, magazine refilled to %d"), *Slot.Key.ToString(), Slot.ForgeLevel, Level, Slot.Ammo);
				}
				Slot.ForgeLevel = Level;
			}
		}
	}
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
	else if (bTriggerHeld && Cooldown <= 0.f && !IsReloading() && Kit.IsValidIndex(CurrentIndex) && !GetCurrentRow().IsMelee()
		&& Kit[CurrentIndex].Ammo <= 0 && !bDryPlayed)
	{
		bDryPlayed = true;
		FVector Origin, Aim;
		GetView(Origin, Aim);
		ULDSSound::PlayWeaponEvent(this, ELDSWeaponEvent::DryFire, Origin + Aim * 40.f);
	}
	if (FireLoop && (!bTriggerHeld || IsReloading() || !CanFire()))
	{
		SetFireLoop(NAME_None);
	}
	ApplyFov(DeltaTime);
}

bool ULDSWeaponComponent::CanFire() const
{
	if (bWeaponsSafe || Cooldown > 0.f || IsReloading() || !Kit.IsValidIndex(CurrentIndex))
	{
		return false;
	}
	const FLDSWeaponRow& Row = GetCurrentRow();
	return Row.IsMelee() || Kit[CurrentIndex].Ammo > 0 || InfiniteMagazine();
}

bool ULDSWeaponComponent::InfiniteMagazine() const
{
	const ULDSShopComponent* Shop = GetShop();
	return Shop && Shop->IsInfiniteMagazine();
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
	const ULDSShopComponent* ShopNow = GetShop();
	Cooldown = Row.Rate * (ShopNow ? ShopNow->GetFireIntervalMultiplier() : 1.f);

	FVector Origin, Aim;
	GetView(Origin, Aim);
	const int32 Seed = FMath::Rand();
	const bool bMoving = GetOwner()->GetVelocity().Size2D() > 50.f;
	const bool bEmptied = !Row.IsMelee() && Kit[CurrentIndex].Ammo <= 1 && !InfiniteMagazine();

	// Remote clients predict the round; the server (including a listen-server host) spends it in ServerFire.
	if (!Row.IsMelee() && !GetOwner()->HasAuthority())
	{
		if (!InfiniteMagazine()) { Kit[CurrentIndex].Ammo = FMath::Max(0, Kit[CurrentIndex].Ammo - 1); }
	}
	OnFired.Broadcast(Kit[CurrentIndex].Key, bEmptied);
	if (!Row.IsMelee())
	{
		PlayLocalFireFx(Row, Kit[CurrentIndex].Key, Origin, Aim);
		ELDSProjectileKind Unused;
		if (!GetOwner()->HasAuthority() && !ALDSProjectile::KindForWeapon(Kit[CurrentIndex].Key, Row, Unused))
		{
			// the server resolves the shot; the shooter sees the same pellets at once from the same seed
			TraceShot(Row, Origin, Aim, Seed, MoveFactorNow(), false, true);
		}
	}
	ServerFire(Origin, Aim, Seed, bMoving);

	const FVector Muzzle = Origin + Aim * 60.f;
	if (Row.IsMelee())
	{
		ULDSSound::PlayWeaponEvent(this, Kit[CurrentIndex].Key == TEXT("maul") ? ELDSWeaponEvent::MeleeSwishHeavy : ELDSWeaponEvent::MeleeSwish, Muzzle);
	}
	else if (Row.Rate <= 0.05f && (Kit[CurrentIndex].Key == TEXT("minigun") || Kit[CurrentIndex].Key == TEXT("flame")))
	{
		SetFireLoop(Kit[CurrentIndex].Key == TEXT("minigun") ? TEXT("minigun_loop") : TEXT("flame_loop"));
	}
	else
	{
		ULDSSound::PlayGunshotById(this, Kit[CurrentIndex].Key, Muzzle);
	}

	if (!Row.IsMelee() && Kit[CurrentIndex].Ammo == 0 && !InfiniteMagazine())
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
	if (LastServerFireTime >= 0.f && Now - LastServerFireTime < Row.Rate * 0.75f * (GetShop() ? GetShop()->GetFireIntervalMultiplier() : 1.f))
	{
		return;
	}
	if (!Row.IsMelee() && Kit[CurrentIndex].Ammo <= 0 && !InfiniteMagazine())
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
	if (!InfiniteMagazine()) { Kit[CurrentIndex].Ammo = FMath::Max(0, Kit[CurrentIndex].Ammo - 1); }
	if (SpawnProjectile(Row, Origin, Aim))
	{
		return;
	}
	const float MoveFactor = bMoving ? FMath::Min(1.f, GetOwner()->GetVelocity().Size2D() / MoveSpreadSpeed) : 0.f;
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	TraceShot(Row, Origin, Aim, Seed, MoveFactor, true, OwnerPawn && OwnerPawn->IsLocallyControlled());
}

float ULDSWeaponComponent::MoveFactorNow() const
{
	return GetOwner()->GetVelocity().Size2D() > 50.f ? FMath::Min(1.f, GetOwner()->GetVelocity().Size2D() / MoveSpreadSpeed) : 0.f;
}

bool ULDSWeaponComponent::SpawnProjectile(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim)
{
	ELDSProjectileKind Kind;
	if (!Kit.IsValidIndex(CurrentIndex) || !ALDSProjectile::KindForWeapon(Kit[CurrentIndex].Key, Row, Kind))
	{
		return false;
	}
	// leave from a launcher's muzzle (low and to the right) but fly to where the crosshair points
	const FVector Right = FVector::CrossProduct(Aim, FVector::UpVector).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(Right, Aim).GetSafeNormal();
	const FVector Muzzle = Origin + Aim * 55.f + Right * 14.f - Up * 10.f;
	FVector Dir = Aim;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSAimTrace), false, GetOwner());
	if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Aim * 12000.f, ECC_Visibility, Params) && Hit.Distance > 600.f)
	{
		Dir = (Hit.ImpactPoint - Muzzle).GetSafeNormal();
	}
	if (Kind == ELDSProjectileKind::Bolt || Kind == ELDSProjectileKind::Flare)
	{
		FRandomStream Stream(FMath::Rand());
		const float S = Row.Spread;
		Dir = (Dir + FVector(Stream.FRandRange(-S, S), Stream.FRandRange(-S, S), Stream.FRandRange(-S, S))).GetSafeNormal();
	}
	FLDSWeaponRow Scaled = Row;
	Scaled.Damage *= DamageMultiplierFor(Row, Kit[CurrentIndex].Key);
	return ALDSProjectile::Launch(GetWorld(), Kind, Muzzle, Dir, Cast<APawn>(GetOwner()), this, Scaled) != nullptr;
}

void ULDSWeaponComponent::ReportHit(AActor* Target, float Damage, FGameplayTag Zone, bool bKilled, const FVector& Location)
{
	OnHit.Broadcast(Target, Damage);
	OnHitDetailed.Broadcast(Target, Damage, Zone, bKilled, Location);
	if (ALDSPlayerState* PS = Cast<APawn>(GetOwner()) ? Cast<APawn>(GetOwner())->GetPlayerState<ALDSPlayerState>() : nullptr)
	{
		PS->AddPoints(FMath::RoundToInt(Damage * PointsPerDamage));
	}
}

ULDSMuzzleFlash* ULDSWeaponComponent::GetFlash()
{
	if (!Flash && GetOwner())
	{
		Flash = NewObject<ULDSMuzzleFlash>(GetOwner(), TEXT("MuzzleFlash"));
		Flash->RegisterComponent();
	}
	return Flash;
}

void ULDSWeaponComponent::PlayLocalFireFx(const FLDSWeaponRow& Row, FName Key, const FVector& Origin, const FVector& Aim)
{
	ULDSWeaponFX* Fx = ULDSWeaponFX::Get(this);
	if (!Fx)
	{
		return;
	}
	ULDSMuzzleFlash* F = GetFlash();
	const FVector Muzzle = F ? F->GetMuzzleWorld() : Origin + Aim * 60.f;
	if (F && Row.Kind != TEXT("flame") && !Row.Quiet)
	{
		F->Fire(ULDSWeaponFX::StyleFor(Row, Key), bAiming ? 0.55f : 1.f);
	}
	Fx->MuzzleSmoke(Row, Key, Muzzle, Aim, true);
	if (Row.Kind == TEXT("rocket") || Row.Kind == TEXT("nade"))
	{
		// the back-blast: smoke thrown out behind the launcher
		for (int32 i = 0; i < 4; ++i)
		{
			FLDSEmit E;
			E.bAdd = false; E.Pos = Origin - Aim * 80.f + FVector(0, 0, -15.f);
			E.Vel = -Aim * (150.f + FMath::FRand() * 200.f) + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 30.f);
			E.Life = 0.9f; E.Size0 = 15.f; E.Size1 = 70.f; E.Color0 = FLinearColor(0.7f, 0.68f, 0.64f); E.Color1 = FLinearColor(0.25f, 0.24f, 0.23f);
			E.Alpha = 0.5f; E.Gravity = -30.f;
			Fx->Emit(E);
		}
	}
	// brass: straight out of the port, or when the pump or bolt is worked
	if (Row.Kind == TEXT("bullet") && !Row.Quiet && Key != TEXT("flint") && Key != TEXT("crossbow"))
	{
		const bool bCycled = Key == TEXT("pump") || Key == TEXT("lever") || Key == TEXT("bolt");
		if (bCycled)
		{
			FTimerHandle H;
			GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Key]() { if (Kit.IsValidIndex(CurrentIndex)) { EjectCasingNow(GetCurrentRow(), Key); } }), 0.42f, false);
		}
		else
		{
			EjectCasingNow(Row, Key);
		}
	}
}

void ULDSWeaponComponent::EjectCasingNow(const FLDSWeaponRow& Row, FName Key)
{
	ULDSWeaponFX* Fx = ULDSWeaponFX::Get(this);
	if (!Fx)
	{
		return;
	}
	FVector Origin, Aim;
	GetView(Origin, Aim);
	const FVector Right = FVector::CrossProduct(Aim, FVector::UpVector).GetSafeNormal();
	FVector From = Origin + Aim * 40.f + Right * 12.f - FVector(0, 0, 10.f);
	if (const ULDSViewModelComponent* VM = GetOwner()->FindComponentByClass<ULDSViewModelComponent>())
	{
		FTransform T;
		if (VM->GetGunSocketTransform(TEXT("ejection"), T))
		{
			From = T.GetLocation();
		}
	}
	Fx->EjectCasing(From, Right, Aim, GetOwner()->GetVelocity() * 0.5f, Row.Pellets > 1, Row.Pellets > 1 ? 1.f : Row.Slot == TEXT("s") ? 0.9f : 1.3f);
}

void ULDSWeaponComponent::TraceShot(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim, int32 Seed,
	float MoveFactor, bool bApplyDamage, bool bCosmetic)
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

	const FName Key = Kit.IsValidIndex(CurrentIndex) ? Kit[CurrentIndex].Key : NAME_None;
	ULDSWeaponFX* Fx = bCosmetic ? ULDSWeaponFX::Get(this) : nullptr;
	ULDSMuzzleFlash* Muz = Fx ? GetFlash() : nullptr;
	const FVector Muzzle = Muz ? Muz->GetMuzzleWorld() : Origin + Aim * 60.f;
	const bool bFlame = Row.Kind == TEXT("flame");
	const bool bEnergy = Row.Kind == TEXT("energy");
	const FLinearColor Tint = Row.Tint.IsEmpty() ? FLinearColor(0.6f, 1.f, 0.7f) : FLinearColor::FromSRGBColor(FColor::FromHex(Row.Tint));
	int32 FxBudget = 6;   // pellets that get a tracer and an impact

	for (int32 Pellet = 0; Pellet < FMath::Max(1, Row.Pellets); ++Pellet)
	{
		FVector Dir = Aim + FVector(Stream.FRandRange(-Spread, Spread), Stream.FRandRange(-Spread, Spread),
			Stream.FRandRange(-Spread, Spread));
		Dir.Normalize();

		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, Origin, Origin + Dir * RangeCm, ECC_Visibility, Params);
		AActor* Target = bHit ? Hit.GetActor() : nullptr;
		const bool bBody = Target && UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
		const ULDSShopComponent* ShotShop = GetShop();
		const FGameplayTag Zone = bBody ? ((ShotShop && ShotShop->AllHitsAreHeadshots()) ? FGameplayTag(LDSTags::HitZone_Head) : ULDSCombatLibrary::HitZoneFromBone(Hit.BoneName)) : FGameplayTag();
		const FVector End = bHit ? Hit.ImpactPoint : Origin + Dir * RangeCm;

		if (Fx && (FxBudget > 0 || Pellet == 0))
		{
			--FxBudget;
			if (bFlame)
			{
				if (Pellet == 0)
				{
					Fx->FlameStream(Muzzle, Dir, FVector::Dist(Muzzle, End), bBody, bHit && !bBody && Hit.ImpactNormal.Z > 0.6f, End, bHit ? FVector(Hit.ImpactNormal) : FVector::UpVector);
				}
			}
			else
			{
				if (Key == TEXT("rail")) { Fx->RailBeam(Muzzle, End, Tint); }
				else
				{
					Fx->ShotTracer(Row, Key, Muzzle, End, true);
					if (Key == TEXT("ray")) { Fx->RayRings(Muzzle, End, Tint); }
				}
				if (bHit)
				{
					if (bEnergy)
					{
						Fx->Impact(ELDSImpactSurface::Energy, Hit.ImpactPoint, Hit.ImpactNormal, Dir, Tint);
					}
					else
					{
						Fx->Impact(ULDSWeaponFX::ClassifyHit(Hit, bBody && ULDSCombatLibrary::IsBlockedByArmour(Target, Zone)),
							Hit.ImpactPoint, Hit.ImpactNormal, Dir, Tint);
					}
				}
			}
		}
		if (bCosmetic && bHit)
		{
			OnImpact.Broadcast(Hit.ImpactPoint, Hit.ImpactNormal, Hit.PhysMaterial.Get(), Target);
		}
		if (!bApplyDamage || !bBody)
		{
			continue;
		}
		const float Damage = Row.Damage * DamageMultiplierFor(Row, Key) * ULDSCombatLibrary::HitZoneMultiplier(Zone, Row.HeadMultiplier);
		if (Row.BurnDps > 0.f)
		{
			ULDSCombatLibrary::ApplyBurn(Shooter, GetOwner(), Target, Row.BurnDps, Row.BurnDuration);
		}
		if (ULDSCombatLibrary::ApplyDamage(Shooter, GetOwner(), Target, Damage, DamageType, Zone))
		{
			UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
			const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
			ReportHit(Target, Damage, Zone, Set && Set->IsDead(), Hit.ImpactPoint);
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

	const float MeleeDamage = Row.Damage * (Kit.IsValidIndex(CurrentIndex) ? DamageMultiplierFor(Row, Kit[CurrentIndex].Key) : 1.f);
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
		if (bApplyDamage && ULDSCombatLibrary::ApplyDamage(Shooter, GetOwner(), Target, MeleeDamage,
			LDSTags::Damage_Melee, LDSTags::HitZone_Chest))
		{
			UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
			const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
			ReportHit(Target, MeleeDamage, LDSTags::HitZone_Chest, Set && Set->IsDead(), Target->GetActorLocation());
			ULDSSound::PlayWeaponEvent(this, Row.Damage >= 100.f ? ELDSWeaponEvent::MeleeHitHeavy : ELDSWeaponEvent::MeleeHit, Target->GetActorLocation());
			if (Shooter && Shooter->IsLocallyControlled())
			{
				if (ULDSWeaponFX* Fx = ULDSWeaponFX::Get(this))
				{
					Fx->Impact(ELDSImpactSurface::Flesh, Target->GetActorLocation() + FVector(0, 0, 40.f), -Aim, Aim, FLinearColor::White);
				}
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
	const float Target = FLDSMenuSettings::GetFov() * (bAiming && !Row.IsMelee() ? Row.AdsZoom : 1.f);
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, Target, DeltaTime, 14.f));
}

void ULDSWeaponComponent::SetFireLoop(FName LoopName)
{
	if (LoopName == FireLoopName && (LoopName.IsNone() || FireLoop))
	{
		return;
	}
	if (FireLoop)
	{
		FireLoop->FadeOut(0.1f, 0.f);
		FireLoop = nullptr;
		if (FireLoopName == TEXT("flame_loop"))
		{
			ULDSSound::PlayNamedAtLocation(this, TEXT("flame_end"), GetOwner()->GetActorLocation(), ELDSAttenuation::GunNear);
		}
	}
	FireLoopName = LoopName;
	if (!LoopName.IsNone() && GetOwner()->GetRootComponent())
	{
		FireLoop = ULDSSound::StartLoopAttached(GetOwner()->GetRootComponent(), LoopName, ELDSAttenuation::GunFar);
	}
}

void ULDSWeaponComponent::PlayReloadSounds(const FLDSWeaponRow& Row)
{
	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !Owner || ReloadTimeLeft <= 0.f)
	{
		return;
	}
	const float Duration = ReloadTimeLeft;
	const ELDSGunFamily Family = ULDSSound::FamilyFromWeaponId(Kit[CurrentIndex].Key);
	const bool bShells = Family == ELDSGunFamily::Shotgun || Family == ELDSGunFamily::SawnOff;
	auto Later = [this](float Delay, ELDSWeaponEvent Event)
	{
		FTimerHandle Handle;
		GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Event]()
		{
			if (IsReloading())   // not if the weapon was swapped away
			{
				ULDSSound::PlayWeaponEvent(this, Event, GetOwner()->GetActorLocation() + FVector(0, 0, 150.f));
			}
		}), FMath::Max(Delay, 0.01f), false);
	};
	if (bShells)
	{
		const int32 Shells = FMath::Clamp(Row.Magazine, 2, 4);
		for (int32 i = 0; i < Shells; ++i)
		{
			Later(Duration * (0.1f + 0.7f * i / Shells), ELDSWeaponEvent::ShellIn);
		}
		Later(Duration * 0.92f, ELDSWeaponEvent::Rack);
		return;
	}
	ULDSSound::PlayWeaponEvent(this, ELDSWeaponEvent::MagOut, Owner->GetActorLocation() + FVector(0, 0, 150.f));
	Later(Duration * 0.6f, ELDSWeaponEvent::MagIn);
	Later(Duration * 0.92f, ELDSWeaponEvent::Rack);
}
