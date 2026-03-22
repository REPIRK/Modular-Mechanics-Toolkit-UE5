#include "SandboxBuildingComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"

namespace {

static ESnapType GetSnapTypeFromNormal(const FVector &FaceNormal) {
  return FaceNormal.Z > 0.5f
             ? ESnapType::Ceiling
             : (FaceNormal.Z < -0.5f ? ESnapType::Floor : ESnapType::Wall);
}

static TArray<float> BuildAxisSamples(float HalfExtent, float Spacing,
                                      float EdgeInset,
                                      int32 MaxPointsPerFaceAxis) {
  TArray<float> Samples;

  const int32 MaxPoints = FMath::Clamp(MaxPointsPerFaceAxis, 1, 16);
  const float SafeHalfExtent = FMath::Max(0.0f, HalfExtent);
  // Scale inset proportionally so small objects don't lose all snap area.
  // Never inset more than 15% of face half-extent.
  const float MaxInsetRatio = 0.15f;
  const float ProportionalInset =
      FMath::Min(EdgeInset, SafeHalfExtent * MaxInsetRatio);
  const float SafeInset = FMath::Clamp(ProportionalInset, 0.0f, SafeHalfExtent);
  const float UsableHalfExtent = FMath::Max(0.0f, SafeHalfExtent - SafeInset);

  if (UsableHalfExtent <= KINDA_SMALL_NUMBER || Spacing <= KINDA_SMALL_NUMBER ||
      MaxPoints == 1) {
    Samples.Add(0.0f);
    return Samples;
  }

  int32 PointCount = FMath::RoundToInt((UsableHalfExtent * 2.0f) / Spacing) + 1;
  PointCount = FMath::Clamp(PointCount, 1, MaxPoints);

  // Prefer odd sample counts to ensure a center point, but avoid forcing
  // tiny pieces to have too many points.
  if (PointCount > 1 && (PointCount % 2) == 0) {
    if (PointCount == 2) {
      PointCount = 1;
    } else if (PointCount < MaxPoints) {
      PointCount += 1;
    } else {
      PointCount -= 1;
    }
  }

  PointCount = FMath::Max(PointCount, 1);

  if (PointCount == 1) {
    Samples.Add(0.0f);
    return Samples;
  }

  Samples.Reserve(PointCount);
  for (int32 i = 0; i < PointCount; i++) {
    const float Alpha =
        static_cast<float>(i) / static_cast<float>(PointCount - 1);
    Samples.Add(FMath::Lerp(-UsableHalfExtent, UsableHalfExtent, Alpha));
  }

  return Samples;
}

static void AddFaceGridPoints(TArray<FSnapPointData> &Points,
                              const FVector &FaceCenter,
                              const FVector &FaceNormal, const FVector &AxisA,
                              float AxisAHalfExtent, const FVector &AxisB,
                              float AxisBHalfExtent, float Spacing,
                              float EdgeInset, int32 MaxPointsPerFaceAxis) {
  const TArray<float> AxisASamples = BuildAxisSamples(
      AxisAHalfExtent, Spacing, EdgeInset, MaxPointsPerFaceAxis);
  const TArray<float> AxisBSamples = BuildAxisSamples(
      AxisBHalfExtent, Spacing, EdgeInset, MaxPointsPerFaceAxis);

  const FVector SafeNormal = FaceNormal.GetSafeNormal();
  const ESnapType SnapType = GetSnapTypeFromNormal(SafeNormal);

  for (float A : AxisASamples) {
    for (float B : AxisBSamples) {
      FSnapPointData P;
      P.LocalPosition = FaceCenter + (AxisA * A) + (AxisB * B);
      P.LocalNormal = SafeNormal;
      P.Type = SnapType;
      P.bOccupied = false;
      Points.Add(P);
    }
  }
}

static TArray<FSnapPointData>
BuildAutoSnapPoints(const FBoxSphereBounds &Bounds, float BaseSpacing,
                    float SpacingScale, float MinSpacing, float MaxSpacing,
                    int32 MaxPointsPerFaceAxis, float EdgeInset) {
  TArray<FSnapPointData> Points;

  const FVector Extent = Bounds.BoxExtent;
  const FVector Origin = Bounds.Origin;

  const int32 SafeMaxPoints = FMath::Clamp(MaxPointsPerFaceAxis, 1, 16);
  const float SafeMinSpacing = FMath::Max(5.0f, MinSpacing);
  const float SafeMaxSpacing = FMath::Max(SafeMinSpacing, MaxSpacing);
  const float SafeBaseSpacing =
      FMath::Clamp(BaseSpacing, SafeMinSpacing, SafeMaxSpacing);

  const float MeshMaxSize = Extent.GetMax() * 2.0f;
  const float AdaptiveSpacing =
      FMath::Clamp(MeshMaxSize * FMath::Max(0.01f, SpacingScale),
                   SafeMinSpacing, SafeMaxSpacing);
  const float FinalSpacing =
      FMath::Clamp(FMath::Min(SafeBaseSpacing, AdaptiveSpacing), SafeMinSpacing,
                   SafeMaxSpacing);

  Points.Reserve(6 * SafeMaxPoints * SafeMaxPoints);

  // --- 6 face grids (grid points on each bounding box face) ---

  AddFaceGridPoints(Points, Origin + FVector(Extent.X, 0.0f, 0.0f),
                    FVector(1.0f, 0.0f, 0.0f), FVector(0.0f, 1.0f, 0.0f),
                    Extent.Y, FVector(0.0f, 0.0f, 1.0f), Extent.Z, FinalSpacing,
                    EdgeInset, SafeMaxPoints);

  AddFaceGridPoints(Points, Origin + FVector(-Extent.X, 0.0f, 0.0f),
                    FVector(-1.0f, 0.0f, 0.0f), FVector(0.0f, 1.0f, 0.0f),
                    Extent.Y, FVector(0.0f, 0.0f, 1.0f), Extent.Z, FinalSpacing,
                    EdgeInset, SafeMaxPoints);

  AddFaceGridPoints(Points, Origin + FVector(0.0f, Extent.Y, 0.0f),
                    FVector(0.0f, 1.0f, 0.0f), FVector(1.0f, 0.0f, 0.0f),
                    Extent.X, FVector(0.0f, 0.0f, 1.0f), Extent.Z, FinalSpacing,
                    EdgeInset, SafeMaxPoints);

  AddFaceGridPoints(Points, Origin + FVector(0.0f, -Extent.Y, 0.0f),
                    FVector(0.0f, -1.0f, 0.0f), FVector(1.0f, 0.0f, 0.0f),
                    Extent.X, FVector(0.0f, 0.0f, 1.0f), Extent.Z, FinalSpacing,
                    EdgeInset, SafeMaxPoints);

  AddFaceGridPoints(Points, Origin + FVector(0.0f, 0.0f, Extent.Z),
                    FVector(0.0f, 0.0f, 1.0f), FVector(1.0f, 0.0f, 0.0f),
                    Extent.X, FVector(0.0f, 1.0f, 0.0f), Extent.Y, FinalSpacing,
                    EdgeInset, SafeMaxPoints);

  AddFaceGridPoints(Points, Origin + FVector(0.0f, 0.0f, -Extent.Z),
                    FVector(0.0f, 0.0f, -1.0f), FVector(1.0f, 0.0f, 0.0f),
                    Extent.X, FVector(0.0f, 1.0f, 0.0f), Extent.Y, FinalSpacing,
                    EdgeInset, SafeMaxPoints);

  // For small meshes, add corner snap points so tiny objects always have
  // enough attachment area. This prevents the single-center-point problem.
  const float SmallMeshThreshold = 30.0f; // cm
  const float MinExtent = Extent.GetAbsMin();
  if (MinExtent < SmallMeshThreshold) {
    for (int32 sx = -1; sx <= 1; sx += 2) {
      for (int32 sy = -1; sy <= 1; sy += 2) {
        for (int32 sz = -1; sz <= 1; sz += 2) {
          const FVector CornerPos =
              Origin + FVector(Extent.X * sx, Extent.Y * sy, Extent.Z * sz);

          // Use the dominant axis direction as the outward normal.
          const FVector CornerDir = FVector(sx, sy, sz).GetSafeNormal();

          FSnapPointData Corner;
          Corner.LocalPosition = CornerPos;
          Corner.LocalNormal = CornerDir;
          Corner.Type = GetSnapTypeFromNormal(CornerDir);
          Corner.bOccupied = false;
          Points.Add(Corner);
        }
      }
    }
  }

  return Points;
}

} // namespace

