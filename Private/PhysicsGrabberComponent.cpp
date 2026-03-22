#include "PhysicsGrabberComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/IInputInterface.h"
#include "Kismet/KismetSystemLibrary.h"
#include "NiagaraFunctionLibrary.h"

UPhysicsGrabberComponent::UPhysicsGrabberComponent() {
  PrimaryComponentTick.bCanEverTick = true;
  bIsHolding = false;
  bIsCharging = false;
  CurrentState = EGrabState::Idle;
  CurrentHoldDistance = 200.0f;
  CurrentChargeTime = 0.0f;
}

void UPhysicsGrabberComponent::BeginPlay() {
  Super::BeginPlay();

  AActor *Owner = GetOwner();
  if (ensure(Owner)) {
    PhysicsHandle = Owner->FindComponentByClass<UPhysicsHandleComponent>();
  }
}

void UPhysicsGrabberComponent::TickComponent(
    float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction *ThisTickFunction) {
  Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

  // 1. Update UI state
  UpdateTraceState();

  // 2. Physics logic (Only if holding)
  if (!bIsHolding || !PhysicsHandle)
    return;

  // Safety check: if the component was destroyed externally
  if (!PhysicsHandle->GetGrabbedComponent()) {
    ReleaseObject();
    return;
  }

  FVector CameraLoc, CameraDir;
  FRotator CameraRot;
  if (!GetPlayerViewPoint(CameraLoc, CameraDir, CameraRot))
    return;

  // Calculate Target Position
  FVector FinalPosition = CameraLoc + (CameraDir * CurrentHoldDistance);

  // --- Juice: Inertial Sway ---
  if (SwayStrength > 0.0f) {
    if (bHasPreviousCameraDir) {
      const FVector CamDelta = CameraDir - PreviousCameraDir;
      // Project delta onto camera-local right/up for lateral sway
      const FVector CamRight =
          FVector::CrossProduct(CameraDir, FVector::UpVector).GetSafeNormal();
      const FVector CamUp =
          FVector::CrossProduct(CamRight, CameraDir).GetSafeNormal();
      SwayOffset -= (CamRight * FVector::DotProduct(CamDelta, CamRight) +
                     CamUp * FVector::DotProduct(CamDelta, CamUp)) *
                    SwayStrength * 5.0f;
    }
    // Exponential decay
    SwayOffset *= FMath::Exp(-SwayDamping * DeltaTime);
    FinalPosition += SwayOffset;
    bHasPreviousCameraDir = true;
  }
  PreviousCameraDir = CameraDir;

  // --- Juice: Smooth Pickup Lerp ---
  if (bIsLerpingPickup && PickupLerpTime > 0.0f) {
    PickupElapsed += DeltaTime;
    const float Alpha =
        FMath::Clamp(PickupElapsed / PickupLerpTime, 0.0f, 1.0f);
    // Smooth step for nice ease-out
    const float Smooth = FMath::InterpEaseOut(0.0f, 1.0f, Alpha, 2.0f);
    FinalPosition = FMath::Lerp(GrabStartLocation, FinalPosition, Smooth);
    if (Alpha >= 1.0f) {
      bIsLerpingPickup = false;
    }
  }

  // Custom Spring Physics Calculation — mass-scaled
  float EffectiveStiffness = SpringStiffness;
  float EffectiveDamping = SpringDamping;
  if (bScaleByMass && GrabbedMass > 0.0f) {
    // Heavier objects = softer spring = sluggish feel
    const float MassFactor =
        1.0f / (1.0f + GrabbedMass * MassInfluence * 0.01f);
    EffectiveStiffness *= MassFactor;
    EffectiveDamping *= FMath::Sqrt(MassFactor); // damping scales slower
  }

  // --- Juice: Charge Spring Softening ---
  if (bIsCharging && ChargeSpringMultiplier < 1.0f) {
    const float ChargePct = GetChargePercent();
    EffectiveStiffness *= FMath::Lerp(1.0f, ChargeSpringMultiplier, ChargePct);
  }

  FVector Displacement = FinalPosition - CurrentTargetLocation;
  FVector SpringForce = Displacement * EffectiveStiffness;
  FVector DampingForce = CurrentTargetVelocity * EffectiveDamping;
  FVector Acceleration = SpringForce - DampingForce;

  CurrentTargetVelocity += Acceleration * DeltaTime;
  CurrentTargetLocation += CurrentTargetVelocity * DeltaTime;

  // --- Juice: Charge Jitter ---
  FVector JitterOffset = FVector::ZeroVector;
  if (bIsCharging && ChargeJitterIntensity > 0.0f) {
    const float ChargePct = GetChargePercent();
    const float Amplitude = ChargeJitterIntensity * ChargePct;
    JitterOffset = FVector(FMath::FRandRange(-Amplitude, Amplitude),
                           FMath::FRandRange(-Amplitude, Amplitude),
                           FMath::FRandRange(-Amplitude, Amplitude));
  }

  FRotator TargetRotation = CameraRot + RotationOffset;

  PhysicsHandle->SetTargetLocationAndRotation(
      CurrentTargetLocation + JitterOffset, TargetRotation);

  // --- Juice: Strain feedback ---
  if (UPrimitiveComponent *GrabbedComp = PhysicsHandle->GetGrabbedComponent()) {
    const float ActualDist = FVector::Dist(GrabbedComp->GetComponentLocation(),
                                           CurrentTargetLocation);
    const float StrainPercent = FMath::Clamp(
        ActualDist / FMath::Max(MaxStrainDistance, 1.0f), 0.0f, 1.0f);
    if (StrainPercent > 0.05f) {
      OnHoldStrain.Broadcast(StrainPercent);
    }

    // Auto-drop on overstrain
    if (bAutoDropOnOverstrain && ActualDist > MaxStrainDistance) {
      ReleaseObject();
      return;
    }
  }

  // --- Juice: Charge accumulation ---
  if (bIsCharging) {
    CurrentChargeTime = FMath::Min(CurrentChargeTime + DeltaTime, ChargeTime);
    const float Pct = GetChargePercent();
    OnThrowChargeChanged.Broadcast(Pct);

    // Update state to Charging
    if (CurrentState != EGrabState::Charging) {
      CurrentState = EGrabState::Charging;
      OnGrabStateChanged.Broadcast(CurrentState);
    }
  }
}

