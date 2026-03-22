#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "SandboxTypes.generated.h"


class AActor;

/** Type of snap point — determines which faces can connect. */
UENUM(BlueprintType)
enum class ESnapType : uint8 {
  Floor UMETA(DisplayName = "Floor"),
  Wall UMETA(DisplayName = "Wall"),
  Ceiling UMETA(DisplayName = "Ceiling")
};

/** Data describing a single snap point on a building piece. */
USTRUCT(BlueprintType)
struct FSnapPointData {
  GENERATED_BODY()

  /** Position in local space relative to the actor origin. */
  UPROPERTY(EditAnywhere, BlueprintReadOnly)
  FVector LocalPosition = FVector::ZeroVector;

  /** Outward-facing normal in local space. */
  UPROPERTY(EditAnywhere, BlueprintReadOnly)
  FVector LocalNormal = FVector::ZeroVector;

  /** What type of connection this point represents. */
  UPROPERTY(EditAnywhere, BlueprintReadOnly)
  ESnapType Type = ESnapType::Floor;

  /** Whether another piece is already connected here. */
  UPROPERTY(BlueprintReadOnly)
  bool bOccupied = false;
};

/** Stores a single connection between two building actors. */
USTRUCT(BlueprintType)
struct FBuildingConnection {
  GENERATED_BODY()

  UPROPERTY(BlueprintReadOnly)
  TWeakObjectPtr<AActor> ConnectedActor;

  /** Index of the snap point on THIS actor. */
  int32 LocalSnapIndex = -1;

  /** Index of the snap point on the OTHER actor. */
  int32 RemoteSnapIndex = -1;
};
