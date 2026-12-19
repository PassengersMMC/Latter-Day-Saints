#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSDegreeStone.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * One of the 33 stones of the journey in "Explore" (the browser's `tablet` objects with `deg`, main.js ~3066, laid out in
 * src/layout.json): a round-topped slab (the 33rd a taller pillar) cut with its number, its name and its motto, in the colour of its body
 * of the Rite. Dark until the walker reaches it; then it takes its body's colour and a light.
 * Built from engine shapes; the ALDSExploreDirector places, lights and tracks them.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSDegreeStone : public AActor
{
	GENERATED_BODY()

public:
	ALDSDegreeStone();

	/** Builds the stone: n (1..33), its name, motto, the body's colour, and whether it is the pillar (the 33rd). */
	void Setup(int32 InNumber, const FString& InName, const FString& InMotto, const FLinearColor& InColour, float HeightCm);
	/** The walker has reached it. */
	void Light();
	/** The scene's brightness relative to the dark woods (1 at night): emissive things, text and the glow scale with it so they read in any light. */
	void SetGain(float G);
	/** Back to a dark stone. */
	void Unlight();

	UFUNCTION(BlueprintPure, Category = "Stone") int32 GetNumber() const { return Number; }
	UFUNCTION(BlueprintPure, Category = "Stone") bool IsLit() const { return bLit; }
	const FLinearColor& GetColour() const { return Colour; }
	const FString& GetName2() const { return DegreeName; }
	const FString& GetMotto() const { return DegreeMotto; }
	FString GetTitle() const { return FString::Printf(TEXT("%d\u00B0"), Number); }
	/** The top of the stone, for the beacon. */
	FVector GetTop() const { return GetActorLocation() + FVector(0.f, 0.f, Height); }

private:
	void ApplyLook();
	UStaticMeshComponent* AddPiece(const TCHAR* Mesh, const FVector& Loc, const FRotator& Rot, const FVector& Scale);
	UTextRenderComponent* AddText(const FString& Text, float Size, const FVector& Loc);
	static FString Wrap(const FString& In, int32 Width);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Mats;
	UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Texts;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;

	int32 Number = 0;
	FString DegreeName, DegreeMotto;
	FLinearColor Colour = FLinearColor::White;
	float Height = 130.f;
	bool bLit = false;
	float Gain = 1.f;
};
