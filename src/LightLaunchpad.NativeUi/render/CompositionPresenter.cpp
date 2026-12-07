#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "CompositionPresenter.h"
#include <d3d11_3.h>
#include <dcomp.h>
#include <dxgi1_3.h>
// MinGW lacks this Windows 11 API. Add the installed SDK um directory with
// -idirafter, leaving MinGW's existing Windows headers first in search order.
#include <Presentation.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cwchar>
#include <deque>
#include <iterator>
#include <limits>

namespace llp::preview
{
namespace
{
template<class T> class Com final
{
public:
    ~Com() { Reset(); }
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    T* Get() const { return value_; }
    T** Put() { Reset(); return &value_; }
    void** PutVoid() { return reinterpret_cast<void**>(Put()); }
    void Reset() { if (value_) { value_->Release(); value_ = nullptr; } }
private:
    T* value_ = nullptr;
};

bool Check(HRESULT result, const wchar_t* operation, std::wstring& error)
{
    if (SUCCEEDED(result)) return true;
    wchar_t code[24] = {};
    std::swprintf(code, std::size(code), L" (0x%08lX)", static_cast<unsigned long>(result));
    error = std::wstring(operation) + code;
    return false;
}

std::uint64_t Qpc()
{
    LARGE_INTEGER value = {};
    QueryPerformanceCounter(&value);
    return value.QuadPart;
}

template<class T> T FindFunction(HMODULE module, const char* name)
{
    T result = nullptr;
    const auto address = module ? GetProcAddress(module, name) : nullptr;
    static_assert(sizeof(result) == sizeof(address));
    std::memcpy(&result, &address, sizeof(result));
    return result;
}

// Exact SDK 26100 dcomptypes layouts. MinGW's older dcomptypes lacks them;
// use private names instead of replacing its unrelated DComp declarations.
struct FrameStats { UINT64 startTime, targetTime, framePeriod; };
struct TargetId { LUID displayAdapterLuid, renderAdapterLuid; UINT vidPnSourceId, vidPnTargetId, uniqueId; };
struct TargetCounters { UINT presentCount, refreshCount, virtualRefreshCount; UINT64 time; };
struct TargetStats { UINT outstandingPresents; UINT64 presentTime, vblankDuration; TargetCounters presentedStats, completedStats; };
static_assert(sizeof(FrameStats) == 24 && sizeof(TargetId) == 28 && sizeof(TargetCounters) == 24 && sizeof(TargetStats) == 72);
using CreateFactory = HRESULT (WINAPI*)(IUnknown*, REFIID, void**);
using GetFrameStats = HRESULT (WINAPI*)(UINT64, FrameStats*, UINT, TargetId*, UINT*);
using GetTargetStats = HRESULT (WINAPI*)(UINT64, const TargetId*, TargetStats*);
using GetFrameId = HRESULT (WINAPI*)(unsigned, UINT64*);
constexpr IID FactoryId = {0x8fb37b58,0x1d74,0x4f64,{0xa4,0x9c,0x1f,0x97,0xa8,0x0a,0x2e,0xc0}};
constexpr IID CompositionStatsId = {0xab41d127,0xc101,0x4c0a,{0x91,0x1d,0xf9,0xf2,0xe9,0xd0,0x8e,0x64}};
constexpr IID StatusStatsId = {0xc9ed2a41,0x79cb,0x435e,{0x96,0x4e,0xc8,0x55,0x30,0x55,0x42,0x0c}};

bool SameLuid(LUID a, LUID b) { return a.LowPart == b.LowPart && a.HighPart == b.HighPart; }
}

class CompositionPresenter::Impl final
{
    struct LifecycleState
    {
        std::array<LifecycleTraceRecord, LifecycleTraceCapacity> records;
        std::size_t count = 0, drained = 0;
        std::uint64_t drainSequence = 0;
        Com<ID3D11Fence> retiringFence;
        std::array<HANDLE, 3> availableEvents = {};
        std::array<std::uint64_t, 3> bufferPresentIds = {}, bufferContentIds = {};
    };
public:
    ~Impl() { Hide(); }
    bool Show(HWND window, ID3D11Device* device, UINT width, UINT height, std::wstring& error, unsigned bufferCount, bool queueLifecycleDiagnostic)
    {
        Hide(); stats_ = {}; error.clear(); traceDiagnostic_ = queueLifecycleDiagnostic;
        stats_.lifecycleEnabled = queueLifecycleDiagnostic;
        if (queueLifecycleDiagnostic)
        {
            lifecycle_ = std::make_unique<LifecycleState>();
            stats_.lifecycleStorageBytes = sizeof(LifecycleState);
        }
        else lifecycle_.reset();
        if(bufferCount!=2&&bufferCount!=3){error=L"Presenter buffer count must be 2 or 3.";return false;}
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        if (!device || owner != GetCurrentProcessId() || GetAncestor(window, GA_ROOT) != window || !width || !height)
            { error = L"Presenter needs an owned top-level window and a D3D11 device/size."; return false; }
        const UINT required = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_SINGLETHREADED
            | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
        if ((device->GetCreationFlags() & required) != required)
            { error = L"Presentation API requires the same single-caller bounded BGRA device flags as M0/M1."; return false; }
        const HMODULE dcomp = GetModuleHandleW(L"dcomp.dll");
        const auto createFactory = FindFunction<CreateFactory>(dcomp, "CreatePresentationFactory");
        getFrameStats_ = FindFunction<GetFrameStats>(dcomp, "DCompositionGetStatistics");
        getTargetStats_ = FindFunction<GetTargetStats>(dcomp, "DCompositionGetTargetStatistics");
        getFrameId_ = traceDiagnostic_ ? FindFunction<GetFrameId>(dcomp, "DCompositionGetFrameId") : nullptr;
        if(traceDiagnostic_&&!getFrameId_){error=L"Diagnostic DCompositionGetFrameId export unavailable.";return false;}
        if (!createFactory || !getFrameStats_ || !getTargetStats_)
            { error = L"Windows 11 presentation/statistics exports are unavailable; no timing fallback."; return false; }
        const auto fail = [&]() { Hide(); return false; };
        Com<IPresentationFactory> factory;
        if (!Check(createFactory(device, FactoryId, factory.PutVoid()), L"CreatePresentationFactory", error)) return fail();
        stats_.presentationSupported = factory.Get()->IsPresentationSupported();
        stats_.independentFlipSupported = factory.Get()->IsPresentationSupportedWithIndependentFlip();
        if (!stats_.presentationSupported) { error = L"Adapter reports composition presentation unsupported."; return fail(); }
        if (!Check(factory.Get()->CreatePresentationManager(manager_.Put()), L"CreatePresentationManager", error)) return fail();
        if (lifecycle_)
        {
            if (!Check(manager_.Get()->GetPresentRetiringFence(__uuidof(ID3D11Fence), lifecycle_->retiringFence.PutVoid()),
                L"Diagnostic GetPresentRetiringFence(ID3D11Fence)", error)) return fail();
            if (!lifecycle_->retiringFence.Get()) { error = L"Diagnostic retiring fence is null."; return fail(); }
            ++stats_.lifecycleObjectCreates;
            ++stats_.lifecycleOwnedObjects;
        }
        const RECT source = {0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        PresentationTransform identity = {1, 0, 0, 1, 0, 0};
        if (!Check(DCompositionCreateSurfaceHandle(COMPOSITIONOBJECT_ALL_ACCESS, nullptr, &surfaceHandle_),
                L"DCompositionCreateSurfaceHandle", error)
            || !Check(manager_.Get()->CreatePresentationSurface(surfaceHandle_, surface_.Put()), L"CreatePresentationSurface", error)
            || !Check(surface_.Get()->SetAlphaMode(DXGI_ALPHA_MODE_PREMULTIPLIED), L"SetAlphaMode", error)
            || !Check(surface_.Get()->SetColorSpace(DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709), L"SetColorSpace", error)
            || !Check(surface_.Get()->SetSourceRect(&source), L"SetSourceRect", error)
            || !Check(surface_.Get()->SetTransform(&identity), L"SetTransform(identity)", error)
            || !Check(manager_.Get()->EnablePresentStatisticsKind(PresentStatisticsKind_PresentStatus, true), L"Enable status statistics", error)
            || !Check(manager_.Get()->EnablePresentStatisticsKind(PresentStatisticsKind_CompositionFrame, true), L"Enable composition statistics", error)
            || !Check(manager_.Get()->EnablePresentStatisticsKind(PresentStatisticsKind_IndependentFlipFrame, true), L"Enable unexpected-iflip statistics", error)
            || !Check(manager_.Get()->GetLostEvent(&lostEvent_), L"GetLostEvent", error)
            || !Check(manager_.Get()->GetPresentStatisticsAvailableEvent(&statisticsEvent_), L"GetPresentStatisticsAvailableEvent", error)) return fail();
        // The tag identifies the presentation surface, not an individual
        // present. Present IDs associate submitted content with statistics.
        stats_.surfaceTag = reinterpret_cast<std::uintptr_t>(surface_.Get());
        surface_.Get()->SetTag(static_cast<UINT_PTR>(stats_.surfaceTag));
        Com<IDXGIDevice> dxgi;
        if (!Check(device->QueryInterface(__uuidof(IDXGIDevice), dxgi.PutVoid()), L"Query DXGI device", error)
            || !Check(DCompositionCreateDevice(dxgi.Get(), __uuidof(IDCompositionDevice), composition_.PutVoid()), L"DCompositionCreateDevice", error)
            || !Check(composition_.Get()->CreateTargetForHwnd(window, TRUE, target_.Put()), L"CreateTargetForHwnd", error)
            || !Check(composition_.Get()->CreateVisual(visual_.Put()), L"CreateVisual", error)
            || !Check(composition_.Get()->CreateSurfaceFromHandle(surfaceHandle_, content_.Put()), L"CreateSurfaceFromHandle", error)
            || !Check(visual_.Get()->SetContent(content_.Get()), L"SetContent", error)
            || !Check(target_.Get()->SetRoot(visual_.Get()), L"SetRoot", error)
            || !Check(composition_.Get()->Commit(), L"Presenter initial Commit", error)) return fail();
        D3D11_TEXTURE2D_DESC description = {};
        description.Width = width; description.Height = height;
        description.MipLevels = description.ArraySize = 1;
        description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        description.SampleDesc.Count = 1;
        description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        description.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
        for (unsigned i=0;i<bufferCount;++i)
        {
            auto& buffer=buffers_[i];
            if (!Check(device->CreateTexture2D(&description, nullptr, buffer.texture.Put()), L"Create presenter buffer", error)
                || !Check(manager_.Get()->AddBufferFromResource(buffer.texture.Get(), buffer.presentation.Put()), L"AddBufferFromResource", error)) return fail();
            ++stats_.bufferCreates;
            if (!Check(buffer.presentation.Get()->GetAvailableEvent(&buffer.availableEvent),
                L"Get available buffer event", error)) return fail();
            if (!buffer.availableEvent) { error=L"Available buffer event is null."; return fail(); }
            if (lifecycle_)
            {
                if (!Check(buffer.presentation.Get()->GetAvailableEvent(&lifecycle_->availableEvents[i]),
                    L"Diagnostic GetAvailableEvent", error)) return fail();
                if (!lifecycle_->availableEvents[i]) { error = L"Diagnostic available event handle is null."; return fail(); }
                ++stats_.lifecycleObjectCreates;
                ++stats_.lifecycleOwnedObjects;
            }
        }
        LARGE_INTEGER frequency = {};
        QueryPerformanceFrequency(&frequency);
        stats_.qpcFrequency = frequency.QuadPart;
        stats_.hwnd = reinterpret_cast<std::uintptr_t>(window);
        stats_.manager = reinterpret_cast<std::uintptr_t>(manager_.Get());
        stats_.surface = reinterpret_cast<std::uintptr_t>(surface_.Get());
        stats_.bufferCount = bufferCount; stats_.ownedObjects = 6+2*bufferCount+(lifecycle_ ? 1 : 0);
        stats_.active = true;
        return true;
    }

    bool Acquire(ID3D11Texture2D*& texture, std::wstring& error)
    {
        texture = nullptr; error.clear();
        if (!Ready(error)) return false;
        if (acquired_ >= 0) { texture = buffers_[acquired_].texture.Get(); return true; }
        for (std::size_t i = 0; i < stats_.bufferCount; ++i)
        {
            boolean available = false;
            if (!Check(buffers_[i].presentation.Get()->IsAvailable(&available), L"Presentation buffer IsAvailable", error)) return false;
            if (available) { acquired_ = static_cast<int>(i); texture = buffers_[i].texture.Get(); return true; }
        }
        ++stats_.acquireBusy;
        return true;
    }

    bool Present(std::uint64_t contentFrameId, std::wstring& error, std::uint64_t targetInterrupt100ns)
    {
        error.clear();
        if (!Ready(error)) return false;
        if (acquired_ < 0 || !contentFrameId || contentFrameId <= lastContentId_)
            { error = L"Present requires an acquired buffer and an increasing nonzero content ID."; return false; }
        PresentationRecord record;
        record.contentFrameId = contentFrameId; record.contentTag = stats_.surfaceTag;
        record.requestedTargetInterrupt100ns = targetInterrupt100ns;
        record.traceDiagnostic = traceDiagnostic_; record.bufferIndex = static_cast<unsigned>(acquired_);
        record.presentId = manager_.Get()->GetNextPresentId(); record.submitQpc = Qpc();
        if(traceDiagnostic_)record.setBufferBeginQpc=Qpc();
        const auto bufferResult=surface_.Get()->SetBuffer(buffers_[acquired_].presentation.Get());
        if(traceDiagnostic_)record.setBufferEndQpc=Qpc();
        if(!Check(bufferResult,L"Presentation SetBuffer",error))return false;
        if(traceDiagnostic_)record.setTargetBeginQpc=Qpc();
        const auto targetResult=manager_.Get()->SetTargetTime({targetInterrupt100ns});
        if(traceDiagnostic_)record.setTargetEndQpc=Qpc();
        if(!Check(targetResult,L"Presentation SetTargetTime",error))return false;
        if(traceDiagnostic_)record.presentCallBeginQpc=Qpc();
        const auto presentResult=manager_.Get()->Present();
        if(traceDiagnostic_)record.presentCallEndQpc=Qpc();
        if(!Check(presentResult,L"Presentation Present",error))return false;
        submissions_.push_back(record);
        // Keep recent associations bounded during continuous product use.
        // Pending display records already own their submission data. Feedback
        // later than this history remains unmatched, never inferred displayed.
        while (submissions_.size() > 8192) {
            if (!submissions_.front().identityForwarded) {
                ++stats_.associationLosses;++stats_.unresolvedRecords;
                // Retain the first identity plus the exact loss counter. A full
                // history is not required to make coverage explicitly invalid.
                if (!associationLossPending_) {
                    associationLoss_=submissions_.front();associationLoss_.kind=PresentationRecordKind::Unresolved;
                    associationLoss_.unresolvedReason=PresentationUnresolvedReason::CapacityExceeded;
                    associationLossPending_=true;
                }
            }
            submissions_.pop_front();
        }
        if (lifecycle_)
        {
            lifecycle_->bufferPresentIds[acquired_] = record.presentId;
            lifecycle_->bufferContentIds[acquired_] = record.contentFrameId;
            LifecycleTraceRecord observation;
            observation.kind = LifecycleTraceKind::Submit;
            observation.beginQpc = record.submitQpc;
            observation.endQpc = record.presentCallEndQpc;
            observation.presentId = record.presentId;
            observation.contentFrameId = record.contentFrameId;
            observation.bufferIndex = static_cast<unsigned>(acquired_);
            AppendLifecycle(observation);
        }
        lastContentId_ = contentFrameId; acquired_ = -1; ++stats_.submitted;
        if(targetInterrupt100ns)++stats_.targetedPresents;else ++stats_.immediatePresents;
        return true;
    }

    bool WaitForBuffer(HANDLE stopEvent, std::wstring& error)
    {
        error.clear();
        if (!stopEvent) { error=L"A stop event is required."; return false; }
        if (!Ready(error)) return false;
        std::array<HANDLE, 5> events={stopEvent,lostEvent_,nullptr,nullptr,nullptr};
        for (unsigned i=0;i<stats_.bufferCount;++i) events[i+2]=buffers_[i].availableEvent;
        const DWORD wait=WaitForMultipleObjects(stats_.bufferCount+2,events.data(),FALSE,INFINITE);
        if (wait==WAIT_OBJECT_0) return false;
        if (wait>=WAIT_OBJECT_0+2 && wait<WAIT_OBJECT_0+2+stats_.bufferCount) return true;
        error=wait==WAIT_OBJECT_0+1?L"Presentation manager lost.":L"Waiting for a presentation buffer failed.";
        return false;
    }

    bool SetMotion(float opacity, float offsetY, std::wstring& error)
    {
        error.clear();
        if (!Ready(error)) return false;
        if (opacity<1.f) {
            if (!opacity_.Get() && !Check(composition_.Get()->CreateEffectGroup(opacity_.Put()),L"Create opacity effect",error)) return false;
            if (!Check(opacity_.Get()->SetOpacity(opacity),L"Set opacity",error)) return false;
            if (!opacityAttached_ && !Check(visual_.Get()->SetEffect(opacity_.Get()),L"Attach opacity effect",error)) return false;
            opacityAttached_=true;
        } else if (opacityAttached_) {
            if (!Check(visual_.Get()->SetEffect(nullptr),L"Detach opacity effect",error)) return false;
            opacityAttached_=false;
        }
        return Check(visual_.Get()->SetOffsetY(offsetY),L"Set visual offset",error)
            && Check(composition_.Get()->Commit(),L"Motion commit",error);
    }

    PresentationRecord LastSubmission() const { return submissions_.empty()?PresentationRecord{}:submissions_.back(); }

    bool DrainStats(std::vector<PresentationRecord>& output, std::wstring& error)
    {
        error.clear();
        if (associationLossPending_) { output.push_back(associationLoss_);associationLossPending_=false; }
        if (!Ready(error)) return false;
        if (lifecycle_)
        {
            ++lifecycle_->drainSequence;
            ++stats_.lifecycleDrains;
            CaptureLifecycleSnapshot();
        }
        if(traceDiagnostic_){
            PresentationRecord water;water.kind=PresentationRecordKind::ResolveDiagnostic;water.traceDiagnostic=true;
            water.watermarkQpc=Qpc();
            water.createdFrameResult=getFrameId_(0,&water.createdFrameId);
            water.confirmedFrameResult=getFrameId_(1,&water.confirmedFrameId);
            water.completedFrameResult=getFrameId_(2,&water.completedFrameId);
            output.push_back(water);
        }
        while (true)
        {
            const auto waitBegin = lifecycle_ ? Qpc() : 0;
            const DWORD available = WaitForSingleObject(statisticsEvent_, 0);
            const DWORD waitError = lifecycle_ && available == WAIT_FAILED ? GetLastError() : 0;
            if (lifecycle_)
            {
                LifecycleTraceRecord observation;
                observation.kind = LifecycleTraceKind::StatisticsWait;
                observation.beginQpc = waitBegin;
                observation.endQpc = Qpc();
                observation.statisticsWaitCalled = true;
                observation.statisticsWaitResult = available;
                observation.statisticsWaitError = waitError;
                ++stats_.lifecycleStatisticsWaits;
                if (available != WAIT_OBJECT_0 && available != WAIT_TIMEOUT) ++stats_.lifecycleApiErrors;
                AppendLifecycle(observation);
            }
            if (available == WAIT_TIMEOUT) break;
            if (available != WAIT_OBJECT_0) { error = L"Presentation statistics event wait failed."; return false; }
            Com<IPresentStatistics> item;
            const auto readBegin = lifecycle_ ? Qpc() : 0;
            const HRESULT result = manager_.Get()->GetNextPresentStatistics(item.Put());
            if (lifecycle_)
            {
                LifecycleTraceRecord observation;
                observation.kind = LifecycleTraceKind::StatisticsRead;
                observation.beginQpc = readBegin;
                observation.endQpc = Qpc();
                observation.statisticsReadCalled = true;
                observation.statisticsReadResult = result;
                observation.nullItem = item.Get() == nullptr;
                if (SUCCEEDED(result) && item.Get())
                {
                    observation.rawStatisticsKind = static_cast<unsigned>(item.Get()->GetKind());
                    observation.rawStatisticsKindValid = true;
                    observation.presentId = item.Get()->GetPresentId();
                    const auto submission = std::lower_bound(submissions_.begin(), submissions_.end(), observation.presentId,
                        [](const PresentationRecord& stored, std::uint64_t id) { return stored.presentId < id; });
                    if (submission != submissions_.end() && submission->presentId == observation.presentId)
                    {
                        observation.contentFrameId = submission->contentFrameId;
                        observation.bufferIndex = submission->bufferIndex;
                    }
                }
                ++stats_.lifecycleStatisticsReads;
                if (FAILED(result) && result != E_PENDING) ++stats_.lifecycleApiErrors;
                AppendLifecycle(observation);
            }
            // Availability is asynchronous. Retain a reported E_PENDING as a
            // deferred response, never as a displayed frame or successful sample.
            if (result == E_PENDING) { ++stats_.statisticsPendingResponses; break; }
            if (!Check(result, L"GetNextPresentStatistics", error)) return false;
            if (!item.Get()) break;
            ++stats_.statisticsItems;
            PresentationRecord record;
            record.presentId = item.Get()->GetPresentId(); record.receivedQpc = Qpc();
            const auto found = std::lower_bound(submissions_.begin(), submissions_.end(), record.presentId,
                [](const PresentationRecord& submission, std::uint64_t id) { return submission.presentId < id; });
            if (found != submissions_.end() && found->presentId == record.presentId)
            {
                record.contentFrameId = found->contentFrameId; record.submitQpc = found->submitQpc;
                record.requestedTargetInterrupt100ns = found->requestedTargetInterrupt100ns;
                record.traceDiagnostic=found->traceDiagnostic;record.bufferIndex=found->bufferIndex;
                record.setBufferBeginQpc=found->setBufferBeginQpc;record.setBufferEndQpc=found->setBufferEndQpc;
                record.setTargetBeginQpc=found->setTargetBeginQpc;record.setTargetEndQpc=found->setTargetEndQpc;
                record.presentCallBeginQpc=found->presentCallBeginQpc;record.presentCallEndQpc=found->presentCallEndQpc;
                record.matchedSubmission = true;
            }
            if (item.Get()->GetKind() == PresentStatisticsKind_PresentStatus)
            {
                Com<IPresentStatusPresentStatistics> status;
                if (!Check(item.Get()->QueryInterface(StatusStatsId, status.PutVoid()), L"Query present status", error)) return false;
                record.compositionFrameId = status.Get()->GetCompositionFrameId();
                const auto state = status.Get()->GetPresentStatus();
                record.kind = state == PresentStatus_Queued ? PresentationRecordKind::Queued
                    : state == PresentStatus_Skipped ? PresentationRecordKind::Skipped : PresentationRecordKind::Canceled;
                if (record.matchedSubmission && state != PresentStatus_Queued) found->identityForwarded=true;
                output.push_back(record);
            }
            else if (item.Get()->GetKind() == PresentStatisticsKind_CompositionFrame)
            {
                Com<ICompositionFramePresentStatistics> composition;
                if (!Check(item.Get()->QueryInterface(CompositionStatsId, composition.PutVoid()), L"Query composition statistics", error)) return false;
                record.contentTag = composition.Get()->GetContentTag();
                if (record.matchedSubmission) found->identityForwarded=true;
                record.tagMatches = record.matchedSubmission && record.contentTag == stats_.surfaceTag;
                record.compositionFrameId = composition.Get()->GetCompositionFrameId();
                UINT count = 0;
                const CompositionFrameDisplayInstance* instances = nullptr;
                composition.Get()->GetDisplayInstanceArray(&count, &instances);
                if (!count || !instances || !record.tagMatches)
                {
                    record.unresolvedReason = !record.matchedSubmission ? PresentationUnresolvedReason::UnmatchedSubmission
                        : !record.tagMatches ? PresentationUnresolvedReason::TagMismatch : PresentationUnresolvedReason::NoDisplayInstance;
                    ++stats_.unresolvedRecords; output.push_back(record);
                    continue;
                }
                for (UINT i = 0; i < count; ++i)
                {
                    auto instanceRecord = record;
                    instanceRecord.displayInstanceCount=count;instanceRecord.displayInstanceIndex=i;
                    instanceRecord.displayAdapter = instances[i].displayAdapterLUID;
                    instanceRecord.renderAdapter = instances[i].renderAdapterLUID;
                    instanceRecord.sourceId = instances[i].displayVidPnSourceId;
                    instanceRecord.targetUniqueId = instances[i].displayUniqueId;
                    instanceRecord.instanceKind = instances[i].instanceKind;
                    instanceRecord.crossAdapterCopy = instances[i].requiredCrossAdapterCopy;
                    if (instances[i].instanceKind == CompositionFrameInstanceKind_ComposedToIntermediate)
                    {
                        instanceRecord.kind = PresentationRecordKind::Intermediate;
                        output.push_back(instanceRecord);
                    }
                    else
                    {
                        if (pending_.size() >= 8192) {
                            auto expired=pending_.front();
                            expired.unresolvedReason=PresentationUnresolvedReason::CapacityExceeded;
                            ++stats_.unresolvedRecords;output.push_back(expired);pending_.erase(pending_.begin());
                        }
                        pending_.push_back(instanceRecord);
                    }
                }
            }
            else
            {
                // Buffers intentionally lack SHARED_DISPLAYABLE. An unexpected
                // iflip record is retained as unresolved, never a QPC substitute.
                record.unresolvedReason = PresentationUnresolvedReason::UnsupportedKind;
                if (record.matchedSubmission) found->identityForwarded=true;
                ++stats_.unresolvedRecords; output.push_back(record);
            }
        }
        for (auto it = pending_.begin(); it != pending_.end();)
        {
            const bool resolved=Resolve(*it);
            if(traceDiagnostic_){auto observation=*it;observation.kind=PresentationRecordKind::ResolveDiagnostic;output.push_back(observation);}
            if (resolved)
            {
                ++stats_.displayedRecords; output.push_back(*it); it = pending_.erase(it);
            }
            else if (Qpc() - it->receivedQpc > stats_.qpcFrequency * 4)
            {
                it->unresolvedReason = PresentationUnresolvedReason::TargetTimeout;
                ++stats_.unresolvedRecords; output.push_back(*it); it = pending_.erase(it);
            }
            else ++it;
        }
        stats_.pendingStatistics = static_cast<unsigned>(pending_.size());
        return true;
    }

    void Hide()
    {
        stats_.releaseCommitCompleted = !target_.Get(); stats_.releaseError.clear();
        if (target_.Get() && composition_.Get())
            stats_.releaseCommitCompleted = Check(target_.Get()->SetRoot(nullptr), L"Presenter detach root", stats_.releaseError)
                && Check(composition_.Get()->Commit(), L"Presenter release Commit", stats_.releaseError)
                && Check(composition_.Get()->WaitForCommitCompletion(), L"Presenter release WaitForCommitCompletion", stats_.releaseError);
        if (manager_.Get())
        {
            std::wstring cancelError;
            if (!Check(manager_.Get()->CancelPresentsFrom(1), L"Presenter cancel queued presents", cancelError) && stats_.releaseError.empty())
                { stats_.releaseError = cancelError; stats_.releaseCommitCompleted = false; }
        }
        ReleaseLifecycleObjects();
        content_.Reset(); visual_.Reset(); opacity_.Reset(); target_.Reset(); composition_.Reset(); surface_.Reset();
        opacityAttached_=false;
        for (auto& buffer : buffers_) {
            if(buffer.availableEvent) {
                if(CloseHandle(buffer.availableEvent))buffer.availableEvent=nullptr;
                else { stats_.releaseCommitCompleted=false;if(stats_.releaseError.empty())stats_.releaseError=L"Close available buffer event failed."; }
            }
            if(buffer.presentation.Get())++stats_.bufferReleases;
            buffer.presentation.Reset(); buffer.texture.Reset();
        }
        manager_.Reset();
        if (surfaceHandle_) { CloseHandle(surfaceHandle_); surfaceHandle_ = nullptr; }
        if (lostEvent_) { CloseHandle(lostEvent_); lostEvent_ = nullptr; }
        if (statisticsEvent_) { CloseHandle(statisticsEvent_); statisticsEvent_ = nullptr; }
        std::deque<PresentationRecord>().swap(submissions_);
        std::vector<PresentationRecord>().swap(pending_);
        acquired_ = -1; lastContentId_ = 0;
        associationLossPending_=false;associationLoss_={};
        stats_.active = false; stats_.ownedObjects = stats_.bufferCount = stats_.pendingStatistics = 0;
    }

    void DrainLifecycleRecords(std::vector<LifecycleTraceRecord>& output)
    {
        if (!lifecycle_ || lifecycle_->drained == lifecycle_->count) return;
        output.insert(output.end(), lifecycle_->records.begin() + lifecycle_->drained,
            lifecycle_->records.begin() + lifecycle_->count);
        lifecycle_->drained = lifecycle_->count;
    }

    CompositionPresenterStats Stats() const { return stats_; }

private:
    void AppendLifecycle(LifecycleTraceRecord& record)
    {
        record.drainSequence = lifecycle_->drainSequence;
        record.statisticsItemsObserved = stats_.statisticsItems;
        record.statisticsPendingResponsesObserved = stats_.statisticsPendingResponses;
        record.pendingCompositionRecords = static_cast<unsigned>(pending_.size());
        record.ownedObjects = stats_.lifecycleOwnedObjects;
        record.objectCreates = stats_.lifecycleObjectCreates;
        record.objectReleases = stats_.lifecycleObjectReleases;
        if (lifecycle_->count == lifecycle_->records.size())
        {
            stats_.lifecycleOverflow = true;
            return;
        }
        lifecycle_->records[lifecycle_->count++] = record;
        ++stats_.lifecycleRecords;
    }

    void CaptureLifecycleSnapshot()
    {
        LifecycleTraceRecord record;
        record.kind = LifecycleTraceKind::Snapshot;
        record.beginQpc = Qpc();
        record.fenceBeginQpc = Qpc();
        record.retiringFenceValue = lifecycle_->retiringFence.Get()->GetCompletedValue();
        record.fenceEndQpc = Qpc();
        record.fenceQueried = true;
        record.fenceDeviceRemoved = record.retiringFenceValue == std::numeric_limits<std::uint64_t>::max();
        if (record.fenceDeviceRemoved) ++stats_.lifecycleApiErrors;
        record.bufferCount = stats_.bufferCount;
        for (unsigned i = 0; i < stats_.bufferCount; ++i)
        {
            auto& buffer = record.buffers[i];
            buffer.bufferIndex = i;
            buffer.lastPresentId = lifecycle_->bufferPresentIds[i];
            buffer.lastContentFrameId = lifecycle_->bufferContentIds[i];
            boolean available = false;
            buffer.availabilityBeginQpc = Qpc();
            buffer.availabilityResult = buffers_[i].presentation.Get()->IsAvailable(&available);
            buffer.availabilityEndQpc = Qpc();
            buffer.available = available != false;
            if (FAILED(buffer.availabilityResult)) ++stats_.lifecycleApiErrors;
            buffer.eventBeginQpc = Qpc();
            buffer.eventWaitResult = WaitForSingleObject(lifecycle_->availableEvents[i], 0);
            buffer.eventError = buffer.eventWaitResult == WAIT_FAILED ? GetLastError() : 0;
            buffer.eventEndQpc = Qpc();
            if (buffer.eventWaitResult != WAIT_OBJECT_0 && buffer.eventWaitResult != WAIT_TIMEOUT) ++stats_.lifecycleApiErrors;
        }
        record.endQpc = Qpc();
        ++stats_.lifecycleSnapshots;
        AppendLifecycle(record);
    }

    void ReleaseLifecycleObjects()
    {
        if (!lifecycle_ || !stats_.lifecycleOwnedObjects) return;
        LifecycleTraceRecord record;
        record.kind = LifecycleTraceKind::Release;
        record.beginQpc = Qpc();
        for (auto& handle : lifecycle_->availableEvents)
        {
            if (!handle) continue;
            if (CloseHandle(handle))
            {
                handle = nullptr;
                ++stats_.lifecycleObjectReleases;
                --stats_.lifecycleOwnedObjects;
            }
            else
            {
                ++stats_.lifecycleApiErrors;
                stats_.releaseCommitCompleted = false;
                if (stats_.releaseError.empty()) stats_.releaseError = L"Diagnostic available event CloseHandle failed.";
            }
        }
        if (lifecycle_->retiringFence.Get())
        {
            lifecycle_->retiringFence.Reset();
            ++stats_.lifecycleObjectReleases;
            --stats_.lifecycleOwnedObjects;
        }
        record.endQpc = Qpc();
        AppendLifecycle(record);
    }

    bool Ready(std::wstring& error) const
    {
        if (!stats_.active) { error = L"Presenter is hidden."; return false; }
        const DWORD lost=WaitForSingleObject(lostEvent_,0);
        if (lost==WAIT_OBJECT_0) { error = L"Presentation manager lost; timing invalid."; return false; }
        if (lost!=WAIT_TIMEOUT) { error = L"Presentation manager event failed."; return false; }
        return true;
    }

    bool Resolve(PresentationRecord& record)
    {
        FrameStats frame = {};
        std::array<TargetId, 256> targets = {};
        UINT count = 0;
        record.frameStatisticsQueried = true;
        record.targetStatisticsQueried = false;
        if(traceDiagnostic_){record.lastResolveQpc=Qpc();if(!record.firstResolveQpc)record.firstResolveQpc=record.lastResolveQpc;++record.resolveAttempts;record.resolvePendingReason=0;record.matchingTargetCount=0;record.targetStatisticsResult=E_PENDING;}
        record.statisticsResult = getFrameStats_(record.compositionFrameId, &frame, targets.size(), targets.data(), &count);
        if(traceDiagnostic_){record.frameStatisticsResult=record.statisticsResult;record.frameTargetCount=count;record.frameStartQpc=frame.startTime;record.frameTargetQpc=frame.targetTime;record.framePeriodQpc=frame.framePeriod;}
        if (FAILED(record.statisticsResult) || count > targets.size()) {if(traceDiagnostic_)record.resolvePendingReason=1;return false;}
        if(traceDiagnostic_)record.resolvePendingReason=2;
        for (UINT i = 0; i < count; ++i)
        {
            const auto& target = targets[i];
            if (!SameLuid(target.displayAdapterLuid, record.displayAdapter) || !SameLuid(target.renderAdapterLuid, record.renderAdapter)
                || target.vidPnSourceId != record.sourceId || target.uniqueId != record.targetUniqueId) continue;
            TargetStats statistics = {};
            if(traceDiagnostic_)++record.matchingTargetCount;
            record.targetStatisticsQueried = true;
            record.statisticsResult = getTargetStats_(record.compositionFrameId, &target, &statistics);
            if(traceDiagnostic_){record.targetStatisticsResult=record.statisticsResult;record.outstandingPresents=statistics.outstandingPresents;
                record.targetPresentQpc=statistics.presentTime;record.presentedQpc=statistics.presentedStats.time;
                record.vblankQpc=statistics.vblankDuration;record.presentedCount=statistics.presentedStats.presentCount;record.completedCount=statistics.completedStats.presentCount;
                record.observedCompletedQpc=statistics.completedStats.time;
                record.presentedRefreshCount=statistics.presentedStats.refreshCount;record.completedRefreshCount=statistics.completedStats.refreshCount;
                record.presentedVirtualRefreshCount=statistics.presentedStats.virtualRefreshCount;record.completedVirtualRefreshCount=statistics.completedStats.virtualRefreshCount;}
            if (FAILED(record.statisticsResult)) {if(traceDiagnostic_)record.resolvePendingReason=3;continue;}
            if(!statistics.completedStats.time){if(traceDiagnostic_)record.resolvePendingReason=4;continue;}
            // Reject a completion earlier than this submitted content. Preserve
            // pending state rather than replacing it with an estimated timestamp.
            if (statistics.completedStats.time < record.submitQpc) {if(traceDiagnostic_)record.resolvePendingReason=5;continue;}
            record.targetId = target.vidPnTargetId;
            record.targetPresentQpc = statistics.presentTime;
            record.presentedQpc = statistics.presentedStats.time;
            record.displayQpc = statistics.completedStats.time;
            record.vblankQpc = statistics.vblankDuration;
            record.presentedCount = statistics.presentedStats.presentCount;
            record.completedCount = statistics.completedStats.presentCount;
            record.kind = PresentationRecordKind::Displayed;
            if(traceDiagnostic_)record.resolvePendingReason=0;
            return true;
        }
        return false;
    }

    struct Buffer { Com<ID3D11Texture2D> texture; Com<IPresentationBuffer> presentation; HANDLE availableEvent=nullptr; };
    std::array<Buffer, 3> buffers_;
    Com<IPresentationManager> manager_;
    Com<IPresentationSurface> surface_;
    Com<IDCompositionDevice> composition_;
    Com<IDCompositionTarget> target_;
    Com<IDCompositionVisual> visual_;
    Com<IDCompositionEffectGroup> opacity_;
    Com<IUnknown> content_;
    HANDLE surfaceHandle_ = nullptr, lostEvent_ = nullptr, statisticsEvent_ = nullptr;
    int acquired_ = -1;
    std::uint64_t lastContentId_ = 0;
    GetFrameStats getFrameStats_ = nullptr;
    GetTargetStats getTargetStats_ = nullptr;
    GetFrameId getFrameId_ = nullptr;
    std::deque<PresentationRecord> submissions_;
    std::vector<PresentationRecord> pending_;
    CompositionPresenterStats stats_;
    PresentationRecord associationLoss_;
    bool associationLossPending_=false;
    std::unique_ptr<LifecycleState> lifecycle_;
    bool traceDiagnostic_ = false, opacityAttached_ = false;
};

CompositionPresenter::CompositionPresenter() : impl_(std::make_unique<Impl>()) {}
CompositionPresenter::~CompositionPresenter() = default;
bool CompositionPresenter::Show(HWND h, ID3D11Device* d, UINT w, UINT t, std::wstring& e, unsigned count, bool queue) { return impl_->Show(h,d,w,t,e,count,queue); }
bool CompositionPresenter::Acquire(ID3D11Texture2D*& t, std::wstring& e) { return impl_->Acquire(t,e); }
bool CompositionPresenter::WaitForBuffer(HANDLE stop, std::wstring& e) { return impl_->WaitForBuffer(stop,e); }
bool CompositionPresenter::SetMotion(float opacity, float offset, std::wstring& e) { return impl_->SetMotion(opacity,offset,e); }
PresentationRecord CompositionPresenter::LastSubmission() const { return impl_->LastSubmission(); }
bool CompositionPresenter::Present(std::uint64_t id, std::wstring& e, std::uint64_t target) { return impl_->Present(id,e,target); }
bool CompositionPresenter::DrainStats(std::vector<PresentationRecord>& r, std::wstring& e) { return impl_->DrainStats(r,e); }
void CompositionPresenter::DrainLifecycleRecords(std::vector<LifecycleTraceRecord>& r) { impl_->DrainLifecycleRecords(r); }
void CompositionPresenter::Hide() { impl_->Hide(); }
CompositionPresenterStats CompositionPresenter::SnapshotStats() const { return impl_->Stats(); }
}
