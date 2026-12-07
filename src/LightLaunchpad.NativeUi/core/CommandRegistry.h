#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace llp::core
{

enum class ProviderCategory
{
    Discovery,
    Calculator,
    WindowSwitch,
    ProcessKill,
    Clipboard,
    Vault,
    Hotword,
    AppCatalog,
    Everything
};

struct QueryContext
{
    std::wstring rawQuery;
    bool isSpotlight = true;
    bool isChinese = true;
    bool allowNoPrefixHotwords = true;
    bool allowCalculator = true;
    HWND hostHwnd = nullptr;
    HWND targetExternalHwnd = nullptr;
    std::wstring activeBrowserDomain;
};

struct ActionItem
{
    std::wstring id;
    std::wstring title;
    std::wstring shortcutHint; // e.g. L"Enter", L"Ctrl+Enter", L"Ctrl+C"
    std::function<bool(const QueryContext& ctx, std::wstring& statusOut)> run;
};

struct CommandCandidate
{
    std::wstring uniqueId;      // e.g. "cmd:win:0", "cmd:kill:1", "cmd:calc:..."
    ProviderCategory category = ProviderCategory::Hotword;
    std::wstring title;
    std::wstring subtitle;
    std::wstring copyPayload;
    std::wstring fillQueryText; // non-empty: fills search input and keeps Spotlight open
    int score = 0;
    bool requestOpenSettings = false;
    bool requestOpenStats = false;
    std::function<bool(const QueryContext& ctx, std::wstring& statusOut)> execute;
    std::vector<ActionItem> secondaryActions;
};

class ICommandProvider
{
public:
    virtual ~ICommandProvider() = default;
    virtual ProviderCategory Category() const = 0;
    // Returns true if this provider claims exclusive prefix routing (e.g. "w ", "kill ", "cb ", "?").
    virtual bool IsExclusivePrefix(const QueryContext& ctx) const = 0;
    virtual bool Accepts(const QueryContext& ctx) const = 0;
    virtual void Query(const QueryContext& ctx, std::vector<CommandCandidate>& out) = 0;
};

class CommandRegistry
{
public:
    using BuiltinActionFn = std::function<bool(const std::wstring& arg, const QueryContext& ctx, std::wstring& statusOut)>;

    void Clear();
    void RegisterProvider(std::unique_ptr<ICommandProvider> provider);
    void RegisterBuiltinAction(const std::wstring& actionId, BuiltinActionFn fn);
    bool InvokeBuiltin(const std::wstring& actionId, const std::wstring& arg, const QueryContext& ctx, std::wstring& statusOut) const;

    // Dispatches query across registered providers. Sets exclusiveMatched=true if a prefix provider claimed exclusive scope.
    std::vector<CommandCandidate> DispatchQuery(const QueryContext& ctx, bool& exclusiveMatched) const;

private:
    std::vector<std::unique_ptr<ICommandProvider>> providers_;
    std::unordered_map<std::wstring, BuiltinActionFn> actions_;
};

// Built-in providers factory helpers (cleanly decoupled from UI host).
std::unique_ptr<ICommandProvider> CreateDiscoveryProvider();
std::unique_ptr<ICommandProvider> CreateCalculatorProvider();
std::unique_ptr<ICommandProvider> CreateWindowSwitchProvider();
std::unique_ptr<ICommandProvider> CreateProcessKillProvider();

} // namespace llp::core
