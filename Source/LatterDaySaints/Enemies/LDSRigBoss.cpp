#include "Enemies/LDSRigBoss.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "AIController.h"
#include "Audio/LDSSound.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/SlateFontInfo.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* RigMeshPath = TEXT("/Game/Imported/BrowserGame/Scan/rig/rig/StaticMeshes/rig.rig");
	const TCHAR* GlowMatPath = TEXT("/Game/Enemies/Rig/M_RigGlow.M_RigGlow");
	const TCHAR* RingMatPath = TEXT("/Game/Enemies/Rig/M_RigRing.M_RigRing");
	constexpr float CapsuleHalfHeight = 160.f;
	constexpr float CapsuleRadius = 200.f;

	void SetFx(UMaterialInstanceDynamic* Mid, const FLinearColor& Colour, float Intensity)
	{
		if (Mid)
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Colour);
			Mid->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		}
	}
}

// ------------------------------------------------------------------------------------------------ eye

UBodySetup* ULDSRigEyeComponent::GetBodySetup()
{
	UBodySetup* Setup = Super::GetBodySetup();
	if (Setup && Setup->BoneName != TEXT("eye"))
	{
		Setup->BoneName = TEXT("eye");   // HitZoneFromBone: contains "eye" -> HitZone.WeakPoint
	}
	return Setup;
}

// ------------------------------------------------------------------------------------------ boss bar

class SLDSRigBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSRigBar) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ALDSRigBoss>, Boss)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Boss = Args._Boss;
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 20);
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
		ChildSlot
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 70.f, 0.f, 0.f)
			.Visibility(this, &SLDSRigBar::BarVisibility)
			[
				SNew(SBox).WidthOverride(Width)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock).Font(Font).ColorAndOpacity(FLinearColor(0.95f, 0.89f, 0.76f))
							.ShadowOffset(FVector2D(1.5f, 1.5f)).Text(this, &SLDSRigBar::Title)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
					[
						SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.03f, 0.02f, 0.02f, 0.85f)).Padding(3.f)
						[
							SNew(SBox).HeightOverride(14.f).HAlign(HAlign_Left)
							[
								SNew(SBox).WidthOverride(this, &SLDSRigBar::FillWidth)
								[
									SNew(SBorder).BorderImage(White).BorderBackgroundColor(this, &SLDSRigBar::FillColour)
								]
							]
						]
					]
				]
			]
		];
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
		int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		LastPaint = FPlatformTime::Seconds();
		return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Out, LayerId, Style, bParentEnabled);
	}
	double SecondsSincePaint() const { return FPlatformTime::Seconds() - LastPaint; }

private:
	static constexpr float Width = 560.f;
	mutable double LastPaint = FPlatformTime::Seconds();

	EVisibility BarVisibility() const
	{
		const ALDSRigBoss* B = Boss.Get();
		return B && !B->IsDead() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	}
	FOptionalSize FillWidth() const
	{
		const ALDSRigBoss* B = Boss.Get();
		return FOptionalSize((Width - 6.f) * (B ? B->GetHealthFraction() : 0.f));
	}
	FSlateColor FillColour() const
	{
		const ALDSRigBoss* B = Boss.Get();
		return B && B->IsFrenzied() ? FLinearColor(1.f, 0.35f, 0.08f) : FLinearColor(0.72f, 0.14f, 0.1f);
	}
	FText Title() const
	{
		const ALDSRigBoss* B = Boss.Get();
		return B && B->IsFrenzied() ? FText::FromString(TEXT("THE RIG  -  FRENZIED")) : FText::FromString(TEXT("THE RIG"));
	}

	TWeakObjectPtr<ALDSRigBoss> Boss;
};

// ------------------------------------------------------------------------------------------------ boss

