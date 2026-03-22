#include "SandboxWorldManager.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "SandboxBuildingComponent.h"
#include "SandboxIdentityComponent.h"
#include "SandboxItemData.h"

ASandboxWorldManager::ASandboxWorldManager() {
  PrimaryActorTick.bCanEverTick = true;
  // OPTIMIZATION: Tick disabled by default. Enabled only during loading.
  PrimaryActorTick.bStartWithTickEnabled = false;
}

void ASandboxWorldManager::BeginPlay() {
  Super::BeginPlay();

  // Setup auto-save timer if configured
  if (AutoSaveInterval > 0.0f) {
    GetWorldTimerManager().SetTimer(AutoSaveTimerHandle, this,
                                    &ASandboxWorldManager::PerformAutoSave,
                                    AutoSaveInterval, true);
  }
}

void ASandboxWorldManager::PerformAutoSave() { SaveWorld(); }

void ASandboxWorldManager::SaveWorld() {
  UWorld *World = GetWorld();
  if (!World)
    return;

  // --- Juice: notify listeners that save is starting ---
  OnSaveStarted.Broadcast();

  FString CurrentLevelName = UGameplayStatics::GetCurrentLevelName(this);

  // 1. Try to load existing save to preserve data from other levels
  USandboxSaveGame *SaveInst = nullptr;
  if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0)) {
    SaveInst = Cast<USandboxSaveGame>(
        UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0));
  }

  // Create new if invalid
  if (!SaveInst) {
    SaveInst = Cast<USandboxSaveGame>(UGameplayStatics::CreateSaveGameObject(
        USandboxSaveGame::StaticClass()));
  }

  if (!SaveInst)
    return;

  // --- CLEANUP ---
  // Remove items belonging to the current level before rewriting
  SaveInst->Items.RemoveAll([&CurrentLevelName](const FSavedItemCompact &Item) {
    return Item.LevelName == CurrentLevelName;
  });

  // --- COLLECTION ---
  // Reconstruct palette lookup
  TMap<FString, int32> PaletteLookup;
  for (int32 i = 0; i < SaveInst->AssetPalette.Num(); i++) {
    PaletteLookup.Add(SaveInst->AssetPalette[i], i);
  }

  // Collect all saveable actors and build an index map for connections
  TArray<AActor *> SaveableActors;
  TMap<AActor *, int32> ActorToSaveIndex;

  for (TActorIterator<AActor> It(World); It; ++It) {
    AActor *Actor = *It;
    if (!IsValid(Actor))
      continue;

    USandboxIdentityComponent *Identity =
        Actor->FindComponentByClass<USandboxIdentityComponent>();
    if (Identity && Identity->SourceItemData) {
      int32 SaveIdx = SaveInst->Items.Num() + SaveableActors.Num();
      ActorToSaveIndex.Add(Actor, SaveIdx);
      SaveableActors.Add(Actor);
    }
  }

  // Now save each actor with connection indices
  for (int32 a = 0; a < SaveableActors.Num(); a++) {
    AActor *Actor = SaveableActors[a];
    USandboxIdentityComponent *Identity =
        Actor->FindComponentByClass<USandboxIdentityComponent>();

    FString AssetPath = Identity->SourceItemData->GetPathName();
    int32 PaletteIndex = -1;

    if (int32 *FoundIdx = PaletteLookup.Find(AssetPath)) {
      PaletteIndex = *FoundIdx;
    } else {
      PaletteIndex = SaveInst->AssetPalette.Add(AssetPath);
      PaletteLookup.Add(AssetPath, PaletteIndex);
    }

    FSavedItemCompact CompactItem;
    CompactItem.PaletteIndex = PaletteIndex;
    CompactItem.Transform = Actor->GetActorTransform();
    CompactItem.LevelName = CurrentLevelName;

    // Save building connections
    USandboxBuildingComponent *Building =
        Actor->FindComponentByClass<USandboxBuildingComponent>();
    if (Building) {
      const TArray<FBuildingConnection> &Conns = Building->GetConnections();
      for (const FBuildingConnection &Conn : Conns) {
        if (Conn.ConnectedActor.IsValid()) {
          if (int32 *ConnIdx =
                  ActorToSaveIndex.Find(Conn.ConnectedActor.Get())) {
            FSavedConnection SavedConn;
            SavedConn.ConnectedItemIndex = *ConnIdx;
            SavedConn.LocalSnapIndex = Conn.LocalSnapIndex;
            SavedConn.RemoteSnapIndex = Conn.RemoteSnapIndex;
            CompactItem.Connections.Add(SavedConn);
          }
        }
      }
    }

    SaveInst->Items.Add(CompactItem);
  }

  // Write metadata
  SaveInst->SaveTimestamp = FDateTime::Now();
  SaveInst->SaveVersion = 2;
  SaveInst->TotalItemCount = SaveInst->Items.Num();

  // Write to disk — async or sync based on config
  if (bUseAsyncSave) {
    UGameplayStatics::AsyncSaveGameToSlot(SaveInst, SaveSlotName, 0);
  } else {
    UGameplayStatics::SaveGameToSlot(SaveInst, SaveSlotName, 0);
  }

  // --- Juice: notify listeners that save completed ---
  OnSaveCompleted.Broadcast();

  if (GEngine) {
    GEngine->AddOnScreenDebugMessage(
        -1, 5.f, FColor::Green,
        FString::Printf(TEXT("Saved %d items for level: %s"),
                        SaveableActors.Num(), *CurrentLevelName));
  }
}

