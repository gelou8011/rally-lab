#include "RallyHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Styling/CoreStyle.h"

namespace
{
const FLinearColor Ink(FColor(13, 33, 40));
const FLinearColor Card(FColor(17, 42, 49, 247));
const FLinearColor Raised(FColor(31, 59, 64));
const FLinearColor Edge(FColor(61, 91, 93));
const FLinearColor Paper(FColor(238, 246, 235));
const FLinearColor Muted(FColor(171, 195, 191));
const FLinearColor Aqua(FColor(97, 232, 203));
const FLinearColor Amber(FColor(255, 180, 93));

const FName RegularFace(TEXT("Regular"));
const FName BoldFace(TEXT("Bold"));
const FName DisplayFace(TEXT("BoldCondensed"));
const FName NumberFace(TEXT("Mono"));

// Canvas uses the same font measurement for centering and for rendering.
class FMeasuredLabel : public FCanvasTextItem
{
public:
    using FCanvasTextItem::FCanvasTextItem;
    using FCanvasTextItem::GetTextSize;
};

FString ClockText(float Seconds)
{
    const int32 Total = FMath::Max(0, FMath::CeilToInt(Seconds));
    return FString::Printf(TEXT("%02d:%02d"), Total / 60, Total % 60);
}

class FRallyOverlay
{
public:
    FRallyOverlay(ARallyHUD& InHUD, UCanvas& InCanvas, const FRallyHUDView& InView)
        : HUD(InHUD), Canvas(InCanvas), View(InView)
    {
        Scale = FMath::Min(Canvas.ClipX / 1280.f, Canvas.ClipY / 720.f);
        Width = Canvas.ClipX / Scale;
        Height = Canvas.ClipY / Scale;
    }

    void Draw()
    {
        switch (View.Screen)
        {
        case ERallyScreen::Welcome: Welcome(); break;
        case ERallyScreen::Playing: Playing(); break;
        case ERallyScreen::Workshop: Workshop(); break;
        case ERallyScreen::Results: Results(); break;
        case ERallyScreen::Paused: Paused(); break;
        }
    }

private:
    ARallyHUD& HUD;
    UCanvas& Canvas;
    const FRallyHUDView& View;
    float Scale = 1.f;
    float Width = 1280.f;
    float Height = 720.f;

    void Box(float X, float Y, float W, float H, const FLinearColor& Color) const
    {
        if (W > 0 && H > 0)
        {
            HUD.DrawRect(Color, X * Scale, Y * Scale, W * Scale, H * Scale);
        }
    }

    void Stroke(float X1, float Y1, float X2, float Y2, const FLinearColor& Color, float Thickness = 1.f) const
    {
        HUD.DrawLine(X1 * Scale, Y1 * Scale, X2 * Scale, Y2 * Scale, Color, FMath::Max(1.f, Thickness * Scale));
    }

    void Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color,
        FName Face = RegularFace, float MaxWidth = 0.f, bool bCentered = false) const
    {
        const UFont* RuntimeFont = GEngine ? GEngine->GetMediumFont() : nullptr;
        if (Text.IsEmpty() || !RuntimeFont) return;
        // UE 5.8 Canvas reads the cache type from UFont even when SlateFontInfo is supplied.
        FMeasuredLabel Item(FVector2D(X * Scale, Y * Scale), FText::FromString(Text), RuntimeFont, Color);
        Item.SlateFontInfo = FCoreStyle::GetDefaultFontStyle(Face, FMath::Max(6.f, Size * Scale * .75f));
        if (MaxWidth > 0.f)
        {
            const double Desired = Item.GetTextSize(1.f).X;
            if (Desired > MaxWidth * Scale)
            {
                const double Ratio = MaxWidth * Scale / Desired;
                Item.Scale = FVector2D(Ratio, Ratio);
            }
        }
        Item.bCentreX = bCentered;
        Item.bDontCorrectStereoscopic = true;
        Canvas.DrawItem(Item);
    }

