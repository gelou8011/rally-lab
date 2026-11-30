#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

namespace rally
{
struct LabProgress
{
    int credits = 0;
    int levels[3]{};
    int unlocked = 0;
    int medals = 0;
    int highScore = 0;
    std::int64_t paidThrough = 0;

    void Normalize()
    {
        credits = std::max(credits, 0);
        for (int& level : levels)
            level = std::clamp(level, 0, 5);
        unlocked = std::clamp(unlocked, 0, 2);
        medals = std::max(medals, 0);
        highScore = std::max(highScore, 0);
        paidThrough = std::max<std::int64_t>(paidThrough, 0);
    }

    // Zero means there is no purchasable level for this slot.
    int Price(int slot) const
    {
        static constexpr int Prices[3][5] = {
            {12, 20, 32, 52, 84},
            {16, 26, 42, 68, 110},
            {20, 32, 52, 84, 136}
        };
        if (slot < 0 || slot >= 3 || levels[slot] >= 5)
            return 0;
        return Prices[slot][std::max(0, levels[slot])];
    }

    int Award(int amount)
    {
        credits = std::max(0, credits);
        const int accepted = std::clamp(amount, 0, std::numeric_limits<int>::max() - credits);
        credits += accepted;
        return accepted;
    }

    int Collect(std::int64_t utc)
    {
        Normalize();
        if (utc <= 0 || utc <= paidThrough)
            return 0;
        if (levels[2] == 0 || paidThrough == 0)
        {
            paidThrough = utc;
            return 0;
        }

        constexpr std::int64_t Interval = 12;
        constexpr std::int64_t OfflineLimit = 30 * 60;
        const std::int64_t elapsed = std::min(utc - paidThrough, OfflineLimit);
        const auto cycles = static_cast<int>(elapsed / Interval);
        paidThrough = utc - elapsed % Interval;
        return Award(cycles * levels[2]);
    }

    bool Buy(int slot, std::int64_t utc)
    {
        Normalize();
        const int price = Price(slot);
        if (price == 0 || (slot == 2 && utc <= 0))
            return false;

        // Earnings up to this timestamp accrue at the previous installed rate.
        Collect(utc);
        if (credits < price)
            return false;
        credits -= price;
        ++levels[slot];
        if (slot == 2)
            paidThrough = std::max(paidThrough, utc);
        return true;
    }

    // The match owns its terminal transition and calls this once per contract.
    int Finish(int tier, bool won, int score)
    {
        Normalize();
        if (tier < 0 || tier > unlocked)
            return 0;
        highScore = std::max(highScore, score);
        if (!won)
            return 0;
        static constexpr int Rewards[3] = {24, 42, 72};
        unlocked = std::max(unlocked, std::min(tier + 1, 2));
        if (tier == 2 && medals < std::numeric_limits<int>::max())
            ++medals;
        return Award(Rewards[tier]);
    }
};
}
