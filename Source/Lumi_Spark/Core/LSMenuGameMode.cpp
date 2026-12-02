#include "Core/LSMenuGameMode.h"
#include "Blueprint/UserWidget.h"
#include "UI/LSMainMenuWidget.h"

ALSMenuPlayerController::ALSMenuPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	MainMenuWidgetClass = ULSMainMenuWidget::StaticClass();
}

void ALSMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);

	TSubclassOf<UUserWidget> WidgetClassToUse = MainMenuWidgetClass ? MainMenuWidgetClass : TSubclassOf<UUserWidget>(ULSMainMenuWidget::StaticClass());
	if (WidgetClassToUse && !MainMenuWidgetInstance)
	{
		MainMenuWidgetInstance = CreateWidget<UUserWidget>(this, WidgetClassToUse);
		if (MainMenuWidgetInstance)
		{
			MainMenuWidgetInstance->AddToViewport(10);
			FInputModeUIOnly InputMode;
			InputMode.SetWidgetToFocus(MainMenuWidgetInstance->TakeWidget());
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			SetInputMode(InputMode);
		}
	}

	bShowMouseCursor = true;
}

ALSMenuGameMode::ALSMenuGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ALSMenuPlayerController::StaticClass();
}
