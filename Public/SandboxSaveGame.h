#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SandboxSaveGame.generated.h"

/** Stores details about a connection to another item. */
USTRUCT(BlueprintType)
struct FSavedConnection {
  GENERATED_BODY()

  /** Index of the connected item in the Items array. */
  UPROPERTY()
  int32 ConnectedItemIndex = -1;

  /** Snap point index on THIS item. */
  UPROPERTY()
  int32 LocalSnapIndex = -1;

  /** Snap point index on the OTHER item. */
  UPROPERTY()
  int32 RemoteSnapIndex = -1;
};

USTRUCT(BlueprintType)
struct FSavedItemCompact {
  GENERATED_BODY()

  UPROPERTY()
  int32 PaletteIndex = -1;

  UPROPERTY()
  FTransform Transform;

  /** Determines which level this item belongs to. */
  UPROPERTY()
  FString LevelName;

  /** List of connections to other items. */
  UPROPERTY()
  TArray<FSavedConnection> Connections;
};

/**
 * Main SaveGame class containing player progress and world state.
 */
UCLASS()
class MODULARMECHANICSTOOLKIT_API USandboxSaveGame : public USaveGame {
  GENERATED_BODY()

public:
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player")
  FTransform PlayerTransform;

  /** Optimized list of asset paths to reduce file size. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World")
  TArray<FString> AssetPalette;

  /** List of all spawned items in the world. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World")
  TArray<FSavedItemCompact> Items;

  UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Progress")
  int32 MaxUnlockedLevelIndex = 0;

  // --- SETTINGS ---

  UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Settings")
  float MusicVolume = 1.0f;

  UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Settings")
  float SFXVolume = 1.0f;

  UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Settings")
  FString LanguageCode = "en";

  // --- METADATA ---

  /** When this save was last written. */
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Metadata")
  FDateTime SaveTimestamp;

  /** Format version for forward-compatibility checks. */
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Metadata")
  int32 SaveVersion = 1;

  /** Cached total item count across all levels. */
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Metadata")
  int32 TotalItemCount = 0;
};