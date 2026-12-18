#include "AshenBridgeLibrary.h"

#include "Components/ActorComponent.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GameFramework/Actor.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallDelegate.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_MakeArray.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_RemoveDelegate.h"
#include "K2Node_SwitchEnum.h"
#include "K2Node_SwitchInteger.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"

namespace
{
UBlueprint* EditableBlueprint(UEdGraph* Graph)
{
    if (!IsInGameThread() || !IsValid(Graph) || !Graph->bEditable ||
        FBlueprintEditorUtils::IsGraphReadOnly(Graph))
    {
        return nullptr;
    }
    const UEdGraphSchema_K2* Schema = Cast<UEdGraphSchema_K2>(Graph->GetSchema());
    if (!Schema || Schema->GetClass() != UEdGraphSchema_K2::StaticClass())
    {
        return nullptr;
    }
    UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForGraph(Graph);
    if (!Blueprint || !Blueprint->SkeletonGeneratedClass || Blueprint->bBeingCompiled ||
        (!Blueprint->UbergraphPages.Contains(Graph) && !Blueprint->FunctionGraphs.Contains(Graph)))
    {
        return nullptr;
    }
    return Blueprint;
}

bool IsCallable(const UFunction* Function, const UBlueprint* Blueprint, const UEdGraph* Graph)
{
    if (!Function || Function->HasAnyFunctionFlags(FUNC_Delegate | FUNC_MulticastDelegate) ||
        Function->HasMetaData(TEXT("DeprecatedFunction")) || Function->HasMetaData(TEXT("BlueprintInternalUseOnly")) ||
        Function->HasMetaData(TEXT("CustomThunk")) || Function->HasMetaData(TEXT("ArrayParm")))
    {
        return false;
    }
    const auto* Schema = CastChecked<UEdGraphSchema_K2>(Graph->GetSchema());
    uint32 Allowed = UEdGraphSchema_K2::FT_Pure | UEdGraphSchema_K2::FT_Const;
    if (Schema->DoesGraphSupportImpureFunctions(Graph))
    {
        Allowed |= UEdGraphSchema_K2::FT_Imperative;
    }
    if (Blueprint->SkeletonGeneratedClass->IsChildOf(Function->GetOuterUClass()))
    {
        Allowed |= UEdGraphSchema_K2::FT_Protected;
    }
    return Schema->CanFunctionBeUsedInGraph(Blueprint->SkeletonGeneratedClass, Function, Graph, Allowed, false);
}

template <class NodeType, class Configure>
NodeType* Place(UEdGraph& Graph, UBlueprint& Blueprint, FIntPoint Position, Configure ConfigureNode)
{
    Blueprint.Modify();
    Graph.Modify();
    FGraphNodeCreator<NodeType> Creator(Graph);
    NodeType* Node = Creator.CreateNode(false);
    ConfigureNode(*Node);
    Node->SetPosition(FVector2f(Position.X, Position.Y));
    Creator.Finalize();
    FBlueprintEditorUtils::MarkBlueprintAsModified(&Blueprint);
    Graph.NotifyGraphChanged();
    return Node;
}
}

FString UAshenBridgeLibrary::ListGraphFunctions(UEdGraph* Graph, UClass* OwnerClass, const FString& Search, int32 Offset)
{
    UBlueprint* Blueprint = EditableBlueprint(Graph);
    if (!Blueprint || Offset < 0)
    {
        return FString();
    }
    UClass* Owner = OwnerClass ? OwnerClass : Blueprint->SkeletonGeneratedClass.Get();
    TArray<FString> Names;
    TSet<FName> Visited;
    for (TFieldIterator<UFunction> It(Owner); It; ++It)
    {
        if (!Visited.Contains(It->GetFName()))
        {
            Visited.Add(It->GetFName());
            if ((Search.IsEmpty() || It->GetName().Contains(Search)) && IsCallable(*It, Blueprint, Graph))
            {
                Names.Add(It->GetName());
            }
        }
    }
    Names.Sort();
    TArray<TSharedPtr<FJsonValue>> Functions;
    for (int32 Index = Offset; Index < Names.Num() && Functions.Num() < 40; ++Index)
    {
        const UFunction* Function = Owner->FindFunctionByName(*Names[Index]);
        if (Function)
        {
            const auto Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("name"), Names[Index]);
            Item->SetStringField(TEXT("owner"), Function->GetOuterUClass()->GetPathName());
            Item->SetBoolField(TEXT("pure"), Function->HasAnyFunctionFlags(FUNC_BlueprintPure));
            Item->SetBoolField(TEXT("static"), Function->HasAnyFunctionFlags(FUNC_Static));
            Functions.Add(MakeShared<FJsonValueObject>(Item));
        }
    }
    const auto Result = MakeShared<FJsonObject>();
    Result->SetNumberField(TEXT("total"), Names.Num());
    Result->SetArrayField(TEXT("functions"), Functions);
    FString Json;
    FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Json));
    return Json;
}