// =========================================================================
// SHARED TRACE HELPER
// =========================================================================

bool UPhysicsGrabberComponent::PerformGrabTrace(FHitResult &OutHit) const {
  FVector CamLoc, CamDir;
  FRotator CamRot;
  if (!GetPlayerViewPoint(CamLoc, CamDir, CamRot))
    return false;

  FVector TraceEnd = CamLoc + (CamDir * TraceDistance);
  FCollisionQueryParams Params;
  Params.AddIgnoredActor(GetOwner());

  bool bHit = GetWorld()->LineTraceSingleByChannel(OutHit, CamLoc, TraceEnd,
                                                   ECC_Visibility, Params);

  if (bHit && OutHit.GetComponent()) {
    bool bHasTag = OutHit.GetComponent()->ComponentHasTag(LiftableTag) ||
                   OutHit.GetActor()->ActorHasTag(LiftableTag);
    if (bHasTag && OutHit.GetComponent()->IsSimulatingPhysics()) {
      return true;
    }
  }

  return false;
}

// =========================================================================
// UI STATE
// =========================================================================

void UPhysicsGrabberComponent::UpdateTraceState() {
  EGrabState NewState = EGrabState::Idle;

  if (bIsHolding) {
    NewState = EGrabState::Holding;
  } else {
    FHitResult Hit;
    if (PerformGrabTrace(Hit)) {
      NewState = EGrabState::CanGrab;
    }
  }

  // Broadcast only on change
  if (NewState != CurrentState) {
    CurrentState = NewState;
    if (OnGrabStateChanged.IsBound()) {
      OnGrabStateChanged.Broadcast(CurrentState);
    }
  }
}

// =========================================================================
// GRAB / RELEASE / THROW
// =========================================================================

