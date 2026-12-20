#include "Enemies/LDSEnemy.h"

#include "Audio/LDSSound.h"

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
#include "NavigationPath.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "World/LDSBreach.h"
#include "NavigationSystem.h"
#include "HAL/IConsoleManager.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffectTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Tuning: stand still in a pose and never attack. 1 aim, 2 idle, 3 attack, 4 run, 5 walk.
	TAutoConsoleVariable<int32> CVarPose(TEXT("lds.enemy.Pose"), 0, TEXT("Enemy test pose: 0 off, 1 aim, 2 idle, 3 attack, 4 run, 5 walk"));
	TAutoConsoleVariable<float> CVarTelegraph(TEXT("lds.Feel.Telegraph"), 1.f, TEXT("Strength of the glow that builds through an enemy's wind-up (0 off)."));
	TAutoConsoleVariable<float> CVarApproachCues(TEXT("lds.Feel.ApproachCues"), 1.f, TEXT("Volume of the growls and heavy footfalls of enemies closing in (0 off)."));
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

	TelegraphLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("TelegraphLight"));
	TelegraphLight->SetupAttachment(RootComponent);
	TelegraphLight->SetRelativeLocation(FVector(40.f, 0.f, 40.f));
	TelegraphLight->SetLightColor(FLinearColor(1.f, 0.28f, 0.08f));
	TelegraphLight->SetIntensityUnits(ELightUnits::Candelas);
	TelegraphLight->SetIntensity(0.f);
	TelegraphLight->SetAttenuationRadius(380.f);
	TelegraphLight->SetCastShadows(false);
	TelegraphLight->SetVisibility(false);
}

void ALDSEnemy::ConfigureBody(const TCHAR* MeshPath, float Radius, float HalfHeight, float MeshScale)
{
	GetCapsuleComponent()->InitCapsuleSize(Radius, HalfHeight);
	USkeletalMeshComponent* Body = GetMesh();
	BodyBaseZ = -HalfHeight;
	Body->SetRelativeLocation(FVector(0.f, 0.f, BodyBaseZ));
	Body->SetRelativeScale3D(FVector(MeshScale));
	ConstructorHelpers::FObjectFinder<USkeletalMesh> Finder(MeshPath);
	if (Finder.Succeeded())
	{
		Body->SetSkeletalMesh(Finder.Object);
	}
}

TSoftObjectPtr<UAnimSequenceBase> ALDSEnemy::AnimAsset(const TCHAR* Dir, const TCHAR* Name)
{
	return TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(FString(Dir) + Name + TEXT(".") + Name));
}

