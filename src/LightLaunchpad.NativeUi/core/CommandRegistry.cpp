#include "core/CommandRegistry.h"
#include "Hotwords.h"
#include "QuickTools.h"

#include <algorithm>
#include <cstdio>
#include <cwctype>

namespace llp::core
{
namespace
{

std::wstring Trim(const std::wstring& s)
{
    size_t b = 0;
    while (b < s.size() && std::iswspace(s[b])) ++b;
    size_t e = s.size();
    while (e > b && std::iswspace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

bool StartsWithIgnoreCase(const std::wstring& s, const std::wstring& prefix)
{
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i)
    {
        if (std::towlower(s[i]) != std::towlower(prefix[i])) return false;
    }
    return true;
}

// O(1) zero-allocation prefilter so normal app searches like "chrome" never allocate in EvaluateInlineCalculator
bool LooksLikeCalculatorOrUnitQuery(const std::wstring& q)
{
    if (q.empty()) return false;
    if (q[0] == L'=') return true;
    bool hasDigit = false;
    bool hasOpOrSpace = false;
    for (wchar_t c : q)
    {
        if (c >= L'0' && c <= L'9') hasDigit = true;
        else if (c == L'+' || c == L'-' || c == L'*' || c == L'/' || c == L'%' || c == L'^' || c == L'(' || c == L' ' || c == L'x' || c == L'X' || c == L'b' || c == L'B')
            hasOpOrSpace = true;
    }
    return hasDigit && hasOpOrSpace;
}

// 1. Command Discovery Provider ("?" or "？"): instant prefix cheat-sheet; Enter fills prefix directly into Spotlight
class DiscoveryProvider final : public ICommandProvider
{
public:
    ProviderCategory Category() const override { return ProviderCategory::Discovery; }
    bool IsExclusivePrefix(const QueryContext& ctx) const override
    {
        const std::wstring q = Trim(ctx.rawQuery);
        return ctx.isSpotlight && (q == L"?" || q == L"？");
    }
    bool Accepts(const QueryContext& ctx) const override { return IsExclusivePrefix(ctx); }
    void Query(const QueryContext& ctx, std::vector<CommandCandidate>& out) override
    {
        const bool zh = ctx.isChinese;
        struct GuideRow { const wchar_t* title; const wchar_t* sub; const wchar_t* fill; };
        const GuideRow rows[] = {
            { zh ? L"pw <站点> · 跨浏览器密码库" : L"pw <site> · Password Vault", zh ? L"AES-256-GCM 本地加密 · 支持浏览器/QQ/邮箱" : L"Local AES-256-GCM · Browsers/QQ/Mail", L"pw " },
            { zh ? L"w <关键词> · 窗口瞬切" : L"w <query> · Switch Window", zh ? L"Enter 填入 · Ctrl+K 分屏/置顶" : L"Enter Fill · Ctrl+K Snap/Top", L"w " },
            { zh ? L"kill <进程> · 结束进程" : L"kill <proc> · Kill Process", zh ? L"按内存排序 · Enter 填入" : L"Sorted by RAM · Enter Fill", L"kill " },
            { zh ? L"cb <关键词> · 剪贴板直搜" : L"cb <query> · Clipboard Search", zh ? L"聚焦栏检索历史 · Alt+V 全屏面板" : L"Inline history · Alt+V Panel", L"cb " },
            { zh ? L"= <表达式> · 开发微工具" : L"= <expr> · Dev Micro-Tools", zh ? L"=pwd / =uuid / =b64 / =sha256 / =json" : L"=pwd / =uuid / =b64 / =sha256 / =json", L"=pwd 20" },
            { zh ? L"> <指令> · 系统效率套件" : L"> <cmd> · System Commands", zh ? L">awake / >color / >timer / >bright / >click" : L">awake / >color / >timer / >bright / >click", L">" },
            { zh ? L"f <文件> · Everything 秒搜" : L"f <file> · Everything Files", zh ? L"零延迟本地全盘文件搜索" : L"Instant local file search", L"f " }
        };
        int idx = 0;
        for (const auto& r : rows)
        {
            CommandCandidate c;
            c.uniqueId = L"cmd:guide:" + std::to_wstring(idx);
            c.category = ProviderCategory::Discovery;
            c.title = r.title;
            c.subtitle = r.sub;
            c.copyPayload = r.fill;
            c.fillQueryText = r.fill;
            c.score = 60000 - idx;
            const std::wstring payload = r.fill;
            c.secondaryActions.push_back({
                L"copy_prefix", zh ? L"复制前缀到剪贴板" : L"Copy Prefix to Clipboard", L"Ctrl+C",
                [payload, zh](const QueryContext& qctx, std::wstring& st) {
                    llp::hotwords::CopyTextToClipboard(qctx.hostHwnd, payload);
                    st = zh ? L"已复制前缀示例" : L"Copied prefix";
                    return true;
                }
            });
            out.push_back(std::move(c));
            ++idx;
        }
    }
};

// 2. Inline Calculator & Dev Micro-Tools Provider (strictly respects allowCalculator + O(1) prefilter)
class CalculatorProvider final : public ICommandProvider
{
public:
    ProviderCategory Category() const override { return ProviderCategory::Calculator; }
    bool IsExclusivePrefix(const QueryContext& ctx) const override
    {
        return ctx.isSpotlight && ctx.allowCalculator && !ctx.rawQuery.empty() && ctx.rawQuery[0] == L'=';
    }
    bool Accepts(const QueryContext& ctx) const override
    {
        return ctx.isSpotlight && ctx.allowCalculator && LooksLikeCalculatorOrUnitQuery(ctx.rawQuery);
    }
    void Query(const QueryContext& ctx, std::vector<CommandCandidate>& out) override
    {
        if (!ctx.allowCalculator) return;
        const bool zh = ctx.isChinese;
        if (Trim(ctx.rawQuery) == L"=")
        {
            CommandCandidate tip;
            tip.uniqueId = L"cmd:calc:hint";
            tip.category = ProviderCategory::Calculator;
            tip.title = zh ? L"开发微工具 & 计算器" : L"Dev Micro-Tools & Calculator";
            tip.subtitle = L"=pwd 20 · =uuid · =b64 hi · =sha256 hi · =json · =ts";
            tip.fillQueryText = L"=pwd 20";
            tip.score = 55000;
            out.push_back(std::move(tip));
            return;
        }

        const auto calc = llp::hotwords::EvaluateInlineCalculator(ctx.rawQuery);
        if (!calc.valid) return;

        CommandCandidate c;
        c.uniqueId = L"cmd:calc:" + calc.copyValue;
        c.category = ProviderCategory::Calculator;
        c.title = L"= " + calc.displayValue;
        c.subtitle = calc.expression + (zh ? L" · Enter 复制 · Ctrl+K 更多" : L" · Enter Copy · Ctrl+K Actions");
        c.copyPayload = calc.copyValue;
        c.score = 55000;
        const std::wstring val = calc.copyValue;
        const std::wstring full = calc.expression + L" = " + calc.displayValue;
        c.execute = [val, zh](const QueryContext& qctx, std::wstring& statusOut) {
            llp::hotwords::CopyTextToClipboard(qctx.hostHwnd, val);
            statusOut = (zh ? L"已复制结果: " : L"Copied: ") + val;
            return true;
        };
        c.secondaryActions.push_back({
            L"copy_val", zh ? L"复制纯结果" : L"Copy Clean Result", L"Enter",
            [val, zh](const QueryContext& qctx, std::wstring& statusOut) {
                llp::hotwords::CopyTextToClipboard(qctx.hostHwnd, val);
                statusOut = zh ? L"已复制结果" : L"Copied result";
                return true;
            }
        });
        c.secondaryActions.push_back({
            L"copy_full", zh ? L"复制完整表达式与结果" : L"Copy Expression & Result", L"",
            [full, zh](const QueryContext& qctx, std::wstring& statusOut) {
                llp::hotwords::CopyTextToClipboard(qctx.hostHwnd, full);
                statusOut = zh ? L"已复制完整表达式" : L"Copied expression";
                return true;
            }
        });
        out.push_back(std::move(c));
    }
};

// 3. Window Switcher Provider ("w ") with unified Ctrl+K Window-Management Actions
class WindowSwitchProvider final : public ICommandProvider
{
public:
    ProviderCategory Category() const override { return ProviderCategory::WindowSwitch; }
    bool IsExclusivePrefix(const QueryContext& ctx) const override
    {
        return ctx.isSpotlight && StartsWithIgnoreCase(ctx.rawQuery, L"w ");
    }
    bool Accepts(const QueryContext& ctx) const override { return IsExclusivePrefix(ctx); }
    void Query(const QueryContext& ctx, std::vector<CommandCandidate>& out) override
    {
        const auto wins = llp::hotwords::EnumerateSwitchableWindows(ctx.rawQuery.substr(2), ctx.hostHwnd);
        const bool zh = ctx.isChinese;
        for (size_t i = 0; i < wins.size(); ++i)
        {
            const auto& win = wins[i];
            HWND target = win.hwnd;
            DWORD pid = 0;
            GetWindowThreadProcessId(target, &pid);

            CommandCandidate c;
            c.uniqueId = L"cmd:win:" + std::to_wstring(reinterpret_cast<uintptr_t>(target));
            c.category = ProviderCategory::WindowSwitch;
            c.title = win.title;
            c.subtitle = win.processName + (zh ? L" · Ctrl+K 分屏/置顶/结束" : L" · Ctrl+K Snap/Top/Kill");
            c.copyPayload = win.title;
            c.score = 50000 - static_cast<int>(i);
            c.execute = [target, zh](const QueryContext&, std::wstring& statusOut) {
                const bool ok = llp::hotwords::ActivateWindow(target);
                statusOut = ok ? (zh ? L"已切换窗口" : L"Window activated") : (zh ? L"窗口已失效" : L"Window unavailable");
                return ok;
            };

            c.secondaryActions.push_back({ L"left", zh ? L"靠左半屏" : L"Snap Left Half", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    llp::hotwords::ActivateWindow(target);
                    const bool ok = llp::quicktools::SnapWindow(target, llp::quicktools::WindowSnapMode::LeftHalf);
                    st = ok ? (zh ? L"已靠左半屏" : L"Snapped left") : (zh ? L"操作失败" : L"Failed");
                    return ok;
                }});
            c.secondaryActions.push_back({ L"right", zh ? L"靠右半屏" : L"Snap Right Half", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    llp::hotwords::ActivateWindow(target);
                    const bool ok = llp::quicktools::SnapWindow(target, llp::quicktools::WindowSnapMode::RightHalf);
                    st = ok ? (zh ? L"已靠右半屏" : L"Snapped right") : (zh ? L"操作失败" : L"Failed");
                    return ok;
                }});
            c.secondaryActions.push_back({ L"center", zh ? L"屏幕居中" : L"Center Window", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    llp::hotwords::ActivateWindow(target);
                    const bool ok = llp::quicktools::SnapWindow(target, llp::quicktools::WindowSnapMode::Center);
                    st = ok ? (zh ? L"已居中" : L"Centered") : (zh ? L"操作失败" : L"Failed");
                    return ok;
                }});
            c.secondaryActions.push_back({ L"topmost", zh ? L"切换置顶 (Always on Top)" : L"Toggle Always on Top", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    bool top = false;
                    const bool ok = llp::quicktools::ToggleWindowTopmost(target, top);
                    st = ok ? (top ? (zh ? L"已置顶" : L"Pinned on top") : (zh ? L"已取消置顶" : L"Unpinned")) : (zh ? L"置顶切换失败" : L"Toggle failed");
                    return ok;
                }});
            c.secondaryActions.push_back({ L"alpha80", zh ? L"设为半透明 (80%)" : L"Set Opacity 80%", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    const bool ok = llp::quicktools::SetWindowOpacityPercent(target, 80);
                    st = ok ? (zh ? L"不透明度已设为 80%" : L"Opacity set to 80%") : (zh ? L"透明度调整失败" : L"Opacity failed");
                    return ok;
                }});
            c.secondaryActions.push_back({ L"alpha100", zh ? L"恢复不透明 (100%)" : L"Restore Opacity 100%", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    const bool ok = llp::quicktools::SetWindowOpacityPercent(target, 100);
                    st = ok ? (zh ? L"已恢复不透明" : L"Opacity restored") : (zh ? L"透明度恢复失败" : L"Restore failed");
                    return ok;
                }});
            c.secondaryActions.push_back({ L"nextmon", zh ? L"移到下一块显示器" : L"Move to Next Monitor", L"",
                [target, zh](const QueryContext&, std::wstring& st) {
                    llp::hotwords::ActivateWindow(target);
                    const bool ok = llp::quicktools::SnapWindow(target, llp::quicktools::WindowSnapMode::NextMonitor);
                    st = ok ? (zh ? L"已移至下一屏" : L"Moved to next monitor") : (zh ? L"未检测到多显示器" : L"Single monitor");
                    return ok;
                }});
            if (pid > 4)
            {
                const std::wstring procName = win.processName;
                c.secondaryActions.push_back({ L"kill", zh ? L"结束该进程" : L"Terminate Process", L"",
                    [pid, procName, zh](const QueryContext&, std::wstring& st) {
                        const bool ok = llp::hotwords::TerminateProcessById(pid);
                        st = ok ? ((zh ? L"已结束 " : L"Terminated ") + procName) : (zh ? L"结束进程失败" : L"Terminate failed");
                        return ok;
                    }});
            }
            out.push_back(std::move(c));
        }
    }
};

