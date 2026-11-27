#pragma once

#include "CoreMinimal.h"
#include "ShipModuleTypes.h"

/**
 * Энергосеть без мира: режим реактора, расход модулей, боевой пул и проводка.
 * Выход = потолок режима × коэффициент поломки. До 30% поломки коэффициент равен 1,
 * дальше (100 − поломка) / 70. Клик гасит расход модуля и не снимает питание с соседей.
 * Мостик и реактор кликом не снимаются. Реактор — источник и из выхода не вычитается.
 * Капитан делит остаток на щиты, оружие и двигатели.
 * Пока стыки не заданы, ток есть у каждого модуля на плане.
 * После SetLinks источник — реактор, пока выход больше нуля. Обрыв до модуля доходит,
 * дальше не проводит: под током искрит и добавляет короткий расход. Клик гасит искры
 * и добавок, метка обрыва остаётся. Искра, оставленная под током, становится пожаром
 * модуля: огнетушитель снимает огонь, сервисный инструмент потом убирает метку и
 * поднимает целостность техники. Пока модуль горит, сервисный инструмент его не чинит.
 * Пожар самого реактора тушится тем же огнетушителем. Пока он горит, целостность
 * реактора не растёт. После тушения её поднимает сервисный инструмент.
 * Закрытая дверь ток не режет.
 */
class FPowerGridSimulation
{
public:
	enum class EMode : uint8
	{
		Idle,
		Nominal,
		Boost,
		Overload,
		Shutdown
	};

	/** Норма до 30% поломки, Ослаблено с 30%, Критично с 60%, Offline на 100%. */
	enum class ECondition : uint8
	{
		Normal,
		Weakened,
		Critical,
		Offline
	};

	enum class EChannel : uint8
	{
		Shields,
		Weapons,
		Engines
	};

	/** Одна строка размещения оборудования: её расход прибавляется к базе модуля. */
	struct FEquipmentDraw
	{
		float Units = 0.0f;
	};

	struct FModule
	{
		FName Id;
		EShipModuleType Type = EShipModuleType::Corridor;
		float BaseDraw = 0.0f;
		TArray<FEquipmentDraw> Equipment;
		bool bPowered = true;
		/** Порванная проводка. Ток до модуля доходит и дальше не идёт, пока метку не снимут. */
		bool bWiringBroken = false;
		/** Пожар на месте обрыва. Клик по плану его не гасит. */
		bool bOnFire = false;
		float SparkSeconds = 0.0f;
		float ExtinguishProgress = 0.0f;
		float ServiceProgress = 0.0f;
		/** Целостность техники модуля. Огонь снижает, сервисный инструмент поднимает. */
		float EquipmentIntegrity = 100.0f;
	};

	/** Стык двух модулей, как ребро Draft.Connections. Закрытая дверь ток не режет. */
	struct FLink
	{
		FName ModuleA;
		FName ModuleB;
		bool bDoorClosed = false;
	};

	/** Порог поломки, до которого режим ещё даёт свой полный потолок. Ручка баланса. */
	static constexpr float FullOutputBreakdownPercent = 30.0f;
	static constexpr float CriticalBreakdownPercent = 60.0f;

	static constexpr float NominalOutput = 100.0f;
	static constexpr float IdleOutput = 40.0f;
	static constexpr float BoostOutput = 140.0f;
	static constexpr float OverloadOutput = 180.0f;

	static constexpr float FireHeatThreshold = 80.0f;
	static constexpr float WorkHeatThreshold = 50.0f;
	static constexpr float OverloadHeatPerSecond = 30.0f;
	static constexpr float BoostHeatPerSecond = 8.0f;
	static constexpr float IdleCoolPerSecond = 15.0f;
	static constexpr float ShutdownCoolPerSecond = 40.0f;
	/** Неразданная единица пула в секунду снимает столько тепла. */
	static constexpr float UnallocatedCoolPerUnitPerSecond = 0.5f;
	static constexpr float HeatIntegrityLossPerSecond = 4.0f;
	static constexpr float FireIntegrityLossPerSecond = 5.0f;
	static constexpr float FireOutputMultiplier = 0.5f;

