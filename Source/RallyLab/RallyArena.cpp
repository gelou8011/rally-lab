#include "RallyArena.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float TableZ = 76.0f;
    constexpr float TrailInterval = 0.018f;
    constexpr float PulseDuration = 0.28f;

    // The three stock meshes have 100 cm bounds and centred pivots.
    FTransform Primitive(const FVector& Position, const FVector& Size, const FRotator& Rotation)
    {
        return FTransform(Rotation, Position, Size / 100.0);
    }

    void ConfigureMesh(UStaticMeshComponent* Mesh)
    {
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
    }
}

ARallyArena::ARallyArena()
{
    PrimaryActorTick.bCanEverTick = true;
    USceneComponent* ArenaRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Court"));
    ArenaRoot->SetMobility(EComponentMobility::Static);
    SetRootComponent(ArenaRoot);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Materials/M_RallySignal.M_RallySignal"));
    CubeAsset = Cube.Object;
    SphereAsset = Sphere.Object;
    CylinderAsset = Cylinder.Object;
    PaintAsset = Paint.Object;
    GlowAsset = Glow.Object;
}

void ARallyArena::BeginPlay()
{
    Super::BeginPlay();
    MakePaints();
    BuildHall();
    BuildTable();
    BuildEquipment();
    BuildLights();
}

void ARallyArena::MakePaints()
{
    struct FSwatch
    {
        FColor Color;
        float Roughness;
        float Emission;
    };
    // sRGB swatches shared with the instrument HUD.
    const FSwatch Swatches[] = {
        {{19, 32, 40}, .82f, 0}, {{33, 53, 62}, .64f, 0}, {{118, 138, 141}, .4f, 0},
        {{100, 93, 83}, .8f, 0}, {{48, 69, 72}, .87f, 0}, {{23, 99, 110}, .68f, 0},
        {{39, 49, 55}, .81f, 0}, {{221, 234, 224}, .65f, 0}, {{202, 76, 52}, .71f, 0},
        {{66, 55, 49}, .8f, 0}, {{169, 132, 91}, .72f, 0}, {{255, 157, 60}, .65f, 0},
        {{97, 232, 203}, .63f, 0}, {{255, 247, 226}, .5f, 0}, {{17, 67, 76}, .75f, 0},
        {{255, 225, 180}, 1, 850.f}, {{104, 243, 209}, 1, 560.f}, {{137, 170, 175}, .45f, 0}
    };
    static_assert(UE_ARRAY_COUNT(Swatches) == static_cast<uint8>(EPaint::Count), "Missing paint swatch");
    for (const FSwatch& Swatch : Swatches)
    {
        const bool bGlow = Swatch.Emission > 0 && GlowAsset;
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(bGlow ? GlowAsset.Get() : PaintAsset.Get(), this);
        if (Material)
        {
            const FLinearColor Color(Swatch.Color);
            Material->SetVectorParameterValue(TEXT("Color"), bGlow ? Color * Swatch.Emission : Color);
            if (!bGlow)
            {
                Material->SetScalarParameterValue(TEXT("Roughness"), Swatch.Roughness);
            }
        }
        Paints.Add(Material);
    }
}

void ARallyArena::Stamp(UStaticMesh* Shape, EPaint Paint, const FVector& Position,
                       const FVector& Size, const FRotator& Rotation)
{
    const uint32 ShapeIndex = Shape == CubeAsset ? 0 : Shape == CylinderAsset ? 1 : 2;
    const uint32 Key = ShapeIndex * 256u + static_cast<uint8>(Paint);
    TObjectPtr<UInstancedStaticMeshComponent>& Batch = StaticBatches.FindOrAdd(Key);
    if (!Batch)
    {
        Batch = NewObject<UInstancedStaticMeshComponent>(this);
        Batch->SetMobility(EComponentMobility::Static);
        Batch->SetupAttachment(GetRootComponent());
        ConfigureMesh(Batch);
        Batch->SetStaticMesh(Shape);
        Batch->SetMaterial(0, Paints[static_cast<uint8>(Paint)]);
        Batch->SetCastShadow(Paint != EPaint::Net && Paint != EPaint::Lamp && Paint != EPaint::Signal);
        Batch->RegisterComponent();
    }
    Batch->AddInstance(Primitive(Position, Size, Rotation));
}

