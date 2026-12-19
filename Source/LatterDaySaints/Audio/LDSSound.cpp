#include "Audio/LDSSound.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "UObject/GCObject.h"

DEFINE_LOG_CATEGORY(LogLDSAudio);

namespace
{
	/** Keeps loaded sounds alive and finds them by name. */
	struct FLDSSoundCache : public FGCObject
	{
		TMap<FName, TObjectPtr<UObject>> Objects;
		TSet<FName> Missing;

		virtual void AddReferencedObjects(FReferenceCollector& Collector) override { Collector.AddReferencedObjects(Objects); }
		virtual FString GetReferencerName() const override { return TEXT("FLDSSoundCache"); }

		UObject* Get(const FString& Path, FName Key)
		{
			if (TObjectPtr<UObject>* Found = Objects.Find(Key))
			{
				if (IsValid(*Found)) return *Found;
				Objects.Remove(Key);
			}
			if (Missing.Contains(Key)) return nullptr;
			UObject* Obj = FSoftObjectPath(Path).TryLoad();
			if (!Obj)
			{
				Missing.Add(Key);
				UE_LOG(LogLDSAudio, Warning, TEXT("Missing audio asset %s"), *Path);
				return nullptr;
			}
			Objects.Add(Key, Obj);
			return Obj;
		}
	};

	FLDSSoundCache& Cache()
	{
		static FLDSSoundCache C;
		return C;
	}

	bool Usable(const UObject* WorldCtx, UWorld*& OutWorld)
	{
		OutWorld = GEngine ? GEngine->GetWorldFromContextObject(WorldCtx, EGetWorldErrorMode::ReturnNull) : nullptr;
		return OutWorld && OutWorld->GetNetMode() != NM_DedicatedServer && !IsRunningCommandlet();
	}

	float Jitter(float Centre, float Spread) { return Centre * (1.f + FMath::FRandRange(-Spread, Spread)); }

	FName Pick(const TCHAR* Base, int32 Count)
	{
		return FName(*FString::Printf(TEXT("%s_%d"), Base, FMath::RandRange(1, Count)));
	}

	/** Gun family -> asset name, base pitch and loudness (browser SHOT table feel). */
	struct FGunRow { const TCHAR* Name; float Volume; float Pitch; };
	const FGunRow& GunRow(ELDSGunFamily F)
	{
		static const FGunRow Rows[] = {
			{ TEXT("pistol"), 0.80f, 1.f },      // Pistol
			{ TEXT("revolver"), 0.95f, 1.f },    // Revolver
			{ TEXT("mpistol"), 0.70f, 1.f },     // MachinePistol
			{ TEXT("smg"), 0.75f, 1.f },         // SMG
			{ TEXT("carbine"), 0.85f, 1.f },     // Carbine
			{ TEXT("battle"), 0.95f, 1.f },      // BattleRifle
			{ TEXT("lever"), 1.00f, 1.f },       // LeverRifle
			{ TEXT("bolt"), 1.10f, 1.f },        // Sniper
			{ TEXT("lmg"), 0.90f, 1.f },         // LMG
			{ TEXT("minigun_shot"), 0.70f, 1.f },// Minigun
			{ TEXT("pump"), 1.05f, 1.f },        // Shotgun
			{ TEXT("sawn"), 1.00f, 1.f },        // SawnOff
			{ TEXT("autoshot"), 0.95f, 1.f },    // AutoShotgun
			{ TEXT("rocket_launch"), 1.10f, 1.f },// Rocket
			{ TEXT("nade"), 0.95f, 1.f },        // Grenade
			{ TEXT("crossbow"), 0.60f, 1.f },    // Crossbow
			{ TEXT("rail"), 1.00f, 1.f },        // Rail
			{ TEXT("plasma"), 0.85f, 1.f },      // Plasma
			{ TEXT("ray"), 0.80f, 1.f },         // Ray
			{ TEXT("flame_end"), 0.80f, 1.f },   // Flamethrower (single burst; use flame_loop for sustained fire)
			{ TEXT("flare"), 0.95f, 1.f },       // Flare
			{ TEXT("musket"), 1.10f, 1.f },      // Musket
		};
		return Rows[FMath::Clamp((int32)F, 0, (int32)UE_ARRAY_COUNT(Rows) - 1)];
	}
}

