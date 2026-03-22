#include "SandboxUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Kismet/GameplayStatics.h"
#include "SandboxBuildingComponent.h"
#include "SandboxIdentityComponent.h"
#include "SandboxSaveGame.h"

// =========================================================================
// BUILDING & MATH
// =========================================================================

bool USandboxUtils::CalculatePlacementTransform(
    const UObject *WorldContextObject, const FVector CameraLocation,
    const FVector CameraForward, float TraceDistance, float GridSize,
    bool bAlignToNormal, float AdditionalYaw, FTransform &OutTransform) {
  UWorld *World = GEngine->GetWorldFromContextObject(
      WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
  if (!World)
    return false;

  FVector TraceStart = CameraLocation;
  FVector TraceEnd = TraceStart + (CameraForward * TraceDistance);

  FHitResult HitResult;
  FCollisionQueryParams QueryParams;
  QueryParams.bTraceComplex = false;

  bool bHit = World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd,
                                              ECC_Visibility, QueryParams);

  FQuat YawRotation(FVector::UpVector, FMath::DegreesToRadians(AdditionalYaw));

  if (bHit) {
    FVector FinalLocation = HitResult.Location;
    FQuat FinalRotation = FQuat::Identity;

    // 1. Grid Snapping
    if (GridSize > 0.0f) {
      FinalLocation.X = FMath::GridSnap(FinalLocation.X, GridSize);
      FinalLocation.Y = FMath::GridSnap(FinalLocation.Y, GridSize);
    }

    // 2. Align to Surface Normal
    if (bAlignToNormal) {
      FinalRotation =
          FRotationMatrix::MakeFromZ(HitResult.ImpactNormal).ToQuat();
    }

    // 3. Apply Player Rotation
    FinalRotation = FinalRotation * YawRotation;

    OutTransform.SetLocation(FinalLocation);
    OutTransform.SetRotation(FinalRotation);
    OutTransform.SetScale3D(FVector(1.0f));
    return true;
  }

  // --- Logic for Aiming at Sky ---
  FVector FloatingLocation =
      TraceStart + (CameraForward * (TraceDistance * 0.5f));

  if (GridSize > 0.0f) {
    FloatingLocation.X = FMath::GridSnap(FloatingLocation.X, GridSize);
    FloatingLocation.Y = FMath::GridSnap(FloatingLocation.Y, GridSize);
    FloatingLocation.Z = FMath::GridSnap(FloatingLocation.Z, GridSize);
  }

  OutTransform.SetLocation(FloatingLocation);
  OutTransform.SetRotation(YawRotation);
  OutTransform.SetScale3D(FVector(1.0f));

  return false;
}

