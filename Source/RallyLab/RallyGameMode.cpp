#include "RallyGameMode.h"
#include "RallyHUD.h"
#include "RallyPlayer.h"

ARallyGameMode::ARallyGameMode()
{
    DefaultPawnClass = ARallyPlayer::StaticClass();
    HUDClass = ARallyHUD::StaticClass();
}
