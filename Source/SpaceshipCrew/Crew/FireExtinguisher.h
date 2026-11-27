#pragma once

#include "CoreMinimal.h"
#include "EquippableItem.h"
#include "FireExtinguisher.generated.h"

/**
 * Огнетушитель. Снимает пожар жгута и машины реактора и оставляет целостность там, где её оставил огонь.
 * Жгут и пробоину не чинит.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API AFireExtinguisher : public AEquippableItem
{
	GENERATED_BODY()

public:
	AFireExtinguisher();

	bool CanAffectTarget(const AActor* Target) const;

	virtual void OnPrimaryUse_Implementation(APawn* User) override;
	virtual void TickPrimaryUse_Implementation(APawn* User, float DeltaSeconds) override;
	virtual void EndPrimaryUse_Implementation(APawn* User) override;
	virtual void UpdateUseAim(APawn* User) override;

private:
	void AimNozzleAtView(APawn* User);

	float UseTraceDistance = 220.0f;
};