ALDSRigBoss::ALDSRigBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;

	BaseHealth = 2600.f;     // browser MOBS.rig.hp
	BaseSpeed = 120.f;       // 1.2 m/s
	KillBounty = 600.f;

	// Strip the zouave.
	if (USkeletalMeshComponent* Body = GetMesh())
	{
		Body->SetSkeletalMesh(nullptr);
		Body->SetVisibility(false);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (Hat)
	{
		Hat->SetSkeletalMesh(nullptr);
		Hat->SetVisibility(false);
	}
	AnimRise = AnimIdle = AnimRun = AnimAim = AnimFire = AnimStab = AnimHit = AnimDeathA = AnimDeathB = nullptr;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);
	Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DefaultLandMovementMode = MOVE_Flying;
	Move->GravityScale = 0.f;
	Move->MaxFlySpeed = BaseSpeed;

	Hull = CreateDefaultSubobject<USceneComponent>(TEXT("Hull"));
	Hull->SetupAttachment(RootComponent);
	Hull->SetRelativeLocation(FVector(0.f, 0.f, -CapsuleHalfHeight + HoverHeight));

	RigMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RigMesh"));
	RigMesh->SetupAttachment(Hull);
	RigMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RigMesh->SetCastShadow(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ScanMesh(RigMeshPath);
	if (ScanMesh.Succeeded())
	{
		RigMesh->SetStaticMesh(ScanMesh.Object);
	}

	auto ShootOnly = [](UPrimitiveComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionObjectType(ECC_Pawn);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
	};

	// Everything but the eyes is armour: the shot lands on a body with no bone name, which reads as chest.
	Armour = CreateDefaultSubobject<UBoxComponent>(TEXT("Armour"));
	Armour->SetupAttachment(Hull);
	Armour->InitBoxExtent(ArmourExtent);
	Armour->SetRelativeLocation(ArmourCentre);
	ShootOnly(Armour);

	EyeL = CreateDefaultSubobject<ULDSRigEyeComponent>(TEXT("eye_l"));   // the names are the fireball sockets
	EyeR = CreateDefaultSubobject<ULDSRigEyeComponent>(TEXT("eye_r"));
	for (ULDSRigEyeComponent* Eye : { EyeL.Get(), EyeR.Get() })
	{
		Eye->SetupAttachment(Hull);
		Eye->InitSphereRadius(EyeRadius);
		ShootOnly(Eye);
	}
	EyeL->SetRelativeLocation(EyeLeft);
	EyeR->SetRelativeLocation(EyeRight);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Sphere.Succeeded()) { SphereMesh = Sphere.Object; }
	if (Plane.Succeeded()) { PlaneMesh = Plane.Object; }
	if (Cylinder.Succeeded()) { CylinderMesh = Cylinder.Object; }

	auto MakeGlow = [this](const TCHAR* Name, UStaticMesh* Shape, USceneComponent* Parent)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Shape);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bReceivesDecals = false;
		return C;
	};
	EyeCoreL = MakeGlow(TEXT("EyeCoreL"), SphereMesh, EyeL);
	EyeCoreR = MakeGlow(TEXT("EyeCoreR"), SphereMesh, EyeR);
	EyeRingL = MakeGlow(TEXT("EyeRingL"), PlaneMesh, EyeL);
	EyeRingR = MakeGlow(TEXT("EyeRingR"), PlaneMesh, EyeR);
	EyeCoreL->SetRelativeScale3D(FVector(EyeRadius * 2.f * 0.32f / 100.f));
	EyeCoreR->SetRelativeScale3D(FVector(EyeRadius * 2.f * 0.32f / 100.f));
	for (UStaticMeshComponent* Ring : { EyeRingL.Get(), EyeRingR.Get() })
	{
		Ring->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));   // plane normal -> actor forward
		Ring->SetRelativeScale3D(FVector(EyeRadius * 2.6f / 100.f));
	}

	EyeLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EyeLight"));
	EyeLight->SetupAttachment(Hull);
	EyeLight->SetRelativeLocation((EyeLeft + EyeRight) * 0.5f + FVector(120.f, 0.f, 0.f));
	EyeLight->SetLightColor(FLinearColor(1.f, 0.2f, 0.08f));
	EyeLight->SetIntensityUnits(ELightUnits::Candelas);
	EyeLight->SetIntensity(2000.f);
	EyeLight->SetAttenuationRadius(1100.f);
	EyeLight->SetCastShadows(false);

	Attacks = CreateDefaultSubobject<ULDSRigAttackComponent>(TEXT("RigAttacks"));
}