USoundBase* ULDSSound::LoadSfx(FName Name)
{
	return Cast<USoundBase>(Cache().Get(FString::Printf(TEXT("/Game/Audio/SFX/%s.%s"), *Name.ToString(), *Name.ToString()), Name));
}

USoundAttenuation* ULDSSound::LoadAttenuation(ELDSAttenuation Which)
{
	static const TCHAR* Names[] = { TEXT("ATT_GunFar"), TEXT("ATT_GunNear"), TEXT("ATT_Enemy"), TEXT("ATT_Footstep"), TEXT("ATT_World"), TEXT("ATT_UI") };
	const TCHAR* N = Names[FMath::Clamp((int32)Which, 0, (int32)UE_ARRAY_COUNT(Names) - 1)];
	return Cast<USoundAttenuation>(Cache().Get(FString::Printf(TEXT("/Game/Audio/Attenuation/%s.%s"), N, N), FName(N)));
}

const TCHAR* ULDSSound::BusClassPath(ELDSAudioBus Bus)
{
	switch (Bus)
	{
	case ELDSAudioBus::SFX: return TEXT("/Game/Audio/Control/SC_SFX.SC_SFX");
	case ELDSAudioBus::Music: return TEXT("/Game/Audio/Control/SC_Music.SC_Music");
	case ELDSAudioBus::UI: return TEXT("/Game/Audio/Control/SC_UI.SC_UI");
	case ELDSAudioBus::Ambience: return TEXT("/Game/Audio/Control/SC_Ambience.SC_Ambience");
	default: return TEXT("/Game/Audio/Control/SC_Master.SC_Master");
	}
}

FName ULDSSound::GunSoundName(ELDSGunFamily Family) { return FName(GunRow(Family).Name); }

ELDSGunFamily ULDSSound::FamilyFromWeaponId(FName Id)
{
	static const TMap<FName, ELDSGunFamily> Map = {
		{ "pistol", ELDSGunFamily::Pistol }, { "revolver", ELDSGunFamily::Revolver }, { "mpistol", ELDSGunFamily::MachinePistol },
		{ "sawn", ELDSGunFamily::SawnOff }, { "ray", ELDSGunFamily::Ray }, { "flint", ELDSGunFamily::Flare },
		{ "smg", ELDSGunFamily::SMG }, { "carbine", ELDSGunFamily::Carbine }, { "battle", ELDSGunFamily::BattleRifle },
		{ "lever", ELDSGunFamily::LeverRifle }, { "bolt", ELDSGunFamily::Sniper }, { "pump", ELDSGunFamily::Shotgun },
		{ "autoshot", ELDSGunFamily::AutoShotgun }, { "lmg", ELDSGunFamily::LMG }, { "minigun", ELDSGunFamily::Minigun },
		{ "rocket", ELDSGunFamily::Rocket }, { "nade", ELDSGunFamily::Grenade }, { "plasma", ELDSGunFamily::Plasma },
		{ "rail", ELDSGunFamily::Rail }, { "crossbow", ELDSGunFamily::Crossbow }, { "flame", ELDSGunFamily::Flamethrower },
		{ "flint_musket", ELDSGunFamily::Musket }, { "musket", ELDSGunFamily::Musket },
	};
	const ELDSGunFamily* F = Map.Find(FName(*Id.ToString().ToLower()));
	return F ? *F : ELDSGunFamily::Pistol;
}