float ALDSEnemy::BodyHalfHeight() const
{
	return GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

FText ALDSEnemy::GetDisplayName() const
{
	switch (EnemyType)
	{
	case ELDSEnemyType::Shambler: return NSLOCTEXT("LDSEnemy", "Zouave", "Zouave");
	case ELDSEnemyType::Hound: return NSLOCTEXT("LDSEnemy", "Hound", "Hound");
	case ELDSEnemyType::Wisp: return NSLOCTEXT("LDSEnemy", "Wisp", "Wisp");
	case ELDSEnemyType::Brute: return NSLOCTEXT("LDSEnemy", "Craftsman", "The Craftsman");
	case ELDSEnemyType::Ruffian: return NSLOCTEXT("LDSEnemy", "Ruffian", "Ruffian");
	case ELDSEnemyType::Bee: return NSLOCTEXT("LDSEnemy", "Bee", "Bee");
	case ELDSEnemyType::Rig: return NSLOCTEXT("LDSEnemy", "Rig", "The Rig");
	case ELDSEnemyType::Captain: return NSLOCTEXT("LDSEnemy", "Captain", "Zouave captain");
	case ELDSEnemyType::Colonel: return NSLOCTEXT("LDSEnemy", "Colonel", "Zouave colonel");
	}
	return FText::GetEmpty();
}

UAbilitySystemComponent* ALDSEnemy::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ALDSEnemy::SetWave(int32 Wave)
{
	// The browser: hp x (1 + 0.04 wave) (the type may say otherwise), speed x (1 + min(0.5, 0.02 wave)).
	HealthScale = ComputeHealthScale(Wave);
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

	RiseClip = AnimRise.LoadSynchronous();
	IdleClip = AnimIdle.LoadSynchronous();
	RunClip = AnimRun.LoadSynchronous();
	WalkClip = AnimWalk.LoadSynchronous();
	HitClip = AnimHit.LoadSynchronous();
	DeathAClip = AnimDeathA.LoadSynchronous();
	DeathBClip = AnimDeathB.LoadSynchronous();
	AttackClips.Reset();
	for (const TSoftObjectPtr<UAnimSequenceBase>& A : AnimAttacks)
	{
		if (UAnimSequenceBase* Loaded = A.LoadSynchronous())
		{
			AttackClips.Add(Loaded);
		}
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
	PlaySfx(ELDSEnemyEvent::Rise);
	UE_LOG(LogTemp, Log, TEXT("[LDSEnemy] %s born: mesh %s, rise %.2fs, idle %s, run %s"), *GetName(), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()),
		RiseClip ? RiseClip->GetPlayLength() : -1.f, *GetNameSafe(IdleClip), *GetNameSafe(RunClip));
	NextAttack = BornAt + 1.f;
	if (RiseClip)
	{
		RiseSeconds = FMath::Min(RiseClip->GetPlayLength(), 1.7f);
		DoPlayOnce(RiseClip, 1.f);
		AnimState = EAnimState::Rise;
		bSinkWhenRising = false;
	}
	else
	{
		RiseSeconds = 1.7f;
	}
}

bool ALDSEnemy::IsAlivePlayer(const APawn* Pawn)
{
	if (!Pawn || !Pawn->IsPlayerControlled())
	{
		return false;
	}
	const ALDSPlayerState* PS = Pawn->GetPlayerState<ALDSPlayerState>();
	return !PS || !PS->GetAttributes() || !PS->GetAttributes()->IsDead();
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

void ALDSEnemy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSEnemy, bDead);
	DOREPLIFETIME(ALDSEnemy, DeathVariant);
}

void ALDSEnemy::PlayOnce(UAnimSequenceBase* Anim, float Rate)
{
	// The server picks the clip and tells everyone; a client never starts one by itself.
	if (GetNetMode() == NM_Client)
	{
		return;
	}
	DoPlayOnce(Anim, Rate);
	if (Anim && HasAuthority() && GetNetMode() != NM_Standalone)
	{
		MulticastPlayOnce(Anim, Rate);
	}
}

void ALDSEnemy::MulticastPlayOnce_Implementation(UAnimSequenceBase* Anim, float Rate)
{
	if (!HasAuthority() && !bDead)
	{
		DoPlayOnce(Anim, Rate);
	}
}

void ALDSEnemy::MulticastSfx_Implementation(uint8 Event, float Volume)
{
	if (!HasAuthority())
	{
		PlaySfx(static_cast<ELDSEnemyEvent>(Event), Volume);
	}
}

void ALDSEnemy::PlaySfxNet(ELDSEnemyEvent Event, float Volume) const
{
	PlaySfx(Event, Volume);
	if (HasAuthority() && GetNetMode() != NM_Standalone)
	{
		const_cast<ALDSEnemy*>(this)->MulticastSfx(static_cast<uint8>(Event), Volume);
	}
}

void ALDSEnemy::DoPlayOnce(UAnimSequenceBase* Anim, float Rate)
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
		const float D = FVector::Dist2D(P->GetActorLocation(), GetActorLocation());
		if (D < OutDist)
		{
			OutDist = D;
			Best = P;
		}
	}
	return Best;
}

