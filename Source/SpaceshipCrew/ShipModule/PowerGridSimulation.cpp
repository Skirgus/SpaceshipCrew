#include "PowerGridSimulation.h"

namespace PowerGridPrivate
{
	constexpr float Epsilon = 0.01f;
	constexpr float SubstepSeconds = 0.25f;
	constexpr float HighLoadHeatPerUnitAboveNominal = 0.2f;

	static float ClampUnit(const float Value)
	{
		return FMath::Clamp(Value, 0.0f, 100.0f);
	}
}

void FPowerGridSimulation::Initialize(TArray<FModule> InModules)
{
	Modules = MoveTemp(InModules);
	Links.Reset();
	bWiringEnabled = false;
	Mode = EMode::Nominal;
	Integrity = 100.0f;
	Heat = 0.0f;
	RequestedShields = 0.0f;
	RequestedWeapons = 0.0f;
	RequestedEngines = 0.0f;
	ShutdownElapsed = 0.0f;
	ReactorExtinguishProgress = 0.0f;
	bReactorOnFire = false;
	bExtinguishedOverload = false;
	bScrammed = false;
	bHeldStopped = false;

	for (FModule& Module : Modules)
	{
		Module.BaseDraw = FMath::Max(0.0f, Module.BaseDraw);
		for (FEquipmentDraw& Equipment : Module.Equipment)
		{
			Equipment.Units = FMath::Max(0.0f, Equipment.Units);
		}
		if (IsPlanLocked(Module.Type))
		{
			Module.bPowered = true;
		}
		Module.bOnFire = false;
		Module.SparkSeconds = 0.0f;
		Module.ExtinguishProgress = 0.0f;
		Module.ServiceProgress = 0.0f;
		Module.EquipmentIntegrity = PowerGridPrivate::ClampUnit(Module.EquipmentIntegrity);
	}
}

void FPowerGridSimulation::SetLinks(TArray<FLink> InLinks)
{
	Links = MoveTemp(InLinks);
	bWiringEnabled = true;
}

void FPowerGridSimulation::SetMode(const EMode InMode)
{
	if (bScrammed && InMode != EMode::Shutdown)
	{
		return;
	}

	const bool bEnteredOverload = Mode != EMode::Overload && InMode == EMode::Overload;
	if (Mode != InMode)
	{
		Mode = InMode;
		ShutdownElapsed = 0.0f;
		if (InMode != EMode::Shutdown)
		{
			bHeldStopped = false;
		}
	}
	if (bEnteredOverload)
	{
		bExtinguishedOverload = false;
	}
	TryIgnite();
}

void FPowerGridSimulation::PreviewMode(const EMode InMode, FModePreview& Out) const
{
	const float Elapsed = (InMode == EMode::Shutdown && Mode == EMode::Shutdown) ? ShutdownElapsed : 0.0f;
	Out.Output = OutputFor(InMode, Elapsed);
	float NonCombat = 0.0f;
	float Shields = 0.0f;
	float Weapons = 0.0f;
	float Engines = 0.0f;
	CollectDemand(Out.Output, NonCombat, Shields, Weapons, Engines);
	Out.Pool = FMath::Max(0.0f, Out.Output - NonCombat);
	Out.PoolDelta = Out.Pool - GetCombatPool();
	Out.HeatPerSecond = HeatRateFor(InMode, Elapsed, Out.Output);
}

void FPowerGridSimulation::SetReactorIntegrity(const float InIntegrity)
{
	Integrity = PowerGridPrivate::ClampUnit(InIntegrity);
	TryIgnite();
	ReleaseScramIfRepaired();
}

bool FPowerGridSimulation::TryToggleModulePower(const FName ModuleId)
{
	FModule* Module = FindModuleMutable(ModuleId);
	if (!Module || IsPlanLocked(Module->Type))
	{
		return false;
	}

	Module->bPowered = !Module->bPowered;
	return true;
}

bool FPowerGridSimulation::PreviewTogglePool(const FName ModuleId, float& OutPool) const
{
	const FModule* Module = FindModule(ModuleId);
	if (!Module || IsPlanLocked(Module->Type))
	{
		return false;
	}

	TSet<FName> Reached;
	BuildReached(Reached);

	float Sum = 0.0f;
	for (const FModule& Each : Modules)
	{
		if (Each.Id == ModuleId)
		{
			FModule Flipped = Each;
			Flipped.bPowered = !Each.bPowered;
			Sum += PoolDraw(Flipped, Reached);
		}
		else
		{
			Sum += PoolDraw(Each, Reached);
		}
	}

	OutPool = FMath::Max(0.0f, GetReactorOutput() - Sum);
	return true;
}

