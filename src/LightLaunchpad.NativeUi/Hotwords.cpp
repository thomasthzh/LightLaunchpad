#include "Hotwords.h"
#include "Persistence.h"

#include <objbase.h>
#include <powrprof.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <cwctype>
#include <iomanip>
#include <sstream>

#include <nlohmann/json.hpp>

namespace llp::hotwords
{
namespace
{

using Json = nlohmann::json;

std::wstring Trim(const std::wstring& s)
{
    size_t b = 0;
    while (b < s.size() && std::iswspace(s[b])) ++b;
    size_t e = s.size();
    while (e > b && std::iswspace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::wstring ToLower(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return s;
}

std::wstring FormatNumberWithCommas(double val)
{
    if (!std::isfinite(val)) return L"";
    const double rounded = std::round(val);
    if (std::abs(val - rounded) < 1e-9 && std::abs(rounded) < 1e15)
    {
        const bool neg = rounded < 0;
        std::wstring digits = std::to_wstring(static_cast<std::uint64_t>(std::abs(rounded)));
        int pos = static_cast<int>(digits.size()) - 3;
        while (pos > 0)
        {
            digits.insert(static_cast<size_t>(pos), 1, L',');
            pos -= 3;
        }
        return neg ? (L"-" + digits) : digits;
    }
    std::wostringstream oss;
    oss << std::fixed << std::setprecision(6) << val;
    std::wstring s = oss.str();
    while (!s.empty() && s.back() == L'0') s.pop_back();
    if (!s.empty() && s.back() == L'.') s.pop_back();
    return s;
}

std::wstring FormatNumberPlain(double val)
{
    if (!std::isfinite(val)) return L"";
    const double rounded = std::round(val);
    if (std::abs(val - rounded) < 1e-9 && std::abs(rounded) < 1e15)
    {
        return std::to_wstring(static_cast<std::int64_t>(rounded));
    }
    std::wostringstream oss;
    oss << std::fixed << std::setprecision(6) << val;
    std::wstring s = oss.str();
    while (!s.empty() && s.back() == L'0') s.pop_back();
    if (!s.empty() && s.back() == L'.') s.pop_back();
    return s;
}

class ExprParser
{
public:
    explicit ExprParser(const std::wstring& s) : s_(s) {}

    bool Parse(double& out)
    {
        SkipWs();
        if (!ParseAddSub(out)) return false;
        SkipWs();
        return pos_ == s_.size() && hasOperatorOrHex_ && std::isfinite(out);
    }

private:
    void SkipWs()
    {
        while (pos_ < s_.size() && std::iswspace(s_[pos_])) ++pos_;
    }

    bool Match(wchar_t ch)
    {
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ch)
        {
            ++pos_;
            return true;
        }
        return false;
    }

    bool ParseAddSub(double& out)
    {
        if (!ParseMulDiv(out)) return false;
        while (true)
        {
            SkipWs();
            if (Match(L'+'))
            {
                hasOperatorOrHex_ = true;
                double rhs = 0;
                if (!ParseMulDiv(rhs)) return false;
                out += rhs;
            }
            else if (Match(L'-'))
            {
                hasOperatorOrHex_ = true;
                double rhs = 0;
                if (!ParseMulDiv(rhs)) return false;
                out -= rhs;
            }
            else break;
        }
        return true;
    }

    bool ParseMulDiv(double& out)
    {
        if (!ParsePow(out)) return false;
        while (true)
        {
            SkipWs();
            if (Match(L'*') || Match(L'×'))
            {
                hasOperatorOrHex_ = true;
                double rhs = 0;
                if (!ParsePow(rhs)) return false;
                out *= rhs;
            }
            else if (Match(L'/') || Match(L'÷'))
            {
                hasOperatorOrHex_ = true;
                double rhs = 0;
                if (!ParsePow(rhs) || rhs == 0.0) return false;
                out /= rhs;
            }
            else if (Match(L'%'))
            {
                hasOperatorOrHex_ = true;
                double rhs = 0;
                if (!ParsePow(rhs) || rhs == 0.0) return false;
                out = std::fmod(out, rhs);
            }
            else break;
        }
        return true;
    }

    bool ParsePow(double& out)
    {
        if (!ParseUnary(out)) return false;
        SkipWs();
        if (Match(L'^'))
        {
            hasOperatorOrHex_ = true;
            double expVal = 0;
            if (!ParsePow(expVal)) return false;
            out = std::pow(out, expVal);
        }
        return true;
    }

    bool ParseUnary(double& out)
    {
        SkipWs();
        if (Match(L'+')) return ParseUnary(out);
        if (Match(L'-'))
        {
            if (!ParseUnary(out)) return false;
            out = -out;
            return true;
        }
        return ParsePrimary(out);
    }

    bool ParsePrimary(double& out)
    {
        SkipWs();
        if (Match(L'('))
        {
            if (!ParseAddSub(out)) return false;
            return Match(L')');
        }
        if (pos_ + 2 <= s_.size() && s_[pos_] == L'0' && (s_[pos_ + 1] == L'b' || s_[pos_ + 1] == L'B'))
        {
            pos_ += 2;
            size_t start = pos_;
            std::uint64_t val = 0;
            while (pos_ < s_.size() && (s_[pos_] == L'0' || s_[pos_] == L'1'))
            {
                val = (val << 1) | static_cast<std::uint64_t>(s_[pos_++] - L'0');
            }
            if (pos_ == start) return false;
            hasOperatorOrHex_ = true;
            out = static_cast<double>(val);
            return true;
        }
        if (pos_ + 2 <= s_.size() && s_[pos_] == L'0' && (s_[pos_ + 1] == L'x' || s_[pos_ + 1] == L'X'))
        {
            pos_ += 2;
            size_t start = pos_;
            std::uint64_t val = 0;
            while (pos_ < s_.size() && std::iswxdigit(s_[pos_]))
            {
                const wchar_t c = s_[pos_++];
                val <<= 4;
                if (c >= L'0' && c <= L'9') val |= static_cast<std::uint64_t>(c - L'0');
                else if (c >= L'a' && c <= L'f') val |= static_cast<std::uint64_t>(10 + c - L'a');
                else val |= static_cast<std::uint64_t>(10 + c - L'A');
            }
            if (pos_ == start) return false;
            hasOperatorOrHex_ = true;
            out = static_cast<double>(val);
            return true;
        }
        size_t start = pos_;
        bool hasDigit = false;
        bool hasDot = false;
        while (pos_ < s_.size())
        {
            const wchar_t c = s_[pos_];
            if (c >= L'0' && c <= L'9') { hasDigit = true; ++pos_; }
            else if (c == L'.' && !hasDot) { hasDot = true; ++pos_; }
            else break;
        }
        if (!hasDigit) return false;
        try
        {
            out = std::stod(s_.substr(start, pos_ - start));
        }
        catch (...)
        {
            return false;
        }
        return true;
    }

    const std::wstring& s_;
    size_t pos_ = 0;
    bool hasOperatorOrHex_ = false;
};

std::wstring GetLocalIpv4Address()
{
    // Zero-dependency lookup via PowerShell-free Win32 hostname/ip or fallback
    // Using simple getaddrinfo is avoided to not pull ws2_32; use ipconfig / minimal check?
    // Even simpler: read adapter IP via standard Windows environment / socket-free? Let's use pipe to ipconfig or return empty if none.
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return L"";
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    PROCESS_INFORMATION pi{};
    wchar_t cmd[] = L"cmd.exe /c ipconfig";
    std::string output;
    if (CreateProcessW(nullptr, cmd, nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(writePipe);
        writePipe = nullptr;
        char buf[1024];
        DWORD read = 0;
        while (ReadFile(readPipe, buf, sizeof(buf), &read, nullptr) && read > 0)
        {
            output.append(buf, buf + read);
        }
        WaitForSingleObject(pi.hProcess, 1500);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (writePipe) CloseHandle(writePipe);
    CloseHandle(readPipe);

    // Find first IPv4 line containing ": " and an IPv4 dotted quad not starting with 127.
    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line))
    {
        if (line.find("IPv4") == std::string::npos) continue;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string ip = line.substr(colon + 1);
        while (!ip.empty() && (ip.front() == ' ' || ip.front() == '\t')) ip.erase(ip.begin());
        while (!ip.empty() && (ip.back() == '\r' || ip.back() == '\n' || ip.back() == ' ')) ip.pop_back();
        if (!ip.empty() && ip.rfind("127.", 0) != 0)
        {
            return llp::persistence::Utf8ToWide(ip);
        }
    }
    return L"127.0.0.1";
}

QuickToolExecutor g_quickToolExecutor;

const std::vector<HotwordEntry>& GetV2AddedBuiltinHotwords()
{
    static const std::vector<HotwordEntry> kAdded = {
        {L"awake", L"防休眠咖啡因模式（可选分钟，如 awake 60 / off）", ActionKind::Builtin, L"keep_awake", true},
        {L"color", L"液态玻璃屏幕取色器（复制 #HEX）", ActionKind::Builtin, L"color_picker", true},
        {L"top", L"切换当前窗口置顶（Always on Top）", ActionKind::Builtin, L"win_topmost", true},
        {L"left", L"当前窗口靠左半屏", ActionKind::Builtin, L"win_left", true},
        {L"right", L"当前窗口靠右半屏", ActionKind::Builtin, L"win_right", true},
        {L"center", L"当前窗口屏幕居中", ActionKind::Builtin, L"win_center", true},
        {L"next", L"当前窗口移到下一块显示器", ActionKind::Builtin, L"win_next", true},
        {L"alpha", L"调整当前窗口透明度（如 alpha 80）", ActionKind::Builtin, L"win_alpha", true},
        {L"bright", L"调整外接显示器硬件亮度（0-100）", ActionKind::Builtin, L"monitor_bright", true},
        {L"click", L"鼠标连点器开关（Ctrl+Alt+D，支持 click 50 / right / off）", ActionKind::Builtin, L"auto_clicker", true},
        {L"timer", L"番茄专注倒计时（如 timer 25 / timer 5 喝水 / timer off）", ActionKind::Builtin, L"focus_timer", true},
        {L"mute", L"系统音量静音 / 取消静音", ActionKind::Builtin, L"media_mute", true},
        {L"play", L"全局媒体播放 / 暂停", ActionKind::Builtin, L"media_play", true},
        {L"nexttrack", L"全局媒体下一曲", ActionKind::Builtin, L"media_next", true}
    };
    return kAdded;
}

bool BuiltinAcceptsArgument(const std::wstring& target)
{
    return target == L"keep_awake" || target == L"win_alpha" || target == L"monitor_bright" || target == L"auto_clicker" || target == L"focus_timer";
}

} // namespace

void SetQuickToolExecutor(QuickToolExecutor executor)
{
    g_quickToolExecutor = std::move(executor);
}

HotwordStore::HotwordStore()
{
    ResetToDefaults();
}

void HotwordStore::ResetToDefaults()
{
    entries_ = {
        {L"recycle", L"清空回收站", ActionKind::Builtin, L"empty_recycle_bin", true},
        {L"sleep", L"让电脑进入睡眠", ActionKind::Builtin, L"sleep", true},
        {L"lock", L"锁定 Windows 屏幕", ActionKind::Builtin, L"lock", true},
        {L"screenoff", L"立即熄灭显示器", ActionKind::Builtin, L"screen_off", true},
        {L"ip", L"复制本机 IPv4 地址", ActionKind::Builtin, L"copy_ip", true},
        {L"settings", L"打开 LightLaunchpad 设置", ActionKind::Builtin, L"open_settings", true},
        {L"stats", L"打开键鼠统计与热力图", ActionKind::Builtin, L"open_stats", true},
        {L"awake", L"防休眠咖啡因模式（可选分钟，如 awake 60 / off）", ActionKind::Builtin, L"keep_awake", true},
        {L"color", L"液态玻璃屏幕取色器（复制 #HEX）", ActionKind::Builtin, L"color_picker", true},
        {L"top", L"切换当前窗口置顶（Always on Top）", ActionKind::Builtin, L"win_topmost", true},
        {L"left", L"当前窗口靠左半屏", ActionKind::Builtin, L"win_left", true},
        {L"right", L"当前窗口靠右半屏", ActionKind::Builtin, L"win_right", true},
        {L"center", L"当前窗口屏幕居中", ActionKind::Builtin, L"win_center", true},
        {L"next", L"当前窗口移到下一块显示器", ActionKind::Builtin, L"win_next", true},
        {L"alpha", L"调整当前窗口透明度（如 alpha 80）", ActionKind::Builtin, L"win_alpha", true},
        {L"bright", L"调整外接显示器硬件亮度（0-100）", ActionKind::Builtin, L"monitor_bright", true},
        {L"click", L"鼠标连点器开关（Ctrl+Alt+D，支持 click 50 / right / off）", ActionKind::Builtin, L"auto_clicker", true},
        {L"timer", L"番茄专注倒计时（如 timer 25 / timer 5 喝水 / timer off）", ActionKind::Builtin, L"focus_timer", true},
        {L"mute", L"系统音量静音 / 取消静音", ActionKind::Builtin, L"media_mute", true},
        {L"play", L"全局媒体播放 / 暂停", ActionKind::Builtin, L"media_play", true},
        {L"nexttrack", L"全局媒体下一曲", ActionKind::Builtin, L"media_next", true},
        {L"g", L"Google 搜索", ActionKind::Url, L"https://www.google.com/search?q={q}", true},
        {L"gh", L"GitHub 搜索", ActionKind::Url, L"https://github.com/search?q={q}", true},
        {L"b", L"Bilibili 搜索", ActionKind::Url, L"https://search.bilibili.com/all?keyword={q}", true}
    };
}

std::string ActionKindToString(ActionKind kind)
{
    switch (kind)
    {
    case ActionKind::Builtin: return "builtin";
    case ActionKind::Command: return "command";
    case ActionKind::Url: return "url";
    case ActionKind::Path: return "path";
    }
    return "builtin";
}

ActionKind ActionKindFromString(const std::string& value)
{
    if (value == "command") return ActionKind::Command;
    if (value == "url") return ActionKind::Url;
    if (value == "path") return ActionKind::Path;
    return ActionKind::Builtin;
}

bool HotwordStore::LoadFromFile(const std::wstring& path)
{
    const auto loaded = llp::persistence::LoadJsonWithRecovery(path);
    if (!loaded.found) return false;
    try
    {
        const Json& doc = loaded.document;
        if (!doc.is_object() || !doc.contains("Hotwords") || !doc["Hotwords"].is_array()) return false;
        std::vector<HotwordEntry> parsed;
        for (const auto& item : doc["Hotwords"])
        {
            if (!item.is_object()) continue;
            HotwordEntry e;
            e.trigger = Trim(llp::persistence::Utf8ToWide(item.value("Trigger", std::string{})));
            e.title = Trim(llp::persistence::Utf8ToWide(item.value("Title", std::string{})));
            e.kind = ActionKindFromString(item.value("Kind", std::string{"builtin"}));
            e.target = Trim(llp::persistence::Utf8ToWide(item.value("Target", std::string{})));
            e.enabled = item.value("Enabled", true);
            if (e.trigger.empty() || e.target.empty()) continue;
            if (e.title.empty()) e.title = e.trigger;
            parsed.push_back(std::move(e));
        }
        const int schemaVersion = doc.value("SchemaVersion", 1);
        if (schemaVersion < 4)
        {
            for (const auto& def : GetV2AddedBuiltinHotwords())
            {
                const std::wstring defLower = ToLower(def.trigger);
                const bool exists = std::any_of(parsed.begin(), parsed.end(), [&](const HotwordEntry& e) {
                    return ToLower(e.trigger) == defLower;
                });
                if (!exists) parsed.push_back(def);
            }
        }
        entries_ = std::move(parsed);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool HotwordStore::SaveToFile(const std::wstring& path) const
{
    Json arr = Json::array();
    for (const auto& e : entries_)
    {
        arr.push_back({
            {"Trigger", llp::persistence::WideToUtf8(e.trigger)},
            {"Title", llp::persistence::WideToUtf8(e.title)},
            {"Kind", ActionKindToString(e.kind)},
            {"Target", llp::persistence::WideToUtf8(e.target)},
            {"Enabled", e.enabled}
        });
    }
    Json doc = {
        {"SchemaVersion", 4},
        {"Hotwords", arr}
    };
    std::wstring err;
    return llp::persistence::WriteJsonAtomicWithBackup(path, doc, err);
}

void HotwordStore::SetEntryEnabled(size_t index, bool enabled)
{
    if (index < entries_.size()) entries_[index].enabled = enabled;
}

bool HotwordStore::AddOrUpdateEntry(const HotwordEntry& entry)
{
    HotwordEntry clean = entry;
    clean.trigger = ToLower(Trim(clean.trigger));
    clean.title = Trim(clean.title);
    clean.target = Trim(clean.target);
    if (clean.trigger.empty() || clean.target.empty()) return false;
    if (clean.title.empty()) clean.title = clean.trigger;

    for (auto& existing : entries_)
    {
        if (ToLower(existing.trigger) == clean.trigger)
        {
            existing = clean;
            return true;
        }
    }
    entries_.push_back(std::move(clean));
    return true;
}

bool HotwordStore::RemoveEntry(size_t index)
{
    if (index >= entries_.size()) return false;
    entries_.erase(entries_.begin() + static_cast<ptrdiff_t>(index));
    return true;
}

std::vector<MatchResult> HotwordStore::MatchQuery(const std::wstring& rawQuery, bool allowNoPrefixExact) const
{
    std::vector<MatchResult> results;
    const std::wstring trimmed = Trim(rawQuery);
    if (trimmed.empty()) return results;

    bool explicitPrefix = false;
    std::wstring body = trimmed;
    if (body[0] == L'>' || body[0] == L':' || body[0] == L'：')
    {
        explicitPrefix = true;
        body = Trim(body.substr(1));
    }

    if (!explicitPrefix && !allowNoPrefixExact) return results;

    // Split first token (trigger) and optional argument
    std::wstring token = body;
    std::wstring arg;
    const size_t sp = body.find(L' ');
    if (sp != std::wstring::npos)
    {
        token = body.substr(0, sp);
        arg = Trim(body.substr(sp + 1));
    }
    const std::wstring tokenLower = ToLower(token);

    for (const auto& e : entries_)
    {
        if (!e.enabled) continue;
        const std::wstring trigLower = ToLower(e.trigger);
        const std::wstring titleLower = ToLower(e.title);
        const bool acceptsArg = (e.target.find(L"{q}") != std::wstring::npos)
            || (e.kind == ActionKind::Builtin && BuiltinAcceptsArgument(e.target));

        if (explicitPrefix)
        {
            if (body.empty())
            {
                results.push_back({e, L"", true, 50});
            }
            else if (trigLower == tokenLower)
            {
                results.push_back({e, arg, true, 200});
            }
            else if (arg.empty() && trigLower.rfind(tokenLower, 0) == 0)
            {
                results.push_back({e, L"", true, 140});
            }
            else if (arg.empty() && titleLower.find(tokenLower) != std::wstring::npos)
            {
                results.push_back({e, L"", true, 90});
            }
        }
        else
        {
            // Zero-conflict no-prefix mode:
            // ONLY exact trigger match (or exact trigger + argument for {q} web/command hotwords)!
            if (trigLower == tokenLower && (arg.empty() || acceptsArg))
            {
                // Avoid single-letter triggers without argument hijacking normal 1-char app search (e.g. typing "g" or "b")
                if (trigLower.size() == 1 && arg.empty()) continue;
                results.push_back({e, arg, false, acceptsArg && !arg.empty() ? 180 : 120});
            }
        }
    }

    std::stable_sort(results.begin(), results.end(), [](const MatchResult& a, const MatchResult& b) {
        return a.score > b.score;
    });
    return results;
}

CalcResult EvaluateInlineCalculator(const std::wstring& rawQuery)
{
    CalcResult res;
    std::wstring expr = Trim(rawQuery);
    if (expr.empty()) return res;
    const bool explicitEq = (expr[0] == L'=');
    if (explicitEq) expr = Trim(expr.substr(1));
    if (expr.empty()) return res;

    const std::wstring lower = ToLower(expr);

    // 1. Timestamp / Now shortcut (=now, =ts)
    if (explicitEq && (lower == L"now" || lower == L"ts" || lower == L"time"))
    {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        const auto epoch = static_cast<std::int64_t>(std::time(nullptr));
        wchar_t buf[64]{};
        std::swprintf(buf, 64, L"%04u-%02u-%02u %02u:%02u:%02u",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        res.valid = true;
        res.expression = (lower == L"ts") ? L"Unix Timestamp" : L"Local Time";
        res.copyValue = (lower == L"ts") ? std::to_wstring(epoch) : std::wstring(buf);
        res.displayValue = (lower == L"ts") ? (std::to_wstring(epoch) + L"  (" + buf + L")") : (std::wstring(buf) + L"  (ts: " + std::to_wstring(epoch) + L")");
        return res;
    }

    // 1b. Offline Developer Micro-Utilities (=uuid, =b64, =b64d, =url, =urld, =md5, =sha256, =json)
    if (explicitEq)
    {
        if (lower == L"uuid" || lower == L"guid")
        {
            const std::wstring u = GenerateUuidV4();
            res.valid = !u.empty();
            res.expression = L"UUID v4";
            res.copyValue = u;
            res.displayValue = u;
            return res;
        }
        if (lower == L"pwd" || lower == L"pass" || lower == L"password")
        {
            const std::wstring p = GenerateSecurePassword(16);
            res.valid = !p.empty();
            res.expression = L"高熵随机密码 (16位 · BCryptGenRandom)";
            res.copyValue = p;
            res.displayValue = p;
            return res;
        }
        if (lower == L"json")
        {
            const std::wstring clip = ReadTextFromClipboard(nullptr);
            std::wstring pretty;
            int lines = 0;
            if (!clip.empty() && FormatJsonPretty(clip, pretty, lines))
            {
                res.valid = true;
                res.expression = L"JSON 格式化（剪贴板）";
                res.copyValue = pretty;
                res.displayValue = L"已格式化 · " + std::to_wstring(lines) + L" 行 / " + std::to_wstring(pretty.size()) + L" 字符（回车复制）";
                return res;
            }
            res.valid = true;
            res.expression = L"JSON 格式化（剪贴板）";
            res.copyValue = clip;
            res.displayValue = clip.empty() ? L"剪贴板为空" : L"剪贴板内容不是有效 JSON";
            return res;
        }
        const size_t sp = expr.find(L' ');
        if (sp != std::wstring::npos)
        {
            const std::wstring cmd = ToLower(expr.substr(0, sp));
            const std::wstring arg = expr.substr(sp + 1);
            if (!arg.empty())
            {
                if (cmd == L"b64" || cmd == L"base64")
                {
                    const std::wstring enc = Base64EncodeUtf8(arg);
                    res.valid = true;
                    res.expression = L"Base64 编码";
                    res.copyValue = enc;
                    res.displayValue = enc;
                    return res;
                }
                if (cmd == L"b64d" || cmd == L"base64d")
                {
                    std::wstring dec;
                    if (Base64DecodeUtf8(Trim(arg), dec))
                    {
                        res.valid = true;
                        res.expression = L"Base64 解码";
                        res.copyValue = dec;
                        res.displayValue = dec;
                        return res;
                    }
                }
                if (cmd == L"url")
                {
                    const std::wstring enc = UrlEncodeUtf8(arg);
                    res.valid = true;
                    res.expression = L"URL 编码";
                    res.copyValue = enc;
                    res.displayValue = enc;
                    return res;
                }
                if (cmd == L"urld")
                {
                    const std::wstring dec = UrlDecodeUtf8(arg);
                    res.valid = true;
                    res.expression = L"URL 解码";
                    res.copyValue = dec;
                    res.displayValue = dec;
                    return res;
                }
                if (cmd == L"md5")
                {
                    const std::wstring h = ComputeHashHex(arg, false);
                    if (!h.empty())
                    {
                        res.valid = true;
                        res.expression = L"MD5";
                        res.copyValue = h;
                        res.displayValue = h;
                        return res;
                    }
                }
                if (cmd == L"sha256" || cmd == L"sha")
                {
                    const std::wstring h = ComputeHashHex(arg, true);
                    if (!h.empty())
                    {
                        res.valid = true;
                        res.expression = L"SHA-256";
                        res.copyValue = h;
                        res.displayValue = h;
                        return res;
                    }
                }
                if (cmd == L"pwd" || cmd == L"pass" || cmd == L"password")
                {
                    int len = 16;
                    try { len = std::stoi(Trim(arg)); } catch (...) { len = 16; }
                    len = std::clamp(len, 8, 64);
                    const std::wstring p = GenerateSecurePassword(len);
                    if (!p.empty())
                    {
                        res.valid = true;
                        res.expression = L"高熵随机密码 (" + std::to_wstring(len) + L"位)";
                        res.copyValue = p;
                        res.displayValue = p;
                        return res;
                    }
                }
                if (cmd == L"upper")
                {
                    std::wstring up = arg;
                    std::transform(up.begin(), up.end(), up.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towupper(ch)); });
                    res.valid = true;
                    res.expression = L"转大写 (UPPERCASE)";
                    res.copyValue = up;
                    res.displayValue = up;
                    return res;
                }
                if (cmd == L"lower")
                {
                    const std::wstring lo = ToLower(arg);
                    res.valid = true;
                    res.expression = L"转小写 (lowercase)";
                    res.copyValue = lo;
                    res.displayValue = lo;
                    return res;
                }
                if (cmd == L"len" || cmd == L"count")
                {
                    const size_t chars = arg.size();
                    const size_t bytes = llp::persistence::WideToUtf8(arg).size();
                    res.valid = true;
                    res.expression = L"字符与字节长度统计";
                    res.copyValue = std::to_wstring(chars);
                    res.displayValue = std::to_wstring(chars) + L" 字符  ·  " + std::to_wstring(bytes) + L" 字节 (UTF-8)";
                    return res;
                }
            }
        }
    }

    // 2. Unit conversion: "<number> <fromUnit> to <toUnit>" or "<number><fromUnit> to <toUnit>"
    const size_t toPos = lower.find(L" to ");
    if (toPos != std::wstring::npos && toPos > 1)
    {
        const std::wstring lhs = Trim(lower.substr(0, toPos));
        const std::wstring toU = Trim(lower.substr(toPos + 4));
        size_t numEnd = 0;
        while (numEnd < lhs.size() && ((lhs[numEnd] >= L'0' && lhs[numEnd] <= L'9') || lhs[numEnd] == L'.' || lhs[numEnd] == L'-')) ++numEnd;
        if (numEnd > 0 && !toU.empty())
        {
            const std::wstring fromU = Trim(lhs.substr(numEnd));
            double v = 0.0;
            bool parsedNum = false;
            try { v = std::stod(lhs.substr(0, numEnd)); parsedNum = std::isfinite(v); } catch (...) {}
            if (parsedNum && !fromU.empty())
            {
                auto tryConvert = [&](double& outVal, std::wstring& outUnit) -> bool {
                    // Temperature
                    if (fromU == L"c" && toU == L"f") { outVal = v * 9.0 / 5.0 + 32.0; outUnit = L"°F"; return true; }
                    if (fromU == L"f" && toU == L"c") { outVal = (v - 32.0) * 5.0 / 9.0; outUnit = L"°C"; return true; }
                    // CSS px <-> rem (16px base)
                    if (fromU == L"px" && toU == L"rem") { outVal = v / 16.0; outUnit = L"rem"; return true; }
                    if (fromU == L"rem" && toU == L"px") { outVal = v * 16.0; outUnit = L"px"; return true; }
                    // Data size (base 1024)
                    auto dataScale = [](const std::wstring& u) -> double {
                        if (u == L"b") return 1.0;
                        if (u == L"kb") return 1024.0;
                        if (u == L"mb") return 1024.0 * 1024.0;
                        if (u == L"gb") return 1024.0 * 1024.0 * 1024.0;
                        if (u == L"tb") return 1024.0 * 1024.0 * 1024.0 * 1024.0;
                        return 0.0;
                    };
                    if (dataScale(fromU) > 0 && dataScale(toU) > 0)
                    {
                        outVal = v * dataScale(fromU) / dataScale(toU);
                        outUnit = toU;
                        std::transform(outUnit.begin(), outUnit.end(), outUnit.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
                        return true;
                    }
                    // Length (base meters)
                    auto lenScale = [](const std::wstring& u) -> double {
                        if (u == L"mm") return 0.001;
                        if (u == L"cm") return 0.01;
                        if (u == L"m") return 1.0;
                        if (u == L"km") return 1000.0;
                        if (u == L"in") return 0.0254;
                        if (u == L"ft") return 0.3048;
                        if (u == L"mi") return 1609.344;
                        return 0.0;
                    };
                    if (lenScale(fromU) > 0 && lenScale(toU) > 0)
                    {
                        outVal = v * lenScale(fromU) / lenScale(toU);
                        outUnit = toU;
                        return true;
                    }
                    // Time (base seconds)
                    auto timeScale = [](const std::wstring& u) -> double {
                        if (u == L"s" || u == L"sec") return 1.0;
                        if (u == L"m" || u == L"min") return 60.0;
                        if (u == L"h" || u == L"hr") return 3600.0;
                        if (u == L"d" || u == L"day") return 86400.0;
                        return 0.0;
                    };
                    if (timeScale(fromU) > 0 && timeScale(toU) > 0)
                    {
                        outVal = v * timeScale(fromU) / timeScale(toU);
                        outUnit = toU;
                        return true;
                    }
                    return false;
                };
                double convVal = 0.0;
                std::wstring convUnit;
                if (tryConvert(convVal, convUnit))
                {
                    res.valid = true;
                    res.expression = expr;
                    res.copyValue = FormatNumberPlain(convVal);
                    res.displayValue = FormatNumberWithCommas(convVal) + L" " + convUnit;
                    return res;
                }
            }
        }
    }

    // 3. Standard math / hex (0x) / binary (0b) expression
    double val = 0.0;
    ExprParser parser(expr);
    if (!parser.Parse(val)) return res;

    res.valid = true;
    res.expression = expr;
    res.displayValue = FormatNumberWithCommas(val);
    res.copyValue = FormatNumberPlain(val);
    return res;
}

std::vector<WindowEntry> EnumerateSwitchableWindows(const std::wstring& query, HWND excludeHwnd)
{
    struct Ctx
    {
        std::wstring qLower;
        HWND exclude;
        std::vector<WindowEntry> results;
    } ctx{ToLower(Trim(query)), excludeHwnd, {}};

    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        if (!hwnd || hwnd == c->exclude || !IsWindowVisible(hwnd)) return TRUE;
        if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if ((ex & WS_EX_TOOLWINDOW) != 0 && (ex & WS_EX_APPWINDOW) == 0) return TRUE;

        wchar_t titleBuf[256]{};
        const int len = GetWindowTextW(hwnd, titleBuf, 256);
        if (len <= 0) return TRUE;
        std::wstring title(titleBuf, static_cast<size_t>(len));
        if (title == L"Program Manager" || title == L"Windows Input Experience") return TRUE;

        std::wstring procName;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid != 0)
        {
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (hProc)
            {
                wchar_t pBuf[MAX_PATH]{};
                DWORD pLen = MAX_PATH;
                if (QueryFullProcessImageNameW(hProc, 0, pBuf, &pLen))
                {
                    std::wstring full(pBuf, pLen);
                    const size_t sl = full.find_last_of(L"\\/");
                    procName = (sl == std::wstring::npos) ? full : full.substr(sl + 1);
                    if (procName.size() > 4 && ToLower(procName.substr(procName.size() - 4)) == L".exe")
                        procName.resize(procName.size() - 4);
                }
                CloseHandle(hProc);
            }
        }

        if (!c->qLower.empty())
        {
            const bool matchTitle = ToLower(title).find(c->qLower) != std::wstring::npos;
            const bool matchProc = ToLower(procName).find(c->qLower) != std::wstring::npos;
            if (!matchTitle && !matchProc) return TRUE;
        }
        c->results.push_back({hwnd, std::move(title), std::move(procName)});
        return c->results.size() < 16 ? TRUE : FALSE;
    }, reinterpret_cast<LPARAM>(&ctx));

