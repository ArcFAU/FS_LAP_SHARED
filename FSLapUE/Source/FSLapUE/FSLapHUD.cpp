#include "FSLapHUD.h"

#include "RenderUtils.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "FSLapStyle.h"
#include "FSLapVehiclePawn.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeExit.h"
#include "Rendering/SlateRenderer.h"

#include <algorithm>
#include <cmath>

using namespace FSLapStyle;

namespace
{
	FString LapTime(double T)
	{
		const int32 Minutes = FMath::FloorToInt32(T / 60);
		return FString::Printf(TEXT("%d:%06.3f"), Minutes, T - Minutes * 60);
	}

	FString Signed(double D, int32 Decimals)
	{
		return FString::Printf(TEXT("%s%.*f"), D < 0 ? TEXT("-") : TEXT("+"), Decimals, FMath::Abs(D));
	}
}

float AFSLapHUD::TextWidth(const FString& Text, float Size, EFont Face) const
{
	const FSlateFontInfo Info = Font(Face, FMath::Max(1, FMath::RoundToInt32(Size * S)));
	return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Info).X / S + Spacing(Size, Face) * FMath::Max(Text.Len() - 1, 0);
}

float AFSLapHUD::Spacing(float Size, EFont Face)
{
	const float Em = Face == EFont::Head || Face == EFont::Punch ? -0.03f : (Face == EFont::Tech ? 0.08f : 0.0f);
	return Em * Size * 96 / 72;   // font sizes are points
}

void AFSLapHUD::Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, EFont Face, bool bCentre)
{
	if (bCentre)
	{
		X -= TextWidth(Text, Size, Face) / 2;
	}
	FCanvasTextItem Item(FVector2D(X * S, Y * S), FText::FromString(Text), Font(Face, FMath::Max(1, FMath::RoundToInt32(Size * S))), Color);
	Item.Font = CanvasFont;   // the canvas asks a font asset how to draw; the letters come from the file above
	Item.HorizSpacingAdjust = Spacing(Size, Face) * S;
	if (Color.GetLuminance() > 0.1f)   // light text can stand on a bright sky
	{
		Item.EnableShadow(FLinearColor(0, 0, 0, 0.55f));
	}
	Canvas->DrawItem(Item);
}

void AFSLapHUD::Headline(const FString& Text, const FString& Punch, float X, float Y, float Size, const FLinearColor& PunchColor, bool bCentre)
{
	const float Gap = Text.IsEmpty() || Punch.IsEmpty() ? 0 : Size * 0.34f, Width = TextWidth(Text, Size, EFont::Head);
	if (bCentre)
	{
		X -= (Width + Gap + TextWidth(Punch, Size, EFont::Punch)) / 2;
	}
	Label(Text, X, Y, Size, White, EFont::Head);
	Label(Punch, X + Width + Gap, Y, Size, PunchColor, EFont::Punch);
}

void AFSLapHUD::Digits(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, EFont Face)
{
	const float Cell = TextWidth(TEXT("0"), Size, Face);
	for (const TCHAR Char : Text)
	{
		const FString One(1, &Char);
		const float Width = TextWidth(One, Size, Face);
		const bool bDigit = FChar::IsDigit(Char);
		Label(One, X + (bDigit ? (Cell - Width) / 2 : 0), Y, Size, Color, Face);
		X += (bDigit ? Cell : Width) + Spacing(Size, Face);
	}
}

void AFSLapHUD::Box(float X, float Y, float W, float H, const FLinearColor& Color)
{
	DrawRect(Color, X * S, Y * S, W * S, H * S);
}

void AFSLapHUD::Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Line)
{
	Line = FMath::Max(Line, 1 / S);   // at least one pixel
	Box(X, Y, W, Line, Color);
	Box(X, Y + H - Line, W, Line, Color);
	Box(X, Y + Line, Line, H - 2 * Line, Color);
	Box(X + W - Line, Y + Line, Line, H - 2 * Line, Color);
}

void AFSLapHUD::Panel(float X, float Y, float W, float H)
{
	Box(X, Y, W, H, Fade(Surface0, 0.78f));
	Frame(X, Y, W, H, Hairline);
}

void AFSLapHUD::Ring(float X, float Y, float Radius, const FLinearColor& Color)
{
	const int32 Sides = 36;
	for (int32 i = 0; i < Sides; ++i)
	{
		const float A = 2 * PI * i / Sides, B = 2 * PI * (i + 1) / Sides;
		DrawLine((X + Radius * FMath::Cos(A)) * S, (Y + Radius * FMath::Sin(A)) * S, (X + Radius * FMath::Cos(B)) * S, (Y + Radius * FMath::Sin(B)) * S, Color, 1.0f);
	}
}

void AFSLapHUD::ShowMessage(const FString& Title, const FString& Punch, const FString& Sub, float Seconds, bool bSmall, bool bWine)
{
	MessageTitle = Title;
	MessagePunch = Punch;
	MessageSub = Sub;
	MessageTime = Seconds;
	bMessageSmall = bSmall;
	bMessageWine = bWine;
}

void AFSLapHUD::Button(const FString& Text, float X, float Y, float W, float H, int32 Target, bool bPrimary)
{
	const bool bHover = Target == HoverTarget;
	if (bPrimary)
	{
		Box(X, Y, W, H, bHover ? SignalHover : Signal);
	}
	else
	{
		Box(X, Y, W, H, bHover ? White : Fade(Surface0, 0.78f));
		Frame(X, Y, W, H, White, 2);
	}
	Label(Text.ToUpper(), X + W / 2, Y + H / 2 - 13, 16, bHover && !bPrimary ? Ink : White, EFont::Strong, true);
	Targets.Add({ FBox2f(FVector2f(X, Y), FVector2f(X + W, Y + H)), Target });
}