bool USandboxUtils::IsPlacementValid(const UObject *WorldContextObject,
                                     const FVector ItemLocation,
                                     const FQuat ItemRotation,
                                     UStaticMeshComponent *MeshComponent,
                                     AActor *IgnoredActor) {
  if (!WorldContextObject || !MeshComponent || !MeshComponent->GetStaticMesh())
    return true;

  UWorld *World = GEngine->GetWorldFromContextObject(
      WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
  if (!World)
    return false;

  FVector Min, Max;
  MeshComponent->GetLocalBounds(Min, Max);
  FVector LocalCenter = (Min + Max) * 0.5f;
  FVector BoxExtent = (Max - Min) * 0.5f;

  // Slight shrink to prevent collision with the floor
  BoxExtent *= 0.98f;

  FVector WorldCenter = ItemLocation + ItemRotation.RotateVector(LocalCenter);

  FCollisionQueryParams QueryParams;
  QueryParams.AddIgnoredActor(IgnoredActor);
  if (IgnoredActor && IgnoredActor->GetOwner()) {
    QueryParams.AddIgnoredActor(IgnoredActor->GetOwner());
  }

  bool bHit = World->OverlapBlockingTestByChannel(
      WorldCenter, ItemRotation, ECC_Visibility,
      FCollisionShape::MakeBox(BoxExtent), QueryParams);

  return !bHit;
}

// =========================================================================
// SETTINGS
// =========================================================================

void USandboxUtils::ApplyGraphicsQuality(int32 QualityLevel) {
  UGameUserSettings *Settings = GEngine->GetGameUserSettings();
  if (!Settings)
    return;

  Settings->SetOverallScalabilityLevel(QualityLevel);

  if (IConsoleVariable *CVarPathTracing =
          IConsoleManager::Get().FindConsoleVariable(TEXT("r.PathTracing"))) {
    CVarPathTracing->Set(0, ECVF_SetByCode);
  }

  if (IConsoleVariable *CVarLumenHWRT =
          IConsoleManager::Get().FindConsoleVariable(
              TEXT("r.Lumen.HardwareRayTracing"))) {
    int32 HWRTValue = (QualityLevel >= 2) ? 1 : 0;
    CVarLumenHWRT->Set(HWRTValue, ECVF_SetByCode);
  }

  Settings->ApplySettings(false);
}

void USandboxUtils::SetScreenMode(int32 Width, int32 Height, int32 Mode) {
  UGameUserSettings *Settings = GEngine->GetGameUserSettings();
  if (!Settings)
    return;

  Settings->SetScreenResolution(FIntPoint(Width, Height));

  EWindowMode::Type WindowMode = EWindowMode::WindowedFullscreen;
  switch (Mode) {
  case 0:
    WindowMode = EWindowMode::Fullscreen;
    break;
  case 1:
    WindowMode = EWindowMode::WindowedFullscreen;
    break;
  case 2:
    WindowMode = EWindowMode::Windowed;
    break;
  }
  Settings->SetFullscreenMode(WindowMode);
  Settings->ApplySettings(false);
}

void USandboxUtils::SetUpscalingMode(int32 Mode) {
  static IConsoleVariable *CVarScreenPerc =
      IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
  if (!CVarScreenPerc)
    return;

  float TargetPercentage = 100.0f;
  switch (Mode) {
  case 0:
    TargetPercentage = 100.0f;
    break;
  case 1:
    TargetPercentage = 66.6f;
    break;
  case 2:
    TargetPercentage = 58.0f;
    break;
  case 3:
    TargetPercentage = 50.0f;
    break;
  default:
    TargetPercentage = 100.0f;
    break;
  }
  CVarScreenPerc->Set(TargetPercentage, ECVF_SetByCode);
}

int32 USandboxUtils::GetCurrentUpscalingMode() {
  static IConsoleVariable *CVarScreenPerc =
      IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
  if (!CVarScreenPerc)
    return 0;

  float CurrentVal = CVarScreenPerc->GetFloat();

  if (CurrentVal >= 99.0f)
    return 0;
  else if (CurrentVal >= 60.0f)
    return 1;
  else if (CurrentVal >= 55.0f)
    return 2;
  else
    return 3;
}

void USandboxUtils::SetVSyncEnabled(bool bEnabled) {
  UGameUserSettings *Settings = GEngine->GetGameUserSettings();
  if (!Settings)
    return;
  Settings->SetVSyncEnabled(bEnabled);
  Settings->ApplySettings(false);
}

void USandboxUtils::SetFrameRateLimit(float Limit) {
  UGameUserSettings *Settings = GEngine->GetGameUserSettings();
  if (!Settings)
    return;
  Settings->SetFrameRateLimit(Limit);
  Settings->ApplySettings(false);
}

// =========================================================================
// TIME & AUDIO
// =========================================================================

void USandboxUtils::SetGameSpeed(const UObject *WorldContextObject, float Speed,
                                 USoundMix *SoundMix, USoundClass *MusicClass,
                                 float CurrentMusicVolume,
                                 USoundClass *SFXClass,
                                 float CurrentSFXVolume) {
  float ClampedSpeed = FMath::Clamp(Speed, 0.1f, 2.0f);
  UGameplayStatics::SetGlobalTimeDilation(WorldContextObject, ClampedSpeed);

  if (!SoundMix)
    return;

  float SFXPitch = 1.0f;
  float MusicPitch = 1.0f;

  if (ClampedSpeed < 1.0f) {
    SFXPitch = FMath::GetMappedRangeValueClamped(
        FVector2D(0.1f, 1.0f), FVector2D(0.4f, 1.0f), ClampedSpeed);
    MusicPitch = FMath::GetMappedRangeValueClamped(
        FVector2D(0.1f, 1.0f), FVector2D(0.75f, 1.0f), ClampedSpeed);
  } else {
    SFXPitch = FMath::GetMappedRangeValueClamped(
        FVector2D(1.0f, 2.0f), FVector2D(1.0f, 1.4f), ClampedSpeed);
    MusicPitch = FMath::GetMappedRangeValueClamped(
        FVector2D(1.0f, 2.0f), FVector2D(1.0f, 1.1f), ClampedSpeed);
  }

  if (SFXClass) {
    UGameplayStatics::SetSoundMixClassOverride(WorldContextObject, SoundMix,
                                               SFXClass, CurrentSFXVolume,
                                               SFXPitch, 0.5f, true);
  }

  if (MusicClass) {
    UGameplayStatics::SetSoundMixClassOverride(WorldContextObject, SoundMix,
                                               MusicClass, CurrentMusicVolume,
                                               MusicPitch, 0.5f, true);
  }

  UGameplayStatics::PushSoundMixModifier(WorldContextObject, SoundMix);
}

void USandboxUtils::SetSoundClassVolume(const UObject *WorldContextObject,
                                        USoundClass *SoundClass,
                                        USoundMix *SoundMix, float Volume) {
  if (!SoundClass || !SoundMix)
    return;

  UGameplayStatics::SetSoundMixClassOverride(
      WorldContextObject, SoundMix, SoundClass, Volume, 1.0f, 0.0f, true);
  UGameplayStatics::PushSoundMixModifier(WorldContextObject, SoundMix);
}

void USandboxUtils::GetSavedAudioSettings(float &OutMusicVolume,
                                          float &OutSFXVolume) {
  OutMusicVolume = 1.0f;
  OutSFXVolume = 1.0f;
  FString SlotName = TEXT("Settings");

  if (UGameplayStatics::DoesSaveGameExist(SlotName, 0)) {
    USaveGame *LoadedSave = UGameplayStatics::LoadGameFromSlot(SlotName, 0);
    if (USandboxSaveGame *MySave = Cast<USandboxSaveGame>(LoadedSave)) {
      OutMusicVolume = MySave->MusicVolume;
      OutSFXVolume = MySave->SFXVolume;
    }
  }
}

// =========================================================================
// SYSTEM
// =========================================================================

void USandboxUtils::SetLanguage(FString CultureCode) {
  if (FInternationalization::Get().SetCurrentCulture(CultureCode)) {
    FTextLocalizationManager::Get().RefreshResources();
  }
}

FString USandboxUtils::GetCurrentLanguage() {
  return FInternationalization::Get().GetCurrentCulture()->GetName();
}

// =========================================================================
// WORLD STATISTICS
// =========================================================================

int32 USandboxUtils::GetPlacedItemCount(const UObject *WorldContextObject) {
  UWorld *World = GEngine->GetWorldFromContextObject(
      WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
  if (!World)
    return 0;

  int32 Count = 0;
  for (TActorIterator<AActor> It(World); It; ++It) {
    if ((*It)->FindComponentByClass<USandboxIdentityComponent>()) {
      Count++;
    }
  }
  return Count;
}
// BUILDING SNAP
// =========================================================================

bool USandboxUtils::FindBestSnapTransform(
    const UObject *WorldContextObject,
    const TArray<FSnapPointData> &GhostSnapPoints,
    const FTransform &GhostCurrentTransform, float SnapSearchRadius,
    FTransform &OutSnappedTransform, AActor *&OutSnapTarget,
    int32 &OutLocalSnapIndex, int32 &OutRemoteSnapIndex) {
  UWorld *World = GEngine->GetWorldFromContextObject(
      WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
  if (!World)
    return false;

  const FVector GhostLocation = GhostCurrentTransform.GetLocation();
  float BestDistSq = SnapSearchRadius * SnapSearchRadius;
  bool bFound = false;

  for (TActorIterator<AActor> It(World); It; ++It) {
    AActor *HitActor = *It;
    if (!HitActor)
      continue;

    float ActorDistSq =
        FVector::DistSquared(GhostLocation, HitActor->GetActorLocation());
    if (ActorDistSq > (SnapSearchRadius * 4.0f) * (SnapSearchRadius * 4.0f))
      continue;

    USandboxBuildingComponent *Building =
        HitActor->FindComponentByClass<USandboxBuildingComponent>();
    if (!Building || !Building->bIsSnappable)
      continue;

    FTransform CandidateTransform;
    int32 CandidateLocal = -1;
    int32 CandidateRemote = -1;

    if (Building->FindBestSnap(GhostSnapPoints, GhostCurrentTransform,
                               CandidateTransform, CandidateLocal,
                               CandidateRemote)) {
      float DistSq =
          FVector::DistSquared(GhostLocation, CandidateTransform.GetLocation());
      if (DistSq < BestDistSq) {
        BestDistSq = DistSq;
        OutSnappedTransform = CandidateTransform;
        OutSnapTarget = HitActor;
        OutLocalSnapIndex = CandidateLocal;
        OutRemoteSnapIndex = CandidateRemote;
        bFound = true;
      }
    }
  }

  return bFound;
}

// =========================================================================
// SOFT (MAGNETIC) SNAP
// =========================================================================

bool USandboxUtils::FindSoftSnapTransform(
    const UObject *WorldContextObject,
    const TArray<FSnapPointData> &GhostSnapPoints,
    const FTransform &FreePlacementTransform, float SnapSearchRadius,
    float SnapPreviewRadius, FTransform &OutTransform, AActor *&OutSnapTarget,
    int32 &OutLocalSnapIndex, int32 &OutRemoteSnapIndex,
    float &OutSnapStrength) {
  OutSnapStrength = 0.0f;
  OutTransform = FreePlacementTransform;
  OutSnapTarget = nullptr;
  OutLocalSnapIndex = -1;
  OutRemoteSnapIndex = -1;

  // Use the wider preview radius for the underlying search so we can
  // start blending before the hard-snap threshold.
  const float SearchRadius = FMath::Max(SnapSearchRadius, SnapPreviewRadius);

  FTransform SnappedTransform;
  AActor *SnapTarget = nullptr;
  int32 LocalIdx = -1;
  int32 RemoteIdx = -1;

  if (!FindBestSnapTransform(
          WorldContextObject, GhostSnapPoints, FreePlacementTransform,
          SearchRadius, SnappedTransform, SnapTarget, LocalIdx, RemoteIdx)) {
    return false;
  }

  // Calculate distance-based blend alpha.
  const float Dist = FVector::Dist(FreePlacementTransform.GetLocation(),
                                   SnappedTransform.GetLocation());

  // If within hard-snap radius → full strength.
  // If between snap and preview radius → partial blend.
  // If beyond preview radius → shouldn't happen (search filtered), but 0.
  float Alpha;
  if (Dist <= SnapSearchRadius) {
    Alpha = 1.0f;
  } else if (SnapPreviewRadius > SnapSearchRadius) {
    Alpha = 1.0f - FMath::Clamp((Dist - SnapSearchRadius) /
                                    (SnapPreviewRadius - SnapSearchRadius),
                                0.0f, 1.0f);
    // Apply ease-in curve for smoother feel.
    Alpha = Alpha * Alpha;
  } else {
    Alpha = 1.0f;
  }

  // Blend location and rotation.
  OutTransform.SetLocation(FMath::Lerp(FreePlacementTransform.GetLocation(),
                                       SnappedTransform.GetLocation(), Alpha));
  OutTransform.SetRotation(FQuat::Slerp(FreePlacementTransform.GetRotation(),
                                        SnappedTransform.GetRotation(), Alpha));
  OutTransform.SetScale3D(FreePlacementTransform.GetScale3D());

  OutSnapTarget = SnapTarget;
  OutLocalSnapIndex = LocalIdx;
  OutRemoteSnapIndex = RemoteIdx;
  OutSnapStrength = Alpha;

  return true;
}