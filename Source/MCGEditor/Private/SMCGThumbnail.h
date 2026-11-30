#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
struct FStreamableHandle;

/** Square thumbnail that streams its texture asynchronously when constructed (i.e. when visible). */
class SMCGThumbnail : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMCGThumbnail) : _Size(64.f) {}
	SLATE_ARGUMENT(FSoftObjectPath, Path)
	SLATE_ARGUMENT(float, Size)
	SLATE_ARGUMENT(FString, Fallback)
	/** Library-relative PNG used when Path is empty (assets from downloaded packs). */
	SLATE_ARGUMENT(FString, CloudPath)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SMCGThumbnail() override;

private:
	FSlateBrush Brush;
	TSharedPtr<SBox> Holder;
	TSharedPtr<FStreamableHandle> Handle;
};