void AFSLapHUD::UpdateMouse(AFSLapVehiclePawn& Vehicle, bool bMenus)
{
	ON_SCOPE_EXIT { Targets.Reset(); };
	HoverTarget = -2;
	if (!PlayerOwner)
	{
		return;
	}
	if (PlayerOwner->bShowMouseCursor != bMenus)   // the cursor only in the menus; driving keeps the mouse captured as before
	{
		PlayerOwner->bShowMouseCursor = bMenus;
		if (bMenus)
		{
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			PlayerOwner->SetInputMode(Mode);
		}
		else
		{
			PlayerOwner->SetInputMode(FInputModeGameOnly());
		}
	}
	float X, Y;
	if (!bMenus || !PlayerOwner->GetMousePosition(X, Y))
	{
		return;
	}
	const FVector2f Mouse(X / S, Y / S);
	for (const TPair<FBox2f, int32>& Target : Targets)
	{
		HoverTarget = Target.Key.IsInside(Mouse) ? Target.Value : HoverTarget;
	}
	// only a moving mouse selects, so a cursor resting on a row never fights the arrow keys. Moving is judged on the
	// screen, not in the window: a window that changes size or place (the display settings) moves under a resting cursor.
	const FVector2f OnScreen(FSlateApplication::Get().GetCursorPos());
	const bool bMoved = bMouseSeen && !OnScreen.Equals(LastMouse, 2);
	LastMouse = OnScreen;
	bMouseSeen = true;
	if (HoverTarget < AFSLapVehiclePawn::MouseBack)
	{
		return;
	}
	if (bMoved)
	{
		Vehicle.MouseHover(HoverTarget);
	}
	const bool bRight = PlayerOwner->WasInputKeyJustPressed(EKeys::RightMouseButton);
	if (bRight || PlayerOwner->WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		Vehicle.MouseClick(HoverTarget, bRight);
	}
}

void AFSLapHUD::DrawMenu(const AFSLapVehiclePawn& Vehicle)
{
	Box(0, 0, 680, ScreenH, Fade(Surface0, 0.88f));
	Headline(TEXT("FS"), TEXT("LAP"), 52, 40, 84, Signal);
	Label(TEXT("FAUmax on the FS events' endurance tracks"), 58, 166, 16, Grey);
	const int32 Rows = AFSLapVehiclePawn::GetMenuRowCount();
	for (int32 i = 0; i < Rows; ++i)
	{
		const float Y = 220 + i * 64;
		const bool bSelected = i == Vehicle.GetMenuIndex();
		if (bSelected)
		{
			Box(44, Y, 592, 56, Signal);
		}
		const bool bTrackRow = i == AFSLapVehiclePawn::GetMenuTrackRow();
		Label(FString(AFSLapVehiclePawn::GetMenuName(i)) + (bTrackRow ? TEXT("   < ") + Vehicle.GetMapName(Vehicle.GetChosenMap()).ToUpper() + TEXT(" >") : FString()), 60, Y + 6, 27, bSelected ? White : Grey, EFont::Head);
		Targets.Add({ FBox2f(FVector2f(44, Y), FVector2f(636, Y + 56)), i });
	}
	const bool bOnTrackRow = Vehicle.GetMenuIndex() == AFSLapVehiclePawn::GetMenuTrackRow();
	const FString Note = FString(AFSLapVehiclePawn::GetMenuNote(Vehicle.GetMenuIndex())) + (bOnTrackRow ? TEXT("\n") + Vehicle.GetMapNote(Vehicle.GetChosenMap()) : FString());
	const float NoteSize = 15 * FMath::Min(1.0f, 578 / FMath::Max(TextWidth(Note, 15, EFont::Body), 1.0f));   // its longest line stays in the panel
	Label(Note, 58, 220 + Rows * 64 + 20, NoteSize, White);
	Label(TEXT("UP / DOWN  choose      ENTER  start      or the mouse"), 58, ScreenH - 62, 14, Grey);
}

void AFSLapHUD::DrawSetup(const AFSLapVehiclePawn& Vehicle)
{
	Box(0, 0, 860, ScreenH, Fade(Surface0, 0.88f));
	const bool bSettings = Vehicle.GetFlow() == EFSLapFlow::Settings;   // the same list, with the pawn's settings rows
	Label(bSettings ? TEXT("SETTINGS") : TEXT("SETUP"), 54, 30, 46, White, EFont::Head);
	const int32 Rows = Vehicle.GetSetupRowCount();
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const float Y = 110 + Row * 34.5f;   // 26 rows above the key help
		const bool bSelected = Row == Vehicle.GetSetupRow();
		if (bSelected)
		{
			Box(44, Y - 2, 780, 33, Signal);
		}
		const FString Text = Vehicle.GetSetupRowText(Row);
		const EFont Face = bSelected ? EFont::Strong : EFont::Body;
		const float Size = 17 * FMath::Min(1.0f, 748 / FMath::Max(TextWidth(Text, 17, Face), 1.0f));   // a long row shrinks into its box
		Label(Text, 60, Y + 14 - Size * 0.8f, Size, bSelected ? White : Grey, Face);
		Targets.Add({ FBox2f(FVector2f(44, Y - 3), FVector2f(824, Y + 30)), Row });
	}
	Button(TEXT("BACK"), 684, 36, 140, 52, AFSLapVehiclePawn::MouseBack);
	Label(bSettings ? TEXT("UP/DOWN  choose    LEFT/RIGHT, ENTER or CLICK  change    ESC  back")
		: TEXT("UP/DOWN  choose    LEFT/RIGHT or RIGHT-CLICK/CLICK  change    R  stock car    ENTER  back"), 58, ScreenH - 52, 12, Grey);
}