void ALDSEnemy::Hurt(APawn* Target, float Damage, FGameplayTag Type, FGameplayTag Zone) const
{
	UE_LOG(LogTemp, Log, TEXT("[LDSEnemy] %s (%s) hits %s for %.0f"), *GetName(), LDSEnemies::TypeName(EnemyType), *GetNameSafe(Target), Damage);
	ULDSCombatLibrary::ApplyDamage(const_cast<ALDSEnemy*>(this), const_cast<ALDSEnemy*>(this), Target, Damage, Type, Zone);
}

void ALDSEnemy::PlaySfx(ELDSEnemyEvent Event, float Volume) const
{
	ELDSEnemySound Who = ELDSEnemySound::Zouave;
	switch (EnemyType)
	{
	case ELDSEnemyType::Hound: Who = ELDSEnemySound::Wolf; break;
	case ELDSEnemyType::Brute: Who = ELDSEnemySound::Craftsman; break;
	case ELDSEnemyType::Ruffian: Who = ELDSEnemySound::Ruffian; break;
	case ELDSEnemyType::Bee: Who = ELDSEnemySound::Bee; break;
	default: break;
	}
	ULDSSound::PlayEnemySound(this, Who, Event, GetActorLocation(), Volume);
}

UAnimSequenceBase* ALDSEnemy::PickAttackAnim() const
{
	return AttackClips.Num() > 0 ? AttackClips[FMath::RandRange(0, AttackClips.Num() - 1)].Get() : nullptr;
}

void ALDSEnemy::BeginMelee(APawn* Target, float Now)
{
	NextAttack = Now + MeleeCooldown;
	PendingTarget = Target;
	PendingMeleeAt = Now + MeleeWindup;
	TelegraphFrom = Now;
	TelegraphTo = PendingMeleeAt;
	PlaySfxNet(ELDSEnemyEvent::Attack);
	PlayOnce(PickAttackAnim(), AttackPlayRate);
}

void ALDSEnemy::OnMeleeLanded(APawn* Target, bool bStillInRange)
{
	if (bStillInRange)
	{
		Hurt(Target, MeleeDamage, LDSTags::Damage_Melee, LDSTags::HitZone_Chest);
	}
}

bool ALDSEnemy::HasGroundAhead(const FVector& Dir) const
{
	const float Feet = GetActorLocation().Z - BodyHalfHeight();
	const FVector At = GetActorLocation() + Dir * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 140.f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSEnemyGround), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 150.f), At - FVector(0.f, 0.f, 450.f), ECC_WorldStatic, Params))
	{
		return false;
	}
	return Hit.ImpactPoint.Z > Feet - 160.f && Hit.ImpactNormal.Z > 0.5f;
}

FVector ALDSEnemy::PathDirection(const FVector& Goal, float Now)
{
	if (Now >= NextPathAt || FVector::Dist2D(Goal, PathGoal) > 300.f)
	{
		NextPathAt = Now + 0.6f + FMath::FRand() * 0.3f;   // spread the queries over frames
		PathGoal = Goal;
		PathPoints.Reset();
		PathIndex = 1;
		if (UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), GetActorLocation(), Goal, this))
		{
			if (Path->IsValid() && Path->PathPoints.Num() > 1)
			{
				PathPoints = Path->PathPoints;   // a partial path leads to the nearest reachable point: better than ramming a cliff
			}
			if (bLoggedNoProgress || NoProgressTime > 2.f)
			{
				UE_LOG(LogTemp, Display, TEXT("[enemy] %s path from %s to %s: valid=%d partial=%d points=%d"), *GetName(), *GetActorLocation().ToString(), *Goal.ToString(), Path->IsValid(), Path->IsPartial(), Path->PathPoints.Num());
			}
		}
		else if (bLoggedNoProgress || NoProgressTime > 2.f)
		{
			UE_LOG(LogTemp, Display, TEXT("[enemy] %s no path object from %s to %s"), *GetName(), *GetActorLocation().ToString(), *Goal.ToString());
		}
	}
	const FVector Here = GetActorLocation();
	while (PathPoints.IsValidIndex(PathIndex) && FVector::Dist2D(Here, PathPoints[PathIndex]) < 120.f)
	{
		++PathIndex;
	}
	if (!PathPoints.IsValidIndex(PathIndex))
	{
		return FVector::ZeroVector;
	}
	// Progress along a winding path is the length still to walk, not the straight-line distance (a detour round a bank
	// makes that grow); the 8 s no-progress check reads it.
	float Remaining = FVector::Dist2D(Here, PathPoints[PathIndex]);
	for (int32 I = PathIndex + 1; I < PathPoints.Num(); ++I)
	{
		Remaining += FVector::Dist2D(PathPoints[I - 1], PathPoints[I]);
	}
	CurrentGoalDist = Remaining;
	return (PathPoints[PathIndex] - Here).GetSafeNormal2D();
}

