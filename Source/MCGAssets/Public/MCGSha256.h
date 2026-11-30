#pragma once

#include "CoreMinimal.h"

/** Self-contained SHA-256 (FIPS 180-4). The engine ships SHA-1/MD5 only. */
class MCGASSETS_API FMCGSha256
{
public:
	FMCGSha256() { Reset(); }
	void Reset();
	void Update(const uint8* Data, int64 Size);
	/** Finishes and returns the lower-case hex digest (64 chars). The hasher must be Reset before reuse. */
	FString FinalHex();

	static FString HashBytes(const uint8* Data, int64 Size);
	static FString HashString(const FString& Utf8Text);
	/** Streams the file in 1 MiB chunks. Returns empty string if the file cannot be read. */
	static FString HashFile(const FString& Path);
	static bool IsValidHex(const FString& Hex);

private:
	void Transform(const uint8* Block);
	uint32 State[8];
	uint8 Buffer[64];
	uint64 BitLength = 0;
	int32 BufferLen = 0;
};
