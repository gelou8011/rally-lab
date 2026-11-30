#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RallyHUD.generated.h"

enum class ERallyScreen : uint8
{
    Welcome,
    Playing,
    Workshop,
    Results,
    Paused
};

struct FRallyUpgradeView
{
    FString Name;
    FString Effect;
    int32 Level = 0;
    int32 Cost = 0;
    bool bMaxed = false;
};

struct FRallyHUDView
{
    ERallyScreen Screen = ERallyScreen::Welcome;
    FString Contract;
    FString Objective;
    FString DrillName;
    FString Feedback;
    FString SwingHint;
    FString ResumeHint;
    TArray<FRallyUpgradeView> Upgrades;
    int32 Score = 0;
    int32 Combo = 0;
    int32 BestCombo = 0;
    int32 Credits = 0;
    int32 Returns = 0;
    int32 Goal = 0;
    int32 GoalProgress = 0;
    int32 TargetHits = 0;
    int32 SessionEarned = 0;
    int32 ContractTier = 0;
    float TimeLeft = 60.f;
    float Timing01 = 0.f;
    FVector AimWorld = FVector::ZeroVector;
    FVector LandingWorld = FVector::ZeroVector;
    bool bShowAim = false;
    bool bShowLanding = false;
    bool bContractWon = false;
    bool bCanSelectDrill = true;
    bool bInHitWindow = false;
};

UCLASS()
class RALLYLAB_API ARallyHUD : public AHUD
{
    GENERATED_BODY()

public:
    void SetView(const FRallyHUDView& InView) { View = InView; }
    virtual void DrawHUD() override;

private:
    FRallyHUDView View;
};
