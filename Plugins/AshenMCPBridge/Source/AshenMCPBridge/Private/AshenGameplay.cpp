#include "AshenBridgeLibrary.h"
#include "GameplayTagsManager.h"
#include "GameplayTagsEditorModule.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "EnvironmentQuery/EnvQuery.h"
#include "EnvironmentQuery/EnvQueryOption.h"
#include "EnvironmentQuery/Generators/EnvQueryGenerator_SimpleGrid.h"
#include "EnvironmentQuery/Tests/EnvQueryTest_Distance.h"
#include "StateTree.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "Serialization/JsonSerializer.h"

namespace
{
FString GameplayReport(const TSharedRef<FJsonObject>& Object)
{
    FString Text;
    FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Text));
    return Text;
}
}

FString UAshenBridgeLibrary::ManageTags(FString TagName, bool RegisterTag)
{
    auto& Manager = UGameplayTagsManager::Get();
    FGameplayTagContainer Tags;
    Manager.RequestAllGameplayTags(Tags, true);
    bool bAdded = false;
    if (RegisterTag && !Tags.HasTagExact(Manager.RequestGameplayTag(FName(*TagName), false)))
    {
        if (!Manager.IsValidGameplayTagString(TagName)) return {};
        bAdded = IGameplayTagsEditorModule::Get().AddNewGameplayTagToINI(TagName, TEXT("AshenMCP"));
        if (!bAdded) return {};
        Tags.Reset();
        Manager.RequestAllGameplayTags(Tags, true);
    }
    auto Result = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Matches;
    for (const FGameplayTag& Tag : Tags)
    {
        const FString Name = Tag.ToString();
        if (TagName.IsEmpty() || Name.Equals(TagName, ESearchCase::IgnoreCase) || Name.StartsWith(TagName + TEXT(".")))
        {
            Matches.Add(MakeShared<FJsonValueString>(Name));
        }
    }
    Result->SetBoolField(TEXT("added"), bAdded);
    Result->SetArrayField(TEXT("matches"), Matches);
    return GameplayReport(Result);
}

FString UAshenBridgeLibrary::ConfigureEffect(UObject* Asset, FString TagName, float Seconds, UClass* AttributeClass, FName Attribute, float Amount)
{
    UGameplayEffect* Effect = Cast<UGameplayEffect>(Asset);
    if (!Asset && AttributeClass && AttributeClass->IsChildOf(UAttributeSet::StaticClass()))
    {
        auto Fields = MakeShared<FJsonObject>();
        for (TFieldIterator<FStructProperty> It(AttributeClass); It; ++It)
        {
            if (It->Struct->IsChildOf(FGameplayAttributeData::StaticStruct()))
                Fields->SetBoolField(It->GetName(), It->HasAnyPropertyFlags(CPF_Net));
        }
        return GameplayReport(Fields);
    }
    if (!Effect || !Effect->HasAnyFlags(RF_ClassDefaultObject) || !Effect->GetPathName().StartsWith(TEXT("/Game/"))) return {};
    if (Seconds > 0)
    {
        FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*TagName), false);
        if (!Tag.IsValid() || !Effect->Modifiers.IsEmpty()) return {};
        Effect->Modify();
        Effect->DurationPolicy = EGameplayEffectDurationType::HasDuration;
        Effect->DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Seconds));
        auto& Target = Effect->FindOrAddComponent<UTargetTagsGameplayEffectComponent>();
        Target.Modify();
        auto Changes = Target.GetConfiguredTargetTagChanges();
        Changes.AddTag(Tag);
        Target.SetAndApplyTargetTagChanges(Changes);
        Effect->PostEditChange();
    }
    else if (AttributeClass && AttributeClass->IsChildOf(UAttributeSet::StaticClass()))
    {
        FStructProperty* Field = FindFProperty<FStructProperty>(AttributeClass, Attribute);
        if (!Field || !Field->Struct->IsChildOf(FGameplayAttributeData::StaticStruct()) ||
            !Effect->Modifiers.IsEmpty() || Effect->DurationPolicy != EGameplayEffectDurationType::Instant) return {};
        Effect->Modify();
        FGameplayModifierInfo& Mod = Effect->Modifiers.AddDefaulted_GetRef();
        Mod.Attribute = FGameplayAttribute(Field);
        Mod.ModifierOp = EGameplayModOp::Additive;
        Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Amount));
        Effect->PostEditChange();
    }
    auto Report = MakeShared<FJsonObject>();
    float Duration = 0;
    Effect->DurationMagnitude.GetStaticMagnitudeIfPossible(1.f, Duration);
    Report->SetNumberField(TEXT("duration"), Duration);
    Report->SetStringField(TEXT("granted"), Effect->GetGrantedTags().ToStringSimple());
    Report->SetNumberField(TEXT("modifiers"), Effect->Modifiers.Num());
    if (Effect->Modifiers.Num() == 1)
    {
        const auto& Mod = Effect->Modifiers[0];
        Report->SetStringField(TEXT("attribute"), Mod.Attribute.GetName());
        float Magnitude = 0;
        if (Mod.ModifierMagnitude.GetStaticMagnitudeIfPossible(1.f, Magnitude))
            Report->SetNumberField(TEXT("magnitude"), Magnitude);
    }
    return GameplayReport(Report);
}

FString UAshenBridgeLibrary::QueryGrid(UObject* Asset, float Radius, float Spacing, bool DistanceTest)
{
    auto* Query = Cast<UEnvQuery>(Asset);
    if (!Query) return {};
    if (Radius > 0)
    {
        if (Query->EdGraph || !Query->GetOptions().IsEmpty() || Spacing <= 0 || Radius / Spacing > 50) return {};
        Query->Modify();
        auto* Option = NewObject<UEnvQueryOption>(Query, NAME_None, RF_Transactional);
        auto* Grid = NewObject<UEnvQueryGenerator_SimpleGrid>(Query, NAME_None, RF_Transactional);
        Grid->GridSize.DefaultValue = Radius;
        Grid->SpaceBetween.DefaultValue = Spacing;
        Option->Generator = Grid;
        if (DistanceTest) Option->Tests.Add(NewObject<UEnvQueryTest_Distance>(Query, NAME_None, RF_Transactional));
        Query->GetOptionsMutable().Add(Option);
        Query->PostEditChange();
    }
    auto Result = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Rows;
    for (const auto* Option : Query->GetOptions())
    {
        if (!Option) continue;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("generator"), Option->Generator ? Option->Generator->GetClass()->GetName() : TEXT("None"));
        if (auto* Grid = Cast<UEnvQueryGenerator_SimpleGrid>(Option->Generator))
        {
            Row->SetNumberField(TEXT("radius"), Grid->GridSize.DefaultValue);
            Row->SetNumberField(TEXT("spacing"), Grid->SpaceBetween.DefaultValue);
        }
        TArray<TSharedPtr<FJsonValue>> Tests;
        for (const auto& Test : Option->Tests) if (Test) Tests.Add(MakeShared<FJsonValueString>(Test->GetClass()->GetName()));
        Row->SetArrayField(TEXT("tests"), Tests);
        Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    Result->SetArrayField(TEXT("options"), Rows);
    return GameplayReport(Result);
}

FString UAshenBridgeLibrary::EditStateTree(UObject* Asset, FName Operation, FString SourceId, FString Destination)
{
    auto* Tree = Cast<UStateTree>(Asset);
    auto* Data = Tree ? Cast<UStateTreeEditorData>(Tree->EditorData) : nullptr;
    if (!Data) return {};
    TArray<UStateTreeState*> States;
    for (auto& Root : Data->SubTrees) if (Root) States.Add(Root);
    for (int32 Index = 0; Index < States.Num(); ++Index)
    {
        for (auto& Child : States[Index]->Children) if (Child) States.AddUnique(Child);
    }
    auto Find = [&States](const FString& Id) -> UStateTreeState*
    {
        for (auto* State : States) if (State->ID.ToString() == Id) return State;
        return nullptr;
    };
    if (Operation == TEXT("child") || Operation == TEXT("transition"))
    {
        auto* Parent = Find(SourceId);
        auto* Target = Find(Destination);
        if (!Parent) return {};
        if (Operation == TEXT("child"))
        {
            for (auto& Child : Parent->Children) if (Child && Child->Name == FName(*Destination)) return {};
        }
        else if (!Target || Target == Parent || !Parent->Transitions.IsEmpty()) return {};
        Tree->Modify();
        Data->Modify();
        Parent->Modify();
        if (Operation == TEXT("child")) States.Add(&Parent->AddChildState(FName(*Destination)));
        else Parent->AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, Target);
        Tree->MarkAsModified(true);
    }
    if (Operation == TEXT("compile")) Tree->CompileIfChanged();
    auto Report = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Rows;
    for (auto* State : States)
    {
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("id"), State->ID.ToString());
        Row->SetStringField(TEXT("name"), State->Name.ToString());
        Row->SetNumberField(TEXT("tasks"), State->Tasks.Num());
        Row->SetNumberField(TEXT("transitions"), State->Transitions.Num());
        TArray<TSharedPtr<FJsonValue>> Children;
        for (auto& Child : State->Children) if (Child) Children.Add(MakeShared<FJsonValueString>(Child->ID.ToString()));
        Row->SetArrayField(TEXT("children"), Children);
        Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    Report->SetArrayField(TEXT("states"), Rows);
    Report->SetBoolField(TEXT("ready"), Tree->IsReadyToRun());
    Report->SetBoolField(TEXT("dirty"), Tree->IsEditorDataDirty());
    return GameplayReport(Report);
}
