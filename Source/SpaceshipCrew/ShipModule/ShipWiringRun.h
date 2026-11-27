#pragma once

#include "CoreMinimal.h"

/**
 * Общая трасса проводки.
 * У каждого модуля провода идут горизонтально вдоль стены на одной и той же
 * локальной высоте, выше стандартной двери BP_SlidingDoor.
 * Верх той двери: центр проёма −54, половина высоты 130, то есть +76 от центра модуля.
 * Кормовой люк шлюза выше (верх +176) — трассу через него не ведут.
 * Локаль актора: +X вдоль стены, −Y в комнату.
 */
namespace ShipWiringRun
{
	inline constexpr float StandardDoorOpeningCenterLocalZ = -54.0f;
	inline constexpr float StandardDoorPassageHalfHeight = 130.0f;
	inline constexpr float StandardDoorTopLocalZ =
		StandardDoorOpeningCenterLocalZ + StandardDoorPassageHalfHeight;

	/** Зазор от верха стандартной двери до оси жгута. Ручка, общая для всех модулей. */
	inline constexpr float ClearanceAboveDoor = 44.0f;

	/** Ось горизонтального жгута, локальный Z модуля. Один и тот же у всех модулей. */
	inline constexpr float CenterLocalZ = StandardDoorTopLocalZ + ClearanceAboveDoor;

	/** Насколько жгут выступает от внутренней грани стены в комнату (см). */
	inline constexpr float ProudOfInnerFace = 8.0f;

	inline constexpr float WallThickness = 20.0f;

	enum class EFace : uint8
	{
		Front,
		Back,
		Left,
		Right
	};

	/** Поза жгута на грани модуля. Along — сдвиг вдоль стены от центра грани (см). */
	inline FTransform MakeRunOnFace(
		const FVector& ModuleCenter,
		const FVector& ModuleHalfExtent,
		const EFace Face,
		const float Along = 0.0f)
	{
		const float FromOuterFace = WallThickness + ProudOfInnerFace;
		FVector Location = ModuleCenter;
		float Yaw = 0.0f;
		switch (Face)
		{
		case EFace::Left:
			Location.Y -= ModuleHalfExtent.Y - FromOuterFace;
			Location.X += Along;
			Yaw = 180.0f;
			break;
		case EFace::Right:
			Location.Y += ModuleHalfExtent.Y - FromOuterFace;
			Location.X += Along;
			Yaw = 0.0f;
			break;
		case EFace::Front:
			Location.X += ModuleHalfExtent.X - FromOuterFace;
			Location.Y += Along;
			Yaw = -90.0f;
			break;
		case EFace::Back:
			Location.X -= ModuleHalfExtent.X - FromOuterFace;
			Location.Y += Along;
			Yaw = 90.0f;
			break;
		default:
			break;
		}
		Location.Z = ModuleCenter.Z + CenterLocalZ;
		return FTransform(FRotator(0.0f, Yaw, 0.0f), Location);
	}
}