USandboxBuildingComponent::USandboxBuildingComponent() {
  PrimaryComponentTick.bCanEverTick = false;
}

void USandboxBuildingComponent::BeginPlay() {
  Super::BeginPlay();

  if (bIsSnappable) {
    GenerateSnapPoints();
  }
}

// =========================================================================
// SNAP POINT GENERATION
// =========================================================================

TArray<FSnapPointData>
USandboxBuildingComponent::GenerateSnapPointsForMesh(UStaticMesh *Mesh) {
  TArray<FSnapPointData> Points;
  if (!Mesh)
    return Points;

  static constexpr float DefaultBaseSpacing = 80.0f;
  static constexpr float DefaultSpacingScale = 0.35f;
  static constexpr float DefaultMinSpacing = 25.0f;
  static constexpr float DefaultMaxSpacing = 120.0f;
  static constexpr int32 DefaultMaxPointsPerFaceAxis = 6;
  static constexpr float DefaultEdgeInset = 1.0f;

  // Use the mesh bounds directly. The bounding box origin reflects the
  // mesh pivot, so snap points align with actual geometry.
  const FBoxSphereBounds MeshBounds = Mesh->GetBounds();

  return BuildAutoSnapPoints(
      MeshBounds, DefaultBaseSpacing, DefaultSpacingScale, DefaultMinSpacing,
      DefaultMaxSpacing, DefaultMaxPointsPerFaceAxis, DefaultEdgeInset);
}