UAudioComponent* ULDSSound::PlayNamedAtLocation(const UObject* World, FName SoundName, FVector Location, ELDSAttenuation Attenuation, float Volume, float Pitch)
{
	UWorld* W = nullptr;
	if (!Usable(World, W)) return nullptr;
	USoundBase* S = LoadSfx(SoundName);
	if (!S) return nullptr;
	USoundAttenuation* Att = Attenuation == ELDSAttenuation::UI ? nullptr : LoadAttenuation(Attenuation);
	if (Attenuation == ELDSAttenuation::UI)
	{
		return UGameplayStatics::SpawnSound2D(W, S, Jitter(Volume, 0.05f), Jitter(Pitch, 0.04f));
	}
	return UGameplayStatics::SpawnSoundAtLocation(W, S, Location, FRotator::ZeroRotator, Jitter(Volume, 0.08f), Jitter(Pitch, 0.05f), 0.f, Att);
}

void ULDSSound::PlayGunshot(const UObject* World, ELDSGunFamily Family, FVector Location, float Volume)
{
	UWorld* W = nullptr;
	if (!Usable(World, W)) return;
	const FGunRow& Row = GunRow(Family);
	USoundBase* S = LoadSfx(FName(Row.Name));
	if (!S) return;
	UGameplayStatics::PlaySoundAtLocation(W, S, Location, FRotator::ZeroRotator, Jitter(Row.Volume * Volume, 0.08f), Jitter(Row.Pitch, 0.04f), 0.f, LoadAttenuation(ELDSAttenuation::GunFar));
}

void ULDSSound::PlayGunshotById(const UObject* World, FName WeaponId, FVector Location, float Volume)
{
	PlayGunshot(World, FamilyFromWeaponId(WeaponId), Location, Volume);
}

void ULDSSound::PlayEnemySound(const UObject* World, ELDSEnemySound Type, ELDSEnemyEvent Event, FVector Location, float Volume)
{
	FName N = NAME_None;
	switch (Type)
	{
	case ELDSEnemySound::Zouave:
		switch (Event)
		{
		case ELDSEnemyEvent::Alert: N = "zouave_alert"; break;
		case ELDSEnemyEvent::Attack: N = FMath::RandBool() ? FName("zouave_growl") : FName("zouave_groan"); break;
		case ELDSEnemyEvent::Hurt: N = "zouave_hurt"; break;
		case ELDSEnemyEvent::Death: N = "zouave_death"; break;
		case ELDSEnemyEvent::Rise: N = "enemy_rise"; break;
		default: N = "zouave_groan"; break;
		}
		break;
	case ELDSEnemySound::Wolf:
		switch (Event)
		{
		case ELDSEnemyEvent::Alert: N = "wolf_growl"; break;
		case ELDSEnemyEvent::Attack: N = FMath::RandBool() ? FName("wolf_snarl") : FName("wolf_bark"); break;
		case ELDSEnemyEvent::Hurt: N = "wolf_hurt"; break;
		case ELDSEnemyEvent::Death: N = "wolf_death"; break;
		case ELDSEnemyEvent::Rise: N = "enemy_rise"; break;
		case ELDSEnemyEvent::Howl: N = "wolf_howl"; break;
		}
		break;
	case ELDSEnemySound::Craftsman:
		switch (Event)
		{
		case ELDSEnemyEvent::Alert: N = "craftsman_groan"; break;
		case ELDSEnemyEvent::Attack: N = FMath::RandBool() ? FName("craftsman_lash") : FName("craftsman_wrap"); break;
		case ELDSEnemyEvent::Hurt: N = "craftsman_hurt"; break;
		case ELDSEnemyEvent::Death: N = "craftsman_death"; break;
		case ELDSEnemyEvent::Rise: N = "enemy_rise"; break;
		default: N = "craftsman_groan"; break;
		}
		break;
	case ELDSEnemySound::Ruffian:
		switch (Event)
		{
		case ELDSEnemyEvent::Alert: case ELDSEnemyEvent::Howl: N = "ruffian_roar"; break;
		case ELDSEnemyEvent::Attack: N = "ruffian_slam"; break;
		case ELDSEnemyEvent::Hurt: N = "ruffian_hurt"; break;
		case ELDSEnemyEvent::Death: N = "ruffian_death"; break;
		case ELDSEnemyEvent::Rise: N = "enemy_rise"; break;
		}
		break;
	case ELDSEnemySound::Bee:
		N = "bee_buzz";
		break;
	}
	PlayNamedAtLocation(World, N, Location, ELDSAttenuation::Enemy, Volume, 1.f);
}

