#include "Modes/LDSDegreeStone.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ALDSDegreeStone::ALDSDegreeStone()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

UStaticMeshComponent* ALDSDegreeStone::AddPiece(const TCHAR* Mesh, const FVector& Loc, const FRotator& Rot, const FVector& Scale)
{
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Mesh);
	if (!M) { return nullptr; }
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(M);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(Root);
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	C->SetCollisionProfileName(TEXT("BlockAll"));
	C->SetCastShadow(true);
	if (UMaterialInterface* Lit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FX/M_FX_Lit.M_FX_Lit")))
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Lit, C);
		Mid->SetScalarParameterValue(TEXT("Roughness"), 0.92f);
		Mid->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		C->SetMaterial(0, Mid);
		Mats.Add(Mid);
	}
	C->RegisterComponent();
	Pieces.Add(C);
	return C;
}

FString ALDSDegreeStone::Wrap(const FString& In, int32 Width)
{
	TArray<FString> Words;
	In.ParseIntoArray(Words, TEXT(" "));
	FString Out, Line;
	for (const FString& W : Words)
	{
		if (!Line.IsEmpty() && Line.Len() + 1 + W.Len() > Width)
		{
			Out += Line + TEXT("\n");
			Line = W;
		}
		else
		{
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + W;
		}
	}
	return Out + Line;
}

UTextRenderComponent* ALDSDegreeStone::AddText(const FString& Text, float Size, const FVector& Loc)
{
	UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
	T->SetupAttachment(Root);
	T->SetRelativeLocation(Loc);
	T->SetText(FText::FromString(Text));
	T->SetWorldSize(Size);
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetVerticalAlignment(EVRTA_TextCenter);
	T->SetCastShadow(false);
	T->RegisterComponent();
	Texts.Add(T);
	return T;
}

void ALDSDegreeStone::Setup(int32 InNumber, const FString& InName, const FString& InMotto, const FLinearColor& InColour, float HeightCm)
{
	Number = InNumber;
	DegreeName = InName;
	DegreeMotto = InMotto;
	Colour = InColour;
	Height = HeightCm;
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const bool bPillar = Number == 33;
	// The front is +X. A slab 90 cm wide and 22 thick, with a half-round top (a disc lying on its side); the last stone is a square pillar.
	if (bPillar)
	{
		AddPiece(Cube, FVector(0.f, 0.f, Height * 0.5f), FRotator::ZeroRotator, FVector(0.45f, 0.45f, Height / 100.f));
		AddPiece(Cube, FVector(0.f, 0.f, Height + 7.f), FRotator::ZeroRotator, FVector(0.55f, 0.55f, 0.14f));
	}
	else
	{
		const float Slab = Height - 45.f;
		AddPiece(Cube, FVector(0.f, 0.f, Slab * 0.5f), FRotator::ZeroRotator, FVector(0.22f, 0.9f, Slab / 100.f));
		AddPiece(Cyl, FVector(0.f, 0.f, Slab), FRotator(90.f, 0.f, 0.f), FVector(0.9f, 0.9f, 0.22f));
	}
	const float Face = bPillar ? 23.f : 12.f;
	const float W = bPillar ? 36.f : 70.f;   // the wrap width scales with the face
	const float Top = Height - 40.f;
	AddText(GetTitle(), bPillar ? 22.f : 26.f, FVector(Face, 0.f, Top));
	AddText(Wrap(DegreeName, bPillar ? 14 : 19), bPillar ? 5.4f : 6.4f, FVector(Face, 0.f, Top - 30.f));
	AddText(Wrap(DegreeMotto, bPillar ? 18 : 26), bPillar ? 3.7f : 4.3f, FVector(Face, 0.f, Top - 58.f));
	(void)W;
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(70.f, 0.f, Height * 0.6f));
	Glow->SetAttenuationRadius(350.f);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(0.f);
	Glow->SetLightColor(Colour);
	Glow->RegisterComponent();
	ApplyLook();
}

void ALDSDegreeStone::ApplyLook()
{
	// A warm grey granite, not tinted by its body's colour (the blue Lodge's stones read as blue slabs); the colour lives in the cut
	// lettering, a faint emissive on the lit stone and a soft light. The tint is its body's colour pulled toward white so it stays tasteful.
	const FLinearColor Granite(0.115f, 0.108f, 0.098f);
	const FLinearColor Soft = FMath::Lerp(Colour, FLinearColor::White, 0.45f);
	for (UMaterialInstanceDynamic* M : Mats)
	{
		M->SetVectorParameterValue(TEXT("Color"), bLit ? FMath::Lerp(Granite, Soft * 0.2f, 0.12f) * 1.5f : Granite);
		M->SetVectorParameterValue(TEXT("Emissive"), bLit ? Soft * 0.0025f * Gain : FLinearColor(0.f, 0.f, 0.f));
	}
	for (UTextRenderComponent* T : Texts)
	{
		const FLinearColor C = bLit ? Soft * FMath::Min(1.f, 0.06f * Gain) : Colour * FMath::Min(0.5f, 0.012f * Gain);
		T->SetTextRenderColor(C.ToFColor(true));
	}
	if (Glow)
	{
		Glow->SetLightColor(Soft);
		Glow->SetIntensity(bLit ? 10.f : 0.f);
	}
}

void ALDSDegreeStone::SetGain(float G)
{
	Gain = G;
	ApplyLook();
}

void ALDSDegreeStone::Light()
{
	bLit = true;
	ApplyLook();
}

void ALDSDegreeStone::Unlight()
{
	bLit = false;
	ApplyLook();
}