void ALDSEnemy::SteerAlong(const FVector& WantDir, float Now)
{
	FVector Dir = WantDir.GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		return;
	}
	bTriedMove = true;
	// A long way to go on foot: follow the navmesh round walls, fences and gullies when there is one here.
	if (WantDir.Size2D() > 300.f && GetCharacterMovement()->IsMovingOnGround())
	{
		const FVector PathDir = PathDirection(GetActorLocation() + WantDir, Now);
		if (!PathDir.IsNearlyZero())
		{
			Dir = PathDir;
		}
	}
	if (Now < SidestepUntil)
	{
		Dir = Dir.RotateAngleAxis(70.f * SidestepSign, FVector::UpVector);
	}
	if (!HasGroundAhead(Dir))
	{
		// A drop or a bank in the way: turn to whichever side has ground.
		bool bFound = false;
		for (const float Angle : { 40.f, -40.f, 80.f, -80.f, 130.f, -130.f })
		{
			const FVector Try = Dir.RotateAngleAxis(Angle, FVector::UpVector);
			if (HasGroundAhead(Try))
			{
				Dir = Try;
				bFound = true;
				break;
			}
		}
		if (!bFound)
		{
			return;   // boxed in: stand (and count as stuck)
		}
	}
	AddMovementInput(Dir, 1.f);
}

bool ALDSEnemy::UsesGate() const
{
	return EnemyType != ELDSEnemyType::Wisp && EnemyType != ELDSEnemyType::Bee && EnemyType != ELDSEnemyType::Rig;
}

namespace
{
	// The fort's rectangle: the bounds of its breaches, which sit on the perimeter (main.js: three to a side).
	bool FortRect(const UWorld* World, FBox2D& Out)
	{
		TArray<ALDSBreach*> All;
		ALDSBreach::GetAllBreaches(World, All);
		if (All.Num() == 0)
		{
			return false;
		}
		Out = FBox2D(ForceInit);
		for (const ALDSBreach* B : All)
		{
			Out += FVector2D(B->GetActorLocation());
		}
		return true;
	}
}

