#include "Enemies/LDSEnemy.h"

#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "AIController.h"
#include "Animation/AnimSequenceBase.h"
#include "Combat/LDSCombatLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffectTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Tuning: 1 = stand still in the aim pose and never attack, 2 = the same in idle.
	TAutoConsoleVariable<int32> CVarPose(TEXT("lds.enemy.Pose"), 0, TEXT("Zouave test pose: 0 off, 1 aim, 2 idle"));

	const TCHAR* ZouaveDir = TEXT("/Game/Imported/BrowserGame/Characters/zouave/zouave/SkeletalMeshes/");

	FSoftObjectPath ZouaveAsset(const TCHAR* Name)
	{
		const FString Path = FString(ZouaveDir) + Name + TEXT(".") + Name;
		return FSoftObjectPath(Path);
	}

	bool IsAlivePlayer(const APawn* Pawn)
	{
		if (!Pawn || !Pawn->IsPlayerControlled())
		{
			return false;
		}
		const ALDSPlayerState* PS = Pawn->GetPlayerState<ALDSPlayerState>();
		return !PS || !PS->GetAttributes() || !PS->GetAttributes()->IsDead();
	}
}

ALDSEnemy::ALDSEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();

	GetCapsuleComponent()->InitCapsuleSize(42.f, 92.f);
	// Shots trace the Visibility channel: let them through the capsule to the mesh, so the bones give hit zones.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocation(FVector(0.f, 0.f, -92.f));
	Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	Body->SetCollisionProfileName(TEXT("NoCollision"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_Pawn);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetGenerateOverlapEvents(false);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMesh(TEXT("/Game/Imported/BrowserGame/Characters/zouave/zouave/SkeletalMeshes/zouave.zouave"));
	if (BodyMesh.Succeeded())
	{
		Body->SetSkeletalMesh(BodyMesh.Object);
	}

	Hat = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Fez"));
	Hat->SetupAttachment(Body);
	Hat->SetCollisionProfileName(TEXT("NoCollision"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> FezMesh(TEXT("/Game/Imported/BrowserGame/Characters/zouave/zouave/SkeletalMeshes/fez.fez"));
	if (FezMesh.Succeeded())
	{
		Hat->SetSkeletalMesh(FezMesh.Object);
	}

	MuzzleFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlash"));
	MuzzleFlash->SetupAttachment(RootComponent);
	MuzzleFlash->SetRelativeLocation(FVector(165.f, 10.f, 60.f));   // the musket's muzzle in the aim pose
	MuzzleFlash->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
	MuzzleFlash->SetIntensityUnits(ELightUnits::Candelas);
	MuzzleFlash->SetIntensity(0.f);
	MuzzleFlash->SetAttenuationRadius(600.f);
	MuzzleFlash->SetCastShadows(false);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = BaseSpeed;
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;
	bUseControllerRotationYaw = false;
	Move->MaxStepHeight = 50.f;
	Move->SetWalkableFloorAngle(50.f);

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystem->SetIsReplicated(true);
	AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Attributes = CreateDefaultSubobject<ULDSAttributeSet>(TEXT("Attributes"));

	AnimRise = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouaverise")));
	AnimIdle = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouaveidle")));
	AnimRun = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouaverun")));
	AnimAim = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouaveaim")));
	AnimFire = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouavefire")));
	AnimStab = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouavestab")));
	AnimHit = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouavehit_front")));
	AnimDeathA = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouavedeath_forward")));
	AnimDeathB = TSoftObjectPtr<UAnimSequenceBase>(ZouaveAsset(TEXT("zouavedeath_back")));
}

UAbilitySystemComponent* ALDSEnemy::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ALDSEnemy::SetWave(int32 Wave)
{
	// The browser: hp x (1 + 0.04 wave), speed x (1 + min(0.5, 0.02 wave)).
	HealthScale = 1.f + 0.04f * Wave;
	SpeedScale = 1.f + FMath::Min(0.5f, 0.02f * Wave);
	GetCharacterMovement()->MaxWalkSpeed = BaseSpeed * SpeedScale;
	// Before BeginPlay the ability system hasn't picked up its attribute set yet; BeginPlay applies the health then.
	if (HasActorBegunPlay() && HasAuthority() && Attributes)
	{
		AbilitySystem->SetNumericAttributeBase(ULDSAttributeSet::GetMaxHealthAttribute(), BaseHealth * HealthScale);
		AbilitySystem->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), BaseHealth * HealthScale);
	}
}

