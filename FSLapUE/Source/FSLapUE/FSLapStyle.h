#pragma once

#include "CoreMinimal.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"

/** The colours and fonts of High Voltage Motorsports' design system. No other colours or fonts on the screen, and no rounded corners. */
namespace FSLapStyle
{
	inline FLinearColor Hex(uint8 R, uint8 G, uint8 B, float A = 1.0f)
	{
		FLinearColor Color = FLinearColor::FromSRGBColor(FColor(R, G, B));
		Color.A = A;
		return Color;
	}

	// Signal: the one thing that matters (the choice, the punch word, lost time), never small text. Wine: surfaces, only white text on it.
	const FLinearColor White = FLinearColor::White, Grey = Hex(0xb8, 0xb2, 0xac), Ink = Hex(0x0b, 0x0b, 0x0c);
	const FLinearColor Signal = Hex(0xe3, 0x00, 0x0f), SignalHover = Hex(0xff, 0x1b, 0x2a), Wine = Hex(0x80, 0x00, 0x00);
	const FLinearColor Surface0 = Hex(0x0a, 0x0a, 0x0b), Surface1 = Hex(0x14, 0x14, 0x16);
	const FLinearColor Hairline(1, 1, 1, 0.24f), HairlineStrong(1, 1, 1, 0.40f);

	inline FLinearColor Fade(FLinearColor Color, float A)
	{
		Color.A = A;
		return Color;
	}

	enum class EFont : uint8 { Body, Strong, Head, Punch, Tech };   // Montserrat 500, 800, 900, 900 italic; Michroma for short technical markers

	inline FSlateFontInfo Font(EFont Face, float Size)
	{
		static const auto Load = [](const TCHAR* Name)
		{
			return MakeShared<FStandaloneCompositeFont>(NAME_None, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("FS/Fonts") / Name), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		};
		static const TSharedRef<const FCompositeFont> Fonts[] = { Load(TEXT("Montserrat-Medium.ttf")), Load(TEXT("Montserrat-ExtraBold.ttf")), Load(TEXT("Montserrat-Black.ttf")),
			Load(TEXT("Montserrat-BlackItalic.ttf")), Load(TEXT("Michroma-Regular.ttf")) };
		return FSlateFontInfo(Fonts[static_cast<int32>(Face)], Size);
	}
}
