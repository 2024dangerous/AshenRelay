#include "AshenBridgeLibrary.h"

#include "AshenGraphAudit.h"
#include "EdGraph/EdGraph.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, AshenMCPBridge)

FString UAshenBridgeLibrary::AuditGraph(UEdGraph* Graph)
{
    if (!IsInGameThread() || !IsValid(Graph))
    {
        return FString();
    }
    return AshenGraphAudit::Inspect(*Graph);
}
