#include "RallyPlayer.h"
#include "RallyArena.h"
#include "RallyProfile.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const TCHAR* const Contracts[] = {TEXT("基础对拉"), TEXT("落点校准"), TEXT("连续对抗")};
const TCHAR* const Objectives[] = {TEXT("累计回球上台 6 次"), TEXT("打中琥珀色落区 3 次"), TEXT("同一回合连续回球 5 次")};
constexpr int Goals[] = {6, 3, 5};
constexpr float SimRates[] = {0.73f, 0.85f, 0.96f};
constexpr float SwingDuration = 0.23f;
constexpr float RoundLength = 60.f;
enum ESound { PaddleSound, TableSound, NetSound, TargetSound, BuySound, BellSound };
FVector WorldPoint(const rally::Vec3& P) { return FVector(P.x, P.y, P.z); }
int64 Now() { return FDateTime::UtcNow().ToUnixTimestamp(); }
}

ARallyPlayer::ARallyPlayer()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPerson"));
    Camera->SetupAttachment(RootComponent);
    Camera->SetFieldOfView(77);
    Camera->SetRelativeLocation(FVector(-273, 0, 161));
    Camera->SetRelativeRotation(FRotator(-16.4, 0, 0));
    // Lock exposure to the hall lighting so the ball keeps the same contrast
    // as it travels between the far table and the player's racket.
    Camera->PostProcessSettings.bOverride_AutoExposureMethod = true;
    Camera->PostProcessSettings.AutoExposureMethod = AEM_Manual;
    Camera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Camera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
    Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
    Camera->PostProcessSettings.AutoExposureBias = -9.8f;
    const TCHAR* const Names[] = {TEXT("Paddle"), TEXT("Table"), TEXT("Net"), TEXT("Target"), TEXT("Buy"), TEXT("Bell")};
    for (const TCHAR* Name : Names)
    {
        const FString Path = FString::Printf(TEXT("/Game/Audio/%s.%s"), Name, Name);
        ConstructorHelpers::FObjectFinder<USoundBase> Finder(*Path);
        Sounds.Add(Finder.Object);
    }
}

void ARallyPlayer::BeginPlay()
{
    Super::BeginPlay();
    SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
    Arena = GetWorld()->SpawnActor<ARallyArena>();
    bVerify = FParse::Param(FCommandLine::Get(), TEXT("RallyVerify"));
    FParse::Value(FCommandLine::Get(), TEXT("RallyInputCapture="), InputCaptureDir);
    if (bVerify)
    {
        SlotBase = TEXT("RallyLabTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FParse::Value(FCommandLine::Get(), TEXT("RallyReportDir="), VerifyDir);
    }
    LoadProfile();
    const int32 Offline = Profile.Collect(Now());
    if (Offline > 0)
    {
        Feedback(FString::Printf(TEXT("离线陪练收入 +%d 币"), Offline), 9);
        SaveProfile();
    }
    Active = Selected;
    UpdatePresentation();
}

void ARallyPlayer::PawnClientRestart()
{
    Super::PawnClientRestart();
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
        PC->SetViewTarget(this);
    }
}

void ARallyPlayer::EndPlay(const EEndPlayReason::Type Reason)
{
    if (!bVerify && (bDirty || Profile.levels[2] > 0))
    {
        Profile.Collect(Now());
        SaveProfile();
    }
    Super::EndPlay(Reason);
}

void ARallyPlayer::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxisKey(EKeys::MouseX, this, &ARallyPlayer::MoveY);
    Input->BindAxisKey(EKeys::MouseY, this, &ARallyPlayer::MoveZ);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARallyPlayer::Swing);
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARallyPlayer::ChangeSpin);
    Input->BindKey(EKeys::Enter, IE_Pressed, this, &ARallyPlayer::Confirm);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &ARallyPlayer::Workshop);
    Input->BindKey(EKeys::P, IE_Pressed, this, &ARallyPlayer::PauseMenu);
    Input->BindKey(EKeys::Escape, IE_Pressed, this, &ARallyPlayer::PauseMenu);
    Input->BindKey(EKeys::Q, IE_Pressed, this, &ARallyPlayer::Previous);
    Input->BindKey(EKeys::E, IE_Pressed, this, &ARallyPlayer::Next);
    Input->BindKey(EKeys::One, IE_Pressed, this, &ARallyPlayer::BuyOne);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARallyPlayer::BuyTwo);
    Input->BindKey(EKeys::Three, IE_Pressed, this, &ARallyPlayer::BuyThree);
    Input->BindKey(EKeys::X, IE_Pressed, this, &ARallyPlayer::Quit);
}