void USandboxBuildingComponent::GenerateSnapPoints() {
  AActor *Owner = GetOwner();
  if (!Owner)
    return;

  FBoxSphereBounds LocalBounds(ForceInitToZero);
  FTransform MeshToActor = FTransform::Identity;
  bool bFoundBounds = false;

  TArray<USceneComponent *> Comps;
  Owner->GetComponents(Comps);

  USceneComponent *MainComp = nullptr;
  for (USceneComponent *Comp : Comps) {
    if (Comp->IsA<UStaticMeshComponent>()) {
      MainComp = Comp;
      break;
    }
    // Match Chaos component by string to avoid physics module dependency
    if (Comp->GetClass()->GetName() == TEXT("GeometryCollectionComponent")) {
      MainComp = Comp;
    }
  }

  if (MainComp) {
    // Generate bounds perfectly aligned to the component's internal geometry
    // (ignores world rotation, fixing the inflated AABB gap bug)
    LocalBounds = MainComp->CalcBounds(FTransform::Identity);
    // Convert from component local space directly to actor local space
    MeshToActor = MainComp->GetComponentTransform().GetRelativeTransform(
        Owner->GetActorTransform());
    bFoundBounds = true;
  }

  if (!bFoundBounds) {
    UE_LOG(LogTemp, Warning,
           TEXT("SandboxBuilding: '%s' has no valid Mesh/Geometry component!"),
           *Owner->GetName());
    return;
  }

  TArray<FSnapPointData> MeshLocalPoints = BuildAutoSnapPoints(
      LocalBounds, AutoSnapBaseSpacing, AutoSnapSpacingScale,
      AutoSnapMinSpacing, AutoSnapMaxSpacing, AutoSnapMaxPointsPerFaceAxis,
      AutoSnapEdgeInset);

  SnapPoints.Empty();
  for (const FSnapPointData &P : MeshLocalPoints) {
    FSnapPointData Converted;
    Converted.LocalPosition = MeshToActor.TransformPosition(P.LocalPosition);
    Converted.LocalNormal =
        MeshToActor.TransformVectorNoScale(P.LocalNormal).GetSafeNormal();
    Converted.Type = P.Type;
    Converted.bOccupied = false;
    SnapPoints.Add(Converted);
  }

  // Auto-scale search radius so wall-to-wall edge snapping works even for
  // large / flat pieces (e.g. roof-to-roof). The radius must reach from one
  // edge of the ghost to the matching edge of the target, which means it
  // needs to cover the full mesh width for side-by-side edge matching.
  const FVector Ext = LocalBounds.BoxExtent;
  const float LargestExtent = Ext.GetMax();
  const float MeshSize = LargestExtent * 2.0f;
  // Detect flat pieces (one axis much smaller than others) — they need extra
  // reach so edge-to-edge Wall-to-Wall matching works when the ghost is near
  // the center of the target (e.g. looking up at a ceiling from below).
  const float SmallestExtent = Ext.GetAbsMin();
  const float FlatnessRatio =
      (LargestExtent > 1.0f) ? (SmallestExtent / LargestExtent) : 1.0f;
  const bool bIsFlat =
      FlatnessRatio < 0.25f; // one axis is < 25% of the largest
  if (MeshSize < 50.0f) {
    SnapSearchRadius = FMath::Max(SnapSearchRadius, 200.0f);
  } else if (bIsFlat) {
    // Flat pieces: radius must reach edge-to-edge for side-by-side matching,
    // but not so large that it pulls from across the room.
    SnapSearchRadius = FMath::Max(SnapSearchRadius, LargestExtent * 1.8f);
  } else {
    // Non-flat pieces: tighter radius to prevent overly aggressive long-range snapping.
    SnapSearchRadius = FMath::Max(SnapSearchRadius, LargestExtent * 1.2f);
  }

  UE_LOG(LogTemp, Log,
         TEXT("SandboxBuilding: '%s' generated %d snap points (bounds "
              "origin=%s extent=%s  searchRadius=%.1f)"),
         *Owner->GetName(), SnapPoints.Num(), *LocalBounds.Origin.ToString(),
         *LocalBounds.BoxExtent.ToString(), SnapSearchRadius);
}