void ULDSSound::PlayWeaponEvent(const UObject* World, ELDSWeaponEvent Event, FVector Location, float Volume)
{
	FName N;
	switch (Event)
	{
	case ELDSWeaponEvent::MagOut: N = "reload_magout"; break;
	case ELDSWeaponEvent::MagIn: N = "reload_magin"; break;
	case ELDSWeaponEvent::Rack: N = "reload_rack"; break;
	case ELDSWeaponEvent::ShellIn: N = "reload_shell"; break;
	case ELDSWeaponEvent::DryFire: N = "dry_fire"; break;
	case ELDSWeaponEvent::MeleeSwish: N = "melee_swish"; break;
	case ELDSWeaponEvent::MeleeSwishHeavy: N = "melee_swish_heavy"; break;
	case ELDSWeaponEvent::MeleeHit: N = "melee_hit"; break;
	case ELDSWeaponEvent::MeleeHitHeavy: N = "melee_hit_heavy"; break;
	case ELDSWeaponEvent::MeleeHitMetal: N = "melee_hit_metal"; break;
	}
	PlayNamedAtLocation(World, N, Location, ELDSAttenuation::GunNear, Volume, 1.f);
}

void ULDSSound::PlayFootstep(const UObject* World, ELDSSurface Surface, FVector Location, bool bRunning)
{
	const FName N = Surface == ELDSSurface::Wood ? Pick(TEXT("step_wood"), 3) : Pick(TEXT("step_dirt"), 3);
	PlayNamedAtLocation(World, N, Location, ELDSAttenuation::Footstep, bRunning ? 1.f : 0.65f, bRunning ? 1.05f : 0.95f);
}

void ULDSSound::PlayUI(const UObject* World, FName Name, float Volume)
{
	static const TMap<FName, FName> Alias = {
		{ "click", "ui_click" }, { "wave", "ui_wave" }, { "hit", "hit_marker" }, { "headshot", "headshot" }, { "kill", "kill_confirm" },
		{ "deny", "deny" }, { "purchase", "purchase" }, { "perk", "perk_drink" }, { "mystery", "mystery_box" }, { "chime", "chime_up" },
		{ "win", "chime_win" }, { "hurt", "player_hurt" }, { "hurt_low", "player_hurt_low" }, { "death", "player_death" },
	};
	const FName* A = Alias.Find(FName(*Name.ToString().ToLower()));
	PlayNamedAtLocation(World, A ? *A : Name, FVector::ZeroVector, ELDSAttenuation::UI, Volume, 1.f);
}

UAudioComponent* ULDSSound::StartLoopAttached(USceneComponent* AttachTo, FName SoundName, ELDSAttenuation Attenuation, float Volume, float FadeInTime)
{
	if (!AttachTo) return nullptr;
	UWorld* W = nullptr;
	if (!Usable(AttachTo, W)) return nullptr;
	USoundBase* S = LoadSfx(SoundName);
	if (!S) return nullptr;
	return UGameplayStatics::SpawnSoundAttached(S, AttachTo, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, Volume, 1.f, 0.f, LoadAttenuation(Attenuation), nullptr, true);
}

void ULDSSound::SetBusVolume(const UObject* World, ELDSAudioBus Bus, float Volume, float FadeTime)
{
	UWorld* W = nullptr;
	if (!Usable(World, W)) return;
	USoundMix* Mix = Cast<USoundMix>(Cache().Get(TEXT("/Game/Audio/Control/SM_Default.SM_Default"), "SM_Default"));
	USoundClass* Class = Cast<USoundClass>(Cache().Get(BusClassPath(Bus), FName(BusClassPath(Bus))));
	if (!Mix || !Class) return;
	UGameplayStatics::SetSoundMixClassOverride(W, Mix, Class, Volume, 1.f, FadeTime, true);
}