UEdGraphNode* UAshenBridgeLibrary::AddK2Node(UEdGraph* Graph, FName Kind, UObject* TypeObject, FName Member, FIntPoint Position)
{
    UBlueprint* Blueprint = EditableBlueprint(Graph);
    if (!Blueprint)
    {
        return nullptr;
    }
    if (Kind == TEXT("call"))
    {
        UClass* Owner = TypeObject ? Cast<UClass>(TypeObject) : Blueprint->SkeletonGeneratedClass.Get();
        const UFunction* Function = Owner ? Owner->FindFunctionByName(Member) : nullptr;
        if (!IsCallable(Function, Blueprint, Graph))
        {
            return nullptr;
        }
        return Place<UK2Node_CallFunction>(*Graph, *Blueprint, Position,
            [Function](UK2Node_CallFunction& Node) { Node.SetFromFunction(Function); });
    }
    if (Kind == TEXT("make_array"))
    {
        return Place<UK2Node_MakeArray>(*Graph, *Blueprint, Position, [](auto&) {});
    }
    if (Kind == TEXT("make_struct") || Kind == TEXT("break_struct"))
    {
        UScriptStruct* Struct = Cast<UScriptStruct>(TypeObject);
        if (!Struct || !UEdGraphSchema_K2::IsAllowableBlueprintVariableType(Struct))
        {
            return nullptr;
        }
        auto SetStruct = [Struct](UK2Node_StructOperation& Node) { Node.StructType = Struct; };
        if (Kind == TEXT("make_struct") && UK2Node_MakeStruct::CanBeMade(Struct))
        {
            return Place<UK2Node_MakeStruct>(*Graph, *Blueprint, Position, SetStruct);
        }
        if (Kind == TEXT("break_struct") && !Struct->HasMetaData(TEXT("HasNativeBreak")))
        {
            return Place<UK2Node_BreakStruct>(*Graph, *Blueprint, Position, SetStruct);
        }
        return nullptr;
    }
    if (!CastChecked<UEdGraphSchema_K2>(Graph->GetSchema())->DoesGraphSupportImpureFunctions(Graph))
    {
        return nullptr;
    }
    if (Kind == TEXT("sequence"))
    {
        return Place<UK2Node_ExecutionSequence>(*Graph, *Blueprint, Position, [](auto&) {});
    }
    if (Kind == TEXT("switch_int"))
    {
        return Place<UK2Node_SwitchInteger>(*Graph, *Blueprint, Position, [](auto&) {});
    }
    if (Kind == TEXT("switch_enum"))
    {
        UEnum* Enum = Cast<UEnum>(TypeObject);
        if (Enum && UEdGraphSchema_K2::IsAllowableBlueprintVariableType(Enum))
        {
            return Place<UK2Node_SwitchEnum>(*Graph, *Blueprint, Position,
                [Enum](UK2Node_SwitchEnum& Node) { Node.SetEnum(Enum); });
        }
        return nullptr;
    }
    if (Kind == TEXT("cast"))
    {
        UClass* Target = Cast<UClass>(TypeObject);
        if (Target && !Target->HasAnyClassFlags(CLASS_Interface) && UEdGraphSchema_K2::IsAllowableBlueprintVariableType(Target))
        {
            return Place<UK2Node_DynamicCast>(*Graph, *Blueprint, Position,
                [Target](UK2Node_DynamicCast& Node) { Node.TargetType = Target; });
        }
        return nullptr;
    }
    const auto* Delegate = FindFProperty<FMulticastDelegateProperty>(Blueprint->SkeletonGeneratedClass, Member);
    if (!Delegate || !Delegate->SignatureFunction || Delegate->GetOwnerClass() != Blueprint->SkeletonGeneratedClass)
    {
        return nullptr;
    }
    auto SetDispatcher = [Delegate](UK2Node_BaseMCDelegate& Node)
    {
        Node.SetFromProperty(Delegate, true, Delegate->GetOwnerClass());
    };
    if (Kind == TEXT("bind"))
    {
        return Place<UK2Node_AddDelegate>(*Graph, *Blueprint, Position, SetDispatcher);
    }
    if (Kind == TEXT("unbind"))
    {
        return Place<UK2Node_RemoveDelegate>(*Graph, *Blueprint, Position, SetDispatcher);
    }
    if (Kind == TEXT("broadcast"))
    {
        return Place<UK2Node_CallDelegate>(*Graph, *Blueprint, Position, SetDispatcher);
    }
    return nullptr;
}

