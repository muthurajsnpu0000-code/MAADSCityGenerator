#include "SMCGMainWindow.h"
#include "SMCGAssetBrowser.h"
#include "SMCGLivery.h"
#include "SMCGPacks.h"
#include "SMCGBuildingStudio.h"
#include "SMCGAssemblyStudio.h"
#include "SMCGVehicleStudio.h"
#include "MCGCityBuilder.h"
#include "MCGStyle.h"
#include "MCGPackInstaller.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Text/STextBlock.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Interfaces/IPluginManager.h"
#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "LevelEditorSubsystem.h"
#include "Editor.h"
#include "HAL/FileManager.h"

#define LOCTEXT_NAMESPACE "SMCGMainWindow"

namespace MCGMain
{
	const FLinearColor Bg = MCGStyle::Bg;
	const FLinearColor Side = MCGStyle::Panel;
	const FLinearColor Card = MCGStyle::Card;
	const FLinearColor CardHi = MCGStyle::CardHi;
	const FLinearColor Teal = MCGStyle::Accent;
	const FLinearColor TealDim = MCGStyle::AccentDim;
	const FLinearColor Text = MCGStyle::Text;
	const FLinearColor Muted = MCGStyle::Muted;

	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
	FSlateFontInfo Font(int32 S, const char* W = "Regular")
	{
		return FCStringAnsi::Strcmp(W, "Bold") == 0 ? MCGStyle::Heading(S) : MCGStyle::Body(S);
	}

	const TCHAR* Section = TEXT("MCG.Settings");
	FString GetSetting(const TCHAR* Key, const FString& Default)
	{
		FString V;
		return GConfig && GConfig->GetString(Section, Key, V, GEditorPerProjectIni) && !V.IsEmpty() ? V : Default;
	}
	void SetSetting(const TCHAR* Key, const FString& V)
	{
		if (!GConfig) return;
		GConfig->SetString(Section, Key, *V, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}

	FString PluginVersion()
	{
		TSharedPtr<IPlugin> P = IPluginManager::Get().FindPlugin(TEXT("MAADSCityGenerator"));
		return P.IsValid() ? P->GetDescriptor().VersionName : TEXT("?");
	}
}
using namespace MCGMain;

// Layout and colours follow maads-dashboard-figma.svg (1672 x 941 reference). SVG pixel sizes map to fonts via MCGStyle::Px.
namespace MCGDash
{
	using namespace MCGStyle::Dash;
	inline FSlateFontInfo H(float SvgPx) { return MCGStyle::Heading(MCGStyle::Px(SvgPx)); }
	inline FSlateFontInfo B(float SvgPx, bool bStrong = false) { return MCGStyle::Body(MCGStyle::Px(SvgPx), bStrong); }

	/** Rounded box with a 1-px outline: an outer stroke-coloured border around an inner filled border. */
	TSharedRef<SWidget> Outlined(float Radius, FLinearColor Stroke, FLinearColor Fill, float StrokeW, TSharedRef<SWidget> Content, FMargin Pad = FMargin(0))
	{
		return SNew(SBorder).BorderImage(MCGStyle::Round(Radius)).BorderBackgroundColor(Stroke).Padding(StrokeW)
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(FMath::Max(1.f, Radius - StrokeW))).BorderBackgroundColor(Fill).Padding(Pad)
				[Content]
			];
	}

	TSharedRef<SWidget> Icon(const TCHAR* Name, FVector2D Size, FLinearColor Tint)
	{
		return SNew(SBox).WidthOverride(Size.X).HeightOverride(Size.Y)
			[SNew(SImage).Image(MCGStyle::Icon(Name, Size)).ColorAndOpacity(Tint)];
	}
}

void SMCGMainWindow::Construct(const FArguments&)
{
	ChildSlot
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(MCGDash::DBg).Padding(0)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
			SNew(SBox).WidthOverride(1672).HeightOverride(941)
			[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[MakeTopBar()]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(MCGDash::Accent.CopyWithNewOpacity(0.62f))]]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(Pages, SWidgetSwitcher)
				+ SWidgetSwitcher::Slot()[MakeHome()]
				+ SWidgetSwitcher::Slot()[MakeCreateCity()]
				+ SWidgetSwitcher::Slot()[SNew(SMCGBuildingStudio)]
				+ SWidgetSwitcher::Slot()[SNew(SMCGPacks)]
				+ SWidgetSwitcher::Slot()[MakeSettings()]
				+ SWidgetSwitcher::Slot()[MakeComingSoon()]
				+ SWidgetSwitcher::Slot()[SNew(SMCGLivery)]
				+ SWidgetSwitcher::Slot()[SNew(SMCGAssemblyStudio)]
				+ SWidgetSwitcher::Slot()[SNew(SMCGVehicleStudio)]
			]
			]
			]
		]
	];
	RefreshWizard();
	{	// First run (no packs yet): open straight on the cloud library so there is something to pick.
		FMCGInstallDatabase Db; Db.Load(FMCGInstallDatabase::DefaultPath());
		ShowPage(Db.Packs.Num() == 0 ? EPage::MyAssets : EPage::Home);
	}
}

