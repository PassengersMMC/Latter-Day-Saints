#include "Enemies/LDSHound.h"

#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	const TCHAR* WolfDir = TEXT("/Game/Imported/BrowserGame/Characters/wolf/wolf/SkeletalMeshes/");
}

ALDSHound::ALDSHound()
{
	EnemyType = ELDSEnemyType::Hound;
	KillBounty = 60;
	BaseHealth = 34.f;
	BaseSpeed = 350.f;
	MeleeDamage = 6.f;
	MeleeCooldown = 0.9f;
	MeleeRange = 140.f;
	MeleeWindup = 0.2f;      // the browser bit at once; a beat to read the lunge
	AttackPlayRate = 1.3f;
	RunClipSpeed = 460.f;
	WalkClipSpeed = 140.f;

	// r 0.45 m, h 0.95 m, drawn at 0.9.
	ConfigureBody(TEXT("/Game/Imported/BrowserGame/Characters/wolf/wolf/SkeletalMeshes/wolf.wolf"), 45.f, 47.5f, 0.9f);
	GetCharacterMovement()->MaxStepHeight = 30.f;

	AnimRise = AnimAsset(WolfDir, TEXT("wolfrise"));
	AnimIdle = AnimAsset(WolfDir, TEXT("wolfidle"));
	AnimRun = AnimAsset(WolfDir, TEXT("wolfrun"));
	AnimWalk = AnimAsset(WolfDir, TEXT("wolftrot"));
	AnimAttacks.Add(AnimAsset(WolfDir, TEXT("wolfbite")));
	AnimHit = AnimAsset(WolfDir, TEXT("wolfhit"));
	AnimDeathA = AnimAsset(WolfDir, TEXT("wolfdeath"));
}

void ALDSHound::BeginPlay()
{
	Super::BeginPlay();
	WeaveSide = FMath::RandBool() ? 1.f : -1.f;
	WeavePhase = FMath::FRand() * UE_TWO_PI;
	if (FMath::FRand() < 0.5f)
	{
		PlaySfxNet(ELDSEnemyEvent::Howl, 0.8f);   // half the pack howls as it rises
	}
}

void ALDSHound::Think(APawn* Target, float Dist, float Now, float DeltaSeconds)
{
	const bool bBusy = IsBusy(Now);
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FVector Fwd = ToTarget.GetSafeNormal2D();
	if (Dist > MeleeRange * 0.7f && !bBusy)
	{
		// Close in, with a sideways drift that fades as it arrives.
		const FVector Side(-Fwd.Y, Fwd.X, 0.f);
		const float Drift = FMath::Sin(Now * 2.1f + WeavePhase) * WeaveSide * FMath::Clamp((Dist - 300.f) / 800.f, 0.f, 1.f) * 0.45f;
		SteerAlong(Fwd + Side * Drift, Now);
	}
	if (Dist < MeleeRange && Now > NextAttack && !bBusy)
	{
		BeginMelee(Target, Now);
	}
}