void ARallyPlayer::Confirm()
{
    if (View.Screen == ERallyScreen::Welcome || View.Screen == ERallyScreen::Results) StartRound();
    else if (View.Screen == ERallyScreen::Paused) PauseMenu();
}

void ARallyPlayer::PauseMenu()
{
    if (View.Screen == ERallyScreen::Playing) View.Screen = ERallyScreen::Paused;
    else if (View.Screen == ERallyScreen::Paused) View.Screen = ERallyScreen::Playing;
    else if (View.Screen == ERallyScreen::Workshop) Workshop();
}

void ARallyPlayer::Workshop()
{
    if (View.Screen == ERallyScreen::Workshop)
    {
        View.Screen = WorkshopReturn;
        Feedback(TEXT(""), 0);
        return;
    }
    WorkshopReturn = View.Screen;
    View.Screen = ERallyScreen::Workshop;
    View.ResumeHint = IsTraining() ? TEXT("训练计时已暂停") : TEXT("购买后自动保存");
    Feedback(TEXT(""), 0);
    UpdateWorkshop();
}

bool ARallyPlayer::IsTraining() const
{
    const ERallyScreen Context = View.Screen == ERallyScreen::Workshop ? WorkshopReturn : View.Screen;
    return Context == ERallyScreen::Playing || Context == ERallyScreen::Paused;
}

void ARallyPlayer::Previous() { SelectContract(-1); }
void ARallyPlayer::Next() { SelectContract(1); }
void ARallyPlayer::SelectContract(int Direction)
{
    if (IsTraining()) return;
    if (Profile.unlocked == 0)
    {
        Feedback(TEXT("完成基础对拉解锁下一份合同"), 3);
        return;
    }
    const int Count = Profile.unlocked + 1;
    Selected = (Selected + Count + Direction) % Count;
    SaveProfile();
}

void ARallyPlayer::BuyOne() { Buy(0); }
void ARallyPlayer::BuyTwo() { Buy(1); }
void ARallyPlayer::BuyThree() { Buy(2); }
void ARallyPlayer::Buy(int Slot)
{
    if (View.Screen != ERallyScreen::Workshop) return;
    if (Profile.Buy(Slot, Now()))
    {
        Sound(BuySound);
        Feedback(FString::Printf(TEXT("升级完成  ·  LV %d / 5"), Profile.levels[Slot]), 3);
        SaveProfile();
    }
    else Feedback(Profile.levels[Slot] >= 5 ? TEXT("设备已满级") : TEXT("训练币不足"), 2);
    UpdateWorkshop();
}

void ARallyPlayer::Quit()
{
    if (View.Screen == ERallyScreen::Playing) return;
    if (!bVerify) SaveProfile();
    UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(Controller), EQuitPreference::Quit, false);
}

double ARallyPlayer::Assist() const { return 3.0 + Profile.levels[0] * 3.0; }
float ARallyPlayer::Radius() const { return Active == 1 ? 22.0f : 19.0f; }

void ARallyPlayer::Swing()
{
    if (View.Screen != ERallyScreen::Playing || SwingTime > 0 || Sim.State() != rally::Phase::Incoming) return;
    SwingTime = SwingDuration;
    if (!Sim.Swing({Paddle.X, Paddle.Y, Paddle.Z}, Aim.Y, Aim.X,
        bTopspin ? 0.68 : 0.48, bTopspin ? 0.88 : 0.03, Assist()))
    {
        Feedback(Sim.Ball().x > -115 ? TEXT("稍早了  ·  等球在己方弹起") : TEXT("移拍对准来球"), 0.62f);
    }
    ProcessEvents();
}

void ARallyPlayer::ChangeSpin()
{
    if (View.Screen == ERallyScreen::Playing) bTopspin = !bTopspin;
}
void ARallyPlayer::MoveY(float Distance)
{
    if (View.Screen != ERallyScreen::Playing || Distance == 0) return;
    const double Before = Paddle.Y;
    Paddle.Y = FMath::Clamp(Paddle.Y + Distance * 0.27, -98., 98.);
    if (Paddle.Y != Before) TraceInput(TEXT("axis-y"));
}
void ARallyPlayer::MoveZ(float Distance)
{
    if (View.Screen != ERallyScreen::Playing || Distance == 0) return;
    const double Before = Paddle.Z;
    Paddle.Z = FMath::Clamp(Paddle.Z + Distance * 0.20, 78., 154.);
    if (Paddle.Z != Before) TraceInput(TEXT("axis-z"));
}