// =========================================================================
// SNAP MATCHING
// =========================================================================

bool USandboxBuildingComponent::AreSnapTypesCompatible(ESnapType A,
                                                       ESnapType B) const {
  if (!bUseStrictSnapTypeMatching)
    return true;

  if (A == ESnapType::Wall && B == ESnapType::Wall)
    return true;

  // Default placement: put object on top of existing target piece.
  if (A == ESnapType::Floor && B == ESnapType::Ceiling)
    return true;

  // Optional underside placement.
  if (bAllowCeilingToFloorSnap && A == ESnapType::Ceiling &&
      B == ESnapType::Floor)
    return true;

  return false;
}

bool USandboxBuildingComponent::FindBestSnap(
    const TArray<FSnapPointData> &GhostSnapPoints,
    const FTransform &GhostWorldTransform, FTransform &OutSnappedTransform,
    int32 &OutLocalIndex, int32 &OutRemoteIndex) const {
  float DiscardedScore = 0.0f;
  return FindBestSnapInternal(GhostSnapPoints, GhostWorldTransform,
                              OutSnappedTransform, OutLocalIndex,
                              OutRemoteIndex, DiscardedScore);
}

bool USandboxBuildingComponent::FindBestSnapInternal(
    const TArray<FSnapPointData> &GhostSnapPoints,
    const FTransform &GhostWorldTransform, FTransform &OutSnappedTransform,
    int32 &OutLocalIndex, int32 &OutRemoteIndex, float &OutScore) const {
  AActor *Owner = GetOwner();
  if (!Owner || SnapPoints.Num() == 0 || GhostSnapPoints.Num() == 0)
    return false;

  FTransform OwnerTransform = Owner->GetActorTransform();
  const FQuat GhostCurrentRotation =
      GhostWorldTransform.GetRotation().GetNormalized();
  const float MaxDistSq = SnapSearchRadius * SnapSearchRadius;
  float BestScore = BIG_NUMBER;
  bool bFound = false;

  OutLocalIndex = -1;
  OutRemoteIndex = -1;
  OutSnappedTransform = GhostWorldTransform;
  OutScore = BIG_NUMBER;

  // Cache connected neighbors to skip snaps that cause overlap.
  const TArray<AActor *> ConnectedActors = GetConnectedActors();

  // --- FLATNESS HEURISTIC ---
  // Detect genuinely FLAT pieces (height << width).
  // Columns (height ~= width) and walls (height > width) are NOT flat.
  bool bTargetFlat = false;
  bool bGhostFlat = false;
  
  FVector TargetMin(BIG_NUMBER), TargetMax(-BIG_NUMBER);
  FVector GhostMin(BIG_NUMBER), GhostMax(-BIG_NUMBER);
  bool bTargetHasHorizontal = false;
  bool bGhostHasHorizontal = false;

  for (const FSnapPointData &P : SnapPoints) {
    if (P.Type == ESnapType::Ceiling || P.Type == ESnapType::Floor)
      bTargetHasHorizontal = true;
    TargetMin = TargetMin.ComponentMin(P.LocalPosition);
    TargetMax = TargetMax.ComponentMax(P.LocalPosition);
  }
  for (const FSnapPointData &P : GhostSnapPoints) {
    if (P.Type == ESnapType::Ceiling || P.Type == ESnapType::Floor)
      bGhostHasHorizontal = true;
    GhostMin = GhostMin.ComponentMin(P.LocalPosition);
    GhostMax = GhostMax.ComponentMax(P.LocalPosition);
  }

  const FVector TargetSize = TargetMax - TargetMin;
  const float TargetMaxH = FMath::Max(TargetSize.X, TargetSize.Y);
  if (TargetMaxH > 1.0f && TargetSize.Z < TargetMaxH * 0.4f)
    bTargetFlat = true;

  const FVector GhostSize = GhostMax - GhostMin;
  const float GhostMaxH = FMath::Max(GhostSize.X, GhostSize.Y);
  if (GhostMaxH > 1.0f && GhostSize.Z < GhostMaxH * 0.4f)
    bGhostFlat = true;

  // --- SIDE-BY-SIDE HEURISTIC ---
  // When ghost and target are BOTH flat ceiling/floor pieces at roughly
  // the same height, prefer side-by-side edge matching over stacking.
  bool bPreferSideBySide = false;
  if (bTargetHasHorizontal && bGhostHasHorizontal && bTargetFlat && bGhostFlat) {
    const float GhostZ = GhostWorldTransform.GetLocation().Z;
    const float TargetZ = OwnerTransform.GetLocation().Z;
    const float ZDiff = FMath::Abs(GhostZ - TargetZ);
    const float PieceHeight = FMath::Max(1.0f, TargetSize.Z);
    bPreferSideBySide = (ZDiff < PieceHeight * 1.5f);
  }

  for (int32 i = 0; i < GhostSnapPoints.Num(); i++) {
    const FSnapPointData &GhostPoint = GhostSnapPoints[i];
    const FVector GhostLocalNormal = GhostPoint.LocalNormal.GetSafeNormal();

    if (GhostLocalNormal.IsNearlyZero())
      continue;

    for (int32 j = 0; j < SnapPoints.Num(); j++) {
      const FSnapPointData &TargetPoint = SnapPoints[j];

      if (TargetPoint.bOccupied)
        continue;

      const FVector TargetWorldNormal =
          OwnerTransform.TransformVectorNoScale(TargetPoint.LocalNormal)
              .GetSafeNormal();

      if (TargetWorldNormal.IsNearlyZero())
        continue;

      const FVector TargetWorldPos =
          OwnerTransform.TransformPosition(TargetPoint.LocalPosition);

      if (!AreSnapTypesCompatible(GhostPoint.Type, TargetPoint.Type))
        continue;

      // --- PRE-ALIGNMENT FILTER for Wall-to-Wall ---
      // Only allow snap pairs where the ghost normal ALREADY roughly
      // opposes the target normal before auto-align rotation.
      // This prevents perpendicular face matching (the 90-degree bug).
      if (GhostPoint.Type == ESnapType::Wall &&
          TargetPoint.Type == ESnapType::Wall) {
        // Flat pieces (roofs) are typically rotationally symmetric and should 
        // auto-align side-by-side regardless of the player's initial camera yaw.
        // Therefore, we only enforce this filter if one of the pieces is tall (wall/column).
        if (!bTargetFlat && !bGhostFlat) {
          const FVector PreAlignGhostWorldN =
              GhostCurrentRotation.RotateVector(GhostLocalNormal).GetSafeNormal();
          const float PreAlignDot =
              FVector::DotProduct(PreAlignGhostWorldN, TargetWorldNormal);
          // Normals must already be roughly opposing (dot < -0.2).
          // Perpendicular faces have dot ~0, same-direction have dot ~+1.
          if (PreAlignDot > -0.2f)
            continue;
        }
      }

      FQuat CandidateRotation = GhostCurrentRotation;

      if (bAutoAlignRotationToSnapNormal) {
        if (GhostPoint.Type == ESnapType::Wall &&
            TargetPoint.Type == ESnapType::Wall) {
          // Wall-to-Wall: rotate ghost so its snap normal faces exactly
          // opposite the target normal. Use world-space ghost normal.
          FVector DesiredGhostWorldN = -TargetWorldNormal;
          DesiredGhostWorldN.Z = 0.0f;
          DesiredGhostWorldN.Normalize();
          FVector CurrentGhostWorldN =
              GhostCurrentRotation.RotateVector(GhostLocalNormal);
          CurrentGhostWorldN.Z = 0.0f;
          CurrentGhostWorldN.Normalize();

          if (!DesiredGhostWorldN.IsNearlyZero() &&
              !CurrentGhostWorldN.IsNearlyZero()) {
            const float DesiredYaw =
                FMath::Atan2(DesiredGhostWorldN.Y, DesiredGhostWorldN.X);
            const float CurrentYaw =
                FMath::Atan2(CurrentGhostWorldN.Y, CurrentGhostWorldN.X);
            const float CorrectionYaw =
                FMath::RadiansToDegrees(DesiredYaw - CurrentYaw);
            const float BaseYaw = GhostCurrentRotation.Rotator().Yaw;
            CandidateRotation =
                FRotator(0.0f, BaseYaw + CorrectionYaw, 0.0f).Quaternion();
          }
        } else if ((GhostPoint.Type == ESnapType::Floor &&
                    TargetPoint.Type == ESnapType::Ceiling) ||
                   (GhostPoint.Type == ESnapType::Ceiling &&
                    TargetPoint.Type == ESnapType::Floor)) {
          CandidateRotation =
              FRotator(0.0f, GhostCurrentRotation.Rotator().Yaw, 0.0f)
                  .Quaternion();
        }
      }

      const FVector CandidateGhostWorldNormal =
          CandidateRotation.RotateVector(GhostPoint.LocalNormal)
              .GetSafeNormal();

      const float NormalDot =
          FVector::DotProduct(CandidateGhostWorldNormal, TargetWorldNormal);

      if (NormalDot > RequiredOppositeNormalDot)
        continue;

      FTransform CandidateTransform = GhostWorldTransform;
      CandidateTransform.SetRotation(CandidateRotation);

      const FVector RotatedGhostPointWorld =
          CandidateTransform.TransformPosition(GhostPoint.LocalPosition);
      const FVector Offset = TargetWorldPos - RotatedGhostPointWorld;
      const float DistSq = Offset.SizeSquared();

      if (DistSq > MaxDistSq)
        continue;

      // --- PHYSICAL OVERLAP CHECK ---
      // Reject if the final snapped position of the ghost lies exactly on top
      // of any actor already connected to the target.
      bool bOverlapsConnected = false;
      const FVector FinalGhostPos = GhostWorldTransform.GetLocation() + Offset;
      {
        const float SmallestDim = FMath::Min3(TargetSize.X, TargetSize.Y, TargetSize.Z);
        const float OverlapThreshold = FMath::Clamp(SmallestDim * 0.3f, 5.0f, 20.0f);
        for (AActor *Neighbor : ConnectedActors) {
          if (Neighbor) {
            const float DistToNeighbor = FVector::Dist(FinalGhostPos, Neighbor->GetActorLocation());
            if (DistToNeighbor < OverlapThreshold) {
              bOverlapsConnected = true;
              break;
            }
          }
        }
      }
      if (bOverlapsConnected)
        continue;

      const FQuat RotationDelta =
          (CandidateRotation * GhostCurrentRotation.Inverse()).GetNormalized();
      const float RotationDeltaDegrees =
          FMath::RadiansToDegrees(RotationDelta.GetAngle());

      const ESnapType GhostCandidateType = GhostPoint.Type;
      const ESnapType TargetDerivedType = TargetPoint.Type;

      const bool bIsWallWallPair = (GhostCandidateType == ESnapType::Wall &&
                                    TargetDerivedType == ESnapType::Wall);

      // Soft bias against snapping that drags preview downward.
      float DownwardOffsetPenalty = 0.0f;
      if (Offset.Z < -50.0f) { // RELAXED: only penalize significant downward shifts
        const float DownwardMultiplier = bIsWallWallPair ? 2.0f : 5.0f;
        DownwardOffsetPenalty = -(Offset.Z + 50.0f) * DownwardMultiplier;
      }

      // Side-by-side penalty: when pieces are flat and at the same level,
      // heavily penalize stacking so edge-to-edge Wall-to-Wall wins.
      float SideBySideStackPenalty = 0.0f;
      if (bPreferSideBySide) {
        const bool bIsStackingPair =
            (GhostCandidateType == ESnapType::Floor &&
             TargetDerivedType == ESnapType::Ceiling) ||
            (GhostCandidateType == ESnapType::Ceiling &&
             TargetDerivedType == ESnapType::Floor);
        if (bIsStackingPair) {
          // RELAXED: Only reject stacking if player aimed far from the center!
          const float LookToCenterDistSq = FVector::DistSquared(TargetWorldPos, GhostWorldTransform.GetLocation());
          if (LookToCenterDistSq > FMath::Square(80.0f)) {
            SideBySideStackPenalty = MaxDistSq * 3.0f;
          }
        }
      }

      // --- FLUSH ALIGNMENT HEURISTIC ---
      float StaggerPenalty = 0.0f;
      if (FMath::IsNearlyEqual(TargetMaxH, GhostMaxH, 5.0f) &&
          FMath::IsNearlyEqual(TargetSize.Z, GhostSize.Z, 5.0f)) {
        const FVector CenterToCenter = FinalGhostPos - OwnerTransform.GetLocation();
        const float ParallelDist = FVector::DotProduct(CenterToCenter, TargetWorldNormal);
        const FVector PerpendicularVector = CenterToCenter - (TargetWorldNormal * ParallelDist);
        // Multiply by 4 so a stagger offset strongly outweighs crosshair proximity.
        StaggerPenalty = PerpendicularVector.SizeSquared() * 4.0f;
      }

      // --- FLAT EDGE BONUS ---
      float FlatEdgeBonus = 0.0f;
      if (bTargetFlat && bGhostFlat && bIsWallWallPair) {
        FlatEdgeBonus = MaxDistSq * 1.0f;
      }

      // --- CROSSHAIR TIE-BREAKER ---
      // When two snapped pieces align perfectly flush, the required translation (DistSq)
      // is identical for all valid pairs of points. This subtle penalty ensures the pair
      // geometrically closest to the user's crosshair (GhostWorldTransform) wins the tie!
      const float TargetToHitDistSq = FVector::DistSquared(TargetWorldPos, GhostWorldTransform.GetLocation());
      const float CrosshairTieBreaker = TargetToHitDistSq * 0.05f;

      // --- DISTANCE FALLOFF ---
      const float GhostToTargetDist = FVector::Dist(
          GhostWorldTransform.GetLocation(), OwnerTransform.GetLocation());
      const float DistanceFalloff = GhostToTargetDist * GhostToTargetDist * 0.5f;

      float Score = (DistSq * PositionScoreWeight) +
                    (RotationDeltaDegrees * RotationScoreWeight) +
                    DownwardOffsetPenalty + SideBySideStackPenalty +
                    StaggerPenalty + DistanceFalloff + CrosshairTieBreaker
                    - FlatEdgeBonus;

      // Clamp: FlatEdgeBonus can push score negative. Ensure positive.
      Score = FMath::Max(Score, 0.1f);

      if (Score < BestScore) {
        BestScore = Score;
        OutLocalIndex = i;
        OutRemoteIndex = j;

        CandidateTransform.SetLocation(CandidateTransform.GetLocation() +
                                       Offset);

        OutSnappedTransform = CandidateTransform;
        bFound = true;
      }
    }
  }

  OutScore = BestScore;
  return bFound;
}