void ARallyArena::Box(EPaint Paint, const FVector& Position, const FVector& Size, const FRotator& Rotation)
{
    Stamp(CubeAsset, Paint, Position, Size, Rotation);
}

void ARallyArena::Strut(EPaint Paint, const FVector& From, const FVector& To, float Width, float Depth)
{
    const FVector Delta = To - From;
    Box(Paint, (From + To) * .5, FVector(Delta.Size(), Width, Depth), Delta.Rotation());
}

void ARallyArena::WallLabel(const TCHAR* Label, const FVector& Center, float Height, FColor Color, float Yaw)
{
    UTextRenderComponent* Letters = NewObject<UTextRenderComponent>(this);
    Letters->SetupAttachment(GetRootComponent());
    Letters->SetRelativeLocationAndRotation(Center, FRotator(0, Yaw, 0));
    Letters->SetMobility(EComponentMobility::Static);
    Letters->SetHorizontalAlignment(EHTA_Center);
    Letters->SetVerticalAlignment(EVRTA_TextCenter);
    Letters->SetWorldSize(Height);
    Letters->SetText(FText::FromString(Label));
    Letters->SetTextRenderColor(Color);
    Letters->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Letters->SetCastShadow(false);
    Letters->RegisterComponent();
}

void ARallyArena::BuildHall()
{
    // A recessed rubber sports floor, surrounded by timber walkways.
    Box(EPaint::Floor, {0, 0, -5.25}, {1000, 760, 10});
    Box(EPaint::Court, {0, 0, -.16}, {790, 420, .32});
    for (int32 Side : {-1, 1})
    {
        const double S = Side;
        Box(EPaint::Metal, {0, S * 209, .08}, {790, .95, .14});
        Box(EPaint::Metal, {S * 394, 0, .08}, {1, 418, .14});
        for (int32 Index = -8; Index <= 8; ++Index)
        {
            Box(EPaint::Ink, {47.0 * Index, S * 293, -.17}, {.22, 164, .12});
        }
        for (int32 Index = -3; Index <= 3; ++Index)
        {
            const bool bMiddle = Index == 0;
            Box(bMiddle ? EPaint::Mint : EPaint::Metal, {Index * 90.0, S * 198, .1},
                {bMiddle ? 2.2 : 1.2, bMiddle ? 14.0 : 8.0, .16});
        }
    }

    Box(EPaint::Frame, {473, 0, 166}, {12, 760, 332});
    Box(EPaint::Ink, {-475, 0, 166}, {12, 760, 332});
    Box(EPaint::Ink, {0, 0, 336}, {957, 752, 12});
    // Rear wall: padded modules, a painted measuring rule, and a split wordmark.
    for (int32 Bay = -3; Bay <= 3; ++Bay)
    {
        const double Y = Bay * 108.0;
        Box(EPaint::Ink, {464.2, Y, 45}, {6.5, 104, 85});
        Box(EPaint::Frame, {463.4, Y, 168}, {6, 104, 148});
        Box(EPaint::Metal, {458.8, Y - 50, 169}, {.9, .55, 145});
    }
    Box(EPaint::Timber, {458, 0, 94}, {5, 750, 3.4});
    Box(EPaint::Ink, {459, 0, 248}, {6, 749, 7});
    // A back-left graphic; the backdrop on the ball's centre line stays quiet.
    WallLabel(TEXT("RALLY  LAB"), {456, -156, 187}, 38, FColor(181, 211, 202));
    WallLabel(TEXT("T A B L E   T E N N I S   /   T R A I N I N G"), {456, -156, 159}, 8, FColor(107, 151, 154));
    for (int32 Mark = 0; Mark < 3; ++Mark)
    {
        Box(EPaint::Mint, {456, -288.0 - Mark * 8, 184}, {1.8, 4.1, 34}, FRotator(0, 0, -25));
    }
    WallLabel(TEXT("01"), {455, 202, 185}, 73, FColor(133, 167, 169));
    WallLabel(TEXT("P R A C T I C E   C O U R T"), {455, 202, 141}, 8, FColor(129, 165, 163));
    for (int32 Index = 0; Index <= 24; ++Index)
    {
        const double Height = Index % 4 == 0 ? 7.2 : 3.0;
        Box(EPaint::Metal, {457.3, -342.0 + Index * 28.5, 105 + Height * .5}, {.7, .8, Height});
    }

    for (int32 Side : {-1, 1})
    {
        const double Y = Side * 370.0;
        Box(EPaint::Frame, {0, Y, 166}, {950, 12, 332});
        Box(EPaint::Ink, {0, Y - Side * 8, 49}, {940, 6, 88});
        for (int32 Bay = -3; Bay <= 3; ++Bay)
        {
            const double X = 127.0 * Bay;
            if (Side < 0)
            {
                // Transom glazing on the west side and exposed oak acoustic fins opposite.
                Box(EPaint::Window, {X, Y + 8, 197}, {117, 4, 119});
                Box(EPaint::Metal, {X, Y + 10.5, 175}, {118, 1.7, 2.1});
                Box(EPaint::Frame, {X, Y + 10.6, 198}, {2.6, 2.1, 123});
            }
            else
            {
                for (int32 Slat = -4; Slat <= 4; ++Slat)
                {
                    Box(EPaint::Timber, {X + Slat * 12, Y - 8, 172}, {4.1, 5, 129});
                }
            }
            Box(EPaint::Ink, {X - 63, Y - Side * 10, 165}, {5.5, 9, 330});
        }
        // Court-side bench with separate seat boards and powder-coated steel legs.
        for (int32 Index = 0; Index < 3; ++Index)
        {
            Box(EPaint::Timber, {158, Side * (307 + Index * 10.2), 44}, {226, 9.3, 3});
        }
        for (int32 Leg = -1; Leg <= 1; ++Leg)
        {
            Box(EPaint::Frame, {158.0 + Leg * 91, Side * 317.0, 20}, {4, 29, 41});
        }
        Box(EPaint::Ink, {158, Side * 317.0, 37}, {220, 9, 9});
    }
    for (int32 Bay = -2; Bay <= 2; ++Bay)
    {
        const double X = Bay * 174.0;
        Box(EPaint::Frame, {X, 0, 310}, {9, 730, 16});
        for (int32 Side : {-1, 1})
        {
            Strut(EPaint::Frame, {X, 361.0 * Side, 245}, {X, 280.0 * Side, 307}, 6, 7);
        }
    }
}