    void Chip(float X, float Y, float W, const FString& Text) const
    {
        Box(X, Y, W, 25, Raised);
        Box(X, Y + 24, W, 1, Edge);
        Label(Text, X + W * .5f, Y + 4, 13, Paper, BoldFace, W - 8, true);
    }

    void Action(float X, float Y, float W, const FString& Key, const FString& ActionText, bool bPrimary) const
    {
        Box(X, Y, W, 45, bPrimary ? Aqua : Raised);
        const float KeyW = Key.Len() > 3 ? 55.f : 40.f;
        const FLinearColor& Copy = bPrimary ? Ink : Paper;
        Label(Key, X + 13, Y + 15, 13, Copy, BoldFace, KeyW - 6);
        Box(X + KeyW + 10, Y + 12, 1, 21, bPrimary ? Ink.CopyWithNewOpacity(.28f) : Edge);
        Label(ActionText, X + KeyW + 22, Y + 10, 19, Copy, BoldFace, W - KeyW - 30);
    }

    void Emblem(float X, float Y) const
    {
        // Two rising strokes and a ball form the broadcast mark used on every menu.
        Stroke(X + 1, Y + 16, X + 10, Y + 3, Aqua, 3.0f);
        Stroke(X + 9, Y + 16, X + 18, Y + 3, Aqua, 3.0f);
        Box(X + 20, Y, 4, 4, Amber);
    }

    void Brand(float X, float Y, const FString& Section) const
    {
        Emblem(X, Y + 2);
        Label(TEXT("RALLY LAB"), X + 37, Y - 1, 17, Paper, DisplayFace);
        Box(X + 124, Y + 2, 1, 17, Edge);
        Label(Section, X + 139, Y, 15, Muted);
    }

    void Panel(float X, float Y, float W, float H) const
    {
        Box(X + 5, Y + 6, W, H, FLinearColor(0, 0, 0, .20f));
        Box(X, Y, W, H, Card);
        Box(X, Y, W, 1, Edge);
        Box(X, Y, 70, 3, Aqua);
    }

    void Progress(float X, float Y, float W, int32 Value, int32 Max, const FLinearColor& Color) const
    {
        Box(X, Y, W, 4, Edge);
        if (Max > 0)
            Box(X, Y, W * FMath::Clamp(float(Value) / Max, 0.f, 1.f), 4, Color);
    }

    FString SelectedName() const
    {
        return !View.DrillName.IsEmpty() ? View.DrillName : View.Contract;
    }

    void Selection(float X, float Y, float W) const
    {
        Label(TEXT("训练合同"), X, Y + 2, 15, Muted);
        Label(SelectedName(), X + 83, Y - 1, 21, Paper, BoldFace, W - 176);
        if (View.bCanSelectDrill)
        {
            Chip(X + W - 73, Y - 1, 31, TEXT("Q"));
            Chip(X + W - 33, Y - 1, 31, TEXT("E"));
        }
    }

    void Instruction(float X, float Y, const FString& Key, const FString& Description) const
    {
        Chip(X, Y, 66, Key);
        Label(Description, X + 80, Y + 2, 17, Paper, RegularFace, 354);
    }