bool FPowerGridSimulation::SetDoorClosed(const FName ModuleA, const FName ModuleB, const bool bClosed)
{
	FLink* Link = FindLink(ModuleA, ModuleB);
	if (!Link)
	{
		return false;
	}

	Link->bDoorClosed = bClosed;
	return true;
}

bool FPowerGridSimulation::SetWiringBroken(const FName ModuleId, const bool bBroken)
{
	FModule* Module = FindModuleMutable(ModuleId);
	if (!Module)
	{
		return false;
	}

	if (Module->bWiringBroken == bBroken)
	{
		return true;
	}

	Module->bWiringBroken = bBroken;
	Module->bOnFire = false;
	Module->SparkSeconds = 0.0f;
	Module->ExtinguishProgress = 0.0f;
	Module->ServiceProgress = 0.0f;
	return true;
}

bool FPowerGridSimulation::TrySetCaptainShares(const float Shields, const float Weapons, const float Engines)
{
	if (Shields < 0.0f || Weapons < 0.0f || Engines < 0.0f)
	{
		return false;
	}

	const float Sum = Shields + Weapons + Engines;
	if (Sum > GetCombatPool() + PowerGridPrivate::Epsilon)
	{
		return false;
	}

	RequestedShields = Shields;
	RequestedWeapons = Weapons;
	RequestedEngines = Engines;
	return true;
}

void FPowerGridSimulation::Tick(const float DeltaSeconds)
{
	float Remaining = FMath::Max(0.0f, DeltaSeconds);
	while (Remaining > 0.0f)
	{
		const float Step = FMath::Min(PowerGridPrivate::SubstepSeconds, Remaining);
		Advance(Step);
		Remaining -= Step;
	}
}

FPowerGridSimulation::ECondition FPowerGridSimulation::GetCondition() const
{
	const float Breakdown = GetBreakdownPercent();
	if (Breakdown >= 100.0f)
	{
		return ECondition::Offline;
	}
	if (Breakdown >= CriticalBreakdownPercent)
	{
		return ECondition::Critical;
	}
	if (Breakdown >= FullOutputBreakdownPercent)
	{
		return ECondition::Weakened;
	}
	return ECondition::Normal;
}

float FPowerGridSimulation::GetReactorOutput() const
{
	return OutputFor(Mode, ShutdownElapsed);
}

float FPowerGridSimulation::OutputFor(const EMode InMode, const float InShutdownElapsed) const
{
	float Ceiling = 0.0f;
	if (InMode == EMode::Shutdown)
	{
		if (InShutdownElapsed >= ShutdownZeroSeconds && ShutdownRecoverSeconds > 0.0f)
		{
			const float Alpha = FMath::Clamp(
				(InShutdownElapsed - ShutdownZeroSeconds) / ShutdownRecoverSeconds,
				0.0f,
				1.0f);
			Ceiling = IdleOutput * Alpha;
		}
	}
	else
	{
		Ceiling = GetModeCeiling(InMode);
	}

	float Output = Ceiling * GetBreakdownCoefficient();
	if (bReactorOnFire)
	{
		Output *= FireOutputMultiplier;
	}
	return Output;
}

float FPowerGridSimulation::GetModeCeiling(const EMode InMode) const
{
	switch (InMode)
	{
	case EMode::Idle:
		return IdleOutput;
	case EMode::Nominal:
		return NominalOutput;
	case EMode::Boost:
		return BoostOutput;
	case EMode::Overload:
		return OverloadOutput;
	case EMode::Shutdown:
	default:
		return 0.0f;
	}
}

float FPowerGridSimulation::GetBreakdownPercent() const
{
	return PowerGridPrivate::ClampUnit(100.0f - Integrity);
}

float FPowerGridSimulation::GetBreakdownCoefficient() const
{
	const float Breakdown = GetBreakdownPercent();
	if (Breakdown <= FullOutputBreakdownPercent)
	{
		return 1.0f;
	}
	return (100.0f - Breakdown) / (100.0f - FullOutputBreakdownPercent);
}

float FPowerGridSimulation::GetModuleConsumption(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	if (!Module)
	{
		return 0.0f;
	}

	TSet<FName> Reached;
	BuildReached(Reached);
	return OrdinaryDraw(*Module, Reached) + ShortDraw(*Module, Reached);
}

