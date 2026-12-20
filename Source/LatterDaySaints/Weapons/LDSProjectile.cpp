#include "Weapons/LDSProjectile.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "Audio/LDSSound.h"
#include "Components/AudioComponent.h"
#include "Combat/LDSCombatLibrary.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Weapons/LDSWeaponFX.h"
#include "Weapons/LDSWeaponTypes.h"

namespace LDSProjPriv
{
	TAutoConsoleVariable<int32> CVarNadeImpact(TEXT("lds.nade.Impact"), 0,
		TEXT("1: grenades explode on first touch like the browser game. 0: they bounce and go off 0.6 s after the first bounce."));
	TAutoConsoleVariable<float> CVarSelfDamage(TEXT("lds.rocket.SelfDamage"), 0.5f, TEXT("Fraction of its own blast the shooter takes (the browser game: 0.5)."));
	float PRf() { return FMath::FRand(); }
	float PRnd(float K) { return FMath::FRandRange(-K, K); }
}
using namespace LDSProjPriv;

ALDSProjectile::ALDSProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);   // every machine flies it from the same launch state
	SetNetUpdateFrequency(10.f);
	InitialLifeSpan = 8.f;
	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	RootComponent = Visual;
}

void ALDSProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSProjectile, Kind);
	DOREPLIFETIME(ALDSProjectile, LaunchVelocity);
	DOREPLIFETIME(ALDSProjectile, SplashCm);
	DOREPLIFETIME(ALDSProjectile, bDetonated);
	DOREPLIFETIME(ALDSProjectile, DetonationPoint);
	DOREPLIFETIME(ALDSProjectile, DetonationNormal);
}

bool ALDSProjectile::KindForWeapon(FName Key, const FLDSWeaponRow& Row, ELDSProjectileKind& OutKind)
{
	if (Row.Kind == TEXT("rocket")) { OutKind = ELDSProjectileKind::Rocket; return true; }
	if (Row.Kind == TEXT("nade")) { OutKind = ELDSProjectileKind::Grenade; return true; }
	if (Key == TEXT("crossbow")) { OutKind = ELDSProjectileKind::Bolt; return true; }
	if (Key == TEXT("flint")) { OutKind = ELDSProjectileKind::Flare; return true; }
	return false;
}

