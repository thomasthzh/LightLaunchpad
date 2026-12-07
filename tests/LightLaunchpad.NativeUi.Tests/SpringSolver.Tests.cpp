#include "render/GlassDesignTokens.h"

#include <cmath>
#include <iostream>

namespace
{
int g_pass = 0;
int g_fail = 0;

void Check(bool cond, const char* name)
{
    if (cond) ++g_pass;
    else { ++g_fail; std::cerr << "FAIL: " << name << "\n"; }
}
} // namespace

int main()
{
    // 1. Snappy spring converges cleanly from 0 -> 1 without NaN
    {
        llp::design::SpringSolver s(0.0f, llp::design::SpringSpec::Snappy());
        s.SetTarget(1.0f);
        for (int i = 0; i < 120; ++i) s.Step(1.0f / 60.0f);
        Check(std::isfinite(s.Value()) && std::abs(s.Value() - 1.0f) < 0.005f && s.IsSettled(), "Snappy converges to 1.0");
    }

    // 2. Mid-flight retargeting preserves C1 velocity continuity
    {
        llp::design::SpringSolver s(0.0f, llp::design::SpringSpec::Buoyant());
        s.SetTarget(100.0f);
        for (int i = 0; i < 6; ++i) s.Step(1.0f / 60.0f);
        const float midVal = s.Value();
        const float midVel = s.Velocity();
        Check(midVal > 0.0f && midVel > 0.0f, "Buoyant builds positive velocity");
        s.SetTarget(0.0f);
        s.Step(1.0f / 60.0f);
        Check(std::isfinite(s.Value()) && std::isfinite(s.Velocity()), "Retarget step remains finite");
        for (int i = 0; i < 180; ++i) s.Step(1.0f / 60.0f);
        Check(s.IsSettled() && std::abs(s.Value()) < 0.005f, "Retargeted spring settles at 0");
    }

    // 3. Reduced motion snaps immediately
    {
        llp::design::SpringSolver s(0.0f, llp::design::SpringSpec::Tactile());
        s.SetTarget(320.0f);
        s.Step(1.0f / 60.0f, true);
        Check(s.Value() == 320.0f && s.Velocity() == 0.0f && s.IsSettled(), "Reduced motion snaps immediately");
    }

    // 4. Critically damped (zeta = 1.0) converges monotonically without overshoot
    {
        llp::design::SpringSolver s(0.0f, llp::design::SpringSpec{ 0.25f, 1.0f });
        s.SetTarget(100.0f);
        bool overshot = false;
        for (int i = 0; i < 180; ++i)
        {
            s.Step(1.0f / 60.0f);
            if (s.Value() > 100.01f) overshot = true;
        }
        Check(!overshot && s.IsSettled() && std::abs(s.Value() - 100.0f) < 0.01f, "Critically damped settles without overshoot");
    }

    // 5. Overdamped (zeta = 1.5) exact analytical solution converges monotonically without overshoot
    {
        llp::design::SpringSolver s(0.0f, llp::design::SpringSpec{ 0.25f, 1.5f });
        s.SetTarget(100.0f);
        bool overshot = false;
        float prev = 0.0f;
        bool monotonic = true;
        for (int i = 0; i < 240; ++i)
        {
            s.Step(1.0f / 60.0f);
            if (s.Value() > 100.01f) overshot = true;
            if (s.Value() + 1e-4f < prev) monotonic = false;
            prev = s.Value();
        }
        Check(!overshot && monotonic && s.IsSettled() && std::abs(s.Value() - 100.0f) < 0.01f, "Overdamped (zeta=1.5) converges monotonically");
    }

    // 6. dt <= 0 is a safe no-op; huge dt = 2.0s is clamped stably without NaN/divergence
    {
        llp::design::SpringSolver s(10.0f, llp::design::SpringSpec::Buoyant());
        s.SetTarget(50.0f);
        s.Step(0.0f);
        s.Step(-0.5f);
        Check(s.Value() == 10.0f && s.Velocity() == 0.0f, "dt <= 0 is no-op");
        s.Step(2.0f);
        Check(std::isfinite(s.Value()) && s.Value() > 10.0f && s.Value() < 80.0f, "Huge dt=2.0s clamped stably");
    }

    // 7. SnapTo clears velocity and marks settled
    {
        llp::design::SpringSolver s(0.0f, llp::design::SpringSpec::Snappy());
        s.SetTarget(200.0f);
        s.Step(1.0f / 60.0f);
        s.SnapTo(152.0f);
        Check(s.Value() == 152.0f && s.Target() == 152.0f && s.Velocity() == 0.0f && s.IsSettled(), "SnapTo resets state cleanly");
    }

    std::cout << "SpringSolver tests: " << g_pass << "/" << (g_pass + g_fail) << " passed\n";
    return g_fail == 0 ? 0 : 1;
}