void AFSLapHUD::DrawWheel(const AFSLapVehiclePawn& Vehicle)
{
	Box(0, 0, 860, ScreenH, Fade(Surface0, 0.88f));
	Label(TEXT("STEERING WHEEL"), 54, 30, 46, White, EFont::Head);
	Label(Vehicle.GetWheelText(), 58, 130, 19, White);
	Button(TEXT("BACK"), 684, 36, 140, 52, AFSLapVehiclePawn::MouseBack);
	Button(TEXT("NEXT STEP"), 58, ScreenH - 140, 240, 52, 0, true);
	Button(TEXT("TEST FORCE"), 318, ScreenH - 140, 240, 52, 1);
	Label(TEXT("ENTER  next step     RIGHT  test force (hands off the wheel)     ESC  back to setup"), 58, ScreenH - 62, 13, Grey);
}

void AFSLapHUD::DrawTower(const AFSLapVehiclePawn& Vehicle, const HoMoLap::Simulation& Sim)
{
	const float X = 28, Y = 28, W = 430;
	const HoMoLap::Mode Mode = Vehicle.GetRaceMode();
	if (Mode == HoMoLap::Mode::Free)
	{
		Panel(X, Y, W, 240);
		Label(TEXT("FREE ROAM"), X + 18, Y + 12, 17, Grey, EFont::Strong);
		Digits(LapTime(Sim.fr.run || Sim.fr.got100 || Sim.fr.got75 ? Sim.fr.t : 0), X + 16, Y + 34, 54, White, EFont::Head);
		const auto Time = [](double Value, double BestValue) { return Value < 0 ? FString(TEXT("-")) : FString::Printf(TEXT("%.2f s   best %.2f"), Value, BestValue); };
		const float Row = Y + 126;
		Label(TEXT("0-100 km/h"), X + 18, Row, 16, Grey);
		Label(Time(Sim.fr.t100, Sim.fr.b100), X + 170, Row, 16, White, EFont::Strong);
		Label(TEXT("75 m"), X + 18, Row + 34, 16, Grey);
		Label(Time(Sim.fr.t75, Sim.fr.b75), X + 170, Row + 34, 16, White, EFont::Strong);
		Label(TEXT("Top speed"), X + 18, Row + 68, 16, Grey);
		Label(FString::Printf(TEXT("%.0f km/h"), Sim.fr.top * 3.6), X + 170, Row + 68, 16, White, EFont::Strong);
		return;
	}

	const bool bActive = Sim.IsLapActive(), bValid = Sim.IsCurrentLapValid(), bHasLts = Sim.T.ltsLap > 0;
	Panel(X, Y, W, bHasLts ? 344 : 312);
	Label(bActive ? FString::Printf(TEXT("LAP %d"), static_cast<int32>(Sim.laps.size()) + 1) : FString(TEXT("OUT LAP")), X + 18, Y + 12, 17, Grey, EFont::Strong);
	if (bActive && Sim.CurrentLapPenalty() > 0)
	{
		Box(X + 300, Y + 12, 112, 28, Signal);
		Label(FString::Printf(TEXT("+%.0f s"), Sim.CurrentLapPenalty()), X + 356, Y + 13, 15, White, EFont::Strong, true);
	}
	else if (Mode != HoMoLap::Mode::Sim)
	{
		Frame(X + 246, Y + 12, 166, 28, HairlineStrong);
		Label(Mode == HoMoLap::Mode::City ? TEXT("ERLANGEN") : TEXT("ARCADE"), X + 329, Y + 15, 12, Grey, EFont::Tech, true);
	}
	Digits(LapTime(Sim.CurrentLapTime()), X + 16, Y + 34, 54, bActive && !bValid ? Signal : White, EFont::Head);

	// live gaps
	double Gap = 0;
	const bool bLive = bActive && bValid && Sim.CurrentLapTime() > 0.5;
	Label(TEXT("vs your best"), X + 18, Y + 122, 13, Grey);
	if (bLive && Vehicle.GetGapToBest(Gap))
	{
		Digits(Signed(Gap, 2), X + 18, Y + 140, 26, Gap < 0 ? White : Signal, EFont::Head);
	}
	else
	{
		Label(!bActive ? TEXT("from the line") : (bValid ? TEXT("no lap yet") : TEXT("invalid")), X + 18, Y + 148, 16, Grey);
	}
	if (bHasLts)
	{
		Label(FString(TEXT("vs ")) + UTF8_TO_TCHAR(Sim.T.refName) + TEXT(" lap"), X + 228, Y + 122, 13, Grey);
		if (bLive)
		{
			const double ToLts = Sim.CurrentLapTime() + Sim.CurrentLapPenalty() - Sim.T.LtsTimeAt(Sim.LapProgress());
			Digits(Signed(ToLts, 2), X + 228, Y + 140, 26, ToLts < 0 ? White : Signal, EFont::Head);
		}
		else
		{
			Label(bActive ? TEXT("-") : TEXT("from the line"), X + 228, Y + 148, 16, Grey);
		}
	}

	// sectors: white when faster than the best lap's, dark when slower, red on an invalid lap; the one you are in is framed
	const float ChipW = (W - 44) / 3, ChipY = Y + 190;
	for (int32 i = 0; i < 3; ++i)
	{
		const float CX = X + 18 + i * (ChipW + 4);
		const double Done = i < 2 ? Sim.Split(i) : 0;
		const double Sector = i == 1 ? Sim.Split(1) - Sim.Split(0) : Sim.Split(0);
		FLinearColor Back = Surface1, Text = Done > 0 ? White : Grey;
		if (Done > 0)
		{
			const double BestSector = i == 1 ? Vehicle.GetBestSplit(1) - Vehicle.GetBestSplit(0) : Vehicle.GetBestSplit(0);
			if (!bValid)
			{
				Back = Signal;
			}
			else if (Vehicle.GetBestSplit(1) <= 0 || Sector < BestSector)
			{
				Back = White;
				Text = Ink;
			}
		}
		Box(CX, ChipY, ChipW, 36, Back);
		Frame(CX, ChipY, ChipW, 36, bActive && Sim.CurrentSector() == i + 1 ? White : Hairline, bActive && Sim.CurrentSector() == i + 1 ? 2 : 1);
		Label(Done > 0 ? FString::Printf(TEXT("%.2f"), Sector) : FString::Printf(TEXT("S%d"), i + 1), CX + ChipW / 2, ChipY + 5, 16, Text, EFont::Strong, true);
	}

	// last, best, reference
	float Row = Y + 238;
	const auto Item = [&](const TCHAR* Name, const FString& Value, const FLinearColor& Color)
	{
		Label(Name, X + 18, Row, 16, Grey);
		Label(Value, X + 170, Row, 16, Color, EFont::Strong);
		Row += 32;
	};
	if (Sim.laps.empty())
	{
		Item(TEXT("Last"), TEXT("-:--.---"), Grey);
	}
	else
	{
		const HoMoLap::LapResult& Last = Sim.laps.back();
		Item(TEXT("Last"), LapTime(Last.time) + (Last.valid ? TEXT("") : TEXT("  invalid")), Last.valid ? White : Signal);
	}
	Item(TEXT("Best"), Vehicle.GetBestLap() > 0 ? LapTime(Vehicle.GetBestLap()) : FString(TEXT("-:--.---")), White);
	if (bHasLts)
	{
		Item(*Vehicle.GetLtsLabel(), LapTime(Sim.T.ltsLap), Grey);
	}
}

