// The player character: target lock-on (toggle, switching target, steering the camera onto it).
// The picking and camera maths are in DelveLockOn, where the tests can reach them.
#include "DungeonCharacter.h"
#include "DelveLockOn.h"
#include "DelveAudio.h"
#include "DungeonEnemy.h"
#include "DungeonGameMode.h"
#include "DungeonGenerator.h"
#include "DungeonRoom.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

ADungeonEnemy* ADungeonCharacter::GetLockTarget() const
{
	return LockTarget.Get();
}

void ADungeonCharacter::GatherLockCandidates(TArray<ADungeonEnemy*>& Enemies, TArray<DelveLockOn::FCandidate>& Out) const
{
	Enemies.Reset();
	Out.Reset();
	const ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	const ADungeonRoom* Here = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		ADungeonEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDying())
		{
			continue;
		}
		// Only foes in the room you're in: the one through the wall isn't a target.
		const ADungeonRoom* Theirs = Enemy->GetRoom();
		DelveLockOn::FCandidate C;
		C.Location = Enemy->GetActorLocation();
		C.bValid = !Here || !Theirs || Theirs == Here;
		Enemies.Add(Enemy);
		Out.Add(C);
	}
}

void ADungeonCharacter::ReleaseLock()
{
	LockTarget.Reset();
	bLockedOn = false;
	LockFlick.Reset();
}

void ADungeonCharacter::ToggleLockOn(APlayerController* PC)
{
	if (bLockedOn)
	{
		ReleaseLock();
		Delve::UiSfx(this, ESfx::UiClose, 0.5f);
		return;
	}
	TArray<ADungeonEnemy*> Enemies;
	TArray<DelveLockOn::FCandidate> Candidates;
	GatherLockCandidates(Enemies, Candidates);
	const int32 Pick = DelveLockOn::PickTarget(GetActorLocation(), static_cast<float>(PC->GetControlRotation().Yaw), Candidates);
	if (Pick == INDEX_NONE)
	{
		// Nobody to lock: swing the camera round behind you instead, so the press still does something useful.
		FRotator Control = PC->GetControlRotation();
		Control.Yaw = GetActorRotation().Yaw;
		PC->SetControlRotation(Control);
		return;
	}
	LockTarget = Enemies[Pick];
	bLockedOn = true;
	LockFlick.Reset();
	Delve::UiSfx(this, ESfx::UiOpen, 0.5f);
}

void ADungeonCharacter::UpdateLockOn(APlayerController* PC)
{
	if (!bLockedOn)
	{
		return;
	}
	if (bDead || bInTown)
	{
		ReleaseLock();
		return;
	}
	ADungeonEnemy* Target = LockTarget.Get();
	const bool bFell = !Target || Target->IsDying();
	TArray<ADungeonEnemy*> Enemies;
	TArray<DelveLockOn::FCandidate> Candidates;
	GatherLockCandidates(Enemies, Candidates);
	const int32 Index = Target ? Enemies.IndexOfByKey(Target) : INDEX_NONE;
	const bool bGone = !bFell && (Index == INDEX_NONE || !Candidates[Index].bValid || DelveLockOn::ShouldBreak(GetActorLocation(), Target->GetActorLocation()));
	if (!bFell && !bGone)
	{
		return;
	}
	ReleaseLock();
	if (bFell && PC)
	{
		// The foe went down: carry on with the next one in front of you, if there is one.
		const int32 Next = DelveLockOn::PickTarget(GetActorLocation(), static_cast<float>(PC->GetControlRotation().Yaw), Candidates);
		if (Next != INDEX_NONE)
		{
			LockTarget = Enemies[Next];
			bLockedOn = true;
		}
	}
}

void ADungeonCharacter::SteerLockOn(APlayerController* PC, float MouseYaw, float StickX, float DeltaSeconds)
{
	ADungeonEnemy* Target = LockTarget.Get();
	if (!Target)
	{
		return;
	}
	const FVector From = GetActorLocation();
	const float ViewYaw = static_cast<float>(PC->GetControlRotation().Yaw);
	if (const int32 Dir = LockFlick.Update(MouseYaw, StickX, DeltaSeconds))
	{
		TArray<ADungeonEnemy*> Enemies;
		TArray<DelveLockOn::FCandidate> Candidates;
		GatherLockCandidates(Enemies, Candidates);
		const int32 Current = Enemies.IndexOfByKey(Target);
		const int32 Next = DelveLockOn::SwitchTarget(From, ViewYaw, Candidates, Current, Dir);
		if (Next != Current && Enemies.IsValidIndex(Next))
		{
			Target = Enemies[Next];
			LockTarget = Target;
			Delve::UiSfx(this, ESfx::UiMove, 0.5f);
		}
	}

	// Look from about where the camera's pivot is at a point a third of the way up the foe.
	const float HalfHeight = Target->GetHalfHeight();
	const FVector Aim = Target->GetActorLocation() + FVector(0.f, 0.f, HalfHeight * (2.f * DelveLockOn::AimHeight - 1.f));
	const FVector Eye = From + FVector(0.f, 0.f, 120.f);
	PC->SetControlRotation(DelveLockOn::TurnToward(PC->GetControlRotation(), DelveLockOn::AimAt(Eye, Aim), DeltaSeconds));
}