void ARallyArena::BuildTable()
{
    // The painted top is exactly 274 x 152.5 cm, with its upper face at Z = 76.
    Box(EPaint::Table, {0, 0, 74.5}, {274, 152.5, 3});
    for (int32 Side : {-1, 1})
    {
        const double S = Side;
        Box(EPaint::Chalk, {136.0 * S, 0, 76.04}, {1.85, 152.25, .08});
        Box(EPaint::Chalk, {0, 75.25 * S, 76.04}, {270.3, 1.85, .08});
        Box(EPaint::Ink, {0, 74.5 * S, 69.9}, {272, 3.4, 6.4});
        Box(EPaint::Ink, {135.1 * S, 0, 69.9}, {3.1, 147, 6.4});
        Box(EPaint::Timber, {137.03 * S, 0, 73.5}, {.13, 151.9, .44});
        Box(EPaint::Metal, {135.35 * S, 0, 69.6}, {3.4, 35, 1.3});
        Box(EPaint::Frame, {S * 94, 0, 29}, {4.5, 116, 3.8});
        for (int32 Hand : {-1, 1})
        {
            const double Y = Hand * 57.;
            Strut(EPaint::Frame, {S * 87, Y, 68.3}, {S * 101, Y, 5}, 5, 5);
            Strut(EPaint::Metal, {S * 56, Y, 65}, {S * 94, Y, 29}, 2.2f, 2.2f);
            Box(EPaint::Ink, {S * 101, Y, 3}, {10, 6, 5.4});
            Box(EPaint::Mint, {S * 128, Y, 69}, {1.5, 8, 2.6});
        }
    }
    Box(EPaint::Chalk, {0, 0, 76.055}, {270.1, .35, .09});
    // Fine mesh and cotton tape. Threads leave a clear view of the returning ball.
    for (int32 Thread = -43; Thread <= 43; ++Thread)
    {
        Box(EPaint::Net, {0, Thread * 2.08, 83.15}, {.66, .29, 14.25});
    }
    for (int32 Thread = 0; Thread < 8; ++Thread)
    {
        Box(EPaint::Net, {0, 0, 76.85 + Thread * 1.92}, {.67, 182, .29});
    }
    Box(EPaint::Chalk, {0, 0, 90.85}, {1.08, 183, .8});
    for (int32 Side : {-1, 1})
    {
        const double Y = 91.5 * Side;
        Stamp(CylinderAsset, EPaint::Ink, {0, Y, 80}, {2.1, 2.1, 24});
        Stamp(CylinderAsset, EPaint::Amber, {0, Y, 91.9}, {2.35, 2.35, 1.6});
        Box(EPaint::Frame, {0, 82.8 * Side, 69}, {4.8, 19.6, 3.2});
    }
}

