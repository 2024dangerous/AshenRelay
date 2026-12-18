#include "AshenBridgeLibrary.h"

#include "AIGraphNode.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimationAsset.h"
#include "AnimationStateMachineGraph.h"
#include "AnimGraphNode_AssetPlayerBase.h"
#include "AnimGraphNode_LinkedAnimGraph.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_StateMachineBase.h"
#include "AnimStateNodeBase.h"
#include "AnimStateTransitionNode.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BTNode.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "Serialization/JsonSerializer.h"

TArray<UEdGraphNode*> UAshenBridgeLibrary::EditorNodes(UObject* GraphOrTree)
{
    TArray<UEdGraphNode*> Nodes;
    if (!IsInGameThread()) { return Nodes; }
    UBehaviorTree* Tree = Cast<UBehaviorTree>(GraphOrTree);
    UEdGraph* Graph = Tree ? Tree->BTGraph.Get() : Cast<UEdGraph>(GraphOrTree);
    if (Graph)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (!IsValid(Node)) { continue; }
            Nodes.Add(Node);
            if (auto* AI = Cast<UAIGraphNode>(Node))
            {
                for (UAIGraphNode* Sub : AI->SubNodes)
                {
                    if (IsValid(Sub)) { Nodes.Add(Sub); }
                }
            }
        }
    }
    return Nodes;
}

FString UAshenBridgeLibrary::DescribeEditorNode(UEdGraphNode* Node)
{
    if (!IsInGameThread() || !IsValid(Node)) { return {}; }
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("id"), Node->GetName());
    Row->SetStringField(TEXT("class"), Node->GetClass()->GetName());
    Row->SetNumberField(TEXT("x"), Node->NodePosX);
    Row->SetNumberField(TEXT("y"), Node->NodePosY);
    TArray<TSharedPtr<FJsonValue>> Pins;
    for (UEdGraphPin* Pin : Node->Pins)
    {
        if (!Pin || Pin->bHidden) { continue; }
        auto Item = MakeShared<FJsonObject>();
        Item->SetStringField(TEXT("pin"), Pin->PinName.ToString());
        Item->SetBoolField(TEXT("input"), Pin->Direction == EGPD_Input);
        Item->SetBoolField(TEXT("pose"), Pin->PinType.PinSubCategoryObject == FPoseLink::StaticStruct());
        TArray<TSharedPtr<FJsonValue>> Links;
        for (UEdGraphPin* Peer : Pin->LinkedTo)
        {
            if (Peer) { Links.Add(MakeShared<FJsonValueString>(GetNameSafe(Peer->GetOwningNode()))); }
        }
        Item->SetArrayField(TEXT("links"), Links);
        Pins.Add(MakeShared<FJsonValueObject>(Item));
    }
    Row->SetArrayField(TEXT("pins"), Pins);
    if (auto* Machine = Cast<UAnimGraphNode_StateMachineBase>(Node))
    {
        Row->SetStringField(TEXT("graph"), GetPathNameSafe(Machine->EditorStateMachineGraph.Get()));
    }
    if (auto* State = Cast<UAnimStateNodeBase>(Node))
    {
        Row->SetStringField(TEXT("graph"), GetPathNameSafe(State->GetBoundGraph()));
    }
    if (auto* Edge = Cast<UAnimStateTransitionNode>(Node))
    {
        Row->SetBoolField(TEXT("automatic"), Edge->bAutomaticRuleBasedOnSequencePlayerInState);
        Row->SetNumberField(TEXT("duration"), Edge->CrossfadeDuration);
        Row->SetStringField(TEXT("from"), GetNameSafe(Edge->GetPreviousState()));
        Row->SetStringField(TEXT("to"), GetNameSafe(Edge->GetNextState()));
    }
    if (auto* Slot = Cast<UAnimGraphNode_Slot>(Node))
    {
        Row->SetStringField(TEXT("slot"), Slot->Node.SlotName.ToString());
    }
    if (auto* Player = Cast<UAnimGraphNode_AssetPlayerBase>(Node))
    {
        Row->SetStringField(TEXT("asset"), GetPathNameSafe(Player->GetAnimationAsset()));
    }
    if (auto* Linked = Cast<UAnimGraphNode_LinkedAnimGraph>(Node))
    {
        Row->SetStringField(TEXT("asset"), GetPathNameSafe(Linked->Node.InstanceClass.Get()));
    }
    if (auto* AI = Cast<UAIGraphNode>(Node))
    {
        if (AI->ParentNode) { Row->SetStringField(TEXT("parent"), AI->ParentNode->GetName()); }
        if (auto* Instance = Cast<UBTNode>(AI->NodeInstance))
        {
            Row->SetStringField(TEXT("type"), Instance->GetClass()->GetPathName());
            Row->SetNumberField(TEXT("execution_index"), Instance->GetExecutionIndex());
            if (auto* Wait = Cast<UBTTask_Wait>(Instance))
            {
                Row->SetStringField(TEXT("wait"), Wait->WaitTime.ToString());
            }
            auto* Field = FindFProperty<FStructProperty>(Instance->GetClass(), TEXT("BlackboardKey"));
            if (Field && Field->Struct == FBlackboardKeySelector::StaticStruct())
            {
                auto* Selector = Field->ContainerPtrToValuePtr<FBlackboardKeySelector>(Instance);
                Row->SetStringField(TEXT("key"), Selector->SelectedKeyName.ToString());
                if (auto* Op = FindFProperty<FByteProperty>(Instance->GetClass(), TEXT("OperationType")))
                {
                    Row->SetNumberField(TEXT("operation"), Op->GetPropertyValue_InContainer(Instance));
                }
            }
        }
    }
    FString Json;
    FJsonSerializer::Serialize(Row, TJsonWriterFactory<>::Create(&Json));
    return Json;
}