void AFSLapHUD::DrawMinimap(const HoMoLap::Simulation& Sim, bool bFull)
{
	const HoMoLap::Track& T = Sim.T;
	const bool bGrid = !T.streetX.empty();
	const bool bAround = !bFull && T.city && !T.mapX.empty();   // a whole real city is too big for the panel: 1.8 km around the car
	double X0 = bGrid ? T.streetX.front() : (T.city ? T.APRON[0] : *std::min_element(T.x.begin(), T.x.end())), X1 = bGrid ? T.streetX.back() : (T.city ? T.APRON[2] : *std::max_element(T.x.begin(), T.x.end()));
	double Y0 = bGrid ? T.streetY.front() : (T.city ? T.APRON[1] : *std::min_element(T.y.begin(), T.y.end())), Y1 = bGrid ? T.streetY.back() : (T.city ? T.APRON[3] : *std::max_element(T.y.begin(), T.y.end()));
	if (bFull && !T.mapX.empty())   // a real city: all of its ground
	{
		X0 = T.tx0; X1 = T.tx0 + (T.tnx - 1) * T.tstep; Y0 = T.ty0; Y1 = T.ty0 + (T.tny - 1) * T.tstep;
	}
	const float Width = bFull ? ScreenW - 160 : 300, Height = bFull ? ScreenH - 200 : 190, Left = bFull ? 80 : ScreenW - Width - 42, Top = bFull ? 110 : 42;
	const float Thick = bFull ? 1.5f : 1.0f;   // lines and the car's arrow
	const double HalfW = 900, HalfH = HalfW * Height / Width;
	if (bAround)
	{
		X0 = Sim.c.x - HalfW; X1 = Sim.c.x + HalfW; Y0 = Sim.c.y - HalfH; Y1 = Sim.c.y + HalfH;
	}
	// around the car the map turns with it, its heading up (the screen's -y); the whole maps stay north up
	const double Rot = bAround ? -UE_DOUBLE_HALF_PI - Sim.c.h : 0, CosR = FMath::Cos(Rot), SinR = FMath::Sin(Rot);
	const auto Local = [&](double X, double Y) { const double Dx = X - Sim.c.x, Dy = Y - Sim.c.y; return FVector2D(Dx * CosR - Dy * SinR, Dx * SinR + Dy * CosR); };
	const auto Shown = [&](double X, double Y) { const FVector2D L = Local(X, Y); return FMath::Abs(L.X) <= HalfW && FMath::Abs(L.Y) <= HalfH; };   // around the car only
	const double Scale = FMath::Min(Width / (X1 - X0), Height / (Y1 - Y0));
	const float OffsetX = Left + (Width - (X1 - X0) * Scale) / 2, OffsetY = Top + (Height - (Y1 - Y0) * Scale) / 2;
	const auto Point = [&](double X, double Y)
	{
		if (bAround)
		{
			const FVector2D L = Local(X, Y);
			return FVector2D((Left + Width / 2 + L.X * Scale) * S, (Top + Height / 2 + L.Y * Scale) * S);
		}
		return FVector2D((OffsetX + (X - X0) * Scale) * S, (OffsetY + (Y - Y0) * Scale) * S);
	};
	if (bFull)
	{
		Box(0, 0, ScreenW, ScreenH, Fade(Surface0, 0.92f));
		Label(FString::Printf(TEXT("%s  -  %s m lap"), UTF8_TO_TCHAR(T.name), *FString::FormatAsNumber(FMath::RoundToInt32(T.LEN))).ToUpper(), 78, 36, 34, White, EFont::Head);
		Label(MapKey + TEXT("  close"), ScreenW - 240, 52, 16, Grey);
	}
	else
	{
		Panel(Left - 14, Top - 14, Width + 28, Height + 62);
	}
	for (const double X : T.streetX)
	{
		const FVector2D A = Point(X, Y0), B = Point(X, Y1);
		DrawLine(A.X, A.Y, B.X, B.Y, Grey * 0.45f, 1.0f * S);
	}
	for (const double Y : T.streetY)
	{
		const FVector2D A = Point(X0, Y), B = Point(X1, Y);
		DrawLine(A.X, A.Y, B.X, B.Y, Grey * 0.45f, 1.0f * S);
	}
	const auto Lines = [&](const std::vector<double>& Xs, const std::vector<double>& Ys, const FLinearColor& Color, float Width)
	{
		for (size_t i = 0; i + 1 < Xs.size(); ++i)
		{
			if (Xs[i] < 1e8 && Xs[i + 1] < 1e8 && (!bAround || (Shown(Xs[i], Ys[i]) && Shown(Xs[i + 1], Ys[i + 1]))))   // 1e9 marks a break between lines
			{
				const FVector2D A = Point(Xs[i], Ys[i]), B = Point(Xs[i + 1], Ys[i + 1]);
				DrawLine(A.X, A.Y, B.X, B.Y, Color, Width * S);
			}
		}
	};
	Lines(T.mapX, T.mapY, Grey * 0.3f, Thick);    // a real city's smaller streets
	Lines(T.roadX, T.roadY, Grey * 0.6f, 2.0f * Thick);   // the main roads
	const int32 Step = FMath::Max(1, T.N / 240);   // about 240 line pieces, whatever the lap length
	for (int32 i = 0; i < T.N; i += Step)
	{
		const int32 Next = (i + Step) % T.N;
		if (bAround && (!Shown(T.x[i], T.y[i]) || !Shown(T.x[Next], T.y[Next])))
		{
			continue;
		}
		const FVector2D A = Point(T.x[i], T.y[i]), B = Point(T.x[Next], T.y[Next]);
		DrawLine(A.X, A.Y, B.X, B.Y, White, 2.0f * Thick * S);
	}
	const FVector2D Start = Point(T.x[0], T.y[0]), Car = Point(Sim.c.x, Sim.c.y);
	if (!bAround || Shown(T.x[0], T.y[0]))
	{
		DrawRect(White, Start.X - 3 * S, Start.Y - 8 * S, 6 * S, 16 * S);
	}
	// the car: an arrow along its heading (the map has x to the right and y down, as the world seen from above)
	const FVector2D Ahead(FMath::Cos(Sim.c.h + Rot), FMath::Sin(Sim.c.h + Rot)), Side(-Ahead.Y, Ahead.X);
	const float Arrow = Thick * S;
	const FVector2D Tip = Car + Ahead * 15 * Arrow, Notch = Car - Ahead * 4 * Arrow, Tail = Car - Ahead * 9 * Arrow;
	FCanvasTriangleItem LeftHalf(Tip, Tail - Side * 9 * Arrow, Notch, GWhiteTexture), RightHalf(Tip, Notch, Tail + Side * 9 * Arrow, GWhiteTexture);
	LeftHalf.SetColor(Signal);
	RightHalf.SetColor(Signal);
	Canvas->DrawItem(LeftHalf);
	Canvas->DrawItem(RightHalf);
	if (bFull)
	{
		return;
	}
	Label(FString::Printf(TEXT("%s  -  %s m"), T.city ? *(FString(UTF8_TO_TCHAR(T.name)) + TEXT(" circuit")) : *(FString(UTF8_TO_TCHAR(T.name)) + TEXT(" endurance")), *FString::FormatAsNumber(FMath::RoundToInt32(T.LEN))), Left, Top + Height + 16, 13, Grey);
}