bool ALDSEnemy::TickGate(APawn* Target, float Now)
{
	if (!UsesGate())
	{
		return false;
	}
	// Re-decide twice a second while not committed: outside the wire with the prey inside means "go through a gate"
	// (also after the prey hops back in); prey outside too, or this one already inside, means chase normally.
	if (Gate == EGate::Unchecked || (Gate == EGate::Done && Now >= NextGateCheck))
	{
		NextGateCheck = Now + 0.5f;
		FBox2D Fort;
		if (FortRect(GetWorld(), Fort))
		{
			Gate = EGate::Done;
			if (!Fort.IsInside(FVector2D(GetActorLocation())) && Fort.IsInside(FVector2D(Target->GetActorLocation())))
			{
				if (ALDSBreach* Nearest = ALDSBreach::FindNearestBreach(GetWorld(), GetActorLocation()))
				{
					GateBreach = Nearest;
					Gate = EGate::ToOutside;
					BestGoalDist = 1e9f;
				}
			}
		}
		else
		{
			Gate = EGate::Done;
		}
	}
	else if (Gate != EGate::Done && Now >= NextGateCheck)
	{
		NextGateCheck = Now + 0.5f;
		FBox2D Fort;
		if (FortRect(GetWorld(), Fort) && !Fort.IsInside(FVector2D(Target->GetActorLocation())) && !Fort.IsInside(FVector2D(GetActorLocation())))
		{
			Gate = EGate::Done;   // the prey left the wire: no gate for it
		}
	}
	if (Gate == EGate::Done)
	{
		return false;
	}
	ALDSBreach* B = GateBreach.Get();
	if (!B)
	{
		Gate = EGate::Done;
		return false;
	}
	const FVector Here = GetActorLocation();
	const bool bOutsideSide = FVector::DotProduct(Here - B->GetActorLocation(), B->GetOutward()) > 0.f;
	if (Gate == EGate::ToOutside)
	{
		const FVector Goal = B->GetOutsidePoint();
		CurrentGoalDist = FVector::Dist2D(Here, Goal);
		if (CurrentGoalDist < 110.f)
		{
			Gate = EGate::Tearing;
			NextTearAt = Now + 0.3f;
			BestGoalDist = 1e9f;
		}
		else
		{
			SteerAlong(Goal - Here, Now);
			return true;
		}
	}
	if (Gate == EGate::Tearing)
	{
		SetActorRotation(FRotator(0.f, (-B->GetOutward()).Rotation().Yaw, 0.f));
		bTriedMove = false;   // standing to tear is not being stuck
		NoProgressTime = 0.f;
		if (B->IsOpen())
		{
			Gate = EGate::ToInside;
			BestGoalDist = 1e9f;
		}
		else
		{
			if (Now >= NextTearAt && !IsBusy(Now))
			{
				B->TearPlank();
				NextTearAt = Now + 1.25f + FMath::FRand() * 0.5f;
				PlaySfx(ELDSEnemyEvent::Attack);
				PlayOnce(PickAttackAnim(), AttackPlayRate);
			}
			return true;
		}
	}
	if (Gate == EGate::ToInside)
	{
		if (!B->IsOpen() && bOutsideSide)
		{
			Gate = EGate::Tearing;   // someone nailed it up again
			return true;
		}
		const FVector Goal = B->GetInsidePoint();
		CurrentGoalDist = FVector::Dist2D(Here, Goal);
		if (CurrentGoalDist < 110.f || FVector::DotProduct(Here - B->GetActorLocation(), B->GetOutward()) < -150.f)
		{
			Gate = EGate::Done;
			BestGoalDist = 1e9f;
			return false;
		}
		SteerAlong(Goal - Here, Now);
		return true;
	}
	return false;
}

void ALDSEnemy::Think(APawn* Target, float Dist, float Now, float DeltaSeconds)
{
	const bool bBusy = IsBusy(Now);
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	// The browser stops at 0.7 of its reach, so the swing always finds you.
	if (Dist > MeleeRange * 0.7f && !bBusy)
	{
		SteerAlong(ToTarget, Now);
	}
	if (Dist < MeleeRange && Now > NextAttack && !bBusy)
	{
		BeginMelee(Target, Now);
	}
}

void ALDSEnemy::UpdateLocomotionAnim(float Now, float Dist)
{
	const float Speed = GetVelocity().Size2D();
	if (Speed > 20.f)
	{
		const bool bWalk = WalkClip && WalkClipSpeed > 0.f && Speed < 0.5f * (WalkClipSpeed + RunClipSpeed);
		if (bWalk)
		{
			PlayLoop(EAnimState::Walk, WalkClip, FMath::Clamp(Speed / WalkClipSpeed, 0.4f, 1.6f));
		}
		else
		{
			PlayLoop(EAnimState::Run, RunClip, FMath::Clamp(Speed / RunClipSpeed, 0.4f, 1.6f));
		}
	}
	else
	{
		PlayLoop(EAnimState::Idle, IdleClip);
	}
}

