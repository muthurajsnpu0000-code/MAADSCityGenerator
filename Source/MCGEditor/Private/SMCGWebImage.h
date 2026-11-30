#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "MCGLibraryService.h"
#include "MCGLibrarySource.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

/** Thumbnail PNG from the MAADS library (path relative to the library root). Cached under Saved/MCG/ThumbCache. */
class SMCGWebImage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGWebImage) : _Size(96.f) {}
	SLATE_ARGUMENT(FString, RelPath)
	SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		Brush.ImageSize = FVector2D(A._Size);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		ChildSlot[SNew(SBox).WidthOverride(A._Size).HeightOverride(A._Size)
			[SNew(SImage).Image_Lambda([this]() { return Tex.IsValid() ? &Brush : nullptr; })]];
		if (A._RelPath.IsEmpty()) return;
		const FString Local = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MCG/ThumbCache"), A._RelPath);
		if (IFileManager::Get().FileSize(*Local) > 0) { Load(Local); return; }
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Local), true);
		TSharedPtr<IMCGLibrarySource> Src = IMCGLibrarySource::Create(FMCGLibraryService::LibraryLocation());
		if (!Src) return;
		TWeakPtr<SWidget> Weak = AsShared();
		const FString Part = Local + TEXT(".part");
		IFileManager::Get().Delete(*Part);
		Transfer = Src->Download(A._RelPath, Part, 0, [](int64) {}, [Weak, Part, Local, Src](bool bOk, const FString&)
		{
			if (!bOk) { IFileManager::Get().Delete(*Part); return; }
			IFileManager::Get().Move(*Local, *Part);
			if (TSharedPtr<SWidget> W = Weak.Pin()) StaticCastSharedPtr<SMCGWebImage>(W)->Load(Local);
		});
	}
	virtual ~SMCGWebImage() override { if (Transfer.IsValid()) Transfer->Cancel(); }

	/** Library-relative thumbnail of an asset from an installed pack ("" if the pack isn't installed from the library). */
	static FString InstalledThumb(const FString& PackId, const FString& AssetId)
	{
		if (!PackId.StartsWith(TEXT("maads."))) return FString();
		const FString Ver = FMCGLibraryService::InstalledVersion(PackId);
		return Ver.IsEmpty() ? FString() : FString::Printf(TEXT("PACKS/%s/%s/thumbnails/%s.png"), *PackId, *Ver, *AssetId);
	}

private:
	void Load(const FString& File)
	{
		if (UTexture2D* T = FImageUtils::ImportFileAsTexture2D(File))
		{
			Tex.Reset(T);
			Brush.SetResourceObject(T);
		}
	}
	FSlateBrush Brush;
	TStrongObjectPtr<UTexture2D> Tex;
	TSharedPtr<IMCGTransfer> Transfer;
};
