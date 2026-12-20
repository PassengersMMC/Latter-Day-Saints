#include "Weapons/Attachments/LDSAttachmentVisual.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Weapons/Attachments/LDSAttachmentSubsystem.h"
#include "Weapons/LDSViewModelComponent.h"
#include "Weapons/LDSWeaponComponent.h"
#include "World/LDSShopComponent.h"

namespace
{
	// The gun's own axes, measured from the mesh (all in cm, relative to the weapon bone): x to the muzzle, y right, z up.
	struct FGunFrame
	{
		FTransform Bone;          // the weapon bone in mesh space (reference pose)
		FQuat Q = FQuat::Identity; // gun axes in mesh space
		float Rear = 0.f, Front = 0.f, Top = 0.f, Bottom = 0.f, HalfWidth = 2.f;
		float BoreY = 0.f, BoreZ = 0.f;
		bool bMelee = false;
		TArray<FVector> Verts;    // gun space, empty if the mesh keeps no CPU copy

		float Length() const { return Front - Rear; }

		// z range and half width of the gun in a thin slab around x (falls back to the bounds)
		void Slice(float X, float Half, float& OutBottom, float& OutTop, float& OutHalfWidth) const
		{
			float Lo = FLT_MAX, Hi = -FLT_MAX, W = 0.f;
			for (const FVector& V : Verts)
			{
				if (FMath::Abs(V.X - X) <= Half && FMath::Abs(V.Y) < 7.f)
				{
					Lo = FMath::Min(Lo, V.Z); Hi = FMath::Max(Hi, V.Z); W = FMath::Max(W, FMath::Abs(V.Y));
				}
			}
			if (Lo > Hi) { OutBottom = Bottom; OutTop = Top; OutHalfWidth = HalfWidth; return; }
			OutBottom = Lo; OutTop = Hi; OutHalfWidth = FMath::Max(W, 0.8f);
		}
	};