// 4. Process Killer Provider ("kill ")
class ProcessKillProvider final : public ICommandProvider
{
public:
    ProviderCategory Category() const override { return ProviderCategory::ProcessKill; }
    bool IsExclusivePrefix(const QueryContext& ctx) const override
    {
        return ctx.isSpotlight && StartsWithIgnoreCase(ctx.rawQuery, L"kill ");
    }
    bool Accepts(const QueryContext& ctx) const override { return IsExclusivePrefix(ctx); }
    void Query(const QueryContext& ctx, std::vector<CommandCandidate>& out) override
    {
        const auto procs = llp::hotwords::EnumerateKillableProcesses(ctx.rawQuery.substr(5));
        const bool zh = ctx.isChinese;
        for (size_t i = 0; i < procs.size(); ++i)
        {
            const auto& p = procs[i];
            wchar_t memBuf[32]{};
            std::swprintf(memBuf, 32, L"%.1f MB", p.memoryMb);

            CommandCandidate c;
            c.uniqueId = L"cmd:kill:" + std::to_wstring(p.pid);
            c.category = ProviderCategory::ProcessKill;
            c.title = p.name;
            c.subtitle = L"PID " + std::to_wstring(p.pid) + L" · " + memBuf;
            c.copyPayload = std::to_wstring(p.pid);
            c.score = 50000 - static_cast<int>(i);
            const DWORD pid = p.pid;
            const std::wstring pname = p.name;
            c.execute = [pid, pname, zh](const QueryContext&, std::wstring& statusOut) {
                const bool ok = llp::hotwords::TerminateProcessById(pid);
                statusOut = ok ? ((zh ? L"已结束进程: " : L"Terminated: ") + pname) : ((zh ? L"无法结束进程: " : L"Failed to terminate: ") + pname);
                return ok;
            };
            c.secondaryActions.push_back({ L"copy_pid", zh ? L"复制 PID" : L"Copy PID", L"Ctrl+C",
                [pid, zh](const QueryContext& qctx, std::wstring& st) {
                    llp::hotwords::CopyTextToClipboard(qctx.hostHwnd, std::to_wstring(pid));
                    st = zh ? L"已复制 PID" : L"Copied PID";
                    return true;
                }});
            c.secondaryActions.push_back({ L"copy_name", zh ? L"复制进程名" : L"Copy Process Name", L"",
                [pname, zh](const QueryContext& qctx, std::wstring& st) {
                    llp::hotwords::CopyTextToClipboard(qctx.hostHwnd, pname);
                    st = zh ? L"已复制进程名" : L"Copied process name";
                    return true;
                }});
            out.push_back(std::move(c));
        }
    }
};

} // namespace

