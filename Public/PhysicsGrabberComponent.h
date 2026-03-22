#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "PhysicsGrabberComponent.generated.h"

// Enum representing the current interaction state for the UI/Crosshair
UENUM(BlueprintType)
enum class EGrabState : uint8 {
  Idle UMETA(DisplayName = "Idle (Dot)"),
  CanGrab UMETA(DisplayName = "Can Grab (Open Hand)"),
  Holding UMETA(DisplayName = "Holding (Closed Hand)"),
  Charging UMETA(DisplayName = "Charging Throw")
};

// Delegate to notify UI about state changes
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnGrabStateChanged, EGrabState,
                                            NewState);

// --- Juice delegates: fire automatically from C++ ---
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnObjectGrabbed, AActor *,
                                            GrabbedActor);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnObjectReleased, AActor *,
                                            ReleasedActor);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnObjectThrown, AActor *,
                                             ThrownActor, float, ThrowSpeed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnThrowChargeChanged, float,
                                            ChargePercent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHoldStrain, float,
                                            StrainPercent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnThrownObjectImpact, AActor *,
                                             ImpactActor, float, ImpactForce);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MODULARMECHANICSTOOLKIT_API UPhysicsGrabberComponent : public UActorComponent {
  GENERATED_BODY()

public:
  UPhysicsGrabberComponent();

protected:
  virtual void BeginPlay() override;

public:
  virtual void
  TickComponent(float DeltaTime, ELevelTick TickType,
                FActorComponentTickFunction *ThisTickFunction) override;

  // --- INTERACTION API ---

  /** Tries to grab an object or release it if already holding. */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void ToggleGrab();

  /** Releases the currently held object. */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void ReleaseObject();

  /** Throws the held object forward with ThrowForce impulse. */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void ThrowObject();

  /** Begin charging a throw. Call on button press (Enhanced Input Started). */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void StartChargingThrow();

  /** Release a charged throw. Call on button release (Enhanced Input
   * Completed). */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void ReleaseChargedThrow();

  /** Returns current throw charge percentage (0.0 - 1.0). */
  UFUNCTION(BlueprintPure, Category = "Interaction")
  float GetChargePercent() const;

  /** Rotates the held object by Yaw/Pitch input (call from input bindings). */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void RotateHeldObject(float YawInput, float PitchInput);

  /** Adjusts the distance of the held object (Mouse Wheel). */
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void ChangeHoldDistance(float AxisValue);

  // --- GETTERS ---

  /** Returns true if currently holding an object. */
  UFUNCTION(BlueprintPure, Category = "Interaction")
  bool IsHolding() const;

  /** Returns the actor being held, or nullptr. */
  UFUNCTION(BlueprintPure, Category = "Interaction")
  AActor *GetHeldActor() const;

  // --- EVENTS ---

  UPROPERTY(BlueprintAssignable, Category = "Interaction")
  FOnGrabStateChanged OnGrabStateChanged;

  /** Fired when an object is grabbed — drive grab sound/VFX from here. */
  UPROPERTY(BlueprintAssignable, Category = "Interaction|Juice")
  FOnObjectGrabbed OnObjectGrabbed;

  /** Fired when an object is released (not thrown). */
  UPROPERTY(BlueprintAssignable, Category = "Interaction|Juice")
  FOnObjectReleased OnObjectReleased;

  /** Fired when an object is thrown. ThrowSpeed = actual impulse magnitude. */
  UPROPERTY(BlueprintAssignable, Category = "Interaction|Juice")
  FOnObjectThrown OnObjectThrown;

  /** Fired every tick while charging throw (0.0 → 1.0). Use for UI/VFX. */
  UPROPERTY(BlueprintAssignable, Category = "Interaction|Juice")
  FOnThrowChargeChanged OnThrowChargeChanged;

  /** Fired every tick when held object is strained (far from target). */
  UPROPERTY(BlueprintAssignable, Category = "Interaction|Juice")
  FOnHoldStrain OnHoldStrain;

  /** Fired when a thrown object hits something. ImpactForce = impulse
   * magnitude. */
  UPROPERTY(BlueprintAssignable, Category = "Interaction|Juice")
  FOnThrownObjectImpact OnThrownObjectImpact;

  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State")
  EGrabState CurrentState;

  // --- CONFIGURATION ---

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
  float TraceDistance = 1000.0f;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
  float MinHoldDistance = 100.0f;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
  float MaxHoldDistance = 1000.0f;

  /** Objects with this tag or component tag can be lifted. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
  FName LiftableTag = "LiftableTag";

  // --- PHYSICS SETTINGS ---

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
  float SpringStiffness = 40.0f;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
  float SpringDamping = 4.0f;

  /** Impulse force applied when throwing. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
  float ThrowForce = 1500.0f;

  /** Scroll speed multiplier for distance adjustment. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
  float DistanceScrollSpeed = 25.0f;

  /** If true, spring stiffness/damping scale by object mass for heavier feel.
   */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
  bool bScaleByMass = false;

  /** Scales how much mass affects spring (lower = less effect). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics",
            meta = (ClampMin = "0.01", EditCondition = "bScaleByMass"))
  float MassInfluence = 0.5f;

  // --- CHARGED THROW ---

  /** Time (seconds) to reach full charge. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics|ChargedThrow")
  float ChargeTime = 1.5f;

  /** Force multiplier at instant tap (0 charge). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics|ChargedThrow",
            meta = (ClampMin = "0.1"))
  float MinThrowForceMultiplier = 0.3f;

  /** Force multiplier at full charge. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics|ChargedThrow",
            meta = (ClampMin = "0.1"))
  float MaxThrowForceMultiplier = 2.5f;

  // --- AUTO-DROP ---

  /** If true, object is released when strain exceeds MaxStrainDistance. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics|Strain")
  bool bAutoDropOnOverstrain = true;

  /** Maximum distance (cm) between object and target before auto-drop. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics|Strain",
            meta = (ClampMin = "50.0", EditCondition = "bAutoDropOnOverstrain"))
  float MaxStrainDistance = 500.0f;

  // --- HAPTIC ---

  /** Rumble intensity on grab (0 = off). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Haptic",
            meta = (ClampMin = "0.0", ClampMax = "1.0"))
  float GrabHapticIntensity = 0.15f;

  /** Rumble intensity on throw (scales with charge). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Haptic",
            meta = (ClampMin = "0.0", ClampMax = "1.0"))
  float ThrowHapticIntensity = 0.6f;

  /** Duration of haptic pulse (seconds). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Haptic",
            meta = (ClampMin = "0.01"))
  float HapticDuration = 0.15f;

  // --- JUICE: SWAY ---

  /** Lateral sway strength when turning camera (0 = off). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Juice|Sway")
  float SwayStrength = 8.0f;

  /** How fast sway decays back to center. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Juice|Sway",
            meta = (ClampMin = "0.1"))
  float SwayDamping = 8.0f;

  // --- JUICE: CHARGE JITTER ---

  /** Max jitter amplitude (cm) at full charge (0 = off). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Juice|Jitter",
            meta = (ClampMin = "0.0"))
  float ChargeJitterIntensity = 3.0f;

  // --- JUICE: SMOOTH PICKUP ---

  /** Duration of smooth pickup lerp (seconds). 0 = instant snap. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Juice|Pickup",
            meta = (ClampMin = "0.0"))
  float PickupLerpTime = 0.1f;

  // --- JUICE: CHARGE SPRING SOFTENING ---

  /** Spring stiffness multiplier at full charge (lower = softer). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Juice|ChargedThrow",
            meta = (ClampMin = "0.01", ClampMax = "1.0"))
  float ChargeSpringMultiplier = 0.3f;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
  TObjectPtr<UNiagaraSystem> GrabVFXTemplate;

private:
  UPROPERTY()
  TObjectPtr<UPhysicsHandleComponent> PhysicsHandle;

  UPROPERTY()
  TObjectPtr<UNiagaraComponent> ActiveVFX;

  bool bIsHolding;
  float CurrentHoldDistance;
  float GrabbedMass = 1.0f; // cached mass of held object

  // Physics interpolation state
  FVector CurrentTargetLocation;
  FVector CurrentTargetVelocity;
  FRotator RotationOffset;

  // Charged throw state
  bool bIsCharging = false;
  float CurrentChargeTime = 0.0f;

  // Sway state
  FVector SwayOffset = FVector::ZeroVector;
  FVector PreviousCameraDir = FVector::ZeroVector;
  bool bHasPreviousCameraDir = false;

  // Smooth pickup state
  FVector GrabStartLocation = FVector::ZeroVector;
  float PickupElapsed = 0.0f;
  bool bIsLerpingPickup = false;

  // Impact tracking
  UPROPERTY()
  TWeakObjectPtr<UPrimitiveComponent> TrackedThrownComp;

  UFUNCTION()
  void OnThrownHit(UPrimitiveComponent *HitComp, AActor *OtherActor,
                   UPrimitiveComponent *OtherComp, FVector NormalImpulse,
                   const FHitResult &Hit);

  /** Internal helper: play haptic feedback on the owning player. */
  void PlayHapticPulse(float Intensity, float Duration) const;

  /** Shared line trace helper. Returns true if a liftable object was hit. */
  bool PerformGrabTrace(FHitResult &OutHit) const;

  /** Updates the UI state based on trace or holding status. */
  void UpdateTraceState();

  /** Helper to get player camera data. */
  bool GetPlayerViewPoint(FVector &OutLoc, FVector &OutDir,
                          FRotator &OutRot) const;
};