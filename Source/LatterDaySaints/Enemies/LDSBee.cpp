#include "Enemies/LDSBee.h"

#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "Audio/LDSSound.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* LitPath = TEXT("/Game/Enemies/Flyers/M_FlyerLit.M_FlyerLit");
	const TCHAR* GlowPath = TEXT("/Game/Enemies/Flyers/M_FlyerGlow.M_FlyerGlow");
	const TCHAR* WingPath = TEXT("/Game/Enemies/Flyers/M_FlyerWing.M_FlyerWing");

	UMaterialInstanceDynamic* MakeMat(UObject* Outer, const TCHAR* Path)
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		return Base ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
	}
}

ALDSBee::ALDSBee()
{
	EnemyType = ELDSEnemyType::Bee;
	BaseHealth = 16.f;
	BaseSpeed = 440.f;
	KillBounty = 30;
	MeleeDamage = 5.f;
	MeleeCooldown = 1.2f;
	MeleeRange = 130.f;
	MeleeWindup = 0.25f;
	bSinkWhenRising = false;

	GetCapsuleComponent()->InitCapsuleSize(36.f, 36.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DefaultLandMovementMode = MOVE_Flying;
	Move->GravityScale = 0.f;
	Move->MaxFlySpeed = BaseSpeed;
	Move->BrakingDecelerationFlying = 1400.f;
	Move->MaxAcceleration = 1800.f;

	BuildLook();
}

void ALDSBee::BuildLook()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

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

	// Nose along +X, centred on the body. Head, thorax, a striped abdomen and a sting (the browser's group, in centimetres).
	Part(TEXT("Head"), S, Visual, FVector(28, 0, -1), FRotator::ZeroRotator, FVector(0.17f, 0.2f, 0.19f), Black);
	Part(TEXT("Thorax"), S, Visual, FVector(8, 0, 0), FRotator::ZeroRotator, FVector(0.32f, 0.29f, 0.27f), Amber);
	struct FSeg { float X, Len, Wid; bool bBlack; };
	const FSeg Segs[] = { {-12.f, 0.22f, 0.30f, false}, {-24.f, 0.2f, 0.34f, true}, {-36.f, 0.2f, 0.33f, false}, {-47.f, 0.18f, 0.27f, true}, {-56.f, 0.17f, 0.18f, false} };
	for (int32 i = 0; i < 5; ++i)
	{
		Part(*FString::Printf(TEXT("Abdomen%d"), i), S, Visual, FVector(Segs[i].X, 0, -1), FRotator::ZeroRotator,
			FVector(Segs[i].Len, Segs[i].Wid, Segs[i].Wid * 0.92f), Segs[i].bBlack ? Black : Amber);
	}
	Part(TEXT("Sting"), Cone.Object, Visual, FVector(-69, 0, -1), FRotator(90.f, 0, 0), FVector(0.05f, 0.05f, 0.2f), Black);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sd = Side ? 1.f : -1.f;
		Part(*FString::Printf(TEXT("Eye%d"), Side), S, Visual, FVector(31, Sd * 8.f, 3), FRotator::ZeroRotator, FVector(0.085f, 0.075f, 0.1f), Eyes);
		Part(*FString::Printf(TEXT("Feeler%d"), Side), Cylinder.Object, Visual, FVector(38, Sd * 6.f, 10), FRotator(-55.f, Sd * 12.f, 0), FVector(0.014f, 0.014f, 0.24f), Black);
		for (int32 L = 0; L < 3; ++L)
		{
			Part(*FString::Printf(TEXT("Leg%d_%d"), Side, L), Cylinder.Object, Visual, FVector(16.f - L * 9.f, Sd * 11.f, -13), FRotator(0, 0, Sd * -28.f), FVector(0.014f, 0.014f, 0.3f), Black);
		}
		// Two wings a side on one pivot: a long fore wing and a short hind wing, hinged at the thorax.
		USceneComponent* Piv = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("WingPivot%d"), Side));
		Piv->SetupAttachment(Visual);
		Piv->SetRelativeLocation(FVector(8, Sd * 7.f, 14.f));
		WingPivots.Add(Piv);
		Part(*FString::Printf(TEXT("ForeWing%d"), Side), Cube.Object, Piv, FVector(1, Sd * 28.f, 0), FRotator(0, Sd * -14.f, 0), FVector(0.2f, 0.56f, 0.004f), Wings);
		Part(*FString::Printf(TEXT("HindWing%d"), Side), Cube.Object, Piv, FVector(-12, Sd * 20.f, 0), FRotator(0, Sd * -28.f, 0), FVector(0.16f, 0.4f, 0.004f), Wings);
	}
	// The golden puff of a dead bee.
	for (int32 i = 0; i < 8; ++i)
	{
		Part(*FString::Printf(TEXT("Puff%d"), i), S, Visual, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.001f), Puffs);
	}
}