void ASandboxWorldManager::LoadWorld() {
  if (!UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
    return;

  CachedSaveGame = Cast<USandboxSaveGame>(
      UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0));
  if (!CachedSaveGame)
    return;

  // Validate save version
  if (CachedSaveGame->SaveVersion > 2) {
    UE_LOG(LogTemp, Warning,
           TEXT("SandboxWorldManager: Save version %d is newer than "
                "supported. Some data may be lost."),
           CachedSaveGame->SaveVersion);
  }

  UWorld *World = GetWorld();
  if (!World)
    return;

  // --- Juice: notify listeners that loading begins ---
  OnLoadStarted.Broadcast();

  // --- CLEANUP SCENE ---
  // Destroy existing constructed items
  for (TActorIterator<AActor> It(World); It; ++It) {
    AActor *Actor = *It;
    if (Actor->FindComponentByClass<USandboxIdentityComponent>()) {
      Actor->Destroy();
    }
  }

  ClassCache.Empty();
  DataAssetCache.Empty();
  CurrentLoadIndex = 0;

  if (CachedSaveGame->Items.Num() == 0) {
    bIsLoading = false;
    OnLoadCompleted.Broadcast();
    return;
  }

  // Enable tick to start time-sliced loading
  bIsLoading = true;
  SetActorTickEnabled(true);

  if (GEngine) {
    GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Yellow,
                                     TEXT("Starting Async Load..."));
  }
}

