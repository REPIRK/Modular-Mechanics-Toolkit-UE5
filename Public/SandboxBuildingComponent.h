#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "SandboxTypes.h"
#include "SandboxBuildingComponent.generated.h"

class AActor;
class UStaticMesh;
class APlayerController;

// --- Juice events for visual / audio feedback ---

/** Broadcast when snap state changes during ghost preview. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSnapStateChanged, bool,
                                             bIsSnapping, float, SnapStrength);

/** Broadcast when a building piece is placed into the world. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPiecePlaced, AActor *,
                                            PlacedActor);

/** Broadcast when a building piece is picked up for repositioning. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPiecePickedUp);

/**
 * Snap-placement system for building pieces.
 * Auto-generates snap points from mesh bounding box at BeginPlay.
 * Attach to any actor that should participate in building snap.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MODULARMECHANICSTOOLKIT_API USandboxBuildingComponent
    : public UActorComponent {
  GENERATED_BODY()

public:
  USandboxBuildingComponent();

protected:
  virtual void BeginPlay() override;

public:
  // --- CONFIGURATION ---

  /** Radius within which snap assist activates. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|Config")
  float SnapSearchRadius = 150.0f;

  /** Radius at which soft-snap preview starts (should be >= SnapSearchRadius).
   */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|Config")
  float SnapPreviewRadius = 250.0f;

  /** Interpolation speed for smooth snap transitions (0 = instant). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|Config",
            meta = (ClampMin = "0.0"))
  float SnapInterpSpeed = 15.0f;

  /** Whether this actor can participate in snapping. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|Config")
  bool bIsSnappable = true;

  /** Base spacing for auto-generated snap points (cm). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|AutoSnap",
            meta = (ClampMin = "5.0"))
  float AutoSnapBaseSpacing = 80.0f;

  /** Adaptive spacing scale based on mesh size. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|AutoSnap",
            meta = (ClampMin = "0.01"))
  float AutoSnapSpacingScale = 0.35f;

  /** Minimum spacing clamp for generated snap points (cm). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|AutoSnap",
            meta = (ClampMin = "5.0"))
  float AutoSnapMinSpacing = 25.0f;

  /** Maximum spacing clamp for generated snap points (cm). */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|AutoSnap",
            meta = (ClampMin = "10.0"))
  float AutoSnapMaxSpacing = 120.0f;

  /** Per-axis cap for generated points on a single face (performance safety).
   */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|AutoSnap",
            meta = (ClampMin = "1", ClampMax = "16"))
  int32 AutoSnapMaxPointsPerFaceAxis = 6;

  /** Inset from mesh face edges to reduce unstable corner snapping. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|AutoSnap",
            meta = (ClampMin = "0.0"))
  float AutoSnapEdgeInset = 1.0f;

  /** Minimum opposite-facing normal requirement for matching points. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality",
            meta = (ClampMin = "-1.0", ClampMax = "1.0"))
  float RequiredOppositeNormalDot = -0.75f;

  /** If true, only semantically valid snap types can connect. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality")
  bool bUseStrictSnapTypeMatching = true;

  /**
   * If true, allows snapping a ghost ceiling point to a target floor point
   * (placing objects under existing pieces). Disabled by default for
   * stability/anti-sinking behavior.
   */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality")
  bool bAllowCeilingToFloorSnap = false;

  /** Auto-rotate the ghost so selected snap normals become opposite. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality")
  bool bAutoAlignRotationToSnapNormal = true;

  /** Weight for proximity in best-candidate scoring. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality",
            meta = (ClampMin = "0.0"))
  float PositionScoreWeight = 1.0f;

  /** Weight for normal alignment in best-candidate scoring. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality",
            meta = (ClampMin = "0.0"))
  float NormalScoreWeight = 2500.0f;

  /** Penalty for large rotation changes during auto-aligned snapping (degrees).
   */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building|SnapQuality",
            meta = (ClampMin = "0.0"))
  float RotationScoreWeight = 25.0f;

  // --- SNAP DATA (auto-generated) ---

  /** All snap points on this building piece. */
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Building|Debug")
  TArray<FSnapPointData> SnapPoints;

  // --- EVENTS (bind in Blueprint for juice feedback) ---

  UPROPERTY(BlueprintAssignable, Category = "Building|Events")
  FOnSnapStateChanged OnSnapStateChanged;

  UPROPERTY(BlueprintAssignable, Category = "Building|Events")
  FOnPiecePlaced OnPiecePlaced;

  UPROPERTY(BlueprintAssignable, Category = "Building|Events")
  FOnPiecePickedUp OnPiecePickedUp;

  // --- API ---

  /** Auto-generate snap points from mesh bounding box. Called at BeginPlay. */
  UFUNCTION(BlueprintCallable, Category = "Building")
  void GenerateSnapPoints();

  /**
   * Finds the best snap transform for a ghost preview near this actor.
   * @param GhostSnapPoints  Snap points of the item being placed (local space)
   * @param GhostWorldTransform  Current world transform of the ghost
   * @param OutSnappedTransform  The aligned transform if snap found
   * @param OutLocalIndex  Index of the snap point on the ghost
   * @param OutRemoteIndex  Index of the snap point on this actor
   * @return true if a valid snap was found
   */
  UFUNCTION(BlueprintCallable, Category = "Building")
  bool FindBestSnap(const TArray<FSnapPointData> &GhostSnapPoints,
                    const FTransform &GhostWorldTransform,
                    FTransform &OutSnappedTransform, int32 &OutLocalIndex,
                    int32 &OutRemoteIndex) const;

  /**
   * Scans ALL actors in the world with SandboxBuildingComponent (by distance,
   * NOT collision). Returns the best snap across all nearby targets.
   * Use this instead of manual overlap + FindBestSnap to support non-physics
   * actors. GhostActor = the preview being placed (excluded from search).
   */
  UFUNCTION(BlueprintCallable, Category = "Building",
            meta = (WorldContext = "WorldContextObject"))
  static bool FindBestSnapInWorld(const UObject *WorldContextObject,
                                  const TArray<FSnapPointData> &GhostSnapPoints,
                                  const FTransform &GhostWorldTransform,
                                  AActor *GhostActor,
                                  FTransform &OutSnappedTransform,
                                  AActor *&OutSnapTarget, int32 &OutLocalIndex,
                                  int32 &OutRemoteIndex);

  /** Records a data connection between this actor and another (for save/load).
   */
  UFUNCTION(BlueprintCallable, Category = "Building")
  void ConnectTo(AActor *OtherActor, int32 LocalSnapIndex,
                 int32 RemoteSnapIndex);

  /** Removes the data connection to another actor. */
  UFUNCTION(BlueprintCallable, Category = "Building")
  void Disconnect(AActor *OtherActor);

  /** Returns all currently connected actors. */
  UFUNCTION(BlueprintPure, Category = "Building")
  TArray<AActor *> GetConnectedActors() const;

  /** Returns detailed connection info (for save system). */
  const TArray<FBuildingConnection> &GetConnections() const {
    return Connections;
  }

  /** Number of active connections on this piece. */
  UFUNCTION(BlueprintPure, Category = "Building")
  int32 GetConnectionCount() const { return Connections.Num(); }

  /** Number of snap points on this piece. */
  UFUNCTION(BlueprintPure, Category = "Building")
  int32 GetSnapPointCount() const { return SnapPoints.Num(); }

  /** Returns true if this piece has at least one connection to a grounded piece
   *  (floor/ceiling snap). Useful for structural integrity checks. */
  UFUNCTION(BlueprintPure, Category = "Building")
  bool IsStructurallySupported() const;

  /** Disconnects from ALL connected actors at once. */
  UFUNCTION(BlueprintCallable, Category = "Building")
  void DisconnectAll();

  /**
   * Removes the building piece the player is looking at.
   * Line-traces from camera, finds first actor with SandboxBuildingComponent,
   * disconnects from all neighbors, and destroys it.
   * @param PlayerController  The player whose viewpoint to trace from
   * @param TraceDistance     Max trace length in cm (default 1000)
   * @return The actor that was removed, or nullptr if nothing was hit
   */
  UFUNCTION(BlueprintCallable, Category = "Building",
            meta = (WorldContext = "WorldContextObject"))
  static AActor *RemovePieceUnderCrosshair(const UObject *WorldContextObject,
                                           APlayerController *PlayerController,
                                           float TraceDistance = 1000.0f);

  /** Generate snap points for a given mesh (static, for ghost preview). */
  UFUNCTION(BlueprintCallable, Category = "Building")
  static TArray<FSnapPointData> GenerateSnapPointsForMesh(UStaticMesh *Mesh);

private:
  UPROPERTY()
  TArray<FBuildingConnection> Connections;

  /** Check if two snap types are compatible. */
  bool AreSnapTypesCompatible(ESnapType A, ESnapType B) const;

  /** Internal FindBestSnap that also outputs quality score for world search. */
  bool FindBestSnapInternal(const TArray<FSnapPointData> &GhostSnapPoints,
                            const FTransform &GhostWorldTransform,
                            FTransform &OutSnappedTransform,
                            int32 &OutLocalIndex, int32 &OutRemoteIndex,
                            float &OutScore) const;
};
