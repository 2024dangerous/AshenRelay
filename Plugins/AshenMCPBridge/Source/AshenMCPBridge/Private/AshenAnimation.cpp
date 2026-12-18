#include "AshenBridgeLibrary.h"

#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "AnimationGraph.h"
#include "AnimationStateMachineGraph.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_LinkedAnimGraph.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimStateEntryNode.h"
#include "AnimStateNode.h"
#include "AnimStateTransitionNode.h"
#include "Dom/JsonObject.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Serialization/JsonSerializer.h"

namespace
{
UAnimBlueprint* EditableAnimation(UEdGraph* Graph)
{
    if (!IsInGameThread() || !IsValid(Graph) || !Graph->bEditable || FBlueprintEditorUtils::IsGraphReadOnly(Graph))
    {
        return nullptr;
    }
    UAnimBlueprint* BP = Cast<UAnimBlueprint>(FBlueprintEditorUtils::FindBlueprintForGraph(Graph));
    return BP && BP->TargetSkeleton && !BP->bBeingCompiled ? BP : nullptr;
}

template<typename T, typename Init>
T* PlaceAnimationNode(UEdGraph* Graph, FIntPoint Position, Init Configure)
{
    Graph->Modify();
    FGraphNodeCreator<T> Creator(*Graph);
    T* Node = Creator.CreateNode(false);
    Node->SetPosition(FVector2f(Position.X, Position.Y));
    Configure(Node);
    Creator.Finalize();
    return Node;
}

FString JsonText(const TSharedRef<FJsonObject>& Data)
{
    FString Result;
    FJsonSerializer::Serialize(Data, TJsonWriterFactory<>::Create(&Result));
    return Result;
}
}

UEdGraphNode* UAshenBridgeLibrary::PlacePose(UEdGraph* Graph, FName Kind, UObject* Source, FName Label, FIntPoint Position)
{
    UAnimBlueprint* BP = EditableAnimation(Graph);
    if (!BP)
    {
        return nullptr;
    }
    UEdGraphNode* Node = nullptr;
    BP->Modify();
    if (Graph->IsA<UAnimationStateMachineGraph>() && Kind == TEXT("state") && !Label.IsNone())
    {
        UAnimStateEntryNode* Entry = nullptr;
        for (UEdGraphNode* Item : Graph->Nodes)
        {
            if (auto* State = Cast<UAnimStateNode>(Item))
            {
                if (State->BoundGraph && State->BoundGraph->GetFName() == Label) { return nullptr; }
            }
            if (Item && Item->IsA<UAnimStateEntryNode>()) { Entry = CastChecked<UAnimStateEntryNode>(Item); }
        }
        if (!Entry) { return nullptr; }
        auto* State = PlaceAnimationNode<UAnimStateNode>(Graph, Position, [](auto*) {});
        State->OnRenameNode(Label.ToString());
        if (Entry->GetOutputPin()->LinkedTo.IsEmpty())
        {
            Graph->GetSchema()->TryCreateConnection(Entry->GetOutputPin(), State->GetInputPin());
        }
        Node = State;
    }
    else if (Graph->IsA<UAnimationGraph>())
    {
        if (Kind == TEXT("machine"))
        {
            Node = PlaceAnimationNode<UAnimGraphNode_StateMachine>(Graph, Position, [](auto*) {});
            Node->OnRenameNode(Label.ToString());
        }
        else if (Kind == TEXT("slot") && BP->TargetSkeleton->ContainsSlotName(Label))
        {
            Node = PlaceAnimationNode<UAnimGraphNode_Slot>(Graph, Position,
                [Label](auto* Slot) { Slot->Node.SlotName = Label; });
        }
        else if (Kind == TEXT("linked"))
        {
            UAnimBlueprint* Other = Cast<UAnimBlueprint>(Source);
            if (Other && Other != BP && Other->TargetSkeleton == BP->TargetSkeleton && Other->GeneratedClass &&
                Other->GeneratedClass->IsChildOf(UAnimInstance::StaticClass()) && Other->Status != BS_Error)
            {
                Node = PlaceAnimationNode<UAnimGraphNode_LinkedAnimGraph>(Graph, Position,
                    [Other](auto* Linked) { Linked->Node.InstanceClass = Other->GeneratedClass.Get(); });
            }
        }
        else if (auto* Asset = Cast<UAnimationAsset>(Source))
        {
            if (Asset->GetSkeleton() != BP->TargetSkeleton) { return nullptr; }
            auto Init = [Asset](UAnimGraphNode_AssetPlayerBase* Player) { Player->SetAnimationAsset(Asset); };
            if (Kind == TEXT("sequence") && Asset->IsA<UAnimSequence>())
            {
                Node = PlaceAnimationNode<UAnimGraphNode_SequencePlayer>(Graph, Position, Init);
            }
            else if (Kind == TEXT("blend") && Asset->IsA<UBlendSpace>())
            {
                Node = PlaceAnimationNode<UAnimGraphNode_BlendSpacePlayer>(Graph, Position, Init);
            }
        }
    }
    if (Node)
    {
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        Graph->NotifyGraphChanged();
    }
    return Node;
}