	static constexpr float ShutdownZeroSeconds = 4.0f;
	static constexpr float ShutdownRecoverSeconds = 8.0f;
	/** Короткий добавок порванной проводки, пока обрыв под током. Ручка баланса. */
	static constexpr float ShortCircuitDraw = 12.0f;
	/** Сколько секунд искра под током копится, прежде чем стать пожаром модуля. */
	static constexpr float SparkIgniteSeconds = 8.0f;
	/** Контакт огнетушителя, после которого пожар модуля гаснет. Метка обрыва остаётся. */
	static constexpr float ExtinguishSeconds = 1.5f;
	/** Контакт сервисного инструмента, после которого метка обрыва снята. */
	static constexpr float ServiceRepairSeconds = 3.0f;
	static constexpr float ModuleFireIntegrityLossPerSecond = 8.0f;
	static constexpr float EquipmentRepairPerSecond = 25.0f;

	void Initialize(TArray<FModule> InModules);
	/** Включает граф. Пустой список оставляет под током только реактор, пока выход больше нуля. */
	void SetLinks(TArray<FLink> InLinks);

	void SetMode(EMode InMode);

	/** Выход, пул и тепло, если переключить режим. Состояние не меняется. */
	struct FModePreview
	{
		float Output = 0.0f;
		float Pool = 0.0f;
		/** Пул этого режима минус пул сейчас. */
		float PoolDelta = 0.0f;
		/** Тепло в секунду после переключения. Отрицательное значение — остывание. */
		float HeatPerSecond = 0.0f;
	};

	void PreviewMode(EMode InMode, FModePreview& Out) const;
	void SetReactorIntegrity(float InIntegrity);
	bool TryToggleModulePower(FName ModuleId);
	/**
	 * Пул, если кликнуть модуль, без смены состояния.
	 * false у мостика и реактора: предпросмотра нет.
	 * Разница — то, что модуль сейчас вычитает из выхода, включая короткое.
	 * Уже снятый модуль показывает, насколько пул уменьшится, если включить.
	 */
	bool PreviewTogglePool(FName ModuleId, float& OutPool) const;
	/** false, если стыка нет. */
	bool SetDoorClosed(FName ModuleA, FName ModuleB, bool bClosed);
	/** false, если модуля нет. bBroken = false снимает метку и возвращает проводимость. */
	bool SetWiringBroken(FName ModuleId, bool bBroken);
	/** false, если доля отрицательная или сумма больше текущего пула. Прежние доли остаются. */
	bool TrySetCaptainShares(float Shields, float Weapons, float Engines);
	void Tick(float DeltaSeconds);

	EMode GetMode() const { return Mode; }
	ECondition GetCondition() const;
	float GetReactorOutput() const;
	float GetModeCeiling(EMode InMode) const;
	float GetBreakdownPercent() const;
	float GetBreakdownCoefficient() const;
	float GetReactorIntegrity() const { return Integrity; }
	float GetHeat() const { return Heat; }
	bool IsReactorOnFire() const { return bReactorOnFire; }
	/** Пожар поставил останов. Пуск закрыт, пока огонь не сбит и поломка не ниже 30%. */
	bool IsScrammed() const { return bScrammed; }

