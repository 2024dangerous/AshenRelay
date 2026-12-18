#include "AshenBridgeLibrary.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Decorators/BTDecorator_Blackboard.h"
#include "BehaviorTree/Tasks/BTTask_MoveTo.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "BehaviorTreeGraph.h"
#include "BehaviorTreeGraphNode_Composite.h"
#include "BehaviorTreeGraphNode_Decorator.h"
#include "BehaviorTreeGraphNode_Root.h"
#include "BehaviorTreeGraphNode_Service.h"
#include "BehaviorTreeGraphNode_Task.h"
#include "EdGraph/EdGraphSchema.h"
#include "Kismet2/BlueprintEditorUtils.h"

namespace
{
UBehaviorTreeGraph* PrepareTree(UBehaviorTree* Tree)
{
    if (Tree->BTGraph) { return Cast<UBehaviorTreeGraph>(Tree->BTGraph); }
    if (Tree->RootNode) { return nullptr; }
    // UE chooses an arbitrary loaded blackboard for a new root. Restore the assigned one.
    UBlackboardData* Board = Tree->BlackboardAsset;
    Tree->Modify();
    auto* Graph = CastChecked<UBehaviorTreeGraph>(FBlueprintEditorUtils::CreateNewGraph(Tree, TEXT("Behavior Tree"),
        UBehaviorTreeGraph::StaticClass(), GetDefault<UBehaviorTreeGraph>()->Schema));
    Tree->BTGraph = Graph;
    Graph->GetSchema()->CreateDefaultNodesForGraph(*Graph);
    Tree->BlackboardAsset = Board;
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        if (auto* Root = Cast<UBehaviorTreeGraphNode_Root>(Node)) { Root->BlackboardAsset = Board; }
    }
    Graph->OnCreated();
    Graph->Initialize();
    return Graph;
}

template<typename T>
T* PlaceTreeNode(UBehaviorTreeGraph* Graph, const FGraphNodeClassData& Data, FIntPoint Position)
{
    FGraphNodeCreator<T> Creator(*Graph);
    T* Node = Creator.CreateNode(false);
    Node->ClassData = Data;
    Node->SetPosition(FVector2f(Position.X, Position.Y));
    Creator.Finalize();
    return Node;
}
}