// =========================================================================
// WORLD-WIDE SNAP SEARCH (collision-independent)
// =========================================================================

bool USandboxBuildingComponent::FindBestSnapInWorld(
    const UObject *WorldContextObject,
    const TArray<FSnapPointData> &GhostSnapPoints,
    const FTransform &GhostWorldTransform, AActor *GhostActor,
    FTransform &OutSnappedTransform, AActor *&OutSnapTarget,
    int32 &OutLocalIndex, int32 &OutRemoteIndex) {
  UWorld *World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
  if (!World || GhostSnapPoints.Num() == 0)
    return false;

  const FVector GhostLocation = GhostWorldTransform.GetLocation();
  float GlobalBestScore = BIG_NUMBER;
  bool bGlobalFound = false;

  OutSnapTarget = nullptr;

  for (TActorIterator<AActor> It(World); It; ++It) {
    AActor *Candidate = *It;
    if (!Candidate || Candidate == GhostActor ||
        Candidate->IsPendingKillPending())
      continue;

    USandboxBuildingComponent *Building =
        Candidate->FindComponentByClass<USandboxBuildingComponent>();
    if (!Building || Building->SnapPoints.Num() == 0)
      continue;

    // Quick distance pre-filter: skip actors far away.
    // Tightened from 3.0x to 1.5x to prevent overly aggressive long-range snapping.
    const float DistToGhost =
        FVector::Dist(Candidate->GetActorLocation(), GhostLocation);
    if (DistToGhost > Building->SnapSearchRadius * 1.5f)
      continue;

    FTransform CandidateSnappedTransform;
    int32 CandidateLocalIdx, CandidateRemoteIdx;
    float CandidateInternalScore = BIG_NUMBER;
    if (Building->FindBestSnapInternal(
            GhostSnapPoints, GhostWorldTransform, CandidateSnappedTransform,
            CandidateLocalIdx, CandidateRemoteIdx, CandidateInternalScore)) {
      if (CandidateInternalScore < GlobalBestScore) {
        GlobalBestScore = CandidateInternalScore;
        OutSnappedTransform = CandidateSnappedTransform;
        OutSnapTarget = Candidate;
        OutLocalIndex = CandidateLocalIdx;
        OutRemoteIndex = CandidateRemoteIdx;
        bGlobalFound = true;
      }
    }
  }

  return bGlobalFound;
}

