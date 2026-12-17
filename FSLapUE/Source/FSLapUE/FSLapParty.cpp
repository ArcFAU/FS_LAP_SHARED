// The party mode of AFSLapVehiclePawn (-FSLapParty, Play Party.bat): guests take turns on one PC. Every hot lap, SIL or arcade run
// from the menu first asks who is driving; FSLapLog then keeps everything they drive under that name in Saved/RunsParty.
#include "FSLapVehiclePawn.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "FSLapStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// what can name a folder and stand in a JSON string
	FString CleanName(const FString& Typed)
	{
		FString Name;
		for (const TCHAR Char : Typed)
		{
			if (Char >= 32 && Char != 127 && !FCString::Strchr(TEXT("\"\\/:*?<>|"), Char))
			{
				Name += Char;
			}
		}
		Name = Name.Left(40).TrimStartAndEnd();
		while (Name.RemoveFromEnd(TEXT(".")) || Name.RemoveFromEnd(TEXT(" ")))
		{
		}
		return Name;
	}

	TSharedRef<SWidget> Line(const TCHAR* Text, int32 Size, const FLinearColor& Color, FSLapStyle::EFont Face)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(FSLapStyle::Font(Face, Size)).ColorAndOpacity(Color).Justification(ETextJustify::Center);
	}

	// the design system's input field: dark, square, a red line while it has the focus (here always)
	const FEditableTextBoxStyle& BoxStyle()
	{
		static const FEditableTextBoxStyle Style = []
		{
			const FSlateRoundedBoxBrush Field(FSLapStyle::Surface0, 0.0f, FSLapStyle::Signal, 2.0f);
			return FEditableTextBoxStyle(FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox"))
				.SetBackgroundImageNormal(Field).SetBackgroundImageHovered(Field).SetBackgroundImageFocused(Field)
				.SetBackgroundColor(FLinearColor::White).SetForegroundColor(FSLapStyle::White).SetFocusedForegroundColor(FSLapStyle::White).SetPadding(FMargin(16, 10));
		}();
		return Style;
	}
}

void AFSLapVehiclePawn::AskDriver()
{
	Flow = EFSLapFlow::Driver;
	DriverAnswer.Reset();
	// a real text box: it knows the keyboard's layout (umlauts), and while it has the focus no key reaches the game
	DriverPrompt = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(760.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0)[ Line(TEXT("WHO IS"), 44, FSLapStyle::White, FSLapStyle::EFont::Head) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Line(TEXT("DRIVING?"), 44, FSLapStyle::Signal, FSLapStyle::EFont::Punch) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 24)
			[
				SAssignNew(DriverBox, SEditableTextBox)
				.Text(FText::FromString(Driver))
				.Style(&BoxStyle())
				.Font(FSLapStyle::Font(FSLapStyle::EFont::Strong, 28))
				.SelectAllTextWhenFocused(true)
				.ClearKeyboardFocusOnCommit(false)
				.OnKeyDownHandler_Lambda([this](const FGeometry&, const FKeyEvent& Key)
				{
					if (Key.GetKey() == EKeys::Escape)
					{
						DriverAnswer = false;
						return FReply::Handled();
					}
					return Key.GetKey() == EKeys::Enter && Key.IsRepeat() ? FReply::Handled() : FReply::Unhandled();   // the ENTER of the menu, still held
				})
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How)
				{
					if (How == ETextCommit::OnEnter)
					{
						DriverAnswer = true;
					}
				})
			]
			+ SVerticalBox::Slot().AutoHeight()[ Line(TEXT("Type your name.   ENTER  start      ESC  back"), 16, FSLapStyle::White, FSLapStyle::EFont::Body) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)[ Line(TEXT("Your name and everything you drive are saved for the team."), 13, FSLapStyle::Grey, FSLapStyle::EFont::Body) ]
		]
	];
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(DriverPrompt.ToSharedRef(), 10);
}

void AFSLapVehiclePawn::UpdateDriverPrompt()
{
	if (Flow != EFSLapFlow::Driver)
	{
		return;
	}
	const FString Name = CleanName(DriverBox->GetText().ToString());
	if (DriverAnswer.Get(false) && Name.IsEmpty())
	{
		DriverAnswer.Reset();   // no run without a name
	}
	if (!DriverAnswer.IsSet())
	{
		if (!DriverBox->HasAnyUserFocusOrFocusedDescendants())   // just opened, or a click beside it
		{
			FSlateApplication::Get().SetKeyboardFocus(DriverBox);
		}
		return;
	}
	GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(DriverPrompt.ToSharedRef());
	DriverPrompt.Reset();
	DriverBox.Reset();
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
	Flow = EFSLapFlow::Menu;
	if (DriverAnswer.GetValue())
	{
		Driver = Name;
		StartMenuRace();
	}
}
