#include "Modes/LDSExploreDirector.h"

#include "Atmosphere/LDSAtmosphereDirector.h"
#include "Audio/LDSSound.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Modes/LDSDegreeStone.h"
#include "Modes/LDSModeDirector.h"
#include "Progression/LDSProgressionSubsystem.h"
#include "UI/LDSHUDSubsystem.h"
#include "Weapons/LDSViewModelComponent.h"
#include "Weapons/LDSWeaponComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSExplore, Log, All);

namespace
{
	// src/layout.json, the 33 `tablet` objects with `deg`: browser (x, z) metres -> UE (X, Y) cm, and the browser's `rot` (degrees, the stone faces
	// (sin rot, cos rot) in (x, z): towards the stone before it, so the walker arriving reads its face).
	struct FStoneSpot { float X, Y; int32 Rot; };
	const FStoneSpot Spots[33] = {
		{-983.8f, -1710.9f, 162}, {-1172.3f, -1143.7f, 162}, {-1191.5f, -546.2f, 178}, {-1037.0f, 31.2f, 195}, {-719.7f, 537.6f, 212}, {-265.5f, 926.0f, 229},
		{285.2f, 1157.9f, 247}, {880.6f, 1207.7f, 265}, {1461.3f, 1067.2f, 284}, {1965.9f, 747.4f, 302}, {2337.4f, 279.7f, 322}, {2530.7f, -285.4f, 341},
		{2518.7f, -882.5f, 1}, {2298.1f, -1437.3f, 22}, {1893.1f, -1875.9f, 43}, {1355.1f, -2134.4f, 64}, {759.4f, -2170.2f, 87}, {196.9f, -1971.6f, 109},
		{-238.9f, -1564.4f, 133}, {-467.1f, -1013.5f, 157}, {-437.8f, -418.2f, 183}, {-147.7f, 102.2f, 209}, {349.4f, 430.1f, 237}, {942.6f, 478.4f, 265},
		{1479.0f, 221.7f, 296}, {1797.7f, -279.8f, 328}, {1780.6f, -873.0f, 2}, {1413.4f, -1338.0f, 38}, {834.6f, -1458.7f, 78}, {337.6f, -1142.4f, 122},
		{264.9f, -561.3f, 173}, {727.1f, -213.9f, 233}, {1130.1f, -592.4f, 313},
	};

	// BODIES (main.js ~3067) and the degrees each holds (DEGREES[i][2]).
	const TCHAR* BodyNames[6] = { TEXT("Blue Lodge"), TEXT("Lodge of Perfection"), TEXT("Chapter of Rose Croix"), TEXT("Council of Kadosh"), TEXT("Consistory"), TEXT("Supreme Council") };
	const char* BodyHex[6] = { "6ea8ff", "e8c964", "ff7a8c", "d8d8e2", "c79bff", "ffffff" };
	int32 BodyOf(int32 N)
	{
		if (N <= 3) { return 0; }
		if (N <= 14) { return 1; }
		if (N <= 18) { return 2; }
		if (N <= 30) { return 3; }
		if (N <= 32) { return 4; }
		return 5;
	}
	int32 BodyLast(int32 Body)
	{
		static const int32 Last[6] = { 3, 14, 18, 30, 32, 33 };
		return Last[Body];
	}

	// The scenic walks (src/studies.js `studies`): browser metres and radians. The view's forward is (-sin yaw, -cos yaw) in (x, z).
	struct FStudy { const TCHAR* Key; float X, Z, Yaw, Pitch; const TCHAR* Preset; const TCHAR* Title; const TCHAR* Sub; };
	const FStudy Studies[3] = {
		{ TEXT("woods"), 11.f, -0.8f, 1.32f, 0.225f, TEXT("Golden"), TEXT("Bentley Branch"), TEXT("Golden hour") },
		{ TEXT("town"), 417.f, 15.f, -0.32f, 0.14f, TEXT("Night"), TEXT("Chapmanville Hospital"), TEXT("Nightfall  \u00B7  1863") },
		{ TEXT("river"), 427.f, -60.f, -0.81f, -0.09f, TEXT("Dawn"), TEXT("The Guyandotte"), TEXT("First light at the landing") },
	};
	const FStudy& StudyFor(ELDSWalkStudy S) { return Studies[FMath::Clamp((int32)S - 1, 0, 2)]; }