// =========================================================================
// DATA CONNECTIONS (for save/load — no physics)
// =========================================================================

void USandboxBuildingComponent::ConnectTo(AActor *OtherActor,
                                          int32 LocalSnapIndex,
                                          int32 RemoteSnapIndex) {
  if (!OtherActor || !GetOwner())
    return;

  for (const FBuildingConnection &Conn : Connections) {
    if (Conn.ConnectedActor == OtherActor)
      return;
  }

  if (SnapPoints.IsValidIndex(LocalSnapIndex))
    SnapPoints[LocalSnapIndex].bOccupied = true;

  USandboxBuildingComponent *OtherBuilding =
      OtherActor->FindComponentByClass<USandboxBuildingComponent>();
  if (OtherBuilding && OtherBuilding->SnapPoints.IsValidIndex(RemoteSnapIndex))
    OtherBuilding->SnapPoints[RemoteSnapIndex].bOccupied = true;

  FBuildingConnection NewConn;
  NewConn.ConnectedActor = OtherActor;
  NewConn.LocalSnapIndex = LocalSnapIndex;
  NewConn.RemoteSnapIndex = RemoteSnapIndex;
  Connections.Add(NewConn);

  if (OtherBuilding) {
    FBuildingConnection ReverseConn;
    ReverseConn.ConnectedActor = GetOwner();
    ReverseConn.LocalSnapIndex = RemoteSnapIndex;
    ReverseConn.RemoteSnapIndex = LocalSnapIndex;
    OtherBuilding->Connections.Add(ReverseConn);
  }

  // --- Juice: auto-broadcast placement event ---
  OnPiecePlaced.Broadcast(OtherActor);
}