    return ctx.results;
}

bool ActivateWindow(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) return false;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
    BringWindowToTop(hwnd);
    return true;
}

std::wstring UrlEncodeUtf8(const std::wstring& text)
{
    const std::string utf8 = llp::persistence::WideToUtf8(text);
    std::wostringstream oss;
    oss << std::uppercase << std::hex;
    for (unsigned char c : utf8)
    {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~')
        {
            oss << static_cast<wchar_t>(c);
        }
        else if (c == ' ')
        {
            oss << L'+';
        }
        else
        {
            oss << L'%' << std::setw(2) << std::setfill(L'0') << static_cast<int>(c);
        }
    }
    return oss.str();
}

bool CopyTextToClipboard(HWND owner, const std::wstring& text)
{
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem)
    {
        CloseClipboard();
        return false;
    }
    void* dst = GlobalLock(mem);
    if (dst)
    {
        memcpy(dst, text.c_str(), bytes);
        GlobalUnlock(mem);
        SetClipboardData(CF_UNICODETEXT, mem);
    }
    else
    {
        GlobalFree(mem);
    }
    CloseClipboard();
    return true;
}

std::wstring ReadTextFromClipboard(HWND owner)
{
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return L"";
    if (!OpenClipboard(owner)) return L"";
    std::wstring result;
    if (HANDLE hData = GetClipboardData(CF_UNICODETEXT))
    {
        if (const auto* ptr = static_cast<const wchar_t*>(GlobalLock(hData)))
        {
            result = ptr;
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    return result;
}

std::wstring GenerateUuidV4()
{
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) return L"";
    wchar_t buf[64]{};
    std::swprintf(buf, 64,
        L"%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        static_cast<unsigned long>(guid.Data1),
        guid.Data2, guid.Data3,
        guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
        guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7]);
    return buf;
}