	APawn* LocalPawn(const UWorld* W)
	{
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPawn() : nullptr;
	}
}

ALDSExploreDirector::ALDSExploreDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FString ALDSExploreDirector::WalkOptions(ELDSWalkStudy S)
{
	return FString::Printf(TEXT("mode=walk?study=%s"), StudyFor(S).Key);
}

ELDSWalkStudy ALDSExploreDirector::ParseStudy(const FString& Name)
{
	for (int32 i = 0; i < 3; ++i)
	{
		if (Name.Equals(Studies[i].Key, ESearchCase::IgnoreCase)) { return (ELDSWalkStudy)(i + 1); }
	}
	if (Name.Equals(TEXT("bentley"), ESearchCase::IgnoreCase)) { return ELDSWalkStudy::Woods; }
	if (Name.Equals(TEXT("hospital"), ESearchCase::IgnoreCase)) { return ELDSWalkStudy::Town; }
	return ELDSWalkStudy::None;
}

void ALDSExploreDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bArmsHidden && Reason != EEndPlayReason::LevelTransition && Reason != EEndPlayReason::EndPlayInEditor) { HideArms(false); }
	if (bSynced && Reason != EEndPlayReason::LevelTransition && Reason != EEndPlayReason::EndPlayInEditor) { SyncPlayers(true); }
	ClearStones();
	Super::EndPlay(Reason);
}

void ALDSExploreDirector::Say(const FString& Title, const FString& Sub, float Secs) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ULDSHUDSubsystem::ShowCaption(It->Get(), FText::FromString(Title), FText::FromString(Sub), Secs, false);
	}
	UE_LOG(LogLDSExplore, Log, TEXT("caption: %s | %s (%.1fs)"), *Title, *Sub, Secs);
}

void ALDSExploreDirector::At(float DelaySecs, TFunction<void()> Fn)
{
	FScheduled S;
	S.At = GetWorld()->GetTimeSeconds() + DelaySecs;
	S.Fn = MoveTemp(Fn);
	Schedule.Add(MoveTemp(S));
}

void ALDSExploreDirector::SetPreset(FName Name, float Blend)
{
	if (!bAtmosphere || !GetWorld()) { return; }
	if (ULDSAtmosphereSubsystem* Sub = GetWorld()->GetSubsystem<ULDSAtmosphereSubsystem>())
	{
		if (ALDSAtmosphereDirector* A = Sub->GetDirector()) { A->SetPreset(Name, Blend); }
	}
}

int32 ALDSExploreDirector::GetNextStone() const
{
	for (const ALDSDegreeStone* S : Stones)
	{
		if (S && !S->IsLit()) { return S->GetNumber(); }
	}
	return 0;
}

// ---- the ground ------------------------------------------------------------------------------------------------------------