    void Welcome() const
    {
        const float X = Width * .0375f, Y = (Height - 594) * .5f;
        const float W = 508, L = X + 29, Inner = W - 58;
        Panel(X, Y, W, 594);
        Brand(L, Y + 25, TEXT("第一人称乒乓训练"));
        Label(TEXT("X  退出"), X + W - 86, Y + 26, 13, Muted);
        Label(TEXT("弧线实验室"), L - 2, Y + 62, 60, Paper, BoldFace);
        Label(TEXT("回球赚取训练币，升级设备，挑战进阶合同。"), L, Y + 151, 17, Muted, RegularFace, Inner);
        Box(L, Y + 196, Inner, 1, Edge);
        Selection(L, Y + 215, Inner);
        Label(View.Objective, L, Y + 253, 18, Aqua, RegularFace, Inner);
        Box(L, Y + 295, Inner, 1, Edge);
        Instruction(L, Y + 311, TEXT("鼠标"), TEXT("左右、上下移动球拍，迎向来球"));
        Instruction(L, Y + 345, TEXT("左键"), TEXT("球在己方落台后，拍面亮起时挥拍"));
        Instruction(L, Y + 379, TEXT("WASD"), TEXT("A / D 调方向，W / S 调落点深浅"));
        Instruction(L, Y + 413, TEXT("右键"), TEXT("切换平击和上旋"));
        Label(View.Feedback.IsEmpty() ? TEXT("每轮 60 秒") : View.Feedback, L, Y + 473, 15, Muted, RegularFace, 282);
        Label(FString::Printf(TEXT("训练币  %d"), View.Credits), L + 303, Y + 473, 15, Muted, RegularFace, 147);
        Action(L, Y + 520, 232, TEXT("ENTER"), TEXT("开始训练"), true);
        Action(L + 244, Y + 520, Inner - 244, TEXT("TAB"), TEXT("器材室"), false);
    }

    void WorldMarkers() const
    {
        auto ProjectOnScreen = [&](const FVector& World, FVector2D& Out)
        {
            const FVector Projected = HUD.Project(World);
            if (Projected.Z <= 0.f) return false;
            Out = FVector2D(Projected.X / Scale, Projected.Y / Scale);
            return Out.X > 12 && Out.X < Width - 12 && Out.Y > 16 && Out.Y < Height - 16;
        };

        FVector2D P;
        if (View.bShowLanding && ProjectOnScreen(View.LandingWorld, P))
        {
            // A hollow ellipse keeps the actual table contact point visible.
            constexpr int32 Segments = 20;
            for (int32 I = 0; I < Segments; ++I)
            {
                const float A = 2.f * PI * I / Segments, B = 2.f * PI * (I + 1) / Segments;
                Stroke(P.X + 10 * FMath::Cos(A), P.Y + 4 * FMath::Sin(A),
                    P.X + 10 * FMath::Cos(B), P.Y + 4 * FMath::Sin(B), Amber, 1.5f);
            }
        }
        if (View.bShowAim && ProjectOnScreen(View.AimWorld, P))
        {
            Stroke(P.X - 11, P.Y, P.X - 5, P.Y, Aqua, 2);
            Stroke(P.X + 5, P.Y, P.X + 11, P.Y, Aqua, 2);
            Stroke(P.X, P.Y - 11, P.X, P.Y - 5, Aqua, 2);
            Stroke(P.X, P.Y + 5, P.X, P.Y + 11, Aqua, 2);
        }
    }