bool UAshenBridgeLibrary::CanShareOutput(UEdGraphNode* Source, FName OutputName, UEdGraphNode* Target, FName InputName)
{
    if (!IsValid(Source) || !IsValid(Target) || Source->GetGraph() != Target->GetGraph() ||
        !EditableBlueprint(Source->GetGraph()))
    {
        return false;
    }
    UEdGraphPin* Output = Source->FindPin(OutputName, EGPD_Output);
    UEdGraphPin* Input = Target->FindPin(InputName, EGPD_Input);
    return Output && Input && Input->LinkedTo.IsEmpty() &&
        Output->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec &&
        Source->GetGraph()->GetSchema()->CanCreateConnection(Output, Input).Response == CONNECT_RESPONSE_MAKE;
}

FString UAshenBridgeLibrary::ReadEventReplication(UEdGraphNode* Node)
{
    const UK2Node_CustomEvent* Event = Cast<UK2Node_CustomEvent>(Node);
    if (!Event)
    {
        return FString();
    }
    const uint32 Flags = Event->GetNetFlags();
    FString Mode = TEXT("local");
    if (Flags & FUNC_NetServer) { Mode = TEXT("server"); }
    if (Flags & FUNC_NetClient) { Mode = TEXT("client"); }
    if (Flags & FUNC_NetMulticast) { Mode = TEXT("multicast"); }
    const auto Info = MakeShared<FJsonObject>();
    Info->SetStringField(TEXT("event"), Event->CustomFunctionName.ToString());
    Info->SetStringField(TEXT("mode"), Mode);
    Info->SetBoolField(TEXT("reliable"), (Flags & FUNC_NetReliable) != 0);
    Info->SetBoolField(TEXT("inherited"), Event->IsOverride());
    FString Json;
    FJsonSerializer::Serialize(Info, TJsonWriterFactory<>::Create(&Json));
    return Json;
}

bool UAshenBridgeLibrary::SetEventReplication(UEdGraphNode* Node, FName Mode, bool bReliable)
{
    UK2Node_CustomEvent* Event = Cast<UK2Node_CustomEvent>(Node);
    UBlueprint* Blueprint = Event ? EditableBlueprint(Event->GetGraph()) : nullptr;
    if (!Blueprint || Event->IsOverride() || !Blueprint->ParentClass ||
        (!Blueprint->ParentClass->IsChildOf(AActor::StaticClass()) &&
         !Blueprint->ParentClass->IsChildOf(UActorComponent::StaticClass())))
    {
        return false;
    }
    uint32 NetFlags = 0;
    if (Mode == TEXT("server")) { NetFlags = FUNC_Net | FUNC_NetServer; }
    else if (Mode == TEXT("client")) { NetFlags = FUNC_Net | FUNC_NetClient; }
    else if (Mode == TEXT("multicast")) { NetFlags = FUNC_Net | FUNC_NetMulticast; }
    else if (Mode != TEXT("local") || bReliable) { return false; }
    if (bReliable)
    {
        NetFlags |= FUNC_NetReliable;
    }
    constexpr uint32 Mask = FUNC_Net | FUNC_NetServer | FUNC_NetClient | FUNC_NetMulticast | FUNC_NetReliable;
    if ((Event->FunctionFlags & Mask) != NetFlags)
    {
        Blueprint->Modify();
        Event->Modify();
        Event->FunctionFlags = (Event->FunctionFlags & ~Mask) | NetFlags;
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    }
    return true;
}
