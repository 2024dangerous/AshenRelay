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

IMPLEMENT_MODULE(FDefaultModuleImpl, AshenMCPBridge)

namespace
{
    struct FAshenViewportCaptureRequest
    {
        TWeakObjectPtr<UWorld> World;
        FViewport* TargetViewport = nullptr;
        FString Filename;
        FDelegateHandle Handle;
        bool bPending = true;
    };

    struct FAshenViewportCaptureSequence
    {
        TWeakObjectPtr<UWorld> World;
        FViewport* TargetViewport = nullptr;
        FString Directory;
        FString Prefix;
        double Interval = 0.15;
        double NextCapture = 0.0;
        int32 MaxFrames = 0;
        int32 FrameIndex = 0;
        FDelegateHandle Handle;
        bool bFinished = false;
    };

    void RemoveViewportRenderedHandler(FDelegateHandle Handle)
    {
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Handle](float)
        {
            UGameViewportClient::OnViewportRendered().Remove(Handle);
            return false;
        }));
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

FString UAshenBridgeLibrary::CaptureViewport(UObject* WorldContext, const FString& Filename)
{
    if (!IsInGameThread() || Filename.IsEmpty())
    {
        return FString();
    }
    UWorld* World = ResolveGameWorld(WorldContext);
    UGameViewportClient* GameViewportClient = World ? World->GetGameViewport() : nullptr;
    FViewport* TargetViewport = GameViewportClient ? GameViewportClient->GetGameViewport() : nullptr;
    if (!World || !TargetViewport)
    {
        return FString();
    }
    TSharedPtr<FAshenViewportCaptureRequest> Request = MakeShared<FAshenViewportCaptureRequest>();
    Request->World = World;
    Request->TargetViewport = TargetViewport;
    Request->Filename = FPaths::ConvertRelativePathToFull(Filename);
    const FString Result = Request->Filename;
    Request->Handle = UGameViewportClient::OnViewportRendered().AddLambda(
        [Request](FViewport* InViewport)
        {
            if (!Request->bPending || InViewport != Request->TargetViewport)
            {
                return;
            }
            Request->bPending = false;
            UWorld* RenderedWorld = Request->World.Get();
            if (RenderedWorld && RenderedWorld->GetGameViewport())
            {
                SaveViewportPixels(InViewport, Request->Filename);
            }
            // Removing a handler while it is broadcasting frees the closure still on the stack, so defer it.
            RemoveViewportRenderedHandler(Request->Handle);
        });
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
    if (!World || !TargetViewport)
    {
        return 0;
    }
    const FString FullDirectory = FPaths::ConvertRelativePathToFull(Directory);
    IFileManager::Get().MakeDirectory(*FullDirectory, true);
    TSharedPtr<FAshenViewportCaptureSequence> Sequence = MakeShared<FAshenViewportCaptureSequence>();
    Sequence->World = World;
    Sequence->TargetViewport = TargetViewport;
    Sequence->Directory = FullDirectory;
    Sequence->Prefix = Prefix;
    Sequence->Interval = FMath::Clamp(static_cast<double>(IntervalSeconds), 0.02, 10.0);
    Sequence->MaxFrames = FMath::Clamp(MaxFrames, 1, 2000);
    Sequence->NextCapture = FPlatformTime::Seconds();
    Sequence->Handle = UGameViewportClient::OnViewportRendered().AddLambda(
        [Sequence](FViewport* InViewport)
        {
            if (Sequence->bFinished || InViewport != Sequence->TargetViewport)
            {
                return;
            }
            UWorld* RenderedWorld = Sequence->World.Get();
            if (!RenderedWorld || !RenderedWorld->GetGameViewport())
            {
                Sequence->bFinished = true;
                RemoveViewportRenderedHandler(Sequence->Handle);
                return;
            }
            const double Now = FPlatformTime::Seconds();
            if (Now < Sequence->NextCapture)
            {
                return;
            }
            Sequence->NextCapture = Now + Sequence->Interval;
            const FString Filename = Sequence->Directory / FString::Printf(TEXT("%s_%04d.png"), *Sequence->Prefix, Sequence->FrameIndex);
            if (SaveViewportPixels(InViewport, Filename))
            {
                ++Sequence->FrameIndex;
            }
            if (Sequence->FrameIndex >= Sequence->MaxFrames)
            {
                Sequence->bFinished = true;
                RemoveViewportRenderedHandler(Sequence->Handle);
            }
        });
    return Sequence->MaxFrames;
}

FString UAshenBridgeLibrary::AuditGraph(UEdGraph* Graph)
{
    if (!IsInGameThread() || !IsValid(Graph))
    {
        return FString();
    }
    return AshenGraphAudit::Inspect(*Graph);
}