bool FPowerGridSimulation::IsModulePowered(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	return Module && Module->bPowered;
}

bool FPowerGridSimulation::IsModuleSupplied(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	if (!Module || !Module->bPowered)
	{
		return false;
	}

	TSet<FName> Reached;
	BuildReached(Reached);
	return Reached.Contains(ModuleId);
}

bool FPowerGridSimulation::IsModuleReached(const FName ModuleId) const
{
	if (!FindModule(ModuleId))
	{
		return false;
	}

	TSet<FName> Reached;
	BuildReached(Reached);
	return Reached.Contains(ModuleId);
}

bool FPowerGridSimulation::IsWiringBroken(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	return Module && Module->bWiringBroken;
}

bool FPowerGridSimulation::IsSparking(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	if (!Module || Module->bOnFire)
	{
		return false;
	}

	TSet<FName> Reached;
	BuildReached(Reached);
	return ShortDraw(*Module, Reached) > 0.0f;
}

bool FPowerGridSimulation::IsModuleOnFire(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	return Module && Module->bOnFire;
}

float FPowerGridSimulation::GetEquipmentIntegrity(const FName ModuleId) const
{
	const FModule* Module = FindModule(ModuleId);
	return Module ? Module->EquipmentIntegrity : 0.0f;
}

bool FPowerGridSimulation::ApplyExtinguish(const FName ModuleId, const float DeltaSeconds)
{
	FModule* Module = FindModuleMutable(ModuleId);
	if (!Module || DeltaSeconds <= 0.0f)
	{
		return false;
	}

	bool bDid = false;
	if (Module->Type == EShipModuleType::Reactor && bReactorOnFire)
	{
		ReactorExtinguishProgress += DeltaSeconds;
		bDid = true;
		if (ReactorExtinguishProgress >= ExtinguishSeconds)
		{
			bReactorOnFire = false;
			ReactorExtinguishProgress = 0.0f;
			// Иначе следующий тик той же перегрузки зажигает кожух снова, и сервис не берёт целостность.
			bExtinguishedOverload = true;
			ReleaseScramIfRepaired();
		}
	}

	if (!Module->bOnFire)
	{
		return bDid;
	}

	Module->ExtinguishProgress += DeltaSeconds;
	if (Module->ExtinguishProgress >= ExtinguishSeconds)
	{
		Module->bOnFire = false;
		Module->ExtinguishProgress = 0.0f;
		Module->SparkSeconds = 0.0f;
	}
	return true;
}

bool FPowerGridSimulation::ApplyServiceRepair(const FName ModuleId, const float DeltaSeconds, const float RateScale)
{
	FModule* Module = FindModuleMutable(ModuleId);
	if (!Module || Module->bOnFire || DeltaSeconds <= 0.0f)
	{
		return false;
	}
	if (Module->Type == EShipModuleType::Reactor && bReactorOnFire)
	{
		return false;
	}

	const float Scale = FMath::Clamp(RateScale, 0.0f, 1.0f);
	if (Scale <= 0.0f)
	{
		return false;
	}

	const float Step = DeltaSeconds * Scale;
	bool bDid = false;
	if (Module->EquipmentIntegrity < 100.0f - PowerGridPrivate::Epsilon)
	{
		Module->EquipmentIntegrity = FMath::Min(100.0f, Module->EquipmentIntegrity + EquipmentRepairPerSecond * Step);
		if (Module->EquipmentIntegrity >= 100.0f - PowerGridPrivate::Epsilon)
		{
			Module->EquipmentIntegrity = 100.0f;
		}
		bDid = true;
	}

	if (Module->Type == EShipModuleType::Reactor && Integrity < 100.0f - PowerGridPrivate::Epsilon)
	{
		SetReactorIntegrity(FMath::Min(100.0f, Integrity + EquipmentRepairPerSecond * Step));
		bDid = true;
	}

	if (Module->bWiringBroken)
	{
		Module->ServiceProgress += Step;
		bDid = true;
		if (Module->ServiceProgress >= ServiceRepairSeconds)
		{
			SetWiringBroken(ModuleId, false);
		}
	}

	return bDid;
}

bool FPowerGridSimulation::IsDoorClosed(const FName ModuleA, const FName ModuleB) const
{
	const FLink* Link = FindLink(ModuleA, ModuleB);
	return Link && Link->bDoorClosed;
}

float FPowerGridSimulation::GetCombatPool() const
{
	return FMath::Max(0.0f, GetReactorOutput() - NonCombatDraw());
}

float FPowerGridSimulation::GetCaptainShare(const EChannel Channel) const
{
	float Shields = 0.0f;
	float Weapons = 0.0f;
	float Engines = 0.0f;
	ResolveShares(Shields, Weapons, Engines);
	switch (Channel)
	{
	case EChannel::Shields:
		return Shields;
	case EChannel::Weapons:
		return Weapons;
	case EChannel::Engines:
	default:
		return Engines;
	}
}

float FPowerGridSimulation::GetChannelConsumption(const EChannel Channel) const
{
	float NonCombat = 0.0f;
	float Shields = 0.0f;
	float Weapons = 0.0f;
	float Engines = 0.0f;
	CollectDemand(GetReactorOutput(), NonCombat, Shields, Weapons, Engines);
	switch (Channel)
	{
	case EChannel::Shields:
		return Shields;
	case EChannel::Weapons:
		return Weapons;
	case EChannel::Engines:
	default:
		return Engines;
	}
}

float FPowerGridSimulation::GetChannelDeficit(const EChannel Channel) const
{
	return FMath::Max(0.0f, GetChannelConsumption(Channel) - GetCaptainShare(Channel));
}

float FPowerGridSimulation::GetUnallocatedPool() const
{
	return UnallocatedAt(GetCombatPool());
}

const FPowerGridSimulation::FModule* FPowerGridSimulation::FindModule(const FName ModuleId) const
{
	return Modules.FindByPredicate([ModuleId](const FModule& Module)
	{
		return Module.Id == ModuleId;
	});
}

FPowerGridSimulation::FModule* FPowerGridSimulation::FindModuleMutable(const FName ModuleId)
{
	return Modules.FindByPredicate([ModuleId](const FModule& Module)
	{
		return Module.Id == ModuleId;
	});
}

bool FPowerGridSimulation::IsPlanLocked(const EShipModuleType Type)
{
	return Type == EShipModuleType::Bridge || Type == EShipModuleType::Reactor;
}

bool FPowerGridSimulation::ChannelForType(const EShipModuleType Type, EChannel& OutChannel)
{
	switch (Type)
	{
	case EShipModuleType::ShieldGenerator:
		OutChannel = EChannel::Shields;
		return true;
	case EShipModuleType::Turret:
		OutChannel = EChannel::Weapons;
		return true;
	case EShipModuleType::Engine:
		OutChannel = EChannel::Engines;
		return true;
	default:
		return false;
	}
}

float FPowerGridSimulation::RawDraw(const FModule& Module)
{
	float Sum = Module.BaseDraw;
	for (const FEquipmentDraw& Equipment : Module.Equipment)
	{
		Sum += Equipment.Units;
	}
	return Sum;
}

void FPowerGridSimulation::BuildReached(TSet<FName>& OutReached) const
{
	BuildReachedAt(GetReactorOutput(), OutReached);
}

void FPowerGridSimulation::BuildReachedAt(const float Output, TSet<FName>& OutReached) const
{
	OutReached.Reset();
	if (!bWiringEnabled)
	{
		for (const FModule& Module : Modules)
		{
			OutReached.Add(Module.Id);
		}
		return;
	}

	if (Output <= PowerGridPrivate::Epsilon)
	{
		return;
	}

	TArray<FName> Queue;
	for (const FModule& Module : Modules)
	{
		if (Module.Type == EShipModuleType::Reactor)
		{
			Queue.Add(Module.Id);
		}
	}

	TSet<FName> Expanded;
	for (int32 Index = 0; Index < Queue.Num(); ++Index)
	{
		const FName Id = Queue[Index];
		if (Expanded.Contains(Id))
		{
			continue;
		}

		const FModule* Module = FindModule(Id);
		if (!Module)
		{
			continue;
		}

		Expanded.Add(Id);
		OutReached.Add(Id);
		if (Module->bWiringBroken)
		{
			continue;
		}

		// Закрытая дверь ток не режет: герметизация отсека и питание разведены.
		for (const FLink& Link : Links)
		{
			FName Other = NAME_None;
			if (Link.ModuleA == Id)
			{
				Other = Link.ModuleB;
			}
			else if (Link.ModuleB == Id)
			{
				Other = Link.ModuleA;
			}

			if (!Other.IsNone() && FindModule(Other))
			{
				Queue.Add(Other);
			}
		}
	}
}

float FPowerGridSimulation::OrdinaryDraw(const FModule& Module, const TSet<FName>& Reached) const
{
	if (!Module.bPowered || !Reached.Contains(Module.Id))
	{
		return 0.0f;
	}
	return RawDraw(Module);
}

float FPowerGridSimulation::ShortDraw(const FModule& Module, const TSet<FName>& Reached) const
{
	if (!bWiringEnabled || !Module.bWiringBroken || !Module.bPowered || !Reached.Contains(Module.Id))
	{
		return 0.0f;
	}
	return ShortCircuitDraw;
}

float FPowerGridSimulation::PoolDraw(const FModule& Module, const TSet<FName>& Reached) const
{
	const float Short = ShortDraw(Module, Reached);
	EChannel Ignored = EChannel::Shields;
	if (Module.Type == EShipModuleType::Reactor || ChannelForType(Module.Type, Ignored))
	{
		return Short;
	}
	return OrdinaryDraw(Module, Reached) + Short;
}

float FPowerGridSimulation::NonCombatDraw() const
{
	float NonCombat = 0.0f;
	float Shields = 0.0f;
	float Weapons = 0.0f;
	float Engines = 0.0f;
	CollectDemand(GetReactorOutput(), NonCombat, Shields, Weapons, Engines);
	return NonCombat;
}

void FPowerGridSimulation::CollectDemand(
	const float Output,
	float& OutNonCombat,
	float& OutShields,
	float& OutWeapons,
	float& OutEngines) const
{
	TSet<FName> Reached;
	BuildReachedAt(Output, Reached);

	OutNonCombat = 0.0f;
	OutShields = 0.0f;
	OutWeapons = 0.0f;
	OutEngines = 0.0f;
	for (const FModule& Module : Modules)
	{
		OutNonCombat += PoolDraw(Module, Reached);
		EChannel Channel = EChannel::Shields;
		if (!ChannelForType(Module.Type, Channel))
		{
			continue;
		}
		const float Draw = OrdinaryDraw(Module, Reached);
		switch (Channel)
		{
		case EChannel::Shields:
			OutShields += Draw;
			break;
		case EChannel::Weapons:
			OutWeapons += Draw;
			break;
		case EChannel::Engines:
		default:
			OutEngines += Draw;
			break;
		}
	}
}

float FPowerGridSimulation::UnallocatedAt(const float Pool) const
{
	const float Requested = FMath::Max(0.0f, RequestedShields)
		+ FMath::Max(0.0f, RequestedWeapons)
		+ FMath::Max(0.0f, RequestedEngines);
	if (Requested > Pool && Requested > PowerGridPrivate::Epsilon)
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, Pool - Requested);
}

FPowerGridSimulation::FLink* FPowerGridSimulation::FindLink(const FName ModuleA, const FName ModuleB)
{
	return const_cast<FLink*>(static_cast<const FPowerGridSimulation*>(this)->FindLink(ModuleA, ModuleB));
}

const FPowerGridSimulation::FLink* FPowerGridSimulation::FindLink(const FName ModuleA, const FName ModuleB) const
{
	return Links.FindByPredicate([ModuleA, ModuleB](const FLink& Link)
	{
		return (Link.ModuleA == ModuleA && Link.ModuleB == ModuleB)
			|| (Link.ModuleA == ModuleB && Link.ModuleB == ModuleA);
	});
}

void FPowerGridSimulation::ResolveShares(float& Shields, float& Weapons, float& Engines) const
{
	Shields = FMath::Max(0.0f, RequestedShields);
	Weapons = FMath::Max(0.0f, RequestedWeapons);
	Engines = FMath::Max(0.0f, RequestedEngines);
	const float Sum = Shields + Weapons + Engines;
	const float Pool = GetCombatPool();
	if (Sum > Pool && Sum > PowerGridPrivate::Epsilon)
	{
		const float Scale = Pool / Sum;
		Shields *= Scale;
		Weapons *= Scale;
		Engines *= Scale;
	}
}

float FPowerGridSimulation::HeatRatePerSecond() const
{
	return HeatRateFor(Mode, ShutdownElapsed, GetReactorOutput());
}

float FPowerGridSimulation::HeatRateFor(const EMode InMode, const float InShutdownElapsed, const float Output) const
{
	float ModeRate = 0.0f;
	switch (InMode)
	{
	case EMode::Idle:
		ModeRate = -IdleCoolPerSecond;
		break;
	case EMode::Nominal:
		ModeRate = 0.0f;
		break;
	case EMode::Boost:
		ModeRate = BoostHeatPerSecond;
		break;
	case EMode::Overload:
		ModeRate = OverloadHeatPerSecond;
		break;
	case EMode::Shutdown:
		ModeRate = InShutdownElapsed < ShutdownZeroSeconds ? -ShutdownCoolPerSecond : -IdleCoolPerSecond;
		break;
	default:
		break;
	}

	float NonCombat = 0.0f;
	float Shields = 0.0f;
	float Weapons = 0.0f;
	float Engines = 0.0f;
	CollectDemand(Output, NonCombat, Shields, Weapons, Engines);
	const float Demand = NonCombat + Shields + Weapons + Engines;
	const float Excess = Demand - NominalOutput;
	const float HighLoad = Excess > 0.0f ? Excess * PowerGridPrivate::HighLoadHeatPerUnitAboveNominal : 0.0f;
	const float Pool = FMath::Max(0.0f, Output - NonCombat);
	const float Cooling = UnallocatedAt(Pool) * UnallocatedCoolPerUnitPerSecond;
	return ModeRate + HighLoad - Cooling;
}

void FPowerGridSimulation::TryIgnite()
{
	if (bReactorOnFire || Mode != EMode::Overload || bExtinguishedOverload)
	{
		return;
	}

	// Вход в перегрузку при поломке от 30% или тепле от порога зажигает сразу.
	// Уже потушенная перегрузка не зажигается снова, пока режим не включат заново.
	if (GetBreakdownPercent() >= FullOutputBreakdownPercent || Heat >= FireHeatThreshold)
	{
		bReactorOnFire = true;
		ReactorExtinguishProgress = 0.0f;
		Scram();
	}
}

void FPowerGridSimulation::Scram()
{
	bScrammed = true;
	bHeldStopped = false;
	Mode = EMode::Shutdown;
	ShutdownElapsed = 0.0f;
}

void FPowerGridSimulation::ReleaseScramIfRepaired()
{
	if (!bScrammed || bReactorOnFire || GetBreakdownPercent() >= FullOutputBreakdownPercent)
	{
		return;
	}

	bScrammed = false;
	bHeldStopped = true;
	Mode = EMode::Shutdown;
	ShutdownElapsed = 0.0f;
}

void FPowerGridSimulation::Advance(const float DeltaSeconds)
{
	if (bScrammed || bHeldStopped)
	{
		Mode = EMode::Shutdown;
		ShutdownElapsed = 0.0f;
	}
	else if (Mode == EMode::Shutdown)
	{
		ShutdownElapsed += DeltaSeconds;
		if (ShutdownElapsed >= ShutdownZeroSeconds + ShutdownRecoverSeconds)
		{
			Mode = EMode::Idle;
			ShutdownElapsed = 0.0f;
		}
	}

	Heat = PowerGridPrivate::ClampUnit(Heat + HeatRatePerSecond() * DeltaSeconds);
	if (Heat > WorkHeatThreshold)
	{
		Integrity = FMath::Max(0.0f, Integrity - HeatIntegrityLossPerSecond * DeltaSeconds);
	}
	if (bReactorOnFire)
	{
		Integrity = FMath::Max(0.0f, Integrity - FireIntegrityLossPerSecond * DeltaSeconds);
	}
	TryIgnite();
	AdvanceModuleFaults(DeltaSeconds);
}

void FPowerGridSimulation::AdvanceModuleFaults(const float DeltaSeconds)
{
	if (DeltaSeconds <= 0.0f)
	{
		return;
	}

	TSet<FName> Reached;
	BuildReached(Reached);
	for (FModule& Module : Modules)
	{
		const bool bLiveShort = ShortDraw(Module, Reached) > 0.0f;
		if (bLiveShort && !Module.bOnFire)
		{
			Module.SparkSeconds += DeltaSeconds;
			if (Module.SparkSeconds >= SparkIgniteSeconds)
			{
				Module.bOnFire = true;
				Module.SparkSeconds = 0.0f;
			}
		}
		else if (!Module.bOnFire)
		{
			Module.SparkSeconds = 0.0f;
		}

		if (Module.bOnFire)
		{
			Module.EquipmentIntegrity = FMath::Max(
				0.0f,
				Module.EquipmentIntegrity - ModuleFireIntegrityLossPerSecond * DeltaSeconds);
		}
	}
}