void ALDSBee::BeginPlay()
{
	Super::BeginPlay();
	RiseSeconds = 0.9f;
	NextAttack = BornAt + 1.f;
	Phase = FMath::FRand() * UE_TWO_PI;
	for (int32 i = 0; i < 8; ++i)
	{
		PuffDir[i] = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-0.3f, 1.f)).GetSafeNormal();
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->SetMovementMode(MOVE_Flying);
	Move->MaxFlySpeed = BaseSpeed * SpeedScale;
	// Spawned standing on the ground: lift it to its cruise height.
	AddActorWorldOffset(FVector(0.f, 0.f, CruiseHeight), false, nullptr, ETeleportType::TeleportPhysics);

	if (GetNetMode() != NM_DedicatedServer)
	{
		MatBlack = MakeMat(this, LitPath);
		MatAmber = MakeMat(this, LitPath);
		MatEye = MakeMat(this, LitPath);
		MatWing = MakeMat(this, WingPath);
		MatPuff = MakeMat(this, GlowPath);
		auto Lit = [](UMaterialInstanceDynamic* M, FLinearColor C, FLinearColor E, float Rough)
		{
			if (M)
			{
				M->SetVectorParameterValue(TEXT("Color"), C);
				M->SetVectorParameterValue(TEXT("Emissive"), E);
				M->SetScalarParameterValue(TEXT("Roughness"), Rough);
			}
		};
		Lit(MatBlack, FLinearColor(0.008f, 0.006f, 0.005f), FLinearColor(0.01f, 0.006f, 0.f), 0.55f);
		Lit(MatAmber, FLinearColor(0.9f, 0.43f, 0.01f), FLinearColor(0.12f, 0.05f, 0.f), 0.5f);
		Lit(MatEye, FLinearColor(0.7f, 0.25f, 0.02f), FLinearColor(0.2f, 0.06f, 0.f), 0.2f);
		if (MatWing)
		{
			MatWing->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.85f, 1.f));
			MatWing->SetScalarParameterValue(TEXT("Opacity"), 0.35f);
		}
		if (MatPuff)
		{
			MatPuff->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.55f, 0.04f));
			MatPuff->SetScalarParameterValue(TEXT("Intensity"), 4.f);
			MatPuff->SetScalarParameterValue(TEXT("FresnelAmount"), 0.f);
		}
		auto Assign = [](const TArray<TObjectPtr<UStaticMeshComponent>>& Arr, UMaterialInstanceDynamic* M)
		{
			if (M)
			{
				for (UStaticMeshComponent* C : Arr) { C->SetMaterial(0, M); }
			}
		};
		Assign(Black, MatBlack); Assign(Amber, MatAmber); Assign(Eyes, MatEye); Assign(Wings, MatWing); Assign(Puffs, MatPuff);
		Buzz = ULDSSound::StartLoopAttached(GetRootComponent(), TEXT("bee_buzz"), ELDSAttenuation::Enemy, 0.8f, 0.3f);
	}
}

float ALDSBee::GroundBelow(float Now)
{
	if (Now >= NextGroundCheck)
	{
		NextGroundCheck = Now + 0.2f;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSBeeGround), false, this);
		const FVector P = GetActorLocation();
		if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 80.f), P - FVector(0, 0, 6000.f), ECC_WorldStatic, Params))
		{
			GroundZ = Hit.ImpactPoint.Z;
			bHaveGround = true;
		}
	}
	return bHaveGround ? GroundZ : GetActorLocation().Z - CruiseHeight;
}

