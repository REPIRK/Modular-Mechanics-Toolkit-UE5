#pragma once

#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SandboxIdentityComponent.h"
#include "SandboxTypes.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "SandboxUtils.generated.h"

/**
 * Global Utility Library.
 * Bridges C++ performance with Blueprint usability.
 */
UCLASS()
class MODULARMECHANICSTOOLKIT_API USandboxUtils : public UBlueprintFunctionLibrary {
  GENERATED_BODY()

public:
  // =========================================================================
  // SECTION: BUILDING & MATH
  // =========================================================================

  /** Performs a raycast and calculates transform with grid snapping. */
  UFUNCTION(BlueprintCallable, Category = "Sandbox|Math",
            meta = (WorldContext = "WorldContextObject"))
  static bool CalculatePlacementTransform(
      const UObject *WorldContextObject, const FVector CameraLocation,
      const FVector CameraForward, float TraceDistance, float GridSize,
      bool bAlignToNormal, float AdditionalYaw, FTransform &OutTransform);

  /** Validates placement using collision overlap check. */
  UFUNCTION(BlueprintCallable, Category = "Sandbox|Collision",
            meta = (WorldContext = "WorldContextObject"))
  static bool IsPlacementValid(const UObject *WorldContextObject,
                               const FVector ItemLocation,
                               const FQuat ItemRotation,
                               UStaticMeshComponent *MeshComponent,
                               AActor *IgnoredActor);

  // =========================================================================
  // SECTION: SETTINGS & OPTIMIZATION
  // =========================================================================

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Settings")
  static void ApplyGraphicsQuality(int32 QualityLevel);

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Settings")
  static void SetScreenMode(int32 Width, int32 Height, int32 Mode);

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Settings")
  static void SetUpscalingMode(int32 Mode);

  UFUNCTION(BlueprintPure, Category = "Sandbox|Settings")
  static int32 GetCurrentUpscalingMode();

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Settings")
  static void SetVSyncEnabled(bool bEnabled);

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Settings")
  static void SetFrameRateLimit(float Limit);

  // =========================================================================
  // SECTION: TIME & AUDIO
  // =========================================================================

  /**
   * Sets global time dilation AND adjusts audio pitch to match speed.
   */
  UFUNCTION(BlueprintCallable, Category = "Sandbox|Time",
            meta = (WorldContext = "WorldContextObject"))
  static void SetGameSpeed(const UObject *WorldContextObject, float Speed,
                           USoundMix *SoundMix, USoundClass *MusicClass,
                           float CurrentMusicVolume, USoundClass *SFXClass,
                           float CurrentSFXVolume);

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Audio",
            meta = (WorldContext = "WorldContextObject"))
  static void SetSoundClassVolume(const UObject *WorldContextObject,
                                  USoundClass *SoundClass, USoundMix *SoundMix,
                                  float Volume);

  UFUNCTION(BlueprintCallable, Category = "Sandbox|Audio")
  static void GetSavedAudioSettings(float &OutMusicVolume, float &OutSFXVolume);

  // =========================================================================
  // SECTION: SYSTEM (Localization)
  // =========================================================================

  UFUNCTION(BlueprintCallable, Category = "Sandbox|System")
  static void SetLanguage(FString CultureCode);

  UFUNCTION(BlueprintPure, Category = "Sandbox|System")
  static FString GetCurrentLanguage();

  // =========================================================================
  // SECTION: WORLD STATISTICS
  // =========================================================================

  /** Returns the number of actors with SandboxIdentityComponent in the world.
   */
  UFUNCTION(BlueprintPure, Category = "Sandbox|World",
            meta = (WorldContext = "WorldContextObject"))
  static int32 GetPlacedItemCount(const UObject *WorldContextObject);

  // =========================================================================
  // SECTION: BUILDING SNAP
  // =========================================================================

  /**
   * Searches for the best snap target near the ghost preview.
   * Returns true if a snap was found and OutTransform is set.
   * If false, use free placement (existing grid-based system).
   */
  UFUNCTION(BlueprintCallable, Category = "Sandbox|Building",
            meta = (WorldContext = "WorldContextObject"))
  static bool
  FindBestSnapTransform(const UObject *WorldContextObject,
                        const TArray<FSnapPointData> &GhostSnapPoints,
                        const FTransform &GhostCurrentTransform,
                        float SnapSearchRadius, FTransform &OutSnappedTransform,
                        AActor *&OutSnapTarget, int32 &OutLocalSnapIndex,
                        int32 &OutRemoteSnapIndex);

  /**
   * Soft-snap version: interpolates between free placement and full snap
   * based on distance, giving a smooth "magnetic" feel.
   * OutSnapStrength is 0..1 (0 = free placement, 1 = fully snapped).
   * Existing Blueprints can keep using FindBestSnapTransform unchanged.
   */
  UFUNCTION(BlueprintCallable, Category = "Sandbox|Building",
            meta = (WorldContext = "WorldContextObject"))
  static bool
  FindSoftSnapTransform(const UObject *WorldContextObject,
                        const TArray<FSnapPointData> &GhostSnapPoints,
                        const FTransform &FreePlacementTransform,
                        float SnapSearchRadius, float SnapPreviewRadius,
                        FTransform &OutTransform, AActor *&OutSnapTarget,
                        int32 &OutLocalSnapIndex, int32 &OutRemoteSnapIndex,
                        float &OutSnapStrength);
};