ALDSProjectile* ALDSProjectile::Launch(UWorld* World, ELDSProjectileKind Kind, const FVector& Origin, const FVector& Dir,
	APawn* Shooter, ULDSWeaponComponent* Weapon, const FLDSWeaponRow& Row)
{
	if (!World || !World->GetAuthGameMode())
	{
		return nullptr;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.Owner = Shooter;
	SP.Instigator = Shooter;
	ALDSProjectile* P = World->SpawnActorDeferred<ALDSProjectile>(ALDSProjectile::StaticClass(), FTransform(Dir.Rotation(), Origin), Shooter, Shooter,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P)
	{
		return nullptr;
	}
	P->Kind = Kind;
	P->Shooter = Shooter;
	P->Weapon = Weapon;
	P->Damage = Row.Damage;
	P->HeadMultiplier = Row.HeadMultiplier;
	P->BurnDps = Row.BurnDps;
	P->BurnDuration = Row.BurnDuration;
	switch (Kind)
	{
	case ELDSProjectileKind::Rocket:
		P->SplashCm = Row.SplashRadius * 100.f;
		P->LaunchVelocity = Dir * Row.ProjectileSpeed * 100.f;
		P->GravityCmS2 = 0.f;
		P->InitialLifeSpan = 6.f;
		break;
	case ELDSProjectileKind::Grenade:
		P->SplashCm = Row.SplashRadius * 100.f;
		P->LaunchVelocity = Dir * Row.ProjectileSpeed * 100.f + FVector(0, 0, Row.ProjectileUpKick * 100.f);
		P->GravityCmS2 = Row.ProjectileGravity * 100.f;
		P->InitialLifeSpan = 6.f;
		break;
	case ELDSProjectileKind::Bolt:
		P->LaunchVelocity = Dir * 11000.f;   // the browser's dart flies at 110 m/s
		P->GravityCmS2 = 300.f;              // slight drop: 30 cm over 50 m
		P->InitialLifeSpan = 4.f;
		break;
	case ELDSProjectileKind::Flare:
		P->LaunchVelocity = Dir * 6000.f;
		P->GravityCmS2 = 400.f;
		P->InitialLifeSpan = 5.f;
		P->BurnDps = 8.f;
		P->BurnDuration = 4.f;
		break;
	}
	if (Weapon)
	{
		P->WeaponKey = Weapon->GetCurrentWeapon().Key;
	}
	P->FinishSpawning(FTransform(Dir.Rotation(), Origin));
	return P;
}

void ALDSProjectile::BeginPlay()
{
	Super::BeginPlay();
	Velocity = FVector(LaunchVelocity);
	if (Kind == ELDSProjectileKind::Rocket) { GravityCmS2 = 0.f; }
	if (Kind == ELDSProjectileKind::Grenade && GravityCmS2 <= 0.f) { GravityCmS2 = 980.f; }
	if (Kind == ELDSProjectileKind::Bolt) { GravityCmS2 = 300.f; }
	if (Kind == ELDSProjectileKind::Flare) { GravityCmS2 = 400.f; }
	if (GetNetMode() != NM_DedicatedServer)
	{
		BuildVisuals();
		if (Kind == ELDSProjectileKind::Rocket)
		{
			FlightLoop = ULDSSound::StartLoopAttached(GetRootComponent(), TEXT("flame_loop"), ELDSAttenuation::GunNear, 0.5f);
		}
		if (!Velocity.IsNearlyZero())
		{
			SetActorRotation(Velocity.Rotation());
		}
	}
}

UStaticMeshComponent* ALDSProjectile::AddPart(const TCHAR* MeshPath, const FVector& Loc, const FRotator& Rot, const FVector& Scale,
	const FLinearColor& Color, float Metallic, float Roughness, const FLinearColor& Emissive)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	if (UMaterialInterface* Lit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FX/M_FX_Lit.M_FX_Lit")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Lit, C);
		M->SetVectorParameterValue(TEXT("Color"), Color);
		M->SetVectorParameterValue(TEXT("Emissive"), Emissive);
		M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
		M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		C->SetMaterial(0, M);
	}
	C->RegisterComponent();
	Parts.Add(C);
	return C;
}

void ALDSProjectile::BuildVisuals()
{
	const FLinearColor Olive(0.07f, 0.09f, 0.05f), Steel(0.3f, 0.31f, 0.33f), Wood(0.12f, 0.07f, 0.035f), Red(0.4f, 0.04f, 0.03f);
	const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Cone = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	// the shapes' long axis is Z; the actor flies along +X
	const FRotator Along(-90.f, 0.f, 0.f);
	switch (Kind)
	{
	case ELDSProjectileKind::Rocket:
	{
		AddPart(Cyl, FVector::ZeroVector, Along, FVector(0.09f, 0.09f, 0.44f), Olive, 0.1f, 0.6f);
		AddPart(Cone, FVector(29.f, 0, 0), Along, FVector(0.09f, 0.09f, 0.14f), Steel, 0.7f, 0.4f);
		AddPart(Cyl, FVector(-24.f, 0, 0), Along, FVector(0.065f, 0.065f, 0.06f), Steel, 0.7f, 0.4f, FLinearColor(2.f, 0.8f, 0.2f));
		for (int32 i = 0; i < 4; ++i)
		{
			AddPart(Cube, FVector(-17.f, 0, 0), FRotator(0, 0, i * 90.f), FVector(0.1f, 0.012f, 0.18f) * FVector(1, 1, 1), Steel, 0.6f, 0.4f)
				->SetRelativeLocation(FVector(-17.f, 0, 0));
		}
		break;
	}
	case ELDSProjectileKind::Grenade:
		AddPart(Sphere, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.11f), Olive, 0.1f, 0.6f);
		AddPart(Cyl, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.115f, 0.115f, 0.022f), Steel, 0.7f, 0.4f);
		break;
	case ELDSProjectileKind::Bolt:
		AddPart(Cyl, FVector::ZeroVector, Along, FVector(0.012f, 0.012f, 0.5f), Wood, 0.f, 0.7f);
		AddPart(Cone, FVector(27.f, 0, 0), Along, FVector(0.024f, 0.024f, 0.06f), Steel, 0.8f, 0.35f);
		for (int32 i = 0; i < 2; ++i)
		{
			AddPart(Cube, FVector(-20.f, 0, 0), FRotator(0, 0, i * 90.f), FVector(0.08f, 0.002f, 0.05f), Red, 0.f, 0.8f);
		}
		break;
	case ELDSProjectileKind::Flare:
		AddPart(Sphere, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.06f), FLinearColor(1.f, 0.4f, 0.1f), 0.f, 0.5f, FLinearColor(30.f, 10.f, 2.f));
		break;
	}
	if (Kind == ELDSProjectileKind::Rocket || Kind == ELDSProjectileKind::Flare)
	{
		Glow = NewObject<UPointLightComponent>(this);
		Glow->SetMobility(EComponentMobility::Movable);
		Glow->SetIntensityUnits(ELightUnits::Candelas);
		Glow->SetIntensity(Kind == ELDSProjectileKind::Rocket ? 1500.f : 900.f);
		Glow->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
		Glow->SetAttenuationRadius(Kind == ELDSProjectileKind::Rocket ? 550.f : 380.f);
		Glow->SetCastShadows(false);
		Glow->SetVolumetricScatteringIntensity(0.f);
		Glow->SetAffectTranslucentLighting(false);
		Glow->SetupAttachment(RootComponent);
		Glow->SetRelativeLocation(FVector(-30.f, 0, 0));
		Glow->RegisterComponent();
	}
}