void ARallyPlayer::StartRound()
{
    Active = Selected;
    View = FRallyHUDView{};
    View.Screen = ERallyScreen::Playing;
    View.TimeLeft = RoundLength;
    Paddle = FVector(-154, 0, 102);
    Aim = FVector2D(0.51, 0);
    Sim.Reset(bVerify ? 9021 + Active : FMath::Rand());
    TargetIndex = 0;
    NextTarget();
    SwingTime = LandingTime = 0;
    FeedDelay = 1.1f;
    Feedback(Objectives[Active], 2.0f);
    Sound(BellSound, 0.4f);
}

void ARallyPlayer::NextTarget()
{
    static const FVector2D Sequence[] = {{84, 0}, {102, -36}, {66, 39}, {108, 23}, {69, -40}, {91, 12}};
    Target = Sequence[TargetIndex % UE_ARRAY_COUNT(Sequence)];
    ++TargetIndex;
}

void ARallyPlayer::EndRound()
{
    View.bContractWon = View.GoalProgress >= Goals[Active];
    View.SessionEarned += Profile.Finish(Active, View.bContractWon, View.Score);
    if (View.bContractWon) Selected = FMath::Min(2, Active + 1);
    View.Screen = ERallyScreen::Results;
    Feedback(TEXT(""), 0);
    SaveProfile();
    Sound(BellSound);
}

void ARallyPlayer::StepRound(float Dt)
{
    Dt = FMath::Min(View.TimeLeft, Dt);
    View.TimeLeft = FMath::Max(0.f, View.TimeLeft - Dt);
    SwingTime = FMath::Max(0.f, SwingTime - Dt);
    LandingTime = FMath::Max(0.f, LandingTime - Dt);
    if (Sim.State() == rally::Phase::Ready || Sim.State() == rally::Phase::Finished)
    {
        FeedDelay -= Dt;
        if (FeedDelay <= 0) Sim.Serve(Active);
    }
    Sim.Update(Dt * SimRates[Active]);
    ProcessEvents();
    if (View.TimeLeft <= 0) EndRound();
}

void ARallyPlayer::ProcessEvents()
{
    rally::Event E{};
    while (Sim.PollEvent(E))
    {
        const FVector Pos = WorldPoint(E.position);
        switch (E.kind)
        {
        case rally::Kind::Serve:
            View.Combo = 0;
            Sound(PaddleSound, 0.40f, 1.17f);
            break;
        case rally::Kind::PlayerHit:
            TraceInput(TEXT("paddle-contact"));
            Feedback(E.quality >= 0.75 ? TEXT("甜点击球") : TEXT("触球"), 0.52f);
            Sound(PaddleSound, 0.9f, 0.97f + 0.10f * E.quality);
            break;
        case rally::Kind::RobotHit: Sound(PaddleSound, 0.51f, 1.22f); break;
        case rally::Kind::TableBounce:
            Sound(TableSound, 0.60f, Pos.X < 0 ? 0.97f : 1.07f);
            break;
        case rally::Kind::Net: Sound(NetSound); break;
        case rally::Kind::LegalReturn:
        {
            TraceInput(TEXT("legal-return"));
            View.Combo = E.rally;
            View.BestCombo = FMath::Max(View.BestCombo, View.Combo);
            ++View.Returns;
            const bool OnTarget = FVector2D::Distance(FVector2D(Pos.X, Pos.Y), Target) <= Radius();
            if (OnTarget)
            {
                ++View.TargetHits;
                Sound(TargetSound, 0.52f);
                NextTarget();
            }
            if (Arena) Arena->Impact(Pos, OnTarget);
            const int32 Coins = Profile.Award(3 + Active + Profile.levels[1] + (OnTarget ? 3 : 0));
            View.SessionEarned += Coins;
            View.Score += 80 + FMath::RoundToInt(40 * E.quality) + FMath::Min(10, E.rally) * 10 + (OnTarget ? 60 : 0);
            View.GoalProgress = Active == 0 ? View.Returns : Active == 1 ? View.TargetHits : View.BestCombo;
            View.LandingWorld = Pos;
            LandingTime = 0.72f;
            Feedback(FString::Printf(TEXT("%s  +%d 币"), OnTarget ? TEXT("命中落区") : TEXT("回球上台"), Coins), 0.78f);
            bDirty = true;
            break;
        }
        case rally::Kind::PlayerWin:
            Feedback(TEXT("制胜球  ·  准备接发"), 1.0f);
            FeedDelay = 1.05f;
            break;
        case rally::Kind::PlayerMiss:
            View.Combo = 0;
            Feedback(TEXT("失分  ·  准备接下一球"), 0.9f);
            FeedDelay = 1.05f;
            break;
        }
    }
}

