#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WcTimeDilationResolver.h"
#include "WcTimeDilationSubsystem.generated.h"

UCLASS(meta=(DisplayName="时缓子系统"))
class GAMEANIMATIONSAMPLE_API UWcTimeDilationSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 来源失效时自动结束时缓。指定对象时必须提供目标，全局时缓请将目标留空。 */
	UFUNCTION(BlueprintCallable, Category="时缓", meta=(DisplayName="申请时缓", ReturnDisplayName="时缓句柄"))
	FWcTimeDilationHandle RequestTimeDilation(UPARAM(DisplayName="来源") UObject* Source,
		UPARAM(DisplayName="时缓请求") const FWcTimeDilationRequest& Request, UPARAM(DisplayName="目标对象") AActor* Target = nullptr);

	UFUNCTION(BlueprintCallable, Category="时缓", meta=(DisplayName="释放时缓"))
	void ReleaseTimeDilation(UPARAM(DisplayName="时缓句柄") FWcTimeDilationHandle Handle, UPARAM(DisplayName="立即结束") bool bImmediate = false);

	UFUNCTION(BlueprintCallable, Category="时缓", meta=(DisplayName="释放指定来源的全部时缓"))
	void ReleaseAllForSource(UPARAM(DisplayName="来源") UObject* Source, UPARAM(DisplayName="立即结束") bool bImmediate = false);

	/** 正在渐出的时缓仍视为生效。 */
	UFUNCTION(BlueprintPure, Category="时缓", meta=(DisplayName="时缓是否生效", ReturnDisplayName="是否生效"))
	bool IsTimeDilationActive(UPARAM(DisplayName="时缓句柄") FWcTimeDilationHandle Handle) const;

	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	void Apply(double Now, bool bClear = false);
	TArray<FWcTimeDilationTrack> Tracks;
};
