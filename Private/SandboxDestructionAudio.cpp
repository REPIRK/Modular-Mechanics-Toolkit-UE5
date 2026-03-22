#include "SandboxDestructionAudio.h"
#include "Chaos/ChaosGameplayEventDispatcher.h"
#include "Engine/World.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"


USandboxDestructionAudio::USandboxDestructionAudio() {
  PrimaryComponentTick.bCanEverTick = false;
}

void USandboxDestructionAudio::BeginPlay() {
  Super::BeginPlay();

  AActor *Owner = GetOwner();
  if (!Owner)
    return;

  UGeometryCollectionComponent *GeometryCollection =
      Owner->FindComponentByClass<UGeometryCollectionComponent>();
  if (GeometryCollection) {
    GeometryCollection->SetNotifyBreaks(true);
    GeometryCollection->OnChaosBreakEvent.AddDynamic(
        this, &USandboxDestructionAudio::HandleBreakEvent);
  }
}

void USandboxDestructionAudio::HandleBreakEvent(
    const FChaosBreakEvent &BreakEvent) {
  if (!IsValid(this) || !GetWorld())
    return;
  if (!BreakSound)
    return;

  // Timer logic to stop listening after major destruction
  if (!bIsActive) {
    bIsActive = true;

    FTimerDelegate TimerDel;
    TimerDel.BindUObject(this, &USandboxDestructionAudio::ShutdownAudioLogic);

    GetWorld()->GetTimerManager().SetTimer(ShutdownTimerHandle, TimerDel,
                                           MaxAudioDuration, false);
  }

  float CurrentTime = GetWorld()->GetTimeSeconds();
  if (CurrentTime - LastSoundTime < MinTimeBetweenSounds) {
    return;
  }

  // Compute intensity from break velocity (0..1 range)
  const float Speed = BreakEvent.Velocity.Size();
  const float Intensity = FMath::Clamp(Speed * VolumeMultiplier, 0.0f, 1.0f);

  // Volume scales with intensity for realistic audio
  if (BreakSound) {
    UGameplayStatics::PlaySoundAtLocation(
        this, BreakSound, BreakEvent.Location,
        FMath::Clamp(Intensity + 0.2f, 0.2f, 1.0f));
  }

  // VFX at break location
  if (BreakVFX) {
    UNiagaraFunctionLibrary::SpawnSystemAtLocation(
        GetWorld(), BreakVFX, BreakEvent.Location, FRotator::ZeroRotator,
        FVector(Intensity + 0.5f), true, true);
  }

  // Juice event for Blueprint (UI flash, screen shake etc.)
  OnDestruction.Broadcast(BreakEvent.Location, Intensity);

  LastSoundTime = CurrentTime;
}

void USandboxDestructionAudio::ShutdownAudioLogic() {
  if (!IsValid(this))
    return;

  AActor *Owner = GetOwner();
  if (!IsValid(Owner))
    return;

  UGeometryCollectionComponent *GeometryCollection =
      Owner->FindComponentByClass<UGeometryCollectionComponent>();

  if (GeometryCollection && GeometryCollection->IsValidLowLevel()) {
    GeometryCollection->OnChaosBreakEvent.RemoveDynamic(
        this, &USandboxDestructionAudio::HandleBreakEvent);
    GeometryCollection->SetNotifyBreaks(false);
  }
}