std::wstring GenerateSecurePassword(int length)
{
    length = std::clamp(length, 8, 64);
    static const wchar_t kCharset[] = L"ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*_-+=";
    constexpr size_t kPool = (sizeof(kCharset) / sizeof(wchar_t)) - 1;

    std::vector<unsigned char> rnd(static_cast<size_t>(length), 0);
    bool gotCrypto = false;
    HMODULE mod = LoadLibraryW(L"bcrypt.dll");
    if (mod)
    {
        using GenRandomFn = LONG(WINAPI*)(PVOID, PUCHAR, ULONG, ULONG);
        auto fn = reinterpret_cast<GenRandomFn>(GetProcAddress(mod, "BCryptGenRandom"));
        if (fn && fn(nullptr, rnd.data(), static_cast<ULONG>(rnd.size()), 0x00000002 /* BCRYPT_USE_SYSTEM_PREFERRED_RNG */) >= 0)
        {
            gotCrypto = true;
        }
        FreeLibrary(mod);
    }
    if (!gotCrypto)
    {
        ULONGLONG seed = GetTickCount64() ^ reinterpret_cast<uintptr_t>(&length);
        for (size_t i = 0; i < rnd.size(); ++i)
        {
            seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
            rnd[i] = static_cast<unsigned char>((seed >> 32) & 0xFF);
        }
    }
    std::wstring out;
    out.reserve(static_cast<size_t>(length));
    for (unsigned char b : rnd) out.push_back(kCharset[b % kPool]);
    return out;
}