	FGunFrame MakeFrame(const USkeletalMesh* Asset, bool bMelee)
	{
		FGunFrame F;
		F.bMelee = bMelee;
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 WeaponBone = Ref.FindBoneIndex(TEXT("weapon")), MuzzleBone = Ref.FindBoneIndex(TEXT("muzzle"));
		F.Bone = WeaponBone != INDEX_NONE ? FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, WeaponBone) : FTransform::Identity;
		const FBox Box = Asset->GetBounds().GetBox();
		FVector Fwd = FVector::XAxisVector;
		bool bHaveMuzzle = false;
		FVector MuzzleMesh = FVector::ZeroVector;
		if (WeaponBone != INDEX_NONE && MuzzleBone != INDEX_NONE)
		{
			MuzzleMesh = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, MuzzleBone).GetLocation();
			const FVector D = MuzzleMesh - F.Bone.GetLocation();
			if (D.Size() > 5.0) { Fwd = D.GetSafeNormal(); bHaveMuzzle = true; }
		}
		FVector UpHint = FVector::UpVector;
		if (!bHaveMuzzle)
		{
			// a blade or tool: the longest axis of the bounds, toward the far end from the grip; the flat of the blade is the
			// middle axis (so "up" is the blade's width and the thin axis is "right")
			const FVector Ext = Box.GetExtent();
			const FVector C = Box.GetCenter() - F.Bone.GetLocation();
			int32 Longest = 0, Thinnest = 0;
			for (int32 i = 1; i < 3; ++i)
			{
				if (Ext[i] > Ext[Longest]) { Longest = i; }
				if (Ext[i] < Ext[Thinnest]) { Thinnest = i; }
			}
			if (Longest == Thinnest) { Thinnest = (Longest + 1) % 3; }
			const int32 Middle = 3 - Longest - Thinnest;
			Fwd = FVector::ZeroVector;
			Fwd[Longest] = C[Longest] >= 0.f ? 1.f : -1.f;
			UpHint = FVector::ZeroVector;
			UpHint[Middle] = 1.f;
		}
		F.Q = FRotationMatrix::MakeFromXZ(Fwd, UpHint).ToQuat();
		const FQuat Inv = F.Q.Inverse();
		const FVector Origin = F.Bone.GetLocation();
		auto ToGun = [&](const FVector& P) { return Inv.RotateVector(P - Origin); };

		float MinX = FLT_MAX, MaxX = -FLT_MAX, MinZ = FLT_MAX, MaxZ = -FLT_MAX, MaxY = 0.f;
		if (const FSkeletalMeshRenderData* RD = Asset->GetResourceForRendering(); RD && RD->LODRenderData.Num() > 0)
		{
			const FPositionVertexBuffer& Pos = RD->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer;
			if (Pos.GetAllowCPUAccess())
			{
				F.Verts.Reserve(Pos.GetNumVertices());
				for (uint32 i = 0; i < Pos.GetNumVertices(); ++i)
				{
					const FVector G = ToGun(FVector(Pos.VertexPosition(i)));
					F.Verts.Add(G);
					MinX = FMath::Min(MinX, G.X); MaxX = FMath::Max(MaxX, G.X);
					MinZ = FMath::Min(MinZ, G.Z); MaxZ = FMath::Max(MaxZ, G.Z);
					MaxY = FMath::Max(MaxY, FMath::Abs(G.Y));
				}
			}
		}
		if (F.Verts.Num() == 0)
		{
			for (int32 i = 0; i < 8; ++i)
			{
				const FVector G = ToGun(FVector((i & 1) ? Box.Max.X : Box.Min.X, (i & 2) ? Box.Max.Y : Box.Min.Y, (i & 4) ? Box.Max.Z : Box.Min.Z));
				MinX = FMath::Min(MinX, G.X); MaxX = FMath::Max(MaxX, G.X);
				MinZ = FMath::Min(MinZ, G.Z); MaxZ = FMath::Max(MaxZ, G.Z);
				MaxY = FMath::Max(MaxY, FMath::Abs(G.Y));
			}
		}
		F.Rear = MinX;
		F.Front = bHaveMuzzle ? ToGun(MuzzleMesh).X : MaxX;
		F.Top = MaxZ; F.Bottom = MinZ; F.HalfWidth = FMath::Max(MaxY, 1.f);
		if (bHaveMuzzle) { const FVector M = ToGun(MuzzleMesh); F.BoreY = M.Y; F.BoreZ = M.Z; }
		else { F.BoreZ = (MinZ + MaxZ) * 0.5f; }
		return F;
	}

	struct FColour { const TCHAR* Name; FLinearColor C; };
	const FLinearColor Steel(0.17f, 0.18f, 0.20f), DarkSteel(0.045f, 0.047f, 0.052f), Rubber(0.02f, 0.02f, 0.02f), Wood(0.16f, 0.085f, 0.04f),
		Brass(0.55f, 0.33f, 0.10f), Silver(0.60f, 0.64f, 0.68f), Gold(0.85f, 0.58f, 0.14f), Glass(0.03f, 0.10f, 0.09f), Red(6.f, 0.15f, 0.06f), Laser(8.f, 0.05f, 0.04f),
		Leather(0.10f, 0.055f, 0.03f), Copper(0.50f, 0.22f, 0.08f);
}

ULDSAttachmentVisualComponent::ULDSAttachmentVisualComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void ULDSAttachmentVisualComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Owner = GetOwner())
	{
		ViewModel = Owner->FindComponentByClass<ULDSViewModelComponent>();
		Weapons = Owner->FindComponentByClass<ULDSWeaponComponent>();
	}
	if (ULDSAttachmentSubsystem* Sub = ULDSAttachmentSubsystem::Get(this))
	{
		ChangedHandle = Sub->OnChanged.AddUObject(this, &ULDSAttachmentVisualComponent::MarkDirty);
	}
}

void ULDSAttachmentVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ULDSAttachmentSubsystem* Sub = ULDSAttachmentSubsystem::Get(this))
	{
		Sub->OnChanged.Remove(ChangedHandle);
	}
	Clear();
	Super::EndPlay(Reason);
}

void ULDSAttachmentVisualComponent::Clear()
{
	for (UStaticMeshComponent* P : Parts)
	{
		if (P) { P->DestroyComponent(); }
	}
	Parts.Reset();
}

void ULDSAttachmentVisualComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled() || !ViewModel || !Weapons) { return; }
	USkeletalMeshComponent* Gun = ViewModel->GetGunMesh();
	const USkeletalMesh* Asset = Gun ? Gun->GetSkeletalMeshAsset() : nullptr;
	const FName Key = Weapons->GetCurrentWeapon().Key;
	FString Sig;
	TArray<FName> Fitted;
	// the view model builds its gun a tick after the weapon changes (and not at all while the world is paused): only dress the right one
	const bool bMatches = Asset && Asset->GetName() == Weapons->GetCurrentRow().ViewModelMesh.ToString();
	if (bMatches && !Key.IsNone())
	{
		const ULDSAttachmentSubsystem* Sub = ULDSAttachmentSubsystem::Get(this);
		if (Sub && Sub->IsPreviewing())
		{
			const ULDSShopComponent* Shop = ULDSShopComponent::Get(Pawn);
			Fitted = Sub->GetDisplayed(Weapons->GetCurrentRow(), Key, Shop ? Shop->GetForgeLevel(Key) : 0);
		}
		else
		{
			Fitted = Weapons->GetFittedAttachments(Key);
		}
		Sig = FString::Printf(TEXT("%s|%s|%p"), *Key.ToString(), *Asset->GetName(), Gun);
		for (const FName& Id : Fitted) { Sig += TEXT("|") + Id.ToString(); }
	}
	if (Sig == Signature) { return; }
	Signature = Sig;
	Clear();
	if (Asset && Fitted.Num() > 0) { Rebuild(Gun, Key, Fitted); }
}

