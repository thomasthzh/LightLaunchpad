#include "HistoryPersistence.h"

#include "Persistence.h"

namespace llp::search
{
uint64_t HistoryPersistence::PendingClearRequestId() const
{
    return pendingClearRequestId_;
}

bool HistoryPersistence::BeginClear(const History& history, shell::ShellBroker& broker, const std::wstring& path)
{
    if (pendingClearRequestId_) return false;
    auto candidate = history;
    candidate.ClearUsageHistory();
    pendingClearRequestId_ = broker.RequestPersistJson(path, candidate.SerializeUtf8());
    return pendingClearRequestId_ != 0;
}

bool HistoryPersistence::Save(const History& history, shell::ShellBroker& broker,
    const std::wstring& path, std::wstring& status)
{
    // Do not enqueue old launch counts behind an in-flight clear.
    if (pendingClearRequestId_)
    {
        saveDeferred_ = true;
        return true;
    }
    if (!broker.IsRunning())
    {
        status = L"Shell broker is not running; search history was not queued.";
        return false;
    }
    const auto requestId = broker.RequestPersistJson(path, history.SerializeUtf8());
    status = requestId != 0
        ? L"Search history save queued on Shell STA."
        : L"Search history save queue failed.";
    return requestId != 0;
}

bool HistoryPersistence::CompleteClear(const shell::Result& result, History& history,
    shell::ShellBroker& broker, const std::wstring& path, std::wstring& status, bool* deferredWriteFailed)
{
    if (deferredWriteFailed) *deferredWriteFailed = false;
    if (!pendingClearRequestId_ || result.kind != shell::ResultKind::Persistence
        || result.requestId != pendingClearRequestId_
        || CompareStringOrdinal(result.persistencePath.c_str(), -1, path.c_str(), -1, TRUE) != CSTR_EQUAL)
        return false;

    pendingClearRequestId_ = 0;
    if (result.succeeded) history.ClearUsageHistory();
    if (!saveDeferred_) return true;
    saveDeferred_ = false;

    bool saved = false;
    if (broker.IsRunning()) saved = Save(history, broker, path, status);
    else
    {
        // Stop drains writes before UI completions: flush current favorites
        // atomically when this completion is consumed during shutdown.
        saved = persistence::WriteJsonAtomicWithBackup(path,
            nlohmann::json::parse(history.SerializeUtf8()), status);
    }
    if (deferredWriteFailed) *deferredWriteFailed = !saved;
    return true;
}
}
