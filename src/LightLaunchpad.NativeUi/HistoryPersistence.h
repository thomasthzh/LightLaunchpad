#pragma once

#include "SearchIndex.h"
#include "ShellBroker.h"

namespace llp::search
{
// UI-thread ordering for one asynchronous clear and the history edits behind it.
class HistoryPersistence
{
public:
    uint64_t PendingClearRequestId() const;
    bool BeginClear(const History& history, shell::ShellBroker& broker, const std::wstring& path);
    bool Save(const History& history, shell::ShellBroker& broker, const std::wstring& path, std::wstring& status);
    bool CompleteClear(const shell::Result& result, History& history, shell::ShellBroker& broker,
        const std::wstring& path, std::wstring& status, bool* deferredWriteFailed = nullptr);

private:
    uint64_t pendingClearRequestId_ = 0;
    bool saveDeferred_ = false;
};
}