USceneComponent* ARallyArena::Pivot()
{
    USceneComponent* Component = NewObject<USceneComponent>(this);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetupAttachment(GetRootComponent());
    Component->RegisterComponent();
    return Component;
}

UStaticMeshComponent* ARallyArena::MovingMesh(UStaticMesh* Shape, EPaint Paint,
                                              USceneComponent* Parent, const FVector& Position,
                                              const FVector& Size, const FRotator& Rotation)
{
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetupAttachment(Parent);
    Mesh->SetRelativeTransform(Primitive(Position, Size, Rotation));
    ConfigureMesh(Mesh);
    Mesh->SetStaticMesh(Shape);
    Mesh->SetMaterial(0, Paints[static_cast<uint8>(Paint)]);
    Mesh->RegisterComponent();
    return Mesh;
}

void ARallyArena::MakePaddle(USceneComponent* Parent, EPaint Face, bool bHandheld)
{
    // Elliptical blade, laminated edge, two rubber sheets and a flared wood handle.
    // The stock cylinder's Z axis becomes X, so its local X diameter is the blade height.
    const FRotator FaceRotation(90, 0, 0);
    MovingMesh(CylinderAsset, EPaint::Timber, Parent, {}, {19.4, 15.7, .9}, FaceRotation);
    UStaticMeshComponent* Rubber = MovingMesh(CylinderAsset, Face, Parent, {-.67, 0, .16}, {18.95, 15.45, .47}, FaceRotation);
    MovingMesh(CylinderAsset, EPaint::Ink, Parent, {.67, 0, .16}, {18.95, 15.45, .47}, FaceRotation);
    MovingMesh(SphereAsset, EPaint::Timber, Parent, {0, 0, -12.8}, {2.8, 3.9, 11.2});
    MovingMesh(SphereAsset, EPaint::Grip, Parent, {-.65, 0, -13.1}, {2, 3.05, 10.8});
    if (bHandheld)
    {
        PlayerRubber = Rubber;
        PlayerReadyRim = MakeRing(EPaint::Signal, .08f, false);
        PlayerReadyRim->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform);
        PlayerReadyRim->SetRelativeTransform(FTransform(FaceRotation, FVector(-.99, 0, .16), FVector(8.7, 7.15, 1)));
        MovingMesh(CubeAsset, EPaint::Amber, Parent, {-1.67, 0, -13.1}, {.12, .32, 5.3});
        MovingMesh(CubeAsset, EPaint::Ink, Parent, {-1, 0, -7.4}, {.45, 3.75, 1.15});
    }
}

