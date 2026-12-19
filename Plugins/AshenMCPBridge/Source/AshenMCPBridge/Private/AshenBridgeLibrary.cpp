#include "AshenBridgeLibrary.h"

#include "AshenGraphAudit.h"
#include "Containers/Ticker.h"
#include "EdGraph/EdGraph.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenMCPBridge, Log, All);

namespace
{
    enum class EAshenViewportCaptureKind : uint8
    {
        Screenshot,
        Sequence
    };

    struct FAshenViewportCaptureState
    {
        EAshenViewportCaptureKind Kind = EAshenViewportCaptureKind::Screenshot;
        TWeakObjectPtr<UWorld> World;
        FViewport* TargetViewport = nullptr;
        FString Filename;
        FString Directory;
        FString Prefix;
        double Interval = 0.15;
        double NextCapture = 0.0;
        int32 MaxFrames = 1;
        int32 FrameIndex = 0;
        FDelegateHandle ViewportHandle;
        FTSTicker::FDelegateHandle UnbindTicker;
        bool bActive = true;
    };

    TArray<TSharedPtr<FAshenViewportCaptureState>> GActiveCaptures;
    TArray<TSharedPtr<FAshenViewportCaptureState>> GPendingUnbinds;
    FDelegateHandle GWorldCleanupHandle;

    bool SaveViewportPixels(FViewport* InViewport, const FString& Filename);
    UWorld* ResolveGameWorld(UObject* WorldContext);

    const TCHAR* CaptureKindName(EAshenViewportCaptureKind Kind)
    {
        return Kind == EAshenViewportCaptureKind::Screenshot ? TEXT("screenshot") : TEXT("sequence");
    }

    void LogCaptureCounts(const TCHAR* Event, const FAshenViewportCaptureState& State, const TCHAR* Reason)
    {
        int32 Requests = 0;
        int32 Sequences = 0;
        for (const TSharedPtr<FAshenViewportCaptureState>& Entry : GActiveCaptures)
        {
            if (!Entry.IsValid() || !Entry->bActive)
            {
                continue;
            }
            if (Entry->Kind == EAshenViewportCaptureKind::Screenshot)
            {
                ++Requests;
            }
            else
            {
                ++Sequences;
            }
        }
        const FString WorldPath = State.World.IsValid() ? State.World->GetPathName() : FString(TEXT("None"));
        const int32 Pending = GPendingUnbinds.Num();
        UE_LOG(LogAshenMCPBridge, Log,
            TEXT("[AshenCapture] Event=%s Kind=%s Reason=%s World=%s Viewport=%p Prefix=%s FrameIndex=%d MaxFrames=%d ActiveRequests=%d ActiveSequences=%d PendingUnbinds=%d BoundHandlers=%d"),
            Event, CaptureKindName(State.Kind), Reason ? Reason : TEXT(""), *WorldPath, State.TargetViewport,
            *State.Prefix, State.FrameIndex, State.MaxFrames, Requests, Sequences, Pending, Requests + Sequences + Pending);
    }

    void UnbindViewportHandler(const TSharedPtr<FAshenViewportCaptureState>& State)
    {
        if (State.IsValid() && State->ViewportHandle.IsValid())
        {
            const FDelegateHandle Handle = State->ViewportHandle;
            State->ViewportHandle.Reset();
            UGameViewportClient::OnViewportRendered().Remove(Handle);
        }
    }

    void CancelPendingUnbind(const TSharedPtr<FAshenViewportCaptureState>& State, const TCHAR* Reason)
    {
        if (!State.IsValid())
        {
            return;
        }
        if (State->UnbindTicker.IsValid())
        {
            FTSTicker::GetCoreTicker().RemoveTicker(State->UnbindTicker);
            State->UnbindTicker.Reset();
        }
        GPendingUnbinds.Remove(State);
        if (State->ViewportHandle.IsValid())
        {
            UnbindViewportHandler(State);
            LogCaptureCounts(TEXT("unbind"), *State, Reason);
        }
    }

