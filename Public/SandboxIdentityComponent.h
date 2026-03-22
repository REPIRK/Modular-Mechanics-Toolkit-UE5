#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "SandboxItemData.h"
#include "SandboxIdentityComponent.generated.h"

/**
 * Component identifying an actor as part of the Sandbox Save System.
 * Attach to any actor that should be saved/loaded by SandboxWorldManager.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent),
       Blueprintable)
class MODULARMECHANICSTOOLKIT_API USandboxIdentityComponent : public UActorComponent {
  GENERATED_BODY()

public:
  USandboxIdentityComponent();

  /** Reference to the source DataAsset. Required for saving. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity",
            meta = (ExposeOnSpawn = "true"))
  TObjectPtr<USandboxItemData> SourceItemData;

  // Health system removed as per request.
  // This component now solely acts as an identifier for the Save System.
};