void CommandRegistry::Clear()
{
    providers_.clear();
    actions_.clear();
}

void CommandRegistry::RegisterProvider(std::unique_ptr<ICommandProvider> provider)
{
    if (provider) providers_.push_back(std::move(provider));
}

void CommandRegistry::RegisterBuiltinAction(const std::wstring& actionId, BuiltinActionFn fn)
{
    if (!actionId.empty() && fn) actions_[actionId] = std::move(fn);
}

bool CommandRegistry::InvokeBuiltin(const std::wstring& actionId, const std::wstring& arg, const QueryContext& ctx, std::wstring& statusOut) const
{
    auto it = actions_.find(actionId);
    if (it == actions_.end()) return false;
    return it->second(arg, ctx, statusOut);
}

std::vector<CommandCandidate> CommandRegistry::DispatchQuery(const QueryContext& ctx, bool& exclusiveMatched) const
{
    exclusiveMatched = false;
    std::vector<CommandCandidate> results;

    for (const auto& p : providers_)
    {
        if (p->Accepts(ctx) && p->IsExclusivePrefix(ctx))
        {
            exclusiveMatched = true;
            p->Query(ctx, results);
            break;
        }
    }
    if (!exclusiveMatched)
    {
        for (const auto& p : providers_)
        {
            if (p->Accepts(ctx)) p->Query(ctx, results);
        }
    }
    std::stable_sort(results.begin(), results.end(), [](const CommandCandidate& a, const CommandCandidate& b) {
        return a.score > b.score;
    });
    return results;
}

std::unique_ptr<ICommandProvider> CreateDiscoveryProvider() { return std::make_unique<DiscoveryProvider>(); }
std::unique_ptr<ICommandProvider> CreateCalculatorProvider() { return std::make_unique<CalculatorProvider>(); }
std::unique_ptr<ICommandProvider> CreateWindowSwitchProvider() { return std::make_unique<WindowSwitchProvider>(); }
std::unique_ptr<ICommandProvider> CreateProcessKillProvider() { return std::make_unique<ProcessKillProvider>(); }

} // namespace llp::core
