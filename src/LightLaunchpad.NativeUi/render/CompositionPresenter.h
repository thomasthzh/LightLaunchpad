#pragma once

#include <windows.h>
#include <d3d11.h>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace llp::preview
{
enum class PresentationRecordKind { Queued, Skipped, Canceled, Displayed, Intermediate, Unresolved, ResolveDiagnostic };
enum class PresentationUnresolvedReason
{
    None, UnmatchedSubmission, NoDisplayInstance, TagMismatch, UnsupportedKind, TargetTimeout, CapacityExceeded
};

struct PresentationRecord
{
    PresentationRecordKind kind = PresentationRecordKind::Unresolved;
    std::uint64_t contentFrameId = 0, presentId = 0, compositionFrameId = 0, contentTag = 0;
    std::uint64_t submitQpc = 0, receivedQpc = 0;
    std::uint64_t requestedTargetInterrupt100ns = 0;
    // Keep these separate. targetPresentQpc is not an actual-display timestamp.
    // displayQpc is COMPOSITION_TARGET_STATS.completedStats.time, the OS-reported
    // displayed-state completion used by Microsoft's composition-swapchain sample.
    std::uint64_t targetPresentQpc = 0, displayQpc = 0, presentedQpc = 0, vblankQpc = 0;
    unsigned presentedCount = 0, completedCount = 0;
    LUID displayAdapter = {}, renderAdapter = {};
    unsigned sourceId = 0, targetId = 0, targetUniqueId = 0, instanceKind = 0;
    bool matchedSubmission = false, tagMatches = false, crossAdapterCopy = false;
    // Internal retention state only: identity was copied into a terminal output
    // or pending composition record. This does not mean the frame displayed.
    bool identityForwarded = false;
    PresentationUnresolvedReason unresolvedReason = PresentationUnresolvedReason::None;
    // Query flags distinguish an unqueried target from an API result. The
    // result is only meaningful when one of these flags is true.
    bool frameStatisticsQueried = false, targetStatisticsQueried = false;
    HRESULT statisticsResult = E_PENDING;
    // Opt-in diagnostics. CPU observations and OS frame/target clocks remain
    // separate; no GPU timestamp is interpreted as a QPC timestamp.
    bool traceDiagnostic = false;
    unsigned bufferIndex = 0, displayInstanceCount = 0, displayInstanceIndex = 0;
    std::uint64_t setBufferBeginQpc = 0, setBufferEndQpc = 0;
    std::uint64_t setTargetBeginQpc = 0, setTargetEndQpc = 0;
    std::uint64_t presentCallBeginQpc = 0, presentCallEndQpc = 0;
    std::uint64_t frameStartQpc = 0, frameTargetQpc = 0, framePeriodQpc = 0;
    std::uint64_t firstResolveQpc = 0, lastResolveQpc = 0;
    unsigned resolveAttempts = 0, frameTargetCount = 0, matchingTargetCount = 0, resolvePendingReason = 0;
    unsigned outstandingPresents = 0, presentedRefreshCount = 0, completedRefreshCount = 0;
    unsigned presentedVirtualRefreshCount = 0, completedVirtualRefreshCount = 0;
    HRESULT frameStatisticsResult = E_PENDING, targetStatisticsResult = E_PENDING;
    std::uint64_t observedCompletedQpc = 0, watermarkQpc = 0;
    std::uint64_t createdFrameId = 0, confirmedFrameId = 0, completedFrameId = 0;
    HRESULT createdFrameResult = E_PENDING, confirmedFrameResult = E_PENDING, completedFrameResult = E_PENDING;
};

enum class LifecycleTraceKind { Submit, StatisticsWait, StatisticsRead, Snapshot, Release };
inline constexpr unsigned LifecycleTraceCapacity = 16384;
struct LifecycleBufferObservation
{
    unsigned bufferIndex = 0;
    // Most recent submission using this buffer at the observation, not proof
    // that that content was displayed, skipped or canceled.
    std::uint64_t lastPresentId = 0, lastContentFrameId = 0;
    std::uint64_t availabilityBeginQpc = 0, availabilityEndQpc = 0;
    HRESULT availabilityResult = E_PENDING;
    bool available = false;
    std::uint64_t eventBeginQpc = 0, eventEndQpc = 0;
    DWORD eventWaitResult = WAIT_FAILED, eventError = 0;
};
struct LifecycleTraceRecord
{
    LifecycleTraceKind kind = LifecycleTraceKind::Snapshot;
    std::uint64_t drainSequence = 0, beginQpc = 0, endQpc = 0;
    std::uint64_t presentId = 0, contentFrameId = 0;
    unsigned bufferIndex = 0;
    // Existing statistics-event wait/GetNext calls, recorded without retries.
    bool statisticsWaitCalled = false, statisticsReadCalled = false, nullItem = false;
    DWORD statisticsWaitResult = WAIT_FAILED, statisticsWaitError = 0;
    HRESULT statisticsReadResult = E_PENDING;
    unsigned rawStatisticsKind = 0;
    bool rawStatisticsKindValid = false;
    // Fence value is a retiring watermark (a later present is queued to take
    // its place), never a displayed-state/skip/unknown/P95 substitute.
    bool fenceQueried = false, fenceDeviceRemoved = false;
    std::uint64_t fenceBeginQpc = 0, fenceEndQpc = 0, retiringFenceValue = 0;
    unsigned bufferCount = 0;
    std::array<LifecycleBufferObservation, 3> buffers = {};
    std::uint64_t statisticsItemsObserved = 0, statisticsPendingResponsesObserved = 0;
    unsigned pendingCompositionRecords = 0;
    std::uint64_t ownedObjects = 0, objectCreates = 0, objectReleases = 0;
};

struct CompositionPresenterStats
{
    bool active = false, presentationSupported = false, independentFlipSupported = false;
    bool releaseCommitCompleted = true;
    unsigned bufferCount = 0, ownedObjects = 0, pendingStatistics = 0;
    // Counts successfully registered presentation buffers, retained after Hide.
    unsigned bufferCreates = 0, bufferReleases = 0;
    std::uint64_t qpcFrequency = 0, submitted = 0, acquireBusy = 0;
    std::uint64_t statisticsItems = 0, statisticsPendingResponses = 0, displayedRecords = 0, unresolvedRecords = 0;
    std::uint64_t associationLosses = 0;
    std::uint64_t immediatePresents = 0, targetedPresents = 0;
    std::uintptr_t hwnd = 0, manager = 0, surface = 0, surfaceTag = 0;
    bool lifecycleEnabled = false, lifecycleOverflow = false;
    std::uint64_t lifecycleStorageBytes = 0, lifecycleRecords = 0, lifecycleApiErrors = 0;
    std::uint64_t lifecycleDrains = 0, lifecycleSnapshots = 0, lifecycleStatisticsWaits = 0, lifecycleStatisticsReads = 0;
    std::uint64_t lifecycleOwnedObjects = 0, lifecycleObjectCreates = 0, lifecycleObjectReleases = 0;
    std::wstring releaseError;
};

// Windows 11 presentation-API capability/association experiment, single caller.
// Uses the caller's bounded D3D11 device and two or three non-displayable BGRA
// buffers, so this probe requests composition rather than independent flip.
// The caller renders the COMPLETE scene (material and sharp foreground) into
// Acquire's texture, unbinds its RTV, then calls Present with a distinct ID.
class CompositionPresenter final
{
public:
    CompositionPresenter();
    ~CompositionPresenter();
    CompositionPresenter(const CompositionPresenter&) = delete;
    CompositionPresenter& operator=(const CompositionPresenter&) = delete;

    // Queue/resolve observations only; independent of D3D GPU timestamp tracing.
    bool Show(HWND window, ID3D11Device* device, UINT width, UINT height, std::wstring& error, unsigned bufferCount = 2,
        bool queueLifecycleDiagnostic = false);
    // Borrowed texture; true+nullptr means every active buffer is busy. Never waits.
    bool Acquire(ID3D11Texture2D*& texture, std::wstring& error);
    // Worker-only production pacing. False with empty error means stop was set.
    bool WaitForBuffer(HANDLE stopEvent, std::wstring& error);
    bool SetMotion(float opacity, float offsetY, std::wstring& error);
    PresentationRecord LastSubmission() const;
    bool Present(std::uint64_t contentFrameId, std::wstring& error, std::uint64_t targetInterrupt100ns = 0);
    // Appends raw records, including repeated scans. Compute intervals only
    // after selecting one target and deduplicating the FIRST display of each ID.
    // Unresolved/missing IDs must remain visible in the acceptance decision.
    bool DrainStats(std::vector<PresentationRecord>& records, std::wstring& error);
    // Copies finalized CPU observations only; no polling, wait, Flush or
    // classification or Ready check. Valid after errors/Hide; next Show resets
    // the epoch. SnapshotStats likewise returns current counters without APIs.
    void DrainLifecycleRecords(std::vector<LifecycleTraceRecord>& records);
    void Hide();
    CompositionPresenterStats SnapshotStats() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
