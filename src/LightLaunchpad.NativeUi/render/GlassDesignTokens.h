#pragma once

#include <d2d1.h>

#include <algorithm>
#include <cmath>

namespace llp::design
{

// ============================================================================
// Liquid Glass 2.0 Unified Design Tokens (Shared by D2D / DX11 / DynamicPill)
// ============================================================================

inline D2D1_COLOR_F Rgba(int r, int g, int b, float a = 1.0f)
{
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

struct GlassTokens
{
    static constexpr float kTier0RadiusDip = 16.0f; // Ambient Shell (Spotlight / Clipboard / Vault)
    static constexpr float kTier1RadiusDip = 10.0f; // Cards / Rows / Settings Groups
    static constexpr float kTier2RadiusDip = 6.0f;  // Pills / Keycaps

    // Semantic Accent Colors
    static D2D1_COLOR_F AccentFocus(float a = 1.0f)   { return Rgba(56, 189, 248, a); }  // Ice Blue
    static D2D1_COLOR_F AccentSuccess(float a = 1.0f) { return Rgba(52, 211, 153, a); }  // Emerald (AutoClicker)
    static D2D1_COLOR_F AccentAmber(float a = 1.0f)   { return Rgba(251, 191, 36, a); }  // Amber (KeepAwake / Vault)
    static D2D1_COLOR_F AccentViolet(float a = 1.0f)  { return Rgba(167, 139, 250, a); } // Violet (Pin Image)
    static D2D1_COLOR_F AccentDanger(float a = 1.0f)  { return Rgba(248, 113, 113, a); } // Coral Red

    // Surface & Rim
    static D2D1_COLOR_F PillBgDark(float a = 0.88f)   { return Rgba(14, 18, 28, a); }
    static D2D1_COLOR_F PillRimBright(float a = 0.65f){ return Rgba(255, 255, 255, a); }
    static D2D1_COLOR_F TextPrimary(float a = 0.96f)  { return Rgba(244, 248, 255, a); }
    static D2D1_COLOR_F TextMuted(float a = 0.72f)    { return Rgba(148, 163, 184, a); }
};

// ============================================================================
// Closed-Form Damped Harmonic Spring Solver (Apple HIG Motion Tokens)
// ============================================================================

struct SpringSpec
{
    float responseSec = 0.32f;     // Natural period proxy
    float dampingFraction = 0.82f; // <1 underdamped, ==1 critically damped

    static constexpr SpringSpec Buoyant() { return { 0.32f, 0.82f }; } // Float-in overlays
    static constexpr SpringSpec Snappy()  { return { 0.20f, 0.88f }; } // Pill morph / selection glide
    static constexpr SpringSpec Tactile() { return { 0.18f, 0.72f }; } // Press / bounce feedback
};

class SpringSolver
{
public:
    explicit SpringSolver(float initial = 0.0f, SpringSpec spec = SpringSpec::Snappy())
        : value_(initial), target_(initial), velocity_(0.0f), spec_(spec) {}

    void SetSpec(SpringSpec spec) { spec_ = spec; }
    void SnapTo(float v) { value_ = v; target_ = v; velocity_ = 0.0f; }
    void SetTarget(float target) { target_ = target; }
    void AddVelocity(float dv) { velocity_ += dv; }

    float Value() const { return value_; }
    float Target() const { return target_; }
    float Velocity() const { return velocity_; }

    bool IsSettled(float posEps = 0.002f, float velEps = 0.01f) const
    {
        return std::abs(target_ - value_) <= posEps && std::abs(velocity_) <= velEps;
    }

    // Closed-form exact analytical step (unconditionally stable for any dt > 0, preserves C1 continuity on retarget)
    float Step(float dtSec, bool reducedMotion = false)
    {
        if (reducedMotion || dtSec <= 0.0f)
        {
            if (reducedMotion) SnapTo(target_);
            return value_;
        }
        const float dt = std::min(dtSec, 0.05f);
        const float omega = (2.0f * 3.14159265f) / std::max(0.04f, spec_.responseSec);
        const float zeta = std::clamp(spec_.dampingFraction, 0.25f, 2.0f);
        const float x0 = value_ - target_;
        const float v0 = velocity_;

        if (std::abs(x0) < 1e-5f && std::abs(v0) < 1e-5f)
        {
            value_ = target_;
            velocity_ = 0.0f;
            return value_;
        }

        if (zeta < 0.999f)
        {
            // Underdamped analytical solution
            const float wd = omega * std::sqrt(1.0f - zeta * zeta);
            const float decay = std::exp(-zeta * omega * dt);
            const float c1 = x0;
            const float c2 = (v0 + zeta * omega * x0) / wd;
            const float cosT = std::cos(wd * dt);
            const float sinT = std::sin(wd * dt);
            const float x = decay * (c1 * cosT + c2 * sinT);
            const float v = decay * ((c2 * wd - c1 * zeta * omega) * cosT - (c1 * wd + c2 * zeta * omega) * sinT);
            value_ = target_ + x;
            velocity_ = v;
        }
        else if (zeta > 1.001f)
        {
            // Overdamped exact analytical solution (two distinct real negative roots)
            const float s = std::sqrt(zeta * zeta - 1.0f);
            const float r1 = -omega * (zeta - s);
            const float r2 = -omega * (zeta + s);
            const float c2 = (v0 - r1 * x0) / (r2 - r1);
            const float c1 = x0 - c2;
            const float e1 = std::exp(r1 * dt);
            const float e2 = std::exp(r2 * dt);
            value_ = target_ + (c1 * e1 + c2 * e2);
            velocity_ = c1 * r1 * e1 + c2 * r2 * e2;
        }
        else
        {
            // Critically damped analytical solution
            const float decay = std::exp(-omega * dt);
            const float c1 = x0;
            const float c2 = v0 + omega * x0;
            const float x = decay * (c1 + c2 * dt);
            const float v = decay * (c2 - omega * (c1 + c2 * dt));
            value_ = target_ + x;
            velocity_ = v;
        }

        if (IsSettled())
        {
            value_ = target_;
            velocity_ = 0.0f;
        }
        return value_;
    }

private:
    float value_ = 0.0f;
    float target_ = 0.0f;
    float velocity_ = 0.0f;
    SpringSpec spec_;
};

} // namespace llp::design