    void Playing() const
    {
        WorldMarkers();
        constexpr float M = 24;
        const float R = Width - M - 318;
        Panel(M, M, 247, 87);
        Label(TEXT("训练得分"), M + 15, M + 9, 14, Muted);
        Label(FString::FromInt(View.Score), M + 14, M + 26, 45, Paper, DisplayFace, 111);
        Box(M + 136, M + 15, 1, 59, Edge);
        Label(TEXT("连续回球"), M + 150, M + 9, 14, Muted);
        Label(FString::Printf(TEXT("×%d"), View.Combo), M + 150, M + 32, 32, Aqua, DisplayFace, 86);

        Panel(R, M, 318, 87);
        Label(ClockText(View.TimeLeft), R + 15, M + 10, 30, View.TimeLeft <= 10.f ? Amber : Paper, NumberFace);
        Label(View.Contract, R + 139, M + 9, 17, Paper, BoldFace, 163);
        Label(View.Objective, R + 15, M + 49, 14, Muted, RegularFace, 224);
        Label(FString::Printf(TEXT("%d/%d"), View.GoalProgress, View.Goal), R + 249, M + 48, 15, Aqua, NumberFace, 55);
        Progress(R + 15, M + 74, 288, View.GoalProgress, View.Goal, Aqua);

        Box(M, Height - 65, 247, 41, Card);
        Chip(M + 8, Height - 57, 42, TEXT("TAB"));
        Label(TEXT("器材室"), M + 57, Height - 56, 16, Paper);
        Chip(M + 134, Height - 57, 25, TEXT("P"));
        Label(TEXT("暂停"), M + 167, Height - 56, 16, Paper);

        const float Center = Width * .5f;
        if (!View.Feedback.IsEmpty())
        {
            Box(Center - 160, Height - 116, 320, 34, Card);
            Label(View.Feedback, Center, Height - 112, 18, Paper, BoldFace, 306, true);
        }
        const float Timing = FMath::Clamp(View.Timing01, 0.f, 1.f);
        const bool bReady = View.bInHitWindow;
        const FLinearColor& TimingColor = bReady ? Aqua : Amber;
        const float MeterY = Height - 66;
        Box(Center - 111, MeterY, 222, 42, Card);
        Label(bReady ? TEXT("左键挥拍") : TEXT("击球时机"), Center, MeterY + 3, 16,
            bReady ? Aqua : Muted, BoldFace, 194, true);
        Box(Center - 95, MeterY + 29, 190, 4, Edge);
        Box(Center - 95, MeterY + 29, 190 * Timing, 4, TimingColor);

        Box(Width - 218, Height - 65, 194, 41, Card);
        Chip(Width - 209, Height - 57, 44, TEXT("右键"));
        Label(View.SwingHint, Width - 153, Height - 57, 17, Paper, BoldFace, 117);
    }

    void Workshop() const
    {
        const float W = 692, X = Width * .0375f, Y = (Height - 592) * .5f;
        const float L = X + 29, Inner = W - 58;
        Panel(X, Y, W, 592);
        Brand(L, Y + 25, TEXT("器材管理"));
        Label(TEXT("器材室"), L, Y + 60, 48, Paper, BoldFace);
        Label(TEXT("可用训练币"), X + W - 190, Y + 60, 15, Muted);
        Label(FString::FromInt(View.Credits), X + W - 190, Y + 79, 35, Aqua, DisplayFace, 158);
        Box(L, Y + 134, Inner, 1, Edge);
        for (int32 I = 0; I < FMath::Min(3, View.Upgrades.Num()); ++I)
        {
            const FRallyUpgradeView& U = View.Upgrades[I];
            const float Row = Y + 153 + I * 87;
            const bool bAffordable = !U.bMaxed && View.Credits >= U.Cost;
            Box(L, Row, Inner, 76, Raised);
            Box(L, Row, 3, 76, bAffordable ? Aqua : Edge);
            Chip(L + 13, Row + 24, 33, FString::FromInt(I + 1));
            Label(U.Name, L + 61, Row + 8, 24, Paper, BoldFace, 251);
            Label(U.Effect, L + 61, Row + 43, 16, Muted, RegularFace, 410);
            Label(FString::Printf(TEXT("Lv.%d"), U.Level), L + 323, Row + 13, 17, Aqua, NumberFace, 90);
            const FString Price = U.bMaxed ? TEXT("已满级") : FString::Printf(TEXT("%d 币"), U.Cost);
            Label(Price, L + 488, Row + 24, 22, bAffordable ? Aqua : Muted, BoldFace, 125);
        }
        Label(View.Feedback.IsEmpty() ? TEXT("按 1、2 或 3 购买对应升级。") : View.Feedback,
            L, Y + 425, 16, Aqua, RegularFace, Inner);
        Box(L, Y + 467, Inner, 1, Edge);
        Selection(L, Y + 486, Inner);
        Action(L, Y + 527, 210, TEXT("TAB"), TEXT("返回"), true);
        Label(View.ResumeHint, L + 233, Y + 540, 16, Muted, RegularFace, Inner - 233);
    }