std::vector<ProcessEntry> EnumerateKillableProcesses(const std::wstring& query)
{
    struct MemCounters
    {
        DWORD cb;
        DWORD PageFaultCount;
        SIZE_T PeakWorkingSetSize;
        SIZE_T WorkingSetSize;
        SIZE_T QuotaPeakPagedPoolUsage;
        SIZE_T QuotaPagedPoolUsage;
        SIZE_T QuotaPeakNonPagedPoolUsage;
        SIZE_T QuotaNonPagedPoolUsage;
        SIZE_T PagefileUsage;
        SIZE_T PeakPagefileUsage;
    };
    using GetMemFn = BOOL(WINAPI*)(HANDLE, MemCounters*, DWORD);
    GetMemFn fnGetMem = reinterpret_cast<GetMemFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo"));
    HMODULE psapiMod = nullptr;
    if (!fnGetMem)
    {
        psapiMod = LoadLibraryW(L"psapi.dll");
        if (psapiMod) fnGetMem = reinterpret_cast<GetMemFn>(GetProcAddress(psapiMod, "GetProcessMemoryInfo"));
    }

    const DWORD selfPid = GetCurrentProcessId();
    const std::wstring qLower = ToLower(Trim(query));
    std::vector<ProcessEntry> list;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE)
    {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe))
        {
            do
            {
                if (pe.th32ProcessID <= 4 || pe.th32ProcessID == selfPid) continue;
                const std::wstring name(pe.szExeFile);
                const std::wstring nameLower = ToLower(name);
                // Protect critical Windows kernel/session processes
                if (nameLower == L"system" || nameLower == L"registry" || nameLower == L"smss.exe" ||
                    nameLower == L"csrss.exe" || nameLower == L"wininit.exe" || nameLower == L"services.exe" ||
                    nameLower == L"lsass.exe" || nameLower == L"svchost.exe" || nameLower == L"dwm.exe")
                {
                    continue;
                }
                if (!qLower.empty() && nameLower.find(qLower) == std::wstring::npos) continue;

                double memMb = 0.0;
                HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                if (!hProc) hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                if (hProc)
                {
                    if (fnGetMem)
                    {
                        MemCounters mc{};
                        mc.cb = sizeof(mc);
                        if (fnGetMem(hProc, &mc, sizeof(mc)))
                        {
                            memMb = static_cast<double>(mc.WorkingSetSize) / (1024.0 * 1024.0);
                        }
                    }
                    CloseHandle(hProc);
                }
                list.push_back({pe.th32ProcessID, name, memMb});
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    if (psapiMod) FreeLibrary(psapiMod);

    std::sort(list.begin(), list.end(), [](const ProcessEntry& a, const ProcessEntry& b) {
        return a.memoryMb > b.memoryMb;
    });
    if (list.size() > 14) list.resize(14);
    return list;
}

bool TerminateProcessById(DWORD pid)
{
    if (pid <= 4 || pid == GetCurrentProcessId()) return false;
    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProc) return false;
    const BOOL ok = TerminateProcess(hProc, 1);
    CloseHandle(hProc);
    return ok != FALSE;
}

