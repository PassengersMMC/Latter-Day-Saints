#include "Enemies/LDSCraftsman.h"

#include "Abilities/LDSGameplayTags.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Enemies/LDSGroundCrack.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* CraftsmanDir = TEXT("/Game/Imported/BrowserGame/Characters/craftsman/craftsman/SkeletalMeshes/");
	constexpr float BruteScale = 2.f;   // 1.414 on the group and again on the model
}

ALDSCraftsman::ALDSCraftsman()
{
	EnemyType = ELDSEnemyType::Brute;
	KillBounty = 130;
	BaseHealth = 220.f;
	BaseSpeed = 195.f;
	MeleeDamage = 16.f;
	MeleeCooldown = 1.6f;
	MeleeRange = 300.f;
	MeleeWindup = 0.45f;     // a clear wind-up for the big swing
	// The clips' ground speed is for a man; he is drawn twice as big.
	RunClipSpeed = 250.f * BruteScale;
	WalkClipSpeed = 90.f * BruteScale;

	// r 0.9 m, h 3.6 m.
	ConfigureBody(TEXT("/Game/Imported/BrowserGame/Characters/craftsman/craftsman/SkeletalMeshes/craftsman.craftsman"), 90.f, 180.f, BruteScale);
	GetCharacterMovement()->MaxStepHeight = 80.f;

	AnimRise = AnimAsset(CraftsmanDir, TEXT("craftsmanrise"));
	AnimIdle = AnimAsset(CraftsmanDir, TEXT("craftsmanidle"));
	AnimRun = AnimAsset(CraftsmanDir, TEXT("craftsmanrun"));
	AnimWalk = AnimAsset(CraftsmanDir, TEXT("craftsmanwalk"));
	AnimAttacks.Add(AnimAsset(CraftsmanDir, TEXT("craftsmanswing")));
	AnimAttacks.Add(AnimAsset(CraftsmanDir, TEXT("craftsmanswing_b")));
	AnimLash = AnimAsset(CraftsmanDir, TEXT("craftsmanlash"));
	AnimHit = AnimAsset(CraftsmanDir, TEXT("craftsmanhit"));
	AnimDeathA = AnimAsset(CraftsmanDir, TEXT("craftsmandeath"));
	AnimDeathB = AnimAsset(CraftsmanDir, TEXT("craftsmandeath_b"));

	// The two tape-measure braces: yellow ribbons from his hips.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* Tape = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Tape%d"), i));
		Tape->SetupAttachment(RootComponent);
		Tape->SetUsingAbsoluteLocation(true);
		Tape->SetUsingAbsoluteRotation(true);
		Tape->SetUsingAbsoluteScale(true);
		Tape->SetCollisionProfileName(TEXT("NoCollision"));
		Tape->SetCastShadow(false);
		Tape->SetVisibility(false);
		if (Cube.Succeeded())
		{
			Tape->SetStaticMesh(Cube.Object);
		}
		Tapes.Add(Tape);
	}
}

void ALDSCraftsman::BeginPlay()
{
	Super::BeginPlay();
	Lash = AnimLash.LoadSynchronous();
	LashNext = BornAt + 4.f + FMath::FRand() * 3.f;
	for (UStaticMeshComponent* Tape : Tapes)
	{
		if (UMaterialInstanceDynamic* M = Tape->CreateAndSetMaterialInstanceDynamic(0))
		{
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.4f, 0.02f));
		}
	}
}

FVector ALDSCraftsman::Eye() const
{
	return GetActorLocation() + FVector(0.f, 0.f, BodyHalfHeight() * 0.45f);   // his chest: feet + 1.3 x 2 m
}

bool ALDSCraftsman::LineClear(const FVector& From, const FVector& To) const
{
	// The ground and the trunks, as in the browser's losClear; other monsters and people don't block.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSLashLine), false, this);
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	return !GetWorld()->LineTraceTestByObjectType(From, To, Objects, Params);
}

float ALDSCraftsman::FreeRun(const FVector& From, const FVector& Dir, float Want) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSLashProbe), false, this);
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	FHitResult Hit;
	const FVector Start = From + FVector(0.f, 0.f, 40.f);
	if (GetWorld()->SweepSingleByObjectType(Hit, Start, Start + Dir * (Want + 60.f), FQuat::Identity, Objects, FCollisionShape::MakeSphere(30.f), Params))
	{
		return Hit.Distance;
	}
	return Want + 60.f;
}

bool ALDSCraftsman::TryLash(APawn* Target, float Dist, float Now)
{
	ACharacter* Victim = Cast<ACharacter>(Target);
	if (!Victim || !Lash || Now < LashNext || Now < LashRollAt || Dist < LashMin || Dist > LashMax
		|| Now - BornAt < 2.5f || Now < NextAttack)
	{
		return false;
	}
	LashRollAt = Now + 0.5f;
	if (FMath::FRand() < 0.15f)
	{
		return false;
	}
	for (TActorIterator<ALDSCraftsman> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->LashPhase != ELashPhase::None && It->LashVictim == Victim)
		{
			return false;   // someone has them already
		}
	}
	if (!LineClear(Eye(), Victim->GetActorLocation()))
	{
		return false;
	}
	LashNext = Now + LashCooldown * FMath::FRandRange(0.85f, 1.15f);
	NextAttack = FMath::Max(NextAttack, Now + LashDuration);
	LashPhase = ELashPhase::Windup;
	LashVictim = Victim;
	LashStartAt = Now;
	LashAim = Victim->GetActorLocation();
	PlaySfxNet(ELDSEnemyEvent::Attack);
	PlayOnce(Lash);
	BusyUntil = FMath::Max(BusyUntil, Now + LashDuration);
	UE_LOG(LogTemp, Log, TEXT("Craftsman %s lashes at %.1f m"), *GetName(), Dist / 100.f);
	return true;
}

void ALDSCraftsman::Think(APawn* Target, float Dist, float Now, float DeltaSeconds)
{
	if (LashPhase != ELashPhase::None)
	{
		return;   // he stands his ground while his braces are out
	}
	if (TryLash(Target, Dist, Now))
	{
		return;
	}
	// The braces are his main weapon: in their range, with them nearly ready and a clear line, he waits rather than closing in.
	if (Dist >= LashMin && Dist <= LashMax - 50.f && Now > LashNext - 1.5f && Now - BornAt > 2.5f)
	{
		if (Now > LossAt)
		{
			LossAt = Now + 0.3f;
			bLosOk = LineClear(Eye(), Target->GetActorLocation());
		}
		if (bLosOk)
		{
			return;
		}
	}
	Super::Think(Target, Dist, Now, DeltaSeconds);
}

void ALDSCraftsman::OnMeleeLanded(APawn* Target, bool bStillInRange)
{
	Super::OnMeleeLanded(Target, bStillInRange);
	// His fist cracks the ground 1.2 m ahead.
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, BodyHalfHeight());
	ALDSGroundCrack::Spawn(GetWorld(), Foot + Fwd * 240.f + FVector(0.f, 0.f, 4.f), 190.f, FLinearColor(1.f, 0.48f, 0.16f));
}

void ALDSCraftsman::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	if (LashPhase != ELashPhase::None)
	{
		UpdateLash(Now, DeltaSeconds);
	}
	if (FlyVictim.IsValid())
	{
		UpdateFlight(Now);
	}
}

void ALDSCraftsman::SetTapes(float Alpha, const FVector& End)
{
	const bool bShow = Alpha > 0.01f;
	const FVector Right = GetActorRightVector();
	const FVector Hip = GetActorLocation() - FVector(0.f, 0.f, BodyHalfHeight() * 0.15f);
	for (int32 i = 0; i < Tapes.Num(); ++i)
	{
		UStaticMeshComponent* Tape = Tapes[i];
		Tape->SetVisibility(bShow);
		if (!bShow)
		{
			continue;
		}
		const float Side = i == 0 ? -1.f : 1.f;
		const FVector Start = Hip + Right * (45.f * Side);
		const FVector Tip = FMath::Lerp(Start, End + FVector(0.f, 0.f, 8.f * Side) + Right * (10.f * Side), Alpha);
		const FVector Mid = (Start + Tip) * 0.5f;
		const float Len = FMath::Max((Tip - Start).Size(), 1.f);
		Tape->SetWorldLocationAndRotation(Mid, (Tip - Start).Rotation());
		Tape->SetWorldScale3D(FVector(Len / 100.f, 0.09f, 0.012f));
	}
}

void ALDSCraftsman::UpdateLash(float Now, float DeltaSeconds)
{
	const float Q = Now - LashStartAt;
	ACharacter* Victim = LashVictim.Get();
	const bool bVictimOk = Victim && IsAlivePlayer(Victim);
	const FVector Chest = bVictimOk ? Victim->GetActorLocation() : LashAim;
	if (bVictimOk && LashPhase == ELashPhase::Windup)
	{
		LashAim = Chest;
	}

	if (LashPhase == ELashPhase::Windup)
	{
		if (Q < LashCatch)
		{
			SetTapes(FMath::Clamp((Q - LashOut) / (LashCatch - LashOut), 0.f, 1.f), LashAim);
			return;
		}
		// The moment of the catch: still in reach, with a clear line.
		const bool bCaught = bVictimOk && !IsDead() && FVector::Dist2D(Victim->GetActorLocation(), GetActorLocation()) <= LashReach
			&& LineClear(Eye(), Victim->GetActorLocation());
		if (bCaught)
		{
			BeginHold(Victim);
		}
		else
		{
			LashPhase = ELashPhase::Retract;
			RetractFrom = LashCatch;
		}
	}

	if (LashPhase == ELashPhase::Held)
	{
		if (!bVictimOk || IsDead())
		{
			ReleaseHold(true);
		}
		else if (Q >= LashFlingAt)
		{
			Fling(Victim, Now);
		}
		else
		{
			// Hauled a metre or so toward him, lifted off your feet, turned to face him.
			const float K = FMath::Clamp((Q - LashCatch) / (LashFlingAt - LashCatch), 0.f, 1.f);
			const float E = K * K * (3.f - 2.f * K);
			const float Pull = HeldPullDist * E;
			const FVector Jitter(FMath::Sin(Now * 41.f) * 1.2f, FMath::Cos(Now * 37.f) * 1.2f, 0.f);
			const FVector Want = HeldFrom + HeldPull * Pull + Jitter
				+ FVector(0.f, 0.f, LashHold * FMath::Sin(FMath::Min(1.f, K * 1.3f) * UE_HALF_PI));
			UCharacterMovementComponent* Move = Victim->GetCharacterMovement();
			Move->Velocity = FVector::ZeroVector;
			Victim->SetActorLocation(Want, true, nullptr, ETeleportType::None);
			if (APlayerController* PC = Cast<APlayerController>(Victim->GetController()))
			{
				const FRotator Face = (GetActorLocation() - Victim->GetActorLocation()).Rotation();
				FRotator Cur = PC->GetControlRotation();
				Cur.Yaw = FMath::RInterpTo(FRotator(0.f, Cur.Yaw, 0.f), FRotator(0.f, Face.Yaw, 0.f), DeltaSeconds, 7.f).Yaw;
				Cur.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(Cur.Pitch), -7.f, DeltaSeconds, 4.f);
				PC->SetControlRotation(Cur);
			}
			SetTapes(1.f, Victim->GetActorLocation());
			return;
		}
	}

	// The braces are reeled home, then he is done.
	if (Q >= LashHome)
	{
		SetTapes(0.f, LashAim);
		if (Q >= LashDuration)
		{
			LashPhase = ELashPhase::None;
			LashVictim.Reset();
		}
		return;
	}
	SetTapes(1.f - FMath::Clamp((Q - RetractFrom) / FMath::Max(LashHome - RetractFrom, 0.05f), 0.f, 1.f), bVictimOk ? Chest : LashAim);
}

void ALDSCraftsman::BeginHold(ACharacter* Victim)
{
	LashPhase = ELashPhase::Held;
	ULDSSound::PlayNamedAtLocation(this, TEXT("craftsman_wrap"), Victim->GetActorLocation(), ELDSAttenuation::Enemy);
	HeldFrom = Victim->GetActorLocation();
	const FVector To = GetActorLocation() - HeldFrom;
	HeldPull = To.GetSafeNormal2D();
	HeldPullDist = FMath::Min(120.f, FMath::Max(0.f, To.Size2D() - LashNear));
	UCharacterMovementComponent* Move = Victim->GetCharacterMovement();
	Move->StopMovementImmediately();
	Move->SetMovementMode(MOVE_Flying);
	if (APlayerController* PC = Cast<APlayerController>(Victim->GetController()))
	{
		PC->SetIgnoreMoveInput(true);
		bHoldingInput = true;
	}
}

void ALDSCraftsman::ReleaseHold(bool bSoft)
{
	ACharacter* Victim = LashVictim.Get();
	if (Victim)
	{
		if (UCharacterMovementComponent* Move = Victim->GetCharacterMovement())
		{
			Move->SetMovementMode(MOVE_Falling);
		}
		if (bHoldingInput)
		{
			if (APlayerController* PC = Cast<APlayerController>(Victim->GetController()))
			{
				PC->SetIgnoreMoveInput(false);
			}
		}
	}
	bHoldingInput = false;
	LashPhase = ELashPhase::Retract;
	RetractFrom = GetWorld()->GetTimeSeconds() - LashStartAt;
	if (bSoft)
	{
		FlyVictim.Reset();
	}
}

void ALDSCraftsman::Fling(ACharacter* Victim, float Now)
{
	UCharacterMovementComponent* Move = Victim->GetCharacterMovement();
	const float G = FMath::Max(100.f, FMath::Abs(Move->GetGravityZ()));
	const FVector Away = (Victim->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float Want = FMath::FRandRange(FlingMin, FlingMax);

	// Off to his right and back, or the nearest way that is clear.
	static const float Angles[] = { 50.f, 32.f, 68.f, 14.f, 84.f, -20.f, -45.f, -70.f };
	FVector BestDir = Away;
	float BestFree = -1.f;
	for (const float A : Angles)
	{
		const FVector Dir = Away.RotateAngleAxis(A, FVector::UpVector);
		const float Free = FreeRun(Victim->GetActorLocation(), Dir, Want);
		if (BestFree < 0.f || Free > BestFree + 50.f)
		{
			BestFree = Free;
			BestDir = Dir;
		}
		if (Free >= Want)
		{
			break;
		}
	}
	const float D = FMath::Max(0.f, FMath::Min(Want, BestFree - 60.f));
	const float H = D < 250.f ? FMath::Min(FlingHeight, 60.f + D * 0.25f) : FlingHeight;
	const float Vy = FMath::Sqrt(2.f * G * H);
	const float T = 2.f * Vy / G;
	const float Vh = D / T;

	Move->SetMovementMode(MOVE_Falling);
	Victim->LaunchCharacter(BestDir * Vh + FVector(0.f, 0.f, Vy), true, true);
	FlyVictim = Victim;
	FlyStart = Now;
	FlyMaxFall = 0.f;
	FlyHoriz = Vh;
	bFlySoft = false;
	LashPhase = ELashPhase::Retract;
	RetractFrom = LashFlingAt;   // the braces reel home; the input stays ignored until they land
	UE_LOG(LogTemp, Log, TEXT("Craftsman %s flings %s %.1f m (free %.1f m)"), *GetName(), *Victim->GetName(), D / 100.f, BestFree / 100.f);
}

void ALDSCraftsman::UpdateFlight(float Now)
{
	ACharacter* Victim = FlyVictim.Get();
	if (!Victim || !IsAlivePlayer(Victim))
	{
		EndFlight(false, Now);
		return;
	}
	UCharacterMovementComponent* Move = Victim->GetCharacterMovement();
	FlyMaxFall = FMath::Max(FlyMaxFall, -Move->Velocity.Z);
	FlyHoriz = FMath::Max(FlyHoriz, Move->Velocity.Size2D());
	if ((Now - FlyStart > 0.2f && Move->IsMovingOnGround()) || Now - FlyStart > 4.f)
	{
		EndFlight(Move->IsMovingOnGround(), Now);
	}
}

void ALDSCraftsman::EndFlight(bool bLanded, float Now)
{
	ACharacter* Victim = FlyVictim.Get();
	FlyVictim.Reset();
	if (!Victim)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(Victim->GetController()))
	{
		PC->SetIgnoreMoveInput(false);
	}
	bHoldingInput = false;
	if (bLanded && !bFlySoft && IsAlivePlayer(Victim))
	{
		// You land hard: twelve to twenty-five by the speed you hit the ground.
		const float V = FVector2D(FlyMaxFall / 100.f, FlyHoriz * 0.5f / 100.f).Size();
		const float Dmg = FMath::RoundToFloat(FMath::Clamp(12.f + (V - 6.f) * 2.2f, 12.f, 25.f));
		UE_LOG(LogTemp, Log, TEXT("Craftsman: %s lands at %.1f m/s for %.0f"), *Victim->GetName(), V, Dmg);
		Hurt(Victim, Dmg, LDSTags::Damage_Fall, LDSTags::HitZone_Chest);
		Victim->GetCharacterMovement()->Velocity *= 0.3f;
	}
}

void ALDSCraftsman::OnDied()
{
	// He dies with you in his braces or in the air: you only drop.
	bFlySoft = true;
	if (LashPhase == ELashPhase::Held)
	{
		ReleaseHold(false);
	}
	LashPhase = ELashPhase::None;
	SetTapes(0.f, GetActorLocation());
}