    void ReleaseCapture(const TSharedPtr<FAshenViewportCaptureState>& State, const TCHAR* Reason, bool bDeferUnbind)
    {
        if (!State.IsValid() || !State->bActive)
        {
            return;
        }
        State->bActive = false;
        GActiveCaptures.Remove(State);
        if (State->ViewportHandle.IsValid())
        {
            if (bDeferUnbind)
            {
                GPendingUnbinds.Add(State);
                State->UnbindTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
                    [State](float)
                    {
                        GPendingUnbinds.Remove(State);
                        State->UnbindTicker.Reset();
                        UnbindViewportHandler(State);
                        LogCaptureCounts(TEXT("unbind"), *State, TEXT("deferred"));
                        return false;
                    }));
            }
            else
            {
                UnbindViewportHandler(State);
            }
        }
        LogCaptureCounts(TEXT("release"), *State, Reason);
    }

    void HandleViewportRendered(const TSharedPtr<FAshenViewportCaptureState>& State, FViewport* InViewport)
    {
        if (!State.IsValid() || !State->bActive || InViewport != State->TargetViewport)
        {
            return;
        }
        UWorld* World = State->World.Get();
        UGameViewportClient* GameViewportClient = (World && !World->bIsTearingDown) ? World->GetGameViewport() : nullptr;
        if (!World || !GameViewportClient || GameViewportClient->GetGameViewport() != InViewport)
        {
            ReleaseCapture(State, TEXT("world_or_viewport_invalid"), true);
            return;
        }
        if (State->Kind == EAshenViewportCaptureKind::Screenshot)
        {
            SaveViewportPixels(InViewport, State->Filename);
            ReleaseCapture(State, TEXT("rendered"), true);
            return;
        }
        const double Now = FPlatformTime::Seconds();
        if (Now < State->NextCapture)
        {
            return;
        }
        State->NextCapture = Now + State->Interval;
        const FString Filename = State->Directory / FString::Printf(TEXT("%s_%04d.png"), *State->Prefix, State->FrameIndex);
        if (SaveViewportPixels(InViewport, Filename))
        {
            ++State->FrameIndex;
        }
        if (State->FrameIndex >= State->MaxFrames)
        {
            ReleaseCapture(State, TEXT("completed"), true);
        }
    }

    void RegisterCapture(const TSharedPtr<FAshenViewportCaptureState>& State)
    {
        GActiveCaptures.Add(State);
        State->ViewportHandle = UGameViewportClient::OnViewportRendered().AddLambda(
            [State](FViewport* InViewport)
            {
                HandleViewportRendered(State, InViewport);
            });
        LogCaptureCounts(TEXT("register"), *State, TEXT("requested"));
    }

    void CancelPendingUnbindsForWorld(UWorld* World, const TCHAR* Reason)
    {
        const TArray<TSharedPtr<FAshenViewportCaptureState>> Pending = GPendingUnbinds;
        for (const TSharedPtr<FAshenViewportCaptureState>& State : Pending)
        {
            if (State.IsValid() && (!World || !State->World.IsValid() || State->World.Get() == World))
            {
                CancelPendingUnbind(State, Reason);
            }
        }
    }

    void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
    {
        const TArray<TSharedPtr<FAshenViewportCaptureState>> Active = GActiveCaptures;
        for (const TSharedPtr<FAshenViewportCaptureState>& State : Active)
        {
            if (State.IsValid() && (!State->World.IsValid() || State->World.Get() == World))
            {
                ReleaseCapture(State, TEXT("world_cleanup"), false);
            }
        }
        CancelPendingUnbindsForWorld(World, TEXT("world_cleanup"));
    }

    void ShutdownCaptures()
    {
        const TArray<TSharedPtr<FAshenViewportCaptureState>> Pending = GPendingUnbinds;
        for (const TSharedPtr<FAshenViewportCaptureState>& State : Pending)
        {
            CancelPendingUnbind(State, TEXT("module_shutdown"));
        }
        const TArray<TSharedPtr<FAshenViewportCaptureState>> Active = GActiveCaptures;
        for (const TSharedPtr<FAshenViewportCaptureState>& State : Active)
        {
            ReleaseCapture(State, TEXT("module_shutdown"), false);
        }
    }

    bool SaveViewportPixels(FViewport* InViewport, const FString& Filename)
    {
        TArray<FColor> Bitmap;
        const FIntPoint Size = InViewport->GetSizeXY();
        if (Size.X <= 0 || Size.Y <= 0 || !InViewport->ReadPixels(Bitmap) || Bitmap.Num() < Size.X * Size.Y)
        {
            return false;
        }
        for (FColor& Pixel : Bitmap)
        {
            Pixel.A = 255;
        }
        const FImageView Image(Bitmap.GetData(), Size.X, Size.Y);
        return FImageUtils::SaveImageByExtension(*Filename, Image);
    }

    UWorld* ResolveGameWorld(UObject* WorldContext)
    {
        if (!WorldContext)
        {
            return nullptr;
        }
        UWorld* World = Cast<UWorld>(WorldContext);
        if (!World)
        {
            World = WorldContext->GetWorld();
        }
        return World && World->IsGameWorld() ? World : nullptr;
    }
}

class FAshenMCPBridgeModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        GWorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddLambda(
            [](UWorld* World, bool bSessionEnded, bool bCleanupResources)
            {
                HandleWorldCleanup(World, bSessionEnded, bCleanupResources);
            });
        UE_LOG(LogAshenMCPBridge, Log,
            TEXT("[AshenCapture] Event=module_start ActiveRequests=0 ActiveSequences=0 PendingUnbinds=0 BoundHandlers=0"));
    }

    virtual void ShutdownModule() override
    {
        if (GWorldCleanupHandle.IsValid())
        {
            FWorldDelegates::OnWorldCleanup.Remove(GWorldCleanupHandle);
            GWorldCleanupHandle.Reset();
        }
        ShutdownCaptures();
        UE_LOG(LogAshenMCPBridge, Log,
            TEXT("[AshenCapture] Event=module_shutdown ActiveRequests=0 ActiveSequences=0 PendingUnbinds=0 BoundHandlers=0"));
    }
};

IMPLEMENT_MODULE(FAshenMCPBridgeModule, AshenMCPBridge)

FString UAshenBridgeLibrary::CaptureViewport(UObject* WorldContext, const FString& Filename)
{
    if (!IsInGameThread() || Filename.IsEmpty())
    {
        return FString();
    }
    UWorld* World = ResolveGameWorld(WorldContext);
    UGameViewportClient* GameViewportClient = World ? World->GetGameViewport() : nullptr;
    FViewport* TargetViewport = GameViewportClient ? GameViewportClient->GetGameViewport() : nullptr;
    if (!World || World->bIsTearingDown || !TargetViewport)
    {
        return FString();
    }
    TSharedPtr<FAshenViewportCaptureState> State = MakeShared<FAshenViewportCaptureState>();
    State->Kind = EAshenViewportCaptureKind::Screenshot;
    State->World = World;
    State->TargetViewport = TargetViewport;
    State->Filename = FPaths::ConvertRelativePathToFull(Filename);
    State->MaxFrames = 1;
    const FString Result = State->Filename;
    RegisterCapture(State);
    return Result;
}

int32 UAshenBridgeLibrary::CaptureViewportSequence(UObject* WorldContext, const FString& Directory, const FString& Prefix, float IntervalSeconds, int32 MaxFrames)
{
    if (!IsInGameThread() || Directory.IsEmpty() || Prefix.IsEmpty() || MaxFrames <= 0)
    {
        return 0;
    }
    UWorld* World = ResolveGameWorld(WorldContext);
    UGameViewportClient* GameViewportClient = World ? World->GetGameViewport() : nullptr;
    FViewport* TargetViewport = GameViewportClient ? GameViewportClient->GetGameViewport() : nullptr;
    if (!World || World->bIsTearingDown || !TargetViewport)
    {
        return 0;
    }
    const FString FullDirectory = FPaths::ConvertRelativePathToFull(Directory);
    IFileManager::Get().MakeDirectory(*FullDirectory, true);
    TSharedPtr<FAshenViewportCaptureState> State = MakeShared<FAshenViewportCaptureState>();
    State->Kind = EAshenViewportCaptureKind::Sequence;
    State->World = World;
    State->TargetViewport = TargetViewport;
    State->Directory = FullDirectory;
    State->Prefix = Prefix;
    State->Interval = FMath::Clamp(static_cast<double>(IntervalSeconds), 0.02, 10.0);
    State->MaxFrames = FMath::Clamp(MaxFrames, 1, 2000);
    State->NextCapture = FPlatformTime::Seconds();
    RegisterCapture(State);
    return State->MaxFrames;
}

FString UAshenBridgeLibrary::AuditGraph(UEdGraph* Graph)
{
    if (!IsInGameThread() || !IsValid(Graph))
    {
        return FString();
    }
    return AshenGraphAudit::Inspect(*Graph);
}