void SMCGMainWindow::ShowPage(EPage Page)
{
	Current = Page;
	if (Pages.IsValid()) Pages->SetActiveWidgetIndex((int32)Page);
}

void SMCGMainWindow::ShowComingSoon(const FText& Title)
{
	ComingTitle = Title;
	ShowPage(EPage::ComingSoon);
}

// ---------------- Top bar (72 px) ----------------

TSharedRef<SWidget> SMCGMainWindow::MakeTopTab(const FText& Label, TFunction<void()> OnClick, TFunction<bool()> IsActive)
{
	using namespace MCGDash;
	TSharedPtr<SButton> Btn;
	SAssignNew(Btn, SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); });
	TWeakPtr<SButton> Weak = Btn;
	auto Hover = [Weak]() { const TSharedPtr<SButton> P = Weak.Pin(); return P && P->IsHovered(); };
	Btn->SetContent(
		SNew(SBox).HeightOverride(43).MinDesiredWidth(102)
		[
			SNew(SBorder).BorderImage(MCGStyle::Round(11)).Padding(1.2f)
			.BorderBackgroundColor_Lambda([IsActive]() { return IsActive() ? Accent : FLinearColor::Transparent; })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(10)).Padding(FMargin(22, 0)).VAlign(VAlign_Center).HAlign(HAlign_Center)
				.BorderBackgroundColor_Lambda([IsActive, Hover]() { return IsActive() ? TabFill : (Hover() ? CardFill : FLinearColor::Transparent); })
				[
					SNew(STextBlock).Text(Label).Font(B(16, true))
					.ColorAndOpacity_Lambda([IsActive]() { return FSlateColor(IsActive() ? TabText : DWhite); })
				]
			]
		]);
	return Btn.ToSharedRef();
}