void ALDSEnemy::ApplyTestPose(int32 Pose)
{
	switch (Pose)
	{
	case 3:
		if (UAnimSequenceBase* A = AttackClips.Num() ? AttackClips[0].Get() : nullptr) { PlayLoop(EAnimState::Attack, A); }
		break;
	case 4: PlayLoop(EAnimState::Run, RunClip ? RunClip.Get() : IdleClip.Get()); break;
	case 5: PlayLoop(EAnimState::Walk, WalkClip ? WalkClip.Get() : IdleClip.Get()); break;
	default: PlayLoop(EAnimState::Idle, IdleClip); break;
	}
}

void ALDSEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bDead)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();

	// Up out of the earth, for those with no rise clip.
	if (bSinkWhenRising && Now - BornAt < RiseSeconds)
	{
		const float U = FMath::Clamp((Now - BornAt) / RiseSeconds, 0.f, 1.f);
		const float E = U * U * (3.f - 2.f * U);
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, BodyBaseZ - (1.f - E) * BodyHalfHeight() * 1.9f));
	}
	else if (bSinkWhenRising && !GetMesh()->GetRelativeLocation().Equals(FVector(0.f, 0.f, BodyBaseZ), 0.1f))
	{
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, BodyBaseZ));
	}

	if (const int32 Pose = CVarPose.GetValueOnGameThread())
	{
		ApplyTestPose(Pose);
		return;
	}

	UpdateTelegraph(Now);

	// A swing's wind-up runs out.
	if (PendingMeleeAt > 0.f && Now >= PendingMeleeAt)
	{
		PendingMeleeAt = 0.f;
		APawn* Victim = PendingTarget.Get();
		const bool bNear = Victim && IsAlivePlayer(Victim) && FVector::Dist2D(Victim->GetActorLocation(), GetActorLocation()) <= MeleeRange * 1.3f;
		if (HasAuthority())
		{
			OnMeleeLanded(Victim, bNear);
		}
	}

	float Dist = 0.f;
	APawn* Target = FindTarget(Dist);
	const bool bBusy = IsBusy(Now);
	const bool bRising = IsRising(Now);

	if (!HasAuthority())
	{
		// A client only animates what the server decided: one-shots arrive by RPC, the loops follow the replicated velocity.
		UpdateApproachCues(Now, Dist, bRising);
		if (AnimState == EAnimState::Rise && !bBusy)
		{
			AnimState = EAnimState::None;
		}
		if (!bBusy && AnimState != EAnimState::Rise && !bRising)
		{
			UpdateLocomotionAnim(Now, Dist);
		}
		return;
	}

	if (!Target)
	{
		if (!bBusy)
		{
			PlayLoop(EAnimState::Idle, IdleClip);
		}
		return;
	}

	// Face the target.
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FRotator Want(0.f, ToTarget.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, FacingSpeed()));

	if (!bAlerted && !bRising)
	{
		bAlerted = true;
		PlaySfx(ELDSEnemyEvent::Alert);
	}
	UpdateApproachCues(Now, Dist, bRising);
	if (HasAuthority() && Now >= NextStuckCheck)
	{
		NextStuckCheck = Now + 0.5f;
		if (bTriedMove && FVector::Dist2D(GetActorLocation(), StuckFrom) < 30.f)
		{
			StuckTime += 0.5f;
			if (StuckTime >= 3.f)
			{
				SidestepUntil = Now + 1.5f;
				SidestepSign = FMath::RandBool() ? 1.f : -1.f;
				StuckTime = 0.f;
			}
		}
		else
		{
			StuckTime = 0.f;
		}
		bTriedMove = false;
		StuckFrom = GetActorLocation();
	}
	CurrentGoalDist = Dist;
	if (HasAuthority() && !bRising)
	{
		if (!TickGate(Target, Now))
		{
			Think(Target, Dist, Now, DeltaSeconds);
		}
		// No progress toward the goal for 8 s (pinned against a wall or the wire where it is still "moving").
		if (bTriedMove)
		{
			if (CurrentGoalDist < BestGoalDist - 80.f)
			{
				BestGoalDist = CurrentGoalDist;
				NoProgressTime = 0.f;
				bLoggedNoProgress = false;
			}
			else
			{
				NoProgressTime += DeltaSeconds;
				if (NoProgressTime >= 8.f)
				{
					SidestepUntil = Now + 2.f;
					SidestepSign = FMath::RandBool() ? 1.f : -1.f;
					NoProgressTime = 4.f;   // try again soon if the sidestep didn't help
					if (!bLoggedNoProgress)
					{
						bLoggedNoProgress = true;
						UE_LOG(LogTemp, Warning, TEXT("[enemy] %s no progress for 8 s at %s (goal %.0f cm, gate %d)"), *GetName(), *GetActorLocation().ToString(), CurrentGoalDist, (int32)Gate);
					}
				}
			}
		}
	}

	if (AnimState == EAnimState::Rise && !bBusy)
	{
		AnimState = EAnimState::None;
	}
	if (!bBusy && AnimState != EAnimState::Rise && !bRising)
	{
		UpdateLocomotionAnim(Now, Dist);
	}
}