void AFSLapHUD::DrawSpeedo(const HoMoLap::Simulation& Sim)
{
	const float X = 44, Y = ScreenH - 238, W = 430;
	const double Top = Sim.C.vMotor * (Sim.arcade ? 1.45 : 1.0);
	const float Rev = FMath::Clamp(static_cast<float>(FMath::Abs(Sim.c.vx) / Top), 0.0f, 1.0f);
	const float Power = FMath::Clamp(static_cast<float>(Sim.c.power / (Sim.C.Pmax * (Sim.arcade ? 1.75 : 1.0))), 0.0f, 1.0f);
	Panel(X - 16, Y - 10, W + 32, 192);
	Digits(FString::FromInt(FMath::RoundToInt32(FMath::Abs(Sim.c.vx) * 3.6)), X + 2, Y + 14, 80, White, EFont::Head);
	Label(TEXT("KM/H"), X + 262, Y + 94, 14, Grey, EFont::Tech);
	Label(FString::Printf(TEXT("%.0f kW"), Sim.c.power / 1000), X + 260, Y + 46, 21, White, EFont::Strong);
	// the rev bar: segments, red near the motor's limit
	const int32 Segments = 26;
	for (int32 i = 0; i < Segments; ++i)
	{
		const bool bLit = (i + 0.5f) / Segments < Rev;
		Box(X + 3 + i * 16.5f, Y + 144, 12, 16, bLit ? (i >= Segments - 5 ? Signal : White) : Hairline);
	}
	Box(X + 3, Y + 166, 424.5f * Power, 5, Grey);
	// the driver's inputs as the car gets them: throttle and brake upright, the steering from the middle
	const auto Pedal = [&](float PedalX, double Value, const FLinearColor& Color)
	{
		const float H = 92 * FMath::Clamp(static_cast<float>(Value), 0.0f, 1.0f);
		Box(PedalX, Y + 32, 14, 92, Hairline);
		Box(PedalX, Y + 124 - H, 14, H, Color);
	};
	Pedal(X + 391, Sim.c.brk, Signal);
	Pedal(X + 413, Sim.c.thr, White);
	const float Steer = FMath::Clamp(static_cast<float>(Sim.c.st), -1.0f, 1.0f) * W / 2;
	Box(X, Y + 6, W, 8, Hairline);
	Box(X + W / 2 + FMath::Min(Steer, 0.0f), Y + 6, FMath::Abs(Steer), 8, White);
	Box(X + W / 2 - 1, Y + 2, 2, 16, White);
}