TSharedRef<SWidget> SMCGMainWindow::MakeTopBar()
{
	using namespace MCGDash;
	auto Is = [this](EPage P) { return [this, P]() { return Current == P; }; };
	auto Go = [this](EPage P) { return [this, P]() { ShowPage(P); }; };
	auto Soon = [this](FText T) { return [this, T]() { ShowComingSoon(T); }; };
	auto SoonActive = [this](FText T) { return [this, T]() { return Current == EPage::ComingSoon && ComingTitle.EqualTo(T); }; };
	const FText Vehicle = LOCTEXT("TVeh", "Vehicle Studio");
	const FText Materials = LOCTEXT("TMat", "Materials & Livery");

	auto IconBtn = [](const TCHAR* Name, FVector2D Size, const FText& Tip, TFunction<void()> OnClick, bool bDot = false)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(FMargin(14, 8)).ToolTipText(Tip)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[MCGDash::Icon(Name, Size, FLinearColor::FromSRGBColor(FColor(0xE8, 0xF2, 0xF2)))]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, -4, -4, 0)
				[
					SNew(SBox).WidthOverride(10).HeightOverride(10).Visibility(bDot ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
					[SNew(SBorder).BorderImage(MCGStyle::Round(5)).BorderBackgroundColor(Accent)]
				]
			];
	};

	return SNew(SBox).HeightOverride(72)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Nav).Padding(FMargin(63, 0, 30, 0)).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			// Logo: cyan mark + MAADS / Creative Tools.
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 0, 0)
				[SNew(SBox).WidthOverride(78).HeightOverride(43)[SNew(SImage).Image(MCGStyle::Icon(TEXT("Logo"), FVector2D(78, 43)))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(-2, 0, 0, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("LogoA", "MAADS")).Font(H(26)).ColorAndOpacity(DWhite)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, -6, 0, 0)[SNew(STextBlock).Text(LOCTEXT("LogoB", "Creative Tools")).Font(B(14)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0xD9, 0xEE, 0xEE)))]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(90, 0, 10, 0)[MakeTopTab(LOCTEXT("THome", "Home"), Go(EPage::Home), Is(EPage::Home))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[MakeTopTab(LOCTEXT("TCloud", "Cloud Library"), Go(EPage::MyAssets), Is(EPage::MyAssets))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[MakeTopTab(LOCTEXT("TAssets", "Assets"), Go(EPage::Library), Is(EPage::Library))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[MakeTopTab(Vehicle, Go(EPage::Vehicles), Is(EPage::Vehicles))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[MakeTopTab(LOCTEXT("TMod", "Modular Assembly"), Go(EPage::Browser), Is(EPage::Browser))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[MakeTopTab(Materials, Go(EPage::Livery), Is(EPage::Livery))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[MakeTopTab(LOCTEXT("TCity", "City Generator"), Go(EPage::CreateCity), Is(EPage::CreateCity))]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[IconBtn(TEXT("Search"), FVector2D(28, 28), LOCTEXT("Search", "Search assets"), Go(EPage::Library))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[IconBtn(TEXT("Bell"), FVector2D(30, 30), LOCTEXT("Updates", "Installed packs and updates"), Go(EPage::MyAssets), true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[IconBtn(TEXT("Gear"), FVector2D(32, 34), LOCTEXT("SetTip", "Settings"), Go(EPage::Settings))]
		]
	];
}

// ---------------- Home ----------------

TSharedRef<SWidget> SMCGMainWindow::MakeFeatureCard(const TCHAR* Art, const TCHAR* IconName, const FText& Title, const FText& Sub, TFunction<void()> OnClick)
{
	using namespace MCGDash;
	TSharedPtr<SButton> Btn;
	SAssignNew(Btn, SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); });
	TWeakPtr<SButton> Weak = Btn;
	auto Hovered = [Weak]() { const TSharedPtr<SButton> P = Weak.Pin(); return P && P->IsHovered(); };

	Btn->SetContent(
		SNew(SBox).HeightOverride(239)
		[
			// Card outline glows cyan on hover (the SVG shows the first card in that state).
			SNew(SBorder).BorderImage(MCGStyle::Round(17)).Padding(1.4f)
			.BorderBackgroundColor_Lambda([Hovered]() { return Hovered() ? Accent : CardStroke; })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(16)).BorderBackgroundColor(CardFill).Padding(0)
				[
					// Figma: photo across the top of the card, icon / title / text / arrow on the dark panel below.
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(116)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(MCGStyle::Image(Art, FVector2D(385, 139)))]]
							+ SOverlay::Slot()[SNew(SImage).Image(MCGStyle::Icon(TEXT("CardShade"), FVector2D(10, 100)))]
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(18, 18, 15, 14))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 18, 0)
						[
							SNew(SBox).WidthOverride(54).HeightOverride(53)
							[
								Outlined(11, Accent, DBg.CopyWithNewOpacity(0.36f), 1.3f,
									SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Icon(IconName, FVector2D(30, 30), FLinearColor::FromSRGBColor(FColor(0x00, 0xE8, 0xEC)))])
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Title).Font(H(19)).ColorAndOpacity(DWhite)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Text(Sub).Font(B(14)).ColorAndOpacity(Desc).AutoWrapText(true)]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
						[
							SNew(SImage).Image(MCGStyle::Icon(TEXT("Arrow"), FVector2D(38, 38)))
							.ColorAndOpacity_Lambda([Hovered]() { return FSlateColor(Hovered() ? Accent : FLinearColor::FromSRGBColor(FColor(0xD9, 0xFF, 0xFF))); })
						]
					]
				]
			]
		]);
	return Btn.ToSharedRef();
}

TSharedRef<SWidget> SMCGMainWindow::MakeQuickCard(const FText& Title, const FText& IconName, EPage Target)
{
	using namespace MCGDash;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.OnClicked_Lambda([this, Target]() { ShowPage(Target); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(64).HeightOverride(43)
				[
					Outlined(11, ToolStroke, ToolFill, 1.f,
						SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Icon(*IconName.ToString(), FVector2D(28, 28), FLinearColor::FromSRGBColor(FColor(0xEA, 0xF5, 0xF5)))])
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)
		[
			SNew(STextBlock).Text(Title).Font(B(12)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0xE9, 0xF1, 0xF1)))
		];
}