UEdGraphNode* UAshenBridgeLibrary::AddTreeNode(UObject* Asset, UEdGraphNode* Parent, FName Kind, FName Key,
    FIntPoint Position, float Seconds, UClass* CustomClass)
{
    auto* Tree = Cast<UBehaviorTree>(Asset);
    if (!Tree || !Tree->BlackboardAsset || !IsInGameThread()) { return nullptr; }
    UClass* Type = nullptr;
    if (Kind == TEXT("selector")) { Type = UBTComposite_Selector::StaticClass(); }
    else if (Kind == TEXT("sequence")) { Type = UBTComposite_Sequence::StaticClass(); }
    else if (Kind == TEXT("wait") && Seconds >= 0 && Seconds <= 3600) { Type = UBTTask_Wait::StaticClass(); }
    else if (Kind == TEXT("move_to") || Kind == TEXT("is_set") || Kind == TEXT("is_not_set"))
    {
        const auto Id = Tree->BlackboardAsset->GetKeyID(Key);
        if (Id == FBlackboard::InvalidKey) { return nullptr; }
        UClass* KeyType = Tree->BlackboardAsset->GetKeyType(Id);
        if (Kind == TEXT("move_to"))
        {
            if (KeyType != UBlackboardKeyType_Vector::StaticClass()) { return nullptr; }
            Type = UBTTask_MoveTo::StaticClass();
        }
        else
        {
            if (KeyType != UBlackboardKeyType_Bool::StaticClass() && KeyType != UBlackboardKeyType_Object::StaticClass() &&
                KeyType != UBlackboardKeyType_Vector::StaticClass()) { return nullptr; }
            Type = UBTDecorator_Blackboard::StaticClass();
        }
    }
    else if (Kind == TEXT("custom") && CustomClass && CustomClass->ClassGeneratedBy &&
        !CustomClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists) &&
        (CustomClass->IsChildOf<UBTTaskNode>() || CustomClass->IsChildOf<UBTDecorator>() || CustomClass->IsChildOf<UBTService>()))
    {
        Type = CustomClass;
    }
    if (!Type) { return nullptr; }
    const bool Composite = Type->IsChildOf<UBTCompositeNode>();
    const bool Decorator = Type->IsChildOf<UBTDecorator>();
    const bool Service = Type->IsChildOf<UBTService>();
    if (!Parent && (!Composite || Tree->RootNode)) { return nullptr; }
    auto* Graph = PrepareTree(Tree);
    if (!Graph) { return nullptr; }
    auto* Host = Cast<UBehaviorTreeGraphNode>(Parent);
    if (!Parent)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (auto* Root = Cast<UBehaviorTreeGraphNode_Root>(Node)) { Host = Root; break; }
        }
    }
    if (!Host || !Graph->Nodes.Contains(Host) || (Parent && (Host->bIsReadOnly || !Host->NodeInstance))) { return nullptr; }
    if (!Decorator && !Service)
    {
        if (Parent && !Host->IsA<UBehaviorTreeGraphNode_Composite>()) { return nullptr; }
        if (!Host->GetOutputPin() || (!Parent && !Host->GetOutputPin()->LinkedTo.IsEmpty())) { return nullptr; }
        if (Parent && Host->GetOutputPin(1)) { return nullptr; }
    }
    Tree->Modify();
    Graph->Modify();
    Host->Modify();
    FGraphNodeClassData Data = CustomClass ? FGraphNodeClassData(FTopLevelAssetPath(Type), Type)
                                          : FGraphNodeClassData(Type, FString());
    UBehaviorTreeGraphNode* Node = nullptr;
    if (Decorator || Service)
    {
        Node = NewObject<UBehaviorTreeGraphNode>(Graph, Decorator ? UBehaviorTreeGraphNode_Decorator::StaticClass()
                                                                  : UBehaviorTreeGraphNode_Service::StaticClass());
        Node->ClassData = Data;
        Host->AddSubNode(Node, Graph);
    }
    else
    {
        if (Composite) { Node = PlaceTreeNode<UBehaviorTreeGraphNode_Composite>(Graph, Data, Position); }
        else { Node = PlaceTreeNode<UBehaviorTreeGraphNode_Task>(Graph, Data, Position); }
        if (!Node->NodeInstance || !Node->GetInputPin() ||
            !Graph->GetSchema()->TryCreateConnection(Host->GetOutputPin(), Node->GetInputPin()))
        {
            Node->DestroyNode();
            Graph->UpdateAsset();
            return nullptr;
        }
    }
    UObject* Instance = Node->NodeInstance;
    if (!Instance)
    {
        Host->RemoveSubNode(Node);
        return nullptr;
    }
    Instance->Modify();
    if (auto* Wait = Cast<UBTTask_Wait>(Instance)) { Wait->WaitTime = FValueOrBBKey_Float(Seconds); }
    if (!Key.IsNone())
    {
        FStructProperty* Field = FindFProperty<FStructProperty>(Type, TEXT("BlackboardKey"));
        if (!Field || Field->Struct != FBlackboardKeySelector::StaticStruct())
        {
            if (Decorator || Service) { Host->RemoveSubNode(Node); }
            else { Node->DestroyNode(); }
            Graph->UpdateAsset();
            return nullptr;
        }
        auto* Selector = Field->ContainerPtrToValuePtr<FBlackboardKeySelector>(Instance);
        Selector->SelectedKeyName = Key;
        Selector->ResolveSelectedKey(*Tree->BlackboardAsset);
        if (Decorator)
        {
            const uint8 Operation = Kind == TEXT("is_set") ? EBasicKeyOperation::Set : EBasicKeyOperation::NotSet;
            for (FName Name : {FName(TEXT("OperationType")), FName(TEXT("BasicOperation"))})
            {
                if (auto* Property = FindFProperty<FByteProperty>(Type, Name))
                {
                    Property->SetPropertyValue_InContainer(Instance, Operation);
                }
            }
        }
        Instance->PostEditChange();
    }
    Graph->UpdateAsset();
    Graph->NotifyGraphChanged();
    return Node;
}