UInstancedStaticMeshComponent* ARallyArena::MakeRing(EPaint Paint, float WidthRatio, bool bCrosshair)
{
    UInstancedStaticMeshComponent* Ring = NewObject<UInstancedStaticMeshComponent>(this);
    Ring->SetMobility(EComponentMobility::Movable);
    Ring->SetupAttachment(GetRootComponent());
    ConfigureMesh(Ring);
    Ring->SetCastShadow(false);
    Ring->SetStaticMesh(CubeAsset);
    Ring->SetMaterial(0, Paints[static_cast<uint8>(Paint)]);
    constexpr int32 Steps = 40;
    for (int32 Step = 0; Step < Steps; ++Step)
    {
        if (Step % 10 == 0) continue;
        const float Angle = (Step + .5f) * (360.0f / Steps);
        const FVector Point(FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle)), 0);
        Ring->AddInstance(Primitive(Point, {2.0 * FMath::Sin(PI / Steps), WidthRatio, .09}, FRotator(0, Angle + 90, 0)));
    }
    if (bCrosshair)
    {
        Ring->AddInstance(Primitive({}, {.29, .045, .11}, FRotator::ZeroRotator));
        Ring->AddInstance(Primitive({}, {.045, .29, .11}, FRotator::ZeroRotator));
    }
    Ring->SetVisibility(false);
    Ring->RegisterComponent();
    return Ring;
}

void ARallyArena::BuildEquipment()
{
    // Linear return robot: the visible carriage and telescopic piston follow its actual paddle.
    for (int32 Side : {-1, 1})
    {
        const double Y = 91 * Side;
        Box(EPaint::Ink, {172, Y, 3.2}, {28, 10, 6});
        Box(EPaint::Frame, {172, Y, 40}, {6, 6, 74});
        Box(EPaint::Timber, {172, Y, 75}, {7.7, 8, 14});
    }
    Box(EPaint::Frame, {172, 0, 77}, {9, 184, 6});
    Box(EPaint::Metal, {167.7, 0, 78.5}, {1.5, 184, 2});
    for (int32 Index = -6; Index <= 6; ++Index)
    {
        Box(EPaint::Metal, {166.9, Index * 14., 75.8}, {.18, .6, Index % 2 == 0 ? 2.2 : 1.1});
    }
    RobotCarriage = Pivot();
    RobotCarriage->SetRelativeLocation({171, 0, 81});
    MovingMesh(CubeAsset, EPaint::Ink, RobotCarriage, {}, {11, 13, 12});
    MovingMesh(CubeAsset, EPaint::Mint, RobotCarriage, {-5.6, 0, 1.6}, {.24, 6.5, .75});
    MovingMesh(SphereAsset, EPaint::Metal, RobotCarriage, {-2, 0, 4.5}, {8, 8, 8});
    RobotPiston = MovingMesh(CylinderAsset, EPaint::Metal, GetRootComponent(), {164, 0, 94}, {3.2, 3.2, 17});
    RobotBat = Pivot();
    MakePaddle(RobotBat, EPaint::Mint, false);
    RobotBat->SetRelativeLocation({154, 0, 107});
    PlayerBat = Pivot();
    MakePaddle(PlayerBat, EPaint::Rubber, true);
    PlayerBat->SetRelativeLocationAndRotation({-154, 20, 100}, FRotator(-7, -11, 24));

    Ball = MovingMesh(SphereAsset, EPaint::Ball, GetRootComponent(), {}, {4, 4, 4});
    Ball->SetVisibility(false);
    // This contact shadow provides depth on a low-spec renderer even with shadow maps disabled.
    BallShadow = MovingMesh(CylinderAsset, EPaint::Shadow, GetRootComponent(), {}, {3, 3, .1});
    BallShadow->SetCastShadow(false);
    BallShadow->SetVisibility(false);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const double Diameter = 2.45 - Index * .6;
        UStaticMeshComponent* Trail = MovingMesh(SphereAsset, EPaint::Lamp, GetRootComponent(), {},
                                                 {Diameter, Diameter, Diameter});
        Trail->SetCastShadow(false);
        Trail->SetVisibility(false);
        BallTrail.Add(Trail);
    }
    TrailSamples.Init(FVector::ZeroVector, BallTrail.Num());
    TargetRing = MakeRing(EPaint::Amber, .10f, true);
    ContactRing = MakeRing(EPaint::Mint, .07f, false);
}