TSharedRef<SWidget> SMCGMainWindow::MakeRecentProjects()
{
	using namespace MCGDash;
	// Most recently saved MCG levels in this project (real files, newest first).
	struct FRecent { FString Name; FString Package; FDateTime Time; };
	TArray<FRecent> Items;
	const FString Root = FPaths::ProjectContentDir() / TEXT("MCG_Test");
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.umap"), true, false);
	for (const FString& F : Files)
	{
		FString Rel = F;
		FPaths::MakePathRelativeTo(Rel, *FPaths::ProjectContentDir());
		Items.Add({ FPaths::GetBaseFilename(F), TEXT("/Game/") + FPaths::ChangeExtension(Rel, TEXT("")), IFileManager::Get().GetTimeStamp(*F) });
	}
	Items.Sort([](const FRecent& A, const FRecent& B) { return A.Time > B.Time; });

	auto Ago = [](const FDateTime& T)
	{
		const FTimespan D = FDateTime::UtcNow() - T;
		if (D.GetTotalHours() < 1) return FString::Printf(TEXT("Edited %d min ago"), FMath::Max(1, (int32)D.GetTotalMinutes()));
		if (D.GetTotalDays() < 1) return FString::Printf(TEXT("Edited %d hours ago"), (int32)D.GetTotalHours());
		const int32 Days = (int32)D.GetTotalDays();
		return Days == 1 ? FString(TEXT("Edited 1 day ago")) : FString::Printf(TEXT("Edited %d days ago"), Days);
	};
	static const TCHAR* Thumbs[] = { TEXT("Recent_1.png"), TEXT("Recent_2.png"), TEXT("Recent_3.png"), TEXT("Recent_4.png") };

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 i = 0; i < FMath::Min(4, Items.Num()); ++i)
	{
		const FRecent R = Items[i];
		Row->AddSlot().FillWidth(1.f).Padding(0, 0, i < 3 ? 8 : 0, 0)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0).ToolTipText(FText::FromString(TEXT("Open ") + R.Package))
			.OnClicked_Lambda([R]()
			{
				if (GEditor) if (ULevelEditorSubsystem* L = GEditor->GetEditorSubsystem<ULevelEditorSubsystem>()) L->LoadLevel(R.Package);
				return FReply::Handled();
			})
			[
				SNew(SBox).HeightOverride(73)
				[
					Outlined(12, ItemStroke, ItemFill, 1.f,
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3, 0, 10, 0)
						[
							SNew(SBox).WidthOverride(105).HeightOverride(63)
							[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(MCGStyle::Image(Thumbs[i], FVector2D(107, 63)))]]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(R.Name)).Font(B(14, true)).ColorAndOpacity(DWhite)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Text(FText::FromString(Ago(R.Time))).Font(B(12)).ColorAndOpacity(DMuted)]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 12, 0)
						[SNew(STextBlock).Text(FText::FromString(TEXT("···"))).Font(B(18, true)).ColorAndOpacity(Desc)])
				]
			]
		];
	}
	if (Items.Num() == 0)
	{
		Row->AddSlot()[SNew(STextBlock).Text(LOCTEXT("NoRecent", "No MCG levels yet. Create a city to start.")).Font(B(14)).ColorAndOpacity(DMuted)];
	}
	return Row;
}