bool ALDSExploreDirector::GroundAt(const FVector2D& XY, float NearZ, FVector& Out, bool bInterior) const
{
	TArray<FHitResult> Hits;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSModeGround), false);
	if (APawn* P = LocalPawn(GetWorld())) { Params.AddIgnoredActor(P); }
	GetWorld()->LineTraceMultiByChannel(Hits, FVector(XY.X, XY.Y, NearZ + 40000.f), FVector(XY.X, XY.Y, NearZ - 30000.f), ECC_WorldStatic, Params);
	const FHitResult* Land = nullptr;
	for (const FHitResult& H : Hits)
	{
		if (Cast<ALandscapeProxy>(H.GetActor()) && H.ImpactNormal.Z > 0.5f) { Land = &H; break; }
	}
	const FHitResult* Best = Land;
	if (!Land || bInterior)
	{
		// The lowest upward face with headroom for a walker (inside a building the floor, in the open the ground).
		const float Floor = Land ? Land->ImpactPoint.Z - 20.f : -100000.f;
		const FHitResult* Pick = nullptr;
		for (int32 i = Hits.Num() - 1; i >= 0; --i)
		{
			const FHitResult& H = Hits[i];
			if (H.ImpactNormal.Z < 0.7f || H.ImpactPoint.Z < Floor) { continue; }
			const float Head = i > 0 ? Hits[i - 1].ImpactPoint.Z - H.ImpactPoint.Z : 100000.f;
			if (Head >= 220.f) { Pick = &H; break; }
		}
		if (Pick) { Best = Pick; }
		else if (!Best)
		{
			for (const FHitResult& H : Hits) { if (H.ImpactNormal.Z > 0.7f) { Best = &H; break; } }
		}
	}
	if (!Best) { return false; }
	Out = Best->ImpactPoint;
	return true;
}

void ALDSExploreDirector::Place(const FVector& Ground, float YawDeg, float PitchDeg)
{
	APawn* Pawn = LocalPawn(GetWorld());
	if (!Pawn) { return; }
	float Half = 90.f;
	if (const ACharacter* C = Cast<ACharacter>(Pawn)) { Half = C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }
	Pawn->TeleportTo(Ground + FVector(0.f, 0.f, Half + 8.f), FRotator(0.f, YawDeg, 0.f));
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetControlRotation(FRotator(PitchDeg, YawDeg, 0.f)); }
}

// ---- Explore ---------------------------------------------------------------------------------------------------------------

void ALDSExploreDirector::ClearStones()
{
	for (ALDSDegreeStone* S : Stones) { if (IsValid(S)) { S->Destroy(); } }
	Stones.Reset();
	if (Beacon) { Beacon->DestroyComponent(); Beacon = nullptr; }
	if (Flash) { Flash->DestroyComponent(); Flash = nullptr; }
	LitCount = 0;
}

void ALDSExploreDirector::BuildStones()
{
	ClearStones();
	const TArray<FLDSDegreeInfo> Degrees = ULDSProgressionSubsystem::GetAllDegrees();
	const float Z0 = LocalPawn(GetWorld()) ? LocalPawn(GetWorld())->GetActorLocation().Z : 0.f;
	for (int32 i = 0; i < 33; ++i)
	{
		FVector G;
		if (!GroundAt(FVector2D(Spots[i].X, Spots[i].Y), Z0, G))
		{
			UE_LOG(LogLDSExplore, Warning, TEXT("stone %d: no ground at (%.0f, %.0f)"), i + 1, Spots[i].X, Spots[i].Y);
			continue;
		}
		const float RotRad = FMath::DegreesToRadians((float)Spots[i].Rot);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(FMath::Cos(RotRad), FMath::Sin(RotRad)));   // front = (sin rot, cos rot) in (X, Y)
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ALDSDegreeStone* S = GetWorld()->SpawnActor<ALDSDegreeStone>(ALDSDegreeStone::StaticClass(), G, FRotator(0.f, Yaw, 0.f), P);
		if (!S) { continue; }
		const FLDSDegreeInfo* D = Degrees.IsValidIndex(i) ? &Degrees[i] : nullptr;
		S->Setup(i + 1, D ? D->Name.ToString() : FString(), D ? D->Motto.ToString() : FString(),
			FLinearColor::FromSRGBColor(FColor::FromHex(FString(BodyHex[BodyOf(i + 1)]))), i == 32 ? 208.f : 130.f);
		Stones.Add(S);
	}
	// the shaft over the next stone, and the flare where one is reached (the browser's beacon / flash: tall, soft, additive)
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Enemies/Rig/M_RigGlow.M_RigGlow"));
	auto MakeShaft = [&](TObjectPtr<UMaterialInstanceDynamic>& OutMid) -> UStaticMeshComponent*
	{
		if (!Cyl || !Glow) { return nullptr; }
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Cyl);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bReceivesDecals = false;
		C->SetRelativeScale3D(FVector(0.35f, 0.35f, 46.f));
		OutMid = UMaterialInstanceDynamic::Create(Glow, C);
		OutMid->SetScalarParameterValue(TEXT("FresnelAmount"), 0.f);
		C->SetMaterial(0, OutMid);
		C->SetupAttachment(GetRootComponent());
		C->RegisterComponent();
		C->SetVisibility(false);
		return C;
	};
	Beacon = MakeShaft(BeaconMid);
	Flash = MakeShaft(FlashMid);
	UE_LOG(LogLDSExplore, Log, TEXT("%d stones laid"), Stones.Num());
}

void ALDSExploreDirector::StartExplore()
{
	bExplore = true;
	Study = ELDSWalkStudy::None;
	Schedule.Reset();
	if (bArmsHidden) { HideArms(false); }
	BuildStones();
	LightStage = -1;
	ApplyJourneyLight();
	Say(TEXT("The woods"), TEXT("Walk with W A S D. Esc for the menu."), 4.f);
	At(4.4f, [this]()
	{
		if (LitCount == 0) { Say(TEXT("From darkness to light"), TEXT("Find the 1\u00B0 stone, under the shaft of light."), 5.f); }
	});
}

void ALDSExploreDirector::ApplyJourneyLight()
{
	// journeyLight(): 0 at the start (the dark woods), 1 when every stone is lit. Here in four steps: night, first light, day, golden.
	const int32 N = FMath::Max(1, Stones.Num());
	const int32 Stage = LitCount >= N ? 3 : (LitCount * 3 >= N * 2 ? 2 : (LitCount * 3 >= N ? 1 : 0));
	if (Stage == LightStage) { return; }
	const bool bFirst = LightStage < 0;
	LightStage = Stage;
	static const TCHAR* Presets[4] = { TEXT("Night"), TEXT("Dawn"), TEXT("Afternoon"), TEXT("Golden") };
	SetPreset(FName(Presets[Stage]), bFirst ? 0.2f : 9.f);
	// what glows must read in the new light (the auto exposure falls as the sky brightens)
	static const float Gains[4] = { 1.f, 3.f, 14.f, 22.f };
	Gain = Gains[Stage];
	for (ALDSDegreeStone* S : Stones) { if (S) { S->SetGain(Gain); } }
}

void ALDSExploreDirector::Attain(ALDSDegreeStone* S, bool bQuiet)
{
	if (!S || S->IsLit()) { return; }
	S->Light();
	++LitCount;
	const int32 N = S->GetNumber();
	const int32 Body = BodyOf(N);
	const bool bFirst = N == 1 || BodyOf(N - 1) != Body;
	FlashAt = GetWorld()->GetTimeSeconds();
	FlashPos = S->GetActorLocation();
	FlashColour = S->GetColour();
	ApplyJourneyLight();
	UE_LOG(LogLDSExplore, Log, TEXT("stone %d lit (%d / %d)"), N, LitCount, Stones.Num());
	if (bQuiet) { return; }
	// degreeNote: a pentatonic climb of bells
	static const int32 Pent[5] = { 0, 2, 4, 7, 9 };
	const int32 Idx = (N - 1) * 10 / 33;
	const float Semis = (float)(Pent[Idx % 5] + 12 * (Idx / 5));
	ULDSSound::PlayNamedAtLocation(this, TEXT("bell_toll"), FVector::ZeroVector, ELDSAttenuation::UI, 0.7f, FMath::Clamp(FMath::Pow(2.f, (Semis - 7.f) / 12.f), 0.5f, 2.6f));
	const FString Line = FString::Printf(TEXT("%s  %s"), *S->GetTitle(), *S->GetName2());
	if (LitCount >= Stones.Num())
	{
		At(0.9f, [this]() { ULDSSound::PlayNamedAtLocation(this, TEXT("bell_muster"), FVector::ZeroVector, ELDSAttenuation::UI, 0.8f, 0.8f); });
		At(1.6f, [this]() { ULDSSound::PlayUI(this, TEXT("win")); });
		Say(TEXT("The journey is complete"), TEXT("From darkness to light. Every stone on the path is lit."), 12.f);
	}
	else if (bFirst)
	{
		const int32 Last = BodyLast(Body);
		Say(BodyNames[Body], N == Last ? FString::Printf(TEXT("The %d\u00B0 degree"), N) : FString::Printf(TEXT("Degrees %d to %d"), N, Last), 3.4f);
		const FString Sub = S->GetMotto();
		At(3.6f, [this, Line, Sub]() { if (LitCount < Stones.Num()) { Say(Line, Sub, 7.f); } });
	}
	else
	{
		Say(Line, S->GetMotto(), 7.f);
	}
}

