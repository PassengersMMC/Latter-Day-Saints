#include "Combat/LDSCombatLibrary.h"
#include "Abilities/LDSGameplayTags.h"
#include "Enemies/LDSEnemy.h"
#include "Enemies/LDSEnemyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
	/**
	 * LDSSpawn <type> [count=1] [metres=8]   spawn enemies in a fan in front of the first player
	 * LDSSpawn clear                         remove every enemy
	 * LDSSpawn hurt <damage>                 damage every live enemy as the first player (a test aid)
	 * Types: shambler hound wisp brute(craftsman) ruffian bee rig captain colonel.
	 * Registered here, in the module, so it needs nothing from the game mode. Spawns are server-side and don't
	 * count toward a wave. The wave scaling follows the director's current wave, if there is one.
	 */
	void LDSSpawnCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSSpawn <type> [count] [metres] | LDSSpawn clear"));
			return;
		}
		if (Args[0].Equals(TEXT("clear"), ESearchCase::IgnoreCase))
		{
			int32 N = 0;
			for (TActorIterator<ALDSEnemy> It(World); It; ++It)
			{
				It->Destroy();
				++N;
			}
			UE_LOG(LogTemp, Log, TEXT("LDSSpawn: cleared %d"), N);
			return;
		}
		if (Args[0].Equals(TEXT("hurt"), ESearchCase::IgnoreCase))
		{
			// Test aid: every live enemy takes this much damage from the first player (so the bounty is paid and the flinch and death play).
			const float Damage = Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 10.f;
			APawn* Player = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
			for (TActorIterator<ALDSEnemy> It(World); It; ++It)
			{
				if (!It->IsDead())
				{
					ULDSCombatLibrary::ApplyDamage(Player, Player, *It, Damage, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
				}
			}
			return;
		}
		ELDSEnemyType Type;
		if (!LDSEnemies::ParseType(Args[0], Type))
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSSpawn: unknown type '%s'"), *Args[0]);
			return;
		}
		if (!LDSEnemies::ClassForType(Type))
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSSpawn: no class for '%s' yet"), *Args[0]);
			return;
		}
		const int32 Count = Args.IsValidIndex(1) ? FMath::Clamp(FCString::Atoi(*Args[1]), 1, 40) : 1;
		const float Metres = Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 8.f;

		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSSpawn: no player pawn"));
			return;
		}
		int32 Wave = 0;
		for (TActorIterator<ALDSWaveDirector> It(World); It; ++It)
		{
			Wave = It->GetWave();
		}
		const FRotator Facing(0.f, PC->GetControlRotation().Yaw, 0.f);
		const FVector Fwd = Facing.Vector();
		const FVector Right = FRotationMatrix(Facing).GetUnitAxis(EAxis::Y);

		int32 Made = 0;
		for (int32 i = 0; i < Count; ++i)
		{
			const float Fan = Count > 1 ? (i - (Count - 1) * 0.5f) : 0.f;
			const FVector At = Pawn->GetActorLocation() + Fwd * Metres * 100.f + Right * Fan * 220.f - Fwd * FMath::Abs(Fan) * 40.f;
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSSpawnCmd), false, Pawn);
			const FVector Ground = World->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 800.f), At - FVector(0.f, 0.f, 4000.f), ECC_WorldStatic, Params)
				? Hit.ImpactPoint : At - FVector(0.f, 0.f, 90.f);
			// Facing the player.
			const float Yaw = (Pawn->GetActorLocation() - Ground).Rotation().Yaw;
			// A big capsule (the Rig) can collide with a ledge or wall at the exact spot, and Spawn refuses to spawn into a collision (B-022):
			// try a little higher, then step back toward the player, and at last spawn with AdjustIfPossibleButAlwaysSpawn.
			bool bMade = false;
			for (int32 Try = 0; Try < 9 && !bMade; ++Try)
			{
				const float Back = Try < 3 ? 0.f : FMath::Min(Try - 2, 5) * 0.18f;           // fraction of the way back toward the player
				const float Lift = Try < 3 ? Try * 150.f : 0.f;
				FVector Spot = FMath::Lerp(Ground, Pawn->GetActorLocation() - FVector(0.f, 0.f, 90.f), Back);
				Spot.Z += Lift;
				// the last try spawns even into geometry (a test console: a spawned enemy beats none)
				bMade = LDSEnemies::Spawn(World, Type, Spot, Yaw, Wave, Try == 8) != nullptr;
			}
			if (bMade)
			{
				++Made;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("LDSSpawn: %d x %s at %.0f m (wave scaling %d)"), Made, LDSEnemies::TypeName(Type), Metres, Wave);
	}

	FAutoConsoleCommandWithWorldAndArgs GLDSSpawnCommand(
		TEXT("LDSSpawn"),
		TEXT("LDSSpawn <shambler|hound|brute|ruffian|captain|colonel|rig|wisp|bee> [count] [metres] spawns enemies in front of the player; LDSSpawn clear removes them"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LDSSpawnCommand));
}
