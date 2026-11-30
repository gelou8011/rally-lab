#pragma once

#include <cstdint>
#include <deque>

namespace rally
{
// World position is in centimetres. The player looks along +X.
struct Vec3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

enum class Phase { Ready, Incoming, Outgoing, Finished };
enum class Kind { Serve, PlayerHit, RobotHit, TableBounce, Net, LegalReturn, PlayerWin, PlayerMiss };

struct Event
{
    Kind kind;
    Vec3 position;
    int rally;
    double quality;
};

class RallySim
{
public:
    static constexpr double HalfLength = 137.0;
    static constexpr double HalfWidth = 76.25;
    static constexpr double TableHeight = 76.0;
    static constexpr double NetHeight = 15.25;
    static constexpr double BallRadius = 2.0;
    static constexpr double RobotX = 153.0;
    static constexpr double FixedStep = 1.0 / 240.0;

    void Reset(std::uint32_t seed = 1);
    void Serve(int difficulty = 0);
    void Update(double dtSeconds);
    bool CanHit(Vec3 paddleCenter, double assistCm = 0.0) const;

    // aimY [-1,1], aimDepth/power [0,1], spin [-1,1] (positive = topspin).
    // assistCm widens the paddle's contact envelope. An early/late swing costs
    // the caller's swing animation, but only a legal contact changes the ball.
    bool Swing(Vec3 paddleCenter, double aimY, double aimDepth,
               double power, double spin, double assistCm = 0.0);
    bool PollEvent(Event& out);

    Vec3 Ball() const { return ball_; }
    Vec3 Velocity() const { return velocity_; }
    Vec3 Robot() const { return robot_; }
    Phase State() const { return phase_; }
    int Rally() const { return rally_; }

private:
    bool ContactQuality(Vec3 paddleCenter, double assistCm, double& outQuality) const;
    void Step();
    void Fly(double seconds);
    void LaunchTo(double targetX, double targetY, double flightTime);
    void FeedPlayer(bool opening);
    void Land();
    void ReachRobot();
    void Finish(bool won);
    void Emit(Kind kind);
    double RandomSigned();
    double Gravity() const;

    Vec3 ball_{RobotX, 0.0, 114.0};
    Vec3 velocity_{};
    Vec3 robot_{RobotX, 0.0, 114.0};
    Phase phase_ = Phase::Ready;
    std::uint32_t random_ = 1;
    std::uint64_t serves_ = 0;
    int difficulty_ = 0;
    int rally_ = 0;
    int bounces_ = 0;
    double spin_ = 0.0;
    double quality_ = 0.0;
    double accumulated_ = 0.0;
    double robotDelay_ = 0.0;
    std::deque<Event> events_;
};
}
