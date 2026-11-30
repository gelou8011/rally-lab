#include "RallySim.h"

#include <algorithm>
#include <cmath>

namespace rally
{
namespace
{
constexpr double SurfaceZ = RallySim::TableHeight + RallySim::BallRadius;
constexpr double NetTop = RallySim::TableHeight + RallySim::NetHeight;
constexpr double NetHalfWidth = RallySim::HalfWidth + 15.25;

double MoveToward(double from, double to, double distance)
{
    return from + std::clamp(to - from, -distance, distance);
}

double Squared(double value) { return value * value; }
}

void RallySim::Reset(std::uint32_t seed)
{
    *this = RallySim{};
    random_ = seed;
}

double RallySim::RandomSigned()
{
    random_ = random_ * 1664525u + 1013904223u;
    return static_cast<double>(random_ >> 8) / 8388607.5 - 1.0;
}

double RallySim::Gravity() const
{
    // An arcade Magnus approximation. At the same horizontal speed, a
    // topspin shot dips sooner and kicks farther forward off the table.
    return 981.0 + spin_ * std::min(180.0, std::abs(velocity_.x) * 0.25);
}

void RallySim::LaunchTo(double targetX, double targetY, double flightTime)
{
    velocity_.x = (targetX - ball_.x) / flightTime;
    velocity_.y = (targetY - ball_.y) / flightTime;
    velocity_.z = (SurfaceZ - ball_.z) / flightTime + 0.5 * Gravity() * flightTime;
    bounces_ = 0;
}

void RallySim::FeedPlayer(bool opening)
{
    const bool firstBall = opening && serves_ == 0;
    const double intendedY = firstBall ? 0.0 : RandomSigned() * (34.0 + difficulty_ * 12.0);
    const double targetX = -86.0 + RandomSigned() * (7.0 + 2.5 * difficulty_);
    // A robot returning from a wide corner can otherwise send its next legal
    // landing on a diagonal that takes the ball outside the player's controls.
    const double landingFraction = (targetX - ball_.x) / (-154.0 - ball_.x);
    const double interceptY = std::clamp(ball_.y + (intendedY - ball_.y) / landingFraction,
                                         -88.0, 88.0);
    const double targetY = ball_.y + (interceptY - ball_.y) * landingFraction;
    const double flightTime = 0.54 - 0.043 * difficulty_ + RandomSigned() * 0.016;
    spin_ = RandomSigned() * (0.12 + 0.18 * difficulty_);
    phase_ = Phase::Incoming;
    LaunchTo(targetX, targetY, flightTime);
    Emit(opening ? Kind::Serve : Kind::RobotHit);
}

void RallySim::Serve(int difficulty)
{
    if (phase_ == Phase::Incoming || phase_ == Phase::Outgoing)
        return;

    difficulty_ = std::clamp(difficulty, 0, 2);
    rally_ = 0;
    quality_ = 0.0;
    accumulated_ = 0.0;
    robot_ = {RobotX, 0.0, 114.0};
    ball_ = robot_;
    FeedPlayer(true);
    ++serves_;
}

bool RallySim::ContactQuality(Vec3 paddleCenter, double assistCm, double& outQuality) const
{
    if (phase_ != Phase::Incoming || bounces_ != 1)
        return false;
    if (!std::isfinite(paddleCenter.x) || !std::isfinite(paddleCenter.y) ||
        !std::isfinite(paddleCenter.z) || !std::isfinite(assistCm))
        return false;

    // The X extent represents the distance swept by the animated stroke.
    const double assist = std::clamp(assistCm, 0.0, 20.0);
    const double timing = std::abs(ball_.x - paddleCenter.x) / (27.0 + assist);
    const double faceOffset = std::sqrt(
        Squared((ball_.y - paddleCenter.y) / (14.0 + assist)) +
        Squared((ball_.z - paddleCenter.z) / (17.0 + assist)));
    if (timing > 1.0 || faceOffset > 1.0)
        return false;

    outQuality = std::clamp(1.0 - 0.55 * timing - 0.45 * faceOffset, 0.0, 1.0);
    return true;
}

bool RallySim::CanHit(Vec3 paddleCenter, double assistCm) const
{
    double quality = 0.0;
    return ContactQuality(paddleCenter, assistCm, quality);
}

bool RallySim::Swing(Vec3 paddleCenter, double aimY, double aimDepth,
                     double power, double spin, double assistCm)
{
    if (!std::isfinite(aimY) || !std::isfinite(aimDepth) || !std::isfinite(power) ||
        !std::isfinite(spin) || !ContactQuality(paddleCenter, assistCm, quality_))
        return false;

    const double strength = std::clamp(power, 0.0, 1.0);
    spin_ = std::clamp(spin, -1.0, 1.0);
    const double scatter = (1.0 - quality_) * 14.0;
    const double targetY = std::clamp(aimY, -1.0, 1.0) * 71.0 + RandomSigned() * scatter;
    const double targetX = 32.0 + std::clamp(aimDepth, 0.0, 1.0) * 97.0 +
        (strength - 0.5) * 15.0 + RandomSigned() * scatter;
    const double flightTime = 0.66 - strength * 0.35;
    phase_ = Phase::Outgoing;
    robotDelay_ = 0.24 - 0.06 * difficulty_;
    LaunchTo(targetX, targetY, flightTime);
    Emit(Kind::PlayerHit);
    return true;
}

void RallySim::Update(double dtSeconds)
{
    if (!std::isfinite(dtSeconds) || dtSeconds <= 0.0 ||
        phase_ == Phase::Ready || phase_ == Phase::Finished)
        return;

    accumulated_ += dtSeconds;
    while (accumulated_ + 1e-12 >= FixedStep && phase_ != Phase::Finished)
    {
        accumulated_ -= FixedStep;
        Step();
    }
}

void RallySim::Fly(double seconds)
{
    const double acceleration = Gravity();
    ball_.x += velocity_.x * seconds;
    ball_.y += velocity_.y * seconds;
    ball_.z += velocity_.z * seconds - 0.5 * acceleration * seconds * seconds;
    velocity_.z -= acceleration * seconds;
}

void RallySim::Step()
{
    if (phase_ == Phase::Outgoing)
    {
        robotDelay_ -= FixedStep;
        if (robotDelay_ <= 0.0)
        {
            const double travel = (RobotX - ball_.x) / velocity_.x;
            const double meetY = std::clamp(ball_.y + velocity_.y * travel, -86.0, 86.0);
            robot_.y = MoveToward(robot_.y, meetY, (115.0 + difficulty_ * 68.0) * FixedStep);
            const double meetZ = std::clamp(
                ball_.z + velocity_.z * travel - 0.5 * Gravity() * travel * travel,
                85.0, 150.0);
            if (bounces_ == 1)
                robot_.z = MoveToward(robot_.z, meetZ, 260.0 * FixedStep);
        }
    }
    else
    {
        robot_.y = MoveToward(robot_.y, 0.0, 68.0 * FixedStep);
        robot_.z = MoveToward(robot_.z, 114.0, 90.0 * FixedStep);
    }

    // Resolve the earliest intersection and then integrate the remainder.
    // A fast shot can meet the net and the table in the same rendered frame.
    enum class Contact { None, Net, Surface, Robot };
    double remaining = FixedStep;
    while (remaining > 1e-12 && phase_ != Phase::Finished)
    {
        Contact contact = Contact::None;
        double next = remaining;
        const double netFace = velocity_.x > 0.0 ? -BallRadius : BallRadius;
        const double toNet = (netFace - ball_.x) / velocity_.x;
        if (toNet >= 0.0 && toNet <= next)
        {
            const double netZ = ball_.z + velocity_.z * toNet - 0.5 * Gravity() * toNet * toNet;
            const double netY = ball_.y + velocity_.y * toNet;
            if (netZ <= NetTop + BallRadius && netZ >= TableHeight - BallRadius &&
                std::abs(netY) <= NetHalfWidth + BallRadius)
            {
                contact = Contact::Net;
                next = toNet;
            }
        }

        const double g = Gravity();
        const double discriminant = Squared(velocity_.z) + 2.0 * g * (ball_.z - SurfaceZ);
        if (discriminant >= 0.0)
        {
            const double toSurface = (velocity_.z + std::sqrt(discriminant)) / g;
            if (toSurface >= 0.0 && toSurface <= next)
            {
                const double touchX = ball_.x + velocity_.x * toSurface;
                const double touchY = ball_.y + velocity_.y * toSurface;
                const bool overTable = std::abs(touchX) <= HalfLength && std::abs(touchY) <= HalfWidth;
                if (overTable || bounces_ == 0)
                {
                    contact = Contact::Surface;
                    next = toSurface;
                }
            }
        }

        if (phase_ == Phase::Outgoing)
        {
            const double toRobot = (RobotX - ball_.x) / velocity_.x;
            if (toRobot >= 0.0 && toRobot <= next)
            {
                contact = Contact::Robot;
                next = toRobot;
            }
        }

        Fly(next);
        remaining -= next;
        switch (contact)
        {
        case Contact::Net:
            Emit(Kind::Net);
            Finish(phase_ == Phase::Incoming);
            break;
        case Contact::Surface:
            Land();
            break;
        case Contact::Robot:
            ReachRobot();
            break;
        case Contact::None:
            break;
        }
    }

    if (phase_ != Phase::Finished && (ball_.x < -203.0 || ball_.z <= BallRadius))
        Finish(phase_ == Phase::Incoming ? bounces_ == 0 : bounces_ > 0);
}

void RallySim::Land()
{
    ball_.z = SurfaceZ;
    const bool onTable = std::abs(ball_.x) <= HalfLength && std::abs(ball_.y) <= HalfWidth;
    if (!onTable)
    {
        Finish(phase_ == Phase::Incoming);
        return;
    }

    Emit(Kind::TableBounce);
    const bool correctHalf = phase_ == Phase::Incoming ? ball_.x < 0.0 : ball_.x > 0.0;
    if (!correctHalf || bounces_ > 0)
    {
        Finish(bounces_ > 0 ? phase_ == Phase::Outgoing : phase_ == Phase::Incoming);
        return;
    }

    ++bounces_;
    velocity_.z *= -(0.80 - spin_ * 0.075);
    velocity_.x *= 0.94 + spin_ * 0.10;
    velocity_.y *= 0.94 + spin_ * 0.10;
    spin_ *= 0.72;
    if (phase_ == Phase::Outgoing)
    {
        ++rally_;
        Emit(Kind::LegalReturn);
    }
}

void RallySim::ReachRobot()
{
    if (bounces_ == 0)
    {
        Finish(false);
        return;
    }
    if (std::abs(ball_.y - robot_.y) > 15.0 + difficulty_ * 2.5 ||
        std::abs(ball_.z - robot_.z) > 26.0)
    {
        Finish(true);
        return;
    }
    robot_ = ball_;
    FeedPlayer(false);
}

void RallySim::Finish(bool won)
{
    phase_ = Phase::Finished;
    velocity_ = {};
    Emit(won ? Kind::PlayerWin : Kind::PlayerMiss);
}

void RallySim::Emit(Kind kind)
{
    events_.push_back({kind, ball_, rally_, quality_});
}

bool RallySim::PollEvent(Event& out)
{
    if (events_.empty())
        return false;
    out = events_.front();
    events_.pop_front();
    return true;
}
}