void AFSLapHUD::DrawAero(const HoMoLap::Simulation& Sim)
{
	const float W = 486, H = 186, X = ScreenW - W - 28, Y = ScreenH - H - 56;
	Panel(X, Y, W, H);
	const float CX = X + 98, CY = Y + H / 2, R = 78, PerG = R / 3;   // 3 g to the edge
	for (int32 G = 1; G <= 3; ++G)
	{
		Ring(CX, CY, G * PerG, Grey * 0.12f);   // lines ignore the alpha: dark grey, so the white limit stands out
	}
	Box(CX - R, CY, 2 * R, 1, FLinearColor(1, 1, 1, 0.16f));
	Box(CX, CY - R, 1, 2 * R, FLinearColor(1, 1, 1, 0.16f));
	const double Limit = (Sim.c.capF + Sim.c.capR) / (Sim.C.m * 9.81);
	Ring(CX, CY, FMath::Min(static_cast<float>(Limit), 3.2f) * PerG, White);
	for (int32 i = 0; i < GTrail.Num(); ++i)
	{
		FLinearColor Dot = Grey;
		Dot.A = 0.1f + 0.6f * i / GTrail.Num();
		Box(CX + GTrail[i].X * PerG - 1.5f, CY - GTrail[i].Y * PerG - 1.5f, 3, 3, Dot);
	}
	if (GTrail.Num())
	{
		Box(CX + GTrail.Last().X * PerG - 3, CY - GTrail.Last().Y * PerG - 3, 8, 8, Signal);
	}
	float Row = Y + 14;
	const auto Item = [&](const TCHAR* Name, const FString& Value)
	{
		Label(Name, X + 200, Row, 13, Grey);
		Label(Value, X + 376, Row - 1, 14, White, EFont::Strong);
		Row += 33;
	};
	Item(TEXT("Downforce"), FString::Printf(TEXT("%.0f N"), Sim.c.Fdown));
	Item(TEXT("Drag"), FString::Printf(TEXT("%.0f N"), Sim.c.Fdrag));
	Item(TEXT("ClA with yaw loss"), FString::Printf(TEXT("%.2f m2"), Sim.c.ClAe));
	Item(TEXT("Body slip"), FString::Printf(TEXT("%.1f deg"), FMath::RadiansToDegrees(FMath::Abs(Sim.c.beta))));
	Item(TEXT("Grip limit"), FString::Printf(TEXT("%.2f g"), Limit));
}

void AFSLapHUD::DrawLights(const AFSLapVehiclePawn& Vehicle)
{
	const float Radius = 34, Gap = 26, Width = 5 * 2 * Radius + 4 * Gap, Y = 150;
	const float X0 = (ScreenW - Width) / 2;
	Box(X0 - 26, Y - Radius - 22, Width + 52, 2 * Radius + 44, Fade(Surface0, 0.78f));
	for (int32 i = 0; i < 5; ++i)
	{
		const FLinearColor Color = i < Vehicle.GetLights() ? Signal : Surface1;
		FCanvasNGonItem Light(FVector2D((X0 + Radius + i * (2 * Radius + Gap)) * S, Y * S), FVector2D(Radius * S, Radius * S), 32, Color);
		Canvas->DrawItem(Light);
	}
}