TSharedRef<SWidget> SMCGMainWindow::MakeHome()
{
	using namespace MCGDash;
	auto Btn = [](TSharedRef<SWidget> Face, TFunction<void()> OnClick)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })[Face];
	};

	return SNew(SBox)
		[
			SNew(SVerticalBox)
			// Hero, 448 px: photo from x=420 to the right edge, left-to-right shade, copy at x=76.
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(448)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().Padding(FMargin(420, 0, 0, 0))
					[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(MCGStyle::Image(TEXT("Hero.png"), FVector2D(1252, 448)))]]
					+ SOverlay::Slot()[SNew(SImage).Image(MCGStyle::Icon(TEXT("HeroShade"), FVector2D(100, 10)))]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(76, 56, 0, 0))
					[
						SNew(SBox).WidthOverride(560)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Eyebrow", "B E N G A L U R U   A S S E T   C R E A T I O N   S U I T E")).Font(B(14)).ColorAndOpacity(Eyebrow)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 12).HAlign(HAlign_Left)[SNew(SBox).WidthOverride(82).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Accent)]]
							+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("HeroTitle", "MAADS")).Font(H(88)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0xF8, 0xFB, 0xFB)))]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, -26, 0, 0)[SNew(STextBlock).Text(LOCTEXT("HeroTitle2", "Creative Tools")).Font(H(49)).ColorAndOpacity(Accent)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 6)[SNew(STextBlock).Text(LOCTEXT("HeroSub", "Build. Customize. Generate.")).Font(B(23)).ColorAndOpacity(Tagline)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 70, 24)
							[
								SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(1.1f).Font(B(16)).ColorAndOpacity(Body)
								.Text(LOCTEXT("HeroBody", "A modular toolkit to create Bengaluru-inspired environments, vehicles, buildings and complete cities for Unreal Engine."))
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 21, 0)
								[
									Btn(SNew(SBox).WidthOverride(184).HeightOverride(45)
										[
											SNew(SBorder).BorderImage(MCGStyle::Round(12)).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x00, 0xD8, 0xDC))).HAlign(HAlign_Center).VAlign(VAlign_Center)
											[
												SNew(SHorizontalBox)
												+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[Icon(TEXT("Plus"), FVector2D(20, 21), OnAccent)]
												+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(LOCTEXT("NewProject", "New Project")).Font(B(16, true)).ColorAndOpacity(OnAccent)]
											]
										],
										[this]() { Step = 0; RefreshWizard(); ShowPage(EPage::CreateCity); })
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									Btn(SNew(SBox).WidthOverride(197).HeightOverride(45)
										[
											Outlined(12, FLinearColor::FromSRGBColor(FColor(0x00, 0xCB, 0xD0)), DBg.CopyWithNewOpacity(0.72f), 1.f,
												SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
												[
													SNew(SHorizontalBox)
													+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Icon(TEXT("Folder"), FVector2D(29, 23), FLinearColor::FromSRGBColor(FColor(0xEC, 0xFF, 0xFF)))]
													+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(LOCTEXT("OpenProject", "Open Project")).Font(B(16, true)).ColorAndOpacity(DWhite)]
												])
										],
										[this]()
										{
											// Opens the newest MCG level, the same list Recent Projects shows.
											TArray<FString> Files;
											IFileManager::Get().FindFilesRecursive(Files, *(FPaths::ProjectContentDir() / TEXT("MCG_Test")), TEXT("*.umap"), true, false);
											Files.Sort([](const FString& A, const FString& B) { return IFileManager::Get().GetTimeStamp(*A) > IFileManager::Get().GetTimeStamp(*B); });
											if (Files.Num() && GEditor)
											{
												FString Rel = Files[0];
												FPaths::MakePathRelativeTo(Rel, *FPaths::ProjectContentDir());
												if (ULevelEditorSubsystem* L = GEditor->GetEditorSubsystem<ULevelEditorSubsystem>()) L->LoadLevel(TEXT("/Game/") + FPaths::ChangeExtension(Rel, TEXT("")));
											}
										})
								]
							]
						]
					]
				]
			]
			// Feature cards: 42 px side margins, ~19 px gaps, 239 px tall.
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(42, 0, 40, 26))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 18, 0)
				[MakeFeatureCard(TEXT("Card_Vehicle.png"), TEXT("Car"), LOCTEXT("CVeh", "Vehicle Studio"), LOCTEXT("CVehS", "Import, rig, customize and create cinematic vehicles."), [this]() { ShowPage(EPage::Vehicles); })]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 18, 0)
				[MakeFeatureCard(TEXT("Card_Modular.png"), TEXT("Layers"), LOCTEXT("CMod", "Modular Assembly"), LOCTEXT("CModS", "Build Bengaluru-style buildings using modular components."), [this]() { ShowPage(EPage::Library); })]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 18, 0)
				[MakeFeatureCard(TEXT("Card_Materials.png"), TEXT("Grid"), LOCTEXT("CMat", "Materials & Livery"), LOCTEXT("CMatS", "PBR materials, paints, decals and real-world variations."), [this]() { ShowPage(EPage::Livery); })]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[MakeFeatureCard(TEXT("Card_City.png"), TEXT("Pin"), LOCTEXT("CCity", "City Generator"), LOCTEXT("CCityS", "Generate complete Bengaluru locations with roads, traffic and assets."), [this]() { Step = 0; RefreshWizard(); ShowPage(EPage::CreateCity); })]
			]
			// Recent Projects (1197 px) | divider | Quick Tools (353 px), both 130 px tall.
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(41, 0, 40, 28))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBox).HeightOverride(130)
					[
						Outlined(17, PanelStroke, PanelFill, 1.f,
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Icon(TEXT("Clock"), FVector2D(20, 20), DWhite)]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(LOCTEXT("Recent", "Recent Projects")).Font(H(18)).ColorAndOpacity(DWhite)]
							]
							+ SVerticalBox::Slot().AutoHeight()[MakeRecentProjects()],
							FMargin(10, 10, 14, 10))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(20, 0)
				[SNew(SBox).WidthOverride(1).HeightOverride(129)[SNew(SImage).Image(White()).ColorAndOpacity(Accent.CopyWithNewOpacity(0.56f))]]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(353).HeightOverride(130)
					[
						Outlined(17, PanelStroke, PanelFill, 1.f,
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Icon(TEXT("Bolt"), FVector2D(20, 20), Accent)]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(LOCTEXT("Quick", "Quick Tools")).Font(H(18)).ColorAndOpacity(DWhite)]
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f)[MakeQuickCard(LOCTEXT("QImport", "Import"), FText::FromString(TEXT("Import")), EPage::MyAssets)]
								+ SHorizontalBox::Slot().FillWidth(1.f)[MakeQuickCard(LOCTEXT("QLib", "Asset Library"), FText::FromString(TEXT("Library")), EPage::Library)]
								+ SHorizontalBox::Slot().FillWidth(1.f)[MakeQuickCard(LOCTEXT("QKits", "Project Kits"), FText::FromString(TEXT("Kits")), EPage::MyAssets)]
								+ SHorizontalBox::Slot().FillWidth(1.f)[MakeQuickCard(LOCTEXT("QSet", "Settings"), FText::FromString(TEXT("Gear")), EPage::Settings)]
							],
							FMargin(16, 10, 16, 10))
					]
				]
			]
		];
}

