#include "core/CommandRegistry.h"

#include <iostream>
#include <string>

namespace
{
int g_pass = 0;
int g_fail = 0;

void Check(bool cond, const char* name)
{
    if (cond) { ++g_pass; }
    else { ++g_fail; std::cerr << "FAIL: " << name << "\n"; }
}
} // namespace

int main()
{
    llp::core::CommandRegistry reg;
    reg.RegisterProvider(llp::core::CreateDiscoveryProvider());
    reg.RegisterProvider(llp::core::CreateWindowSwitchProvider());
    reg.RegisterProvider(llp::core::CreateProcessKillProvider());
    reg.RegisterProvider(llp::core::CreateCalculatorProvider());

    // 1. Discovery provider ("?" and full-width "？") returns fillQueryText without closing
    {
        llp::core::QueryContext ctx;
        ctx.rawQuery = L"?";
        bool exclusive = false;
        const auto res = reg.DispatchQuery(ctx, exclusive);
        Check(exclusive, "discovery claims exclusive prefix");
        Check(res.size() >= 6, "discovery returns cheat-sheet entries");
        Check(!res[0].fillQueryText.empty() && !res[0].secondaryActions.empty(), "discovery fills query and exposes Ctrl+K action");

        ctx.rawQuery = L"？";
        const auto resFw = reg.DispatchQuery(ctx, exclusive);
        Check(exclusive && resFw.size() >= 6, "full-width question mark triggers discovery");
    }

    // 2. Calculator & Dev Micro-Tools provider ("=", "=pwd 20", "128*36") & allowCalculator=false guard
    {
        llp::core::QueryContext ctx;
        ctx.rawQuery = L"=";
        bool exclusive = false;
        const auto hint = reg.DispatchQuery(ctx, exclusive);
        Check(exclusive && hint.size() == 1 && !hint[0].fillQueryText.empty(), "bare '=' returns helpful tip");

        ctx.rawQuery = L"=pwd 20";
        const auto res = reg.DispatchQuery(ctx, exclusive);
        Check(exclusive, "explicit '=' claims exclusive prefix");
        Check(res.size() == 1 && res[0].copyPayload.size() == 20, "pwd 20 payload length");
        Check(res[0].secondaryActions.size() >= 2, "calc has secondary Ctrl+K actions");

        ctx.allowCalculator = false;
        const auto disabledRes = reg.DispatchQuery(ctx, exclusive);
        Check(!exclusive && disabledRes.empty(), "allowCalculator=false disables '=' exclusive hijack");

        ctx.allowCalculator = true;
        ctx.rawQuery = L"128*36";
        const auto mathRes = reg.DispatchQuery(ctx, exclusive);
        Check(!exclusive, "implicit math does not block apps");
        Check(mathRes.size() == 1 && mathRes[0].copyPayload == L"4608", "implicit math evaluates 4608");
    }

    // 3. Strict O(1) prefix pruning (plain words must NOT trigger window/process enumeration or exclusive mode)
    {
        for (const wchar_t* q : { L"chrome", L"w", L"word", L"kill", L"killer" })
        {
            llp::core::QueryContext ctx;
            ctx.rawQuery = q;
            bool exclusive = false;
            const auto res = reg.DispatchQuery(ctx, exclusive);
            Check(!exclusive && res.empty(), "plain query pruned with zero provider hit");
        }
    }

    // 4. Window switcher ("w ") and Process killer ("kill ")
    {
        llp::core::QueryContext ctx;
        ctx.rawQuery = L"w ";
        bool exclusive = false;
        const auto wRes = reg.DispatchQuery(ctx, exclusive);
        Check(exclusive, "w prefix claims exclusive mode");
        if (!wRes.empty()) Check(wRes[0].secondaryActions.size() >= 7, "window entry exposes full snap/top/alpha actions");

        ctx.rawQuery = L"kill ";
        const auto kRes = reg.DispatchQuery(ctx, exclusive);
        Check(exclusive, "kill claims exclusive prefix");
        Check(!kRes.empty() && kRes[0].secondaryActions.size() >= 2, "kill lists processes with Ctrl+K actions");
    }

    // 5. Builtin action dispatch
    {
        bool called = false;
        reg.RegisterBuiltinAction(L"test_act", [&](const std::wstring& arg, const llp::core::QueryContext&, std::wstring& out) {
            called = (arg == L"42");
            out = L"done";
            return true;
        });
        llp::core::QueryContext ctx;
        std::wstring out;
        Check(reg.InvokeBuiltin(L"test_act", L"42", ctx, out) && called && out == L"done", "builtin action dispatch");
    }

    std::cout << "CommandRegistry tests: " << g_pass << "/" << (g_pass + g_fail) << " passed\n";
    return g_fail == 0 ? 0 : 1;
}