void ALDSEnemy::UpdateTelegraph(float Now)
{
	if (!TelegraphLight || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Strength = CVarTelegraph.GetValueOnGameThread();
	const bool bOn = Strength > 0.f && TelegraphTo > TelegraphFrom && Now < TelegraphTo + 0.06f && PendingMeleeAt > 0.f;
	if (!bOn)
	{
		if (TelegraphLight->IsVisible())
		{
			TelegraphLight->SetIntensity(0.f);
			TelegraphLight->SetVisibility(false);
		}
		return;
	}
	// Ramps up (squared, so the last third is the loud part) and peaks at the moment of the blow.
	const float U = FMath::Clamp((Now - TelegraphFrom) / (TelegraphTo - TelegraphFrom), 0.f, 1.f);
	TelegraphLight->SetVisibility(true);
	TelegraphLight->SetIntensity(Strength * (25.f + 700.f * U * U));
}

void ALDSEnemy::UpdateApproachCues(float Now, float Dist, bool bRising)
{
	const float Volume = CVarApproachCues.GetValueOnGameThread();
	if (Volume <= 0.f || bRising || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const bool bHeavy = EnemyType == ELDSEnemyType::Brute || EnemyType == ELDSEnemyType::Ruffian;
	const float Speed = GetVelocity().Size2D();
	// The big ones are heard coming: a footfall about every 2.4 m, felt from further off than a person's.
	if (bHeavy && Speed > 60.f && Dist < 2200.f && Now >= NextHeavyStep)
	{
		NextHeavyStep = Now + 240.f / Speed;
		const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, BodyHalfHeight());
		ULDSSound::PlayNamedAtLocation(this, FName(*FString::Printf(TEXT("step_dirt_%d"), FMath::RandRange(1, 3))), Feet, ELDSAttenuation::Footstep,
			1.3f * Volume * FMath::Clamp(1.4f - Dist / 2200.f, 0.2f, 1.f), 0.55f);   // the same dirt step, heavier
	}
	// A growl every few seconds once within 18 m, the browser's growl(): louder the nearer (1.2 - dist/20 m, 0.2 to 1).
	if (Dist < 1800.f && !IsBusy(Now) && Now >= NextApproachCue)
	{
		NextApproachCue = Now + FMath::FRandRange(3.2f, 6.f);
		if (EnemyType != ELDSEnemyType::Bee)   // the bee has its buzz
		{
			PlaySfx(EnemyType == ELDSEnemyType::Hound ? ELDSEnemyEvent::Attack : ELDSEnemyEvent::Howl,
				0.6f * Volume * FMath::Clamp(1.2f - Dist / 2000.f, 0.2f, 1.f));
		}
	}
}

void ALDSEnemy::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	if (bDead || Data.NewValue >= Data.OldValue || Data.NewValue <= 0.f)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHurtSound > 0.5f)
	{
		LastHurtSound = Now;
		PlaySfx(ELDSEnemyEvent::Hurt);
	}
	// A flinch, but not over a swing already under way, and not every pellet of a shotgun.
	if (HitClip && AnimState != EAnimState::OneShot && AnimState != EAnimState::Rise)
	{
		PlayOnce(HitClip, 1.3f);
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
	DeathVariant = FMath::RandBool() ? 0 : 1;
	AnimState = EAnimState::Dead;
	UE_LOG(LogTemp, Log, TEXT("[LDSEnemy] %s (%s) died"), *GetName(), LDSEnemies::TypeName(EnemyType));
	PendingMeleeAt = 0.f;
	PlaySfx(ELDSEnemyEvent::Death);

	if (const APawn* KillerPawn = Cast<APawn>(Killer))
	{
		if (ALDSPlayerState* PS = KillerPawn->GetPlayerState<ALDSPlayerState>())
		{
			PS->AddPoints(KillBounty);
		}
	}

	ApplyDeathVisuals();
	OnDied();
	SetLifeSpan(8.f);
	OnEnemyDied.Broadcast(this);
	OnEnemyKilled.Broadcast(this, Killer);
}

