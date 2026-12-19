#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenBridgeLibrary.generated.h"

class UEdGraph;
class UEdGraphNode;

UCLASS()
class UAshenBridgeLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /** D08 dev-only capture: request one PNG of the target PIE world's game viewport render target (Canvas HUD included). */
    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString CaptureViewport(UObject* WorldContext, const FString& Filename);

    /** D08 dev-only capture: save up to MaxFrames PNGs (Prefix_0000.png...) from the target PIE world's viewport at IntervalSeconds. */
    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static int32 CaptureViewportSequence(UObject* WorldContext, const FString& Directory, const FString& Prefix, float IntervalSeconds, int32 MaxFrames);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString ManageTags(FString TagName, bool RegisterTag);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString ConfigureEffect(UObject* Asset, FString TagName, float Seconds, UClass* AttributeClass, FName Attribute, float Amount);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString EditStateTree(UObject* Asset, FName Operation, FString SourceId, FString Destination);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString QueryGrid(UObject* Asset, float Radius, float Spacing, bool DistanceTest);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString NiagaraEdit(UObject* Asset, FName Operation, FString Label, float Value, FLinearColor Channels);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString MaterialStatus(UObject* Asset);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString AuditGraph(UEdGraph* Graph);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString ListGraphFunctions(UEdGraph* Graph, UClass* OwnerClass, const FString& Search, int32 Offset);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static UEdGraphNode* AddK2Node(UEdGraph* Graph, FName Kind, UObject* TypeObject, FName Member, FIntPoint Position);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static bool CanShareOutput(UEdGraphNode* Source, FName OutputName, UEdGraphNode* Target, FName InputName);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString ReadEventReplication(UEdGraphNode* Node);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static bool SetEventReplication(UEdGraphNode* Node, FName Mode, bool bReliable);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static TArray<UEdGraphNode*> EditorNodes(UObject* GraphOrTree);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString DescribeEditorNode(UEdGraphNode* Node);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static UEdGraphNode* PlacePose(UEdGraph* Graph, FName Kind, UObject* Source, FName Label, FIntPoint Position);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static bool ConnectPose(UEdGraphNode* Source, UEdGraphNode* Target, FName Input);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static UEdGraphNode* ConnectState(UEdGraphNode* Source, UEdGraphNode* Target, FName Condition, float Duration);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString MontageSections(UObject* Asset, FName Action, FName Label, FName Next, float Seconds);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString BlendSamples(UObject* Asset, UObject* Sequence, FName Axis, float Maximum, float Value);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static UEdGraphNode* AddTreeNode(UObject* Asset, UEdGraphNode* Parent, FName Kind, FName Key, FIntPoint Position, float Seconds, UClass* CustomClass);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static UObject* AddWidgetControl(UObject* Asset, UClass* ControlClass, FName Label, FName ParentName);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static bool ExposeWidget(UObject* Asset, FName Label);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static FString WidgetEvents(UObject* Asset, FName Label);

    UFUNCTION(BlueprintCallable, Category = "AshenMCP|Editor")
    static UEdGraphNode* WidgetNode(UEdGraph* Graph, FName Label, FName EventName, FIntPoint Position);
};