void UPhysicsGrabberComponent::ToggleGrab() {
  if (bIsHolding) {
    ReleaseObject();
    return;
  }

  if (!PhysicsHandle)
    return;

  FVector CamLoc, CamDir;
  FRotator CamRot;
  if (!GetPlayerViewPoint(CamLoc, CamDir, CamRot))
    return;

  FHitResult Hit;
  if (!PerformGrabTrace(Hit))
    return;

  // Calculate distance
  CurrentHoldDistance = (Hit.Location - CamLoc).Size();
  CurrentHoldDistance =
      FMath::Clamp(CurrentHoldDistance, MinHoldDistance, MaxHoldDistance);

  // Initialize physics state
  CurrentTargetLocation = Hit.Location;
  CurrentTargetVelocity = FVector::ZeroVector;
  RotationOffset = Hit.GetComponent()->GetComponentRotation() - CamRot;

  PhysicsHandle->GrabComponentAtLocationWithRotation(
      Hit.GetComponent(), NAME_None, Hit.Location,
      Hit.GetComponent()->GetComponentRotation());

  // Cache mass for spring scaling
  GrabbedMass = Hit.GetComponent()->GetMass();

  // Spawn VFX
  if (GrabVFXTemplate) {
    ActiveVFX = UNiagaraFunctionLibrary::SpawnSystemAttached(
        GrabVFXTemplate, Hit.GetComponent(), NAME_None, FVector::ZeroVector,
        FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
  }

  bIsHolding = true;
  UpdateTraceState(); // Immediate update

  // --- Juice: Smooth Pickup Lerp ---
  GrabStartLocation = Hit.GetComponent()->GetComponentLocation();
  PickupElapsed = 0.0f;
  bIsLerpingPickup = (PickupLerpTime > 0.0f);

  // Reset sway
  SwayOffset = FVector::ZeroVector;
  bHasPreviousCameraDir = false;

  // --- Juice: notify grab ---
  OnObjectGrabbed.Broadcast(Hit.GetActor());
  PlayHapticPulse(GrabHapticIntensity, HapticDuration);
}

void UPhysicsGrabberComponent::ReleaseObject() {
  if (!GetOwner())
    return;

  AActor *ReleasedActor = GetHeldActor();

  if (PhysicsHandle && PhysicsHandle->GetGrabbedComponent()) {
    PhysicsHandle->GetGrabbedComponent()->WakeAllRigidBodies();
    PhysicsHandle->ReleaseComponent();
  }

  if (ActiveVFX) {
    ActiveVFX->DestroyComponent();
    ActiveVFX = nullptr;
  }

  bIsHolding = false;
  GrabbedMass = 1.0f;
  bIsLerpingPickup = false;
  SwayOffset = FVector::ZeroVector;
  bHasPreviousCameraDir = false;
  UpdateTraceState();

  // --- Juice: notify release ---
  if (ReleasedActor) {
    OnObjectReleased.Broadcast(ReleasedActor);
  }
}

void UPhysicsGrabberComponent::ThrowObject() {
  if (!bIsHolding || !PhysicsHandle)
    return;

  UPrimitiveComponent *HeldComp = PhysicsHandle->GetGrabbedComponent();
  if (!HeldComp)
    return;

  // Get camera direction for throw
  FVector CamLoc, CamDir;
  FRotator CamRot;
  if (!GetPlayerViewPoint(CamLoc, CamDir, CamRot)) {
    ReleaseObject();
    return;
  }

  // Release first, then apply impulse
  AActor *ThrownActor = HeldComp->GetOwner();
  HeldComp->WakeAllRigidBodies();
  PhysicsHandle->ReleaseComponent();

  if (ActiveVFX) {
    ActiveVFX->DestroyComponent();
    ActiveVFX = nullptr;
  }

  bIsHolding = false;
  GrabbedMass = 1.0f;

  // Apply throw impulse
  HeldComp->AddImpulse(CamDir * ThrowForce, NAME_None, true);

  // --- Juice: notify throw with speed ---
  if (ThrownActor) {
    OnObjectThrown.Broadcast(ThrownActor, ThrowForce);
  }

  PlayHapticPulse(ThrowHapticIntensity, HapticDuration);
  bIsCharging = false;
  CurrentChargeTime = 0.0f;

  // --- Juice: Impact detection ---
  if (HeldComp && OnThrownObjectImpact.IsBound()) {
    // Unbind previous if any
    if (TrackedThrownComp.IsValid()) {
      TrackedThrownComp->OnComponentHit.RemoveDynamic(
          this, &UPhysicsGrabberComponent::OnThrownHit);
    }
    TrackedThrownComp = HeldComp;
    HeldComp->OnComponentHit.AddDynamic(this,
                                        &UPhysicsGrabberComponent::OnThrownHit);
  }

  UpdateTraceState();
}

// =========================================================================
// CHARGED THROW
// =========================================================================

void UPhysicsGrabberComponent::StartChargingThrow() {
  if (!bIsHolding || !PhysicsHandle)
    return;

  bIsCharging = true;
  CurrentChargeTime = 0.0f;
}

void UPhysicsGrabberComponent::ReleaseChargedThrow() {
  if (!bIsHolding || !bIsCharging || !PhysicsHandle)
    return;

  UPrimitiveComponent *HeldComp = PhysicsHandle->GetGrabbedComponent();
  if (!HeldComp) {
    bIsCharging = false;
    CurrentChargeTime = 0.0f;
    return;
  }

  // Get camera direction
  FVector CamLoc, CamDir;
  FRotator CamRot;
  if (!GetPlayerViewPoint(CamLoc, CamDir, CamRot)) {
    bIsCharging = false;
    CurrentChargeTime = 0.0f;
    ReleaseObject();
    return;
  }

  const float Charge = GetChargePercent();
  const float ForceMult =
      FMath::Lerp(MinThrowForceMultiplier, MaxThrowForceMultiplier, Charge);
  const float FinalForce = ThrowForce * ForceMult;

  // Release physics handle
  AActor *ThrownActor = HeldComp->GetOwner();
  HeldComp->WakeAllRigidBodies();
  PhysicsHandle->ReleaseComponent();

  if (ActiveVFX) {
    ActiveVFX->DestroyComponent();
    ActiveVFX = nullptr;
  }

  bIsHolding = false;
  bIsCharging = false;
  GrabbedMass = 1.0f;

  // Apply scaled throw impulse
  HeldComp->AddImpulse(CamDir * FinalForce, NAME_None, true);

  if (ThrownActor) {
    OnObjectThrown.Broadcast(ThrownActor, FinalForce);
  }

  // Haptic scales with charge
  PlayHapticPulse(ThrowHapticIntensity * FMath::Lerp(0.4f, 1.0f, Charge),
                  HapticDuration * FMath::Lerp(0.5f, 1.5f, Charge));
  CurrentChargeTime = 0.0f;

  // --- Juice: Impact detection ---
  if (HeldComp && OnThrownObjectImpact.IsBound()) {
    if (TrackedThrownComp.IsValid()) {
      TrackedThrownComp->OnComponentHit.RemoveDynamic(
          this, &UPhysicsGrabberComponent::OnThrownHit);
    }
    TrackedThrownComp = HeldComp;
    HeldComp->OnComponentHit.AddDynamic(this,
                                        &UPhysicsGrabberComponent::OnThrownHit);
  }

  UpdateTraceState();
}

float UPhysicsGrabberComponent::GetChargePercent() const {
  if (ChargeTime <= KINDA_SMALL_NUMBER)
    return 1.0f;
  return FMath::Clamp(CurrentChargeTime / ChargeTime, 0.0f, 1.0f);
}

// =========================================================================
// ROTATION & DISTANCE
// =========================================================================

void UPhysicsGrabberComponent::RotateHeldObject(float YawInput,
                                                float PitchInput) {
  if (!bIsHolding)
    return;

  const float RotationSpeed = 3.0f;
  RotationOffset.Yaw += YawInput * RotationSpeed;
  RotationOffset.Pitch += PitchInput * RotationSpeed;
}

void UPhysicsGrabberComponent::ChangeHoldDistance(float AxisValue) {
  if (!bIsHolding)
    return;
  CurrentHoldDistance += AxisValue * DistanceScrollSpeed;
  CurrentHoldDistance =
      FMath::Clamp(CurrentHoldDistance, MinHoldDistance, MaxHoldDistance);
}

// =========================================================================
// GETTERS
// =========================================================================

bool UPhysicsGrabberComponent::IsHolding() const { return bIsHolding; }

AActor *UPhysicsGrabberComponent::GetHeldActor() const {
  if (!bIsHolding || !PhysicsHandle)
    return nullptr;

  UPrimitiveComponent *GrabbedComp = PhysicsHandle->GetGrabbedComponent();
  return GrabbedComp ? GrabbedComp->GetOwner() : nullptr;
}

// =========================================================================
// UTILITY
// =========================================================================

bool UPhysicsGrabberComponent::GetPlayerViewPoint(FVector &OutLoc,
                                                  FVector &OutDir,
                                                  FRotator &OutRot) const {
  if (APawn *Pawn = Cast<APawn>(GetOwner())) {
    if (AController *C = Pawn->GetController()) {
      if (APlayerController *PC = Cast<APlayerController>(C)) {
        PC->GetPlayerViewPoint(OutLoc, OutRot);
        OutDir = OutRot.Vector();
        return true;
      }
    }
  }
  return false;
}

void UPhysicsGrabberComponent::PlayHapticPulse(float Intensity,
                                               float Duration) const {
  if (Intensity <= 0.0f)
    return;

  if (APawn *Pawn = Cast<APawn>(GetOwner())) {
    if (APlayerController *PC =
            Cast<APlayerController>(Pawn->GetController())) {
      PC->PlayDynamicForceFeedback(FMath::Clamp(Intensity, 0.0f, 1.0f),
                                   Duration, true, true, true, true);
    }
  }
}

void UPhysicsGrabberComponent::OnThrownHit(UPrimitiveComponent *HitComp,
                                           AActor *OtherActor,
                                           UPrimitiveComponent *OtherComp,
                                           FVector NormalImpulse,
                                           const FHitResult &Hit) {
  // Broadcast impact force, then unsubscribe (one-shot)
  const float ImpactMagnitude = NormalImpulse.Size();
  AActor *ImpactActor = HitComp ? HitComp->GetOwner() : nullptr;

  if (ImpactActor && ImpactMagnitude > 10.0f) {
    OnThrownObjectImpact.Broadcast(ImpactActor, ImpactMagnitude);
  }

  // Unsubscribe — fire only once per throw
  if (HitComp) {
    HitComp->OnComponentHit.RemoveDynamic(
        this, &UPhysicsGrabberComponent::OnThrownHit);
  }
  TrackedThrownComp.Reset();
}