void AFSLapHUD::UpdateMessages(const AFSLapVehiclePawn& Vehicle, const HoMoLap::Simulation& Sim, float DeltaSeconds)
{
	MessageTime = FMath::Max(0.0f, MessageTime - DeltaSeconds);
	const uint8 Flow = static_cast<uint8>(Vehicle.GetFlow());
	if (LastSim != &Sim)   // a new race
	{
		LastSim = &Sim;
		LastSplits[0] = LastSplits[1] = 0;
		LastLaps = 0;
		LastCones = LastOff = 0;
		bLastValid = true;
		bLastGot100 = bLastGot75 = false;
		GTrail.Reset();
		MessageTime = 0;
	}
	if (Vehicle.GetFlow() == EFSLapFlow::Race && LastFlow == static_cast<uint8>(EFSLapFlow::Countdown))
	{
		ShowMessage(FString(), TEXT("GO"), FString(), 0.9f, false);
	}
	LastFlow = Flow;
	if (Vehicle.GetFlow() != EFSLapFlow::Race)
	{
		return;
	}

	if (Sim.fr.got100 && !bLastGot100)
	{
		ShowMessage(TEXT("0-100 KM/H"), FString::Printf(TEXT("%.2f S"), Sim.fr.t100), FString(), 1.6f, true);
	}
	if (Sim.fr.got75 && !bLastGot75)
	{
		ShowMessage(TEXT("75 M"), FString::Printf(TEXT("%.3f S"), Sim.fr.t75), FString::Printf(TEXT("%.0f km/h"), FMath::Abs(Sim.c.vx) * 3.6), 1.6f, true);
	}
	bLastGot100 = Sim.fr.got100;
	bLastGot75 = Sim.fr.got75;
	if (Sim.isFree)
	{
		return;
	}

	for (int32 i = 0; i < 2; ++i)
	{
		if (Sim.Split(i) > 0 && LastSplits[i] == 0 && Sim.IsCurrentLapValid())
		{
			const double BestSplit = Vehicle.GetBestSplit(i);
			const FString Sub = Sim.T.ltsLap > 0 ? Signed(Sim.Split(i) - Sim.T.ltsSplit[i], 2) + TEXT(" to the ") + UTF8_TO_TCHAR(Sim.T.refName) + TEXT(" lap") : FString();
			if (BestSplit > 0)
			{
				const double Gap = Sim.Split(i) - BestSplit;
				// a gain in white, lost time in red
				ShowMessage(FString::Printf(TEXT("SECTOR %d"), i + 1) + (Gap < 0 ? TEXT("  ") + Signed(Gap, 2) : FString()), Gap < 0 ? FString() : Signed(Gap, 2), Sub, 1.6f, true);
			}
			else
			{
				ShowMessage(FString::Printf(TEXT("SECTOR %d"), i + 1), FString(), Sub, 1.6f, true);
			}
		}
		LastSplits[i] = Sim.Split(i);
	}
	if (Sim.laps.size() > LastLaps)
	{
		const HoMoLap::LapResult& Lap = Sim.laps.back();
		const FString Penalty = Lap.pen > 0 ? FString::Printf(TEXT("  incl. +%.0f s"), Lap.pen) : FString();
		if (!Lap.valid)
		{
			ShowMessage(TEXT("LAP"), TEXT("INVALID"), LapTime(Lap.time) + TEXT("  -  not counted"), 2.4f, false, true);
		}
		else if (FMath::Abs(Vehicle.GetBestLap() - Lap.time) < 1e-6)
		{
			ShowMessage(TEXT("NEW"), TEXT("BEST LAP"), LapTime(Lap.time) + Penalty, 2.6f, false);
		}
		else
		{
			ShowMessage(LapTime(Lap.time), FString(), Signed(Lap.time - Vehicle.GetBestLap(), 3) + TEXT(" to your best") + Penalty, 2.4f, false);
		}
		LastLaps = Sim.laps.size();
		LastCones = LastOff = 0;
	}
	if (Sim.CurrentLapCones() > LastCones)
	{
		ShowMessage(TEXT("CONE"), TEXT("DOWN"), TEXT("+2 s  -  D 10.1.4"), 1.2f, true, true);
	}
	if (Sim.CurrentLapOffCourse() > LastOff)
	{
		ShowMessage(TEXT("OFF"), TEXT("COURSE"), TEXT("+10 s  -  all four wheels outside the cones, D 10.1.5"), 1.6f, true, true);
	}
	if (Sim.IsLapActive() && !Sim.IsCurrentLapValid() && bLastValid && !Sim.T.city)   // the city is open: leaving the circuit is not a fault
	{
		ShowMessage(TEXT("TRACK"), TEXT("CUT"), TEXT("This lap will not count"), 1.8f, true, true);
	}
	LastCones = Sim.CurrentLapCones();
	LastOff = Sim.CurrentLapOffCourse();
	bLastValid = !Sim.IsLapActive() || Sim.IsCurrentLapValid();
}