bool UAshenBridgeLibrary::ConnectPose(UEdGraphNode* Source, UEdGraphNode* Target, FName Input)
{
    if (!Source || !Target || Source == Target || Source->GetGraph() != Target->GetGraph()) { return false; }
    UEdGraph* Graph = Source->GetGraph();
    UAnimBlueprint* BP = EditableAnimation(Graph);
    if (!BP || !Graph->IsA<UAnimationGraph>()) { return false; }
    UEdGraphPin* Destination = Target->FindPin(Input, EGPD_Input);
    if (!Destination || Destination->PinType.PinSubCategoryObject != FPoseLink::StaticStruct()) { return false; }
    // Reject feedback before asking the schema to wire two pose nodes.
    TSet<UEdGraphNode*> Seen;
    TArray<UEdGraphNode*> Pending{Target};
    while (!Pending.IsEmpty())
    {
        UEdGraphNode* Current = Pending.Pop();
        if (Current == Source) { return false; }
        if (Seen.Contains(Current)) { continue; }
        Seen.Add(Current);
        for (UEdGraphPin* Pin : Current->Pins)
        {
            if (Pin && Pin->Direction == EGPD_Output)
            {
                for (UEdGraphPin* Peer : Pin->LinkedTo)
                {
                    if (Peer && Peer->GetOwningNode()) { Pending.Add(Peer->GetOwningNode()); }
                }
            }
        }
    }
    for (UEdGraphPin* Pin : Source->Pins)
    {
        if (!Pin || Pin->Direction != EGPD_Output || Pin->PinType.PinSubCategoryObject != FPoseLink::StaticStruct()) { continue; }
        if (Pin->LinkedTo.Contains(Destination)) { return true; }
        if (!Pin->LinkedTo.IsEmpty() || !Destination->LinkedTo.IsEmpty()) { return false; }
        Graph->Modify();
        if (Graph->GetSchema()->TryCreateConnection(Pin, Destination))
        {
            FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
            return true;
        }
    }
    return false;
}

UEdGraphNode* UAshenBridgeLibrary::ConnectState(UEdGraphNode* Source, UEdGraphNode* Target, FName Condition, float Duration)
{
    auto* From = Cast<UAnimStateNode>(Source);
    auto* To = Cast<UAnimStateNode>(Target);
    if (!From || !To || From == To || From->GetGraph() != To->GetGraph() || !(Duration >= 0 && Duration <= 10))
    {
        return nullptr;
    }
    UEdGraph* Graph = From->GetGraph();
    UAnimBlueprint* BP = EditableAnimation(Graph);
    if (!BP || !BP->SkeletonGeneratedClass || !Graph->IsA<UAnimationStateMachineGraph>()) { return nullptr; }
    if (!Condition.IsNone() && !FindFProperty<FBoolProperty>(BP->SkeletonGeneratedClass, Condition)) { return nullptr; }
    for (UEdGraphPin* Peer : From->GetOutputPin()->LinkedTo)
    {
        auto* Existing = Cast<UAnimStateTransitionNode>(Peer->GetOwningNode());
        if (Existing && Existing->GetOutputPin()->LinkedTo.Contains(To->GetInputPin())) { return nullptr; }
    }
    BP->Modify();
    Graph->Modify();
    if (!Graph->GetSchema()->TryCreateConnection(From->GetOutputPin(), To->GetInputPin())) { return nullptr; }
    for (UEdGraphPin* Peer : From->GetOutputPin()->LinkedTo)
    {
        auto* Edge = Cast<UAnimStateTransitionNode>(Peer->GetOwningNode());
        if (!Edge || !Edge->GetOutputPin()->LinkedTo.Contains(To->GetInputPin())) { continue; }
        Edge->Modify();
        Edge->CrossfadeDuration = Duration;
        Edge->bAutomaticRuleBasedOnSequencePlayerInState = Condition.IsNone();
        if (!Condition.IsNone())
        {
            UEdGraph* Rule = Edge->BoundGraph;
            TArray<UAnimGraphNode_TransitionResult*> Results;
            Rule->GetNodesOfClass(Results);
            if (Results.Num() != 1) { return nullptr; }
            auto* Getter = PlaceAnimationNode<UK2Node_VariableGet>(Rule, FIntPoint(-320, 0),
                [Condition](auto* Var) { Var->VariableReference.SetSelfMember(Condition); });
            UEdGraphPin* In = Results[0]->FindPin(TEXT("bCanEnterTransition"), EGPD_Input);
            UEdGraphPin* Out = Getter->FindPin(Condition, EGPD_Output);
            if (!In || !Out || !Rule->GetSchema()->TryCreateConnection(Out, In))
            {
                Edge->DestroyNode();
                return nullptr;
            }
        }
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        return Edge;
    }
    return nullptr;
}

