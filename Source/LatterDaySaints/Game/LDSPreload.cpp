#include "Game/LDSPreload.h"

#include "Audio/LDSSound.h"
#include "Engine/AssetManager.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Containers/Ticker.h"
#include "Enemies/LDSEnemy.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "Weapons/LDSWeaponTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSPreload, Log, All);

static TAutoConsoleVariable<int32> CVarPreload(TEXT("lds.Preload"), 1, TEXT("1: load view models, enemy animations and sound effects in the background when a game world starts."));
static const TCHAR* GViewModelRoot = TEXT("/Game/Imported/BrowserGame/Viewmodels");
static const int32 SoundsPerFrame = 3;

bool ULDSPreloadSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer && !IsRunningCommandlet() && CVarPreload.GetValueOnGameThread() != 0;
}

void ULDSPreloadSubsystem::CollectViewModels(TArray<FSoftObjectPath>& Out)
{
	UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Weapons.DT_Weapons"));
	if (!Table)
	{
		return;
	}
	IAssetRegistry& Registry = *IAssetRegistry::Get();
	TSet<FName> Seen;
	Table->ForeachRow<FLDSWeaponRow>(TEXT("LDSPreload"), [&](const FName&, const FLDSWeaponRow& Row)
	{
		if (Row.ViewModel.IsNone() || Seen.Contains(Row.ViewModel))
		{
			return;
		}
		Seen.Add(Row.ViewModel);
		const FString VM = Row.ViewModel.ToString();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*FString::Printf(TEXT("%s/%s/%s/SkeletalMeshes"), GViewModelRoot, *VM, *VM)), Assets, false);
		for (const FAssetData& A : Assets)
		{
			// the meshes and the animations; textures and materials come in as dependencies
			const FName Class = A.AssetClassPath.GetAssetName();
			if (Class == TEXT("SkeletalMesh") || Class == TEXT("AnimSequence"))
			{
				Out.Add(A.GetSoftObjectPath());
			}
		}
	});
}

void ULDSPreloadSubsystem::CollectEnemies(TArray<FSoftObjectPath>& Out)
{
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(ALDSEnemy::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)
			|| Class->GetName().StartsWith(TEXT("SKEL_")) || Class->GetName().StartsWith(TEXT("REINST_")))
		{
			continue;
		}
		const UObject* CDO = Class->GetDefaultObject();
		for (TFieldIterator<FProperty> P(Class); P; ++P)
		{
			if (const FSoftObjectProperty* Soft = CastField<FSoftObjectProperty>(*P))
			{
				const FSoftObjectPath Path = Soft->GetPropertyValue_InContainer(CDO).ToSoftObjectPath();
				if (!Path.IsNull())
				{
					Out.AddUnique(Path);
				}
			}
			else if (const FArrayProperty* Arr = CastField<FArrayProperty>(*P))
			{
				if (const FSoftObjectProperty* Inner = CastField<FSoftObjectProperty>(Arr->Inner))
				{
					FScriptArrayHelper Helper(Arr, Arr->ContainerPtrToValuePtr<void>(CDO));
					for (int32 i = 0; i < Helper.Num(); ++i)
					{
						const FSoftObjectPath Path = Inner->GetPropertyValue(Helper.GetRawPtr(i)).ToSoftObjectPath();
						if (!Path.IsNull())
						{
							Out.AddUnique(Path);
						}
					}
				}
			}
		}
	}
}

void ULDSPreloadSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	StartedAt = FPlatformTime::Seconds();

	TArray<FSoftObjectPath> Paths;
	CollectViewModels(Paths);
	const int32 ViewModelAssets = Paths.Num();
	CollectEnemies(Paths);
	AssetsRequested = Paths.Num();
	if (Paths.Num() > 0)
	{
		Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			UE_LOG(LogLDSPreload, Log, TEXT("assets resident after %.2fs"), FPlatformTime::Seconds() - StartedAt);
		}), FStreamableManager::AsyncLoadHighPriority);
	}

	IAssetRegistry& Registry = *IAssetRegistry::Get();
	TArray<FAssetData> Sounds;
	Registry.GetAssetsByPath(TEXT("/Game/Audio/SFX"), Sounds, true);
	for (const FAssetData& A : Sounds)
	{
		SoundQueue.Add(A.AssetName);
	}
	SoundsTotal = SoundQueue.Num();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULDSPreloadSubsystem::TickSounds), 0.f);
	UE_LOG(LogLDSPreload, Log, TEXT("requested %d view model assets, %d enemy assets, %d sounds"), ViewModelAssets, AssetsRequested - ViewModelAssets, SoundsTotal);
}

bool ULDSPreloadSubsystem::TickSounds(float)
{
	for (int32 i = 0; i < SoundsPerFrame && SoundQueue.Num() > 0; ++i)
	{
		ULDSSound::LoadSfx(SoundQueue.Pop(EAllowShrinking::No));
	}
	return SoundQueue.Num() > 0;   // false removes the ticker
}

void ULDSPreloadSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (Handle.IsValid())
	{
		Handle->ReleaseHandle();
		Handle.Reset();
	}
	Super::Deinitialize();
}

FString ULDSPreloadSubsystem::Describe() const
{
	return FString::Printf(TEXT("assets %d requested, %s; sounds %d of %d warmed"), AssetsRequested,
		Handle.IsValid() && Handle->HasLoadCompleted() ? TEXT("all resident") : TEXT("still loading"), SoundsTotal - SoundQueue.Num(), SoundsTotal);
}

static FAutoConsoleCommandWithWorld GPreloadStatus(TEXT("LDSPreload"), TEXT("LDSPreload: what the background preloader holds."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		const ULDSPreloadSubsystem* Sub = World ? World->GetSubsystem<ULDSPreloadSubsystem>() : nullptr;
		UE_LOG(LogLDSPreload, Display, TEXT("LDSPreload: %s"), Sub ? *Sub->Describe() : TEXT("not running in this world"));
	}));
