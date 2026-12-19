#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDSSound.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundBase;
class USoundAttenuation;

DECLARE_LOG_CATEGORY_EXTERN(LogLDSAudio, Log, All);

/** Gunshot sound families. One WAV each under /Game/Audio/SFX (see docs/audio.md for the weapon-id mapping). */
UENUM(BlueprintType)
enum class ELDSGunFamily : uint8
{
	Pistol, Revolver, MachinePistol, SMG, Carbine, BattleRifle, LeverRifle, Sniper, LMG, Minigun,
	Shotgun, SawnOff, AutoShotgun, Rocket, Grenade, Crossbow, Rail, Plasma, Ray, Flamethrower, Flare, Musket
};

UENUM(BlueprintType)
enum class ELDSEnemySound : uint8 { Zouave, Wolf, Craftsman, Ruffian, Bee };

UENUM(BlueprintType)
enum class ELDSEnemyEvent : uint8
{
	Alert,   // notices the player / first growl
	Attack,  // swing, bite, lash, slam
	Hurt,
	Death,
	Rise,    // clawing out of the ground
	Howl     // wolf howl, ruffian roar
};

UENUM(BlueprintType)
enum class ELDSWeaponEvent : uint8
{
	MagOut, MagIn, Rack, ShellIn, DryFire, MeleeSwish, MeleeSwishHeavy, MeleeHit, MeleeHitHeavy, MeleeHitMetal
};

UENUM(BlueprintType)
enum class ELDSSurface : uint8 { Dirt, Wood };

/** Volume buses, matching the SC_* sound classes in /Game/Audio/Control. */
UENUM(BlueprintType)
enum class ELDSAudioBus : uint8 { Master, SFX, Music, UI, Ambience };

/** Which attenuation preset a named sound uses. */
UENUM(BlueprintType)
enum class ELDSAttenuation : uint8 { GunFar, GunNear, Enemy, Footstep, World, UI };

/**
 * Sound helpers. Everything loads its asset lazily by soft path from a table, caches it, and adds a little random pitch and
 * volume variation. Every function is a safe no-op when the world is null, on a dedicated server or when the asset is missing.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSSound : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Map a weapon id from Data/weapons.csv (pistol, revolver, mpistol, sawn, ray, flint, smg, carbine, battle, lever, bolt, pump, autoshot, lmg, minigun, rocket, nade, plasma, rail, crossbow, flame) to its family. */
	UFUNCTION(BlueprintPure, Category = "LDS|Audio")
	static ELDSGunFamily FamilyFromWeaponId(FName WeaponId);

	/** One gunshot at Location (the muzzle). Volume is a multiplier, e.g. lower for distant networked shots. */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void PlayGunshot(const UObject* World, ELDSGunFamily Family, FVector Location, float Volume = 1.f);

	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void PlayGunshotById(const UObject* World, FName WeaponId, FVector Location, float Volume = 1.f);

	/** Growls, groans, bites and deaths for the enemy roster. */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void PlayEnemySound(const UObject* World, ELDSEnemySound Type, ELDSEnemyEvent Event, FVector Location, float Volume = 1.f);

	/** Reload, dry fire and melee sounds. */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void PlayWeaponEvent(const UObject* World, ELDSWeaponEvent Event, FVector Location, float Volume = 1.f);

	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void PlayFootstep(const UObject* World, ELDSSurface Surface, FVector Location, bool bRunning = false);

	/**
	 * 2D interface sound. Names: click, wave, hit, headshot, kill, deny, purchase, perk, mystery, chime, win, hurt, hurt_low, death.
	 * Anything else is tried as a raw SFX asset name.
	 */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void PlayUI(const UObject* World, FName Name, float Volume = 1.f);

	/**
	 * Any sound in /Game/Audio/SFX by name (bell_toll, bell_muster, door_open, explosion, rocket_launch, ruffian_slam...), positioned.
	 * Trailing variants are picked at random when named "step_dirt" style (name_1..name_N exist).
	 */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static UAudioComponent* PlayNamedAtLocation(const UObject* World, FName SoundName, FVector Location, ELDSAttenuation Attenuation = ELDSAttenuation::World, float Volume = 1.f, float Pitch = 1.f);

	/** Looping sound attached to a component (minigun_loop, flame_loop, bee_buzz). Fade out with the returned component's FadeOut when done. */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio")
	static UAudioComponent* StartLoopAttached(USceneComponent* AttachTo, FName SoundName, ELDSAttenuation Attenuation = ELDSAttenuation::GunFar, float Volume = 1.f, float FadeInTime = 0.05f);

	/** Set a bus volume (0..2) through the SM_Default sound mix. */
	UFUNCTION(BlueprintCallable, Category = "LDS|Audio", meta = (WorldContext = "World"))
	static void SetBusVolume(const UObject* World, ELDSAudioBus Bus, float Volume, float FadeTime = 0.1f);

	/** Loads (and caches) /Game/Audio/SFX/<Name>. Null if the asset does not exist. */
	static USoundBase* LoadSfx(FName Name);
	static USoundAttenuation* LoadAttenuation(ELDSAttenuation Which);
	static const TCHAR* BusClassPath(ELDSAudioBus Bus);

	/** The sound name in the table for a gun family, e.g. Pistol -> "pistol". */
	static FName GunSoundName(ELDSGunFamily Family);
};
