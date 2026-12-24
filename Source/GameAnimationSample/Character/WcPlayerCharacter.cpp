#include "WcPlayerCharacter.h"

#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameAnimationSample/Camera/FocusComponent.h"
#include "GameAnimationSample/Data/CharacterAnimationConfig.h"

AWcPlayerCharacter::AWcPlayerCharacter()
{
	FocusComponent = CreateDefaultSubobject<UFocusComponent>("FocusComponent");
	InputManagerComp = CreateDefaultSubobject<UPlayerInputManagerComp>("InputComponent");
	ComboSystemComponent = CreateDefaultSubobject<UComboSystemComponent>("ComboSystemComponent");
}

bool AWcPlayerCharacter::GetWantsToStrafe() const
{
	return IsValid(FocusComponent) && FocusComponent->IsFocusing();
}

UCharacterAnimationConfig* AWcPlayerCharacter::GetAnimationConfig() const
{
	return AnimationConfig;
}

void AWcPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		InputManagerComp->InitPlayerInputSetUp(Input);
	}
}

void AWcPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 生命周期内只订阅一次，重新接管主角时无需重复订阅。
	if (IsValid(InputManagerComp))
	{
		PlayerInputHandle = InputManagerComp->AddProcessInputDelegate(
			FProcessInputDelegate::FDelegate::CreateUObject(this, &AWcPlayerCharacter::HandlePlayerInput));
	}
	FocusComponent->OnFocusStarted.AddUniqueDynamic(this, &AWcPlayerCharacter::ResetSwitchInput);
}

void AWcPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(InputManagerComp) && PlayerInputHandle.IsValid())
	{
		InputManagerComp->RemoveProcessInputDelegate(PlayerInputHandle);
		PlayerInputHandle.Reset();
	}
	if (IsValid(FocusComponent))
	{
		FocusComponent->OnFocusStarted.RemoveDynamic(this, &AWcPlayerCharacter::ResetSwitchInput);
	}
	Super::EndPlay(EndPlayReason);
}

void AWcPlayerCharacter::HandlePlayerInput(const FInputActionValue& Value, FGameplayTag InputTag, ETriggerEvent Event)
{
	static const auto MoveTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Move"));
	static const auto LookTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Look"));
	static const auto FocusTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Focus"));
	static const auto SprintTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Sprint"));
	static const auto WalkTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Walk"));
	// IA_Focus 使用 Pressed 触发器。同一次按下只处理 Triggered。
	if (InputTag == FocusTag)
	{
		if (Event == ETriggerEvent::Triggered && IsValid(FocusComponent))
		{
			FocusComponent->ToggleFocus();
		}
		return;
	}
	if (InputTag == SprintTag)
	{
		if (Event == ETriggerEvent::Triggered)
		{
			bWantsToSprint = !bWantsToSprint;
			if (bWantsToSprint)
			{
				bWantsToWalk = false;
			}
		}
	}
	if (InputTag == WalkTag)
	{
		if (Event == ETriggerEvent::Triggered)
		{
			bWantsToWalk = !bWantsToWalk;
			if (bWantsToWalk)
			{
				bWantsToSprint = false;
			}
		}
	}
	if (InputTag == MoveTag)
	{
		if (Event == ETriggerEvent::Triggered && Value.GetValueType() == EInputActionValueType::Axis2D)
		{
			Move(Value.Get<FVector2D>());
		}
		return;
	}
	
	
	// 此处开始为 Look 的处理
	if (InputTag != LookTag) return;

	const bool bGamepad = InputManagerComp->IsGamepadInput();
	const bool bLocked = IsValid(FocusComponent) && FocusComponent->IsFocusing();
	if (bLocked && (Event == ETriggerEvent::Completed || Event == ETriggerEvent::Canceled))
	{
		HandleSwitchInput(FVector2D::ZeroVector, bGamepad, Event);
		return;
	}
	if (Event != ETriggerEvent::Triggered || Value.GetValueType() != EInputActionValueType::Axis2D) return;

	const FVector2D Axis = Value.Get<FVector2D>();
	if (bLocked)
	{
		HandleSwitchInput(Axis, bGamepad, Event);
		if (FocusComponent->FocusCameraConfig.bEnabled) return;
	}
	Look(Axis, bGamepad);
}

void AWcPlayerCharacter::Move(const FVector2D& Axis)
{
	if (!Controller) return;

	// 只使用控制器水平朝向，保持当前固定步态，斜向输入不额外加速。
	const FVector2D Direction = Axis.GetSafeNormal();
	const FRotator Yaw(0., Controller->GetControlRotation().Yaw, 0.);
	AddMovementInput(Yaw.RotateVector(FVector(Direction.Y, Direction.X, 0.)));
}

void AWcPlayerCharacter::Look(const FVector2D& Axis, bool bGamepad)
{
	// 鼠标传入每帧增量，右摇杆传入每秒转速。俯仰方向由 IMC 控制。
	const float Scale = bGamepad ? GetWorld()->GetDeltaSeconds() : 1.f;
	AddControllerYawInput(Axis.X * Scale);
	AddControllerPitchInput(Axis.Y * Scale);
}

void AWcPlayerCharacter::ResetSwitchInput(AActor* Target)
{
	// 新一次锁定不继承上次滑动或拨杆状态，切换目标时保留防连切状态。
	MouseTravel = FVector2D::ZeroVector;
	bMouseSwitched = bStickSwitched = false;
}

void AWcPlayerCharacter::HandleSwitchInput(const FVector2D& Axis, bool bStick, ETriggerEvent Event)
{
	bool& bConsumed = bStick ? bStickSwitched : bMouseSwitched;
	if (Event == ETriggerEvent::Completed || Event == ETriggerEvent::Canceled)
	{
		bConsumed = false;
		if (!bStick) MouseTravel = FVector2D::ZeroVector;
		return;
	}

	// 项目 Look 映射已与屏幕坐标一致，右为正 X，下为正 Y。
	FVector2D Direction = Axis;
	if (bStick)
	{
		const double Magnitude = Axis.Size();
		const double Threshold = FocusComponent->StickSwitchThreshold;
		// 整根摇杆回中后才允许再次切换，避免绕圈时横轴过零触发连切。
		if (Magnitude < Threshold * 0.35) bConsumed = false;
		if (bConsumed || Magnitude < Threshold) return;
	}
	else
	{
		if (bConsumed || Axis.IsNearlyZero()) return;
		// 累计短时间内的二维净位移，反向移动时重新开始一次手势。
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - MouseGestureStart > 0.15 || MouseTravel.IsNearlyZero() || FVector2D::DotProduct(MouseTravel, Axis) < 0.)
		{
			MouseGestureStart = Now;
			MouseTravel = FVector2D::ZeroVector;
		}
		MouseTravel += Axis;
		if (MouseTravel.Size() < FocusComponent->MouseSwitchThreshold) return;
		Direction = MouseTravel;
	}
	bConsumed = true;
	FocusComponent->SwitchFocusByDirection(Direction);
}