void USandboxBuildingComponent::Disconnect(AActor *OtherActor) {
  if (!OtherActor)
    return;

  for (int32 i = Connections.Num() - 1; i >= 0; i--) {
    if (Connections[i].ConnectedActor == OtherActor) {
      if (SnapPoints.IsValidIndex(Connections[i].LocalSnapIndex))
        SnapPoints[Connections[i].LocalSnapIndex].bOccupied = false;
      Connections.RemoveAt(i);
    }
  }

  USandboxBuildingComponent *OtherBuilding =
      OtherActor->FindComponentByClass<USandboxBuildingComponent>();
  if (OtherBuilding) {
    for (int32 i = OtherBuilding->Connections.Num() - 1; i >= 0; i--) {
      if (OtherBuilding->Connections[i].ConnectedActor == GetOwner()) {
        if (OtherBuilding->SnapPoints.IsValidIndex(
                OtherBuilding->Connections[i].LocalSnapIndex))
          OtherBuilding
              ->SnapPoints[OtherBuilding->Connections[i].LocalSnapIndex]
              .bOccupied = false;
        OtherBuilding->Connections.RemoveAt(i);
      }
    }
  }

  // --- Juice: auto-broadcast pickup event ---
  OnPiecePickedUp.Broadcast();
}

TArray<AActor *> USandboxBuildingComponent::GetConnectedActors() const {
  TArray<AActor *> Result;
  for (const FBuildingConnection &Conn : Connections) {
    if (Conn.ConnectedActor.IsValid())
      Result.Add(Conn.ConnectedActor.Get());
  }
  return Result;
}

