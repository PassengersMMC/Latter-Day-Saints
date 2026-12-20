#include "Enemies/LDSRuffian.h"

#include "Abilities/LDSGameplayTags.h"
#include "Enemies/LDSGroundCrack.h"
#include "Components/CapsuleComponent.h"

namespace
{
	const TCHAR* RuffianDir = TEXT("/Game/Imported/BrowserGame/Characters/ruffian/ruffian/SkeletalMeshes/");
}

ALDSRuffian::ALDSRuffian()
{
	EnemyType = ELDSEnemyType::Ruffian;
	KillBounty = 250;
	BaseHealth = 520.f;
	BaseSpeed = 270.f;
	MeleeDamage = 36.f;
	MeleeCooldown = 1.5f;
	MeleeRange = 240.f;
	MeleeWindup = 0.5f;      // heaviest hitter of the common enemies: half a second to read it
	RunClipSpeed = 390.f;
	WalkClipSpeed = 130.f;

	// r 0.8 m, h 2.9 m.
	ConfigureBody(TEXT("/Game/Imported/BrowserGame/Characters/ruffian/ruffian/SkeletalMeshes/ruffian.ruffian"), 80.f, 145.f);

	AnimIdle = AnimAsset(RuffianDir, TEXT("ruffianidle"));
	AnimRun = AnimAsset(RuffianDir, TEXT("ruffianrun"));
	AnimWalk = AnimAsset(RuffianDir, TEXT("ruffianwalk"));
	AnimAttacks.Add(AnimAsset(RuffianDir, TEXT("ruffianclub")));
	AnimAttacks.Add(AnimAsset(RuffianDir, TEXT("ruffianclub_b")));
	AnimAttacks.Add(AnimAsset(RuffianDir, TEXT("ruffianpunch")));
	AnimHit = AnimAsset(RuffianDir, TEXT("ruffianhit"));
	AnimDeathA = AnimAsset(RuffianDir, TEXT("ruffiandeath"));
	AnimDeathB = AnimAsset(RuffianDir, TEXT("ruffiandeath_b"));
}

void ALDSRuffian::OnMeleeLanded(APawn* Target, bool bStillInRange)
{
	Super::OnMeleeLanded(Target, bStillInRange);
	// The maul hits the ground 1.7 m ahead of him.
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, BodyHalfHeight());
	ALDSGroundCrack::Spawn(GetWorld(), Foot + Fwd * 170.f + FVector(0.f, 0.f, 4.f), 260.f, FLinearColor(1.f, 0.85f, 0.54f));
}
