#include "../Source/RallyLab/Domain/RallySim.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

using rally::Event;
using rally::Kind;
using rally::Phase;
using rally::RallySim;
using rally::Vec3;

namespace
{
void Require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

std::vector<Event> Drain(RallySim& sim)
{
    std::vector<Event> result;
    Event event{};
    while (sim.PollEvent(event))
        result.push_back(event);
    return result;
}

int Count(const std::vector<Event>& events, Kind kind)
{
    return static_cast<int>(std::count_if(events.begin(), events.end(),
        [kind](const Event& event) { return event.kind == kind; }));
}

void ToIncomingX(RallySim& sim, double x)
{
    for (int i = 0; i < 500 && sim.State() == Phase::Incoming && sim.Ball().x > x; ++i)
        sim.Update(RallySim::FixedStep);
    Require(sim.State() == Phase::Incoming && sim.Ball().x <= x, "reachable contact plane");
}

void TestIdleAndMiss()
{
    RallySim sim;
    sim.Update(5.0);
    Require(sim.State() == Phase::Ready, "ready ball stays parked");
    Require(!sim.Swing(sim.Ball(), 0.0, 0.5, 0.5, 0.0), "cannot hit before serving");
    sim.Serve(0);
    sim.Serve(2);
    Require(!sim.Swing(sim.Ball(), 0.0, 0.5, 0.5, 0.0), "cannot volley a feed");
    sim.Update(2.0);
    Require(sim.State() == Phase::Finished, "unreturned ball is terminal");
    sim.Update(30.0);
    const auto events = Drain(sim);
    Require(events.size() == 3 && events[0].kind == Kind::Serve &&
        events[1].kind == Kind::TableBounce && events[1].position.x < 0.0 &&
        events[2].kind == Kind::PlayerMiss, "single serve, bounce and miss in order");
    sim.Serve(2);
    Require(sim.Rally() == 0 && sim.State() == Phase::Incoming, "new point starts cleanly");
}

void TestFramePartition()
{
    RallySim small, large;
    small.Reset(832);
    large.Reset(832);
    small.Serve(2);
    large.Serve(2);
    small.Update(std::numeric_limits<double>::quiet_NaN());
    small.Update(-1);
    small.Update(0.0);
    for (int i = 0; i < 78; ++i)
        small.Update(1.0 / 120.0);
    large.Update(0.65);
    const Vec3 a = small.Ball(), b = large.Ball();
    Require(a.x == b.x && a.y == b.y && a.z == b.z && small.State() == large.State(),
        "frame partition preserves deterministic trajectory");
}

void TestContactAndAssistance()
{
    RallySim sim;
    sim.Serve();
    ToIncomingX(sim, -154.0);
    const Vec3 ball = sim.Ball();
    Require(ball.z > 78 && ball.z < 140, "opening feed reaches playable height");
    Require(!sim.Swing({ball.x, ball.y + 22, ball.z}, 0, 0.5, 0.5, 0),
        "outside paddle face misses");
    Require(!sim.CanHit({ball.x, ball.y + 22, ball.z}) &&
        sim.CanHit({ball.x, ball.y + 22, ball.z}, 10),
        "contact cue includes the same upgrade envelope as swing");
    Require(!sim.Swing(ball, std::numeric_limits<double>::quiet_NaN(), 0.5, 0.5, 0),
        "invalid input cannot corrupt trajectory");
    Require(sim.Swing({ball.x, ball.y + 22, ball.z}, 0, 0.5, 0.5, 0, 10),
        "contact upgrade expands reachable area");
    Require(!sim.Swing(ball, 0, 0.5, 0.5, 0), "one contact per stroke");
    Require(!sim.CanHit(ball, 10), "outgoing ball clears the contact cue");
    sim.Update(2.0);
    const auto events = Drain(sim);
    Require(Count(events, Kind::PlayerHit) == 1 && Count(events, Kind::LegalReturn) == 1,
        "one practice credit per legal return");
    Require(Count(events, Kind::RobotHit) == 1, "robot can rally a central shot");
    for (const Event& e : events)
        if (e.kind == Kind::LegalReturn)
            Require(e.rally == 1 && e.quality > 0.0 && e.quality < 1.0 &&
                e.position.x > 0 && e.position.z == 78.0, "credit records landing and quality");
}

void TestSustainedRallies()
{
    for (int difficulty = 0; difficulty <= 2; ++difficulty)
    {
        RallySim sim;
        sim.Reset(411);
        sim.Serve(difficulty);
        for (int stroke = 0; stroke < 12; ++stroke)
        {
            ToIncomingX(sim, -154.0);
            const Vec3 ball = sim.Ball();
            Require(std::abs(ball.y) <= 98.0 && ball.z >= 78.0 && ball.z <= 154.0,
                "robot feed is inside player's reach");
            Require(sim.Swing(ball, 0, 0.5, 0.5, 0.0), "centred stroke connects");
            for (int k = 0; k < 500 && sim.State() == Phase::Outgoing; ++k)
                sim.Update(RallySim::FixedStep);
            Require(sim.State() == Phase::Incoming && sim.Rally() == stroke + 1,
                "legal stroke yields a playable robot reply");
        }
    }
}

void TestSpin()
{
    RallySim top, cut;
    top.Serve();
    cut.Serve();
    ToIncomingX(top, -154.0);
    ToIncomingX(cut, -154.0);
    Require(top.Swing(top.Ball(), 0, 0.65, 0.6, 1), "topspin contact");
    Require(cut.Swing(cut.Ball(), 0, 0.65, 0.6, -1), "backspin contact");
    while (top.Rally() == 0 && top.State() == Phase::Outgoing) top.Update(RallySim::FixedStep);
    while (cut.Rally() == 0 && cut.State() == Phase::Outgoing) cut.Update(RallySim::FixedStep);
    Require(top.Rally() == 1 && cut.Rally() == 1, "both spins land on table");
    Require(top.Velocity().x > cut.Velocity().x + 50.0, "topspin kicks forward after bounce");
}

void TestExtremeFeeds()
{
    std::uint32_t random = 0;
    auto next = [&]() {
        random = random * 1664525u + 1013904223u;
        return static_cast<double>(random >> 8) / 16777215.0;
    };
    int returns = 0;
    for (int difficulty = 0; difficulty <= 2; ++difficulty)
    {
        for (unsigned sample = 0; sample < 160; ++sample)
        {
            RallySim sim;
            sim.Reset(sample == 0 ? 0u : 0xffffffffu - sample * 2654435761u);
            sim.Serve(difficulty);
            for (int stroke = 0; stroke < 14 && sim.State() == Phase::Incoming; ++stroke)
            {
                ToIncomingX(sim, -154);
                const Vec3 ball = sim.Ball();
                const Vec3 paddle{-154, std::clamp(ball.y, -98.0, 98.0),
                    std::clamp(ball.z, 78.0, 154.0)};
                Require(std::abs(ball.y) <= 98 && ball.z >= 78 && ball.z <= 154 &&
                    sim.CanHit(paddle), "cross-court robot return remains in reachable space");
                const double aim = 2.0 * next() - 1.0;
                const double depth = next();
                const double power = next();
                const double spin = 2.0 * next() - 1.0;
                Require(sim.Swing(paddle, aim, depth, power, spin), "contact cue predicts actual hit");
                for (int k = 0; k < 500 && sim.State() == Phase::Outgoing; ++k)
                    sim.Update(RallySim::FixedStep);
                ++returns;
            }
        }
    }
    Require(returns > 2000, "extreme seed sweep exercises thousands of feeds");
}

void TestRiskAndPlacement()
{
    bool net = false, wide = false, winner = false;
    for (unsigned seed = 1; seed <= 300 && !(net && wide && winner); ++seed)
    {
        for (int scenario = 0; scenario < 3; ++scenario)
        {
            RallySim sim;
            sim.Reset(seed);
            sim.Serve(0);
            ToIncomingX(sim, scenario == 0 ? -130.0 : -154.0);
            Vec3 paddle = sim.Ball();
            if (scenario == 1)
            {
                paddle.x -= 25.0;
                paddle.y -= 12.0;
            }
            const double aim = scenario == 0 ? 0.0 : 1.0;
            Require(sim.Swing(paddle, aim, scenario == 0 ? 0.0 : 0.9,
                scenario == 0 ? 1.0 : 0.55, scenario == 0 ? -1.0 : 0.0), "placement stroke connects");
            sim.Update(3.0);
            const auto events = Drain(sim);
            if (Count(events, Kind::Net))
            {
                net = true;
                Require(Count(events, Kind::LegalReturn) == 0 && Count(events, Kind::PlayerMiss) == 1,
                    "net costs the point and gives no credit");
            }
            if (events.back().kind == Kind::PlayerMiss && std::abs(events.back().position.y) > 76.25 &&
                Count(events, Kind::LegalReturn) == 0)
                wide = true;
            if (events.back().kind == Kind::PlayerWin && Count(events, Kind::LegalReturn) == 1)
                winner = true;
        }
    }
    Require(net, "a low flat stroke can catch the net");
    Require(wide, "an off-centre wide stroke can miss the table");
    Require(winner, "a well-placed legal drive can beat the returner");
}
}

int main()
{
    TestIdleAndMiss();
    TestFramePartition();
    TestContactAndAssistance();
    TestSustainedRallies();
    TestSpin();
    TestExtremeFeeds();
    TestRiskAndPlacement();
    std::puts("PASS: serve, miss, fixed-step replay, assistance, three rally levels, spin, net, wide and winner");
}