bool USandboxBuildingComponent::IsStructurallySupported() const {
  // A piece is "supported" if it — or any piece in its connected graph —
  // has at least one snap point of type Floor or Ceiling.
  // This enables cascade-collapse checks in Blueprint.

  TSet<const AActor *> Visited;
  TArray<const AActor *> Stack;
  Stack.Push(GetOwner());

  while (Stack.Num() > 0) {
    const AActor *Current = Stack.Pop(EAllowShrinking::No);
    if (!Current || Visited.Contains(Current))
      continue;
    Visited.Add(Current);

    const USandboxBuildingComponent *Building =
        Current->FindComponentByClass<USandboxBuildingComponent>();
    if (!Building)
      continue;

    // Check if any snap point is Floor/Ceiling AND occupied — that means
    // something is resting on or hanging from a structural surface.
    for (const FSnapPointData &SP : Building->SnapPoints) {
      if (SP.bOccupied &&
          (SP.Type == ESnapType::Floor || SP.Type == ESnapType::Ceiling)) {
        return true;
      }
    }

    // Traverse connections
    for (const FBuildingConnection &Conn : Building->Connections) {
      if (Conn.ConnectedActor.IsValid()) {
        Stack.Push(Conn.ConnectedActor.Get());
      }
    }
  }

  return false;
}

void USandboxBuildingComponent::DisconnectAll() {
  TArray<AActor *> ToDisconnect = GetConnectedActors();
  for (AActor *Other : ToDisconnect) {
    Disconnect(Other);
  }
}

// =========================================================================
// REMOVE PIECE UNDER CROSSHAIR
// =========================================================================

AActor *USandboxBuildingComponent::RemovePieceUnderCrosshair(
    const UObject *WorldContextObject, APlayerController *PlayerController,
    float TraceDistance) {
  if (!PlayerController)
    return nullptr;

  // Get camera viewpoint
  FVector CamLoc;
  FRotator CamRot;
  PlayerController->GetPlayerViewPoint(CamLoc, CamRot);

  const FVector TraceStart = CamLoc;
  const FVector TraceEnd = CamLoc + CamRot.Vector() * TraceDistance;

  FHitResult Hit;
  FCollisionQueryParams Params;
  Params.AddIgnoredActor(PlayerController->GetPawn());
  Params.bTraceComplex = false;

  UWorld *World = PlayerController->GetWorld();
  if (!World)
    return nullptr;

  if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd,
                                       ECC_Visibility, Params)) {
    return nullptr;
  }

  AActor *HitActor = Hit.GetActor();
  if (!HitActor)
    return nullptr;

  // Check if the hit actor has a SandboxBuildingComponent
  USandboxBuildingComponent *Building =
      HitActor->FindComponentByClass<USandboxBuildingComponent>();
  if (!Building)
    return nullptr;

  // Disconnect from all neighbors and broadcast pickup event
  Building->DisconnectAll();
  Building->OnPiecePickedUp.Broadcast();

  // Destroy the actor
  HitActor->Destroy();

  return HitActor;
}
