#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Combat/LDSCombatLibrary.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemies/LDSEnemy.h"
#include "Enemies/LDSEnemyTypes.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Weapons/LDSWeaponTypes.h"

namespace
{
	/**
	 * LDSTtk <weapon|all> <enemy|all> [wave=1] [head]
	 * Balance check through the real pipeline: spawns the enemy at that wave (so its scaled health is the one a wave would
	 * give it), then lands the weapon's shots one by one through ULDSCombatLibrary::ApplyDamage (chest, or head with "head"),
	 * counting the weapon's own rate, magazine and reload on a virtual clock. All pellets of a shotgun hit. Logs one line:
	 *   [ttk] weapon=carbine enemy=shambler wave=5 zone=chest hp=72 shots=4 time=0.30 s
	 * Time is from the first shot to the killing one. Rockets and grenades count their splash as a direct hit.
	 */
	void LDSTtkCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 2)
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSTtk <weapon|all> <enemy|all> [wave] [head]"));
			return;
		}
		const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Weapons.DT_Weapons"));
		if (!Table)
		{
			UE_LOG(LogTemp, Warning, TEXT("[ttk] no weapon table"));
			return;
		}
		const int32 Wave = Args.IsValidIndex(2) ? FCString::Atoi(*Args[2]) : 1;
		const bool bHead = Args.IsValidIndex(3) && Args[3].Equals(TEXT("head"), ESearchCase::IgnoreCase);
		const APlayerController* PC = World->GetFirstPlayerController();
		const FVector Where = (PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector) + FVector(0.f, 0.f, 4000.f);

		TArray<FName> Weapons;
		if (Args[0].Equals(TEXT("all"), ESearchCase::IgnoreCase)) { Weapons = Table->GetRowNames(); } else { Weapons.Add(FName(*Args[0])); }
		TArray<ELDSEnemyType> Types;
		if (Args[1].Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			for (ELDSEnemyType T : { ELDSEnemyType::Shambler, ELDSEnemyType::Hound, ELDSEnemyType::Wisp, ELDSEnemyType::Brute, ELDSEnemyType::Ruffian,
				ELDSEnemyType::Bee, ELDSEnemyType::Captain, ELDSEnemyType::Colonel })
			{
				Types.Add(T);
			}
		}
		else
		{
			ELDSEnemyType T;
			if (!LDSEnemies::ParseType(Args[1], T)) { UE_LOG(LogTemp, Warning, TEXT("[ttk] unknown enemy %s"), *Args[1]); return; }
			Types.Add(T);
		}

		for (const FName Key : Weapons)
		{
			const FLDSWeaponRow* Row = Table->FindRow<FLDSWeaponRow>(Key, TEXT("ttk"));
			if (!Row) { UE_LOG(LogTemp, Warning, TEXT("[ttk] unknown weapon %s"), *Key.ToString()); continue; }
			for (const ELDSEnemyType Type : Types)
			{
				ALDSEnemy* Enemy = LDSEnemies::Spawn(World, Type, Where, 0.f, Wave, true);
				if (!Enemy) { continue; }
				UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
				const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
				const float Hp = Set ? Set->GetHealth() : 0.f;
				const float Zone = bHead ? (Row->HeadMultiplier > 0.f ? Row->HeadMultiplier : 2.f) : 1.f;
				const float PerShot = Row->Damage * FMath::Max(1, Row->Pellets) * Zone;
				const int32 Mag = FMath::Max(1, Row->Magazine > 0 ? Row->Magazine : 1000000);
				float Clock = 0.f;
				int32 Shots = 0, InMag = Mag;
				const int32 MaxShots = 5000;
				while (Set && !Set->IsDead() && Shots < MaxShots)
				{
					ULDSCombatLibrary::ApplyDamage(nullptr, nullptr, Enemy, PerShot, LDSTags::Damage_Bullet, bHead ? LDSTags::HitZone_Head : LDSTags::HitZone_Chest);
					++Shots;
					if (Set->IsDead()) { break; }
					Clock += Row->Rate;
					if (--InMag <= 0) { Clock += Row->ReloadEffective; InMag = Mag; }
				}
				UE_LOG(LogTemp, Display, TEXT("[ttk] weapon=%s enemy=%s wave=%d zone=%s hp=%.0f dmg=%.1f shots=%d time=%.2f%s"), *Key.ToString(),
					LDSEnemies::TypeName(Type), Wave, bHead ? TEXT("head") : TEXT("chest"), Hp, PerShot, Shots, Clock,
					Shots >= MaxShots ? TEXT(" (never dies: armour)") : TEXT(""));
				Enemy->Destroy();
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GLDSTtkCommand(
		TEXT("LDSTtk"),
		TEXT("LDSTtk <weapon|all> <enemy|all> [wave] [head] : time to kill through the real damage pipeline, logged as [ttk] lines"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LDSTtkCommand));

	/** LDSFire start|stop : holds or releases the first player's trigger (for the recoil and sway playtests). */
	void LDSFireCommand(const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		ULDSWeaponComponent* Weapons = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
		if (!Weapons || Args.Num() < 1) { UE_LOG(LogTemp, Warning, TEXT("LDSFire start|stop")); return; }
		if (Args[0].Equals(TEXT("start"), ESearchCase::IgnoreCase)) { Weapons->StartFire(); } else { Weapons->StopFire(); }
	}

	FAutoConsoleCommandWithWorldAndArgs GLDSFireCommand(
		TEXT("LDSFire"),
		TEXT("LDSFire start|stop : hold or release the trigger of the first player (test aid)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LDSFireCommand));
}