void ALDSEnemy::ApplyDeathVisuals()
{
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, BodyBaseZ));
	UAnimSequenceBase* Death = DeathVariant == 0 ? DeathAClip.Get() : DeathBClip.Get();
	if (!Death)
	{
		Death = DeathAClip ? DeathAClip.Get() : DeathBClip.Get();
	}
	if (Death)
	{
		GetMesh()->PlayAnimation(Death, false);
		GetMesh()->SetPlayRate(1.f);
	}
}

void ALDSEnemy::OnRep_Dead()
{
	if (!bDead || HasAuthority())
	{
		return;
	}
	// A client learns of the death from the replicated flag: the same fall and the same cry as the server's.
	AnimState = EAnimState::Dead;
	PendingMeleeAt = 0.f;
	PlaySfx(ELDSEnemyEvent::Death);
	ApplyDeathVisuals();
	OnDied();
	OnEnemyDied.Broadcast(this);
}

bool ULDSNavRebuild::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_Client;
}

void ULDSNavRebuild::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ULDSNavRebuild::OnLevelAdded);
}

void ULDSNavRebuild::Deinitialize()
{
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Timer);
	}
	Super::Deinitialize();
}

void ULDSNavRebuild::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bWatching = true;
	Schedule(1.5f);
}

void ULDSNavRebuild::OnLevelAdded(ULevel* Level, UWorld* InWorld)
{
	if (bWatching && InWorld == GetWorld())
	{
		Schedule(1.5f);   // several levels arrive together: one rebuild after the last
	}
}

void ULDSNavRebuild::Schedule(float Delay)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(Timer, this, &ULDSNavRebuild::Rebuild, Delay, false);
	}
}

void ULDSNavRebuild::Rebuild()
{
	UWorld* World = GetWorld();
	UNavigationSystemV1* Nav = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!Nav)
	{
		return;
	}
	LastBuildStart = FPlatformTime::Seconds();
	Nav->Build();
	UE_LOG(LogTemp, Display, TEXT("[nav] rebuild requested at %.1f s (Build() returned in %.0f ms)"), World->GetTimeSeconds(), (FPlatformTime::Seconds() - LastBuildStart) * 1000.0);
}