void ALDSProjectile::Trail(float Dt)
{
	ULDSWeaponFX* Fx = ULDSWeaponFX::Get(this);
	if (!Fx || bFrozen)
	{
		return;
	}
	const FVector P = GetActorLocation();
	const float Sp = FMath::Max(Velocity.Size(), 1.f);
	const FVector Back = -Velocity / Sp;
	TrailAcc += Dt;
	if (Kind == ELDSProjectileKind::Rocket)
	{
		// one hot puff and one smoke puff every 0.02 s, laid along the path so a fast frame leaves no gaps
		const float Step = 0.02f;
		int32 N = 0;
		while (TrailAcc >= Step && N < 4)
		{
			TrailAcc -= Step; ++N;
			const FVector At = P + Back * 30.f + Velocity * (-TrailAcc);
			FLDSEmit F;
			F.Pos = At; F.Vel = Back * 300.f; F.Life = 0.16f; F.Size0 = 14.f; F.Size1 = 30.f;
			F.Color0 = FLinearColor(3.f, 2.7f, 1.7f); F.Color1 = FLinearColor(1.5f, 0.35f, 0.08f); F.Hardness = 1.3f;
			Fx->Emit(F);
			FLDSEmit S;
			S.bAdd = false; S.Pos = P + Back * 45.f + Velocity * (-TrailAcc);
			S.Vel = Back * 100.f + FVector(PRnd(30), PRnd(30), 25.f + PRnd(30)); S.Life = 1.1f; S.Size0 = 14.f; S.Size1 = 75.f;
			S.Color0 = FLinearColor(0.55f, 0.52f, 0.48f); S.Color1 = FLinearColor(0.16f, 0.15f, 0.14f); S.Alpha = 0.5f; S.Gravity = -30.f; S.Hardness = 0.9f;
			if (PRnd(1.f) > 0.f)   // every other puff is a lit flipbook one (they are few); the rest stay cheap procedural wisps
			{
				S.Flip = LDSFlip::Smoke; S.Life = 1.6f; S.Size0 = 12.f; S.Size1 = 85.f;
				S.Color0 = FLinearColor(0.75f, 0.73f, 0.7f); S.Color1 = FLinearColor(0.5f, 0.49f, 0.47f); S.Alpha = 0.7f; S.Drag = 1.5f;
			}
			Fx->Emit(S);
		}
		TrailAcc = FMath::Min(TrailAcc, Step);
	}
	else if (Kind == ELDSProjectileKind::Grenade)
	{
		if (TrailAcc >= 0.06f)
		{
			TrailAcc = 0.f;
			FLDSEmit S;
			S.bAdd = false; S.Pos = P; S.Vel = FVector(PRnd(10), PRnd(10), 15.f); S.Life = 0.6f; S.Size0 = 5.f; S.Size1 = 25.f;
			S.Color0 = FLinearColor(0.5f, 0.48f, 0.44f); S.Color1 = FLinearColor(0.15f, 0.14f, 0.13f); S.Alpha = 0.3f; S.Gravity = -20.f;
			S.Flip = LDSFlip::Smoke; S.Size1 = 32.f; S.Life = 0.9f; S.Alpha = 0.5f; S.Color0 = FLinearColor(0.7f, 0.68f, 0.65f); S.Color1 = FLinearColor(0.55f, 0.54f, 0.52f); S.Drag = 1.8f;
			Fx->Emit(S);
		}
		if (Parts.Num() > 0)
		{
			AddActorLocalRotation(FRotator(0.f, 0.f, Dt * 630.f));
		}
	}
	else if (Kind == ELDSProjectileKind::Flare)
	{
		if (TrailAcc >= 0.016f)
		{
			TrailAcc = 0.f;
			FLDSEmit F;
			F.Pos = P; F.Vel = FVector(PRnd(40), PRnd(40), PRnd(40)); F.Life = 0.35f; F.Size0 = 16.f; F.Size1 = 3.f;
			F.Color0 = FLinearColor(3.f, 1.8f, 0.7f); F.Color1 = FLinearColor(1.2f, 0.2f, 0.02f); F.Hardness = 1.2f;
			Fx->Emit(F);
			FLDSEmit S;
			S.bAdd = false; S.Pos = P; S.Vel = FVector(PRnd(20), PRnd(20), 20.f); S.Life = 1.4f; S.Size0 = 8.f; S.Size1 = 50.f;
			S.Color0 = FLinearColor(0.7f, 0.68f, 0.64f); S.Color1 = FLinearColor(0.3f, 0.29f, 0.28f); S.Alpha = 0.3f; S.Gravity = -30.f;
			Fx->Emit(S);
		}
	}
}