void ARallyArena::BuildLights()
{
    auto AddArea = [this](const FVector& Origin, const FVector& Aim, float Width, float Height,
                          float Lumens, FColor Tint, bool bShadows, float Radius = 1150.f)
    {
        URectLightComponent* Light = NewObject<URectLightComponent>(this);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetupAttachment(GetRootComponent());
        Light->SetRelativeLocationAndRotation(Origin, (Aim - Origin).Rotation());
        Light->SetIntensityUnits(ELightUnits::Lumens);
        Light->SetIntensity(Lumens);
        Light->SetSourceWidth(Width);
        Light->SetSourceHeight(Height);
        Light->SetAttenuationRadius(Radius);
        Light->SetLightColor(FLinearColor(Tint));
        Light->SetCastShadows(bShadows);
        Light->RegisterComponent();
    };

    for (int32 Side : {-1, 1})
    {
        const double Y = 114 * Side;
        for (int32 End : {-1, 1})
        {
            const double X = End * 112;
            Box(EPaint::Ink, {X, Y, 271}, {167, 8.6, 4});
            Box(EPaint::Chalk, {X, Y, 268.8}, {162, 7, .52});
            Box(EPaint::Lamp, {X, Y, 268.44}, {162, 7, .16});
            for (int32 Mount : {-1, 1})
            {
                Box(EPaint::Metal, {X + 62 * Mount, Y, 292}, {.6, .6, 42});
            }
        }
    }
    AddArea({-104, -97, 266}, {6, 18, 72}, 150, 46, 52000, FColor(255, 236, 205), true);
    AddArea({107, 99, 267}, {14, -12, 70}, 150, 48, 39000, FColor(202, 230, 245), false);
    AddArea({-114, 261, 178}, {-54, -14, 102}, 129, 80, 15000, FColor(219, 240, 238), false);
    AddArea({283, -46, 236}, {465, -10, 157}, 280, 60, 27000, FColor(206, 233, 231), false);
    AddArea({-253, -38, 156}, {-151, 6, 99}, 103, 72, 9000, FColor(255, 226, 192), false, 235);
}