void ALDSBee::Think(APawn* Target, float Dist, float Now, float DeltaSeconds)
{
	GetCharacterMovement()->MaxFlySpeed = BaseSpeed * SpeedScale;
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FVector Fwd = ToTarget.GetSafeNormal2D();
	const FVector Side(-Fwd.Y, Fwd.X, 0.f);

	// Straight in until it is within 0.7 of its reach, weaving from side to side on the way (the browser's sin(2.2 t) * 0.75).
	const float Want = Dist > MeleeRange * 0.7f ? 1.f : 0.f;
	AddMovementInput(Fwd, Want);
	AddMovementInput(Side, FMath::Sin(Now * 2.2f + Phase) * 0.75f);

	// A metre and a half up, bobbing; dropping to the player's own height as it closes to sting.
	const float Bob = FMath::Sin(Now * 2.3f + Phase) * 30.f;
	const float Cruise = GroundBelow(Now) + CruiseHeight + Bob;
	const float Close = FMath::Clamp((700.f - Dist) / 400.f, 0.f, 1.f);
	const float WantZ = FMath::Lerp(Cruise, Target->GetActorLocation().Z + 25.f + Bob * 0.3f, Close);
	AddMovementInput(FVector::UpVector, FMath::Clamp((WantZ - GetActorLocation().Z) / 50.f, -1.f, 1.f));

	if (Dist < MeleeRange && Now > NextAttack && !IsBusy(Now))
	{
		StungAt = Now;
		BeginMelee(Target, Now);
	}
}

void ALDSBee::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer)
	{
		ApplyLook(GetWorld()->GetTimeSeconds(), DeltaSeconds);
	}
}

void ALDSBee::ApplyLook(float Now, float DeltaSeconds)
{
	const bool bDeadNow = IsDead() || (Attributes && Attributes->IsDead());
	if (bDeadNow && DeathAt < 0.f)
	{
		DeathAt = Now;
		FallZ = 0.f;
		if (Buzz) { Buzz->FadeOut(0.15f, 0.f); }
		ULDSSound::PlayEnemySound(this, ELDSEnemySound::Bee, ELDSEnemyEvent::Death, GetActorLocation(), 0.8f);
	}

	const float Rise = FMath::Clamp((Now - BornAt) / RiseSeconds, 0.f, 1.f);
	const float At = FMath::Clamp((Now - StungAt) / 0.4f, 0.f, 1.f);
	const float Lunge = At < 1.f ? FMath::Sin(At * PI) : 0.f;

	if (DeathAt < 0.f)
	{
		// Wings: a blur of a flicker. Nose dips and the body thrusts as it stings.
		for (int32 i = 0; i < WingPivots.Num(); ++i)
		{
			const float Sd = i ? 1.f : -1.f;
			WingPivots[i]->SetRelativeRotation(FRotator(0, 0, Sd * -(8.f + FMath::Sin(Now * 75.f + Phase) * 32.f)));
		}
		const float Yaw = FMath::Sin(Now * 2.2f + Phase) * 8.f;
		Visual->SetRelativeRotation(FRotator(-Lunge * 20.f + FMath::Sin(Now * 2.3f + Phase) * 4.f, Yaw, FMath::Cos(Now * 2.2f + Phase) * 8.f));
		Visual->SetRelativeLocation(FVector(Lunge * 35.f, 0, 0));
		Visual->SetRelativeScale3D(FVector(0.3f + 0.7f * Rise));
		return;
	}

	// Dead: it tumbles out of the air to the ground, wings still, and goes off in a puff of gold.
	const float T = Now - DeathAt;
	const float Gap = FMath::Max(0.f, GetActorLocation().Z - GroundBelow(Now) - 25.f);
	FallZ = FMath::Min(0.5f * 980.f * T * T, Gap);
	Visual->SetRelativeLocation(FVector(0, 0, -FallZ));
	Visual->SetRelativeRotation(FRotator(-T * 300.f, T * 120.f, T * 540.f));
	const float Puff = FMath::Clamp((T - 0.2f) / 0.6f, 0.f, 1.f);
	if (T > 0.2f)
	{
		for (int32 i = 0; i < Puffs.Num(); ++i)
		{
			Puffs[i]->SetRelativeLocation(PuffDir[i] * (10.f + 90.f * Puff));
			Puffs[i]->SetRelativeScale3D(FVector(0.16f * (1.f - Puff) + 0.001f));
		}
		if (MatPuff) { MatPuff->SetScalarParameterValue(TEXT("Intensity"), 4.f * (1.f - Puff)); }
	}
	if (T > 0.3f)
	{
		// The body goes with the puff.
		for (UStaticMeshComponent* C : Black) { C->SetVisibility(false); }
		for (UStaticMeshComponent* C : Amber) { C->SetVisibility(false); }
		for (UStaticMeshComponent* C : Eyes) { C->SetVisibility(false); }
		for (UStaticMeshComponent* C : Wings) { C->SetVisibility(false); }
	}
	if (Puff >= 1.f)
	{
		Visual->SetVisibility(false, true);
	}
}
