#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "RallyProfile.generated.h"

UCLASS()
class URallyProfile : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Version = 1;
    UPROPERTY() int64 Revision = 0;
    UPROPERTY() int32 Credits = 0;
    UPROPERTY() TArray<int32> Levels;
    UPROPERTY() int32 Unlocked = 0;
    UPROPERTY() int32 Medals = 0;
    UPROPERTY() int32 HighScore = 0;
    UPROPERTY() int64 PaidThrough = 0;
    UPROPERTY() int32 Selected = 0;
};