void ARallyPlayer::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    FeedbackTime -= DeltaSeconds;
    if (FeedbackTime <= 0) View.Feedback.Reset();
    // Deliberately pause the action through long stalls so a lost frame cannot cost a rally.
    const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.12f);
    if (View.Screen == ERallyScreen::Playing && !bVerify)
    {
        if (APlayerController* PC = Cast<APlayerController>(Controller))
        {
            const int Across = int(PC->IsInputKeyDown(EKeys::D)) - int(PC->IsInputKeyDown(EKeys::A));
            const int Deep = int(PC->IsInputKeyDown(EKeys::W)) - int(PC->IsInputKeyDown(EKeys::S));
            Aim.Y = FMath::Clamp(Aim.Y + Across * Dt * 1.45, -1.0, 1.0);
            Aim.X = FMath::Clamp(Aim.X + Deep * Dt * 1.03, 0.0, 1.0);
        }
        StepRound(Dt);
    }
    TimeTick += DeltaSeconds;
    if (TimeTick >= 1)
    {
        TimeTick = 0;
        if (Profile.Collect(Now()) > 0) bDirty = true;
    }
    SaveRetry -= DeltaSeconds;
    if (bDirty && SaveRetry <= 0) SaveProfile();
    if (bVerify) VerifyFrame();
    UpdatePresentation();
    if (!InputCaptureDir.IsEmpty())
    {
        if (View.bInHitWindow && !bCapturedHitWindow) TraceInput(TEXT("swing-cue"));
        bCapturedHitWindow = View.bInHitWindow;
        const int32 Screen = static_cast<int32>(View.Screen);
        if (InputCaptureScreen != Screen) { InputCaptureScreen = Screen; InputCaptureFrames = 0; }
        if (++InputCaptureFrames == 5)
        {
            const TCHAR* const Names[] = {TEXT("welcome"), TEXT("playing"), TEXT("workshop"), TEXT("results"), TEXT("paused")};
            IFileManager::Get().MakeDirectory(*InputCaptureDir, true);
            const FString Name = FString::Printf(TEXT("%02d-%s.png"), ++InputCaptureCount, Names[Screen]);
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(InputCaptureDir, Name), false, false);
        }
    }
}