void ASandboxWorldManager::Tick(float DeltaTime) {
  Super::Tick(DeltaTime);

  if (!bIsLoading || !CachedSaveGame) {
    SetActorTickEnabled(false);
    return;
  }

  UWorld *World = GetWorld();
  if (!World)
    return;

  FString CurrentLevelName = UGameplayStatics::GetCurrentLevelName(this);
  int32 TotalItems = CachedSaveGame->Items.Num();

  if (TotalItems == 0) {
    bIsLoading = false;
    OnLoadCompleted.Broadcast();
    SetActorTickEnabled(false);
    return;
  }

  double StartTime = FPlatformTime::Seconds();

  FActorSpawnParameters SpawnParams;
  SpawnParams.SpawnCollisionHandlingOverride =
      ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

  // --- TIME-SLICED LOOP ---
  while (CurrentLoadIndex < TotalItems) {
    // Check frame budget
    if ((FPlatformTime::Seconds() - StartTime) > MaxFrameTimeBudget) {
      break;
    }

    if (!CachedSaveGame->Items.IsValidIndex(CurrentLoadIndex)) {
      break;
    }

    const FSavedItemCompact &ItemData = CachedSaveGame->Items[CurrentLoadIndex];

    // Filter: Spawn only items for current level
    if (ItemData.LevelName == CurrentLevelName) {
      int32 PIndex = ItemData.PaletteIndex;

      if (CachedSaveGame->AssetPalette.IsValidIndex(PIndex)) {
        UClass *ClassToSpawn = nullptr;
        USandboxItemData *SourceData = nullptr;

        // Check Cache first
        if (UClass **FoundClass = ClassCache.Find(PIndex)) {
          ClassToSpawn = *FoundClass;
          SourceData = *DataAssetCache.Find(PIndex);
        } else {
          FString AssetPath = CachedSaveGame->AssetPalette[PIndex];

          if (!AssetPath.IsEmpty()) {
            // Load Data Asset
            SourceData = Cast<USandboxItemData>(StaticLoadObject(
                USandboxItemData::StaticClass(), nullptr, *AssetPath));

            if (!SourceData) {
              UE_LOG(LogTemp, Warning,
                     TEXT("SandboxWorldManager: Failed to load ItemData at "
                          "path '%s'. It may have been deleted."),
                     *AssetPath);
            }

            // Resolve Soft Class Ptr
            if (SourceData && !SourceData->ActorClassToSpawn.IsNull()) {
              ClassToSpawn = SourceData->ActorClassToSpawn.LoadSynchronous();
              if (ClassToSpawn) {
                ClassCache.Add(PIndex, ClassToSpawn);
                DataAssetCache.Add(PIndex, SourceData);
              }
            }
          }
        }

        // Spawn
        if (ClassToSpawn && SourceData) {
          AActor *NewActor = World->SpawnActor<AActor>(
              ClassToSpawn, ItemData.Transform, SpawnParams);
          if (NewActor) {
            USandboxIdentityComponent *Identity =
                NewActor->FindComponentByClass<USandboxIdentityComponent>();
            if (!Identity) {
              Identity = NewObject<USandboxIdentityComponent>(NewActor);
              Identity->RegisterComponent();
            }

            Identity->SourceItemData = SourceData;

            // --- Juice: fire per-item event for spawn VFX ---
            OnItemSpawned.Broadcast(NewActor);
          }
        }
      }
    }

    CurrentLoadIndex++;
  }

  // Report Progress
  float Percent =
      (TotalItems > 0) ? (float)CurrentLoadIndex / (float)TotalItems : 1.0f;
  OnLoadProgress.Broadcast(Percent);

  // Completion
  if (CurrentLoadIndex >= TotalItems) {
    bIsLoading = false;

    // --- RECONSTRUCT BUILDING CONNECTIONS ---
    // Collect all spawned actors with Identity component in order
    TArray<AActor *> SpawnedActors;
    for (TActorIterator<AActor> It(World); It; ++It) {
      if ((*It)->FindComponentByClass<USandboxIdentityComponent>()) {
        SpawnedActors.Add(*It);
      }
    }

    // Reconnect based on saved indices
    if (CachedSaveGame) {
      for (int32 i = 0;
           i < CachedSaveGame->Items.Num() && i < SpawnedActors.Num(); i++) {
        const FSavedItemCompact &SavedItem = CachedSaveGame->Items[i];
        USandboxBuildingComponent *Building =
            SpawnedActors[i]->FindComponentByClass<USandboxBuildingComponent>();
        if (!Building)
          continue;

        for (const FSavedConnection &SavedConn : SavedItem.Connections) {
          if (SpawnedActors.IsValidIndex(SavedConn.ConnectedItemIndex)) {
            // Only connect if not already connected (avoid duplicates from
            // bidirectional save)
            TArray<AActor *> Existing = Building->GetConnectedActors();
            if (!Existing.Contains(
                    SpawnedActors[SavedConn.ConnectedItemIndex])) {
              Building->ConnectTo(SpawnedActors[SavedConn.ConnectedItemIndex],
                                  SavedConn.LocalSnapIndex,
                                  SavedConn.RemoteSnapIndex);
            }
          }
        }
      }

      CachedSaveGame = nullptr;
      ClassCache.Empty();
      DataAssetCache.Empty();

      // --- Juice: loading complete ---
      OnLoadCompleted.Broadcast();
      SetActorTickEnabled(false);

      if (GEngine) {
        GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Green,
                                         TEXT("Async Load Completed!"));
      }
    }
  }
}

// =========================================================================
// SAVE MANAGEMENT
// =========================================================================

void ASandboxWorldManager::DeleteSave() {
  if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0)) {
    UGameplayStatics::DeleteGameInSlot(SaveSlotName, 0);

    if (GEngine) {
      GEngine->AddOnScreenDebugMessage(
          -1, 5.f, FColor::Orange,
          FString::Printf(TEXT("Deleted save: %s"), *SaveSlotName));
    }
  }
}

bool ASandboxWorldManager::DoesSaveExist() const {
  return UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0);
}

int32 ASandboxWorldManager::GetSavedItemCount() const {
  if (!UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
    return 0;

  USandboxSaveGame *SaveInst = Cast<USandboxSaveGame>(
      UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0));
  if (!SaveInst)
    return 0;

  FString CurrentLevelName = UGameplayStatics::GetCurrentLevelName(this);
  int32 Count = 0;
  for (const FSavedItemCompact &Item : SaveInst->Items) {
    if (Item.LevelName == CurrentLevelName) {
      Count++;
    }
  }
  return Count;
}