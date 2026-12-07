#include "HistoryPersistence.h"
#include "Persistence.h"

#include <windows.h>

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
using llp::search::History;
using llp::search::HistoryPersistence;
constexpr UINT CompletionMessage = WM_APP + 71;
int passed = 0;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void Pass(const char* name)
{
    ++passed;
    std::cout << "PASS " << name << "\n";
}

struct BrokerFixture
{
    HWND window = nullptr;
    llp::shell::ShellBroker broker;

    BrokerFixture()
    {
        // Message-only windows never appear, take focus, register hotkeys or
        // alter the user's running LLP instance.
        window = CreateWindowExW(0, L"STATIC", L"History persistence test", 0,
            0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
        Require(window != nullptr, "Could not create the message-only completion target.");
        Require(broker.Start(window, CompletionMessage), "Could not start the production Shell broker.");
    }

    ~BrokerFixture()
    {
        broker.Stop();
        MSG message = {};
        while (PeekMessageW(&message, window, CompletionMessage, CompletionMessage, PM_REMOVE))
            delete reinterpret_cast<llp::shell::Result*>(message.lParam);
        DestroyWindow(window);
    }

    std::unique_ptr<llp::shell::Result> Completion()
    {
        const auto deadline = GetTickCount64() + 10000;
        MSG message = {};
        while (true)
        {
            if (PeekMessageW(&message, window, CompletionMessage, CompletionMessage, PM_REMOVE))
                return std::unique_ptr<llp::shell::Result>(reinterpret_cast<llp::shell::Result*>(message.lParam));
            const auto now = GetTickCount64();
            if (now >= deadline) break;
            MsgWaitForMultipleObjects(0, nullptr, FALSE,
                static_cast<DWORD>(deadline - now), QS_POSTMESSAGE);
        }
        throw std::runtime_error("The production Shell broker did not post completion within 10 seconds.");
    }

    int DrainSuccessfulWrites()
    {
        int count = 0;
        MSG message = {};
        while (PeekMessageW(&message, window, CompletionMessage, CompletionMessage, PM_REMOVE))
        {
            std::unique_ptr<llp::shell::Result> result(reinterpret_cast<llp::shell::Result*>(message.lParam));
            Require(result->kind == llp::shell::ResultKind::Persistence && result->succeeded,
                "A deferred production persistence operation failed.");
            ++count;
        }
        return count;
    }
};

History Seed(const std::wstring& path)
{
    History history;
    history.RecordLaunch(L"old-favorite", 1000);
    history.RecordLaunch(L"old-favorite", 2000);
    history.SetFavorite(L"old-favorite", true);
    history.RecordLaunch(L"recent-only", 3000);
    std::wstring error;
    Require(llp::persistence::WriteJsonAtomicWithBackup(path,
        nlohmann::json::parse(history.SerializeUtf8()), error), "Could not seed atomic history JSON.");
    return history;
}

History ReadHistory(const std::wstring& path)
{
    const auto loaded = llp::persistence::LoadJsonWithRecovery(path);
    Require(loaded.found && loaded.error.empty() && !loaded.recoveredFromBackup,
        "Saved history JSON required recovery or could not be read.");
    std::wstring error;
    auto history = History::ParseUtf8(loaded.document.dump(), error);
    Require(error.empty(), "Saved history JSON was not a valid production History.");
    return history;
}

void ChangeFavoritesDuringClear(History& history)
{
    history.SetFavorite(L"old-favorite", false);
    history.SetFavorite(L"new-favorite", true);
    history.RecordLaunch(L"new-favorite", 4000);
}

void RequireLatestFavoritesAndNoUsage(const History& history)
{
    Require(!history.Get(L"old-favorite").favorite, "Clear restored an old favorite selection.");
    Require(history.Get(L"new-favorite").favorite, "Clear lost the favorite changed while pending.");
    for (const auto* id : { L"old-favorite", L"recent-only", L"new-favorite" })
    {
        const auto usage = history.Get(id);
        Require(usage.launchCount == 0 && usage.lastLaunchedUnixMilliseconds == 0,
            "A deferred save resurrected cleared launch counts or timestamps.");
    }
}

void TestLiveClear(const std::wstring& path)
{
    auto history = Seed(path);
    BrokerFixture fixture;
    HistoryPersistence persistence;
    std::wstring status;
    Require(persistence.BeginClear(history, fixture.broker, path), "Live clear did not queue.");
    Require(!persistence.BeginClear(history, fixture.broker, path), "A second pending clear queued.");
    ChangeFavoritesDuringClear(history);
    Require(persistence.Save(history, fixture.broker, path, status), "Favorite save was not accepted while clear was pending.");
    Require(persistence.Save(history, fixture.broker, path, status), "Repeated pending save was not accepted.");
    const auto result = fixture.Completion();
    Require(result->succeeded, "The real clear write failed.");
    Require(history.Get(L"old-favorite").launchCount == 2, "History changed before clear completion was consumed.");
    bool deferredWriteFailed = true;
    Require(persistence.CompleteClear(*result, history, fixture.broker, path, status, &deferredWriteFailed),
        "The pending clear completion was not handled.");
    Require(!deferredWriteFailed && !persistence.PendingClearRequestId(), "The clear did not settle its deferred save.");
    fixture.broker.Stop();
    const auto deferredWrites = fixture.DrainSuccessfulWrites();
    RequireLatestFavoritesAndNoUsage(history);
    RequireLatestFavoritesAndNoUsage(ReadHistory(path));
    Require(deferredWrites == 1, "Pending favorite changes did not coalesce into one cleared write.");
    Pass("HistoryPersistence_LiveClearDefersAndCoalescesLatestFavoriteWrites");
}

void TestShutdownClear(const std::wstring& path)
{
    auto history = Seed(path);
    BrokerFixture fixture;
    HistoryPersistence persistence;
    std::wstring status;
    Require(persistence.BeginClear(history, fixture.broker, path), "Shutdown clear did not queue.");
    ChangeFavoritesDuringClear(history);
    Require(persistence.Save(history, fixture.broker, path, status), "Shutdown favorite save was not deferred.");
    fixture.broker.Stop();
    const auto result = fixture.Completion();
    Require(result->succeeded && !fixture.broker.IsRunning(), "Stop did not drain the clear write before completion.");
    bool deferredWriteFailed = true;
    Require(persistence.CompleteClear(*result, history, fixture.broker, path, status, &deferredWriteFailed),
        "Shutdown did not consume the pending clear completion.");
    Require(!deferredWriteFailed, "Atomic deferred-favorite shutdown write failed.");
    Require(fixture.DrainSuccessfulWrites() == 0, "Shutdown queued a write onto the stopped broker.");
    RequireLatestFavoritesAndNoUsage(history);
    RequireLatestFavoritesAndNoUsage(ReadHistory(path));
    Pass("HistoryPersistence_StopDrainsClearThenAtomicallyFlushesLatestFavorites");
}

void TestUnrelatedCompletion(const std::wstring& path)
{
    auto history = Seed(path);
    BrokerFixture fixture;
    HistoryPersistence persistence;
    std::wstring status;
    Require(persistence.BeginClear(history, fixture.broker, path), "Guarded clear did not queue.");
    const auto pendingId = persistence.PendingClearRequestId();
    auto unrelated = llp::shell::Result{};
    unrelated.kind = llp::shell::ResultKind::Persistence;
    unrelated.requestId = pendingId;
    unrelated.persistencePath = path;
    unrelated.succeeded = true;
    for (int variant = 0; variant < 3; ++variant)
    {
        const auto expected = unrelated;
        if (variant == 0) unrelated.kind = llp::shell::ResultKind::Launch;
        if (variant == 1) ++unrelated.requestId;
        if (variant == 2) unrelated.persistencePath += L".unrelated";
        Require(!persistence.CompleteClear(unrelated, history, fixture.broker, path, status),
            "An unrelated completion settled the pending clear.");
        Require(persistence.PendingClearRequestId() == pendingId && history.Get(L"old-favorite").launchCount == 2,
            "An unrelated completion mutated pending history.");
        unrelated = expected;
    }
    fixture.broker.Stop();
    const auto result = fixture.Completion();
    Require(persistence.CompleteClear(*result, history, fixture.broker, path, status), "Correct completion failed after unrelated results.");
    Require(!persistence.CompleteClear(*result, history, fixture.broker, path, status), "A duplicate completion was handled twice.");
    Pass("HistoryPersistence_KindRequestAndPathGuardsRejectUnrelatedOrDuplicateResults");
}

void TestFailedClear(const std::wstring& path)
{
    auto history = Seed(path);
    BrokerFixture fixture;
    HistoryPersistence persistence;
    const auto priorJson = ReadHistory(path).SerializeUtf8();
    const HANDLE fileLock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Require(fileLock != INVALID_HANDLE_VALUE, "Could not hold the real history file replacement lock.");
    std::wstring status;
    Require(persistence.BeginClear(history, fixture.broker, path), "Failed clear did not queue.");
    ChangeFavoritesDuringClear(history);
    Require(persistence.Save(history, fixture.broker, path, status), "Failed-clear favorite save did not defer.");
    fixture.broker.Stop();
    const auto result = fixture.Completion();
    Require(!result->succeeded, "The file replacement lock did not reject the clear write.");
    Require(ReadHistory(path).SerializeUtf8() == priorJson, "The failed clear mutated the prior JSON.");
    CloseHandle(fileLock);
    bool deferredWriteFailed = true;
    Require(persistence.CompleteClear(*result, history, fixture.broker, path, status, &deferredWriteFailed),
        "The failed clear did not settle.");
    Require(!deferredWriteFailed && !persistence.PendingClearRequestId(), "Failed clear did not atomically flush favorites after lock release.");
    const auto saved = ReadHistory(path);
    Require(saved.Get(L"old-favorite").launchCount == 2 && saved.Get(L"recent-only").launchCount == 1,
        "The failed clear lost previous launch history.");
    Require(!saved.Get(L"old-favorite").favorite && saved.Get(L"new-favorite").favorite
        && saved.Get(L"new-favorite").launchCount == 1, "The failed clear lost latest favorite or launch changes.");
    Pass("HistoryPersistence_FailedAtomicClearKeepsUsageAndFlushesLatestFavoriteEdits");
}

void TestUnavailableBroker(const std::wstring& path)
{
    auto history = Seed(path);
    llp::shell::ShellBroker broker;
    HistoryPersistence persistence;
    std::wstring status;
    Require(!persistence.BeginClear(history, broker, path) && !persistence.PendingClearRequestId(),
        "Unavailable broker created a pending clear.");
    Require(!persistence.Save(history, broker, path, status) && !status.empty(), "Unavailable broker save did not report failure.");
    Require(ReadHistory(path).SerializeUtf8() == history.SerializeUtf8(), "Unavailable broker changed history JSON.");
    Pass("HistoryPersistence_UnavailableBrokerDoesNotCreatePendingWorkOrMutateJson");
}

void TestFailedShutdownFavoriteWrite(const std::wstring& path)
{
    auto history = Seed(path);
    BrokerFixture fixture;
    HistoryPersistence persistence;
    std::wstring status;
    Require(persistence.BeginClear(history, fixture.broker, path), "Failure-reporting clear did not queue.");
    ChangeFavoritesDuringClear(history);
    Require(persistence.Save(history, fixture.broker, path, status), "Failure-reporting favorite save did not defer.");
    fixture.broker.Stop();
    const auto result = fixture.Completion();
    Require(result->succeeded, "The clear write failed before the shutdown failure fixture was installed.");
    const auto clearedJson = ReadHistory(path).SerializeUtf8();
    const HANDLE fileLock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Require(fileLock != INVALID_HANDLE_VALUE, "Could not lock the deferred shutdown favorite replacement.");
    bool deferredWriteFailed = false;
    const bool matched = persistence.CompleteClear(*result, history, fixture.broker, path, status, &deferredWriteFailed);
    CloseHandle(fileLock);
    Require(matched && deferredWriteFailed && !status.empty(), "Shutdown favorite write failure was silently reported as success.");
    Require(!persistence.PendingClearRequestId(), "Failed deferred shutdown write left the clear pending.");
    RequireLatestFavoritesAndNoUsage(history);
    Require(ReadHistory(path).SerializeUtf8() == clearedJson, "Failed deferred replacement corrupted the valid cleared history JSON.");
    Pass("HistoryPersistence_DeferredShutdownWriteFailureReportsErrorWithoutCorruptingClearedJson");
}
}

int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc == 2, "Expected an isolated test data directory argument.");
        const std::wstring root = argv[1];
        TestLiveClear(root + L"\\live.json");
        TestShutdownClear(root + L"\\shutdown.json");
        TestUnrelatedCompletion(root + L"\\unrelated.json");
        TestFailedClear(root + L"\\failed.json");
        TestUnavailableBroker(root + L"\\unavailable.json");
        TestFailedShutdownFavoriteWrite(root + L"\\shutdown-write-failed.json");
        std::cout << "Passed " << passed << " HistoryPersistence production tests.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << "\n";
        return 1;
    }
}