TSharedRef<SWidget> SMCGMainWindow::MakeComingSoon()
{
	using namespace MCGDash;
	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Text_Lambda([this]() { return ComingTitle; }).Font(H(44)).ColorAndOpacity(DWhite)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 24)[SNew(STextBlock).Text(LOCTEXT("Soon", "Coming soon in MAADS Creative Tools")).Font(B(18)).ColorAndOpacity(Accent)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(0)
			.OnClicked_Lambda([this]() { ShowPage(EPage::Home); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(MCGStyle::Round(12)).BorderBackgroundColor(Accent).Padding(FMargin(26, 12))
				[SNew(STextBlock).Text(LOCTEXT("BackHome", "Back to Home")).Font(B(16, true)).ColorAndOpacity(OnAccent)]
			]
		]
	];
}

TSharedRef<SWidget> SMCGMainWindow::MakeCreateCity()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(32, 24, 32, 8))[SNew(STextBlock).Text(LOCTEXT("CreateTitle", "Create City")).Font(Font(20, "Bold")).ColorAndOpacity(Text)]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(32, 6, 32, 16))[SAssignNew(StepHeader, SBox)]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(32, 0))
		[
			SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(Card).Padding(22)
			[
				SAssignNew(WizardBody, SBox)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(32, 14, 32, 24))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text_Lambda([this]() { return Status; }).Font(Font(10)).ColorAndOpacity(Muted).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
			[
				SNew(SButton).ContentPadding(FMargin(18, 8)).IsEnabled_Lambda([this]() { return Step > 0 && !bBusy; })
				.OnClicked_Lambda([this]() { Step = FMath::Max(0, Step - 1); RefreshWizard(); return FReply::Handled(); })
				[SNew(STextBlock).Text(LOCTEXT("Back", "Back")).Font(Font(11)).ColorAndOpacity(Text)]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).ButtonColorAndOpacity(Teal).ContentPadding(FMargin(22, 8)).IsEnabled_Lambda([this]() { return !bBusy; })
				.OnClicked_Lambda([this]() { if (Step < 3) { ++Step; RefreshWizard(); } else { Generate(); } return FReply::Handled(); })
				[
					SNew(STextBlock).Font(Font(11, "Bold")).ColorAndOpacity(MCGStyle::OnAccent)
					.Text_Lambda([this]() { return Step < 3 ? LOCTEXT("Next", "Next  \u2192") : LOCTEXT("Gen", "Generate City  \u25B6"); })
				]
			]
		];
}