void ALDSRigBoss::BeginPlay()
{
	// x(1 + 0.6 per extra player), before the base class writes the health attribute.
	const int32 Players = GetWorld() ? FMath::Max(1, GetWorld()->GetNumPlayerControllers()) : 1;
	BaseHealth = 2600.f * (1.f + PlayerHealthBonus * (Players - 1));

	Super::BeginPlay();

	if (HasAuthority() && AbilitySystem)
	{
		AbilitySystem->AddLooseGameplayTag(LDSTags::State_Armoured);   // only HitZone.WeakPoint gets through
		OnEnemyDied.AddUObject(this, &ALDSRigBoss::HandleRigDied);
	}

	// Fit the scan: BodyWidth across, sitting on the hull origin.
	if (const UStaticMesh* Scan = RigMesh->GetStaticMesh())
	{
		const FBoxSphereBounds B = Scan->GetBounds();
		const float Widest = FMath::Max(B.BoxExtent.X, B.BoxExtent.Y) * 2.f;
		const float Scale = Widest > KINDA_SMALL_NUMBER ? BodyWidth / Widest : 1.f;
		const FRotator Yaw(0.f, MeshYaw, 0.f);
		const FVector Centre = Yaw.RotateVector(B.Origin * Scale);
		RigMesh->SetRelativeRotation(Yaw);
		RigMesh->SetRelativeScale3D(FVector(Scale));
		RigMesh->SetRelativeLocation(FVector(-Centre.X, -Centre.Y, -(B.Origin.Z - B.BoxExtent.Z) * Scale));
	}

	EyeL->SetRelativeLocation(EyeLeft);
	EyeR->SetRelativeLocation(EyeRight);
	EyeL->SetSphereRadius(EyeRadius);
	EyeR->SetSphereRadius(EyeRadius);
	Armour->SetBoxExtent(ArmourExtent);
	Armour->SetRelativeLocation(ArmourCentre);
	EyeLight->SetRelativeLocation((EyeLeft + EyeRight) * 0.5f + FVector(120.f, 0.f, 0.f));

	GlowMat = LoadObject<UMaterialInterface>(nullptr, GlowMatPath);
	RingMat = LoadObject<UMaterialInterface>(nullptr, RingMatPath);
	if (GlowMat)
	{
		EyeCoreMid = UMaterialInstanceDynamic::Create(GlowMat, this);
		EyeCoreL->SetMaterial(0, EyeCoreMid);
		EyeCoreR->SetMaterial(0, EyeCoreMid);
		TintMid = UMaterialInstanceDynamic::Create(GlowMat, this);
		TintMid->SetScalarParameterValue(TEXT("FresnelAmount"), 0.6f);
		SetFx(TintMid, FLinearColor(1.f, 0.12f, 0.03f), 0.f);
		RigMesh->SetOverlayMaterial(TintMid);
	}
	if (RingMat)
	{
		EyeRingMid = UMaterialInstanceDynamic::Create(RingMat, this);
		EyeRingMid->SetScalarParameterValue(TEXT("RingRadius"), 0.42f);
		EyeRingMid->SetScalarParameterValue(TEXT("Width"), 0.07f);
		EyeRingMid->SetScalarParameterValue(TEXT("Fill"), 0.25f);
		EyeRingL->SetMaterial(0, EyeRingMid);
		EyeRingR->SetMaterial(0, EyeRingMid);
	}

	if (HasAuthority())
	{
		Attacks->OnAttackStarted.AddDynamic(this, &ALDSRigBoss::OnAttackStarted);
		Attacks->OnStrikeMarked.AddDynamic(this, &ALDSRigBoss::OnStrikeMarked);
	}
	AddBossBar();
	ULDSSound::PlayNamedAtLocation(this, TEXT("bell_deep"), GetActorLocation(), ELDSAttenuation::GunFar);   // it wakes
}

void ALDSRigBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveBossBar();
	for (FRingFx& R : Rings)
	{
		if (R.Disc.IsValid()) { R.Disc->DestroyComponent(); }
		if (R.Beam.IsValid()) { R.Beam->DestroyComponent(); }
	}
	for (FBlast& Bl : Blasts)
	{
		if (Bl.Ball.IsValid()) { Bl.Ball->DestroyComponent(); }
	}
	Rings.Reset();
	Blasts.Reset();
	Super::EndPlay(Reason);
}

float ALDSRigBoss::GetHealthFraction() const
{
	if (!AbilitySystem)
	{
		return 0.f;
	}
	const float Max = AbilitySystem->GetNumericAttribute(ULDSAttributeSet::GetMaxHealthAttribute());
	return Max > 0.f ? FMath::Clamp(AbilitySystem->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute()) / Max, 0.f, 1.f) : 0.f;
}

bool ALDSRigBoss::IsFrenzied() const
{
	return Attacks && !IsDead() && GetHealthFraction() < Attacks->FrenzyHealthFraction;
}

void ALDSRigBoss::SetHealthFraction(float Fraction)
{
	if (HasAuthority() && AbilitySystem)
	{
		const float Max = AbilitySystem->GetNumericAttribute(ULDSAttributeSet::GetMaxHealthAttribute());
		AbilitySystem->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), Max * Fraction);
	}
}

// ---------------------------------------------------------------------------------------- movement

APawn* ALDSRigBoss::NearestPlayer() const
{
	APawn* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr;
		if (!P)
		{
			continue;
		}
		const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(P);
		if (ASC && ASC->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute()) <= 0.f)
		{
			continue;
		}
		const float D = FVector::DistSquared(P->GetActorLocation(), GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = P;
		}
	}
	return Best;
}

float ALDSRigBoss::GroundZ(const FVector& At, float Fallback) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSRigGround), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 1500.f), At - FVector(0.f, 0.f, 4000.f), ECC_WorldStatic, Params))
	{
		return Hit.ImpactPoint.Z;
	}
	return Fallback;
}

void ALDSRigBoss::ServerMove(float DeltaSeconds)
{
	const APawn* Target = NearestPlayer();
	FVector Pos = GetActorLocation();
	FRotator Rot = GetActorRotation();
	if (Target)
	{
		FVector To = Target->GetActorLocation() - Pos;
		To.Z = 0.f;
		const float Dist = To.Size();
		if (Dist > 1.f)
		{
			const float WantYaw = To.Rotation().Yaw;
			Rot.Yaw = FMath::FixedTurn(Rot.Yaw, WantYaw, TurnRate * DeltaSeconds);
			if (Dist > StopDistance)
			{
				const float Speed = BaseSpeed * (IsFrenzied() ? 1.25f : 1.f);
				Pos += To / Dist * FMath::Min(Speed * DeltaSeconds, Dist - StopDistance);
			}
		}
	}
	// Hold the hover height over whatever the ground does.
	const float Ground = GroundZ(Pos, Pos.Z - CapsuleHalfHeight);
	Pos.Z = FMath::FInterpTo(Pos.Z, Ground + CapsuleHalfHeight, DeltaSeconds, 3.f);
	SetActorLocationAndRotation(Pos, Rot, false);
}

void ALDSRigBoss::Tick(float DeltaSeconds)
{
	AActor::Tick(DeltaSeconds);   // not ALDSEnemy::Tick: that is the zouave's musket AI
	const float Now = GetWorld()->GetTimeSeconds();
	// B-026: the bar was missing once. Self-heal: while the Rig lives, a bar that has not painted for 1.5 s (never added, or dropped from
	// the viewport) is added again. Checked twice a second.
	if (!IsDead() && Now > BarCheckAt && GetNetMode() != NM_DedicatedServer)
	{
		BarCheckAt = Now + 0.5;
		if (!BossBar.IsValid()) { AddBossBar(); }
		else if (StaticCastSharedPtr<SLDSRigBar>(BossBar)->SecondsSincePaint() > 1.5)
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSRigBoss: boss bar was not painting, re-adding it"));
			RemoveBossBar();
			AddBossBar();
		}
	}
	if (HasAuthority() && !IsDead())
	{
		ServerMove(DeltaSeconds);
	}
	if (Hull)
	{
		Hull->SetRelativeLocation(FVector(0.f, 0.f, -CapsuleHalfHeight + HoverHeight + (IsDead() ? 0.f : FMath::Sin(Now * 1.3f) * 9.f)));
	}
	TickFx(Now, DeltaSeconds);
}

// --------------------------------------------------------------------------------------------- fx

UStaticMeshComponent* ALDSRigBoss::MakeFxMesh(UStaticMesh* Shape, UMaterialInterface* Mat, UMaterialInstanceDynamic*& OutMid)
{
	OutMid = nullptr;
	if (!Shape || !Mat)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Shape);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bReceivesDecals = false;
	OutMid = UMaterialInstanceDynamic::Create(Mat, this);
	C->SetMaterial(0, OutMid);
	C->RegisterComponent();
	return C;
}

void ALDSRigBoss::OnAttackStarted(ELDSRigAttack Attack)
{
	if (Attack == ELDSRigAttack::Shockwave)
	{
		MulticastSoundRing(GetActorLocation());
	}
}

void ALDSRigBoss::OnStrikeMarked(FVector Location, float WarningSeconds)
{
	MulticastStrikeMark(Location, WarningSeconds);
}

void ALDSRigBoss::MulticastSoundRing_Implementation(FVector Centre)
{
	SpawnRing(Centre - FVector(0.f, 0.f, CapsuleHalfHeight - 15.f), 0.f);
	ULDSSound::PlayNamedAtLocation(this, TEXT("bell_deep"), Centre, ELDSAttenuation::GunFar);
}

void ALDSRigBoss::MulticastStrikeMark_Implementation(FVector Location, float WarningSeconds)
{
	SpawnRing(Location, WarningSeconds);
}

void ALDSRigBoss::SpawnRing(const FVector& Centre, float Warning)
{
	FRingFx Fx;
	UMaterialInstanceDynamic* Mid = nullptr;
	Fx.Disc = MakeFxMesh(PlaneMesh, RingMat, Mid);
	Fx.Mid = Mid;
	if (!Fx.Disc.IsValid())
	{
		return;
	}
	Fx.Centre = Centre;
	Fx.Start = GetWorld()->GetTimeSeconds();
	Fx.Warning = Warning;
	if (Warning > 0.f)
	{
		UMaterialInstanceDynamic* BeamMid = nullptr;
		Fx.Beam = MakeFxMesh(CylinderMesh, GlowMat, BeamMid);
		Fx.BeamMid = BeamMid;
		if (BeamMid)
		{
			BeamMid->SetScalarParameterValue(TEXT("FresnelAmount"), 0.f);
		}
	}
	else
	{
		Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.5f, 0.83f, 1.f));
		Mid->SetScalarParameterValue(TEXT("Fill"), 0.f);
	}
	Rings.Add(MoveTemp(Fx));
}

void ALDSRigBoss::SpawnBlast(const FVector& Centre, float Delay, float Size, float Life, const FLinearColor& Colour)
{
	FBlast B;
	UMaterialInstanceDynamic* Mid = nullptr;
	B.Ball = MakeFxMesh(SphereMesh, GlowMat, Mid);
	B.Mid = Mid;
	if (!B.Ball.IsValid())
	{
		return;
	}
	B.Ball->SetVisibility(false);
	if (Mid)
	{
		Mid->SetScalarParameterValue(TEXT("FresnelAmount"), 0.f);
	}
	B.Centre = Centre;
	B.Start = GetWorld()->GetTimeSeconds() + Delay;
	B.Life = Life;
	B.Size = Size;
	B.Colour = Colour;
	Blasts.Add(MoveTemp(B));
}

void ALDSRigBoss::HandleRigDied(ALDSEnemy*)
{
	MulticastDeathFx();
}

void ALDSRigBoss::MulticastDeathFx_Implementation()
{
	if (bDeathFx)
	{
		return;
	}
	bDeathFx = true;
	const float Now = GetWorld()->GetTimeSeconds();
	DeathAt = Now + 1.5f;
	ULDSSound::PlayNamedAtLocation(this, TEXT("explosion"), GetActorLocation(), ELDSAttenuation::GunFar);
	const FVector Base = RigMesh->GetComponentLocation() + FVector(0.f, 0.f, 150.f);
	for (int32 i = 0; i < 9; ++i)
	{
		const FVector Off(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-60.f, 200.f));
		SpawnBlast(Base + Off, i * 0.16f, FMath::FRandRange(260.f, 430.f), 0.8f, FLinearColor(1.f, FMath::FRandRange(0.3f, 0.55f), 0.08f));
	}
	SpawnBlast(Base + FVector(0.f, 0.f, 60.f), 1.5f, 1100.f, 1.3f, FLinearColor(1.f, 0.7f, 0.35f));
	SpawnBlast(Base, 1.5f, 700.f, 1.0f, FLinearColor(1.f, 1.f, 0.85f));
	SpawnRing(GetActorLocation() - FVector(0.f, 0.f, CapsuleHalfHeight - 20.f), 0.f);

	for (UPrimitiveComponent* C : { (UPrimitiveComponent*)Armour, (UPrimitiveComponent*)EyeL, (UPrimitiveComponent*)EyeR })
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ALDSRigBoss::TickFx(float Now, float DeltaSeconds)
{
	const bool bGone = IsDead() || bDeathFx;
	const bool bFrenzy = !bGone && IsFrenzied();
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * (bFrenzy ? 11.f : 3.f));

	// Eyes: the only soft spot, so make them readable.
	const float EyeStrength = bGone ? FMath::FRand() * 2.f : (bFrenzy ? 2.6f + 1.6f * Pulse : 1.1f + 0.5f * Pulse);
	const FLinearColor EyeColour = bFrenzy ? FLinearColor(1.f, 0.55f, 0.1f) : FLinearColor(1.f, 0.12f, 0.04f);
	SetFx(EyeCoreMid, FLinearColor(1.f, 0.3f, 0.08f), EyeStrength);
	SetFx(EyeRingMid, EyeColour, EyeStrength * 0.9f);
	if (EyeLight)
	{
		EyeLight->SetIntensity(bGone ? 0.f : 250.f + 450.f * Pulse * (bFrenzy ? 1.6f : 1.f));
	}
	SetFx(TintMid, FLinearColor(1.f, 0.1f, 0.02f), bFrenzy ? 0.5f + 1.4f * Pulse : 0.f);

	if (bDeathFx && Now >= DeathAt)
	{
		if (RigMesh->IsVisible())
		{
			ULDSSound::PlayNamedAtLocation(this, TEXT("explosion"), GetActorLocation(), ELDSAttenuation::GunFar, 1.4f, 0.7f);
		}
		RigMesh->SetVisibility(false, true);
		for (UStaticMeshComponent* C : { EyeCoreL.Get(), EyeCoreR.Get(), EyeRingL.Get(), EyeRingR.Get() })
		{
			C->SetVisibility(false);
		}
	}

	// Sound rings and strike marks.
	for (int32 i = Rings.Num() - 1; i >= 0; --i)
	{
		FRingFx& R = Rings[i];
		const float T = Now - R.Start;
		bool bDone = !R.Disc.IsValid();
		if (!bDone && R.Warning <= 0.f)
		{
			const float Radius = Attacks->ShockwaveStartRadius + Attacks->ShockwaveSpeed * T;
			if (Radius > Attacks->ShockwaveMaxRadius)
			{
				bDone = true;
			}
			else
			{
				const float Half = Radius + 120.f;
				R.Disc->SetWorldLocation(R.Centre + FVector(0.f, 0.f, 0.f));
				R.Disc->SetWorldScale3D(FVector(Half * 2.f / 100.f));
				if (R.Mid.IsValid())
				{
					R.Mid->SetScalarParameterValue(TEXT("RingRadius"), 0.5f * Radius / Half);
					R.Mid->SetScalarParameterValue(TEXT("Width"), FMath::Max(Attacks->ShockwaveBand * 0.8f / (Half * 2.f), 0.0015f));
					R.Mid->SetScalarParameterValue(TEXT("Intensity"), 3.5f * (1.f - 0.75f * Radius / Attacks->ShockwaveMaxRadius));
				}
			}
		}
		else if (!bDone)
		{
			const float StrikeRadius = Attacks->StrikeRadius;
			const float Half = StrikeRadius * 1.1f;
			const float U = FMath::Clamp(T / R.Warning, 0.f, 1.f);
			R.Disc->SetWorldLocation(R.Centre + FVector(0.f, 0.f, 12.f));
			R.Disc->SetWorldScale3D(FVector(Half * 2.f / 100.f));
			if (T < R.Warning)
			{
				const float Flash = 0.5f + 0.5f * FMath::Sin(T * (10.f + 18.f * U));
				if (R.Mid.IsValid())
				{
					R.Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.1f, 0.03f));
					R.Mid->SetScalarParameterValue(TEXT("RingRadius"), 0.5f * StrikeRadius / Half);
					R.Mid->SetScalarParameterValue(TEXT("Width"), 0.012f);
					R.Mid->SetScalarParameterValue(TEXT("Fill"), 0.1f + 0.35f * U);
					R.Mid->SetScalarParameterValue(TEXT("Intensity"), 2.5f + 4.f * U + 2.f * Flash * U);
				}
				if (R.Beam.IsValid())
				{
					R.Beam->SetWorldLocation(R.Centre + FVector(0.f, 0.f, 500.f));
					R.Beam->SetWorldScale3D(FVector(0.5f, 0.5f, 10.f));
					SetFx(R.BeamMid.Get(), FLinearColor(1.f, 0.12f, 0.04f), 0.5f + 4.f * U * Flash);
				}
			}
			else
			{
				if (R.Burst == 0.f)
				{
					ULDSSound::PlayNamedAtLocation(this, TEXT("explosion"), R.Centre, ELDSAttenuation::GunFar);
				}
				R.Burst += DeltaSeconds;
				const float B = R.Burst / 0.4f;
				if (B >= 1.f)
				{
					bDone = true;
				}
				else
				{
					if (R.Mid.IsValid())
					{
						R.Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.55f, 0.2f));
						R.Mid->SetScalarParameterValue(TEXT("Fill"), 1.f);
						R.Mid->SetScalarParameterValue(TEXT("Intensity"), 10.f * (1.f - B));
					}
					if (R.Beam.IsValid())
					{
						R.Beam->SetWorldScale3D(FVector(1.f + 3.f * B, 1.f + 3.f * B, 10.f));
						SetFx(R.BeamMid.Get(), FLinearColor(1.f, 0.6f, 0.25f), 9.f * (1.f - B));
					}
				}
			}
		}
		if (bDone)
		{
			if (R.Disc.IsValid()) { R.Disc->DestroyComponent(); }
			if (R.Beam.IsValid()) { R.Beam->DestroyComponent(); }
			Rings.RemoveAtSwap(i);
		}
	}

	// Death fireballs.
	for (int32 i = Blasts.Num() - 1; i >= 0; --i)
	{
		FBlast& B = Blasts[i];
		if (!B.Ball.IsValid())
		{
			Blasts.RemoveAtSwap(i);
			continue;
		}
		if (Now < B.Start)
		{
			continue;
		}
		const float U = (Now - B.Start) / B.Life;
		if (U >= 1.f)
		{
			B.Ball->DestroyComponent();
			Blasts.RemoveAtSwap(i);
			continue;
		}
		B.Ball->SetVisibility(true);
		B.Ball->SetWorldLocation(B.Centre + FVector(0.f, 0.f, 80.f * U));
		B.Ball->SetWorldScale3D(FVector(B.Size * (0.15f + 0.85f * FMath::Sqrt(U)) / 100.f));
		SetFx(B.Mid.Get(), B.Colour, 9.f * FMath::Square(1.f - U));
	}
}

// -------------------------------------------------------------------------------------------- hud

void ALDSRigBoss::AddBossBar()
{
	UWorld* World = GetWorld();
	if (BossBar.IsValid() || !World || World->GetNetMode() == NM_DedicatedServer || !GEngine)
	{
		return;
	}
	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		BossBar = SNew(SLDSRigBar).Boss(this);
		Viewport->AddViewportWidgetContent(BossBar.ToSharedRef(), 6);
	}
}

void ALDSRigBoss::RemoveBossBar()
{
	if (!BossBar.IsValid())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(BossBar.ToSharedRef());
		}
	}
	BossBar.Reset();
}

// -------------------------------------------------------------------------------------- test command

namespace
{
	void RigCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!World)
		{
			return;
		}
		const FString Verb = Args.Num() ? Args[0].ToLower() : TEXT("spawn");
		ALDSRigBoss* Boss = nullptr;
		for (TActorIterator<ALDSRigBoss> It(World); It; ++It)
		{
			Boss = *It;
			break;
		}
		if (Verb == TEXT("spawn"))
		{
			const APlayerController* PC = World->GetFirstPlayerController();
			const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			if (!Pawn)
			{
				UE_LOG(LogTemp, Warning, TEXT("LDSRig spawn: no player pawn"));
				return;
			}
			const float Distance = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 2200.f;
			FVector Dir = Pawn->GetActorForwardVector();
			Dir.Z = 0.f;
			Dir = Dir.GetSafeNormal();
			FVector At = Pawn->GetActorLocation() + Dir * Distance;
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 2000.f), At - FVector(0.f, 0.f, 4000.f), ECC_WorldStatic))
			{
				At.Z = Hit.ImpactPoint.Z;
			}
			else
			{
				At.Z = Pawn->GetActorLocation().Z - 90.f;
			}
			At.Z += CapsuleHalfHeight;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ALDSRigBoss* Spawned = World->SpawnActor<ALDSRigBoss>(ALDSRigBoss::StaticClass(), At, (-Dir).Rotation(), Params))
			{
				UE_LOG(LogTemp, Display, TEXT("LDSRig: spawned %s at %s"), *Spawned->GetName(), *At.ToString());
			}
			return;
		}
		if (!Boss)
		{
			UE_LOG(LogTemp, Warning, TEXT("LDSRig: no rig in the world"));
			return;
		}
		if (Verb == TEXT("kill"))
		{
			Boss->SetHealthFraction(0.f);
		}
		else if (Verb == TEXT("hp"))
		{
			Boss->SetHealthFraction(Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f);
		}
		else if (Verb == TEXT("frenzy"))
		{
			Boss->SetHealthFraction(0.4f);
		}
		else if (Verb == TEXT("attack") && Args.Num() > 1)
		{
			const FString Which = Args[1].ToLower();
			Boss->GetAttacks()->TriggerAttack(Which.StartsWith(TEXT("s")) && Which != TEXT("strike") ? ELDSRigAttack::Shockwave
				: Which == TEXT("strike") ? ELDSRigAttack::Strike : ELDSRigAttack::Fireballs);
		}
		else if (Verb == TEXT("heal"))
		{
			if (const APlayerController* PC = World->GetFirstPlayerController())
			{
				if (UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(PC->GetPawn()))
				{
					ASC->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), ASC->GetNumericAttribute(ULDSAttributeSet::GetMaxHealthAttribute()));
				}
			}
		}
		else if (Verb == TEXT("status"))
		{
			float PlayerHealth = -1.f;
			if (const APlayerController* PC = World->GetFirstPlayerController())
			{
				if (const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(PC->GetPawn()))
				{
					PlayerHealth = ASC->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute());
				}
			}
			UE_LOG(LogTemp, Display, TEXT("LDSRig: hp %.4f frenzied=%d dead=%d at %s player_hp=%.0f"), Boss->GetHealthFraction(),
				Boss->IsFrenzied(), Boss->IsDead(), *Boss->GetActorLocation().ToString(), PlayerHealth);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GRigCommand(
		TEXT("LDSRig"),
		TEXT("LDSRig spawn [cm] | heal | kill | hp <0..1> | frenzy | status | attack shock|strike|fire"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RigCommand));
}
