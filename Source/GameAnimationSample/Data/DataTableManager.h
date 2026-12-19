#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TableDefine.h"
#include "DataTableManager.generated.h"

class UDataTableConfig;

UCLASS(Config = Game)
class GAMEANIMATIONSAMPLE_API UDataTableManager : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// Also used by level actors in the editor, where no game instance exists.
	static UDataTable* GetConfiguredMonsterTable();
	static TArray<FName> GetMonsterRowNames();
	static UDataTable* GetConfiguredTable(EGameTable TableId);

	UFUNCTION(BlueprintCallable, Category = "DataTable")
	UDataTable* GetTable(EGameTable TableId);

	template<typename RowType>
	const RowType* FindRow(EGameTable TableId, FName RowName)
	{
		UDataTable* Table = GetTable(TableId);
		return Table ? Table->FindRow<RowType>(RowName, TEXT("DataTableManager"), false) : nullptr;
	}

	UFUNCTION(BlueprintCallable, Category = "DataTable", meta = (ExpandBoolAsExecs = "ReturnValue"))
	bool GetMonsterRow(FName MonsterId, FMonsterTableRow& OutRow);

	UFUNCTION(BlueprintCallable, Category = "DataTable", meta = (ExpandBoolAsExecs = "ReturnValue"))
	bool GetHitEffectRow(FName EffectId, FHitEffectTableRow& OutRow);

private:
	UPROPERTY(Config)
	TSoftObjectPtr<UDataTableConfig> TableConfig;

	UPROPERTY(Transient)
	TObjectPtr<UDataTableConfig> LoadedConfig;
};
