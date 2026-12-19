#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RuntimeImGuiSubsystem.generated.h"

/** Runtime debug UI, automatically created for game and PIE worlds. */
UCLASS()
class GAMEANIMATIONSAMPLE_API URuntimeImGuiSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

private:
    bool bShowDemo = false;
};
