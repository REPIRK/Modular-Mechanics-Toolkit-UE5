#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "SandboxDestructionAudio.generated.h"


struct FChaosBreakEvent;
class UNiagaraSystem;

// Juice event: bind in Blueprint for UI flash, screen shake etc.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDestruction, FVector, Location,
                                             float, Intensity);

/**
 * Component responsible for playing audio when Chaos Geometry Collection
 * breaks. Optimized to prevent audio spam.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MODULARMECHANICSTOOLKIT_API USandboxDestructionAudio : public UActorComponent {
  GENERATED_BODY()

public:
  USandboxDestructionAudio();

protected:
  virtual void BeginPlay() override;

  UFUNCTION()
  void HandleBreakEvent(const FChaosBreakEvent &BreakEvent);

  void ShutdownAudioLogic();

public:
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
  TObjectPtr<USoundBase> BreakSound;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
  float MinTimeBetweenSounds = 0.15f;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Optimization")
  float MaxAudioDuration = 10.0f;

  /** VFX spawned at break location (dust, debris particles). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
  TObjectPtr<UNiagaraSystem> BreakVFX;

  /** Multiplier controlling how break velocity maps to volume (0..1). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio",
            meta = (ClampMin = "0.01"))
  float VolumeMultiplier = 0.005f;

  /** Fired on each break with location and intensity (0..1). */
  UPROPERTY(BlueprintAssignable, Category = "Events")
  FOnDestruction OnDestruction;

private:
  float LastSoundTime = 0.0f;
  FTimerHandle ShutdownTimerHandle;
  bool bIsActive = false;
};