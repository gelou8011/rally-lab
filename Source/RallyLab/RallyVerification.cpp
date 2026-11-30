#include "RallyPlayer.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Runs only with -RallyVerify. Exercise the same transitions, rewards, save system
// and rendering as a normal player. Accelerate simulation between photographed frames.
void ARallyPlayer::Capture(const TCHAR* Name)
{
    if (VerifyDir.IsEmpty()) VerifyDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Verification"));
    IFileManager::Get().MakeDirectory(*VerifyDir, true);
    FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(VerifyDir, Name)), false, false);
}

void ARallyPlayer::VerifyFinish(bool bPassed, const FString& Detail)
{
    const FString Result = FString::Printf(TEXT("%s\n%s\n"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Detail);
    FFileHelper::SaveStringToFile(Result, *FPaths::Combine(VerifyDir, TEXT("result.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    for (int32 I = 0; I < 2; ++I) UGameplayStatics::DeleteGameInSlot(SlotBase + FString::FromInt(I), 0);
    FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 2);
    VerifyPhase = 99;
}

void ARallyPlayer::VerifyFrame()
{
    auto PlayTestStep = [this]()
    {
        const rally::Vec3 Ball = Sim.Ball();
        MoveY(float((Ball.y - Paddle.Y) / 0.27));
        MoveZ(float((Ball.z - Paddle.Z) / 0.20));
        if (Sim.State() == rally::Phase::Incoming && Ball.x <= -152 && Sim.CanHit({Paddle.X, Paddle.Y, Paddle.Z}, Assist()))
        {
            Aim.Y = Target.Y / 71.0;
            Aim.X = (Target.X - 32) / 97.0;
            Swing();
        }
        StepRound(1.f / 120.f);
    };

    // The optional reel samples the live first contract. Five 120 Hz input updates
    // per frame produce 24 distinct frames per second independent of PNG readback.
    if (VerifyPhase == 6)
    {
        constexpr int32 Frames = 8 * 24;
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        if (VerifyIdle >= Frames)
        {
            Capture(TEXT("03-rally.png"));
            VerifyIdle = 0;
            VerifyPhase = 3;
            return;
        }
        for (int32 Substep = 0; Substep < 5; ++Substep)
        {
            const auto Before = Sim.State();
            const auto OldVelocity = Sim.Velocity();
            const int32 TargetsBefore = View.TargetHits;
            PlayTestStep();
            auto Cue = [&](const TCHAR* Name, double Volume, double Pitch)
            {
                const double Seconds = (VerifyIdle * 5 + Substep + 1) / 120.0;
                const FString Line = FString::Printf(TEXT("%.5f,%s,%.3f,%.3f\n"), Seconds, Name, Volume, Pitch);
                FFileHelper::SaveStringToFile(Line, *FPaths::Combine(VerifyDir, TEXT("Frames/audio.csv")),
                    FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
            };
            const auto After = Sim.State();
            if ((Before == rally::Phase::Ready || Before == rally::Phase::Finished) && After == rally::Phase::Incoming)
                Cue(TEXT("Paddle"), .40, 1.17);
            else if (Before == rally::Phase::Incoming && After == rally::Phase::Outgoing)
                Cue(TEXT("Paddle"), .90, 1.07);
            else if (Before == rally::Phase::Outgoing && After == rally::Phase::Incoming)
                Cue(TEXT("Paddle"), .51, 1.22);
            else if (OldVelocity.z < 0 && Sim.Velocity().z > 0 && After == Before)
                Cue(TEXT("Table"), .60, Sim.Ball().x < 0 ? .97 : 1.07);
            if (View.TargetHits > TargetsBefore) Cue(TEXT("Target"), .52, 1.0);
        }
        Capture(*FString::Printf(TEXT("Frames/rally-%04d.png"), VerifyIdle++));
        return;
    }

    // Wait for presentation and asynchronous viewport readback between state changes.
    if (VerifyPhase == 99 || ++VerifyIdle < 12) return;
    if (VerifyPhase == 0)
    {
        if (!Arena || Sounds.Num() != 6 || Sounds.Contains(nullptr))
        {
            VerifyFinish(false, TEXT("Arena or an audio asset was unavailable"));
            return;
        }
        Capture(TEXT("01-welcome.png"));
        VerifyPhase = 1;
        VerifyIdle = 0;
    }
    else if (VerifyPhase == 1)
    {
        Confirm();
        PauseMenu();
        if (View.Screen != ERallyScreen::Paused) { VerifyFinish(false, TEXT("Pause failed")); return; }
        Capture(TEXT("02-pause.png"));
        VerifyPhase = 2;
        VerifyIdle = 0;
    }
    else if (VerifyPhase == 2)
    {
        PauseMenu();
        VerifyPhase = 3;
        if (FParse::Param(FCommandLine::Get(), TEXT("RallyClip")))
        {
            IFileManager::Get().MakeDirectory(*FPaths::Combine(VerifyDir, TEXT("Frames")), true);
            FFileHelper::SaveStringToFile(TEXT(""), *FPaths::Combine(VerifyDir, TEXT("Frames/audio.csv")));
            VerifyPhase = 6;
            VerifyIdle = 0;
        }
    }
    else if (VerifyPhase == 3)
    {
        for (int32 I = 0; I < 80 && View.Screen == ERallyScreen::Playing; ++I)
        {
            PlayTestStep();
            if (VerifyRound == 0 && View.Returns == 2 && !FPaths::FileExists(FPaths::Combine(VerifyDir, TEXT("03-rally.png"))))
            {
                Capture(TEXT("03-rally.png"));
                VerifyIdle = 0;
                break;
            }
        }
        if (View.Screen == ERallyScreen::Results)
        {
            if (!View.bContractWon || Profile.unlocked < FMath::Min(VerifyRound + 1, 2))
            { VerifyFinish(false, FString::Printf(TEXT("Contract %d failed with progress %d"), Active, View.GoalProgress)); return; }
            Capture(*FString::Printf(TEXT("0%d-contract-%d.png"), VerifyRound + 4, VerifyRound + 1));
            VerifyPhase = 4;
            VerifyIdle = 0;
        }
    }
    else if (VerifyPhase == 4)
    {
        if (++VerifyRound < 3) { Confirm(); VerifyPhase = 3; return; }
        Workshop();
        BuyOne(); BuyTwo(); BuyThree();
        Capture(TEXT("07-workshop.png"));
        VerifyPhase = 5;
        VerifyIdle = 0;
    }
    else if (VerifyPhase == 5)
    {
        const int Balance = Profile.credits;
        Profile = rally::LabProgress{};
        LoadProfile();
        if (Profile.medals != 1 || Profile.unlocked != 2 || Profile.highScore <= 0 ||
            Profile.levels[0] != 1 || Profile.levels[1] != 1 || Profile.levels[2] != 1 ||
            Profile.credits != Balance)
        { VerifyFinish(false, TEXT("Save round trip or workshop transaction failed")); return; }
        VerifyFinish(true, FString::Printf(TEXT("Three contracts completed in order. Seven captures requested. ")
            TEXT("Three upgrades purchased, save reloaded, medals=%d, credits=%d, highScore=%d."),
            Profile.medals, Profile.credits, Profile.highScore));
    }
}
