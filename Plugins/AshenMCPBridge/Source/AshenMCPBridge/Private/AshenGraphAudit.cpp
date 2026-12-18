#include "AshenGraphAudit.h"

#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Serialization/JsonSerializer.h"

FString AshenGraphAudit::Inspect(const UEdGraph& Graph)
{
    TSet<FGuid> Seen;
    TArray<TSharedPtr<FJsonValue>> Issues;
    int32 IssueCount = 0;
    int32 Outputs = 0;
    int32 Links = 0;
    auto Report = [&](const TCHAR* Reason, const UEdGraphNode* Node, const UEdGraphPin* Pin = nullptr)
    {
        ++IssueCount;
        if (Issues.Num() >= 100)
        {
            return;
        }
        const auto Item = MakeShared<FJsonObject>();
        Item->SetStringField(TEXT("reason"), Reason);
        Item->SetStringField(TEXT("node"), GetNameSafe(Node));
        if (Pin)
        {
            Item->SetStringField(TEXT("pin"), Pin->PinName.ToString());
        }
        Issues.Add(MakeShared<FJsonValueObject>(Item));
    };

    for (const UEdGraphNode* Node : Graph.Nodes)
    {
        if (!IsValid(Node))
        {
            Report(TEXT("invalid_node"), nullptr);
            continue;
        }
        if (!Node->NodeGuid.IsValid())
        {
            Report(TEXT("missing_node_guid"), Node);
        }
        else if (Seen.Contains(Node->NodeGuid))
        {
            Report(TEXT("duplicate_node_guid"), Node);
        }
        else
        {
            Seen.Add(Node->NodeGuid);
        }

        for (const UEdGraphPin* Pin : Node->Pins)
        {
            if (!Pin)
            {
                Report(TEXT("null_pin"), Node);
                continue;
            }
            if (Pin->bOrphanedPin)
            {
                Report(TEXT("orphaned_pin"), Node, Pin);
            }
            if (Pin->Direction == EGPD_Output)
            {
                ++Outputs;
                Links += Pin->LinkedTo.Num();
            }
            for (const UEdGraphPin* Peer : Pin->LinkedTo)
            {
                if (!Peer || !Peer->LinkedTo.Contains(Pin))
                {
                    Report(TEXT("asymmetric_link"), Node, Pin);
                }
                else if (Peer->Direction == Pin->Direction)
                {
                    Report(TEXT("same_direction_link"), Node, Pin);
                }
            }
        }
    }
    const auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("backend"), TEXT("native"));
    Result->SetStringField(TEXT("graph"), Graph.GetPathName());
    Result->SetNumberField(TEXT("nodes"), Graph.Nodes.Num());
    Result->SetNumberField(TEXT("output_pins"), Outputs);
    Result->SetNumberField(TEXT("links"), Links);
    Result->SetNumberField(TEXT("issue_count"), IssueCount);
    Result->SetArrayField(TEXT("issues"), Issues);
    FString Json;
    FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Json));
    return Json;
}