TSharedRef<SWidget> SMCGMainWindow::MakeStepHeader()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const FText Names[] = { LOCTEXT("S1", "Location"), LOCTEXT("S2", "Area"), LOCTEXT("S3", "Details"), LOCTEXT("S4", "Generate") };
	for (int32 i = 0; i < 4; ++i)
	{
		const bool bActive = i == Step, bDone = i < Step;
		Row->AddSlot().AutoWidth().Padding(0, 0, 26, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(26).HeightOverride(26)
				[
					SNew(SBorder).BorderImage(MCGStyle::Round()).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.BorderBackgroundColor(bActive ? Teal : (bDone ? TealDim : CardHi))
					[SNew(STextBlock).Text(bDone ? FText::FromString(TEXT("\u2713")) : FText::AsNumber(i + 1)).Font(Font(10, "Bold")).ColorAndOpacity(Text)]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
			[
				SNew(STextBlock).Text(Names[i]).Font(Font(11, bActive ? "Bold" : "Regular")).ColorAndOpacity(bActive ? Text : Muted)
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SMCGMainWindow::MakeWizardStep()
{
	auto Label = [](const FText& T) { return SNew(STextBlock).Text(T).Font(Font(10, "Bold")).ColorAndOpacity(Muted); };

	if (Step == 0)
	{
		TSharedRef<SWrapBox> Places = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8));
		for (const FMCGPlace& P : MCGSuggestedPlaces())
		{
			Places->AddSlot()
			[
				SNew(SButton).ContentPadding(FMargin(14, 8))
				.ButtonColorAndOpacity_Lambda([this, P]() { return PlaceName == P.Name ? Teal : CardHi; })
				.OnClicked_Lambda([this, P]() { PlaceName = P.Name; Lat = P.Lat; Lon = P.Lon; RefreshWizard(); return FReply::Handled(); })
				[SNew(STextBlock).Text(FText::FromString(P.Name)).Font(Font(10)).ColorAndOpacity(Text)]
			];
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(LOCTEXT("City", "CITY / REGION"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 18)[SNew(STextBlock).Text(LOCTEXT("Blr", "Bengaluru, Karnataka")).Font(Font(14, "Bold")).ColorAndOpacity(Text)]
			+ SVerticalBox::Slot().AutoHeight()[Label(LOCTEXT("Suggested", "SUGGESTED AREAS"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 20)[Places]
			+ SVerticalBox::Slot().AutoHeight()[Label(LOCTEXT("Custom", "OR ENTER COORDINATES (latitude, longitude)"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
				[
					SNew(SBox).WidthOverride(180)
					[SNew(SSpinBox<double>).MinValue(-90).MaxValue(90).Delta(0.0001).Value_Lambda([this]() { return Lat; })
					 .OnValueChanged_Lambda([this](double V) { Lat = V; PlaceName = TEXT("Custom location"); })]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(180)
					[SNew(SSpinBox<double>).MinValue(-180).MaxValue(180).Delta(0.0001).Value_Lambda([this]() { return Lon; })
					 .OnValueChanged_Lambda([this](double V) { Lon = V; PlaceName = TEXT("Custom location"); })]
				]
			];
	}
	if (Step == 1)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(LOCTEXT("Radius", "AREA RADIUS"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[SNew(SSlider).MinValue(100.f).MaxValue(3000.f).StepSize(50.f).Value_Lambda([this]() { return RadiusM; })
				 .OnValueChanged_Lambda([this](float V) { RadiusM = FMath::RoundToFloat(V / 50.f) * 50.f; })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(16, 0).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Text).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%.0f m"), RadiusM)); })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)
			[
				SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Muted).Text_Lambda([this]()
				{
					const double Km2 = PI * RadiusM * RadiusM / 1e6;
					return FText::FromString(FString::Printf(TEXT("Area: %.2f km\u00B2 around %s (%.4f, %.4f). Larger areas take longer and use more memory; 600-1000 m is a good start."), Km2, *PlaceName, Lat, Lon));
				})
			];
	}
	if (Step == 2)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(LOCTEXT("Source", "MAP DATA SOURCE"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)
			[
				SNew(SCheckBox).IsChecked_Lambda([this]() { return bUseFile ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bUseFile = S != ECheckBoxState::Checked; })
				[SNew(STextBlock).Text(LOCTEXT("Online", "Download from OpenStreetMap (cached afterwards, so it works offline next time)")).Font(Font(10)).ColorAndOpacity(Text)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
			[
				SNew(SCheckBox).IsChecked_Lambda([this]() { return bUseFile ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bUseFile = S == ECheckBoxState::Checked; })
				[SNew(STextBlock).Text(LOCTEXT("File", "Use a local .osm file (fully offline)")).Font(Font(10)).ColorAndOpacity(Text)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 4)
			[
				SNew(SHorizontalBox).IsEnabled_Lambda([this]() { return bUseFile; })
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SEditableTextBox).Text_Lambda([this]() { return FText::FromString(OsmFile); }).OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { OsmFile = T.ToString(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
				[
					SNew(SButton).Text(LOCTEXT("Browse", "Browse...")).OnClicked_Lambda([this]()
					{
						TArray<FString> Files;
						if (IDesktopPlatform* DP = FDesktopPlatformModule::Get())
						{
							DP->OpenFileDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr), TEXT("Choose an OpenStreetMap file"),
								FPaths::ProjectSavedDir(), TEXT(""), TEXT("OpenStreetMap (*.osm)|*.osm"), 0, Files);
						}
						if (Files.Num()) OsmFile = Files[0];
						return FReply::Handled();
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Label(LOCTEXT("Layers", "GENERATES"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
			[
				SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Text).AutoWrapText(true)
				.Text(LOCTEXT("LayersList", "\u2713 Roads sized by type     \u2713 Building footprints with real heights     \u2713 Zones (residential, commercial, corporate, industrial, public)"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)
			[
				SNew(SCheckBox).IsChecked_Lambda([this]() { return bFillBuildings ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bFillBuildings = S == ECheckBoxState::Checked; })
				[SNew(STextBlock).Text(LOCTEXT("Fill", "Fill footprints with library buildings (matching zone, size and floors; facing the street)")).Font(Font(10)).ColorAndOpacity(Text)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).AutoWrapText(true)
				.Text(LOCTEXT("FillNote", "Unchecked: greybox masses only. Terrain from elevation data comes in a later update."))
			];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Label(LOCTEXT("Summary", "READY TO GENERATE"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)
		[
			SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Text).AutoWrapText(true).Text_Lambda([this]()
			{
				return FText::FromString(bUseFile
					? FString::Printf(TEXT("Build a blockout from %s into the open level."), *FPaths::GetCleanFilename(OsmFile))
					: FString::Printf(TEXT("Build %s (%.4f, %.4f), radius %.0f m, into the open level."), *PlaceName, Lat, Lon, RadiusM));
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Muted).AutoWrapText(true)
			.Text(LOCTEXT("Note", "Tip: create an empty level first. Everything is one undo step. Map data (c) OpenStreetMap contributors, ODbL."))
		];
}

void SMCGMainWindow::RefreshWizard()
{
	if (StepHeader.IsValid()) StepHeader->SetContent(MakeStepHeader());
	if (WizardBody.IsValid()) WizardBody->SetContent(MakeWizardStep());
}

void SMCGMainWindow::Generate()
{
	if (bUseFile)
	{
		bool bOk = false;
		const FString Msg = FMCGCityBuilder::BuildFromFile(OsmFile, TNumericLimits<double>::Max(), 0, bOk, bFillBuildings);
		Status = FText::FromString(bOk ? TEXT("Built: ") + Msg : TEXT("Could not build: ") + Msg);
		return;
	}
	bBusy = true;
	Status = LOCTEXT("Fetching", "Getting map data... (first time for an area can take up to a minute)");
	TWeakPtr<SMCGMainWindow> Weak = SharedThis(this);
	FMCGCityBuilder::FetchAndBuild(Lat, Lon, RadiusM, bFillBuildings, [Weak](bool bOk, const FString& Msg)
	{
		if (TSharedPtr<SMCGMainWindow> Self = Weak.Pin())
		{
			Self->bBusy = false;
			Self->Status = FText::FromString(bOk ? TEXT("Built: ") + Msg : TEXT("Could not build: ") + Msg);
		}
	});
}

// ---------------- My Assets / Settings ----------------

TSharedRef<SWidget> SMCGMainWindow::MakeMyAssets()
{
	FMCGInstallDatabase Db;
	Db.Load(FMCGInstallDatabase::DefaultPath());
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	if (Db.Packs.Num() == 0)
	{
		List->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Muted).AutoWrapText(true)
			.Text(LOCTEXT("NoPacks", "No packs installed yet. Open the Cloud Library tab to browse and download Bengaluru kits."))
		];
	}
	for (const FMCGInstalledPack& P : Db.Packs)
	{
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SBorder).BorderImage(MCGStyle::Round()).BorderBackgroundColor(CardHi).Padding(14)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(P.Id)).Font(Font(11, "Bold")).ColorAndOpacity(Text)]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("v%s  \u00B7  %d assets"), *P.Version.ToString(), P.AssetIds.Num()))).Font(Font(10)).ColorAndOpacity(Muted)]
			]
		];
	}
	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(FMargin(32, 24))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[SNew(STextBlock).Text(LOCTEXT("MyAssets", "My Assets")).Font(Font(20, "Bold")).ColorAndOpacity(Text)]
			+ SVerticalBox::Slot().AutoHeight()[List]
		];
}

TSharedRef<SWidget> SMCGMainWindow::MakeSettings()
{
	auto PathRow = [this](const FText& Label, const TCHAR* Key, const FString& Default)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 4)[SNew(STextBlock).Text(Label).Font(Font(10, "Bold")).ColorAndOpacity(Muted)]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SEditableTextBox).Text(FText::FromString(GetSetting(Key, Default)))
				.OnTextCommitted_Lambda([Key](const FText& T, ETextCommit::Type) { SetSetting(Key, T.ToString()); })
			];
	};
	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(FMargin(32, 24))
		[
			SNew(SBox).MaxDesiredWidth(720)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SNew(STextBlock).Text(LOCTEXT("SettingsTitle", "Settings")).Font(Font(20, "Bold")).ColorAndOpacity(Text)]
				+ SVerticalBox::Slot().AutoHeight()[PathRow(LOCTEXT("LibLoc", "ASSET LIBRARY LOCATION (folder or https:// address)"), TEXT("LibraryLocation"), TEXT("D:/MAADS/MCG_Library"))]
				+ SVerticalBox::Slot().AutoHeight()[PathRow(LOCTEXT("Install", "INSTALL PACKS INTO"), TEXT("InstallRoot"), FMCGPackInstaller::DefaultInstallRoot())]
				+ SVerticalBox::Slot().AutoHeight()[PathRow(LOCTEXT("Cache", "MAP DATA CACHE"), TEXT("CacheDir"), FPaths::ProjectSavedDir() / TEXT("MCG/OSM"))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 16)
				[
					SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Muted).AutoWrapText(true)
					.Text(LOCTEXT("SettingsNote", "Changes save when you press Enter or leave a field. Stored per user for this project."))
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE
