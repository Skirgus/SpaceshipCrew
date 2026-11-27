#include "EngineerTrainingScenario.h"

#include "ElectricityPanel.h"
#include "ReactorModePanel.h"
#include "ScenarioCondition.h"
#include "ScenarioDefinition.h"
#include "ScenarioFact.h"

namespace
{
	int32 GScenarioNode = 0;

	template<typename T>
	T* MakeNode(UObject* Outer)
	{
		return NewObject<T>(Outer, *FString::Printf(TEXT("ScenarioNode_%d"), ++GScenarioNode), RF_Transactional);
	}

	FScenarioLine Say(const EScenarioSpeaker Speaker, const TCHAR* Text)
	{
		FScenarioLine Line;
		Line.Speaker = Speaker;
		Line.Text = FText::FromString(Text);
		return Line;
	}
}

void UEngineerTrainingScenario::FillEngineerTraining(UScenarioDefinition* Scenario)
{
	if (!Scenario)
	{
		return;
	}

	TArray<UObject*> Subs;
	GetObjectsWithOuter(Scenario, Subs, EGetObjectsFlags::IncludeNestedObjects);
	for (UObject* Sub : Subs)
	{
		if (Sub && Sub->IsA<UScenarioNode>())
		{
			Sub->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors);
			Sub->MarkAsGarbage();
		}
	}
	Scenario->Steps.Reset();
	GScenarioNode = 0;

	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("Brief");
		Step.Lines.Add(Say(EScenarioSpeaker::Dispatcher,
			TEXT("Стоянка закрывается. Либо подписываете отход, либо платите ещё сутки.")));
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Верфь расписалась за целую машину. Ты читаешь энергию и чинишь, что они спрятали.")));
		Step.Done = MakeNode<UScenarioCondition_Confirm>(Scenario);
		Step.Create.Add(MakeNode<UScenarioFact_EngineerTools>(Scenario));
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("ReadPlan");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Займи пульт электричества. Штамп говорит, что неисправностей нет.")));
		UScenarioCondition_UsingEquipment* Done = MakeNode<UScenarioCondition_UsingEquipment>(Scenario);
		Done->EquipmentClass = AElectricityPanel::StaticClass();
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("ToggleCargo");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Сними груз и включи обратно. Коридор, мостик и шлюз от этого не гаснут.")));
		UScenarioCondition_PowerCycled* Done = MakeNode<UScenarioCondition_PowerCycled>(Scenario);
		Done->ModuleId = TEXT("TV_Cargo");
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("ToReactor");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Мостик и реактор с плана не снимаются. Выйди в коридор: дверь справа — реактор.")));
		UScenarioCondition_InsideModule* Done = MakeNode<UScenarioCondition_InsideModule>(Scenario);
		Done->ModuleId = TEXT("TV_Reactor");
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("ReactorPanel");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Займи пульт на машине. Здесь пять режимов, отсек с него не снять.")));
		UScenarioCondition_UsingEquipment* Done = MakeNode<UScenarioCondition_UsingEquipment>(Scenario);
		Done->EquipmentClass = AReactorModePanel::StaticClass();
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("IdleNominal");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Холостой на отход мал. Включи его и верни номинал.")));
		UScenarioCondition_ReactorMode* Done = MakeNode<UScenarioCondition_ReactorMode>(Scenario);
		Done->Target = EScenarioReactorMode::Nominal;
		Done->bRequirePrior = true;
		Done->Prior = EScenarioReactorMode::Idle;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("Boost");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Короткий форсаж и сразу номинал. Пока зона целая, пожар нам не нужен.")));
		UScenarioCondition_ReactorMode* Done = MakeNode<UScenarioCondition_ReactorMode>(Scenario);
		Done->Target = EScenarioReactorMode::Nominal;
		Done->bRequirePrior = true;
		Done->Prior = EScenarioReactorMode::Boost;
		Done->bRejectWhileReactorOnFire = true;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("Shutdown");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Останов. Четыре секунды щиты пустые. Не уходи, пока зона снова не светится.")));
		UScenarioFact_Breach* Breach = MakeNode<UScenarioFact_Breach>(Scenario);
		Breach->ModuleId = TEXT("TV_Cargo");
		Breach->Face = EScenarioFace::Left;
		Breach->Severity = 5;
		Breach->bWaitForReactorShutdown = true;
		Step.Create.Add(Breach);
		UScenarioCondition_ReactorMode* Done = MakeNode<UScenarioCondition_ReactorMode>(Scenario);
		Done->Target = EScenarioReactorMode::Nominal;
		Done->bRequirePrior = true;
		Done->Prior = EScenarioReactorMode::Shutdown;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("PickTools");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Три инструмента в шкафу инженерного. Забери их: горелка закрывает дыру, огнетушитель — огонь, сервисный — жгут и машину.")));
		Step.Done = MakeNode<UScenarioCondition_EngineerTools>(Scenario);
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("IsolateCargo");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Сначала закрой обе двери груза. Пока трюм открыт, дыра пьёт весь корабль. Горелку пока не трогай.")));
		UScenarioCondition_ModuleIsolated* Done = MakeNode<UScenarioCondition_ModuleIsolated>(Scenario);
		Done->ModuleId = TEXT("TV_Cargo");
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("SealBreach");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Теперь горелка, левая стена груза. Двери не открывай, пока пластина не сойдётся.")));
		UScenarioCondition_BreachSeverity* Done = MakeNode<UScenarioCondition_BreachSeverity>(Scenario);
		Done->ModuleId = TEXT("TV_Cargo");
		Done->MaxSeverity = 0;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("RestoreAir");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("На экране кислорода забери остаток груза в бак и закачай обратно. Потом открой дверь.")));
		UScenarioCondition_OxygenRestored* Done = MakeNode<UScenarioCondition_OxygenRestored>(Scenario);
		Done->ModuleId = TEXT("TV_Cargo");
		Done->DoorNeighborId = TEXT("TV_Hall");
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("Short");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("В грузе порвался жгут, шлюз за ним погас. Сними груз, пока искра не стала огнём.")));
		UScenarioFact_WiringFault* Fault = MakeNode<UScenarioFact_WiringFault>(Scenario);
		Fault->ModuleId = TEXT("TV_Cargo");
		Fault->Face = EScenarioFace::Left;
		Step.Create.Add(Fault);
		UScenarioCondition_Any* Done = MakeNode<UScenarioCondition_Any>(Scenario);
		UScenarioCondition_WiringQuieted* Quiet = MakeNode<UScenarioCondition_WiringQuieted>(Done);
		Quiet->ModuleId = TEXT("TV_Cargo");
		UScenarioCondition_ModuleOnFire* Fire = MakeNode<UScenarioCondition_ModuleOnFire>(Done);
		Fire->ModuleId = TEXT("TV_Cargo");
		Done->Of.Add(Quiet);
		Done->Of.Add(Fire);
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("ExtinguishHarness");
		Step.Lines.Add(Say(EScenarioSpeaker::Dispatcher,
			TEXT("Жгут негорючий. Сейчас загорится, и я сниму зажимы.")));
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("План не трогай. Как вспыхнет — туши. По огню не шьют.")));
		UScenarioFact_ModulePower* Power = MakeNode<UScenarioFact_ModulePower>(Scenario);
		Power->ModuleId = TEXT("TV_Cargo");
		Power->bPowered = true;
		Step.Create.Add(Power);
		UScenarioCondition_ModuleFireOut* Done = MakeNode<UScenarioCondition_ModuleFireOut>(Scenario);
		Done->ModuleId = TEXT("TV_Cargo");
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("RepairHarness");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Сервисным по жгуту. Другого пути к шлюзу нет.")));
		UScenarioCondition_WiringIntact* Done = MakeNode<UScenarioCondition_WiringIntact>(Scenario);
		Done->ModuleId = TEXT("TV_Cargo");
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("InspectReactor");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Ноль они нарисовали поверх трещины. Перегрузку не включай. Прочитай поломку на пульте машины.")));
		UScenarioFact_ReactorIntegrity* Crack = MakeNode<UScenarioFact_ReactorIntegrity>(Scenario);
		Crack->Integrity = 55.0f;
		Crack->HoldAtZeroSeconds = 2.0f;
		Step.Create.Add(Crack);
		UScenarioCondition_ReactorInspected* Done = MakeNode<UScenarioCondition_ReactorInspected>(Scenario);
		Done->EquipmentClass = AReactorModePanel::StaticClass();
		Done->MinBreakdown = 40.0f;
		Done->MaxBreakdown = 60.0f;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("ReactorFire");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Буксир просит больше. Дай перегрузку. Если кожух загорится, машина сама встанет. Туши.")));
		UScenarioCondition_ReactorFireOut* Done = MakeNode<UScenarioCondition_ReactorFireOut>(Scenario);
		Done->MinBreakdownAfter = 30.0f;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("RepairReactor");
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Сервисным по кожуху. Пока поломка выше тридцати, реактор не включить.")));
		UScenarioCondition_BreakdownAtMost* Done = MakeNode<UScenarioCondition_BreakdownAtMost>(Scenario);
		Done->MaxBreakdown = 30.0f;
		Step.Done = Done;
	}
	{
		FScenarioStep& Step = Scenario->Steps.AddDefaulted_GetRef();
		Step.Id = TEXT("End");
		Step.Lines.Add(Say(EScenarioSpeaker::Dispatcher,
			TEXT("Машину вижу. Зажимы сняты. Претензию по крану заберите у клерка.")));
		Step.Lines.Add(Say(EScenarioSpeaker::Captain,
			TEXT("Корабль наш. Номинал держишь ты. На трещине короткий форсаж или отказ.")));
		Step.Done = MakeNode<UScenarioCondition_Confirm>(Scenario);
		Step.bReturnToMenu = true;
	}
}