    void Stat(float X, float Y, float W, const FString& Title, int32 Value, const FLinearColor& Color) const
    {
        Label(Title, X, Y, 15, Muted, RegularFace, W);
        Label(FString::FromInt(Value), X - 1, Y + 21, 34, Color, DisplayFace, W);
    }

    void Results() const
    {
        const float X = Width * .0375f, W = 557, Y = (Height - 557) * .5f, L = X + 29, Inner = W - 58;
        Panel(X, Y, W, 557);
        Brand(L, Y + 25, TEXT("训练结算"));
        const bool bMedal = View.bContractWon && View.ContractTier == 2;
        const TCHAR* Headline = bMedal ? TEXT("赢得精英奖章") : View.bContractWon ? TEXT("合同达成") : TEXT("训练结束");
        Label(Headline, L, Y + 60, 48, bMedal ? Amber : Paper, BoldFace, Inner);
        Label(TEXT("本轮得分"), L, Y + 142, 16, Muted);
        Label(FString::FromInt(View.Score), L - 2, Y + 157, 71, Paper, DisplayFace, 270);
        Label(TEXT("获得训练币"), L + 315, Y + 146, 16, Muted);
        Label(FString::Printf(TEXT("+%d"), View.SessionEarned), L + 314, Y + 172, 41, Aqua, DisplayFace, 173);
        Box(L, Y + 251, Inner, 1, Edge);
        Stat(L, Y + 270, 142, TEXT("有效回球"), View.Returns, Paper);
        Stat(L + 170, Y + 270, 142, TEXT("最佳连击"), View.BestCombo, Paper);
        Stat(L + 340, Y + 270, 142, TEXT("目标命中"), View.TargetHits, Amber);
        Label(View.Objective, L, Y + 348, 16, Muted, RegularFace, Inner - 100);
        Label(FString::Printf(TEXT("%d / %d"), View.GoalProgress, View.Goal),
            L + Inner - 78, Y + 344, 21, View.bContractWon ? Aqua : Amber, NumberFace, 78);
        Progress(L, Y + 380, Inner, View.GoalProgress, View.Goal, View.bContractWon ? Aqua : Amber);
        Box(L, Y + 407, Inner, 1, Edge);
        Selection(L, Y + 428, Inner);
        Label(View.Feedback.IsEmpty() ? View.ResumeHint : View.Feedback, L, Y + 458, 15, Aqua, RegularFace, Inner);
        Action(L, Y + 488, 259, TEXT("ENTER"), TEXT("开始下一轮"), true);
        Action(L + 271, Y + 488, Inner - 271, TEXT("TAB"), TEXT("器材室"), false);
    }

    void Paused() const
    {
        const float X = (Width - 420) * .5f, Y = (Height - 277) * .5f;
        Box(0, 0, Width, Height, FLinearColor(0, 0, 0, .30f));
        Panel(X, Y, 420, 277);
        Brand(X + 27, Y + 25, TEXT("训练控制"));
        Label(TEXT("X  退出"), X + 332, Y + 26, 13, Muted);
        Label(TEXT("已暂停"), X + 27, Y + 62, 46, Paper, BoldFace);
        Label(View.Contract, X + 28, Y + 143, 19, Muted, RegularFace, 230);
        Label(ClockText(View.TimeLeft), X + 303, Y + 140, 22, Aqua, NumberFace, 86);
        Action(X + 27, Y + 194, 181, TEXT("P"), TEXT("继续训练"), true);
        Action(X + 218, Y + 194, 175, TEXT("TAB"), TEXT("器材室"), false);
    }
};
}

void ARallyHUD::DrawHUD()
{
    Super::DrawHUD();
    if (Canvas && Canvas->ClipX > 0 && Canvas->ClipY > 0)
        FRallyOverlay(*this, *Canvas, View).Draw();
}
