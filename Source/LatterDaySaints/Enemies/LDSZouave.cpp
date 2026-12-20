#include "Enemies/LDSZouave.h"

#include "Abilities/LDSGameplayTags.h"
#include "Audio/LDSSound.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* ZouaveDir = TEXT("/Game/Imported/BrowserGame/Characters/zouave/zouave/SkeletalMeshes/");
	FString ZouaveMesh(const TCHAR* Name) { return FString(ZouaveDir) + Name + TEXT(".") + Name; }
}

ALDSZouave::ALDSZouave()
{
	EnemyType = ELDSEnemyType::Shambler;
	KillBounty = 60;
	BaseHealth = 60.f;
	BaseSpeed = 170.f;
	RunClipSpeed = 240.f;
	MeleeDamage = StabDamage;

	ConfigureBody(*ZouaveMesh(TEXT("zouave")), 42.f, 92.f);
	Hat = AddAccessory(TEXT("Fez"), *ZouaveMesh(TEXT("fez")));

	MuzzleFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlash"));
	MuzzleFlash->SetupAttachment(RootComponent);
	MuzzleFlash->SetRelativeLocation(FVector(165.f, 10.f, 60.f));   // the musket's muzzle in the aim pose
	MuzzleFlash->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
	MuzzleFlash->SetIntensityUnits(ELightUnits::Candelas);
	MuzzleFlash->SetIntensity(0.f);
	MuzzleFlash->SetAttenuationRadius(600.f);
	MuzzleFlash->SetCastShadows(false);

	AnimRise = AnimAsset(ZouaveDir, TEXT("zouaverise"));
	AnimIdle = AnimAsset(ZouaveDir, TEXT("zouaveidle"));
	AnimRun = AnimAsset(ZouaveDir, TEXT("zouaverun"));
	AnimAim = AnimAsset(ZouaveDir, TEXT("zouaveaim"));
	AnimFire = AnimAsset(ZouaveDir, TEXT("zouavefire"));
	AnimStab = AnimAsset(ZouaveDir, TEXT("zouavestab"));
	AnimAttacks.Add(AnimStab);
	AnimHit = AnimAsset(ZouaveDir, TEXT("zouavehit_front"));
	AnimDeathA = AnimAsset(ZouaveDir, TEXT("zouavedeath_forward"));
	AnimDeathB = AnimAsset(ZouaveDir, TEXT("zouavedeath_back"));
}

USkeletalMeshComponent* ALDSZouave::AddAccessory(const FName& Name, const TCHAR* MeshPath)
{
	USkeletalMeshComponent* Part = CreateDefaultSubobject<USkeletalMeshComponent>(Name);
	Part->SetupAttachment(GetMesh());
	Part->SetCollisionProfileName(TEXT("NoCollision"));
	ConstructorHelpers::FObjectFinder<USkeletalMesh> Finder(MeshPath);
	if (Finder.Succeeded())
	{
		Part->SetSkeletalMesh(Finder.Object);
	}
	return Part;
}

void ALDSZouave::DressAsOfficer(float Scale, float Radius, float Height, bool bSash)
{
	// Capsule and mesh grow together (the browser scales the group and the model alike).
	GetCapsuleComponent()->InitCapsuleSize(Radius, Height);
	BodyBaseZ = -Height;
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, BodyBaseZ));
	GetMesh()->SetRelativeScale3D(FVector(Scale));
	if (Hat)
	{
		Hat->SetVisibility(false);
	}
	Accessories.Add(AddAccessory(TEXT("Kepi"), *ZouaveMesh(TEXT("kepi"))));
	Accessories.Add(AddAccessory(TEXT("Epaulettes"), *ZouaveMesh(TEXT("officer_epaulettes"))));
	Accessories.Add(AddAccessory(TEXT("Sword"), *ZouaveMesh(TEXT("officer_sword"))));
	if (bSash)
	{
		Accessories.Add(AddAccessory(TEXT("Sash"), *ZouaveMesh(TEXT("officer_sash"))));
	}
	MuzzleFlash->SetRelativeLocation(FVector(165.f * Scale, 10.f, 60.f * Scale));
}

ALDSCaptain::ALDSCaptain()
{
	EnemyType = ELDSEnemyType::Captain;
	KillBounty = 400;
	BaseHealth = 900.f;
	MusketDamage = 24.f;
	MusketCooldown = 2.6f;
	StabDamage = 22.f;
	MeleeDamage = 22.f;
	DressAsOfficer(1.14f, 50.f, 105.f, false);
}

ALDSColonel::ALDSColonel()
{
	EnemyType = ELDSEnemyType::Colonel;
	KillBounty = 900;
	BaseHealth = 2400.f;
	MusketDamage = 30.f;
	MusketCooldown = 1.9f;
	StabDamage = 30.f;
	MeleeDamage = 30.f;
	DressAsOfficer(1.26f, 56.f, 115.f, true);
}

