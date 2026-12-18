#include "AshenBridgeLibrary.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraScript.h"
#include "NiagaraRendererProperties.h"
#include "Serialization/JsonSerializer.h"

namespace
{
FString EncodeReport(const TSharedRef<FJsonObject>& Report)
{
    FString Result;
    FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Result));
    return Result;
}
}

FString UAshenBridgeLibrary::MaterialStatus(UObject* Asset)
{
    UMaterial* Material = Cast<UMaterial>(Asset);
    FMaterialResource* Resource = Material ? Material->GetMaterialResource(GMaxRHIShaderPlatform) : nullptr;
    auto Report = MakeShared<FJsonObject>();
    Report->SetBoolField(TEXT("available"), Resource != nullptr);
    if (Resource)
    {
        Report->SetBoolField(TEXT("finished"), Resource->IsCompilationFinished());
        TArray<TSharedPtr<FJsonValue>> Errors;
        for (const FString& Error : Resource->GetCompileErrors())
        {
            Errors.Add(MakeShared<FJsonValueString>(Error));
        }
        Report->SetArrayField(TEXT("errors"), Errors);
    }
    return EncodeReport(Report);
}

FString UAshenBridgeLibrary::NiagaraEdit(UObject* Asset, FName Operation, FString Label, float Value, FLinearColor Channels)
{
    UNiagaraSystem* System = Cast<UNiagaraSystem>(Asset);
    if (!System || !System->GetPathName().StartsWith(TEXT("/Game/")) || !FMath::IsFinite(Value))
    {
        return {};
    }
    const bool bRead = Operation == TEXT("read");
    if (!bRead && Operation != TEXT("compile") && System->HasOutstandingCompilationRequests(true))
    {
        return TEXT("{\"error\":\"Compilation pending\"}");
    }
    auto Report = MakeShared<FJsonObject>();
    auto Parameters = MakeShared<FJsonObject>();
    auto Emitters = MakeShared<FJsonObject>();
    auto Renderers = MakeShared<FJsonObject>();
    auto Scripts = MakeShared<FJsonObject>();
    bool bChanged = false;
    auto Visit = [&](FNiagaraParameterStore& Store, UObject* Owner, const FString& Prefix)
    {
        for (const auto& Entry : Store.ReadParameterVariables())
        {
            const FString Key = Prefix + Entry.GetName().ToString();
            const auto& Type = Entry.GetType();
            const FNiagaraVariable Var(Type, Entry.GetName());
            if (Type == FNiagaraTypeDefinition::GetFloatDef() || Type == FNiagaraTypeDefinition::GetIntDef())
            {
                const bool bInteger = Type == FNiagaraTypeDefinition::GetIntDef();
                if (Operation == TEXT("set") && Label == Key && !bChanged)
                {
                    if (bInteger && (FMath::Abs(Value) > 10000000 || FMath::TruncToFloat(Value) != Value))
                    {
                        continue;
                    }
                    System->Modify();
                    Owner->Modify();
                    bChanged = bInteger ? Store.SetParameterValue(int32(Value), Var) : Store.SetParameterValue(Value, Var);
                }
                Parameters->SetNumberField(Key, bInteger ? double(Store.GetParameterValue<int32>(Var)) : double(Store.GetParameterValue<float>(Var)));
            }
            else if (Type == FNiagaraTypeDefinition::GetColorDef() || Type == FNiagaraTypeDefinition::GetVec3Def())
            {
                const bool bColor = Type == FNiagaraTypeDefinition::GetColorDef();
                if (Operation == (bColor ? TEXT("color") : TEXT("vector")) && Label == Key && !bChanged)
                {
                    System->Modify();
                    Owner->Modify();
                    bChanged = bColor ? Store.SetParameterValue(Channels, Var)
                        : Store.SetParameterValue(FVector3f(Channels.R, Channels.G, Channels.B), Var);
                }
                TArray<TSharedPtr<FJsonValue>> Values;
                if (bColor)
                {
                    const auto C = Store.GetParameterValue<FLinearColor>(Var);
                    for (float Channel : {C.R, C.G, C.B, C.A}) Values.Add(MakeShared<FJsonValueNumber>(Channel));
                }
                else
                {
                    const auto V = Store.GetParameterValue<FVector3f>(Var);
                    for (float Channel : {V.X, V.Y, V.Z}) Values.Add(MakeShared<FJsonValueNumber>(Channel));
                }
                Parameters->SetArrayField(Key, Values);
            }
            else if (Prefix.IsEmpty())
            {
                Parameters->SetStringField(Key, Type.GetName());
            }
        }
    };
    Visit(System->GetExposedParameters(), System, FString());
    for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
    {
        const FString Name = Handle.GetName().ToString();
        if (Operation == TEXT("emitter") && Label == Name)
        {
            System->Modify();
            Handle.SetIsEnabled(Value != 0, *System, false);
            bChanged = true;
        }
        Emitters->SetBoolField(Name, Handle.GetIsEnabled());
        FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
        if (!Data) continue;
        for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
        {
            if (!Renderer || !Renderer->IsIn(System)) continue;
            const FString Key = Name + TEXT("/") + Renderer->GetName();
            if (Operation == TEXT("renderer") && Key == Label)
            {
                System->Modify();
                Renderer->Modify();
                Renderer->SetIsEnabled(Value != 0);
                bChanged = true;
            }
            Renderers->SetBoolField(Key, Renderer->GetIsEnabled());
        }
        TArray<UNiagaraScript*> LocalScripts;
        Data->GetScripts(LocalScripts, false);
        for (UNiagaraScript* Script : LocalScripts)
        {
            if (!Script || !Script->IsIn(System)) continue;
            const FString Key = Name + TEXT("/") + Script->GetPathName(System);
            Scripts->SetStringField(Key, UEnum::GetValueAsString(Script->GetLastCompileStatus()));
            Visit(Script->RapidIterationParameters, Script, Key + TEXT("/"));
        }
    }
    if (!bRead && !bChanged && Operation != TEXT("compile"))
    {
        return TEXT("{\"error\":\"Unknown or unsupported target or value\"}");
    }
    if (bChanged) System->PostEditChange();
    if (!bRead) System->RequestCompile(true);
    Report->SetObjectField(TEXT("parameters"), Parameters);
    Report->SetObjectField(TEXT("emitters"), Emitters);
    Report->SetObjectField(TEXT("renderers"), Renderers);
    Report->SetObjectField(TEXT("scripts"), Scripts);
    Report->SetBoolField(TEXT("pending"), System->HasOutstandingCompilationRequests(true));
    Report->SetBoolField(TEXT("ready"), System->IsReadyToRun());
    return EncodeReport(Report);
}
