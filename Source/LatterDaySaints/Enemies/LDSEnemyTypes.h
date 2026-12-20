#pragma once

#include "CoreMinimal.h"

class ALDSEnemy;
class UWorld;

/** The browser's MOBS table keys that survival and the console can spawn. */
enum class ELDSEnemyType : uint8
{
	Shambler,
	Hound,
	Wisp,
	Brute,      // The Craftsman
	Ruffian,
	Bee,
	Rig,
	Captain,
	Colonel,
};

namespace LDSEnemies
{
	LATTERDAYSAINTS_API const TCHAR* TypeName(ELDSEnemyType Type);
	LATTERDAYSAINTS_API bool ParseType(const FString& Name, ELDSEnemyType& OutType);

	/**
	 * The class for a type, or null when it isn't built yet (wisp, bee) or fails to load (the Rig is
	 * loaded by soft path, /Script/LatterDaySaints.LDSRigBoss, so this module doesn't depend on it).
	 */
	LATTERDAYSAINTS_API UClass* ClassForType(ELDSEnemyType Type);

	/** Half the height of the type's capsule, to stand it on the ground. 0 if the type has no class. */
	LATTERDAYSAINTS_API float HalfHeightForType(ELDSEnemyType Type);

	/**
	 * Server. Spawns the type standing on GroundPoint (a point on the floor), scaled for the wave.
	 * Returns null if the class is missing or the spot is blocked.
	 */
	LATTERDAYSAINTS_API ALDSEnemy* Spawn(UWorld* World, ELDSEnemyType Type, const FVector& GroundPoint, float Yaw, int32 Wave, bool bForce = false);

	/** The kill bounty in the browser's mobKill table. */
	LATTERDAYSAINTS_API int32 Bounty(ELDSEnemyType Type);
}
