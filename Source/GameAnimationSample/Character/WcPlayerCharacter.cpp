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

	// IA_Focus 使用 Pressed 触发器。同一次按下只处理 Triggered。
	if (InputTag == FocusTag)
	{
		if (Event == ETriggerEvent::Triggered && IsValid(FocusComponent))
		{
			FocusComponent->ToggleFocus();
		}
		return;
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
	MouseTravel = 0.;
	bMouseSwitched = bStickSwitched = false;
}

void AWcPlayerCharacter::HandleSwitchInput(const FVector2D& Axis, bool bStick, ETriggerEvent Event)
{
	bool& bConsumed = bStick ? bStickSwitched : bMouseSwitched;
	if (Event == ETriggerEvent::Completed || Event == ETriggerEvent::Canceled)
	{
		bConsumed = false;
		if (!bStick) MouseTravel = 0.;
		return;
	}

	const double X = FMath::Abs(Axis.X);
	if (bStick && X < FocusComponent->StickSwitchThreshold * 0.35)
	{
		// 摇杆横轴回中即可再次切换，纵轴无需同时归零。
		bConsumed = false;
	}
	if (bConsumed || X <= FMath::Abs(Axis.Y)) return;

	if (bStick)
	{
		if (X < FocusComponent->StickSwitchThreshold) return;
	}
	else
	{
		// 累计短时间内同向的鼠标增量，避免高帧率时单帧位移过小。
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - MouseGestureStart > 0.15 || MouseTravel * Axis.X <= 0.)
		{
			MouseGestureStart = Now;
			MouseTravel = 0.;
		}
		MouseTravel += Axis.X;
		if (FMath::Abs(MouseTravel) < FocusComponent->MouseSwitchThreshold) return;
	}
	bConsumed = true;
	FocusComponent->SwitchFocusTarget(Axis.X > 0. ? EFocusSwitchDirection::Right : EFocusSwitchDirection::Left);
}