void ALDSExploreDirector::UpdateBeacon(double Now)
{
	const int32 Next = GetNextStone();
	ALDSDegreeStone* Target = nullptr;
	for (ALDSDegreeStone* S : Stones) { if (S && S->GetNumber() == Next) { Target = S; break; } }
	if (Beacon)
	{
		Beacon->SetVisibility(Target != nullptr);
		if (Target)
		{
			// a cylinder 100 cm across and 100 high, scaled to a shaft 46 m tall and 70 cm wide, standing on the stone
			Beacon->SetWorldLocation(Target->GetActorLocation() + FVector(0.f, 0.f, 2300.f));
			BeaconMid->SetVectorParameterValue(TEXT("Color"), Target->GetColour());
			BeaconMid->SetScalarParameterValue(TEXT("Intensity"), (0.011f + 0.004f * FMath::Sin((float)Now * 1.7f)) * Gain);
		}
	}
	if (Flash)
	{
		const float K = (float)((Now - FlashAt) / 3.5);
		if (K >= 0.f && K < 1.f)
		{
			Flash->SetVisibility(true);
			Flash->SetWorldLocation(FlashPos + FVector(0.f, 0.f, 2300.f));
			Flash->SetWorldScale3D(FVector(0.35f * (1.f + 5.f * K), 0.35f * (1.f + 5.f * K), 46.f));
			FlashMid->SetVectorParameterValue(TEXT("Color"), FlashColour);
			FlashMid->SetScalarParameterValue(TEXT("Intensity"), 0.06f * Gain * (1.f - K) * (1.f - K));
		}
		else { Flash->SetVisibility(false); }
	}
}

void ALDSExploreDirector::GoToStone(int32 N)
{
	for (ALDSDegreeStone* S : Stones)
	{
		if (S && S->GetNumber() == N)
		{
			const FVector F = S->GetActorForwardVector();
			const FVector At = S->GetActorLocation() + F * 260.f;
			FVector G = At;
			GroundAt(FVector2D(At.X, At.Y), S->GetActorLocation().Z, G);
			Place(G, (-F).Rotation().Yaw, 5.f);
			return;
		}
	}
}

void ALDSExploreDirector::LightFirst(int32 N)
{
	for (ALDSDegreeStone* S : Stones)
	{
		if (S && S->GetNumber() <= N && !S->IsLit()) { Attain(S, true); }
	}
}

// ---- Scenic walks ----------------------------------------------------------------------------------------------------------

