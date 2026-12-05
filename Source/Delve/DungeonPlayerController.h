#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DungeonPlayerController.generated.h"

/** Hides and captures the mouse for third-person mouse look. Input itself is read by the character. */
UCLASS()
class DELVE_API ADungeonPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADungeonPlayerController()
	{
		bShowMouseCursor = false;
	}

protected:
	virtual void BeginPlay() override
	{
		Super::BeginPlay();
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
};
