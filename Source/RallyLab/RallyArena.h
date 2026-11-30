#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RallyArena.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class RALLYLAB_API ARallyArena : public AActor
{
    GENERATED_BODY()

public:
    ARallyArena();

    // All positions are world-space centimetres. Swing01 peaks at contact.
    void Present(const FVector& BallPosition, bool bBallVisible, const FVector& PlayerPaddleCenter,
                 float Swing01, const FVector& RobotPaddleCenter, const FVector2D& TargetXY,
                 float TargetRadiusCm, bool bShowTarget, bool bCanStrike = false);
    void Impact(const FVector& WorldPoint, bool bSuccess);

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    enum class EPaint : uint8
    {
        Ink, Frame, Metal, Floor, Court, Table, Net, Chalk, Rubber, Grip, Timber,
        Amber, Mint, Ball, Shadow, Lamp, Signal, Window, Count
    };

    UPROPERTY() TObjectPtr<UStaticMesh> CubeAsset;
    UPROPERTY() TObjectPtr<UStaticMesh> SphereAsset;
    UPROPERTY() TObjectPtr<UStaticMesh> CylinderAsset;
    UPROPERTY() TObjectPtr<UMaterialInterface> PaintAsset;
    UPROPERTY() TObjectPtr<UMaterialInterface> GlowAsset;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Paints;
    UPROPERTY() TMap<uint32, TObjectPtr<UInstancedStaticMeshComponent>> StaticBatches;
    UPROPERTY() TObjectPtr<USceneComponent> PlayerBat;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PlayerRubber;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PlayerReadyRim;
    UPROPERTY() TObjectPtr<USceneComponent> RobotBat;
    UPROPERTY() TObjectPtr<USceneComponent> RobotCarriage;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RobotPiston;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Ball;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BallShadow;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> TargetRing;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ContactRing;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> BallTrail;

    TArray<FVector> TrailSamples;
    float TrailClock = 0;
    float ImpactAge = 1;
    bool bHadBall = false;
    bool bPlayerWasReady = false;

    void MakePaints();
    void BuildHall();
    void BuildTable();
    void BuildEquipment();
    void BuildLights();
    void Stamp(UStaticMesh* Shape, EPaint Paint, const FVector& Position, const FVector& Size,
               const FRotator& Rotation = FRotator::ZeroRotator);
    void Box(EPaint Paint, const FVector& Position, const FVector& Size,
             const FRotator& Rotation = FRotator::ZeroRotator);
    void Strut(EPaint Paint, const FVector& From, const FVector& To, float Width, float Depth);
    void WallLabel(const TCHAR* Label, const FVector& Center, float Height, FColor Color,
                   float Yaw = 180.0f);
    USceneComponent* Pivot();
    UStaticMeshComponent* MovingMesh(UStaticMesh* Shape, EPaint Paint, USceneComponent* Parent,
                                     const FVector& Position, const FVector& Size,
                                     const FRotator& Rotation = FRotator::ZeroRotator);
    UInstancedStaticMeshComponent* MakeRing(EPaint Paint, float WidthRatio, bool bCrosshair);
    void MakePaddle(USceneComponent* Parent, EPaint Face, bool bHandheld);
};