std::wstring Base64EncodeUtf8(const std::wstring& text)
{
    static const char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::string utf8 = llp::persistence::WideToUtf8(text);
    std::string out;
    out.reserve(((utf8.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < utf8.size())
    {
        const uint32_t n = (static_cast<uint32_t>(static_cast<unsigned char>(utf8[i])) << 16)
            | (static_cast<uint32_t>(static_cast<unsigned char>(utf8[i + 1])) << 8)
            | static_cast<uint32_t>(static_cast<unsigned char>(utf8[i + 2]));
        out.push_back(kTable[(n >> 18) & 63]);
        out.push_back(kTable[(n >> 12) & 63]);
        out.push_back(kTable[(n >> 6) & 63]);
        out.push_back(kTable[n & 63]);
        i += 3;
    }
    if (i < utf8.size())
    {
        const uint32_t b0 = static_cast<unsigned char>(utf8[i]);
        const uint32_t b1 = (i + 1 < utf8.size()) ? static_cast<unsigned char>(utf8[i + 1]) : 0;
        const uint32_t n = (b0 << 16) | (b1 << 8);
        out.push_back(kTable[(n >> 18) & 63]);
        out.push_back(kTable[(n >> 12) & 63]);
        out.push_back((i + 1 < utf8.size()) ? kTable[(n >> 6) & 63] : '=');
        out.push_back('=');
    }
    return llp::persistence::Utf8ToWide(out);
}

bool Base64DecodeUtf8(const std::wstring& encoded, std::wstring& outText)
{
    const std::string src = llp::persistence::WideToUtf8(encoded);
    std::vector<int> lut(256, -1);
    const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; ++i) lut[static_cast<unsigned char>(table[i])] = i;
    lut[static_cast<unsigned char>('-')] = 62;
    lut[static_cast<unsigned char>('_')] = 63;

    std::string bytes;
    int val = 0, valb = -8;
    for (unsigned char c : src)
    {
        if (c == '=' || c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        if (lut[c] == -1) return false;
        val = (val << 6) + lut[c];
        valb += 6;
        if (valb >= 0)
        {
            bytes.push_back(static_cast<char>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    if (bytes.empty() && !src.empty()) return false;
    outText = llp::persistence::Utf8ToWide(bytes);
    return true;
}

std::wstring UrlDecodeUtf8(const std::wstring& encoded)
{
    const std::string src = llp::persistence::WideToUtf8(encoded);
    std::string out;
    out.reserve(src.size());
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < src.size(); ++i)
    {
        if (src[i] == '+')
        {
            out.push_back(' ');
        }
        else if (src[i] == '%' && i + 2 < src.size())
        {
            const int hi = hexVal(src[i + 1]);
            const int lo = hexVal(src[i + 2]);
            if (hi >= 0 && lo >= 0)
            {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
            }
            else out.push_back(src[i]);
        }
        else
        {
            out.push_back(src[i]);
        }
    }
    return llp::persistence::Utf8ToWide(out);
}

std::wstring ComputeHashHex(const std::wstring& text, bool sha256)
{
    using NTSTATUS_T = LONG;
    using OpenAlgFn = NTSTATUS_T(WINAPI*)(PVOID*, LPCWSTR, LPCWSTR, ULONG);
    using CloseAlgFn = NTSTATUS_T(WINAPI*)(PVOID, ULONG);
    using CreateHashFn = NTSTATUS_T(WINAPI*)(PVOID, PVOID*, PUCHAR, ULONG, PUCHAR, ULONG, ULONG);
    using HashDataFn = NTSTATUS_T(WINAPI*)(PVOID, PUCHAR, ULONG, ULONG);
    using FinishHashFn = NTSTATUS_T(WINAPI*)(PVOID, PUCHAR, ULONG, ULONG);
    using DestroyHashFn = NTSTATUS_T(WINAPI*)(PVOID);

    HMODULE mod = LoadLibraryW(L"bcrypt.dll");
    if (!mod) return L"";
    auto fnOpen = reinterpret_cast<OpenAlgFn>(GetProcAddress(mod, "BCryptOpenAlgorithmProvider"));
    auto fnClose = reinterpret_cast<CloseAlgFn>(GetProcAddress(mod, "BCryptCloseAlgorithmProvider"));
    auto fnCreate = reinterpret_cast<CreateHashFn>(GetProcAddress(mod, "BCryptCreateHash"));
    auto fnHash = reinterpret_cast<HashDataFn>(GetProcAddress(mod, "BCryptHashData"));
    auto fnFinish = reinterpret_cast<FinishHashFn>(GetProcAddress(mod, "BCryptFinishHash"));
    auto fnDestroy = reinterpret_cast<DestroyHashFn>(GetProcAddress(mod, "BCryptDestroyHash"));
    if (!fnOpen || !fnClose || !fnCreate || !fnHash || !fnFinish || !fnDestroy)
    {
        FreeLibrary(mod);
        return L"";
    }

    const std::string utf8 = llp::persistence::WideToUtf8(text);
    const ULONG digestLen = sha256 ? 32 : 16;
    std::vector<unsigned char> digest(digestLen, 0);
    PVOID hAlg = nullptr;
    PVOID hHash = nullptr;
    bool ok = false;
    if (fnOpen(&hAlg, sha256 ? L"SHA256" : L"MD5", nullptr, 0) >= 0)
    {
        if (fnCreate(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) >= 0)
        {
            if (fnHash(hHash, reinterpret_cast<PUCHAR>(const_cast<char*>(utf8.data())), static_cast<ULONG>(utf8.size()), 0) >= 0)
            {
                if (fnFinish(hHash, digest.data(), digestLen, 0) >= 0) ok = true;
            }
            fnDestroy(hHash);
        }
        fnClose(hAlg, 0);
    }
    FreeLibrary(mod);
    if (!ok) return L"";

    std::wostringstream oss;
    oss << std::hex << std::nouppercase;
    for (unsigned char b : digest)
    {
        oss << std::setw(2) << std::setfill(L'0') << static_cast<int>(b);
    }
    return oss.str();
}

bool FormatJsonPretty(const std::wstring& rawJson, std::wstring& prettyOut, int& lineCountOut)
{
    try
    {
        const std::string utf8 = llp::persistence::WideToUtf8(rawJson);
        const Json parsed = Json::parse(utf8);
        const std::string dumped = parsed.dump(2);
        prettyOut = llp::persistence::Utf8ToWide(dumped);
        lineCountOut = 1;
        for (char c : dumped) if (c == '\n') ++lineCountOut;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool ExecuteHotword(
    const MatchResult& match,
    HWND hostHwnd,
    std::wstring& statusOut,
    bool& requestOpenSettings,
    bool& requestOpenStats,
    HWND targetWindow)
{
    requestOpenSettings = false;
    requestOpenStats = false;
    const auto& e = match.entry;

    if (e.kind == ActionKind::Builtin)
    {
        if (e.target == L"empty_recycle_bin")
        {
            const HRESULT hr = SHEmptyRecycleBinW(hostHwnd, nullptr, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND);
            statusOut = SUCCEEDED(hr) ? L"已清空回收站" : L"回收站已空或清空失败";
            return SUCCEEDED(hr);
        }
        if (e.target == L"sleep")
        {
            // Dynamic load powrprof!SetSuspendState to avoid extra link dependency
            using SuspendFn = BOOLEAN(WINAPI*)(BOOLEAN, BOOLEAN, BOOLEAN);
            HMODULE mod = LoadLibraryW(L"powrprof.dll");
            bool ok = false;
            if (mod)
            {
                auto fn = reinterpret_cast<SuspendFn>(GetProcAddress(mod, "SetSuspendState"));
                if (fn) ok = fn(FALSE, FALSE, FALSE) != FALSE;
                FreeLibrary(mod);
            }
            statusOut = ok ? L"正在进入睡眠..." : L"睡眠指令执行失败";
            return ok;
        }
        if (e.target == L"lock")
        {
            const bool ok = LockWorkStation() != FALSE;
            statusOut = ok ? L"已锁定屏幕" : L"锁屏失败";
            return ok;
        }
        if (e.target == L"screen_off")
        {
            PostMessageW(HWND_BROADCAST, WM_SYSCOMMAND, SC_MONITORPOWER, 2);
            statusOut = L"已熄灭显示器";
            return true;
        }
        if (e.target == L"copy_ip")
        {
            const std::wstring ip = GetLocalIpv4Address();
            const bool ok = !ip.empty() && CopyTextToClipboard(hostHwnd, ip);
            statusOut = ok ? (L"已复制本机 IP: " + ip) : L"获取本机 IP 失败";
            return ok;
        }
        if (e.target == L"open_settings")
        {
            requestOpenSettings = true;
            statusOut = L"打开设置中心";
            return true;
        }
        if (e.target == L"open_stats")
        {
            requestOpenStats = true;
            statusOut = L"打开键鼠统计";
            return true;
        }
        if (g_quickToolExecutor)
        {
            if (g_quickToolExecutor(e.target, match.argument, hostHwnd, targetWindow, statusOut))
            {
                return true;
            }
        }
        statusOut = L"未知内置指令: " + e.target;
        return false;
    }

    if (e.kind == ActionKind::Url)
    {
        std::wstring url = e.target;
        const size_t pos = url.find(L"{q}");
        if (pos != std::wstring::npos)
        {
            url.replace(pos, 3, UrlEncodeUtf8(match.argument));
        }
        const HINSTANCE r = ShellExecuteW(hostHwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        const bool ok = reinterpret_cast<INT_PTR>(r) > 32;
        statusOut = ok ? (L"已打开: " + e.title) : L"打开链接失败";
        return ok;
    }

    if (e.kind == ActionKind::Path)
    {
        const HINSTANCE r = ShellExecuteW(hostHwnd, L"open", e.target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        const bool ok = reinterpret_cast<INT_PTR>(r) > 32;
        statusOut = ok ? (L"已打开: " + e.title) : L"打开路径失败";
        return ok;
    }

    if (e.kind == ActionKind::Command)
    {
        std::wstring cmdLine = e.target;
        const size_t pos = cmdLine.find(L"{q}");
        if (pos != std::wstring::npos)
        {
            cmdLine.replace(pos, 3, match.argument);
        }
        std::wstring fullCmd = L"cmd.exe /c " + cmdLine;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> mutableCmd(fullCmd.begin(), fullCmd.end());
        mutableCmd.push_back(L'\0');
        const BOOL ok = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        if (ok)
        {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        statusOut = ok ? (L"已执行指令: " + e.title) : L"指令执行失败";
        return ok != FALSE;
    }
    return false;
}

} // namespace llp::hotwords