void ULDSAttachmentVisualComponent::Rebuild(USkeletalMeshComponent* Gun, FName Key, const TArray<FName>& Fitted)
{
	const USkeletalMesh* Asset = Gun->GetSkeletalMeshAsset();
	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	FGunFrame F = MakeFrame(Asset, Row.IsMelee());
	const bool bBone = Gun->GetBoneIndex(TEXT("weapon")) != INDEX_NONE;
	const FName AttachBone = bBone ? FName(TEXT("weapon")) : NAME_None;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Cube || !Cylinder || !Sphere || !Base) { return; }

	auto Mat = [&](const FLinearColor& C) -> UMaterialInterface*
	{
		const FName N(*C.ToString());
		TObjectPtr<UMaterialInstanceDynamic>* Found = Materials.Find(N);
		if (Found && *Found) { return *Found; }
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), C);
		Materials.Add(N, M);
		return M;
	};

	const FTransform BoneInv = F.Bone.Inverse();
	// Place a primitive given in gun axes: centre (x forward, y right, z up), size in cm along the gun's axes, extra rotation
	auto Place = [&](UStaticMesh* Mesh, const FVector& Centre, const FVector& Size, const FQuat& Rot, const FLinearColor& C)
	{
		UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(GetOwner());
		P->SetStaticMesh(Mesh);
		P->SetMaterial(0, Mat(C));
		P->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		P->SetOnlyOwnerSee(true);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetGenerateOverlapEvents(false);
		P->SetCastShadow(false);
		P->bReceivesDecals = false;
		P->SetupAttachment(Gun, AttachBone);
		P->RegisterComponent();
		const FTransform InMesh(F.Q * Rot, F.Bone.GetLocation() + F.Q.RotateVector(Centre), Size * 0.01);   // unit shapes are 100 cm
		const FTransform Local = InMesh * BoneInv;
		P->SetRelativeTransform(Local);
		Parts.Add(P);
	};
	const FQuat AlongX = FQuat(FVector::YAxisVector, PI * 0.5), AlongY = FQuat(FVector::XAxisVector, -PI * 0.5), AlongZ = FQuat::Identity;
	auto Box = [&](float X, float Y, float Z, float Lx, float Ly, float Lz, const FLinearColor& C, const FQuat& R = FQuat::Identity) { Place(Cube, FVector(X, Y, Z), FVector(Lx, Ly, Lz), R, C); };
	// cylinder with its axis along the gun's X (length Len), Y or Z
	auto CylX = [&](float X, float Y, float Z, float Len, float Rad, const FLinearColor& C) { Place(Cylinder, FVector(X, Y, Z), FVector(Rad * 2, Rad * 2, Len), AlongX, C); };
	auto CylY = [&](float X, float Y, float Z, float Len, float Rad, const FLinearColor& C) { Place(Cylinder, FVector(X, Y, Z), FVector(Rad * 2, Rad * 2, Len), AlongY, C); };
	auto CylZ = [&](float X, float Y, float Z, float Len, float Rad, const FLinearColor& C) { Place(Cylinder, FVector(X, Y, Z), FVector(Rad * 2, Rad * 2, Len), AlongZ, C); };
	auto Ball = [&](float X, float Y, float Z, float Rad, const FLinearColor& C) { Place(Sphere, FVector(X, Y, Z), FVector(Rad * 2, Rad * 2, Rad * 2), FQuat::Identity, C); };

	UE_LOG(LogTemp, Log, TEXT("LDSAttachments: %s fitted %d: rear %.1f front %.1f top %.1f bottom %.1f bore %.1f half-width %.1f verts %d"), *Key.ToString(), Fitted.Num(),
		F.Rear, F.Front, F.Top, F.Bottom, F.BoreZ, F.HalfWidth, F.Verts.Num());

	const float Len = F.Length();
	auto Has = [&](const TCHAR* Id) { return Fitted.Contains(FName(Id)); };

	if (!F.bMelee)
	{
		float Ext = 0.f;   // how far the barrel parts have lengthened the gun
		const float BY = F.BoreY, BZ = F.BoreZ;
		// ---- barrel
		for (const TCHAR* Id : { TEXT("long"), TEXT("heavy") })
		{
			if (!Has(Id)) { continue; }
			const bool bHeavy = FName(Id) == TEXT("heavy");
			const float L = bHeavy ? 9.8f : 13.7f, R = bHeavy ? 1.5f : 0.95f;
			CylX(F.Front + Ext + L * 0.5f - 0.6f, BY, BZ, L, R, bHeavy ? DarkSteel : Steel);
			if (bHeavy) { CylX(F.Front + Ext + 1.f, BY, BZ, 1.2f, R + 0.35f, Steel); CylX(F.Front + Ext + 4.f, BY, BZ, 1.2f, R + 0.35f, Steel); }
			Ext += L - 0.6f;
		}
		// ---- muzzle
		if (Has(TEXT("comp")))
		{
			CylX(F.Front + Ext + 2.9f, BY, BZ, 5.8f, 1.5f, DarkSteel);
			CylX(F.Front + Ext + 1.f, BY, BZ, 0.7f, 1.85f, Steel); CylX(F.Front + Ext + 3.1f, BY, BZ, 0.7f, 1.85f, Steel); CylX(F.Front + Ext + 5.2f, BY, BZ, 0.7f, 1.85f, Steel);
			Box(F.Front + Ext + 3.f, BY, BZ + 1.55f, 3.f, 0.6f, 0.5f, Rubber);
		}
		if (Has(TEXT("choke")))
		{
			CylX(F.Front + Ext + 2.f, BY, BZ, 4.1f, 1.45f, DarkSteel);
			CylX(F.Front + Ext + 4.2f, BY, BZ, 0.8f, 1.95f, Steel);
		}
		if (Has(TEXT("brake")))
		{
			CylX(F.Front + Ext + 4.15f, BY, BZ, 8.3f, 1.65f, Steel);
			for (int32 i = 0; i < 3; ++i) { const float X = F.Front + Ext + 2.4f + i * 2.3f; Box(X, BY + 1.7f, BZ, 1.2f, 0.5f, 1.6f, Rubber); Box(X, BY - 1.7f, BZ, 1.2f, 0.5f, 1.6f, Rubber); }
			CylX(F.Front + Ext + 8.f, BY, BZ, 0.8f, 1.95f, DarkSteel);
		}

		float B, T, W;
		// ---- underbarrel
		{
			const float X = F.Rear + Len * 0.66f;
			F.Slice(X, 2.5f, B, T, W);
			if (Has(TEXT("fore"))) { CylZ(X, 0.f, B - 3.4f, 8.f, 1.55f, Rubber); Box(X, 0.f, B - 0.2f, 4.f, 2.4f, 1.2f, DarkSteel); CylZ(X, 0.f, B - 7.6f, 0.8f, 1.7f, DarkSteel); }
			if (Has(TEXT("laser")))
			{
				Box(X + 3.f, 0.f, B - 1.4f, 7.f, 2.6f, 2.6f, DarkSteel);
				Ball(X + 6.6f, 0.f, B - 1.4f, 0.75f, Laser);
				Box(X + 3.f, 0.f, B + 0.1f, 4.f, 2.2f, 0.8f, Steel);
			}
			if (Has(TEXT("bipod")))
			{
				Box(X, 0.f, B - 0.7f, 3.f, 3.8f, 1.4f, DarkSteel);
				CylX(X + 6.5f, 2.3f, B - 1.7f, 13.f, 0.45f, Steel);
				CylX(X + 6.5f, -2.3f, B - 1.7f, 13.f, 0.45f, Steel);
				CylX(X + 13.f, 2.3f, B - 1.7f, 1.4f, 0.7f, Rubber); CylX(X + 13.f, -2.3f, B - 1.7f, 1.4f, 0.7f, Rubber);
			}
		}
		// ---- optic
		{
			const float X = F.Rear + Len * 0.5f;
			F.Slice(X, 2.5f, B, T, W);
			if (Has(TEXT("reflex")))
			{
				Box(X, 0.f, T + 0.6f, 7.f, 3.4f, 1.2f, DarkSteel);
				Box(X, 1.7f, T + 3.2f, 5.5f, 0.5f, 4.f, DarkSteel); Box(X, -1.7f, T + 3.2f, 5.5f, 0.5f, 4.f, DarkSteel);
				Box(X + 2.9f, 0.f, T + 4.9f, 0.5f, 3.4f, 1.f, DarkSteel);
				Box(X - 2.6f, 0.f, T + 3.2f, 0.25f, 2.9f, 3.6f, Glass);
				Ball(X - 2.5f, 0.f, T + 3.4f, 0.28f, Red);
			}
			if (Has(TEXT("match")))
			{
				Box(X, 0.f, T + 0.5f, 5.f, 2.6f, 1.f, DarkSteel);
				Box(X, 0.f, T + 1.7f, 1.8f, 1.2f, 2.4f, Steel);
				CylX(X - 0.6f, 0.f, T + 3.4f, 1.2f, 1.45f, Steel);
				CylX(X - 0.6f, 0.f, T + 3.4f, 1.3f, 1.0f, Glass);
				Box(X + 4.5f, 0.f, T + 1.6f, 0.7f, 0.5f, 3.f, Steel);
			}
			if (Has(TEXT("scope")))
			{
				const float Z = T + 4.4f;
				CylX(X, 0.f, Z, 24.f, 1.9f, DarkSteel);
				CylX(X + 13.f, 0.f, Z, 6.f, 2.8f, Steel); CylX(X + 16.2f, 0.f, Z, 0.4f, 2.3f, Glass);
				CylX(X - 12.5f, 0.f, Z, 4.f, 2.4f, Steel); CylX(X - 14.6f, 0.f, Z, 0.4f, 1.6f, Glass);
				CylX(X + 2.f, 0.f, Z + 2.2f, 2.4f, 1.2f, Steel);   // elevation turret
				Box(X - 5.f, 0.f, T + 1.9f, 2.4f, 2.8f, 3.8f, DarkSteel); Box(X + 6.f, 0.f, T + 1.9f, 2.4f, 2.8f, 3.8f, DarkSteel);
			}
		}
		// ---- magazine
		{
			const float X = F.Rear + Len * 0.5f;
			F.Slice(X, 2.5f, B, T, W);
			const FQuat Tilt(FVector::YAxisVector, FMath::DegreesToRadians(-9.f));
			if (Has(TEXT("ext")))
			{
				Place(Cube, FVector(X + 1.2f, 0.f, B - 6.5f), FVector(4.2f, 2.8f, 17.f), Tilt, DarkSteel);
				Place(Cube, FVector(X + 2.6f, 0.f, B - 14.4f), FVector(4.6f, 3.1f, 1.2f), Tilt, Steel);
			}
			if (Has(TEXT("pair")))
			{
				Place(Cube, FVector(X + 0.6f, 1.6f, B - 5.2f), FVector(4.0f, 2.7f, 14.f), Tilt, DarkSteel);
				Place(Cube, FVector(X + 0.6f, -1.6f, B - 5.2f), FVector(4.0f, 2.7f, 14.f), Tilt, DarkSteel);
				Box(X + 0.2f, 0.f, B - 1.6f, 4.f, 3.2f, 1.8f, Steel);
			}
			if (Has(TEXT("drum")))
			{
				CylY(X + 0.8f, 0.f, B - 5.f, 6.2f, 6.2f, DarkSteel);
				CylY(X + 0.8f, 0.f, B - 5.f, 6.6f, 3.6f, Steel);
				CylZ(X + 0.f, 0.f, B - 0.2f, 2.f, 1.6f, Steel);
			}
		}
		// ---- stock
		{
			float Sb, St, Sw;
			F.Slice(F.Rear + 3.f, 3.f, Sb, St, Sw);
			const float Mid = (Sb + St) * 0.5f, H = FMath::Clamp(St - Sb, 6.f, 14.f);
			if (Has(TEXT("pad")))
			{
				Box(F.Rear - 0.7f, 0.f, Mid, 1.6f, 4.6f, H + 2.f, Rubber);
				Box(F.Rear + 0.5f, 0.f, Mid, 1.f, 4.0f, H, DarkSteel);
			}
			if (Has(TEXT("mark")))
			{
				Box(F.Rear + 7.f, 0.f, St + 1.4f, 14.f, 4.2f, 2.8f, Wood);
				Box(F.Rear - 0.4f, 0.f, Mid, 1.3f, 4.6f, H + 3.f, Leather);
				Box(F.Rear + 3.f, 0.f, Sb - 1.f, 6.f, 3.4f, 2.f, Wood);
			}
			if (Has(TEXT("brace")))
			{
				CylX(F.Rear - 6.f, 0.f, St - 2.4f, 12.f, 2.2f, DarkSteel);
				Box(F.Rear - 12.f, 0.f, St - 2.4f, 1.f, 5.4f, 6.f, Rubber);
				Box(F.Rear + 1.f, 0.f, St - 1.2f, 5.f, 2.2f, 2.f, Steel);
			}
		}
		// ---- rounds: a cartridge strip on the right of the receiver in the colour of the round
		if (Has(TEXT("hollow")) || Has(TEXT("silver")) || Has(TEXT("gold")))
		{
			const FLinearColor Case = Has(TEXT("gold")) ? Gold : Has(TEXT("silver")) ? Silver : Brass;
			const FLinearColor Tip = Has(TEXT("gold")) ? Gold : Has(TEXT("silver")) ? Silver : Copper;
			const float X = F.Rear + Len * 0.42f;
			float Sb, St, Sw;
			F.Slice(X, 3.f, Sb, St, Sw);
			const float Z = (Sb + St) * 0.5f + 0.5f, Y = Sw + 0.5f;
			Box(X, Y, Z, 8.4f, 0.4f, 2.8f, Leather);
			for (int32 i = 0; i < 4; ++i)
			{
				const float XX = X - 3.f + i * 2.f;
				CylZ(XX, Y + 0.65f, Z - 0.3f, 1.8f, 0.45f, Case);
				Place(Sphere, FVector(XX, Y + 0.65f, Z + 0.9f), FVector(0.9f, 0.9f, 1.3f), FQuat::Identity, Tip);
			}
		}
	}
	else
	{
		// ---- blades and tools. The blade's own bone moves differently from the grip, so everything is fitted as bands and sleeves
		// around the base of the blade, next to the hand (x = 0 at the grip, running toward the point).
		const float Tip = F.Front, MuzzleBase = FMath::Min(14.f, Tip * 0.3f), R = FMath::Clamp(F.HalfWidth * 0.25f, 1.6f, 3.2f);
		// collars at the guard, close to the hand (the blade bone's frame is not trustworthy further out)
		if (Has(TEXT("honed"))) { CylX(2.2f, 0.f, 0.f, 1.0f, R + 0.6f, Silver); }
		if (Has(TEXT("serr"))) { CylX(3.6f, 0.f, 0.f, 0.8f, R + 0.8f, DarkSteel); CylX(4.8f, 0.f, 0.f, 0.8f, R + 0.8f, Silver); }
		if (Has(TEXT("silvm")) || Has(TEXT("goldm"))) { CylX(6.2f, 0.f, 0.f, 1.6f, R + 0.5f, Has(TEXT("goldm")) ? Gold : Silver); }
		if (Has(TEXT("wrap")))
		{
			const float L = FMath::Min(9.f, FMath::Max(4.f, -F.Rear * 0.8f + 3.f));
			CylX(-L * 0.5f + 1.f, 0.f, 0.f, L, 1.9f, Leather);
			for (int32 i = 0; i < 4; ++i) { CylX(-L * 0.5f + 1.f + (i - 1.5f) * L * 0.22f, 0.f, 0.f, 0.5f, 2.1f, DarkSteel); }
		}
		if (Has(TEXT("weight")))
		{
			Ball(F.Rear - 1.2f, 0.f, 0.f, 2.5f, Steel);
			CylX(F.Rear + 0.4f, 0.f, 0.f, 1.4f, 2.0f, DarkSteel);
		}
	}
}
