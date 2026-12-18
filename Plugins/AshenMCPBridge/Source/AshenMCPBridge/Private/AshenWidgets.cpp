#include "AshenBridgeLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Components/PanelWidget.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Serialization/JsonSerializer.h"
#include "WidgetBlueprint.h"

namespace
{
UWidgetBlueprint* WidgetAsset(UObject* Asset)
{
    if (!IsInGameThread() || !IsValid(Asset)) { return nullptr; }
    auto* BP = Cast<UWidgetBlueprint>(Asset);
    return BP && BP->WidgetTree && !BP->bBeingCompiled ? BP : nullptr;
}

bool Bindable(const FMulticastDelegateProperty* Delegate)
{
    return Delegate && Delegate->SignatureFunction && Delegate->HasAnyPropertyFlags(CPF_BlueprintAssignable) &&
        !Delegate->HasAnyPropertyFlags(CPF_Deprecated);
}
}

UObject* UAshenBridgeLibrary::AddWidgetControl(UObject* Asset, UClass* ControlClass, FName Label, FName ParentName)
{
    UWidgetBlueprint* BP = WidgetAsset(Asset);
    if (!BP || Label.IsNone() || !ControlClass || !ControlClass->IsChildOf<UWidget>() ||
        ControlClass->IsChildOf<UUserWidget>() || ControlClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
        BP->WidgetVariableNameToGuidMap.Contains(Label) || FindObject<UObject>(BP->WidgetTree, *Label.ToString()) ||
        (BP->SkeletonGeneratedClass && FindFProperty<FProperty>(BP->SkeletonGeneratedClass, Label)))
    {
        return nullptr;
    }
    UWidgetTree* Tree = BP->WidgetTree;
    UPanelWidget* Parent = nullptr;
    if (ParentName.IsNone())
    {
        if (Tree->RootWidget) { return nullptr; }
    }
    else
    {
        Parent = Tree->FindWidget<UPanelWidget>(ParentName);
        if (!Parent || Parent->GetOuter() != Tree || !Parent->CanAddMoreChildren()) { return nullptr; }
        Parent->Modify();
    }
    BP->Modify();
    Tree->Modify();
    UWidget* Widget = Tree->ConstructWidget<UWidget>(ControlClass, Label);
    if (!Widget) { return nullptr; }
    if (!Parent) { Tree->RootWidget = Widget; }
    else if (!Parent->AddChild(Widget))
    {
        Widget->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors);
        return nullptr;
    }
    // The compiler tracks designer widgets by GUID, even when Is Variable is off.
    BP->OnVariableAdded(Label);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    return Widget;
}

bool UAshenBridgeLibrary::ExposeWidget(UObject* Asset, FName Label)
{
    UWidgetBlueprint* BP = WidgetAsset(Asset);
    UWidget* Widget = BP ? BP->WidgetTree->FindWidget(Label) : nullptr;
    if (!Widget || Widget->GetOuter() != BP->WidgetTree) { return false; }
    if (!Widget->bIsVariable || !BP->WidgetVariableNameToGuidMap.Contains(Label))
    {
        BP->Modify();
        Widget->Modify();
        Widget->bIsVariable = true;
        if (!BP->WidgetVariableNameToGuidMap.Contains(Label)) { BP->OnVariableAdded(Label); }
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    }
    return true;
}

FString UAshenBridgeLibrary::WidgetEvents(UObject* Asset, FName Label)
{
    UWidgetBlueprint* BP = WidgetAsset(Asset);
    UWidget* Widget = BP ? BP->WidgetTree->FindWidget(Label) : nullptr;
    if (!Widget || Widget->GetOuter() != BP->WidgetTree) { return {}; }
    auto Result = MakeShared<FJsonObject>();
    Result->SetBoolField(TEXT("variable"), Widget->bIsVariable);
    Result->SetBoolField(TEXT("registered"), BP->WidgetVariableNameToGuidMap.Contains(Label));
    auto Events = MakeShared<FJsonObject>();
    for (TFieldIterator<FMulticastDelegateProperty> It(Widget->GetClass()); It; ++It)
    {
        if (!Bindable(*It)) { continue; }
        const auto* Node = FKismetEditorUtilities::FindBoundEventForComponent(BP, It->GetFName(), Label);
        if (Node)
        {
            auto Binding = MakeShared<FJsonObject>();
            Binding->SetStringField(TEXT("graph"), Node->GetGraph()->GetPathName());
            Binding->SetStringField(TEXT("node"), Node->GetName());
            Events->SetObjectField(It->GetName(), Binding);
        }
        else { Events->SetField(It->GetName(), MakeShared<FJsonValueNull>()); }
    }
    Result->SetObjectField(TEXT("events"), Events);
    FString Json;
    FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Json));
    return Json;
}

UEdGraphNode* UAshenBridgeLibrary::WidgetNode(UEdGraph* Graph, FName Label, FName EventName, FIntPoint Position)
{
    if (!IsInGameThread() || !IsValid(Graph) || !Graph->bEditable || FBlueprintEditorUtils::IsGraphReadOnly(Graph))
    {
        return nullptr;
    }
    UWidgetBlueprint* BP = WidgetAsset(FBlueprintEditorUtils::FindBlueprintForGraph(Graph));
    if (!BP || !BP->SkeletonGeneratedClass || (!BP->UbergraphPages.Contains(Graph) &&
        (!EventName.IsNone() || !BP->FunctionGraphs.Contains(Graph)))) { return nullptr; }
    UWidget* Widget = BP->WidgetTree->FindWidget(Label);
    auto* Member = FindFProperty<FObjectProperty>(BP->SkeletonGeneratedClass, Label);
    if (!Widget || Widget->GetOuter() != BP->WidgetTree || !Widget->bIsVariable ||
        !Member || Member->PropertyClass != Widget->GetClass()) { return nullptr; }

    UEdGraphNode* Result = nullptr;
    if (EventName.IsNone())
    {
        BP->Modify();
        Graph->Modify();
        FGraphNodeCreator<UK2Node_VariableGet> Creator(*Graph);
        auto* Getter = Creator.CreateNode(false);
        Getter->VariableReference.SetSelfMember(Label);
        Getter->SetPosition(FVector2f(Position.X, Position.Y));
        Creator.Finalize();
        Result = Getter;
    }
    else
    {
        auto* Delegate = FindFProperty<FMulticastDelegateProperty>(Widget->GetClass(), EventName);
        if (!Bindable(Delegate)) { return nullptr; }
        if (const auto* Existing = FKismetEditorUtilities::FindBoundEventForComponent(BP, EventName, Label))
        {
            return Existing->GetGraph() == Graph ? const_cast<UK2Node_ComponentBoundEvent*>(Existing) : nullptr;
        }
        BP->Modify();
        Graph->Modify();
        FGraphNodeCreator<UK2Node_ComponentBoundEvent> Creator(*Graph);
        auto* Event = Creator.CreateNode(false);
        Event->InitializeComponentBoundEventParams(Member, Delegate);
        Event->SetPosition(FVector2f(Position.X, Position.Y));
        Creator.Finalize();
        Result = Event;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    Graph->NotifyGraphChanged();
    return Result;
}
