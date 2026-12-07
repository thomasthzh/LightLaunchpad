#pragma once
// Minimal zero-dependency ImGui shim for LightLaunchpad LiquidDX11 glass core.
// Eliminates ~20,000 lines of unused Dear ImGui widgets/tables/fonts from the binary.

#include <cstdint>

using ImU32 = std::uint32_t;
using ImTextureID = std::uintptr_t;
struct ImDrawList;
struct ImFont;

#ifndef IM_ASSERT
#define IM_ASSERT(expr) ((void)0)
#endif

#ifndef IM_COL32_R_SHIFT
#define IM_COL32_R_SHIFT 0
#define IM_COL32_G_SHIFT 8
#define IM_COL32_B_SHIFT 16
#define IM_COL32_A_SHIFT 24
#define IM_COL32_A_MASK  0xFF000000u
#define IM_COL32(R,G,B,A) (((ImU32)(A)<<IM_COL32_A_SHIFT) | ((ImU32)(B)<<IM_COL32_B_SHIFT) | ((ImU32)(G)<<IM_COL32_G_SHIFT) | ((ImU32)(R)<<IM_COL32_R_SHIFT))
#endif

struct ImVec2
{
    float x = 0.0f;
    float y = 0.0f;
    constexpr ImVec2() = default;
    constexpr ImVec2(float _x, float _y) : x(_x), y(_y) {}
};

struct ImVec4
{
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
    constexpr ImVec4() = default;
    constexpr ImVec4(float _x, float _y, float _z, float _w) : x(_x), y(_y), z(_z), w(_w) {}
};

struct ImGuiIO
{
    float DeltaTime = 1.0f / 60.0f;
    const char* IniFilename = nullptr;
    const char* LogFilename = nullptr;
};

struct ImGuiContext
{
    ImGuiIO IO;
};

namespace ImGui
{
inline thread_local ImGuiContext* g_currentContext = nullptr;

inline ImGuiContext* CreateContext()
{
    auto* ctx = new ImGuiContext();
    g_currentContext = ctx;
    return ctx;
}
inline void SetCurrentContext(ImGuiContext* ctx) { g_currentContext = ctx; }
inline ImGuiIO& GetIO()
{
    static thread_local ImGuiIO fallback;
    return g_currentContext ? g_currentContext->IO : fallback;
}
inline void DestroyContext(ImGuiContext* ctx)
{
    if (g_currentContext == ctx) g_currentContext = nullptr;
    delete ctx;
}
} // namespace ImGui