void ARallyPlayer::TraceInput(const TCHAR* Event) const
{
    if (InputCaptureDir.IsEmpty() || bVerify) return;
    FFileHelper::SaveStringToFile(FString(Event) + LINE_TERMINATOR,
        *FPaths::Combine(InputCaptureDir, TEXT("input-events.txt")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void ARallyPlayer::UpdateWorkshop()
{
    View.Upgrades.Reset(3);
    const TCHAR* const Names[] = {TEXT("甜区胶皮"), TEXT("回球分析仪"), TEXT("自动陪练台")};
    const TCHAR* const Effects[] = {TEXT("每级扩大 3 cm 有效触球范围"), TEXT("每次有效回球，每级多得 1 币"), TEXT("每 12 秒每级产 1 币，离线上限 30 分钟")};
    for (int32 I = 0; I < 3; ++I)
        View.Upgrades.Add({Names[I], Effects[I], Profile.levels[I], Profile.Price(I), Profile.levels[I] >= 5});
}

void ARallyPlayer::UpdatePresentation()
{
    const bool Playing = View.Screen == ERallyScreen::Playing;
    const bool BallLive = Sim.State() == rally::Phase::Incoming || Sim.State() == rally::Phase::Outgoing;
    const bool InSession = IsTraining();
    const bool UseActive = InSession || View.Screen == ERallyScreen::Results;
    const int DisplayTier = UseActive ? Active : Selected;
    View.ContractTier = DisplayTier;
    View.Contract = Contracts[DisplayTier];
    View.DrillName = FString::Printf(TEXT("%02d  %s"), Selected + 1, Contracts[Selected]);
    View.Goal = Goals[DisplayTier];
    View.Objective = Objectives[DisplayTier];
    View.bCanSelectDrill = !InSession;
    View.Credits = Profile.credits;
    View.SwingHint = bTopspin ? TEXT("上旋快攻") : TEXT("平击对拉");
    View.AimWorld = FVector(32 + Aim.X * 97 + (bTopspin ? 2.7 : -0.3), Aim.Y * 71, 77.6);
    View.bShowAim = Playing;
    View.bShowLanding = Playing && LandingTime > 0;
    View.bInHitWindow = Playing && SwingTime <= 0 && Sim.CanHit({Paddle.X, Paddle.Y, Paddle.Z}, Assist());
    View.Timing01 = Sim.State() == rally::Phase::Incoming ?
        FMath::Clamp(1.0 - FMath::Abs(Sim.Ball().x - Paddle.X) / 130.0, 0.0, 1.0) : 0.0;
    if (View.Screen == ERallyScreen::Welcome && View.Feedback.IsEmpty())
        View.Feedback = FString::Printf(TEXT("个人纪录 %d 分  ·  精英奖章 %d"), Profile.highScore, Profile.medals);
    if (View.Screen == ERallyScreen::Results)
        View.ResumeHint = FString::Printf(TEXT("个人纪录 %d  ·  奖章 %d"), Profile.highScore, Profile.medals);
    if (Arena)
    {
        const float Stroke = FMath::Sin(PI * SwingTime / SwingDuration);
        const FVector DisplayPaddle = InSession ? Paddle : FVector(-146, 33, 100);
        Arena->Present(WorldPoint(Sim.Ball()), InSession && BallLive, DisplayPaddle, Stroke,
            WorldPoint(Sim.Robot()), Target, Radius(), InSession, View.bInHitWindow);
    }
    Camera->SetRelativeLocation(FVector(-273, InSession ? Paddle.Y * 0.08 : 0., 161));
    if (APlayerController* PC = Cast<APlayerController>(Controller))
        if (ARallyHUD* HUD = Cast<ARallyHUD>(PC->GetHUD())) HUD->SetView(View);
}

void ARallyPlayer::LoadProfile()
{
    URallyProfile* Latest = nullptr;
    for (int32 N = 0; N < 2; ++N)
    {
        const FString Slot = SlotBase + FString::FromInt(N);
        if (!UGameplayStatics::DoesSaveGameExist(Slot, 0)) continue;
        URallyProfile* Data = Cast<URallyProfile>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
        if (Data && Data->Version == 1 && Data->Levels.Num() == 3 && Data->Revision > 0 &&
            (!Latest || Data->Revision > Latest->Revision)) Latest = Data;
    }
    if (!Latest) return;
    Revision = Latest->Revision;
    Profile.credits = Latest->Credits;
    for (int I = 0; I < 3; ++I) Profile.levels[I] = Latest->Levels[I];
    Profile.unlocked = Latest->Unlocked;
    Profile.medals = Latest->Medals;
    Profile.highScore = Latest->HighScore;
    Profile.paidThrough = Latest->PaidThrough;
    Profile.Normalize();
    Selected = FMath::Clamp(Latest->Selected, 0, Profile.unlocked);
}

void ARallyPlayer::SaveProfile()
{
    URallyProfile* Data = CastChecked<URallyProfile>(UGameplayStatics::CreateSaveGameObject(URallyProfile::StaticClass()));
    Data->Credits = Profile.credits;
    Data->Levels.Append(Profile.levels, 3);
    Data->Unlocked = Profile.unlocked;
    Data->Medals = Profile.medals;
    Data->HighScore = Profile.highScore;
    Data->PaidThrough = Profile.paidThrough;
    Data->Selected = Selected;
    Data->Revision = Revision + 1;
    const FString Slot = SlotBase + FString::FromInt(int32(Data->Revision % 2));
    const bool Saved = UGameplayStatics::SaveGameToSlot(Data, Slot, 0);
    if (Saved) Revision = Data->Revision;
    else Feedback(TEXT("写入存档失败，稍后重试"), 4);
    bDirty = !Saved;
    SaveRetry = 4;
}

void ARallyPlayer::Feedback(const FString& Message, float Seconds)
{
    View.Feedback = Message;
    FeedbackTime = Seconds;
}
void ARallyPlayer::Sound(int32 Index, float Volume, float Pitch)
{
    if (Sounds.IsValidIndex(Index) && Sounds[Index])
        UGameplayStatics::PlaySound2D(this, Sounds[Index], Volume, Pitch);
}