void ARallyArena::Present(const FVector& BallPosition, bool bBallVisible,
                          const FVector& PlayerPaddleCenter, float Swing01,
                          const FVector& RobotPaddleCenter, const FVector2D& TargetXY,
                          float TargetRadiusCm, bool bShowTarget, bool bCanStrike)
{
    if (!Ball) return;
    const float Stroke = FMath::Clamp(Swing01, 0.0f, 1.0f);
    PlayerBat->SetWorldLocationAndRotation(PlayerPaddleCenter,
        FRotator(-9.0f + 14.0f * Stroke, -11.0f + 27.0f * Stroke, 24.0f - 15.0f * Stroke));
    if (bPlayerWasReady != bCanStrike)
    {
        PlayerRubber->SetMaterial(0, Paints[static_cast<uint8>(bCanStrike ? EPaint::Mint : EPaint::Rubber)]);
        PlayerReadyRim->SetVisibility(bCanStrike);
        bPlayerWasReady = bCanStrike;
    }
    RobotBat->SetWorldLocationAndRotation(RobotPaddleCenter, FRotator(-5, 10, -9));
    RobotCarriage->SetWorldLocation({171, RobotPaddleCenter.Y, 81});
    const FVector Mount(169, RobotPaddleCenter.Y, 85.5);
    const FVector End = RobotBat->GetComponentTransform().TransformPosition({0, 0, -15});
    const FVector Rod = End - Mount;
    RobotPiston->SetWorldTransform(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Rod.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)),
                                              (End + Mount) * .5, FVector(.032, .032, Rod.Size() / 100.0)));

    TargetRing->SetWorldLocationAndRotation(FVector(TargetXY.X, TargetXY.Y, TableZ + .22), FRotator::ZeroRotator);
    TargetRing->SetWorldScale3D({TargetRadiusCm, TargetRadiusCm, 1});
    TargetRing->SetVisibility(bShowTarget && TargetRadiusCm > 0);

    const FVector LastPosition = Ball->GetComponentLocation();
    const bool bContinuous = bBallVisible && bHadBall && FVector::DistSquared(LastPosition, BallPosition) < 80.0 * 80.0;
    if (!bContinuous)
    {
        for (FVector& Sample : TrailSamples) Sample = BallPosition;
        TrailClock = 0;
    }
    else if (TrailClock >= TrailInterval)
    {
        for (int32 Index = TrailSamples.Num() - 1; Index > 0; --Index)
        {
            TrailSamples[Index] = TrailSamples[Index - 1];
        }
        TrailSamples[0] = LastPosition;
        TrailClock = FMath::Fmod(TrailClock, TrailInterval);
    }
    for (int32 Index = 0; Index < BallTrail.Num(); ++Index)
    {
        BallTrail[Index]->SetWorldLocation(TrailSamples[Index]);
        BallTrail[Index]->SetVisibility(bContinuous && FVector::DistSquared(TrailSamples[Index], BallPosition) > 5.5);
    }
    Ball->SetWorldLocation(BallPosition);
    Ball->SetVisibility(bBallVisible);
    bHadBall = bBallVisible;
    const bool bAboveTable = FMath::Abs(BallPosition.X) < 136.0 && FMath::Abs(BallPosition.Y) < 75.3
                          && BallPosition.Z >= TableZ;
    BallShadow->SetVisibility(bBallVisible && bAboveTable);
    if (bAboveTable && bBallVisible)
    {
        const double Diameter = FMath::Clamp(4.0 - (BallPosition.Z - TableZ) * .037, 1.1, 4.0);
        BallShadow->SetWorldLocation({BallPosition.X, BallPosition.Y, TableZ + .12});
        BallShadow->SetWorldScale3D({Diameter / 100, Diameter / 100, .0006});
    }
}

void ARallyArena::Impact(const FVector& WorldPoint, bool bSuccess)
{
    if (!ContactRing) return;
    ImpactAge = 0;
    const bool bOnTable = WorldPoint.Z <= TableZ + 3.0 && FMath::Abs(WorldPoint.X) <= 138.0;
    const FVector Location = bOnTable ? FVector(WorldPoint.X, WorldPoint.Y, TableZ + .46) : WorldPoint;
    ContactRing->SetMaterial(0, Paints[static_cast<uint8>(bSuccess ? EPaint::Mint : EPaint::Amber)]);
    ContactRing->SetWorldLocationAndRotation(Location, bOnTable ? FRotator::ZeroRotator : FRotator(68, 0, 0));
    ContactRing->SetWorldScale3D({2, 2, 1});
    ContactRing->SetVisibility(true);
}

void ARallyArena::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    TrailClock += DeltaSeconds;
    if (ImpactAge >= PulseDuration || !ContactRing) return;
    ImpactAge += DeltaSeconds;
    const float Alpha = FMath::Min(1.0f, ImpactAge / PulseDuration);
    const float Radius = 2.0f + 8.0f * (1.0f - FMath::Square(1.0f - Alpha));
    ContactRing->SetWorldScale3D({Radius, Radius, 1});
    if (Alpha >= 1.0f) ContactRing->SetVisibility(false);
}