void AFSLapHUD::DrawHUD()
{
	Super::DrawHUD();

	AFSLapVehiclePawn* Vehicle = Cast<AFSLapVehiclePawn>(GetOwningPawn());
	const HoMoLap::Simulation* Sim = Vehicle ? Vehicle->GetSimulation() : nullptr;
	if (!CanvasFont)
	{
		CanvasFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	}
	if (!Sim || !Canvas || !CanvasFont)
	{
		return;
	}
	S = Canvas->ClipY / 1080.0f;
	ScreenW = Canvas->ClipX / S;
	ScreenH = 1080.0f;
	const float DeltaSeconds = GetWorld()->GetDeltaSeconds();
	const EFSLapFlow Flow = Vehicle->GetFlow();
	ON_SCOPE_EXIT { UpdateMouse(*Vehicle, Flow == EFSLapFlow::Menu || Flow == EFSLapFlow::Setup || Flow == EFSLapFlow::Settings || Flow == EFSLapFlow::Wheel || Flow == EFSLapFlow::Paused || Flow == EFSLapFlow::Driver); };

	if (Vehicle->GetFlow() == EFSLapFlow::Menu)
	{
		DrawMenu(*Vehicle);
		return;
	}
	if (Vehicle->GetFlow() == EFSLapFlow::Setup || Vehicle->GetFlow() == EFSLapFlow::Settings)
	{
		DrawSetup(*Vehicle);
		return;
	}
	if (Vehicle->GetFlow() == EFSLapFlow::Driver)   // the prompt itself is a Slate text box (FSLapParty.cpp)
	{
		Box(0, 0, ScreenW, ScreenH, Fade(Surface0, 0.88f));
		return;
	}
	if (Vehicle->GetFlow() == EFSLapFlow::Wheel)
	{
		DrawWheel(*Vehicle);
		return;
	}

	if (Vehicle->GetFlow() == EFSLapFlow::Replay)
	{
		Panel(ScreenW / 2 - 290, 30, 580, 96);
		Headline(TEXT("REPLAY"), LapTime(Vehicle->GetBestLap()), ScreenW / 2, 34, 34, Signal, true);
		Label(TEXT("ESC  back"), ScreenW / 2, 92, 14, Grey, EFont::Body, true);
		return;
	}

	UpdateMessages(*Vehicle, *Sim, DeltaSeconds);
	if (Vehicle->GetFlow() == EFSLapFlow::Race)
	{
		GTrail.Add(FVector2f(Sim->c.ay / 9.81, Sim->c.ax / 9.81));
		if (GTrail.Num() > 90)
		{
			GTrail.RemoveAt(0);
		}
	}

	if (!Sim->T.city || (Sim->IsLapActive() && Sim->IsCurrentLapValid()))   // roaming the city needs no lap panel, only driving the circuit does
	{
		DrawTower(*Vehicle, *Sim);
	}
	DrawSpeedo(*Sim);
	if (Vehicle->GetRaceMode() == HoMoLap::Mode::Sim)   // engineering data: the sim wants it, arcade and the city do not
	{
		DrawAero(*Sim);
	}
	if (Vehicle->GetRaceMode() != HoMoLap::Mode::Free)
	{
		DrawMinimap(*Sim);
		// wrong way: moving backwards along the circuit for most of a second
		const double Along = Sim->c.vx * FMath::Cos(Sim->c.h - Sim->T.PoseAt(Sim->c.s).h);
		WrongWayTime = Along < -1.5 ? WrongWayTime + DeltaSeconds : 0;
		if (WrongWayTime > 0.8f && MessageTime <= 0 && !Sim->T.city)
		{
			ShowMessage(TEXT("WRONG"), TEXT("WAY"), TEXT("Turn around or press R"), 0.6f, false, true);
		}
	}
	if (Vehicle->IsMapShown())
	{
		MapKey = Vehicle->GetKeyName(EFSLapKey::Map);
		DrawMinimap(*Sim, true);
	}
	if (MessageTime > 0)
	{
		const float BannerH = bMessageSmall ? 112 : 164;
		Box(ScreenW / 2 - 440, 226, 880, BannerH, bMessageWine ? Fade(Wine, 0.94f) : Fade(Surface0, 0.82f));
		Headline(MessageTitle, MessagePunch, ScreenW / 2, MessageSub.IsEmpty() ? 226 + BannerH / 2 - (bMessageSmall ? 34 : 62) : (bMessageSmall ? 232 : 226), bMessageSmall ? 40 : 74, bMessageWine ? White : Signal, true);
		Label(MessageSub, ScreenW / 2, bMessageSmall ? 298 : 342, 18, White, EFont::Strong, true);
	}
	if (!Vehicle->GetDriver().IsEmpty())   // the party mode: whose run this is, so a wrong name is noticed
	{
		Label(TEXT("DRIVER  ") + Vehicle->GetDriver(), ScreenW / 2, 44, 18, White, EFont::Strong, true);
	}
	if (Vehicle->IsSil())   // which VCU drives the motors and the inverters' states, or what is missing
	{
		Label(Vehicle->GetSilStatus(), ScreenW / 2, 14, 15, White, EFont::Strong, true);
	}
	// the key help with the keys as the settings screen has them
	const auto Key = [Vehicle](int32 Item) { return Vehicle->GetKeyName(Item); };
	if (FMath::Abs(Sim->c.vx) < 2) Label(FString::Printf(TEXT("%s %s %s %s / ARROWS  drive     %s  handbrake     %s  camera     NUMPAD 4 6 8 (hold)  side / front     %s  back on track     %s  map     ESC  pause"),
		*Key(EFSLapKey::Throttle), *Key(EFSLapKey::SteerLeft), *Key(EFSLapKey::Brake), *Key(EFSLapKey::SteerRight), *Key(EFSLapKey::Handbrake), *Key(EFSLapKey::Camera), *Key(EFSLapKey::Reset), *Key(EFSLapKey::Map)), ScreenW / 2, ScreenH - 32, 12, White, EFont::Body, true);

	if (Vehicle->GetFlow() == EFSLapFlow::Countdown)
	{
		DrawLights(*Vehicle);
	}
	else if (Vehicle->GetFlow() == EFSLapFlow::Paused)
	{
		Box(0, 0, ScreenW, ScreenH, Fade(Surface0, 0.78f));
		Label(TEXT("PAUSED"), ScreenW / 2, 372, 90, White, EFont::Head, true);
		// the pause items in the pawn's MouseClick order: ENTER, R, B, M
		const FString Items[] = { TEXT("ENTER  resume"), Key(EFSLapKey::Reset) + TEXT("  restart"), Key(EFSLapKey::Replay) + TEXT("  replay best lap"), Key(EFSLapKey::Menu) + TEXT("  menu") };
		float Y = 530;
		for (int32 i = 0; i < UE_ARRAY_COUNT(Items); ++i)
		{
			if (i != 2 || Vehicle->CanReplay())
			{
				Button(Items[i], ScreenW / 2 - 200, Y, 400, 52, i, i == 0);
				Y += 68;
			}
		}
	}
}