void ALDSProjectile::StopFlightLoop()
{
	if (FlightLoop)
	{
		FlightLoop->FadeOut(0.1f, 0.f);
		FlightLoop = nullptr;
	}
}

void ALDSProjectile::Freeze()
{
	StopFlightLoop();
	bFrozen = true;
	Velocity = FVector::ZeroVector;
}

void ALDSProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bDetonated)
	{
		return;
	}
	Age += DeltaTime;
	if (!bFrozen)
	{
		float Left = FMath::Min(DeltaTime, 0.1f);
		while (Left > 0.f && !bFrozen && !bDetonated)
		{
			const float H = FMath::Min(Left, 1.f / 60.f);
			Step(H);
			Left -= H;
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		Trail(DeltaTime);
	}
	if (FuseLeft >= 0.f && HasAuthority() && !bDetonated)
	{
		FuseLeft -= DeltaTime;
		if (FuseLeft <= 0.f)
		{
			Detonate(GetActorLocation(), FVector::UpVector);
		}
	}
}

void ALDSProjectile::Step(float Dt)
{
	if (bPinned)
	{
		return;
	}
	Velocity.Z -= GravityCmS2 * Dt;
	const FVector From = GetActorLocation();
	const FVector To = From + Velocity * Dt;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSProjectile), false, this);
	if (Shooter.IsValid() && Age < 0.15f)
	{
		Params.AddIgnoredActor(Shooter.Get());   // don't hit our own capsule leaving the muzzle
	}
	Params.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	const float Radius = Kind == ELDSProjectileKind::Rocket ? 6.f : Kind == ELDSProjectileKind::Grenade ? 5.f : 0.f;
	const bool bHit = Radius > 0.f
		? GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Params)
		: GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
	if (bHit)
	{
		SetActorLocation(Hit.Location);
		OnHitSurface(Hit);
		return;
	}
	SetActorLocation(To);
	if (Kind != ELDSProjectileKind::Grenade && !Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}
}

