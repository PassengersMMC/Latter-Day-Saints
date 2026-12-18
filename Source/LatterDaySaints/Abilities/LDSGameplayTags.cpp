#include "Abilities/LDSGameplayTags.h"

namespace LDSTags
{
	UE_DEFINE_GAMEPLAY_TAG(Data_Damage, "Data.Damage");
	UE_DEFINE_GAMEPLAY_TAG(Data_Duration, "Data.Duration");

	UE_DEFINE_GAMEPLAY_TAG(HitZone_Head, "HitZone.Head");
	UE_DEFINE_GAMEPLAY_TAG(HitZone_Neck, "HitZone.Neck");
	UE_DEFINE_GAMEPLAY_TAG(HitZone_Chest, "HitZone.Chest");
	UE_DEFINE_GAMEPLAY_TAG(HitZone_Arms, "HitZone.Arms");
	UE_DEFINE_GAMEPLAY_TAG(HitZone_Legs, "HitZone.Legs");
	UE_DEFINE_GAMEPLAY_TAG(HitZone_WeakPoint, "HitZone.WeakPoint");

	UE_DEFINE_GAMEPLAY_TAG(Damage_Bullet, "Damage.Bullet");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Melee, "Damage.Melee");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Explosive, "Damage.Explosive");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Fire, "Damage.Fire");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Energy, "Damage.Energy");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Fall, "Damage.Fall");

	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Burning, "State.Burning");
	UE_DEFINE_GAMEPLAY_TAG(State_Slowed, "State.Slowed");
	UE_DEFINE_GAMEPLAY_TAG(State_Armoured, "State.Armoured");
}