FString UAshenBridgeLibrary::MontageSections(UObject* Asset, FName Action, FName Label, FName Next, float Seconds)
{
    UAnimMontage* Montage = Cast<UAnimMontage>(Asset);
    if (!Montage || !IsInGameThread()) { return {}; }
    if (Action == TEXT("append"))
    {
        if (Label.IsNone() || Montage->GetSectionIndex(Label) != INDEX_NONE ||
            !(Seconds > 0 && Seconds < Montage->GetPlayLength())) { return {}; }
        for (const auto& Section : Montage->CompositeSections)
        {
            if (Section.GetTime() >= Seconds - KINDA_SMALL_NUMBER) { return {}; }
        }
        Montage->Modify();
        if (Montage->AddAnimCompositeSection(Label, Seconds) == INDEX_NONE) { return {}; }
    }
    else if (Action == TEXT("next"))
    {
        const int32 Index = Montage->GetSectionIndex(Label);
        if (Index == INDEX_NONE || (!Next.IsNone() && Montage->GetSectionIndex(Next) == INDEX_NONE)) { return {}; }
        Montage->Modify();
        Montage->CompositeSections[Index].NextSectionName = Next;
    }
    else if (Action == TEXT("slot"))
    {
        if (Montage->SlotAnimTracks.Num() != 1 || !Montage->GetSkeleton() ||
            !Montage->GetSkeleton()->ContainsSlotName(Label)) { return {}; }
        Montage->Modify();
        Montage->SlotAnimTracks[0].SlotName = Label;
    }
    else if (Action != TEXT("read")) { return {}; }
    if (Action != TEXT("read")) { Montage->PostEditChange(); }
    auto Result = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Sections;
    for (const auto& Section : Montage->CompositeSections)
    {
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("name"), Section.SectionName.ToString());
        Row->SetNumberField(TEXT("seconds"), Section.GetTime());
        Row->SetStringField(TEXT("next"), Section.NextSectionName.ToString());
        Sections.Add(MakeShared<FJsonValueObject>(Row));
    }
    Result->SetArrayField(TEXT("sections"), Sections);
    TArray<TSharedPtr<FJsonValue>> Slots;
    for (const auto& Track : Montage->SlotAnimTracks)
    {
        Slots.Add(MakeShared<FJsonValueString>(Track.SlotName.ToString()));
    }
    Result->SetArrayField(TEXT("slots"), Slots);
    return JsonText(Result);
}

FString UAshenBridgeLibrary::BlendSamples(UObject* Asset, UObject* Sequence, FName Axis, float Maximum, float Value)
{
    auto* Blend = Cast<UBlendSpace1D>(Asset);
    if (!Blend || !IsInGameThread()) { return {}; }
    if (!Axis.IsNone())
    {
        if (Sequence || !(Maximum > 0) || Blend->GetNumberOfBlendSamples() != 0) { return {}; }
        auto* Property = FindFProperty<FStructProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters"));
        if (!Property || Property->Struct != FBlendParameter::StaticStruct()) { return {}; }
        Blend->Modify();
        auto* Parameter = Property->ContainerPtrToValuePtr<FBlendParameter>(Blend);
        Parameter->DisplayName = Axis.ToString();
        Parameter->Min = 0;
        Parameter->Max = Maximum;
        Blend->PostEditChange();
    }
    if (Sequence)
    {
        auto* Clip = Cast<UAnimSequence>(Sequence);
        FVector Point(Value, 0, 0);
        if (!Clip || Clip->GetSkeleton() != Blend->GetSkeleton() || Clip->IsValidAdditive() ||
            Value < Blend->GetBlendParameter(0).Min || Value > Blend->GetBlendParameter(0).Max ||
            !Blend->ValidateSampleValue(Point)) { return {}; }
        Blend->Modify();
        if (Blend->AddSample(Clip, Point) == INDEX_NONE) { return {}; }
        Blend->ValidateSampleData();
        Blend->ResampleData();
        Blend->PostEditChange();
    }
    auto Result = MakeShared<FJsonObject>();
    const auto& Parameter = Blend->GetBlendParameter(0);
    Result->SetStringField(TEXT("axis"), Parameter.DisplayName);
    Result->SetNumberField(TEXT("min"), Parameter.Min);
    Result->SetNumberField(TEXT("max"), Parameter.Max);
    TArray<TSharedPtr<FJsonValue>> Samples;
    for (const auto& Sample : Blend->GetBlendSamples())
    {
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("clip"), GetPathNameSafe(Sample.Animation.Get()));
        Row->SetNumberField(TEXT("value"), Sample.SampleValue.X);
        Row->SetBoolField(TEXT("valid"), Sample.bIsValid);
        Samples.Add(MakeShared<FJsonValueObject>(Row));
    }
    Result->SetArrayField(TEXT("samples"), Samples);
    return JsonText(Result);
}