void ALDSProjectile::OnHitSurface(const FHitResult& Hit)
{
	AActor* Target = Hit.GetActor();
	const bool bBody = Target && UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target) != nullptr;
	const FVector Normal = Hit.ImpactNormal;
	ULDSWeaponFX* Fx = ULDSWeaponFX::Get(this);

	switch (Kind)
	{
	case ELDSProjectileKind::Rocket:
		if (HasAuthority())
		{
			Detonate(Hit.ImpactPoint + Normal * 10.f, Normal);
		}
		else
		{
			Freeze();   // wait for the server's word
			for (UStaticMeshComponent* P : Parts) { P->SetVisibility(false); }
		}
		break;

	case ELDSProjectileKind::Grenade:
		if (bBody || CVarNadeImpact.GetValueOnGameThread() > 0)
		{
			if (HasAuthority()) { Detonate(Hit.ImpactPoint + Normal * 10.f, Normal); }
			else { Freeze(); }
			break;
		}
		++Bounces;
		Velocity = (Velocity - Normal * FVector::DotProduct(Velocity, Normal)) * 0.72f - Normal * FVector::DotProduct(Velocity, Normal) * 0.38f;
		if (FuseLeft < 0.f) { FuseLeft = FuseAfterBounce; }
		if (Bounces >= 4 && HasAuthority()) { FuseLeft = FMath::Min(FuseLeft, 0.05f); }
		SetActorLocation(Hit.ImpactPoint + Normal * 6.f);
		if (Fx && Velocity.Size() > 150.f)
		{
			Fx->Impact(ELDSImpactSurface::Stone, Hit.ImpactPoint, Normal, Velocity.GetSafeNormal(), FLinearColor::White, false);
		}
		break;

	case ELDSProjectileKind::Bolt:
	{
		bPinned = true;
		Freeze();
		const FVector Dir = Velocity.IsNearlyZero() ? GetActorForwardVector() : Velocity.GetSafeNormal();
		if (HasAuthority() && bBody && Weapon.IsValid())
		{
			const FGameplayTag Zone = ULDSCombatLibrary::HitZoneFromBone(Hit.BoneName);
			const float Dmg = Damage * ULDSCombatLibrary::HitZoneMultiplier(Zone, HeadMultiplier);
			if (ULDSCombatLibrary::ApplyDamage(Shooter.Get(), Weapon.Get()->GetOwner(), Target, Dmg, LDSTags::Damage_Bullet, Zone))
			{
				UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
				const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
				Weapon->ReportHit(Target, Dmg, Zone, Set && Set->IsDead(), Hit.ImpactPoint);
			}
		}
		if (Fx)
		{
			Fx->Impact(ULDSWeaponFX::ClassifyHit(Hit), Hit.ImpactPoint, Normal, Dir, FLinearColor::White);
		}
		ULDSSound::PlayNamedAtLocation(this, TEXT("melee_hit"), Hit.ImpactPoint, ELDSAttenuation::GunNear, 0.7f);
		if (bBody)
		{
			SetLifeSpan(0.05f);   // a bolt that finds a body is gone, as in the browser
		}
		else
		{
			SetActorLocation(Hit.ImpactPoint - Dir * 14.f);   // buried a hand's width, the fletching proud
			SetLifeSpan(20.f);    // stays stuck for a while
		}
		break;
	}

	case ELDSProjectileKind::Flare:
	{
		bPinned = true;
		Freeze();
		if (HasAuthority() && bBody && Weapon.IsValid())
		{
			const FGameplayTag Zone = ULDSCombatLibrary::HitZoneFromBone(Hit.BoneName);
			const float Dmg = Damage * ULDSCombatLibrary::HitZoneMultiplier(Zone, HeadMultiplier);
			if (ULDSCombatLibrary::ApplyDamage(Shooter.Get(), Weapon.Get()->GetOwner(), Target, Dmg, LDSTags::Damage_Fire, Zone))
			{
				ULDSCombatLibrary::ApplyBurn(Shooter.Get(), this, Target, BurnDps, BurnDuration);
				UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
				const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
				Weapon->ReportHit(Target, Dmg, Zone, Set && Set->IsDead(), Hit.ImpactPoint);
			}
		}
		if (Fx)
		{
			Fx->Impact(ULDSWeaponFX::ClassifyHit(Hit), Hit.ImpactPoint, Normal, Velocity.GetSafeNormal(), FLinearColor::White);
			if (!bBody)
			{
				Fx->GroundFire(Hit.ImpactPoint, 4.f);
			}
		}
		SetLifeSpan(bBody ? 0.05f : 4.5f);
		break;
	}
	}
}

