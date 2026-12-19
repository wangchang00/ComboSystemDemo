#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TableDefine.h"
#include "DataTableConfig.generated.h"

UCLASS(BlueprintType)
class GAMEANIMATIONSAMPLE_API UDataTableConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DataTable")
	TMap<EGameTable, TObjectPtr<UDataTable>> Tables;
};
