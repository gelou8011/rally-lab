#include "../Source/RallyLab/Domain/LabProgress.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

using rally::LabProgress;

namespace
{
void Require(bool condition, const char* name)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", name);
        std::exit(1);
    }
}

void TestShop()
{
    LabProgress p;
    Require(!p.Buy(0, 100) && p.levels[0] == 0, "insufficient credits");
    Require(!p.Buy(-1, 100) && !p.Buy(3, 100) && p.Price(3) == 0, "invalid upgrade slot");
    p.Award(10000);
    Require(!p.Buy(2, 0), "machine purchase requires a valid installation time");
    const int prices[3][5] = {{12,20,32,52,84},{16,26,42,68,110},{20,32,52,84,136}};
    for (int slot = 0; slot < 3; ++slot)
    {
        for (int level = 0; level < 5; ++level)
        {
            const int balance = p.credits;
            Require(p.Price(slot) == prices[slot][level], "upgrade price table");
            Require(p.Buy(slot, 100), "affordable upgrade");
            Require(p.credits == balance - prices[slot][level] && p.levels[slot] == level + 1,
                "upgrade is charged once");
        }
        Require(p.Price(slot) == 0 && !p.Buy(slot, 100), "level cap prevents purchases");
    }
}

void TestMachineClock()
{
    LabProgress p;
    p.Award(100);
    Require(p.Collect(30) == 0 && p.Collect(5000) == 0, "empty station produces nothing");
    Require(p.Buy(2, 7000), "install the first machine");
    Require(p.Collect(7000) == 0 && p.Collect(7011) == 0, "no retroactive machine credit");
    Require(p.Collect(7012) == 1 && p.Collect(7012) == 0, "first period pays once");
    Require(p.Collect(7042) == 2 && p.paidThrough == 7036, "partial cycle is carried forward");
    Require(p.Collect(6800) == 0 && p.paidThrough == 7036, "rewind preserves payout cursor");
    Require(p.Collect(7048) == 1, "next whole period after rewind");
    const int beforeUpgrade = p.credits;
    Require(p.Buy(2, 7085) && p.credits == beforeUpgrade + 3 - 32,
        "install settles prior cycles at the old rate");
    Require(p.Collect(7096) == 0 && p.Collect(7097) == 2, "new rate after a full installed cycle");
    const std::int64_t farFuture = std::numeric_limits<std::int64_t>::max() - 12;
    Require(p.Collect(farFuture) == 300 && p.paidThrough == farFuture,
        "offline accrual capped at 150 periods per machine level");
    Require(p.Collect(farFuture) == 0 && p.Collect(1) == 0, "capped grant cannot be replayed");
    Require(p.Collect(std::numeric_limits<std::int64_t>::max()) == 2, "timestamp limit is safe");
}

void TestContracts()
{
    LabProgress p;
    Require(p.Finish(-1, true, 100) == 0 && p.Finish(1, true, 100) == 0 &&
        p.highScore == 0 && p.unlocked == 0, "locked or invalid contract is ignored");
    Require(p.Finish(0, false, 7) == 0 && p.highScore == 7 && p.unlocked == 0,
        "unfinished contract records best score only");
    Require(p.Finish(0, true, 12) == 24 && p.unlocked == 1, "first contract unlocks second");
    Require(p.Finish(1, true, 11) == 42 && p.unlocked == 2 && p.highScore == 12,
        "second contract unlocks final; previous high score survives");
    Require(p.Finish(2, true, 45) == 72 && p.medals == 1 && p.highScore == 45,
        "final contract awards a medal");
    Require(p.Finish(0, true, 2) == 24 && p.medals == 1 && p.unlocked == 2,
        "replay cannot regress unlocked contracts");
    Require(p.Finish(2, true, 45) == 72 && p.medals == 2, "each final victory earns a medal");
}

void TestDamagedAndLegacyState()
{
    LabProgress p;
    p.credits = -30;
    p.levels[0] = -1;
    p.levels[1] = 900;
    p.levels[2] = 3;
    p.highScore = -5;
    p.unlocked = 38;
    p.medals = -1;
    p.paidThrough = std::numeric_limits<std::int64_t>::min();
    p.Normalize();
    Require(p.credits == 0 && p.levels[0] == 0 && p.levels[1] == 5 &&
        p.unlocked == 2 && p.medals == 0 && p.highScore == 0 && p.paidThrough == 0,
        "sanitize persistent values before use");
    Require(p.Collect(666) == 0 && p.Collect(678) == 3, "rebase legacy machine with no clock");
    p.credits = std::numeric_limits<int>::max() - 2;
    Require(p.Award(-50) == 0 && p.Award(std::numeric_limits<int>::max()) == 2 &&
        p.Award(1) == 0, "credit saturation");
    p.medals = std::numeric_limits<int>::max();
    Require(p.Finish(2, true, 50) == 0 && p.medals == std::numeric_limits<int>::max(),
        "medal supply saturates and payout reports actual credit");
}
}

int main()
{
    TestShop();
    TestMachineClock();
    TestContracts();
    TestDamagedAndLegacyState();
    std::puts("PASS: upgrades, offline cap, rollback, clock bounds, medals, unlocks, legacy state and saturation");
}
