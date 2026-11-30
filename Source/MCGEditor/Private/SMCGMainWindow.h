#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SWidgetSwitcher;
class STextBlock;

/** MAADS City Generator main window: sidebar navigation + Home, Create City wizard, Asset Library, My Assets, Settings. */
class SMCGMainWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGMainWindow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	enum class EPage : int32 { Home, CreateCity, Library, MyAssets, Settings, ComingSoon, Livery, Browser, Vehicles };
	void ShowPage(EPage Page);
	void ShowComingSoon(const FText& Title);

private:
	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakeTopTab(const FText& Label, TFunction<void()> OnClick, TFunction<bool()> IsActive);
	TSharedRef<SWidget> MakeHome();
	TSharedRef<SWidget> MakeFeatureCard(const TCHAR* Art, const TCHAR* Glyph, const FText& Title, const FText& Sub, TFunction<void()> OnClick);
	TSharedRef<SWidget> MakeQuickCard(const FText& Title, const FText& Glyph, EPage Target);
	TSharedRef<SWidget> MakeRecentProjects();
	TSharedRef<SWidget> MakeComingSoon();
	FText ComingTitle;
	TSharedRef<SWidget> MakeCreateCity();
	TSharedRef<SWidget> MakeMyAssets();
	TSharedRef<SWidget> MakeSettings();
	TSharedRef<SWidget> MakeStepHeader();
	TSharedRef<SWidget> MakeWizardStep();
	void RefreshWizard();
	void Generate();

	TSharedPtr<SWidgetSwitcher> Pages;
	EPage Current = EPage::Home;

	// Create City wizard state
	int32 Step = 0;
	FString PlaceName = TEXT("Vijayanagar");
	double Lat = 12.97190, Lon = 77.53710;
	float RadiusM = 600.f;
	bool bUseFile = false;
	bool bFillBuildings = true;
	FString OsmFile;
	FText Status;
	bool bBusy = false;
	TSharedPtr<class SBox> WizardBody;
	TSharedPtr<class SBox> StepHeader;
};
