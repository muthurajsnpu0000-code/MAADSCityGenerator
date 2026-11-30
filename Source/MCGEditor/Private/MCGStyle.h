#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateImageBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

/**
 * MADDS STUDIO visual language shared by every MCG panel (from D:/Project_S_Main/Brand):
 * near-black navy #0E1117, signal yellow #FCBC14, white; Poppins Bold headings, Inter body.
 * "Teal" names are kept so older panels pick up the brand accent without edits.
 */
namespace MCGStyle
{
	inline const FLinearColor Bg = FLinearColor::FromSRGBColor(FColor(0x08, 0x16, 0x1A));
	inline const FLinearColor Panel = FLinearColor::FromSRGBColor(FColor(0x0B, 0x1F, 0x24));
	inline const FLinearColor Card = FLinearColor::FromSRGBColor(FColor(0x14, 0x2E, 0x33));
	inline const FLinearColor CardHi = FLinearColor::FromSRGBColor(FColor(0x1F, 0x3F, 0x45));
	inline const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(0x00, 0xE5, 0xDB));
	inline const FLinearColor AccentDim = FLinearColor::FromSRGBColor(FColor(0x0A, 0x3A, 0x3B));
	inline const FLinearColor Highlight = FLinearColor::FromSRGBColor(FColor(0xFF, 0xC8, 0x57));
	inline const FLinearColor Alert = FLinearColor::FromSRGBColor(FColor(0xFF, 0x6B, 0x6B));
	inline const FLinearColor Teal = Accent;
	inline const FLinearColor TealDim = AccentDim;
	inline const FLinearColor OnAccent = Bg;
	inline const FLinearColor Text = FLinearColor::FromSRGBColor(FColor(0xE6, 0xE9, 0xEB));
	inline const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(0x94, 0xA3, 0xA8));

	/** White rounded brush; colour it with BorderBackgroundColor. Cached so the brush outlives widgets. */
	inline const FSlateBrush* Round(float Radius = 8.f)
	{
		static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> Cache;
		TSharedPtr<FSlateRoundedBoxBrush>& B = Cache.FindOrAdd(FMath::RoundToInt(Radius));
		if (!B.IsValid()) B = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, Radius);
		return B.Get();
	}

	inline FString ResourceDir()
	{
		TSharedPtr<IPlugin> P = IPluginManager::Get().FindPlugin(TEXT("MAADSCityGenerator"));
		return P.IsValid() ? P->GetBaseDir() / TEXT("Resources") : FString();
	}

	/** Brand font from Resources/Fonts; falls back to the editor font if the file is missing. */
	inline FSlateFontInfo BrandFont(const TCHAR* File, int32 Size, const char* Fallback)
	{
		const FString Path = ResourceDir() / TEXT("Fonts") / File;
		if (FPaths::FileExists(Path))
		{
			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			return FSlateFontInfo(Path, Size);
			PRAGMA_ENABLE_DEPRECATION_WARNINGS
		}
		return FCoreStyle::GetDefaultFontStyle(Fallback, Size);
	}
	inline FSlateFontInfo Heading(int32 Size) { return BrandFont(TEXT("Inter-Bold.ttf"), Size, "Bold"); }
	inline FSlateFontInfo Body(int32 Size, bool bStrong = false) { return BrandFont(bStrong ? TEXT("Inter-SemiBold.ttf") : TEXT("Inter-Regular.ttf"), Size, bStrong ? "Bold" : "Regular"); }

	/** Dashboard palette taken from maads-dashboard-figma.svg. */
	namespace Dash
	{
		inline const FLinearColor DBg = FLinearColor::FromSRGBColor(FColor(0x00, 0x17, 0x19));
		inline const FLinearColor Nav = FLinearColor::FromSRGBColor(FColor(0x00, 0x13, 0x15));
		inline const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(0x00, 0xDA, 0xDD));
		inline const FLinearColor TabFill = FLinearColor::FromSRGBColor(FColor(0x00, 0x3D, 0x3E));
		inline const FLinearColor TabText = FLinearColor::FromSRGBColor(FColor(0x00, 0xF2, 0xF3));
		inline const FLinearColor CardFill = FLinearColor::FromSRGBColor(FColor(0x00, 0x26, 0x29));
		inline const FLinearColor CardStroke = FLinearColor::FromSRGBColor(FColor(0x00, 0x7D, 0x80));
		inline const FLinearColor PanelFill = FLinearColor::FromSRGBColor(FColor(0x00, 0x23, 0x26));
		inline const FLinearColor PanelStroke = FLinearColor::FromSRGBColor(FColor(0x00, 0x3F, 0x42));
		inline const FLinearColor ItemFill = FLinearColor::FromSRGBColor(FColor(0x00, 0x19, 0x1C));
		inline const FLinearColor ItemStroke = FLinearColor::FromSRGBColor(FColor(0x2A, 0x46, 0x48));
		inline const FLinearColor ToolFill = FLinearColor::FromSRGBColor(FColor(0x0B, 0x27, 0x2B));
		inline const FLinearColor ToolStroke = FLinearColor::FromSRGBColor(FColor(0x3A, 0x5A, 0x5D));
		inline const FLinearColor DWhite = FLinearColor::FromSRGBColor(FColor(0xF6, 0xFB, 0xFB));
		inline const FLinearColor Eyebrow = FLinearColor::FromSRGBColor(FColor(0xBC, 0xE1, 0xE2));
		inline const FLinearColor Tagline = FLinearColor::FromSRGBColor(FColor(0x9A, 0xD9, 0xDF));
		inline const FLinearColor Body = FLinearColor::FromSRGBColor(FColor(0xD5, 0xED, 0xED));
		inline const FLinearColor Desc = FLinearColor::FromSRGBColor(FColor(0xD4, 0xE8, 0xE9));
		inline const FLinearColor DMuted = FLinearColor::FromSRGBColor(FColor(0x88, 0xA4, 0xA6));
		inline const FLinearColor OnAccent = FLinearColor::FromSRGBColor(FColor(0x00, 0x21, 0x24));
	}

	/** SVG pixel size to Slate font size (Slate renders points at 96 DPI). */
	inline int32 Px(float SvgPx) { return FMath::RoundToInt(SvgPx * 0.75f); }

	/** Vector icon from Resources/Brand/Icons/<Name>.svg, white strokes tinted by the widget. */
	inline const FSlateBrush* Icon(const TCHAR* Name, FVector2D Size)
	{
		static TMap<FString, TSharedPtr<FSlateVectorImageBrush>> Cache;
		const FString Key = FString::Printf(TEXT("%s_%dx%d"), Name, (int32)Size.X, (int32)Size.Y);
		TSharedPtr<FSlateVectorImageBrush>& B = Cache.FindOrAdd(Key);
		if (!B.IsValid())
		{
			B = MakeShared<FSlateVectorImageBrush>(ResourceDir() / TEXT("Brand") / TEXT("Icons") / Name + TEXT(".svg"), Size);
		}
		return B.Get();
	}

	/** Image brush from Resources/Brand (PNG), cached by name. */
	inline const FSlateBrush* Image(const TCHAR* File, FVector2D Size)
	{
		static TMap<FString, TSharedPtr<FSlateDynamicImageBrush>> Cache;
		TSharedPtr<FSlateDynamicImageBrush>& B = Cache.FindOrAdd(File);
		if (!B.IsValid())
		{
			B = MakeShared<FSlateDynamicImageBrush>(FName(*(ResourceDir() / TEXT("Brand") / File)), Size);
		}
		return B.Get();
	}
}