void ALDSZouave::BeginPlay()
{
	Super::BeginPlay();
	AimClip = AnimAim.LoadSynchronous();
	FireClip = AnimFire.LoadSynchronous();

	if (Hat && GetMesh())
	{
		Hat->SetLeaderPoseComponent(GetMesh());
	}
	for (USkeletalMeshComponent* Part : Accessories)
	{
		if (Part)
		{
			Part->SetLeaderPoseComponent(GetMesh());
		}
	}
	bPresses = FMath::FRand() < 0.35f;   // the browser's mb.ph < 2.1 of 6
}

void ALDSZouave::ApplyTestPose(int32 Pose)
{
	if (Pose == 1)
	{
		PlayLoop(EAnimState::Aim, AimClip);
		return;
	}
	Super::ApplyTestPose(Pose);
}

bool ALDSZouave::ClearLine(const FVector& From, const FVector& To, const AActor* Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSEnemyLine), false, this);
	FHitResult HitResult;
	if (!GetWorld()->LineTraceSingleByChannel(HitResult, From, To, ECC_Visibility, Params))
	{
		return true;
	}
	return HitResult.GetActor() == Target;
}

void ALDSZouave::Tick(float DeltaSeconds)
{
	if (MuzzleFlash && FlashUntil > 0.f && GetWorld()->GetTimeSeconds() > FlashUntil)
	{
		MuzzleFlash->SetIntensity(0.f);
		FlashUntil = 0.f;
	}
	Super::Tick(DeltaSeconds);
}

void ALDSZouave::Think(APawn* Target, float Dist, float Now, float DeltaSeconds)
{
	const bool bBusy = IsBusy(Now);
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();

	// Musket men hold at range unless they can't see, or are the pressing kind.
	const bool bAdvance = (Dist > HoldDistance || Now < BlindUntil || bPresses) && Dist > 150.f;
	if (bAdvance && !bBusy)
	{
		SteerAlong(ToTarget, Now);
	}

	if (Dist < MusketRange && Now > NextAttack && !bBusy)
	{
		if (Dist < StabRange)
		{
			Stab(Target);
		}
		else
		{
			FireMusket(Target, Dist);
		}
	}
}

void ALDSZouave::UpdateLocomotionAnim(float Now, float Dist)
{
	const float Speed = GetVelocity().Size2D();
	if (Speed > 20.f)
	{
		PlayLoop(EAnimState::Run, RunClip, FMath::Clamp(Speed / RunClipSpeed, 0.4f, 1.6f));
	}
	else if (Now - LastShot < MusketCooldown + 1.f && AimClip)
	{
		PlayLoop(EAnimState::Aim, AimClip);
	}
	else
	{
		PlayLoop(EAnimState::Idle, IdleClip);
	}
}

void ALDSZouave::FireMusket(APawn* Target, float Dist)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Fwd = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float FeetZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Size = GetMesh()->GetRelativeScale3D().X;
	const FVector Muzzle = FVector(GetActorLocation().X, GetActorLocation().Y, FeetZ + 138.f * Size) + Fwd * 100.f;
	const float TargetFeet = Target->GetActorLocation().Z - Target->GetSimpleCollisionHalfHeight();
	const FVector AimAt(Target->GetActorLocation().X, Target->GetActorLocation().Y, TargetFeet + 115.f);

	if (!ClearLine(Muzzle, AimAt, Target))
	{
		BlindUntil = Now + 1.6f;   // no clear line: he moves up instead
		NextAttack = Now + 0.5f;
		return;
	}

	NextAttack = Now + MusketCooldown * FMath::FRandRange(0.85f, 1.15f);
	LastShot = Now;
	PlayOnce(FireClip);
	MulticastMusket(Muzzle);   // the report and the flash, on every machine

	const float TargetSpeedMs = Target->GetVelocity().Size2D() / 100.f;
	const float HitChance = FMath::Clamp(0.86f - (Dist / 100.f) * 0.021f - TargetSpeedMs * 0.07f, 0.18f, 0.86f);
	const bool bHits = FMath::FRand() < HitChance;
	UE_LOG(LogTemp, Verbose, TEXT("LDSEnemy %s fires at %.1f m: %s"), *GetName(), Dist / 100.f, bHits ? TEXT("hit") : TEXT("miss"));
	if (bHits)
	{
		Hurt(Target, MusketDamage, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
	}
}

void ALDSZouave::MulticastMusket_Implementation(FVector_NetQuantize Muzzle)
{
	ULDSSound::PlayGunshot(this, ELDSGunFamily::Musket, Muzzle);
	if (MuzzleFlash)
	{
		MuzzleFlash->SetIntensity(400.f);
		FlashUntil = GetWorld()->GetTimeSeconds() + 0.07f;
	}
}

void ALDSZouave::Stab(APawn* Target)
{
	const float Now = GetWorld()->GetTimeSeconds();
	NextAttack = Now + StabCooldown;
	PlaySfxNet(ELDSEnemyEvent::Attack);
	PlayOnce(AttackClips.Num() ? AttackClips[0].Get() : nullptr, 1.2f);
	Hurt(Target, StabDamage, LDSTags::Damage_Melee, LDSTags::HitZone_Chest);
}