void ALDSEnemy::BeginPlay()
{
	Super::BeginPlay();

	Rise = AnimRise.LoadSynchronous();
	Idle = AnimIdle.LoadSynchronous();
	Run = AnimRun.LoadSynchronous();
	Aim = AnimAim.LoadSynchronous();
	Fire = AnimFire.LoadSynchronous();
	StabAnim = AnimStab.LoadSynchronous();
	Hit = AnimHit.LoadSynchronous();
	DeathA = AnimDeathA.LoadSynchronous();
	DeathB = AnimDeathB.LoadSynchronous();

	if (Hat && GetMesh())
	{
		Hat->SetLeaderPoseComponent(GetMesh());
	}

	AbilitySystem->InitAbilityActorInfo(this, this);
	if (HasAuthority())
	{
		AbilitySystem->SetNumericAttributeBase(ULDSAttributeSet::GetMaxHealthAttribute(), BaseHealth * HealthScale);
		AbilitySystem->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), BaseHealth * HealthScale);
		Attributes->OnDeath.AddUObject(this, &ALDSEnemy::HandleDeath);
	}
	AbilitySystem->GetGameplayAttributeValueChangeDelegate(ULDSAttributeSet::GetHealthAttribute())
		.AddUObject(this, &ALDSEnemy::HandleHealthChanged);

	BornAt = GetWorld()->GetTimeSeconds();
	bPresses = FMath::FRand() < 0.35f;   // the browser's mb.ph < 2.1 of 6
	NextAttack = BornAt + 1.f;
	if (Rise)
	{
		PlayOnce(Rise);
		AnimState = EAnimState::Rise;
	}
}

void ALDSEnemy::PlayLoop(EAnimState State, UAnimSequenceBase* Anim, float Rate)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Anim || !Body)
	{
		return;
	}
	if (AnimState != State)
	{
		AnimState = State;
		Body->PlayAnimation(Anim, true);
	}
	Body->SetPlayRate(Rate);
}

void ALDSEnemy::PlayOnce(UAnimSequenceBase* Anim, float Rate)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Anim || !Body)
	{
		return;
	}
	Body->PlayAnimation(Anim, false);
	Body->SetPlayRate(Rate);
	AnimState = EAnimState::OneShot;
	BusyUntil = GetWorld()->GetTimeSeconds() + Anim->GetPlayLength() / FMath::Max(Rate, 0.1f) - 0.05f;
}

APawn* ALDSEnemy::FindTarget(float& OutDist) const
{
	APawn* Best = nullptr;
	OutDist = TNumericLimits<float>::Max();
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* P = *It;
		if (!IsAlivePlayer(P))
		{
			continue;
		}
		const float D = FVector::Dist(P->GetActorLocation(), GetActorLocation());
		if (D < OutDist)
		{
			OutDist = D;
			Best = P;
		}
	}
	return Best;
}

bool ALDSEnemy::ClearLine(const FVector& From, const FVector& To, const AActor* Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSEnemyLine), false, this);
	FHitResult HitResult;
	if (!GetWorld()->LineTraceSingleByChannel(HitResult, From, To, ECC_Visibility, Params))
	{
		return true;
	}
	return HitResult.GetActor() == Target;
}

void ALDSEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Now = GetWorld()->GetTimeSeconds();
	if (MuzzleFlash && FlashUntil > 0.f && Now > FlashUntil)
	{
		MuzzleFlash->SetIntensity(0.f);
		FlashUntil = 0.f;
	}
	if (bDead)
	{
		return;
	}

	if (const int32 Pose = CVarPose.GetValueOnGameThread())
	{
		PlayLoop(Pose == 1 ? EAnimState::Aim : EAnimState::Idle, Pose == 1 ? Aim : Idle);
		return;
	}

	float Dist = 0.f;
	APawn* Target = FindTarget(Dist);
	const bool bBusy = Now < BusyUntil;

	if (!Target)
	{
		if (!bBusy)
		{
			PlayLoop(EAnimState::Idle, Idle);
		}
		return;
	}

	// Face the target.
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FRotator Want(0.f, ToTarget.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 6.f));

	if (HasAuthority() && Now - BornAt > 1.f && AnimState != EAnimState::Rise)
	{
		// Move: musket men hold at range unless they can't see, or are the pressing kind.
		const bool bAdvance = (Dist > HoldDistance || Now < BlindUntil || bPresses) && Dist > 150.f;
		if (bAdvance && !bBusy)
		{
			AddMovementInput(ToTarget.GetSafeNormal2D(), 1.f);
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

	if (AnimState == EAnimState::Rise && !bBusy)
	{
		AnimState = EAnimState::None;
	}
	if (!bBusy && AnimState != EAnimState::Rise)
	{
		const float Speed = GetVelocity().Size2D();
		if (Speed > 20.f)
		{
			PlayLoop(EAnimState::Run, Run, FMath::Clamp(Speed / RunClipSpeed, 0.4f, 1.6f));
		}
		else if (Now - LastShot < MusketCooldown + 1.f && Aim)
		{
			PlayLoop(EAnimState::Aim, Aim);
		}
		else
		{
			PlayLoop(EAnimState::Idle, Idle);
		}
	}
}

void ALDSEnemy::FireMusket(APawn* Target, float Dist)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Fwd = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float FeetZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Muzzle = FVector(GetActorLocation().X, GetActorLocation().Y, FeetZ + 138.f) + Fwd * 100.f;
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
	PlayOnce(Fire);
	if (MuzzleFlash)
	{
		MuzzleFlash->SetIntensity(400.f);
		FlashUntil = Now + 0.07f;
	}

	const float TargetSpeedMs = Target->GetVelocity().Size2D() / 100.f;
	const float HitChance = FMath::Clamp(0.86f - (Dist / 100.f) * 0.021f - TargetSpeedMs * 0.07f, 0.18f, 0.86f);
	const bool bHits = FMath::FRand() < HitChance;
	UE_LOG(LogTemp, Verbose, TEXT("LDSEnemy %s fires at %.1f m: %s"), *GetName(), Dist / 100.f, bHits ? TEXT("hit") : TEXT("miss"));
	if (bHits)
	{
		ULDSCombatLibrary::ApplyDamage(this, this, Target, MusketDamage, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
	}
}

void ALDSEnemy::Stab(APawn* Target)
{
	const float Now = GetWorld()->GetTimeSeconds();
	NextAttack = Now + StabCooldown;
	PlayOnce(StabAnim, 1.2f);
	ULDSCombatLibrary::ApplyDamage(this, this, Target, StabDamage, LDSTags::Damage_Melee, LDSTags::HitZone_Chest);
}

void ALDSEnemy::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	if (bDead || Data.NewValue >= Data.OldValue || Data.NewValue <= 0.f)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	// A flinch, but not over a shot or a stab already under way, and not every pellet of a shotgun.
	if (Hit && AnimState != EAnimState::OneShot && AnimState != EAnimState::Rise)
	{
		PlayOnce(Hit, 1.3f);
		BusyUntil = FMath::Min(BusyUntil, Now + 0.35f);
	}
}

void ALDSEnemy::HandleDeath(AActor* Victim, AActor* Killer, float Damage)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	AnimState = EAnimState::Dead;

	if (const APawn* KillerPawn = Cast<APawn>(Killer))
	{
		if (ALDSPlayerState* PS = KillerPawn->GetPlayerState<ALDSPlayerState>())
		{
			PS->AddPoints(KillBounty);
		}
	}

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UAnimSequenceBase* Death = FMath::RandBool() ? DeathA : DeathB)
	{
		GetMesh()->PlayAnimation(Death, false);
		GetMesh()->SetPlayRate(1.f);
	}
	SetLifeSpan(8.f);
	OnEnemyDied.Broadcast(this);
}