void ALDSExploreDirector::StartWalk(ELDSWalkStudy InStudy)
{
	const FStudy& S = StudyFor(InStudy);
	Study = InStudy;
	bExplore = false;
	Schedule.Reset();
	ClearStones();
	// view: the browser's forward is (-sin yaw, -cos yaw) in (x, z) = (X, Y)
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(S.Yaw), -FMath::Sin(S.Yaw)));
	const float Pitch = FMath::RadiansToDegrees(S.Pitch);
	const float Z0 = LocalPawn(GetWorld()) ? LocalPawn(GetWorld())->GetActorLocation().Z : 0.f;
	FVector G;
	const bool bTown = InStudy != ELDSWalkStudy::Woods;
	if (GroundAt(FVector2D(S.X * 100.f, S.Z * 100.f), bTown ? 5000.f : Z0, G, bTown))
	{
		Place(G, Yaw, Pitch);
	}
	else
	{
		UE_LOG(LogLDSExplore, Warning, TEXT("walk %s: no ground at (%.0f, %.0f)"), S.Key, S.X * 100.f, S.Z * 100.f);
	}
	SetPreset(FName(S.Preset), 1.5f);
	HideArms(true);
	Say(S.Title, S.Sub, 3.f);
	UE_LOG(LogLDSExplore, Log, TEXT("walk %s at (%.0f, %.0f, %.0f) yaw %.1f pitch %.1f, preset %s"), S.Key, G.X, G.Y, G.Z, Yaw, Pitch, S.Preset);
}

void ALDSExploreDirector::HideArms(bool bHide)
{
	if (APawn* P = LocalPawn(GetWorld()))
	{
		if (ULDSViewModelComponent* VM = P->FindComponentByClass<ULDSViewModelComponent>())
		{
			// the view model shows and hides itself every tick (scoping, draws): stop it, then hide what hangs on it
			VM->SetComponentTickEnabled(!bHide);
			TArray<USceneComponent*> Kids;
			VM->GetChildrenComponents(true, Kids);
			for (USceneComponent* K : Kids) { K->SetVisibility(!bHide, false); }
			bArmsHidden = bHide;
		}
		// the arms, gun and mannequin meshes hang off the camera, not off the view model: hide every skeletal mesh but the body
		const ACharacter* Ch = Cast<ACharacter>(P);
		TArray<USkeletalMeshComponent*> Skels;
		P->GetComponents<USkeletalMeshComponent>(Skels);
		for (USkeletalMeshComponent* M : Skels)
		{
			if (M && (!Ch || M != Ch->GetMesh())) { M->SetVisibility(!bHide, true); }
		}
		bArmsHidden = bHide;
	}
}

void ALDSExploreDirector::SyncPlayers(bool bRestore)
{
	UWorld* W = GetWorld();
	if (!W) { return; }
	const bool bHide = !bRestore;
	const FText Counter = (bHide && bExplore && Stones.Num() > 0)
		? FText::FromString(FString::Printf(TEXT("%d / %d\u00B0"), LitCount, Stones.Num())) : FText::GetEmpty();
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC) { continue; }
		ULDSHUDSubsystem::SetCombatHudVisible(PC, !bHide);
		ULDSHUDSubsystem::SetCounter(PC, Counter);
		// the walks put the weapons away: no fire, aim or reload (Explore keeps them)
		if (APawn* Pawn = PC->GetPawn())
		{
			if (ULDSWeaponComponent* WC = Pawn->FindComponentByClass<ULDSWeaponComponent>())
			{
				WC->SetWeaponsSafe(bHide && Study != ELDSWalkStudy::None);
			}
		}
	}
	bSynced = bHide;
}

// ---- tick ------------------------------------------------------------------------------------------------------------------

void ALDSExploreDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < Schedule.Num();)
	{
		if (Schedule[i].At <= Now)
		{
			TFunction<void()> Fn = MoveTemp(Schedule[i].Fn);
			Schedule.RemoveAt(i);
			Fn();
		}
		else { ++i; }
	}
	if (Study != ELDSWalkStudy::None && !bArmsHidden && Now > ArmsAt)
	{
		ArmsAt = Now + 0.5;   // the pawn may not have its view model yet
		HideArms(true);
	}
	if ((bExplore || Study != ELDSWalkStudy::None) && Now > SyncAt)
	{
		SyncAt = Now + 0.25;
		SyncPlayers(false);
	}
	if (!bExplore || Stones.Num() == 0) { return; }
	UpdateBeacon(Now);
	APawn* Pawn = LocalPawn(GetWorld());
	if (!Pawn || Cast<APlayerController>(Pawn->GetController()) == nullptr) { return; }
	const FVector P = Pawn->GetActorLocation();
	const int32 Next = GetNextStone();
	for (ALDSDegreeStone* S : Stones)
	{
		if (!S || S->IsLit() || FVector::Dist2D(P, S->GetActorLocation()) > ReachCm) { continue; }
		if (S->GetNumber() != Next)
		{
			if (Now - WarnedAt > 6.0)
			{
				WarnedAt = Now;
				Say(FString::Printf(TEXT("%d\u00B0 is further along the path"), S->GetNumber()), FString::Printf(TEXT("First find the %d\u00B0 stone, under the shaft of light"), Next), 3.5f);
			}
			continue;
		}
		Attain(S, false);
		break;
	}
}

FString ALDSExploreDirector::Describe() const
{
	return FString::Printf(TEXT("explore=%d study=%d stones=%d lit=%d next=%d stage=%d"), bExplore, (int32)Study, Stones.Num(), LitCount, GetNextStone(), LightStage);
}

// ---- console: LDSMode ------------------------------------------------------------------------------------------------------

static FAutoConsoleCommandWithWorldAndArgs GModeCmd(
	TEXT("LDSMode"),
	TEXT("LDSMode rig | monsters | win | lose | again | explore | walk woods|town|river | stone N | lit N | stop | status  (the single-player modes)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) { return; }
		const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("status"));
		ALDSExploreDirector* E = nullptr;
		for (TActorIterator<ALDSExploreDirector> It(World); It; ++It) { E = *It; break; }
		auto Ensure = [&]() -> ALDSExploreDirector*
		{
			if (!E)
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				E = World->SpawnActor<ALDSExploreDirector>(ALDSExploreDirector::StaticClass(), FTransform::Identity, Params);
			}
			return E;
		};
		FString Line;
		if (Cmd == TEXT("explore") || Cmd == TEXT("walk"))
		{
			for (TActorIterator<ALDSModeDirector> It(World); It; ++It) { It->StopMatch(); }   // one game at a time
		}
		if (Cmd == TEXT("explore")) { Ensure()->StartExplore(); Line = E->Describe(); }
		else if (Cmd == TEXT("walk") && Args.Num() > 1)
		{
			const ELDSWalkStudy S = ALDSExploreDirector::ParseStudy(Args[1]);
			if (S == ELDSWalkStudy::None) { UE_LOG(LogLDSExplore, Warning, TEXT("LDSMode walk woods|town|river")); return; }
			Ensure()->StartWalk(S);
			Line = E->Describe();
		}
		else if (Cmd == TEXT("stone") && Args.Num() > 1 && E) { E->GoToStone(FCString::Atoi(*Args[1])); Line = E->Describe(); }
		else if (Cmd == TEXT("lit") && Args.Num() > 1 && E) { E->LightFirst(FCString::Atoi(*Args[1])); Line = E->Describe(); }
		else if (Cmd == TEXT("stop") && E) { E->Destroy(); Line = TEXT("explore director removed"); }
		else if (LDSModeDirectorCommand(Args, World, Line)) {}
		else if (Cmd == TEXT("status") && E) { Line = E->Describe(); }
		else { UE_LOG(LogLDSExplore, Warning, TEXT("[LDSMode] nothing to do: %s"), *Cmd); return; }
		UE_LOG(LogLDSExplore, Log, TEXT("[LDSMode] %s"), *Line);
	}));
