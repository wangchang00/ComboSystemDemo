#include "DataTableManager.h"
#include "DataTableConfig.h"

UDataTable* UDataTableManager::GetConfiguredMonsterTable()
{
	return GetConfiguredTable(EGameTable::Monster);
}

static UDataTable* FindConfiguredTable(const UDataTableConfig* Config, EGameTable TableId)
{
	UDataTable* Table = Config ? Config->Tables.FindRef(TableId).Get() : nullptr;
	if (!Table) return nullptr;
	if ((TableId == EGameTable::Monster && Table->GetRowStruct() != FMonsterTableRow::StaticStruct()) ||
		(TableId == EGameTable::HitEffect && Table->GetRowStruct() != FHitEffectTableRow::StaticStruct()))
	{
		UE_LOG(LogTemp, Error, TEXT("Invalid row type for %s in %s"),
			*UEnum::GetValueAsString(TableId), *Table->GetPathName());
		return nullptr;
	}
	return Table;
}

UDataTable* UDataTableManager::GetConfiguredTable(EGameTable TableId)
{
	return FindConfiguredTable(GetDefault<UDataTableManager>()->TableConfig.LoadSynchronous(), TableId);
}

TArray<FName> UDataTableManager::GetMonsterRowNames()
{
	const UDataTable* Table = GetConfiguredMonsterTable();
	return Table ? Table->GetRowNames() : TArray<FName>();
}

UDataTable* UDataTableManager::GetTable(EGameTable TableId)
{
	if (!LoadedConfig)
	{
		LoadedConfig = TableConfig.LoadSynchronous();
		if (!LoadedConfig)
		{
			UE_LOG(LogTemp, Error, TEXT("Cannot load DataTable config '%s'"), *TableConfig.ToString());
			return nullptr;
		}
	}

	UDataTable* Table = FindConfiguredTable(LoadedConfig, TableId);
	if (!Table)
	{
		UE_LOG(LogTemp, Warning, TEXT("No table configured for %s in %s"),
			*UEnum::GetValueAsString(TableId), *LoadedConfig->GetPathName());
		return nullptr;
	}

	return Table;
}

bool UDataTableManager::GetHitEffectRow(FName EffectId, FHitEffectTableRow& OutRow)
{
	const auto* Row = FindRow<FHitEffectTableRow>(EGameTable::HitEffect, EffectId);
	OutRow = Row ? *Row : FHitEffectTableRow();
	return Row != nullptr;
}

bool UDataTableManager::GetMonsterRow(FName MonsterId, FMonsterTableRow& OutRow)
{
	const FMonsterTableRow* Row = FindRow<FMonsterTableRow>(EGameTable::Monster, MonsterId);
	OutRow = Row ? *Row : FMonsterTableRow();
	return Row != nullptr;
}
