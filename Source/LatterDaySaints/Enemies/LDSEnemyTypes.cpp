#include "Enemies/LDSEnemyTypes.h"

#include "Components/CapsuleComponent.h"
#include "Enemies/LDSCraftsman.h"
#include "Enemies/LDSEnemy.h"
#include "Enemies/LDSHound.h"
#include "Enemies/LDSRuffian.h"
#include "Enemies/LDSZouave.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"

namespace LDSEnemies
{
	const TCHAR* TypeName(ELDSEnemyType Type)
	{
		switch (Type)
		{
		case ELDSEnemyType::Shambler: return TEXT("shambler");
		case ELDSEnemyType::Hound: return TEXT("hound");
		case ELDSEnemyType::Wisp: return TEXT("wisp");
		case ELDSEnemyType::Brute: return TEXT("brute");
		case ELDSEnemyType::Ruffian: return TEXT("ruffian");
		case ELDSEnemyType::Bee: return TEXT("bee");
		case ELDSEnemyType::Rig: return TEXT("rig");
		case ELDSEnemyType::Captain: return TEXT("captain");
		case ELDSEnemyType::Colonel: return TEXT("colonel");
		}
		return TEXT("?");
	}

	bool ParseType(const FString& Name, ELDSEnemyType& OutType)
	{
		const FString N = Name.ToLower();
		static const TPair<const TCHAR*, ELDSEnemyType> Table[] = {
			{ TEXT("shambler"), ELDSEnemyType::Shambler }, { TEXT("zouave"), ELDSEnemyType::Shambler },
			{ TEXT("hound"), ELDSEnemyType::Hound }, { TEXT("wolf"), ELDSEnemyType::Hound },
			{ TEXT("wisp"), ELDSEnemyType::Wisp },
			{ TEXT("brute"), ELDSEnemyType::Brute }, { TEXT("craftsman"), ELDSEnemyType::Brute },
			{ TEXT("ruffian"), ELDSEnemyType::Ruffian },
			{ TEXT("bee"), ELDSEnemyType::Bee },
			{ TEXT("rig"), ELDSEnemyType::Rig },
			{ TEXT("captain"), ELDSEnemyType::Captain },
			{ TEXT("colonel"), ELDSEnemyType::Colonel },
		};
		for (const auto& Row : Table)
		{
			if (N == Row.Key)
			{
				OutType = Row.Value;
				return true;
			}
		}
		return false;
	}

	UClass* ClassForType(ELDSEnemyType Type)
	{
		// Classes written by other packages are found by soft path and cached, so they appear as soon as they exist.
		auto LoadOnce = [](const TCHAR* Path, TWeakObjectPtr<UClass>& Cache, bool& bTried) -> UClass*
		{
			if (!bTried)
			{
				bTried = true;
				Cache = StaticLoadClass(ALDSEnemy::StaticClass(), nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			return Cache.Get();
		};
		static TWeakObjectPtr<UClass> Rig, Wisp, Bee;
		static bool bRig = false, bWisp = false, bBee = false;

		switch (Type)
		{
		case ELDSEnemyType::Shambler: return ALDSZouave::StaticClass();
		case ELDSEnemyType::Hound: return ALDSHound::StaticClass();
		case ELDSEnemyType::Brute: return ALDSCraftsman::StaticClass();
		case ELDSEnemyType::Ruffian: return ALDSRuffian::StaticClass();
		case ELDSEnemyType::Captain: return ALDSCaptain::StaticClass();
		case ELDSEnemyType::Colonel: return ALDSColonel::StaticClass();
		case ELDSEnemyType::Rig: return LoadOnce(TEXT("/Script/LatterDaySaints.LDSRigBoss"), Rig, bRig);
		// TODO(P2b): the wisp and the bee are another package's. When those classes exist under these names, waves pick them up.
		case ELDSEnemyType::Wisp: return LoadOnce(TEXT("/Script/LatterDaySaints.LDSWisp"), Wisp, bWisp);
		case ELDSEnemyType::Bee: return LoadOnce(TEXT("/Script/LatterDaySaints.LDSBee"), Bee, bBee);
		}
		return nullptr;
	}

	float HalfHeightForType(ELDSEnemyType Type)
	{
		if (const UClass* Class = ClassForType(Type))
		{
			if (const ACharacter* CDO = Cast<ACharacter>(Class->GetDefaultObject()))
			{
				return CDO->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			}
		}
		return 0.f;
	}

	ALDSEnemy* Spawn(UWorld* World, ELDSEnemyType Type, const FVector& GroundPoint, float Yaw, int32 Wave, bool bForce)
	{
		UClass* Class = ClassForType(Type);
		if (!World || !Class)
		{
			return nullptr;
		}
		const FTransform Xf(FRotator(0.f, Yaw, 0.f), GroundPoint + FVector(0.f, 0.f, HalfHeightForType(Type) + 6.f));
		ALDSEnemy* Enemy = World->SpawnActorDeferred<ALDSEnemy>(Class, Xf, nullptr, nullptr,
			bForce ? ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn : ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
		if (!Enemy)
		{
			return nullptr;
		}
		Enemy->SetWave(Wave);
		Enemy->FinishSpawning(Xf);
		return IsValid(Enemy) ? Enemy : nullptr;
	}

	int32 Bounty(ELDSEnemyType Type)
	{
		switch (Type)
		{
		case ELDSEnemyType::Rig: return 600;
		case ELDSEnemyType::Colonel: return 900;
		case ELDSEnemyType::Captain: return 400;
		case ELDSEnemyType::Ruffian: return 250;
		case ELDSEnemyType::Brute: return 130;
		case ELDSEnemyType::Wisp: return 80;
		case ELDSEnemyType::Bee: return 30;
		default: return 60;
		}
	}
}
