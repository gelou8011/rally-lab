#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Domain/LabProgress.h"
#include "Domain/RallySim.h"
#include "RallyHUD.h"
#include "RallyPlayer.generated.h"

class ARallyArena;
class USoundBase;
class UCameraComponent;

UCLASS()
class ARallyPlayer : public APawn
{
    GENERATED_BODY()
public:
    ARallyPlayer();
    virtual void BeginPlay() override;
    virtual void PawnClientRestart() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

private:
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<ARallyArena> Arena;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> Sounds;
    rally::RallySim Sim;
    rally::LabProgress Profile;
    FRallyHUDView View;
    ERallyScreen WorkshopReturn = ERallyScreen::Welcome;
    FVector Paddle = FVector(-154, 0, 102);
    FVector2D Target = FVector2D(83, 0);
    FVector2D Aim = FVector2D(0.51, 0);
    int32 Selected = 0;
    int32 Active = 0;
    int32 TargetIndex = 0;
    float FeedDelay = 0;
    float SwingTime = 0;
    float FeedbackTime = 0;
    float LandingTime = 0;
    float SaveRetry = 0;
    float TimeTick = 0;
    bool bTopspin = false;
    bool bDirty = false;
    int64 Revision = 0;
    FString SlotBase = TEXT("RallyLabProfile");

    void Confirm();
    void PauseMenu();
    void Workshop();
    void Previous();
    void Next();
    void SelectContract(int Direction);
    void BuyOne();
    void BuyTwo();
    void BuyThree();
    void Buy(int Slot);
    void Quit();
    void Swing();
    void ChangeSpin();
    void MoveY(float Distance);
    void MoveZ(float Distance);
    void StartRound();
    void EndRound();
    void StepRound(float Dt);
    void ProcessEvents();
    void NextTarget();
    void UpdatePresentation();
    void UpdateWorkshop();
    void Feedback(const FString& Message, float Seconds);
    void Sound(int32 Index, float Volume = 0.65f, float Pitch = 1.0f);
    void LoadProfile();
    void SaveProfile();
    bool IsTraining() const;
    double Assist() const;
    float Radius() const;

    // Explicit opt-in verification uses its own save slots and the live input handlers.
    bool bVerify = false;
    int32 VerifyPhase = 0;
    int32 VerifyRound = 0;
    int32 VerifyIdle = 0;
    FString VerifyDir;
    FString InputCaptureDir;
    int32 InputCaptureScreen = -1;
    int32 InputCaptureFrames = 0;
    int32 InputCaptureCount = 0;
    bool bCapturedHitWindow = false;
    void TraceInput(const TCHAR* Event) const;
    void VerifyFrame();
    void Capture(const TCHAR* Name);
    void VerifyFinish(bool bPassed, const FString& Detail);
};
