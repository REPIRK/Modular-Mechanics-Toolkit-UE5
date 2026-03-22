#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SandboxItemData.h"
#include "SandboxSaveGame.h"
#include "SandboxWorldManager.generated.h"

// --- Juice events: bind in Blueprint to drive UI / sounds / VFX ---

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveStarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveCompleted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLoadStarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLoadCompleted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLoadProgress, float, Percent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnItemSpawned, AActor *,
                                            SpawnedActor);

/**
 * Manages async loading/saving of world state.
 * Implements Time-Sliced processing to prevent frame drops during mass
 * spawning.
 */
UCLASS()
class MODULARMECHANICSTOOLKIT_API ASandboxWorldManager : public AActor {
  GENERATED_BODY()

public:
  ASandboxWorldManager();
  virtual void BeginPlay() override;
  virtual void Tick(float DeltaTime) override;

  // Time budget per frame for spawning (seconds). Default 5ms.
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Optimization")
  double MaxFrameTimeBudget = 0.005;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaveSystem")
  FString SaveSlotName = "SandboxSave01";

  /** Use async save to avoid frame drops on large worlds. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaveSystem")
  bool bUseAsyncSave = true;

  /** Auto-save interval in seconds (0 = disabled). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaveSystem",
            meta = (ClampMin = "0.0"))
  float AutoSaveInterval = 0.0f;

  // --- SAVE / LOAD API (unchanged signatures) ---

  UFUNCTION(BlueprintCallable, Category = "SaveSystem")
  void SaveWorld();

  UFUNCTION(BlueprintCallable, Category = "SaveSystem")
  void LoadWorld();

  /** Deletes the save file for the current slot. */
  UFUNCTION(BlueprintCallable, Category = "SaveSystem")
  void DeleteSave();

  /** Returns true if the save file exists. */
  UFUNCTION(BlueprintPure, Category = "SaveSystem")
  bool DoesSaveExist() const;

  /** Returns the number of saved items for the current level. */
  UFUNCTION(BlueprintPure, Category = "SaveSystem")
  int32 GetSavedItemCount() const;

  // --- EVENTS (bind in Blueprint for juice) ---

  /** Fired right before saving begins. Use for UI spinners, sounds. */
  UPROPERTY(BlueprintAssignable, Category = "SaveSystem|Events")
  FOnSaveStarted OnSaveStarted;

  /** Fired after save completes successfully. */
  UPROPERTY(BlueprintAssignable, Category = "SaveSystem|Events")
  FOnSaveCompleted OnSaveCompleted;

  /** Fired when loading begins. */
  UPROPERTY(BlueprintAssignable, Category = "SaveSystem|Events")
  FOnLoadStarted OnLoadStarted;

  /** Fired when loading finishes. */
  UPROPERTY(BlueprintAssignable, Category = "SaveSystem|Events")
  FOnLoadCompleted OnLoadCompleted;

  /** Fired each frame during loading with 0..1 progress. */
  UPROPERTY(BlueprintAssignable, Category = "SaveSystem|Events")
  FOnLoadProgress OnLoadProgress;

  /** Fired for each spawned actor during load — drive spawn VFX here. */
  UPROPERTY(BlueprintAssignable, Category = "SaveSystem|Events")
  FOnItemSpawned OnItemSpawned;

private:
  bool bIsLoading = false;
  int32 CurrentLoadIndex = 0;

  UPROPERTY()
  TObjectPtr<USandboxSaveGame> CachedSaveGame;

  // Caches to optimize async loading lookup
  UPROPERTY()
  TMap<int32, UClass *> ClassCache;

  UPROPERTY()
  TMap<int32, USandboxItemData *> DataAssetCache;

  FTimerHandle AutoSaveTimerHandle;
  void PerformAutoSave();
};