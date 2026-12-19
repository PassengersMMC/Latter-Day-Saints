#include "Enemies/LDSWisp.h"

#include "Abilities/LDSAttributeSet.h"
#include "Audio/LDSSound.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Enemies/LDSWispBolt.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Enemies/LDSEnemyTypes.h"
#include "Game/LDSWaveDirector.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* LitPath = TEXT("/Game/Enemies/Flyers/M_FlyerLit.M_FlyerLit");
	const TCHAR* GlowPath = TEXT("/Game/Enemies/Flyers/M_FlyerGlow.M_FlyerGlow");
	constexpr float HalfHeight = 110.f;     // 2.2 m of wraith
	const FLinearColor Soul(0.30f, 1.f, 0.78f);   // 0x4dffc8

	UMaterialInstanceDynamic* MakeMat(UObject* Outer, const TCHAR* Path)
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		return Base ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
	}
}

ALDSWisp::ALDSWisp()
{
	EnemyType = ELDSEnemyType::Wisp;
	BaseHealth = 44.f;
	BaseSpeed = 190.f;
	KillBounty = 80;
	MeleeDamage = 14.f;
	MeleeCooldown = 2.6f;
	MeleeRange = 1600.f;      // the browser's reach 16 m: how far it will throw from
	MeleeWindup = 0.45f;      // the cast, then the bolt
	bSinkWhenRising = false;

	GetCapsuleComponent()->InitCapsuleSize(42.f, HalfHeight);
	// Shots trace Visibility and take the capsule: there is no skeleton to hit.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DefaultLandMovementMode = MOVE_Flying;
	Move->GravityScale = 0.f;
	Move->MaxFlySpeed = BaseSpeed;
	Move->BrakingDecelerationFlying = 500.f;
	Move->MaxAcceleration = 600.f;

	BuildLook();
}

void ALDSWisp::BuildLook()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));

	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);

	auto Part = [this](const TCHAR* Name, UStaticMesh* InMesh, USceneComponent* Parent, FVector L, FRotator R, FVector S,
		TArray<TObjectPtr<UStaticMeshComponent>>& InRole) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(InMesh);
		C->SetRelativeLocationAndRotation(L, R);
		C->SetRelativeScale3D(S);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);
		InRole.Add(C);
		return C;
	};
	UStaticMesh* S = Sphere.Object;
	UStaticMesh* K = Cone.Object;

	// The shroud: a cone widening to the hem, a heavy chest, and the hood with its peak swept back.
	Part(TEXT("Robe"), K, Visual, FVector(0, 0, -10), FRotator::ZeroRotator, FVector(0.64f, 0.64f, 1.7f), Shroud);
	Part(TEXT("Chest"), S, Visual, FVector(0, 0, 32), FRotator::ZeroRotator, FVector(0.5f, 0.56f, 0.55f), Shroud);
	Part(TEXT("Hood"), S, Visual, FVector(2, 0, 68), FRotator::ZeroRotator, FVector(0.5f, 0.52f, 0.56f), Shroud);
	Part(TEXT("Peak"), K, Visual, FVector(-9, 0, 98), FRotator(25.f, 0, 0), FVector(0.2f, 0.2f, 0.38f), Shroud);
	// Under the cowl: black, with a pale skull and two cold eyes.
	Part(TEXT("Void"), S, Visual, FVector(12, 0, 66), FRotator::ZeroRotator, FVector(0.3f, 0.34f, 0.38f), Dark);
	Part(TEXT("Skull"), S, Visual, FVector(18, 0, 63), FRotator::ZeroRotator, FVector(0.2f, 0.19f, 0.24f), Bone);
	Part(TEXT("EyeL"), S, Visual, FVector(26, -6.5f, 68), FRotator::ZeroRotator, FVector(0.065f), Eyes);
	Part(TEXT("EyeR"), S, Visual, FVector(26, 6.5f, 68), FRotator::ZeroRotator, FVector(0.065f), Eyes);
	// Ragged tatters hanging from the hem.
	for (int32 i = 0; i < 7; ++i)
	{
		const float A = i * UE_TWO_PI / 7.f;
		Part(*FString::Printf(TEXT("Tatter%d"), i), K, Visual, FVector(FMath::Cos(A) * 27.f, FMath::Sin(A) * 27.f, -102.f),
			FRotator(180.f, 0, 0), FVector(0.17f, 0.17f, 0.45f + 0.12f * (i % 3)), Tatters);
	}
	// The reaching arms, each on a pivot at the shoulder; the bone hand at the end.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sd = Side ? 1.f : -1.f;
		ArmPivot[Side] = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("ArmPivot%d"), Side));
		ArmPivot[Side]->SetupAttachment(Visual);
		ArmPivot[Side]->SetRelativeLocation(FVector(4, Sd * 24.f, 36.f));
		Part(*FString::Printf(TEXT("Sleeve%d"), Side), K, ArmPivot[Side], FVector(20, 0, 0), FRotator(-90.f, 0, 0), FVector(0.14f, 0.14f, 0.5f), Shroud);
		Part(*FString::Printf(TEXT("Hand%d"), Side), S, ArmPivot[Side], FVector(50, 0, -2), FRotator::ZeroRotator, FVector(0.1f, 0.07f, 0.07f), Bone);
	}
	// The cold fire below, an aura round the whole figure, and the motes that circle it.
	Part(TEXT("Flame"), K, Visual, FVector(0, 0, -108), FRotator(180.f, 0, 0), FVector(0.3f, 0.3f, 0.9f), Flame);
	Part(TEXT("Aura"), S, Visual, FVector(0, 0, 0), FRotator::ZeroRotator, FVector(1.15f, 1.15f, 2.5f), Aura);
	for (int32 i = 0; i < 8; ++i)
	{
		Part(*FString::Printf(TEXT("Mote%d"), i), S, Visual, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.07f + 0.02f * (i % 3)), Motes);
	}

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("SoulLight"));
	Light->SetupAttachment(Visual);
	Light->SetRelativeLocation(FVector(10, 0, 20));
	Light->SetLightColor(Soul);
	Light->SetIntensity(4000.f);
	Light->SetAttenuationRadius(700.f);
	Light->SetCastShadows(false);
}

void ALDSWisp::BeginPlay()
{
	Super::BeginPlay();
	RiseSeconds = 1.1f;                       // it materialises rather than climbing out of the earth
	NextAttack = BornAt + 1.8f;
	Phase = FMath::FRand() * UE_TWO_PI;
	for (int32 i = 0; i < 8; ++i)
	{
		MoteDir[i] = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(0.2f, 1.f)).GetSafeNormal();
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->SetMovementMode(MOVE_Flying);
	Move->MaxFlySpeed = BaseSpeed * SpeedScale;
	// Spawned standing on the ground: lift it to its hover.
	AddActorWorldOffset(FVector(0.f, 0.f, HoverHeight), false, nullptr, ETeleportType::TeleportPhysics);

	if (GetNetMode() != NM_DedicatedServer)
	{
		MatShroud = MakeMat(this, LitPath);
		MatDark = MakeMat(this, LitPath);
		MatBone = MakeMat(this, LitPath);
		MatEye = MakeMat(this, GlowPath);
		MatFlame = MakeMat(this, GlowPath);
		MatAura = MakeMat(this, GlowPath);
		auto Lit = [](UMaterialInstanceDynamic* M, FLinearColor C, FLinearColor E, float Rough)
		{
			if (M)
			{
				M->SetVectorParameterValue(TEXT("Color"), C);
				M->SetVectorParameterValue(TEXT("Emissive"), E);
				M->SetScalarParameterValue(TEXT("Roughness"), Rough);
			}
		};
		Lit(MatShroud, FLinearColor(0.012f, 0.04f, 0.045f), FLinearColor(0.002f, 0.035f, 0.03f), 0.95f);
		Lit(MatDark, FLinearColor(0.002f, 0.004f, 0.004f), FLinearColor::Black, 0.9f);
		Lit(MatBone, FLinearColor(0.7f, 0.66f, 0.55f), FLinearColor(0.06f, 0.14f, 0.12f), 0.6f);
		auto Glow = [](UMaterialInstanceDynamic* M, FLinearColor C, float I, float F)
		{
			if (M)
			{
				M->SetVectorParameterValue(TEXT("Color"), C);
				M->SetScalarParameterValue(TEXT("Intensity"), I);
				M->SetScalarParameterValue(TEXT("FresnelAmount"), F);
			}
		};
		Glow(MatEye, FLinearColor(0.49f, 1.f, 0.88f), 20.f, 0.f);
		Glow(MatFlame, Soul, 1.6f, 0.6f);
		Glow(MatAura, FLinearColor(0.1f, 0.9f, 0.7f), 0.3f, 1.f);
		auto Assign = [](const TArray<TObjectPtr<UStaticMeshComponent>>& Arr, UMaterialInstanceDynamic* M)
		{
			if (M)
			{
				for (UStaticMeshComponent* C : Arr) { C->SetMaterial(0, M); }
			}
		};
		Assign(Shroud, MatShroud); Assign(Tatters, MatShroud); Assign(Dark, MatDark); Assign(Bone, MatBone);
		Assign(Eyes, MatEye); Assign(Flame, MatFlame); Assign(Aura, MatAura); Assign(Motes, MatEye);
	}
	for (UStaticMeshComponent* C : Motes) { C->SetVisibility(true); }
}

float ALDSWisp::GroundBelow(float Now)
{
	if (Now >= NextGroundCheck)
	{
		NextGroundCheck = Now + 0.2f;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWispGround), false, this);
		const FVector P = GetActorLocation();
		if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 120.f), P - FVector(0, 0, 6000.f), ECC_WorldStatic, Params))
		{
			GroundZ = Hit.ImpactPoint.Z;
			bHaveGround = true;
		}
	}
	return bHaveGround ? GroundZ : GetActorLocation().Z - HalfHeight - HoverHeight;
}

void ALDSWisp::Think(APawn* Target, float Dist, float Now, float DeltaSeconds)
{
	GetCharacterMovement()->MaxFlySpeed = BaseSpeed * SpeedScale;
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FVector Fwd = ToTarget.GetSafeNormal2D();
	const FVector Side(-Fwd.Y, Fwd.X, 0.f);

	// Close in beyond 13 m, back off inside 7 m, and sway across the line of sight in between.
	const float Want = Dist > KeepMax ? 1.f : Dist < KeepMin ? -0.7f : 0.f;
	const float Strafe = FMath::Sin(Now * 0.6f + Phase) * 0.6f;
	AddMovementInput(Fwd, Want);
	AddMovementInput(Side, Strafe);

	// Hold the hover over rough ground, with a slow bob.
	const float WantZ = GroundBelow(Now) + HalfHeight + HoverHeight + FMath::Sin(Now * 1.6f + Phase) * 15.f;
	AddMovementInput(FVector::UpVector, FMath::Clamp((WantZ - GetActorLocation().Z) / 60.f, -1.f, 1.f));

	if (Dist < MeleeRange && Now > NextAttack && !IsBusy(Now))
	{
		CastAt = Now;
		BeginMelee(Target, Now);
		ULDSSound::PlayNamedAtLocation(this, TEXT("flare"), GetActorLocation(), ELDSAttenuation::Enemy, 0.45f, 1.5f);
	}
}

void ALDSWisp::OnMeleeLanded(APawn* Target, bool bStillInRange)
{
	if (!Target || !IsAlivePlayer(Target) || !bStillInRange)
	{
		return;
	}
	const FVector From = GetActorLocation() + GetActorForwardVector() * 55.f + FVector(0, 0, 50.f);
	const FVector Aim = Target->GetActorLocation() + FVector(0, 0, 20.f);   // the chest
	const FVector Dir = (Aim - From).GetSafeNormal();
	const FTransform Xf(Dir.Rotation(), From);
	if (ALDSWispBolt* Bolt = GetWorld()->SpawnActorDeferred<ALDSWispBolt>(ALDSWispBolt::StaticClass(), Xf, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Bolt->FinishSpawning(Xf);
		Bolt->Launch(Dir * BoltSpeed, MeleeDamage);
		UE_LOG(LogTemp, Log, TEXT("[LDSWisp] %s throws a bolt at %s"), *GetName(), *GetNameSafe(Target));
	}
}

void ALDSWisp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer)
	{
		ApplyLook(GetWorld()->GetTimeSeconds(), DeltaSeconds);
	}
}

void ALDSWisp::ApplyLook(float Now, float DeltaSeconds)
{
	const bool bDeadNow = IsDead() || (Attributes && Attributes->IsDead());
	if (bDeadNow && DeathAt < 0.f)
	{
		DeathAt = Now;
		ULDSSound::PlayNamedAtLocation(this, TEXT("flame_end"), GetActorLocation(), ELDSAttenuation::Enemy, 0.8f, 0.8f);
	}

	const float Rise = FMath::Clamp((Now - BornAt) / RiseSeconds, 0.f, 1.f);
	const float Cast = FMath::Clamp(1.f - (Now - CastAt) / 0.7f, 0.f, 1.f);       // 1 as the bolt is thrown, 0 a moment later
	const float Wind = FMath::Clamp((Now - CastAt) / 0.45f, 0.f, 1.f) * (Now - CastAt < 0.45f ? 1.f : 0.f);

	float Fade = 1.f;
	FVector Scale(0.25f + 0.75f * Rise);
	float Lift = 0.f;
	if (DeathAt >= 0.f)
	{
		// The soul goes up out of the body: it stretches, rises and thins to nothing as the motes fly off.
		const float U = FMath::Clamp((Now - DeathAt) / 1.1f, 0.f, 1.f);
		Fade = 1.f - U;
		Scale = FVector(1.f - 0.65f * U, 1.f - 0.65f * U, 1.f + 0.9f * U);
		Lift = 140.f * U * U;
		if (U >= 1.f)
		{
			Visual->SetVisibility(false, true);
			Light->SetIntensity(0.f);
			return;
		}
	}
	Visual->SetRelativeScale3D(Scale);
	Visual->SetRelativeLocation(FVector(0, 0, Lift));
	Visual->SetRelativeRotation(FRotator(0, 0, FMath::Sin(Now * 1.3f + Phase) * 3.f));

	// Arms reach out and rise as the bolt is cast.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sd = Side ? 1.f : -1.f;
		const float Sway = FMath::Sin(Now * 1.3f + Side * 1.7f + Phase) * 7.f;
		ArmPivot[Side]->SetRelativeRotation(FRotator(Sway + (Wind * 38.f) - Cast * 14.f, Sd * (10.f - (Wind + Cast) * 18.f), 0.f));
	}
	// Tatters stream in the wind.
	for (int32 i = 0; i < Tatters.Num(); ++i)
	{
		const float A = i * UE_TWO_PI / 7.f;
		const float W = FMath::Sin(Now * 3.1f + i * 1.9f + Phase);
		Tatters[i]->SetRelativeLocation(FVector(FMath::Cos(A) * 27.f + W * 7.f, FMath::Sin(A) * 27.f + FMath::Cos(Now * 2.3f + i) * 7.f, -102.f));
		Tatters[i]->SetRelativeRotation(FRotator(180.f + W * 12.f, 0.f, FMath::Cos(Now * 2.7f + i) * 12.f));
	}
	if (Flame.Num())
	{
		Flame[0]->SetRelativeScale3D(FVector(0.3f, 0.3f, (0.8f + 0.2f * FMath::Sin(Now * 9.f + Phase)) * 1.1f));
	}
	// Motes circle the figure, or burst away when it dies.
	for (int32 i = 0; i < Motes.Num(); ++i)
	{
		FVector P;
		if (DeathAt < 0.f)
		{
			const float A = Now * (1.4f + 0.2f * i) + i * 0.8f + Phase;
			const float R = 48.f + 14.f * (i % 3);
			P = FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, -70.f + 20.f * i + 12.f * FMath::Sin(Now * 2.f + i));
		}
		else
		{
			const float T = Now - DeathAt;
			P = MoteDir[i % 8] * (80.f + 260.f * T) + FVector(0, 0, 40.f + 120.f * T * T);
		}
		Motes[i]->SetRelativeLocation(P);
		Motes[i]->SetRelativeScale3D(FVector((0.07f + 0.02f * (i % 3)) * (0.4f + 0.6f * Fade)));
	}

	const float Flicker = 1.f + 0.1f * FMath::Sin(Now * 13.f + Phase) + 0.05f * FMath::Sin(Now * 31.f);
	const float Boost = 1.f + 1.5f * Cast;
	if (MatAura)
	{
		MatAura->SetScalarParameterValue(TEXT("Intensity"), 0.3f * Fade * Rise * Flicker * (1.f + 0.6f * Cast + (DeathAt >= 0.f ? 1.5f * (1.f - Fade) : 0.f)));
	}
	if (MatFlame) { MatFlame->SetScalarParameterValue(TEXT("Intensity"), 1.6f * Fade * Rise * Flicker); }
	if (MatEye) { MatEye->SetScalarParameterValue(TEXT("Intensity"), 20.f * Fade * Boost); }
	Light->SetIntensity(4000.f * Fade * Rise * Flicker * Boost);
}

