// The party mode of AFSLapVehiclePawn (-FSLapParty, Play Party.bat): guests take turns on one PC. Every hot lap, SIL or arcade run
// from the menu first asks who is driving; FSLapLog then keeps everything they drive under that name in Saved/RunsParty.
#include "FSLapVehiclePawn.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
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

	TSharedRef<SWidget> Line(const TCHAR* Text, int32 Size, const FLinearColor& Color)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Bold", Size)).ColorAndOpacity(Color).Justification(ETextJustify::Center);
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
			+ SVerticalBox::Slot().AutoHeight()[ Line(TEXT("WHO IS DRIVING?"), 44, FLinearColor::White) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 24)
			[
				SAssignNew(DriverBox, SEditableTextBox)
				.Text(FText::FromString(Driver))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 32))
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
			+ SVerticalBox::Slot().AutoHeight()[ Line(TEXT("Type your name.   ENTER  start      ESC  back"), 18, FLinearColor::White) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)[ Line(TEXT("Your name and everything you drive are saved for the team."), 14, FLinearColor(0.6f, 0.6f, 0.6f)) ]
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