void ALDSProjectile::Detonate(const FVector& Where, const FVector& Normal)
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;
	DetonationPoint = Where;
	DetonationNormal = Normal;
	SetActorLocation(Where);
	if (Weapon.IsValid() || Shooter.IsValid())
	{
		const float Self = CVarSelfDamage.GetValueOnGameThread();
		RadialDamage(GetWorld(), Shooter.Get(), this, Where, SplashCm, Damage, LDSTags::Damage_Explosive, Self, Weapon.Get());
	}
	PlayDetonationFx();
	ForceNetUpdate();
	SetLifeSpan(1.f);   // long enough for the flag to reach every client
}

void ALDSProjectile::OnRep_Detonated()
{
	if (bDetonated)
	{
		SetActorLocation(FVector(DetonationPoint));
		PlayDetonationFx();
	}
}

void ALDSProjectile::PlayDetonationFx()
{
	Freeze();
	for (UStaticMeshComponent* P : Parts) { if (P) { P->SetVisibility(false); } }
	if (Glow) { Glow->SetVisibility(false); }
	if (ULDSWeaponFX* Fx = ULDSWeaponFX::Get(this))
	{
		Fx->Explosion(FVector(DetonationPoint), FVector(DetonationNormal), SplashCm * 0.8f);
	}
}

int32 ALDSProjectile::RadialDamage(UWorld* World, AActor* Instigator, AActor* Causer, const FVector& Center, float RadiusCm, float Damage,
	FGameplayTag DamageType, float SelfScale, ULDSWeaponComponent* Report)
{
	if (!World || RadiusCm <= 0.f)
	{
		return 0;
	}
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSRadialDamage), false);
	World->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(RadiusCm), Params);

	TSet<AActor*> Done;
	int32 Hurt = 0;
	for (const FOverlapResult& O : Overlaps)
	{
		AActor* Target = O.GetActor();
		if (!Target || Done.Contains(Target) || !UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target))
		{
			continue;
		}
		Done.Add(Target);
		const APawn* AsPawn = Cast<APawn>(Target);
		if (AsPawn && AsPawn->IsPlayerControlled() && Target != Instigator)
		{
			continue;   // no friendly fire in co-op
		}
		const FBox Box = Target->GetComponentsBoundingBox();
		const FVector Closest = Box.GetClosestPointTo(Center);
		const float Dist = FVector::Dist(Center, Closest);
		float Dmg = Damage * FMath::Clamp(1.f - Dist / RadiusCm, 0.f, 1.f);
		if (Target == Instigator)
		{
			Dmg *= SelfScale;
		}
		if (Dmg <= 1.f)
		{
			continue;
		}
		// the blast must see the target: its nearest point, its middle or its head, with only level geometry in the way
		FCollisionQueryParams LosParams(SCENE_QUERY_STAT(LDSBlastLos), false, Target);
		const FVector Mid = Box.GetCenter();
		const FVector Head = FVector(Mid.X, Mid.Y, Box.Max.Z - 15.f);
		bool bSeen = false;
		for (const FVector& Pt : { Closest, Mid, Head })
		{
			FHitResult Block;
			if (!World->LineTraceSingleByObjectType(Block, Center, Pt, FCollisionObjectQueryParams(ECC_WorldStatic), LosParams))
			{
				bSeen = true;
				break;
			}
		}
		if (!bSeen)
		{
			continue;
		}
		const FGameplayTag Zone = LDSTags::HitZone_Chest;
		if (ULDSCombatLibrary::ApplyDamage(Instigator, Causer, Target, Dmg, DamageType, Zone))
		{
			++Hurt;
			if (Report && Target != Instigator)
			{
				UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
				const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
				Report->ReportHit(Target, Dmg, Zone, Set && Set->IsDead(), Mid);
			}
		}
	}
	return Hurt;
}