namespace
{
	/**
	 * LDSFly <wisp|bee> [count=3] [metres=12]   spawn flyers in a fan in front of the first player
	 * LDSFly clear                              remove every wisp and bee
	 */
	void LDSFlyCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSFly <wisp|bee> [count] [metres] | LDSFly clear"));
			return;
		}
		if (Args[0].Equals(TEXT("clear"), ESearchCase::IgnoreCase))
		{
			for (TActorIterator<ALDSEnemy> It(World); It; ++It)
			{
				if (It->GetEnemyType() == ELDSEnemyType::Wisp || It->GetEnemyType() == ELDSEnemyType::Bee) { It->Destroy(); }
			}
			return;
		}
		const ELDSEnemyType Type = Args[0].Equals(TEXT("bee"), ESearchCase::IgnoreCase) ? ELDSEnemyType::Bee : ELDSEnemyType::Wisp;
		const int32 Count = Args.IsValidIndex(1) ? FMath::Clamp(FCString::Atoi(*Args[1]), 1, 40) : 3;
		const float Metres = Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 12.f;
		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			return;
		}
		int32 Wave = 0;
		for (TActorIterator<ALDSWaveDirector> It(World); It; ++It) { Wave = It->GetWave(); }
		const FRotator Facing(0.f, PC->GetControlRotation().Yaw, 0.f);
		const FVector Fwd = Facing.Vector();
		const FVector Right = FRotationMatrix(Facing).GetUnitAxis(EAxis::Y);
		int32 Made = 0;
		for (int32 i = 0; i < Count; ++i)
		{
			const float Fan = Count > 1 ? (i - (Count - 1) * 0.5f) : 0.f;
			const FVector At = Pawn->GetActorLocation() + Fwd * Metres * 100.f + Right * Fan * 260.f;
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSFlySpawn), false, Pawn);
			const FVector Ground = World->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 800.f), At - FVector(0.f, 0.f, 4000.f), ECC_WorldStatic, Params)
				? Hit.ImpactPoint : At - FVector(0.f, 0.f, 90.f);
			if (LDSEnemies::Spawn(World, Type, Ground, (Pawn->GetActorLocation() - Ground).Rotation().Yaw, Wave)) { ++Made; }
		}
		UE_LOG(LogTemp, Log, TEXT("LDSFly: %d x %s at %.0f m"), Made, LDSEnemies::TypeName(Type), Metres);
	}

	FAutoConsoleCommandWithWorldAndArgs GLDSFlyCommand(
		TEXT("LDSFly"),
		TEXT("LDSFly <wisp|bee> [count] [metres] spawns flyers in front of the player; LDSFly clear removes them"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LDSFlyCommand));
}