	float GetModuleConsumption(FName ModuleId) const;
	/** Не снят с плана. Соседей это не гасит и само по себе путь к реактору не даёт. */
	bool IsModulePowered(FName ModuleId) const;
	/** На плане и ток от реактора до него доходит. Обрыв модуля сюда входит, модули за обрывом — нет. */
	bool IsModuleSupplied(FName ModuleId) const;
	/** Ток от реактора доходит. Снятие с плана сюда не входит: клик путь не рвёт. */
	bool IsModuleReached(FName ModuleId) const;
	bool IsWiringBroken(FName ModuleId) const;
	/** Обрыв под током, модуль не снят с плана и ещё не загорелся. */
	bool IsSparking(FName ModuleId) const;
	bool IsModuleOnFire(FName ModuleId) const;
	float GetEquipmentIntegrity(FName ModuleId) const;
	/**
	 * false, если гореть нечему.
	 * Снимает пожар модуля и не трогает метку обрыва.
	 * На реакторе снимает и пожар машины. Целостность остаётся, где её оставил огонь.
	 */
	bool ApplyExtinguish(FName ModuleId, float DeltaSeconds);
	/**
	 * false, пока модуль или реактор горит, или чинить нечего.
	 * RateScale ниже единицы — стравленный отсек, ступени идут медленнее.
	 * Снимает метку обрыва и поднимает целостность техники, в том числе реактора.
	 * Пробоину не закрывает.
	 */
	bool ApplyServiceRepair(FName ModuleId, float DeltaSeconds, float RateScale = 1.0f);
	bool IsDoorClosed(FName ModuleA, FName ModuleB) const;

	float GetCombatPool() const;
	float GetCaptainShare(EChannel Channel) const;
	float GetChannelConsumption(EChannel Channel) const;
	float GetChannelDeficit(EChannel Channel) const;
	float GetUnallocatedPool() const;

	const TArray<FModule>& GetModules() const { return Modules; }

private:
	const FModule* FindModule(FName ModuleId) const;
	FModule* FindModuleMutable(FName ModuleId);
	static bool IsPlanLocked(EShipModuleType Type);
	static bool ChannelForType(EShipModuleType Type, EChannel& OutChannel);
	static float RawDraw(const FModule& Module);
	void BuildReached(TSet<FName>& OutReached) const;
	float OrdinaryDraw(const FModule& Module, const TSet<FName>& Reached) const;
	float ShortDraw(const FModule& Module, const TSet<FName>& Reached) const;
	/** Что модуль вычитает из выхода до боевого пула: у небоевого весь расход, у боевого и реактора только короткое. */
	float PoolDraw(const FModule& Module, const TSet<FName>& Reached) const;
	float NonCombatDraw() const;
	float OutputFor(EMode InMode, float InShutdownElapsed) const;
	void BuildReachedAt(float Output, TSet<FName>& OutReached) const;
	void CollectDemand(float Output, float& OutNonCombat, float& OutShields, float& OutWeapons, float& OutEngines) const;
	float UnallocatedAt(float Pool) const;
	float HeatRateFor(EMode InMode, float InShutdownElapsed, float Output) const;
	FLink* FindLink(FName ModuleA, FName ModuleB);
	const FLink* FindLink(FName ModuleA, FName ModuleB) const;
	void ResolveShares(float& Shields, float& Weapons, float& Engines) const;
	float HeatRatePerSecond() const;
	void TryIgnite();
	void Scram();
	void ReleaseScramIfRepaired();
	void Advance(float DeltaSeconds);
	void AdvanceModuleFaults(float DeltaSeconds);

	TArray<FModule> Modules;
	TArray<FLink> Links;
	/** Пока false, графа нет и ток есть у каждого модуля на плане. */
	bool bWiringEnabled = false;
	EMode Mode = EMode::Nominal;
	float Integrity = 100.0f;
	float Heat = 0.0f;
	float RequestedShields = 0.0f;
	float RequestedWeapons = 0.0f;
	float RequestedEngines = 0.0f;
	float ShutdownElapsed = 0.0f;
	float ReactorExtinguishProgress = 0.0f;
	bool bReactorOnFire = false;
	/** Пожар потушили, не выходя из перегрузки. Та же перегрузка его больше не зажигает. */
	bool bExtinguishedOverload = false;
	/** Останов от пожара. Выход ноль, режимы пуска не принимаются. */
	bool bScrammed = false;
	/** Починен, но сам не запускается: ждёт выбранный режим. */
	bool bHeldStopped = false;
};
