#pragma once

#include "CoreMinimal.h"
#include "FSLapStyle.h"
#include "GameFramework/HUD.h"
#include "FSLapHUD.generated.h"

class AFSLapVehiclePawn;
class UFont;
namespace HoMoLap { class Simulation; }

/** In the look of the design system (FSLapStyle.h): timing tower, map, speedometer, g-g plot and aero readouts, start lights and big messages. */
UCLASS()
class FSLAPUE_API AFSLapHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	// All positions and sizes are for a 1080-line screen and scaled from there.
	using EFont = FSLapStyle::EFont;
	static float Spacing(float Size, EFont Face);   // between letters: headlines tighter, technical markers wider
	float TextWidth(const FString& Text, float Size, EFont Face) const;
	void Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, EFont Face = EFont::Body, bool bCentre = false);
	void Headline(const FString& Text, const FString& Punch, float X, float Y, float Size, const FLinearColor& PunchColor, bool bCentre = false);   // white, with the punch word in italics
	void Digits(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, EFont Face);   // running numbers: every digit as wide as a 0, so they don't jitter
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	void Panel(float X, float Y, float W, float H);
	void Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Line = 1);
	void Ring(float X, float Y, float Radius, const FLinearColor& Color);
	void DrawMenu(const AFSLapVehiclePawn& Vehicle);
	void DrawSetup(const AFSLapVehiclePawn& Vehicle);
	void DrawWheel(const AFSLapVehiclePawn& Vehicle);
	void DrawTower(const AFSLapVehiclePawn& Vehicle, const HoMoLap::Simulation& Sim);
	void DrawMinimap(const HoMoLap::Simulation& Sim, bool bFull = false);   // bFull: the whole map over the screen
	void DrawSpeedo(const HoMoLap::Simulation& Sim);
	void DrawAero(const HoMoLap::Simulation& Sim);
	void DrawLights(const AFSLapVehiclePawn& Vehicle);
	void UpdateMessages(const AFSLapVehiclePawn& Vehicle, const HoMoLap::Simulation& Sim, float DeltaSeconds);
	void ShowMessage(const FString& Title, const FString& Punch, const FString& Sub, float Seconds, bool bSmall, bool bWine = false);   // bWine: penalties and invalid laps
	void Button(const FString& Text, float X, float Y, float W, float H, int32 Target, bool bPrimary = false);   // a clickable box, lit while the mouse is over it; primary: filled red
	void UpdateMouse(AFSLapVehiclePawn& Vehicle, bool bMenus);   // the cursor in the menus; hover and clicks go to the pawn

	TArray<TPair<FBox2f, int32>> Targets;   // what this frame drew that the mouse can click, in layout units
	FVector2f LastMouse = FVector2f::ZeroVector;   // on the screen (a second monitor can be at negative positions)
	bool bMouseSeen = false;
	int32 HoverTarget = -2;   // under the mouse last frame; -2: nothing (MouseBack is -1)

	UPROPERTY()
	UFont* CanvasFont = nullptr;

	float S = 1;   // screen scale
	float ScreenW = 1920, ScreenH = 1080;
	float WrongWayTime = 0;
	FString MapKey;   // the key that closes the whole map, for its caption

	FString MessageTitle, MessagePunch, MessageSub;
	float MessageTime = 0;
	bool bMessageSmall = false, bMessageWine = false;

	// what the simulation looked like last frame, to turn changes into messages
	const HoMoLap::Simulation* LastSim = nullptr;
	double LastSplits[2] = { 0, 0 };
	size_t LastLaps = 0;
	int32 LastCones = 0, LastOff = 0;
	bool bLastValid = true, bLastGot100 = false, bLastGot75 = false;
	uint8 LastFlow = 0;

	TArray<FVector2f> GTrail;
};
