#include "Player/LDSScopeHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "Weapons/LDSViewModelComponent.h"

namespace
{
	constexpr int32 VignetteSize = 512;
	constexpr float ScopeRadiusOfHeight = 0.46f;   // scope circle radius as a fraction of the screen height
}

void ALDSScopeHUD::BuildVignette()
{
	VignetteTexture = UTexture2D::CreateTransient(VignetteSize, VignetteSize, PF_B8G8R8A8);
	VignetteTexture->Filter = TF_Bilinear;
	VignetteTexture->AddressX = VignetteTexture->AddressY = TA_Clamp;
	VignetteTexture->SRGB = false;
	FTexture2DMipMap& Mip = VignetteTexture->GetPlatformData()->Mips[0];
	uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	const float Half = VignetteSize * 0.5f;
	for (int32 Y = 0; Y < VignetteSize; ++Y)
	{
		for (int32 X = 0; X < VignetteSize; ++X)
		{
			const float R = FVector2f(X + 0.5f - Half, Y + 0.5f - Half).Size() / Half;   // 0 centre, 1 edge-midpoint
			// faint lens shading from 0.8, then a rim that goes solid black at the edge of the circle
			const float Shade = FMath::Clamp((R - 0.80f) / 0.155f, 0.f, 1.f) * 0.35f;
			const float Rim = FMath::Clamp((R - 0.955f) / 0.045f, 0.f, 1.f);
			uint8* Pixel = Data + (Y * VignetteSize + X) * 4;
			Pixel[0] = Pixel[1] = Pixel[2] = 0;
			Pixel[3] = static_cast<uint8>(FMath::RoundToInt(255.f * FMath::Max(Shade, Rim)));
		}
	}
	Mip.BulkData.Unlock();
	VignetteTexture->UpdateResource();
}

void ALDSScopeHUD::DrawHUD()
{
	Super::DrawHUD();
	const APawn* Pawn = GetOwningPawn();
	const ULDSViewModelComponent* ViewModel = Pawn ? Pawn->FindComponentByClass<ULDSViewModelComponent>() : nullptr;
	const float Alpha = ViewModel ? ViewModel->GetScopeAlpha() : 0.f;
	if (!Canvas || Alpha <= 0.01f)
	{
		return;
	}
	if (!VignetteTexture)
	{
		BuildVignette();
	}

	const float W = Canvas->SizeX;
	const float H = Canvas->SizeY;
	const float Radius = H * ScopeRadiusOfHeight;
	const FVector2D Centre(W * 0.5f, H * 0.5f);
	const FLinearColor Black(0.f, 0.f, 0.f, Alpha);

	// Vignette: the texture's circle (radius = half its square) sized to the scope circle, black everywhere else.
	const float Square = Radius * 2.f;
	{
		FCanvasTileItem Tile(Centre - FVector2D(Radius, Radius), VignetteTexture->GetResource(), FVector2D(Square, Square), FLinearColor(1.f, 1.f, 1.f, Alpha));
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	}
	auto Fill = [&](float X, float Y, float SizeX, float SizeY)
	{
		if (SizeX > 0.f && SizeY > 0.f)
		{
			FCanvasTileItem Tile(FVector2D(X, Y), FVector2D(SizeX, SizeY), Black);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	};
	Fill(0.f, 0.f, Centre.X - Radius, H);                 // left
	Fill(Centre.X + Radius, 0.f, W - (Centre.X + Radius), H);   // right
	Fill(Centre.X - Radius, 0.f, Square, Centre.Y - Radius);   // top (square is exactly the window height or more)
	Fill(Centre.X - Radius, Centre.Y + Radius, Square, H - (Centre.Y + Radius));   // bottom

	// Reticle: thin crosshair with a clear centre, thick outer posts, mil dots.
	const FLinearColor ReticleInk(0.f, 0.f, 0.f, 0.92f * Alpha);
	const float Gap = Radius * 0.035f;
	const float Thin = FMath::Max(1.f, H / 1080.f);
	auto Line = [&](FVector2D A, FVector2D B, float Thickness)
	{
		FCanvasLineItem Item(A, B);
		Item.SetColor(ReticleInk);
		Item.LineThickness = Thickness;
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	};
	const float Post = Radius * 0.30f;   // thick outer section length
	for (int32 Dir = 0; Dir < 4; ++Dir)
	{
		const FVector2D D = Dir == 0 ? FVector2D(1, 0) : Dir == 1 ? FVector2D(-1, 0) : Dir == 2 ? FVector2D(0, 1) : FVector2D(0, -1);
		Line(Centre + D * Gap, Centre + D * (Radius - 1.f), Thin);
		Line(Centre + D * (Radius - Post), Centre + D * (Radius - 1.f), Thin * 4.f);
		for (int32 Dot = 1; Dot <= 4; ++Dot)
		{
			const FVector2D P = Centre + D * (Radius * 0.12f * Dot + Gap);
			const float Size = Thin * 2.5f;
			Fill(P.X - Size * 0.5f, P.Y - Size * 0.5f, Size, Size);
		}
	}
	const float Dot = Thin * 3.f;
	FCanvasTileItem Centre_(Centre - FVector2D(Dot, Dot) * 0.5f, FVector2D(Dot, Dot), FLinearColor(1.f, 0.1f, 0.05f, Alpha));
	Centre_.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Centre_);
}
