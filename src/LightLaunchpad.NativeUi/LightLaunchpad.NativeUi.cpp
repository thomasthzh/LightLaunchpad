#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <imm.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <uxtheme.h>

#include "LightLaunchpad.BuildIdentity.generated.h"
#include "LightLaunchpad.Version.h"
#include "AdaptiveEnvironment.h"
#include "BackdropBlur.h"
#include "Catalog.h"
#include "EverythingBridge.h"
#include "HistoryPersistence.h"
#include "InputStats.h"
#include "InputStatsPanel.h"
#include "ClipboardHistory.h"
#include "ClipboardOverlay.h"
#include "Hotwords.h"
#include "QuickTools.h"
#include "SettingsStudio.h"
#include "InteractionState.h"
#include "MaterialRenderer.h"
#include "MotionTimeline.h"
#include "OrganizationState.h"
#include "Persistence.h"
#include "SceneGeometry.h"
#include "SearchAccessibility.h"
#include "SearchIndex.h"
#include "ShellBroker.h"
#include "SpotlightAlpha.h"
#include "TextInput.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <cwchar>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif

#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif

#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

#ifndef DWMWA_COLOR_NONE
#define DWMWA_COLOR_NONE 0xFFFFFFFE
#endif

#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif

#ifndef DWMWCP_DONOTROUND
#define DWMWCP_DONOTROUND 1
#endif

#ifndef DWMSBT_TRANSIENTWINDOW
#define DWMSBT_TRANSIENTWINDOW 3
#endif

#ifndef DWMSBT_NONE
#define DWMSBT_NONE 1
#endif

namespace
{
using Json = nlohmann::json;

constexpr int HotkeyId = 0x4C55;
constexpr int CandidateHotkeyId = 0x4C56;
constexpr int TrayOpenCommand = 1001;
constexpr int TrayRefreshCommand = 1002;
constexpr int TrayExitCommand = 1003;
constexpr int TraySettingsCommand = 1004;
constexpr int TrayInputStatsCommand = 1007;
constexpr int TrayClipboardCommand = 1008;
constexpr int TrayKeepAwakeCommand = 1009;
constexpr int TrayColorPickerCommand = 1010;
constexpr int TrayClosePinsCommand = 1011;
constexpr int TrayAutoClickerCommand = 1012;
constexpr int ClipboardHotkeyId = 2002;
constexpr int AutoClickerHotkeyId = 2003;
constexpr UINT_PTR InputStatsSaveTimerId = 109;
constexpr UINT_PTR SettingsStatsRefreshTimerId = 110;
constexpr int TrayOpenFolderCommand = 1005;
constexpr int ItemLaunchCommand = 2001;
constexpr int ItemOpenLocationCommand = 2002;
constexpr int ItemRemoveCommand = 2003;
constexpr int ItemRenameCommand = 2004;
constexpr int ItemFavoriteCommand = 2005;
constexpr int ItemUnfavoriteCommand = 2006;
constexpr int RegionDeleteCommand = 2101;
constexpr int RegionRenameCommand = 2102;
constexpr int RegionRenameSelectedCommand = 2103;
constexpr int RegionDeleteSelectedCommand = 2104;
constexpr int WorkspaceCreateRegionCommand = 2201;
constexpr int WorkspaceSelectAllCommand = 2202;
constexpr int WorkspaceClearSelectionCommand = 2203;
constexpr int WorkspaceImportFilesCommand = 2204;
constexpr int WorkspaceImportStartMenuCommand = 2205;
constexpr int WorkspaceToggleEditCommand = 2206;
constexpr UINT WmTray = WM_APP + 72;
constexpr UINT WmActivateInstance = WM_APP + 73;
constexpr UINT WmShellBrokerResult = WM_APP + 74;
constexpr UINT WmAdaptiveSnapshot = WM_APP + 75;
constexpr UINT WmMaterialRendererStatus = WM_APP + 76;
constexpr UINT WmMaterialProbeControl = WM_APP + 77;
constexpr UINT WmDesktopSwitch = WM_APP + 78;
constexpr UINT WmCloseSettingsAfterApply = WM_APP + 79;
constexpr UINT WmEverythingResults = WM_APP + 80;
constexpr wchar_t MaterialProbeProperty[] = L"LightLaunchpad.MaterialProbe";
constexpr wchar_t WindowClassName[] = LLP_WINDOW_CLASS_NAME_WIDE;
constexpr wchar_t SettingsWindowClassName[] = L"LightLaunchpadNativeSettingsWindow";
constexpr wchar_t TextInputWindowClassName[] = L"LightLaunchpadNativeTextInputWindow";
constexpr wchar_t AppIconResourceName[] = L"IDI_APP";
constexpr int SpotlightCornerRadius = 34;
constexpr int SpotlightEdgeLayers = 10;
constexpr int SpotlightGlassRimLayers = 9;
constexpr int SpotlightPanelInset = 0;
constexpr int SpotlightContentInset = 68;
constexpr int SpotlightContentBottomInset = 72;
constexpr int SpotlightContentFeatherSize = 44;
constexpr int SpotlightSearchSideInset = 68;
constexpr int SpotlightSearchCornerRadius = 24;
constexpr COLORREF SpotlightTransparentKey = RGB(1, 2, 3);
constexpr BYTE SpotlightGlassAlpha = 200;
constexpr size_t MaxResidentIconCount = 96;
constexpr UINT_PTR DragAnimationTimerId = 0x4C5601;
constexpr int DragTargetSettleMs = 55;
constexpr double DragReflowSmoothing = 0.24;
constexpr UINT_PTR HotkeyEditSubclassId = 0x4C5602;
constexpr UINT_PTR TrayIconRetryTimerId = 0x4C5603;
constexpr UINT_PTR OrganizationFeedbackTimerId = 0x4C5604;
constexpr UINT_PTR MotionTimerId = 0x4C5605;
constexpr UINT TrayIconRetryMs = 1000;
constexpr int TrayIconRetryMaxAttempts = 8;
constexpr DWORD ActivationIpcTimeoutMs = 2000;
constexpr size_t MaxStartupLogBytes = 256 * 1024;
constexpr ULONG_PTR ActivationCopyDataId = 0x4C4C5001;
enum AccentState
{
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_GRADIENT = 1,
    ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4
};

struct AccentPolicy
{
    int accentState = ACCENT_DISABLED;
    int accentFlags = 0;
    DWORD gradientColor = 0;
    int animationId = 0;
};

struct WindowCompositionAttribData
{
    int attribute = 0;
    void* data = nullptr;
    SIZE_T dataSize = 0;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttribData*);

enum class SettingsControlId : int
{
    LaunchpadFolder = 3001,
    Hotkey = 3002,
    IconSize = 3003,
    DisplayMode = 3004,
    Language = 3005,
    SpotlightWidth = 3006,
    SpotlightHeight = 3007,
    AppSpacing = 3008,
    WheelSensitivity = 3009,
    StartWithWindows = 3010,
    Save = 3011,
    Apply = 3012,
    Cancel = 3013,
    ResetSearchOnOpen = 3014,
    DiagnosticsSummary = 3015,
    FolderLabel = 3020,
    HotkeyLabel = 3021,
    IconSizeLabel = 3022,
    DisplayModeLabel = 3023,
    LanguageLabel = 3024,
    SpotlightSizeLabel = 3025,
    AppSpacingLabel = 3026,
    WheelSensitivityLabel = 3027,
    DiagnosticsLabel = 3028,
    SpotlightSeparator = 3029,
    Category = 3030,
    Status = 3031,
    Browse = 3032,
    ShowRecentAndFavorites = 3033,
    TrackLaunchHistory = 3034,
    ReduceMotion = 3035,
    ClearHistory = 3036,
    CategoryAccessibilityLabel = 3037,
    WidthAccessibilityLabel = 3038,
    HeightAccessibilityLabel = 3039,
    EnableEverythingSearch = 3040,
    GlassPresetLabel = 3041,
    GlassPreset = 3042,
    GlassBlurLabel = 3043,
    GlassBlur = 3044,
    GlassTintLabel = 3045,
    GlassTint = 3046,
    GlassRefractionLabel = 3047,
    GlassRefraction = 3048,
    GlassRimLabel = 3049,
    GlassRim = 3050,
    MouseBiasLabel = 3051,
    MouseBias = 3052,
    EnableInputStats = 3053,
    ClearInputStats = 3054,
    InputStatsCanvas = 3055
};

int ControlId(SettingsControlId id)
{
    return static_cast<int>(id);
}

struct Settings
{
    std::wstring launchpadFolder;
    std::wstring hotkey = L"Alt+D";
    std::wstring displayMode = L"Spotlight";
    std::wstring language = L"English";
    int spotlightWidth = 740;
    int spotlightHeight = 460;
    int iconSize = 56;
    int appSpacing = 10;
    double wheelSensitivity = 1.0;
    bool startWithWindows = false;
    bool resetSearchOnOpen = true;
    bool showRecentAndFavorites = true;
    bool trackLaunchHistory = true;
    bool reduceMotion = false;
    bool initialImportCompleted = false;
    bool enableEverythingSearch = true;
    bool enableInputStats = true;
    bool enableHotwordsNoPrefix = true;
    bool enableInlineCalculator = true;
    std::wstring glassPreset = L"Crystal";
    int glassBlurPercent = 6;
    int glassTintPercent = 2;
    int glassRefractionPx = 30;
    int glassRimPercent = 95;
    int spotlightMouseBiasPercent = 72;
    int lastSettingsPage = 0;
};

struct Region
{
    std::wstring id;
    std::wstring name;
    int order = 0;
};

struct LaunchItem
{
    std::wstring sourcePath;
    std::wstring displayName;
    std::wstring regionId;
    int order = 0;
    HICON icon = nullptr;
    uint64_t iconLastUsed = 0;
    std::wstring stableId;
    std::vector<std::wstring> aliases;
    std::wstring subtitle;
    bool iconRequestPending = false;
    bool isExternalFile = false;
};

struct HitTile
{
    RECT bounds;
    int itemIndex = -1;
};

struct IconOpaqueBoundsCacheEntry
{
    HICON icon = nullptr;
    bool hasBounds = false;
    RECT bounds = {};
    int width = 0;
    int height = 0;
};

struct RegionHit
{
    RECT bounds;
    RECT headerBounds;
    std::wstring regionId;
};

struct DropTarget
{
    std::wstring regionId;
    int order = 0;
    bool valid = false;
};

struct RegionDropTarget
{
    std::wstring regionId;
    bool insertAfter = false;
    bool valid = false;
};

struct DragVisualOffset
{
    std::wstring sourcePath;
    double dx = 0.0;
    double dy = 0.0;
};

enum class DragMode
{
    None,
    Items,
    Region
};

enum class TileVisualState
{
    Normal,
    Hover,
    KeyboardFocus,
    Selected,
    MultiSelected,
    Pressed,
    DragSource,
    DropTarget
};

struct OrganizationFeedback
{
    std::wstring text;
    bool warning = false;
    bool hasUndo = false;
    ULONGLONG expiresAt = 0;
};

struct SpotlightLayerBuffer
{
    int width = 0;
    int height = 0;
    HDC baseDc = nullptr;
    HDC fullDc = nullptr;
    HBITMAP baseBitmap = nullptr;
    HBITMAP fullBitmap = nullptr;
    HGDIOBJ oldBaseBitmap = nullptr;
    HGDIOBJ oldFullBitmap = nullptr;
    void* baseBits = nullptr;
    void* fullBits = nullptr;
    // Legacy name: fallback ink is cleared; the composition input underlay
    // still has alpha 1 inside the rounded hit region (not an all-zero DIB).
    bool directPixelsTransparent = false;
};

struct SpotlightBackdropCapture
{
    int width = 0;
    int height = 0;
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    void* bits = nullptr;
};

HINSTANCE g_instance = nullptr;
HWND g_hwnd = nullptr;
HWND g_lastExternalForegroundHwnd = nullptr;
HWND g_settingsHwnd = nullptr;
bool g_settingsUpdating = false;
struct SettingsUpdateGuard
{
    bool previous = g_settingsUpdating;
    SettingsUpdateGuard() { g_settingsUpdating = true; }
    ~SettingsUpdateGuard() { g_settingsUpdating = previous; }
};
Settings g_settings;
std::vector<Region> g_regions;
std::vector<LaunchItem> g_items;
std::vector<LaunchItem> g_missingLayoutItems;
std::vector<int> g_filtered;
std::vector<HitTile> g_hits;
std::vector<IconOpaqueBoundsCacheEntry> g_iconBoundsCache;
std::vector<RegionHit> g_regionHits;
std::vector<std::wstring> g_selectedSourcePaths;
std::vector<std::wstring> g_selectedRegionIds;
llp::input::TextBuffer g_searchInput;
llp::accessibility::SearchAccessibility g_searchAccessibility;
llp::interaction::SpotlightState g_spotlightState;
llp::interaction::LaunchpadState g_launchpadState;
llp::organization::State g_organizationState;
OrganizationFeedback g_organizationFeedback;
llp::adaptive::Environment g_adaptiveEnvironment;
llp::adaptive::Policy g_adaptivePolicy;
llp::material::MaterialRenderer g_materialRenderer;
llp::motion::MotionTimeline g_motionTimeline;
llp::motion::Frame g_motionFrame;
llp::material::LightingVisual g_spotlightLighting;
bool g_motionFocusInitialized = false;
llp::interaction::FocusArea g_motionFocusArea = llp::interaction::FocusArea::Search;
std::uint64_t g_materialSceneGeneration = 0;
std::uint64_t g_materialHostIdentityCopies = 0;
std::uint64_t g_materialActivation = 0;
std::uint64_t g_requestedMaterialActivation = 0;
std::uint64_t g_requestedMaterialSceneGeneration = 0;
std::unordered_map<std::uint64_t, std::weak_ptr<const llp::material::IconRaster>> g_materialIconRasters;
UINT g_windowDpi = 96;
UINT g_settingsDpi = 96;
UINT g_testDpiOverride = 0;
bool g_adaptiveTestOverridesActive = false;
llp::adaptive::MonitorSource g_lastMonitorSource = llp::adaptive::MonitorSource::Primary;
std::wstring g_testMonitorDevice;
bool g_searchInputActive = false;
bool g_searchPointerSelecting = false;
int g_searchTextOffset = 0;
int g_selectedFilteredIndex = -1;
int g_scrollOffset = 0;
int g_contentHeight = 0;
std::wstring g_layoutViewMode = L"InlineRegions";
bool g_mouseDown = false;
int g_hoveredFilteredIndex = -1;
int g_pressedFilteredIndex = -1;
bool g_dragActive = false;
DragMode g_dragMode = DragMode::None;
int g_dragFilteredIndex = -1;
std::wstring g_pendingRegionDragId;
std::wstring g_regionDragId;
std::vector<std::wstring> g_dragSourcePaths;
POINT g_dragStart = {};
POINT g_dragCurrent = {};
DropTarget g_dropTarget;
DropTarget g_pendingDropTarget;
DWORD g_pendingDropTargetSince = 0;
RegionDropTarget g_regionDropTarget;
bool g_selectionBoxActive = false;
bool g_selectionBoxAdditive = false;
POINT g_selectionBoxStart = {};
POINT g_selectionBoxCurrent = {};
std::vector<DragVisualOffset> g_dragVisualOffsets;
std::vector<std::wstring> g_contextItemPaths;
std::wstring g_contextRegionId;
std::vector<std::wstring> g_contextRegionIds;
int g_modalDialogDepth = 0;
int g_settingsScrollOffset = 0;
int g_settingsContentHeight = 0;
uint64_t g_iconUseCounter = 0;
std::vector<int> g_filterScores;
ID2D1Factory* g_d2dFactory = nullptr;
ID2D1DCRenderTarget* g_d2dDcRenderTarget = nullptr;
IDWriteFactory* g_dwriteFactory = nullptr;
IDWriteTextFormat* g_searchTextFormat = nullptr;
IDWriteTextFormat* g_tileTextFormat = nullptr;
IDWriteTextFormat* g_headerTextFormat = nullptr;
IDWriteTextFormat* g_iconTextFormat = nullptr;
ID2D1Bitmap* g_spotlightBackdropD2dBitmap = nullptr;
HFONT g_uiFont = nullptr;
bool g_spotlightLayerBasePass = false;
BYTE g_spotlightPaintOpacity = 255;
bool g_spotlightLayerDirty = true;
SpotlightLayerBuffer g_spotlightLayerBuffer;
SpotlightBackdropCapture g_spotlightBackdrop;
UINT g_taskbarCreatedMessage = 0;
UINT g_materialEvidenceFreezeMessage = 0;
HWINEVENTHOOK g_desktopSwitchHook = nullptr;
HWINEVENTHOOK g_foregroundFocusHook = nullptr;
bool g_materialEvidenceActive = false;
// FinishHideNativeUi() performs the first host cleanup before the renderer
// thread has necessarily finished releasing GPU/COM owners.  A second trim is
// requested after the renderer publishes Hidden and releases its owned graph.
// Hidden is not a fence for the worker's later CoUninitialize or GPU retirement.
bool g_hiddenFootprintNeedsPostRendererTrim = false;
std::uint64_t g_hiddenHeapOptimizeCalls = 0;
std::uint64_t g_hiddenHeapOptimizeSuccesses = 0;
double g_hiddenHeapOptimizeLastMs = 0;
double g_hiddenHeapOptimizeMaxMs = 0;
bool g_trayIconAdded = false;
bool g_hotkeyRegistered = false;
int g_activeHotkeyId = HotkeyId;
bool g_diagnosticsUiMode = false;
std::wstring g_textInputProbePath;
std::wstring g_textInputProbeReadyPath;
bool g_searchAccessibilityReady = false;
bool g_imeCandidatePositionApplied = false;
bool g_textInputProbeWindowWasVisible = false;
POINT g_lastImeCandidatePoint = {};
ULONGLONG g_processStartTick = 0;
ULONGLONG g_settingsLoadedTick = 0;
ULONGLONG g_shellReadyTick = 0;
ULONGLONG g_catalogStartTick = 0;
bool g_catalogStarted = false;
int g_trayAddAttempts = 0;
int g_trayRetryAttempts = 0;
int g_taskbarRecoveryCount = 0;
std::wstring g_startupLogPath;
std::wstring g_startupProbePath;
std::wstring g_settingsStatus = L"No settings changes in this session.";
bool g_settingsRecoveredFromBackup = false;
bool g_settingsMigrated = false;
std::wstring g_settingsPersistenceError;
bool g_layoutRecoveredFromBackup = false;
bool g_layoutMigrated = false;
std::wstring g_layoutPersistenceError;
std::wstring g_layoutQuarantinePath;
std::wstring g_searchHistoryStatus = L"Search history has not loaded yet.";
bool g_searchHistoryWritable = true;
bool g_searchHistoryLoaded = false;
llp::search::HistoryPersistence g_historyPersistence;
llp::shell::ShellBroker g_shellBroker;
llp::search::Index g_searchIndex;
llp::search::History g_searchHistory;
uint64_t g_catalogGeneration = 0;
uint64_t g_requestedCatalogGeneration = 0;
bool g_catalogRefreshPending = false;
std::wstring g_catalogFolderIdentity;
std::wstring g_catalogStatus = L"Catalog has not loaded yet.";
DWORD g_catalogBrokerThreadId = 0;

struct CatalogBrokerProbeState
{
    bool active = false;
    int stage = 0;
    DWORD delayMilliseconds = 0;
    std::wstring outputPath;
    ULONGLONG inputPostedTick = 0;
    uint64_t inputResponseMilliseconds = 0;
    size_t cachedItemCountBeforeRefresh = 0;
    size_t cachedItemCountDuringRefresh = 0;
    std::wstring cachedStableIdBeforeRefresh;
    uint64_t refreshMilliseconds = 0;
    DWORD brokerThreadId = 0;
    std::wstring apartment;
    bool shutdownPersistenceQueued = false;
    bool shutdownHistoryPersistenceQueued = false;
};

struct ShellImportProbeState
{
    bool active = false;
    int stage = 0;
    int repeat = 2;
    int firstImported = 0;
    int secondImported = 0;
    int firstSkippedReparsePoints = 0;
    std::wstring outputPath;
    std::wstring root;
    std::wstring destination;
    DWORD brokerThreadId = 0;
    std::wstring apartment;
};

struct SpotlightOpenTiming
{
    double catalogLayoutMs = 0;
    double backdropMs = 0;
    double sceneSnapshotMs = 0;
    double directPaintMs = 0;
    double rendererDispatchMs = 0;
    double focusMs = 0;
    double totalMs = 0;
};

struct SpotlightFlowProbeState
{
    bool active = false;
    bool readyWritten = false;
    std::wstring outputPath;
    std::wstring readyPath;
    int hotkeyMessages = 0;
    int searchEnterLaunches = 0;
    int resultEnterLaunches = 0;
    int successfulLaunches = 0;
    int searchFocusedOnOpen = 0;
    std::vector<int> selectedIndexOnOpen;
    std::vector<uint64_t> inputReadyMilliseconds;
    std::vector<std::wstring> requestedPaths;
    std::vector<std::wstring> focusedResultPaths;
    std::uint64_t materialSceneGeneration = 0;
    std::uint64_t materialPresentedFrames = 0;
    std::string materialPath = "fallback";
    std::string materialFailure = "None";
    std::string materialState = "hidden";
    bool launchpadModeTransitionPaintInProgress = false;
    bool launchpadModeTransitionPaintObserved = false;
    bool launchpadModeTransitionPaintedBeforeApplyReturn = false;
    bool launchpadModeTransitionLayeredAfterApply = false;
    bool hideSceneRaceInjected = false;
    std::uint64_t hideSceneRaceActivation = 0;
    std::uint64_t hideSceneRaceGeneration = 0;
    bool latestHideRaceInjected = false;
    std::wstring latestHideRaceMode;
    std::uint64_t latestHideRaceActivation = 0;
    std::uint64_t latestHideRaceGeneration = 0;
    bool composeHideLifetimeInjected = false;
    std::uint64_t hiddenIconResults = 0;
    SpotlightOpenTiming lastOpenTiming;
    std::uint64_t openTimingCount = 0;
};

struct LaunchpadFlowProbeState
{
    bool active = false;
    bool readyWritten = false;
    bool blockedBrowseDragRecorded = false;
    std::wstring outputPath;
    std::wstring readyPath;
    int hotkeyMessages = 0;
    int modeTransitions = 0;
    int browsePresses = 0;
    int browseClickLaunches = 0;
    int editSelectionClicks = 0;
    int maxSelectedItems = 0;
    int marqueeBegins = 0;
    int itemDragBegins = 0;
    int regionDragBegins = 0;
    int blockedBrowseDrags = 0;
    int successfulLaunches = 0;
    int lastPointerX = -1;
    int lastPointerY = -1;
    int lastHitCount = 0;
    int lastMatchedIndex = -1;
    std::vector<std::wstring> requestedPaths;
};

struct OrganizationProbeState
{
    bool active = false;
    int stage = 0;
    std::wstring outputPath;
    std::wstring root;
    std::wstring firstPath;
    std::wstring secondPath;
    std::wstring thirdPath;
    int batchRemoved = 0;
    int batchFailed = 0;
    int batchRestored = 0;
    int batchRestoreFailed = 0;
    int collisionRestoreFailed = 0;
    int retryRestored = 0;
    uint64_t batchUndoToken = 0;
    uint64_t collisionUndoToken = 0;
    DWORD brokerThreadId = 0;
    std::wstring apartment;
    bool batchAbsentAfterRecycle = false;
    bool batchContentsRestored = false;
    bool collisionPreserved = false;
    bool retryContentRestored = false;
};

struct RegionUndoProbeState
{
    bool active = false;
    std::wstring outputPath;
    std::wstring regionId = L"work";
    bool regionDeleted = false;
    bool itemsMovedToUncategorized = false;
    bool sourceFilesPreserved = false;
    bool undoAvailable = false;
    bool regionRestored = false;
    bool placementsRestored = false;
    bool exactOrderRestored = false;
};

struct MaterialProbeHostState
{
    llp::material::MaterialRenderer* renderer = nullptr;
    llp::material::ShowRequest request;
    std::wstring outputPath;
    std::wstring readyPath;
    std::uint64_t probeGeneration = 0;
    bool readyWritten = false;
};

CatalogBrokerProbeState g_catalogBrokerProbe;
ShellImportProbeState g_shellImportProbe;
SpotlightFlowProbeState g_spotlightFlowProbe;
struct SpotlightFallbackPaintEvidence
{
    int regionHeaderCount = 0;
    int favoriteBadgeCount = 0;
    std::vector<std::wstring> itemStableIds;
    std::vector<std::wstring> itemTitles;
    std::vector<RECT> itemBounds;
    std::vector<int> itemIconTops;
    std::vector<int> itemTitleTops;
};
SpotlightFallbackPaintEvidence g_spotlightFallbackPaintEvidence;
struct SpotlightDirectTransitionFailureEvidence
{
    bool injected = false;
    llp::material::LifecycleState failureState = llp::material::LifecycleState::Hidden;
    llp::material::RenderPath failurePath = llp::material::RenderPath::Fallback;
    bool directTransparentAfterFailureHandler = false;
    bool fallbackRestoredAfterHidden = false;
    llp::material::LifecycleState fallbackRestoreState = llp::material::LifecycleState::Hidden;
    int preHiddenStatusCallbacks = 0;
    bool stoppingStatusCallbackSynchronous = false;
    bool directTransparentAfterPreHiddenCallbacks = true;
    bool windowHiddenAfterFailureHandler = false;
    bool windowHiddenDuringPreHiddenCallbacks = true;
    int preHiddenVisibleOpaqueOverlapCallbacks = 0;
    int preHiddenOpaqueFallbackPaints = 0;
    int hiddenFallbackRestorePaints = 0;
    bool windowVisibleAfterHiddenRestore = false;
};
SpotlightDirectTransitionFailureEvidence g_spotlightDirectTransitionFailureEvidence;
struct SpotlightSelfCaptureEvidence
{
    bool active = false;
    bool captured = false;
    int mainMarkerPixels = 0;
    int settingsMarkerPixels = 0;
    RECT mainMarker = {};
    RECT settingsMarker = {};
};
SpotlightSelfCaptureEvidence g_spotlightSelfCaptureEvidence;
bool g_spotlightFallbackRestorePending = false;
std::uint64_t g_spotlightFallbackRestoreActivation = 0;
LaunchpadFlowProbeState g_launchpadFlowProbe;
OrganizationProbeState g_organizationProbe;
RegionUndoProbeState g_regionUndoProbe;

bool ShowTextInputDialog(const std::wstring& title, const std::wstring& label, const std::wstring& initialValue, std::wstring& result);
bool RegisterCurrentHotkey();
bool SaveLayout();
void RequestCatalogRefresh(DWORD testDelayMilliseconds = 0);
void QueueItemIcon(LaunchItem& item);
void ShowSettingsWindow();
void LayoutSettingsWindow(HWND hwnd);
void AppendStartupLog(const wchar_t* stage, bool succeeded, const std::wstring& detail);
void ShowWorkspaceContextMenu(POINT point);
void RebuildFiltered();
void DestroyDirectRenderer();
void RemoveTrayIcon();
bool IsSpotlightBaseLayerPass();
void ActivateSearchInput();
bool InitializeDirectRenderer();
bool IsSpotlightMode();
bool PaintSpotlightLayeredWindow(bool repaint = true);
bool PresentTransparentSpotlightDirectLayer();
RECT SpotlightOwnershipProbeRect(int width, int height);
bool SpotlightDevelopmentFlowProbeEnabled();
bool SpotlightOwnershipProbeEnabled();
bool SpotlightTransparentTransitionFailureProbeEnabled();
bool SpotlightHideSceneRaceProbeEnabled();
std::wstring SpotlightLatestHideRaceProbeMode();
bool SpotlightComposeHideLifetimeProbeEnabled();
bool SpotlightSelfCaptureProbeEnabled();
bool SpotlightFallbackPaintEvidenceEnabled();
void ReleaseSpotlightLayerBuffer();
void ReleaseSpotlightBackdrop();
bool CaptureSpotlightBackdrop(const RECT& windowRect);
ID2D1Bitmap* GetSpotlightBackdropD2dBitmap(ID2D1DCRenderTarget* target);
void RebuildSearchIndex();
void DrawSearchSurface(HDC dc, const RECT& client);
void DrawSearchSurface(ID2D1DCRenderTarget* target, const RECT& client);
int CalculateColumnCount(const RECT& client);
std::wstring NormalizeHotkeyText(const std::wstring& value);
void RequestSearchRepaint(HWND hwnd, bool erase);
void ResetDragState();
void UpdateImeWindowPosition(HWND hwnd);
void RequestOrganizationUndo();
bool ProbeFileExists(const std::wstring& path);
void RefreshAdaptiveEnvironment();
void ResetScaleSensitiveResources();
std::shared_ptr<const llp::material::SceneSnapshot> BuildMaterialSceneSnapshot(const RECT& client);
void SubmitMaterialSceneIfVisible();
double MotionNowMs();
void ApplyMotionFrame(bool forcePaint = false);
void FinishHideNativeUi();
void StartMotionTimer();
void StopMotionTimer();
void RebuildVisibleMaterialRenderer();
bool WriteSpotlightFlowReadyState(bool readOnlySnapshot = false);
bool WriteMaterialProbeState(HWND hwnd);
bool WriteMaterialProbeState(MaterialProbeHostState& state);
bool CommandLineHasArgument(const wchar_t* expected);
HMONITOR SpotlightTargetMonitor();
bool ResolveRequestedTestMonitor(HMONITOR& monitor, MONITORINFOEXW* info);

template <typename T>
void SafeRelease(T*& value)
{
    if (value)
    {
        value->Release();
        value = nullptr;
    }
}

void CopyText(wchar_t* dest, size_t count, const wchar_t* source)
{
    if (count == 0) return;
    lstrcpynW(dest, source ? source : L"", static_cast<int>(count));
}

std::wstring ToLower(std::wstring value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return value;
}

bool ContainsIgnoreCase(const std::wstring& text, const std::wstring& query)
{
    return ToLower(text).find(ToLower(query)) != std::wstring::npos;
}

bool StartsWithIgnoreCase(const std::wstring& text, const std::wstring& prefix)
{
    if (prefix.size() > text.size()) return false;
    return CompareStringOrdinal(text.c_str(), static_cast<int>(prefix.size()), prefix.c_str(), static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL;
}

std::wstring Trim(std::wstring value)
{
    while (!value.empty() && std::iswspace(value.front())) value.erase(value.begin());
    while (!value.empty() && std::iswspace(value.back())) value.pop_back();
    return value;
}

bool IsChineseLanguage(const std::wstring& language)
{
    return ContainsIgnoreCase(language, L"Chinese") || ContainsIgnoreCase(language, L"中文") || ContainsIgnoreCase(language, L"zh");
}

const wchar_t* Text(const wchar_t* english, const wchar_t* chinese)
{
    return IsChineseLanguage(g_settings.language) ? chinese : english;
}

std::wstring FormatDouble(double value)
{
    wchar_t buffer[32] = {};
    std::swprintf(buffer, ARRAYSIZE(buffer), L"%.2f", value);
    std::wstring text = buffer;
    while (text.find(L'.') != std::wstring::npos && !text.empty() && text.back() == L'0') text.pop_back();
    if (!text.empty() && text.back() == L'.') text.pop_back();
    return text;
}

int ScaleDip(int value)
{
    return llp::geometry::ScaleDip(value, static_cast<int>(g_windowDpi));
}

int ScaleTextDip(int value)
{
    return llp::geometry::ScaleTextDip(value, static_cast<int>(g_windowDpi), g_adaptivePolicy.textScalePercent);
}

int SearchTop()
{
    return ScaleDip(34);
}

int SearchBottom()
{
    return SearchTop() + std::max(ScaleDip(50), ScaleTextDip(32) + ScaleDip(18));
}

int ContentClipTop()
{
    return SearchBottom() + ScaleDip(16);
}

llp::geometry::SceneMetrics CurrentSceneMetrics(const RECT& client)
{
    llp::geometry::MetricsRequest request;
    request.clientWidthPx = static_cast<int>(client.right - client.left);
    request.clientHeightPx = static_cast<int>(client.bottom - client.top);
    request.dpi = static_cast<int>(g_windowDpi);
    request.textScalePercent = g_adaptivePolicy.textScalePercent;
    request.spotlight = IsSpotlightMode();
    request.tileSizeDip = std::max(112, g_settings.iconSize + 72);
    request.gapDip = std::clamp(g_settings.appSpacing * 2, 0, 56);
    return llp::geometry::BuildSceneMetrics(request);
}

RECT WinMetricsRect(const llp::geometry::Rect& rect)
{
    return { rect.left, rect.top, rect.right, rect.bottom };
}

RECT ContentClipRect(const RECT& client)
{
    return WinMetricsRect(CurrentSceneMetrics(client).contentClip);
}

RECT SearchRect(const RECT& client)
{
    return WinMetricsRect(CurrentSceneMetrics(client).search);
}

RECT SearchTextRect(const RECT& searchRect)
{
    const int inset = ScaleDip(22);
    return { searchRect.left + inset, searchRect.top, searchRect.right - inset, searchRect.bottom };
}

RECT SpotlightAuxiliaryRect(const RECT& client)
{
    return WinMetricsRect(CurrentSceneMetrics(client).auxiliary);
}

RECT LaunchpadEditRect(const RECT& client)
{
    return WinMetricsRect(CurrentSceneMetrics(client).editControl);
}

std::wstring SearchCommittedText()
{
    return g_searchInput.Text();
}

std::wstring SearchDisplayText()
{
    return g_searchInput.DisplayText();
}

int TileSize()
{
    return ScaleDip(std::max(112, g_settings.iconSize + 72));
}

int IconSizePx()
{
    return ScaleDip(g_settings.iconSize);
}

int TileGap()
{
    return ScaleDip(std::clamp(g_settings.appSpacing * 2, 0, 56));
}

int WheelScrollStep()
{
    return static_cast<int>(std::round(ScaleDip(96) * g_settings.wheelSensitivity));
}

bool EndsWithIgnoreCase(const std::wstring& value, const wchar_t* suffix)
{
    const auto suffixLength = lstrlenW(suffix);
    if (static_cast<int>(value.size()) < suffixLength) return false;
    return CompareStringOrdinal(
        value.c_str() + value.size() - suffixLength,
        suffixLength,
        suffix,
        suffixLength,
        TRUE) == CSTR_EQUAL;
}

std::wstring GetFileStem(const std::wstring& path)
{
    const wchar_t* fileName = PathFindFileNameW(path.c_str());
    std::wstring stem = fileName ? fileName : path;
    const auto dot = stem.find_last_of(L'.');
    if (dot != std::wstring::npos)
    {
        stem.resize(dot);
    }
    return stem;
}

std::wstring GetAppDataPath()
{
    wchar_t appData[MAX_PATH] = L"";
    DWORD length = GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L"";
    return appData;
}

std::wstring GetUserProfilePath()
{
    wchar_t profile[MAX_PATH] = L"";
    DWORD length = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L"";
    return profile;
}

std::wstring GetProgramDataPath()
{
    wchar_t programData[MAX_PATH] = L"";
    DWORD length = GetEnvironmentVariableW(L"PROGRAMDATA", programData, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    return programData;
}

std::wstring JoinPath(const std::wstring& left, const wchar_t* right)
{
    std::wstring result = left;
    if (!result.empty() && result.back() != L'\\' && result.back() != L'/')
    {
        result += L"\\";
    }
    result += right;
    return result;
}

std::wstring Utf8ToWide(const std::string& value)
{
    if (value.empty()) return {};
    int count = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring wide(count, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), wide.data(), count);
    return wide;
}

std::string WideToUtf8(const std::wstring& value)
{
    if (value.empty()) return {};
    int count = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0) return {};
    std::string utf8(count, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), utf8.data(), count, nullptr, nullptr);
    return utf8;
}

int NormalizeSpotlightWidth(int value)
{
    return value <= 0 ? 980 : std::clamp(value, 520, 1600);
}

int NormalizeSpotlightHeight(int value)
{
    return value <= 0 ? 720 : std::clamp(value, 420, 1000);
}

int NormalizeAppSpacing(int value)
{
    return std::clamp(value, 0, 28);
}

double NormalizeWheelSensitivity(double value)
{
    if (!std::isfinite(value) || value <= 0) return 1.0;
    return std::clamp(value, 0.5, 3.0);
}

std::string EscapeJson(const std::wstring& value)
{
    std::string result;
    for (wchar_t ch : value)
    {
        switch (ch)
        {
        case L'"': result += "\\\""; break;
        case L'\\': result += "\\\\"; break;
        case L'\b': result += "\\b"; break;
        case L'\f': result += "\\f"; break;
        case L'\n': result += "\\n"; break;
        case L'\r': result += "\\r"; break;
        case L'\t': result += "\\t"; break;
        default:
            if (ch < 0x20)
            {
                char buffer[8] = {};
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned>(ch));
                result += buffer;
            }
            else
            {
                result += WideToUtf8(std::wstring(1, ch));
            }
            break;
        }
    }
    return result;
}

void AppendPersistenceError(std::wstring& target, const std::wstring& message)
{
    if (message.empty()) return;
    if (target.empty())
    {
        target = message;
    }
    else if (target.find(message) == std::wstring::npos)
    {
        target += L" " + message;
    }
}

bool TryGetJsonInt(const Json& value, int& result)
{
    if (value.is_number_unsigned())
    {
        const auto number = value.get<uint64_t>();
        if (number > static_cast<uint64_t>(std::numeric_limits<int>::max())) return false;
        result = static_cast<int>(number);
        return true;
    }
    if (!value.is_number_integer()) return false;
    const auto number = value.get<int64_t>();
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) return false;
    result = static_cast<int>(number);
    return true;
}

std::wstring GetLightLaunchpadDataPath()
{
    const auto appData = GetAppDataPath();
    return appData.empty() ? L"" : JoinPath(appData, L"LightLaunchpad");
}

std::wstring GetLayoutPath()
{
    const auto dataPath = GetLightLaunchpadDataPath();
    return dataPath.empty() ? L"" : llp::persistence::ScopedLayoutPath(dataPath, g_settings.launchpadFolder);
}

std::wstring GetInputStatsPath()
{
    return JoinPath(GetLightLaunchpadDataPath(), L"input-stats.json");
}

std::wstring GetHotwordsPath()
{
    return JoinPath(GetLightLaunchpadDataPath(), L"hotwords.json");
}

llp::clipboard::ClipboardStore g_clipboardStore(200);

std::wstring GetClipboardHistoryPath()
{
    return JoinPath(GetLightLaunchpadDataPath(), L"clipboard-history.json");
}

std::wstring GetClipboardCachePath()
{
    return JoinPath(GetLightLaunchpadDataPath(), L"clipboard-cache");
}

llp::clipboard_ui::OverlayCallbacks BuildClipboardOverlayCallbacks()
{
    llp::clipboard_ui::OverlayCallbacks cb;
    cb.getStore = []() { return &g_clipboardStore; };
    cb.onStoreMutated = []() { g_clipboardStore.SaveToFile(GetClipboardHistoryPath()); };
    cb.isDarkMode = []() { return g_adaptivePolicy.darkMode; };
    cb.isChinese = []() { return IsChineseLanguage(g_settings.language); };
    cb.getMouseBiasPercent = []() { return g_settings.spotlightMouseBiasPercent; };
    return cb;
}

std::wstring GetSettingsPath()
{
    const auto dataPath = GetLightLaunchpadDataPath();
    return dataPath.empty() ? L"" : JoinPath(dataPath, L"settings.json");
}

std::wstring GetSearchHistoryPath()
{
    const auto dataPath = GetLightLaunchpadDataPath();
    return dataPath.empty() ? L"" : JoinPath(dataPath, L"search-history.json");
}

bool EnsureParentDirectory(const std::wstring& path)
{
    if (path.empty()) return false;
    wchar_t directory[MAX_PATH] = L"";
    CopyText(directory, ARRAYSIZE(directory), path.c_str());
    if (!PathRemoveFileSpecW(directory) || directory[0] == L'\0') return true;
    const int result = SHCreateDirectoryExW(nullptr, directory, nullptr);
    return result == ERROR_SUCCESS || result == ERROR_ALREADY_EXISTS || result == ERROR_FILE_EXISTS;
}

bool WriteFileUtf8(const std::wstring& path, const std::string& content)
{
    if (path.empty()) return false;
    if (!EnsureParentDirectory(path)) return false;

    const auto temporaryPath = path + L".tmp";
    HANDLE file = CreateFileW(temporaryPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    const bool ok = WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr)
        && written == content.size();
    CloseHandle(file);
    if (!ok)
    {
        DeleteFileW(temporaryPath.c_str());
        return false;
    }

    if (MoveFileExW(temporaryPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE)
    {
        DeleteFileW(temporaryPath.c_str());
        return false;
    }
    return true;
}

void LoadSettings()
{
    const auto profile = GetUserProfilePath();
    Settings loaded;
    loaded.launchpadFolder = profile.empty() ? L"Launchpad" : JoinPath(profile, L"Launchpad");
    g_settingsRecoveredFromBackup = false;
    g_settingsMigrated = false;
    g_settingsPersistenceError.clear();

    const auto loadResult = llp::persistence::LoadJsonWithRecovery(GetSettingsPath());
    g_settingsRecoveredFromBackup = loadResult.recoveredFromBackup;
    g_settingsPersistenceError = loadResult.error;
    if (!loadResult.document.is_object())
    {
        g_settings = loaded;
        return;
    }

    const Json& document = loadResult.document;
    int schemaVersion = 1;
    if (document.contains("SchemaVersion") && !TryGetJsonInt(document["SchemaVersion"], schemaVersion))
    {
        g_settingsPersistenceError = L"Settings SchemaVersion must be a supported integer.";
        g_settings = loaded;
        return;
    }
    if (schemaVersion < 1 || schemaVersion > llp::persistence::CurrentSchemaVersion)
    {
        g_settingsPersistenceError = L"Unsupported settings schema version " + std::to_wstring(schemaVersion) + L".";
        g_settings = loaded;
        return;
    }
    g_settingsMigrated = schemaVersion < llp::persistence::CurrentSchemaVersion;

    auto readString = [&](const char* key, const std::wstring& fallback) {
        if (!document.contains(key)) return fallback;
        if (!document[key].is_string())
        {
            AppendPersistenceError(g_settingsPersistenceError, L"Settings field " + llp::persistence::Utf8ToWide(key) + L" must be a string.");
            return fallback;
        }
        const auto value = llp::persistence::Utf8ToWide(document[key].get<std::string>());
        if (value.empty())
        {
            AppendPersistenceError(g_settingsPersistenceError, L"Settings field " + llp::persistence::Utf8ToWide(key) + L" must not be empty.");
            return fallback;
        }
        return value;
    };
    auto readInt = [&](const char* key, int fallback) {
        if (!document.contains(key)) return fallback;
        int value = fallback;
        if (!TryGetJsonInt(document[key], value))
        {
            AppendPersistenceError(g_settingsPersistenceError, L"Settings field " + llp::persistence::Utf8ToWide(key) + L" must be an in-range integer.");
            return fallback;
        }
        return value;
    };
    auto readDouble = [&](const char* key, double fallback) {
        if (!document.contains(key)) return fallback;
        if (!document[key].is_number())
        {
            AppendPersistenceError(g_settingsPersistenceError, L"Settings field " + llp::persistence::Utf8ToWide(key) + L" must be a number.");
            return fallback;
        }
        return document[key].get<double>();
    };
    auto readBool = [&](const char* key, bool fallback) {
        if (!document.contains(key)) return fallback;
        if (!document[key].is_boolean())
        {
            AppendPersistenceError(g_settingsPersistenceError, L"Settings field " + llp::persistence::Utf8ToWide(key) + L" must be a boolean.");
            return fallback;
        }
        return document[key].get<bool>();
    };

    loaded.launchpadFolder = readString("LaunchpadFolder", loaded.launchpadFolder);
    loaded.hotkey = NormalizeHotkeyText(readString("Hotkey", loaded.hotkey));
    loaded.displayMode = readString("DisplayMode", loaded.displayMode);
    loaded.language = readString("Language", loaded.language);
    const auto iconSize = readString("IconSize", L"Medium");
    if (ContainsIgnoreCase(iconSize, L"Large")) loaded.iconSize = 72;
    else if (ContainsIgnoreCase(iconSize, L"Small")) loaded.iconSize = 42;
    else loaded.iconSize = 56;
    loaded.spotlightWidth = NormalizeSpotlightWidth(readInt("SpotlightWidth", loaded.spotlightWidth));
    loaded.spotlightHeight = NormalizeSpotlightHeight(readInt("SpotlightHeight", loaded.spotlightHeight));
    loaded.appSpacing = NormalizeAppSpacing(readInt("AppSpacing", loaded.appSpacing));
    loaded.wheelSensitivity = NormalizeWheelSensitivity(readDouble("WheelSensitivity", loaded.wheelSensitivity));
    loaded.startWithWindows = readBool("StartWithWindows", loaded.startWithWindows);
    loaded.resetSearchOnOpen = readBool("ResetSearchOnOpen", loaded.resetSearchOnOpen);
    loaded.showRecentAndFavorites = readBool("ShowRecentAndFavorites", loaded.showRecentAndFavorites);
    loaded.trackLaunchHistory = readBool("TrackLaunchHistory", loaded.trackLaunchHistory);
    loaded.reduceMotion = readBool("ReduceMotion", loaded.reduceMotion);
    loaded.initialImportCompleted = readBool("InitialImportCompleted", loaded.initialImportCompleted);
    loaded.enableEverythingSearch = readBool("EnableEverythingSearch", loaded.enableEverythingSearch);
    loaded.enableInputStats = readBool("EnableInputStats", loaded.enableInputStats);
        loaded.enableHotwordsNoPrefix = readBool("EnableHotwordsNoPrefix", loaded.enableHotwordsNoPrefix);
        loaded.enableInlineCalculator = readBool("EnableInlineCalculator", loaded.enableInlineCalculator);
    loaded.glassPreset = readString("GlassPreset", loaded.glassPreset);
    loaded.glassBlurPercent = std::clamp(readInt("GlassBlurPercent", loaded.glassBlurPercent), 0, 100);
    loaded.glassTintPercent = std::clamp(readInt("GlassTintPercent", loaded.glassTintPercent), 0, 60);
    loaded.glassRefractionPx = std::clamp(readInt("GlassRefractionPx", loaded.glassRefractionPx), 0, 45);
    loaded.glassRimPercent = std::clamp(readInt("GlassRimPercent", loaded.glassRimPercent), 0, 100);
    loaded.spotlightMouseBiasPercent = std::clamp(readInt("SpotlightMouseBiasPercent", loaded.spotlightMouseBiasPercent), 0, 100);
    loaded.lastSettingsPage = std::clamp(readInt("LastSettingsPage", 0), 0, 5);
    g_settings = loaded;
    g_searchHistory.SetTrackingEnabled(g_settings.trackLaunchHistory);
}

std::wstring IconSizeName()
{
    if (g_settings.iconSize <= 44) return L"Small";
    if (g_settings.iconSize >= 64) return L"Large";
    return L"Medium";
}

bool SaveSettings(const Settings& settings)
{
    const std::wstring iconSizeName = settings.iconSize <= 44 ? L"Small" : (settings.iconSize >= 64 ? L"Large" : L"Medium");
    Json document = {
        { "SchemaVersion", llp::persistence::CurrentSchemaVersion },
        { "LaunchpadFolder", llp::persistence::WideToUtf8(settings.launchpadFolder) },
        { "Hotkey", llp::persistence::WideToUtf8(settings.hotkey) },
        { "StartWithWindows", settings.startWithWindows },
        { "IconSize", llp::persistence::WideToUtf8(iconSizeName) },
        { "ViewMode", llp::persistence::WideToUtf8(g_layoutViewMode) },
        { "IconQuality", "High" },
        { "DisplayMode", llp::persistence::WideToUtf8(settings.displayMode) },
        { "Language", llp::persistence::WideToUtf8(settings.language) },
        { "SpotlightWidth", settings.spotlightWidth },
        { "SpotlightHeight", settings.spotlightHeight },
        { "AppSpacing", settings.appSpacing },
        { "WheelSensitivity", settings.wheelSensitivity },
        { "ResetSearchOnOpen", settings.resetSearchOnOpen },
        { "ShowRecentAndFavorites", settings.showRecentAndFavorites },
        { "TrackLaunchHistory", settings.trackLaunchHistory },
        { "ReduceMotion", settings.reduceMotion },
        { "InitialImportCompleted", settings.initialImportCompleted },
        { "EnableEverythingSearch", settings.enableEverythingSearch },
        { "EnableInputStats", settings.enableInputStats },
        { "EnableHotwordsNoPrefix", settings.enableHotwordsNoPrefix },
        { "EnableInlineCalculator", settings.enableInlineCalculator },
        { "GlassPreset", llp::persistence::WideToUtf8(settings.glassPreset) },
        { "GlassBlurPercent", settings.glassBlurPercent },
        { "GlassTintPercent", settings.glassTintPercent },
        { "GlassRefractionPx", settings.glassRefractionPx },
        { "GlassRimPercent", settings.glassRimPercent },
        { "SpotlightMouseBiasPercent", settings.spotlightMouseBiasPercent },
        { "LastSettingsPage", settings.lastSettingsPage }
    };
    std::wstring error;
    const bool saved = llp::persistence::WriteJsonAtomicWithBackup(GetSettingsPath(), document, error);
    if (!saved) g_settingsPersistenceError = error;
    return saved;
}

bool RegionExists(const std::wstring& id)
{
    return std::any_of(g_regions.begin(), g_regions.end(), [&](const Region& region) {
        return CompareStringOrdinal(region.id.c_str(), -1, id.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
}

std::wstring RegionName(const std::wstring& id)
{
    auto found = std::find_if(g_regions.begin(), g_regions.end(), [&](const Region& region) {
        return CompareStringOrdinal(region.id.c_str(), -1, id.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
    return found == g_regions.end() ? id : found->name;
}

int RegionOrder(const std::wstring& id)
{
    auto found = std::find_if(g_regions.begin(), g_regions.end(), [&](const Region& region) {
        return CompareStringOrdinal(region.id.c_str(), -1, id.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
    return found == g_regions.end() ? 9999 : found->order;
}

bool SamePath(const std::wstring& left, const std::wstring& right)
{
    const auto normalizedLeft = llp::persistence::NormalizeFolderIdentity(left);
    const auto normalizedRight = llp::persistence::NormalizeFolderIdentity(right);
    return CompareStringOrdinal(normalizedLeft.c_str(), -1, normalizedRight.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool ContainsPath(const std::vector<std::wstring>& paths, const std::wstring& sourcePath)
{
    return std::any_of(paths.begin(), paths.end(), [&](const std::wstring& path) {
        return SamePath(path, sourcePath);
    });
}

void SetSingleSelection(const std::wstring& sourcePath)
{
    if (!IsSpotlightMode() && !g_launchpadState.AllowsSelection()) return;
    g_selectedSourcePaths.clear();
    if (!sourcePath.empty())
    {
        g_selectedSourcePaths.push_back(sourcePath);
    }
}

void ToggleSelection(const std::wstring& sourcePath)
{
    if (!IsSpotlightMode() && !g_launchpadState.AllowsSelection()) return;
    auto found = std::find_if(g_selectedSourcePaths.begin(), g_selectedSourcePaths.end(), [&](const std::wstring& path) {
        return SamePath(path, sourcePath);
    });
    if (found == g_selectedSourcePaths.end())
    {
        g_selectedSourcePaths.push_back(sourcePath);
    }
    else
    {
        g_selectedSourcePaths.erase(found);
    }
}

bool IsSelected(const std::wstring& sourcePath)
{
    return ContainsPath(g_selectedSourcePaths, sourcePath);
}

bool IsUncategorizedRegion(const std::wstring& regionId)
{
    return CompareStringOrdinal(regionId.c_str(), -1, L"uncategorized", -1, TRUE) == CSTR_EQUAL;
}

bool ContainsRegionId(const std::vector<std::wstring>& regionIds, const std::wstring& regionId)
{
    return std::any_of(regionIds.begin(), regionIds.end(), [&](const std::wstring& id) {
        return CompareStringOrdinal(id.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
}

void SetSingleRegionSelection(const std::wstring& regionId)
{
    if (!g_launchpadState.AllowsSelection()) return;
    g_selectedRegionIds.clear();
    if (!regionId.empty())
    {
        g_selectedRegionIds.push_back(regionId);
    }
}

void ToggleRegionSelection(const std::wstring& regionId)
{
    if (!g_launchpadState.AllowsSelection()) return;
    auto found = std::find_if(g_selectedRegionIds.begin(), g_selectedRegionIds.end(), [&](const std::wstring& id) {
        return CompareStringOrdinal(id.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
    if (found == g_selectedRegionIds.end())
    {
        g_selectedRegionIds.push_back(regionId);
    }
    else
    {
        g_selectedRegionIds.erase(found);
    }
}

bool IsRegionSelected(const std::wstring& regionId)
{
    return ContainsRegionId(g_selectedRegionIds, regionId);
}

std::vector<std::wstring> ResolveRegionContextIds(const std::wstring& primaryRegionId)
{
    if (IsRegionSelected(primaryRegionId) && !g_selectedRegionIds.empty())
    {
        return g_selectedRegionIds;
    }

    return { primaryRegionId };
}

std::vector<std::wstring> ResolveDragSourcePaths(const LaunchItem& primary)
{
    if (IsSelected(primary.sourcePath) && !g_selectedSourcePaths.empty())
    {
        return g_selectedSourcePaths;
    }

    return { primary.sourcePath };
}

void AddDefaultRegion()
{
    if (!RegionExists(L"uncategorized"))
    {
        g_regions.push_back({ L"uncategorized", L"Uncategorized", 0 });
    }
}

void SortItems()
{
    std::sort(g_items.begin(), g_items.end(), [](const LaunchItem& left, const LaunchItem& right) {
        const int leftRegion = RegionOrder(left.regionId);
        const int rightRegion = RegionOrder(right.regionId);
        if (leftRegion != rightRegion) return leftRegion < rightRegion;
        if (left.order != right.order) return left.order < right.order;
        return CompareStringOrdinal(left.displayName.c_str(), -1, right.displayName.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
}

std::vector<Region> OrderedRegions()
{
    auto regions = g_regions;
    std::sort(regions.begin(), regions.end(), [](const Region& left, const Region& right) {
        if (left.order != right.order) return left.order < right.order;
        return CompareStringOrdinal(left.name.c_str(), -1, right.name.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    return regions;
}

int CountItemsInRegion(const std::wstring& regionId, const std::vector<std::wstring>& excludeSourcePaths)
{
    int count = 0;
    for (const auto& item : g_items)
    {
        if (ContainsPath(excludeSourcePaths, item.sourcePath)) continue;
        if (CompareStringOrdinal(item.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            count++;
        }
    }
    return count;
}

int CountItemsInRegion(const std::wstring& regionId, const std::wstring& excludeSourcePath = L"")
{
    return excludeSourcePath.empty()
        ? CountItemsInRegion(regionId, std::vector<std::wstring>{})
        : CountItemsInRegion(regionId, std::vector<std::wstring>{ excludeSourcePath });
}

int InsertionOrderForTargetItem(const LaunchItem& targetItem, bool insertAfter, const std::vector<std::wstring>& movingSourcePaths)
{
    int order = 0;
    for (const auto& item : g_items)
    {
        if (CompareStringOrdinal(item.regionId.c_str(), -1, targetItem.regionId.c_str(), -1, TRUE) != CSTR_EQUAL)
        {
            continue;
        }
        if (ContainsPath(movingSourcePaths, item.sourcePath))
        {
            continue;
        }
        if (SamePath(item.sourcePath, targetItem.sourcePath))
        {
            return order + (insertAfter ? 1 : 0);
        }
        order++;
    }

    return order;
}

void RenumberItemsByRegion()
{
    for (const auto& region : OrderedRegions())
    {
        int order = 0;
        for (auto& item : g_items)
        {
            if (CompareStringOrdinal(item.regionId.c_str(), -1, region.id.c_str(), -1, TRUE) == CSTR_EQUAL)
            {
                item.order = order++;
            }
        }
    }
}

bool SaveLayout()
{
    RenumberItemsByRegion();
    Json document = {
        { "SchemaVersion", llp::persistence::CurrentSchemaVersion },
        { "FolderIdentity", llp::persistence::WideToUtf8(llp::persistence::NormalizeFolderIdentity(g_settings.launchpadFolder)) },
        { "FolderPath", llp::persistence::WideToUtf8(g_settings.launchpadFolder) },
        { "ViewMode", llp::persistence::WideToUtf8(g_layoutViewMode) },
        { "Regions", Json::array() },
        { "Items", Json::array() }
    };
    const auto regions = OrderedRegions();
    for (const auto& region : regions)
    {
        document["Regions"].push_back({
            { "Id", llp::persistence::WideToUtf8(region.id) },
            { "Name", llp::persistence::WideToUtf8(region.name) },
            { "Order", region.order }
        });
    }
    auto appendItem = [&](const LaunchItem& item) {
        document["Items"].push_back({
            { "SourcePath", llp::persistence::WideToUtf8(item.sourcePath) },
            { "DisplayName", llp::persistence::WideToUtf8(item.displayName) },
            { "RegionId", llp::persistence::WideToUtf8(item.regionId) },
            { "Order", item.order }
        });
    };
    for (const auto& item : g_items)
    {
        if (!item.isExternalFile) appendItem(item);
    }
    for (const auto& item : g_missingLayoutItems)
    {
        const bool alreadyVisible = std::any_of(g_items.begin(), g_items.end(), [&](const LaunchItem& visible) {
            return SamePath(visible.sourcePath, item.sourcePath);
        });
        if (!alreadyVisible) appendItem(item);
    }
    if (g_hwnd && g_shellBroker.IsRunning())
    {
        const auto requestId = g_shellBroker.RequestPersistJson(GetLayoutPath(), document.dump());
        if (requestId == 0) g_layoutPersistenceError = L"The layout write could not be queued on the background broker.";
        return requestId != 0;
    }
    std::wstring error;
    const bool saved = llp::persistence::WriteJsonAtomicWithBackup(GetLayoutPath(), document, error);
    if (!saved) g_layoutPersistenceError = error;
    return saved;
}

bool SaveSearchHistory()
{
    if (!g_searchHistoryWritable && !g_historyPersistence.PendingClearRequestId())
    {
        g_searchHistoryStatus = L"Search history is read-only because its file could not be loaded safely; the existing file was preserved.";
        return false;
    }
    return g_historyPersistence.Save(g_searchHistory, g_shellBroker, GetSearchHistoryPath(), g_searchHistoryStatus);
}

void CompleteHistoryClear(const llp::shell::Result& result)
{
    bool deferredWriteFailed = false;
    g_historyPersistence.CompleteClear(result, g_searchHistory, g_shellBroker,
        GetSearchHistoryPath(), g_searchHistoryStatus, &deferredWriteFailed);
    if (deferredWriteFailed && !g_shellBroker.IsRunning())
        AppendStartupLog(L"history-clear-shutdown", false, g_searchHistoryStatus);
}

uint64_t CurrentUnixMilliseconds()
{
    FILETIME fileTime = {};
    GetSystemTimeAsFileTime(&fileTime);
    ULARGE_INTEGER ticks = {};
    ticks.LowPart = fileTime.dwLowDateTime;
    ticks.HighPart = fileTime.dwHighDateTime;
    constexpr uint64_t WindowsToUnixEpochTicks = 116444736000000000ULL;
    return ticks.QuadPart <= WindowsToUnixEpochTicks ? 0 : (ticks.QuadPart - WindowsToUnixEpochTicks) / 10000ULL;
}

RECT OrganizationFeedbackRect(const RECT& client)
{
    return WinMetricsRect(CurrentSceneMetrics(client).feedback);
}

RECT OrganizationUndoRect(const RECT& client)
{
    return WinMetricsRect(CurrentSceneMetrics(client).undo);
}

void SetOrganizationFeedback(const std::wstring& text, bool warning, bool hasUndo, ULONGLONG durationMilliseconds = 8000)
{
    g_organizationFeedback.text = text;
    g_organizationFeedback.warning = warning;
    g_organizationFeedback.hasUndo = hasUndo;
    g_organizationFeedback.expiresAt = GetTickCount64() + durationMilliseconds;
    if (g_hwnd)
    {
        g_searchAccessibility.NotifyStatus(text, warning);
        SetTimer(g_hwnd, OrganizationFeedbackTimerId, 100, nullptr);
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }
}

std::wstring ItemCountText(size_t count)
{
    if (g_settings.language == L"Chinese") return std::to_wstring(count) + L" 个项目";
    return std::to_wstring(count) + (count == 1 ? L" item" : L" items");
}

void ClearOrganizationFeedback()
{
    g_organizationFeedback = {};
    if (g_hwnd)
    {
        KillTimer(g_hwnd, OrganizationFeedbackTimerId);
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }
}

llp::organization::LayoutItem OrganizationItem(const LaunchItem& item)
{
    return { item.stableId, item.sourcePath, item.displayName, item.regionId, item.order };
}

std::vector<llp::organization::LayoutItem> OrganizationItemsForPaths(const std::vector<std::wstring>& sourcePaths)
{
    std::vector<llp::organization::LayoutItem> result;
    for (const auto& item : g_items)
    {
        if (ContainsPath(sourcePaths, item.sourcePath)) result.push_back(OrganizationItem(item));
    }
    return result;
}

std::vector<std::wstring> OrganizationPaths(const std::vector<llp::organization::LayoutItem>& items)
{
    std::vector<std::wstring> result;
    result.reserve(items.size());
    for (const auto& item : items) result.push_back(item.sourcePath);
    return result;
}

void RestoreOrganizationItems(const std::vector<llp::organization::LayoutItem>& snapshots, bool selectRestored = true)
{
    for (const auto& snapshot : snapshots)
    {
        auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
            return SamePath(item.sourcePath, snapshot.sourcePath);
        });
        if (found == g_items.end())
        {
            LaunchItem restored = {};
            restored.sourcePath = snapshot.sourcePath;
            restored.displayName = snapshot.displayName;
            restored.regionId = snapshot.regionId;
            restored.order = snapshot.order;
            restored.stableId = snapshot.stableId.empty()
                ? llp::catalog::StableItemId(snapshot.sourcePath)
                : snapshot.stableId;
            g_items.push_back(std::move(restored));
        }
        else
        {
            found->displayName = snapshot.displayName;
            found->regionId = snapshot.regionId;
            found->order = snapshot.order;
        }
        if (selectRestored && !ContainsPath(g_selectedSourcePaths, snapshot.sourcePath)) g_selectedSourcePaths.push_back(snapshot.sourcePath);
    }

    std::vector<std::wstring> affectedRegions;
    for (const auto& snapshot : snapshots)
    {
        if (!ContainsRegionId(affectedRegions, snapshot.regionId)) affectedRegions.push_back(snapshot.regionId);
    }
    for (const auto& regionId : affectedRegions)
    {
        std::vector<LaunchItem*> ordered;
        for (auto& item : g_items)
        {
            if (CompareStringOrdinal(item.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) != CSTR_EQUAL) continue;
            const bool isRestored = std::any_of(snapshots.begin(), snapshots.end(), [&](const llp::organization::LayoutItem& snapshot) {
                return CompareStringOrdinal(snapshot.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL
                    && SamePath(snapshot.sourcePath, item.sourcePath);
            });
            if (!isRestored) ordered.push_back(&item);
        }
        std::stable_sort(ordered.begin(), ordered.end(), [](const LaunchItem* left, const LaunchItem* right) {
            return left->order < right->order;
        });
        std::vector<const llp::organization::LayoutItem*> restored;
        for (const auto& snapshot : snapshots)
        {
            if (CompareStringOrdinal(snapshot.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL) restored.push_back(&snapshot);
        }
        std::stable_sort(restored.begin(), restored.end(), [](const auto* left, const auto* right) {
            return left->order < right->order;
        });
        for (const auto* snapshot : restored)
        {
            auto item = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& candidate) {
                return SamePath(candidate.sourcePath, snapshot->sourcePath);
            });
            if (item == g_items.end()) continue;
            const int insertAt = std::clamp(snapshot->order, 0, static_cast<int>(ordered.size()));
            ordered.insert(ordered.begin() + insertAt, &*item);
        }
        for (int order = 0; order < static_cast<int>(ordered.size()); ++order) ordered[order]->order = order;
    }
    g_missingLayoutItems.erase(
        std::remove_if(g_missingLayoutItems.begin(), g_missingLayoutItems.end(), [&](const LaunchItem& item) {
            return std::any_of(snapshots.begin(), snapshots.end(), [&](const llp::organization::LayoutItem& snapshot) {
                return SamePath(item.sourcePath, snapshot.sourcePath);
            });
        }),
        g_missingLayoutItems.end());
    SortItems();
}

void RequestRecycleForPaths(const std::vector<std::wstring>& sourcePaths)
{
    const auto snapshots = OrganizationItemsForPaths(sourcePaths);
    if (snapshots.empty()) return;
    const auto requestId = g_shellBroker.RequestRecycle(g_settings.launchpadFolder, sourcePaths);
    if (requestId == 0)
    {
        SetOrganizationFeedback(Text(L"No icons were deleted because the Shell broker is unavailable.", L"Shell 后台不可用，未删除任何图标。"), true, false, 5000);
        return;
    }
    g_organizationState.TrackDelete(requestId, snapshots);
    SetOrganizationFeedback(Text(L"Moving items to the Recycle Bin...", L"正在将项目移到回收站…"), false, false, 60000);
}

void SetFavoriteForPaths(const std::vector<std::wstring>& sourcePaths, bool favorite)
{
    int changed = 0;
    for (auto& item : g_items)
    {
        if (!ContainsPath(sourcePaths, item.sourcePath)) continue;
        if (item.stableId.empty()) item.stableId = llp::catalog::StableItemId(item.sourcePath);
        if (g_searchHistory.Get(item.stableId).favorite == favorite) continue;
        g_searchHistory.SetFavorite(item.stableId, favorite);
        changed++;
    }
    if (changed == 0) return;
    RebuildSearchIndex();
    RebuildFiltered();
    RequestSearchRepaint(g_hwnd, true);
    const bool saved = SaveSearchHistory();
    const std::wstring message = favorite
        ? Text(L"Added ", L"已将 ") + ItemCountText(changed) + Text(L" to Favorites.", L"加入收藏。")
        : Text(L"Removed ", L"已将 ") + ItemCountText(changed) + Text(L" from Favorites.", L"取消收藏。");
    SetOrganizationFeedback(
        saved ? message : message + Text(L" The change could not be saved for restart.", L" 但无法保存到下次启动。"),
        !saved,
        false,
        5000);
}

void RequestOrganizationUndo()
{
    const uint64_t now = GetTickCount64();
    const auto kind = g_organizationState.CurrentUndoKind(now);
    if (kind == llp::organization::UndoKind::Recycle)
    {
        uint64_t token = 0;
        if (!g_organizationState.BeginRecycleUndo(now, token)) return;
        if (g_shellBroker.RequestRestore(token) == 0)
        {
            g_organizationState.Expire(UINT64_MAX);
            SetOrganizationFeedback(Text(L"Undo could not start because the Shell broker is unavailable.", L"Shell 后台不可用，无法开始撤销。"), true, false, 5000);
            return;
        }
        SetOrganizationFeedback(Text(L"Restoring items from the Recycle Bin...", L"正在从回收站恢复项目…"), false, false, 60000);
        return;
    }
    if (kind == llp::organization::UndoKind::Region)
    {
        std::vector<llp::organization::Region> regions;
        std::vector<llp::organization::LayoutItem> items;
        if (!g_organizationState.TakeRegionUndo(now, regions, items)) return;
        g_regions.clear();
        for (const auto& region : regions) g_regions.push_back({ region.id, region.name, region.order });
        RestoreOrganizationItems(items, false);
        SaveLayout();
        RebuildFiltered();
        SetOrganizationFeedback(Text(L"Region deletion undone.", L"已撤销区域删除。"), false, false, 4000);
        InvalidateRect(g_hwnd, nullptr, TRUE);
    }
}

void MoveItemsToTarget(const std::vector<std::wstring>& sourcePaths, const DropTarget& target)
{
    if (!target.valid || !RegionExists(target.regionId)) return;
    if (sourcePaths.empty()) return;

    std::vector<LaunchItem> movingItems;
    std::vector<LaunchItem> remaining;
    remaining.reserve(g_items.size());
    for (const auto& item : g_items)
    {
        if (ContainsPath(sourcePaths, item.sourcePath))
        {
            auto moving = item;
            moving.regionId = target.regionId;
            movingItems.push_back(moving);
        }
        else
        {
            remaining.push_back(item);
        }
    }

    if (movingItems.empty()) return;

    std::vector<LaunchItem> reordered;
    reordered.reserve(g_items.size());
    for (const auto& region : OrderedRegions())
    {
        std::vector<LaunchItem> regionItems;
        for (const auto& item : remaining)
        {
            if (CompareStringOrdinal(item.regionId.c_str(), -1, region.id.c_str(), -1, TRUE) == CSTR_EQUAL)
            {
                regionItems.push_back(item);
            }
        }

        if (CompareStringOrdinal(region.id.c_str(), -1, target.regionId.c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            const int insertAt = std::clamp(target.order, 0, static_cast<int>(regionItems.size()));
            regionItems.insert(regionItems.begin() + insertAt, movingItems.begin(), movingItems.end());
        }

        reordered.insert(reordered.end(), regionItems.begin(), regionItems.end());
    }

    g_items = std::move(reordered);
    RenumberItemsByRegion();
}

void MoveItemToTarget(const std::wstring& sourcePath, const DropTarget& target)
{
    MoveItemsToTarget(std::vector<std::wstring>{ sourcePath }, target);
}

void ForgetIconBounds(HICON icon)
{
    if (!icon) return;
    g_iconBoundsCache.erase(
        std::remove_if(g_iconBoundsCache.begin(), g_iconBoundsCache.end(), [&](const IconOpaqueBoundsCacheEntry& entry) {
            return entry.icon == icon;
        }),
        g_iconBoundsCache.end());
}

void ReleaseItemIcon(LaunchItem& item)
{
    if (!item.icon) return;
    g_materialIconRasters.clear();
    ForgetIconBounds(item.icon);
    DestroyIcon(item.icon);
    item.icon = nullptr;
    item.iconLastUsed = 0;
}

void ReleaseAllResidentIcons()
{
    g_materialIconRasters.clear();
    for (auto& item : g_items)
    {
        ReleaseItemIcon(item);
    }
    g_iconBoundsCache.clear();
}

void ResetScaleSensitiveResources()
{
    SafeRelease(g_searchTextFormat);
    SafeRelease(g_tileTextFormat);
    SafeRelease(g_headerTextFormat);
    SafeRelease(g_iconTextFormat);
    SafeRelease(g_spotlightBackdropD2dBitmap);
    ReleaseSpotlightLayerBuffer();
    ReleaseSpotlightBackdrop();
    ReleaseAllResidentIcons();
    if (g_uiFont)
    {
        DeleteObject(g_uiFont);
        g_uiFont = nullptr;
    }
    g_searchTextOffset = 0;
    g_spotlightLayerDirty = true;
}

void TrimResidentIcons(size_t targetCount = MaxResidentIconCount)
{
    size_t residentCount = 0;
    for (const auto& item : g_items)
    {
        if (item.icon) residentCount++;
    }
    if (residentCount <= targetCount) return;

    struct Candidate
    {
        size_t index = 0;
        uint64_t lastUsed = 0;
    };

    std::vector<Candidate> candidates;
    candidates.reserve(residentCount);
    for (size_t i = 0; i < g_items.size(); ++i)
    {
        if (g_items[i].icon)
        {
            candidates.push_back({ i, g_items[i].iconLastUsed });
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const Candidate& left, const Candidate& right) {
        return left.lastUsed < right.lastUsed;
    });

    size_t toRelease = residentCount - targetCount;
    for (const auto& candidate : candidates)
    {
        if (toRelease == 0) break;
        ReleaseItemIcon(g_items[candidate.index]);
        toRelease--;
    }
}

void DestroyDirectRenderer();

void TrimHiddenFootprint()
{
    ReleaseAllResidentIcons();
    ReleaseSpotlightLayerBuffer();
    ReleaseSpotlightBackdrop();
    DestroyDirectRenderer();
    CoFreeUnusedLibrariesEx(0, 0);
    // Win8.1+ documented process-wide LFH cache decommit. MinGW lacks the
    // HeapOptimizeResources enum/record; the SDK ABI is two DWORDs, version1.
    // Unlike walking DLL-owned heaps, the null-handle operation is managed
    // safely by Windows. Failure must not prevent hiding or later reopening.
    struct HeapOptimizeInformation { DWORD version; DWORD flags; } info = {1, 0};
    const double started = MotionNowMs();
    const bool optimized = HeapSetInformation(nullptr, static_cast<HEAP_INFORMATION_CLASS>(3), &info, sizeof(info)) != FALSE;
    ++g_hiddenHeapOptimizeCalls;
    if (optimized) ++g_hiddenHeapOptimizeSuccesses;
    else HeapCompact(GetProcessHeap(), 0);
    // API plus failure fallback only; this is not the duration of full teardown.
    g_hiddenHeapOptimizeLastMs = std::max(0.0, MotionNowMs()-started);
    g_hiddenHeapOptimizeMaxMs = std::max(g_hiddenHeapOptimizeMaxMs, g_hiddenHeapOptimizeLastMs);
}

void MoveRegionToTarget(const std::wstring& sourceRegionId, const RegionDropTarget& target)
{
    if (sourceRegionId.empty() || !target.valid || !RegionExists(sourceRegionId) || !RegionExists(target.regionId)) return;
    if (CompareStringOrdinal(sourceRegionId.c_str(), -1, target.regionId.c_str(), -1, TRUE) == CSTR_EQUAL) return;

    auto regions = OrderedRegions();
    Region moving = {};
    bool found = false;
    std::vector<Region> remaining;
    remaining.reserve(regions.size());
    for (const auto& region : regions)
    {
        if (CompareStringOrdinal(region.id.c_str(), -1, sourceRegionId.c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            moving = region;
            found = true;
        }
        else
        {
            remaining.push_back(region);
        }
    }

    if (!found) return;

    auto insert = std::find_if(remaining.begin(), remaining.end(), [&](const Region& region) {
        return CompareStringOrdinal(region.id.c_str(), -1, target.regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
    if (insert == remaining.end()) return;
    if (target.insertAfter) ++insert;
    remaining.insert(insert, moving);

    for (int i = 0; i < static_cast<int>(remaining.size()); ++i)
    {
        remaining[i].order = i;
    }
    g_regions = std::move(remaining);
}

void RemoveItemsFromLayout(const std::vector<std::wstring>& sourcePaths)
{
    if (sourcePaths.empty()) return;
    std::vector<LaunchItem> remaining;
    remaining.reserve(g_items.size());
    for (auto& item : g_items)
    {
        if (ContainsPath(sourcePaths, item.sourcePath))
        {
            ReleaseItemIcon(item);
            continue;
        }

        remaining.push_back(item);
    }

    g_items = std::move(remaining);
    for (const auto& sourcePath : sourcePaths)
    {
        auto selected = std::find_if(g_selectedSourcePaths.begin(), g_selectedSourcePaths.end(), [&](const std::wstring& path) {
            return SamePath(path, sourcePath);
        });
        if (selected != g_selectedSourcePaths.end())
        {
            g_selectedSourcePaths.erase(selected);
        }
    }
    RenumberItemsByRegion();
}

void DeleteRegionAndMoveItems(const std::wstring& regionId)
{
    if (regionId.empty() || IsUncategorizedRegion(regionId))
    {
        return;
    }

    for (auto& item : g_items)
    {
        if (CompareStringOrdinal(item.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            item.regionId = L"uncategorized";
        }
    }

    g_regions.erase(
        std::remove_if(g_regions.begin(), g_regions.end(), [&](const Region& region) {
            return CompareStringOrdinal(region.id.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
        }),
        g_regions.end());
    AddDefaultRegion();
    auto regions = OrderedRegions();
    for (int i = 0; i < static_cast<int>(regions.size()); ++i)
    {
        regions[i].order = i;
    }
    g_regions = std::move(regions);
    RenumberItemsByRegion();
}

std::wstring CreateRegionId()
{
    std::wstring id = L"region-" + std::to_wstring(GetTickCount64());
    int suffix = 2;
    while (RegionExists(id))
    {
        id = L"region-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(suffix++);
    }
    return id;
}

void CreateRegion()
{
    std::wstring name;
    if (!ShowTextInputDialog(Text(L"Create region", L"新建 region"), Text(L"Region name:", L"Region 名称:"), L"", name)) return;
    name = Trim(name);
    if (name.empty()) return;

    int maxOrder = -1;
    for (const auto& region : g_regions)
    {
        maxOrder = std::max(maxOrder, region.order);
    }

    g_regions.push_back({ CreateRegionId(), name, maxOrder + 1 });
    SaveLayout();
    RebuildFiltered();
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

void RenameItem(const std::wstring& sourcePath)
{
    auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
        return SamePath(item.sourcePath, sourcePath);
    });
    if (found == g_items.end()) return;

    std::wstring name;
    if (!ShowTextInputDialog(Text(L"Rename app", L"重命名 APP"), Text(L"Display name:", L"显示名称:"), found->displayName, name)) return;
    name = Trim(name);
    if (name.empty()) return;

    found->displayName = name;
    RebuildSearchIndex();
    SaveLayout();
    RebuildFiltered();
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

void RenameRegion(const std::wstring& regionId)
{
    auto found = std::find_if(g_regions.begin(), g_regions.end(), [&](const Region& region) {
        return CompareStringOrdinal(region.id.c_str(), -1, regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
    if (found == g_regions.end()) return;

    std::wstring name;
    if (!ShowTextInputDialog(Text(L"Rename region", L"重命名 region"), Text(L"Region name:", L"Region 名称:"), found->name, name)) return;
    name = Trim(name);
    if (name.empty()) return;

    found->name = name;
    SaveLayout();
    RebuildFiltered();
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

void RenameSelectedRegions(const std::vector<std::wstring>& regionIds)
{
    if (regionIds.empty()) return;
    std::wstring name;
    if (!ShowTextInputDialog(Text(L"Rename selected regions", L"批量重命名 region"), Text(L"Region name:", L"Region 名称:"), RegionName(regionIds.front()), name)) return;
    name = Trim(name);
    if (name.empty()) return;

    for (auto& region : g_regions)
    {
        if (ContainsRegionId(regionIds, region.id))
        {
            region.name = name;
        }
    }
    SaveLayout();
    RebuildFiltered();
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

void DeleteSelectedRegions(const std::vector<std::wstring>& regionIds)
{
    const bool hasDeletableRegion = std::any_of(regionIds.begin(), regionIds.end(), [](const std::wstring& regionId) {
        return RegionExists(regionId) && !IsUncategorizedRegion(regionId);
    });
    if (!hasDeletableRegion) return;

    std::vector<llp::organization::Region> regionSnapshots;
    regionSnapshots.reserve(g_regions.size());
    for (const auto& region : g_regions) regionSnapshots.push_back({ region.id, region.name, region.order });
    std::vector<llp::organization::LayoutItem> itemSnapshots;
    itemSnapshots.reserve(g_items.size());
    for (const auto& item : g_items) itemSnapshots.push_back(OrganizationItem(item));
    g_organizationState.RecordRegionChange(regionSnapshots, itemSnapshots, GetTickCount64());

    for (const auto& regionId : regionIds)
    {
        if (!IsUncategorizedRegion(regionId))
        {
            DeleteRegionAndMoveItems(regionId);
        }
    }
    g_selectedRegionIds.erase(
        std::remove_if(g_selectedRegionIds.begin(), g_selectedRegionIds.end(), [&](const std::wstring& regionId) {
            return !RegionExists(regionId) || IsUncategorizedRegion(regionId);
        }),
        g_selectedRegionIds.end());
    SortItems();
    SaveLayout();
    RebuildFiltered();
    SetOrganizationFeedback(Text(L"Region deleted; its items moved to Uncategorized.", L"区域已删除，其中项目已移到未分类。"), false, true);
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

void SelectAllItems()
{
    if (!g_launchpadState.AllowsSelection()) return;
    g_selectedSourcePaths.clear();
    for (int filteredIndex : g_filtered)
    {
        if (filteredIndex >= 0 && filteredIndex < static_cast<int>(g_items.size()))
        {
            g_selectedSourcePaths.push_back(g_items[filteredIndex].sourcePath);
        }
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void ClearAllSelection()
{
    g_selectedSourcePaths.clear();
    g_selectedRegionIds.clear();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

RECT NormalizeRect(POINT start, POINT current)
{
    RECT rect = {
        std::min(start.x, current.x),
        std::min(start.y, current.y),
        std::max(start.x, current.x),
        std::max(start.y, current.y)
    };
    return rect;
}

bool RectsIntersect(const RECT& left, const RECT& right)
{
    RECT intersection = {};
    return IntersectRect(&intersection, &left, &right) != FALSE
        && intersection.right > intersection.left
        && intersection.bottom > intersection.top;
}

POINT SelectionContentPointFromClient(POINT point)
{
    point.y += g_scrollOffset;
    return point;
}

RECT SelectionViewportRect()
{
    POINT start = g_selectionBoxStart;
    POINT current = g_selectionBoxCurrent;
    start.y -= g_scrollOffset;
    current.y -= g_scrollOffset;
    return NormalizeRect(start, current);
}

RECT WinRect(const llp::geometry::Rect& rect)
{
    return { rect.left, rect.top, rect.right, rect.bottom };
}

llp::geometry::Scene BuildCurrentSceneGeometry(const RECT& client)
{
    const auto metrics = CurrentSceneMetrics(client);
    llp::geometry::LayoutRequest request;
    request.clientWidth = static_cast<int>(client.right - client.left);
    request.tileSize = metrics.tileSizePx;
    request.gap = metrics.gapPx;
    request.left = metrics.contentLeftPx;
    request.initialContentTop = metrics.initialContentTopPx;
    request.regionHeaderHeight = metrics.regionHeaderHeightPx;
    request.scrollOffset = g_scrollOffset;
    request.groupByRegion = !IsSpotlightMode() && SearchCommittedText().empty();
    request.items.reserve(g_filtered.size());
    std::vector<std::wstring> shownRegionIds;
    for (int filteredIndex = 0; filteredIndex < static_cast<int>(g_filtered.size()); ++filteredIndex)
    {
        const int itemIndex = g_filtered[filteredIndex];
        if (itemIndex < 0 || itemIndex >= static_cast<int>(g_items.size())) continue;
        const auto& item = g_items[itemIndex];
        request.items.push_back({ filteredIndex, item.regionId });
        if (std::none_of(shownRegionIds.begin(), shownRegionIds.end(), [&](const std::wstring& id) {
            return CompareStringOrdinal(id.c_str(), -1, item.regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
        }))
        {
            shownRegionIds.push_back(item.regionId);
        }
    }
    if (request.groupByRegion && !IsSpotlightMode())
    {
        for (const auto& region : OrderedRegions())
        {
            if (IsUncategorizedRegion(region.id)) continue;
            const bool shown = std::any_of(shownRegionIds.begin(), shownRegionIds.end(), [&](const std::wstring& id) {
                return CompareStringOrdinal(id.c_str(), -1, region.id.c_str(), -1, TRUE) == CSTR_EQUAL;
            });
            if (!shown) request.emptyRegionIds.push_back(region.id);
        }
    }
    return llp::geometry::BuildScene(request);
}

std::vector<HitTile> BuildContentHitTiles()
{
    std::vector<HitTile> hits;
    if (!g_hwnd) return hits;

    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const auto scene = BuildCurrentSceneGeometry(client);
    hits.reserve(scene.items.size());
    for (const auto& item : scene.items) hits.push_back({ WinRect(item.contentBounds), item.filteredIndex });

    return hits;
}

std::shared_ptr<const llp::material::SceneSnapshot> BuildMaterialSceneSnapshot(const RECT& client)
{
    g_materialHostIdentityCopies = 0;
    auto snapshot = std::make_shared<llp::material::SceneSnapshot>();
    snapshot->generation = ++g_materialSceneGeneration;
    snapshot->metrics = CurrentSceneMetrics(client);
    snapshot->policy = g_adaptivePolicy;
    snapshot->search.displayText = g_searchInput.DisplayText();
    snapshot->search.caret = g_searchInput.DisplayCaret();
    snapshot->search.selectionStart = g_searchInput.SelectionStart();
    snapshot->search.selectionEnd = g_searchInput.SelectionEnd();
    snapshot->search.compositionStart = g_searchInput.CompositionStart();
    snapshot->search.compositionEnd = g_searchInput.CompositionEnd();
    snapshot->search.horizontalOffsetPx = g_searchTextOffset;
    snapshot->search.active = g_spotlightState.Focus() == llp::interaction::FocusArea::Search;
    snapshot->search.composing = g_searchInput.IsComposing();
    snapshot->auxiliary.bounds = snapshot->metrics.auxiliary;
    snapshot->auxiliary.text = L"...";
    snapshot->auxiliary.focused = g_spotlightState.Focus() == llp::interaction::FocusArea::Auxiliary;

    const auto content = BuildCurrentSceneGeometry(client);
    g_contentHeight = content.contentHeight;
    const RECT contentClip = WinRect(snapshot->metrics.contentClip);
    g_hits.clear();
    g_regionHits.clear();
    snapshot->items.reserve(content.items.size());
    for (const auto& slot : content.items)
    {
        if (slot.filteredIndex < 0 || slot.filteredIndex >= static_cast<int>(g_filtered.size())) continue;
        const int itemIndex = g_filtered[slot.filteredIndex];
        if (itemIndex < 0 || itemIndex >= static_cast<int>(g_items.size())) continue;
        const RECT bounds = WinRect(slot.viewportBounds);
        if (!RectsIntersect(bounds, contentClip)) continue;
        g_hits.push_back({ bounds, slot.filteredIndex });

        auto& source = g_items[itemIndex];
        QueueItemIcon(source);
        std::shared_ptr<const llp::material::IconRaster> icon;
        if (source.icon)
        {
            const auto pointer = static_cast<std::uint64_t>(
                reinterpret_cast<std::uintptr_t>(source.icon));
            const std::uint64_t key = (pointer * 1099511628211ull)
                ^ static_cast<std::uint32_t>(IconSizePx());
            auto found = g_materialIconRasters.find(key);
            if (found != g_materialIconRasters.end()) icon = found->second.lock();
            if (!icon)
            {
                try
                {
                    icon = llp::material::RasterizeIcon(source.icon, IconSizePx());
                }
                catch (...)
                {
                    icon.reset();
                }
                if (icon) g_materialIconRasters[key] = icon;
            }
        }

        llp::material::SceneItem item;
        if (SpotlightOwnershipProbeEnabled())
        {
            item.stableId = source.stableId;
            item.sourcePath = source.sourcePath;
            g_materialHostIdentityCopies += 2;
        }
        item.bounds = slot.viewportBounds;
        item.title = source.displayName;
        item.subtitle = source.subtitle;
        item.icon = std::move(icon);
        item.focused = g_spotlightState.Focus() == llp::interaction::FocusArea::Results
            && slot.filteredIndex == g_spotlightState.FocusedResultIndex();
        item.favorite = g_searchHistory.Get(source.stableId).favorite;
        snapshot->items.push_back(std::move(item));
    }
    return snapshot;
}

void SubmitMaterialSceneIfVisible()
{
    if (!g_hwnd || !IsSpotlightMode() || !IsWindowVisible(g_hwnd)) return;
    RECT client = {};
    if (!GetClientRect(g_hwnd, &client)) return;
    g_materialRenderer.Submit(BuildMaterialSceneSnapshot(client));
    if (g_spotlightFlowProbe.active) WriteSpotlightFlowReadyState();
}

void BeginSelectionBox(HWND hwnd, POINT point, bool additive)
{
    if (!g_launchpadState.AllowsMarquee()) return;
    if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.marqueeBegins++;
    g_selectionBoxActive = true;
    g_selectionBoxAdditive = additive;
    g_selectionBoxStart = SelectionContentPointFromClient(point);
    g_selectionBoxCurrent = g_selectionBoxStart;
    g_mouseDown = false;
    g_dragActive = false;
    g_dragMode = DragMode::None;
    g_dragFilteredIndex = -1;
    g_pendingRegionDragId.clear();
    if (!additive)
    {
        ClearAllSelection();
        g_selectedFilteredIndex = -1;
    }
    SetCapture(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void UpdateSelectionBox(POINT point)
{
    if (!g_selectionBoxActive) return;
    g_selectionBoxCurrent = SelectionContentPointFromClient(point);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void CompleteSelectionBox(HWND hwnd)
{
    if (!g_selectionBoxActive) return;

    const RECT selectionRect = NormalizeRect(g_selectionBoxStart, g_selectionBoxCurrent);
    int firstSelected = -1;
    for (const auto& hit : BuildContentHitTiles())
    {
        if (!RectsIntersect(selectionRect, hit.bounds)) continue;
        if (hit.itemIndex < 0 || hit.itemIndex >= static_cast<int>(g_filtered.size())) continue;
        const auto& item = g_items[g_filtered[hit.itemIndex]];
        if (!ContainsPath(g_selectedSourcePaths, item.sourcePath))
        {
            g_selectedSourcePaths.push_back(item.sourcePath);
        }
        if (firstSelected < 0)
        {
            firstSelected = hit.itemIndex;
        }
    }

    if (firstSelected >= 0)
    {
        g_selectedFilteredIndex = firstSelected;
    }

    g_selectionBoxActive = false;
    if (GetCapture() == hwnd)
    {
        ReleaseCapture();
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void CancelSelectionBox(HWND hwnd)
{
    if (!g_selectionBoxActive) return;
    g_selectionBoxActive = false;
    if (GetCapture() == hwnd)
    {
        ReleaseCapture();
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

LaunchItem LaunchItemFromCatalog(const llp::catalog::Item& source)
{
    LaunchItem item = { source.sourcePath, source.displayName, source.regionId, source.order, nullptr };
    item.stableId = source.stableId;
    item.aliases = source.aliases;
    item.subtitle = source.subtitle;
    return item;
}

void ApplyCatalogSnapshot(
    const llp::catalog::Snapshot& snapshot,
    const llp::search::History* history = nullptr,
    bool historyWritable = true)
{
    if (snapshot.generation < g_requestedCatalogGeneration) return;
    std::wstring focusedStableId;
    if (!IsSpotlightMode() && g_selectedFilteredIndex >= 0 && g_selectedFilteredIndex < static_cast<int>(g_filtered.size()))
    {
        const int focusedItemIndex = g_filtered[g_selectedFilteredIndex];
        if (focusedItemIndex >= 0 && focusedItemIndex < static_cast<int>(g_items.size())) focusedStableId = g_items[focusedItemIndex].stableId;
    }
    const int previousIconSize = g_settings.iconSize;
    std::vector<LaunchItem> previousItems = std::move(g_items);

    g_regions.clear();
    g_regions.reserve(snapshot.regions.size());
    for (const auto& region : snapshot.regions)
    {
        g_regions.push_back({ region.id, region.name, region.order });
    }
    g_items.clear();
    g_items.reserve(snapshot.items.size());
    for (const auto& source : snapshot.items) g_items.push_back(LaunchItemFromCatalog(source));
    g_missingLayoutItems.clear();
    g_missingLayoutItems.reserve(snapshot.missingItems.size());
    for (const auto& source : snapshot.missingItems) g_missingLayoutItems.push_back(LaunchItemFromCatalog(source));

    if (previousIconSize == g_settings.iconSize)
    {
        for (auto& item : g_items)
        {
            auto found = std::find_if(previousItems.begin(), previousItems.end(), [&](const LaunchItem& previous) {
                return previous.icon && previous.stableId == item.stableId;
            });
            if (found != previousItems.end())
            {
                item.icon = found->icon;
                item.iconLastUsed = found->iconLastUsed;
                found->icon = nullptr;
                found->iconLastUsed = 0;
            }
        }
    }
    for (auto& item : previousItems) ReleaseItemIcon(item);

    g_layoutViewMode = snapshot.viewMode;
    g_layoutRecoveredFromBackup = snapshot.recoveredFromBackup;
    g_layoutMigrated = snapshot.migratedLegacy;
    g_layoutQuarantinePath = snapshot.quarantinePath;
    g_layoutPersistenceError = snapshot.error;
    g_catalogGeneration = snapshot.generation;
    g_catalogFolderIdentity = snapshot.folderIdentity;
    g_catalogRefreshPending = false;
    if (history && !g_searchHistoryLoaded)
    {
        g_searchHistory = *history;
        g_searchHistoryWritable = historyWritable;
        g_searchHistoryLoaded = true;
        g_searchHistoryStatus = snapshot.error.empty()
            ? L"Local usage history loaded with catalog snapshot."
            : (historyWritable
                ? L"History loaded with catalog diagnostics; see Catalog status."
                : L"Search history is read-only; its existing file was preserved.");
    }
    g_searchHistory.SetTrackingEnabled(g_settings.trackLaunchHistory);
    if (g_settingsHwnd)
        EnableWindow(GetDlgItem(g_settingsHwnd, ControlId(SettingsControlId::ClearHistory)),
            g_searchHistoryLoaded && g_searchHistoryWritable && !g_historyPersistence.PendingClearRequestId());
    g_catalogStatus = snapshot.error.empty()
        ? L"Catalog snapshot published in " + std::to_wstring(snapshot.loadMilliseconds) + L" ms."
        : L"Catalog snapshot published with diagnostics: " + snapshot.error;

    RebuildSearchIndex();
    RebuildFiltered();
    if (!IsSpotlightMode() && !focusedStableId.empty())
    {
        for (int filteredIndex = 0; filteredIndex < static_cast<int>(g_filtered.size()); ++filteredIndex)
        {
            if (g_items[g_filtered[filteredIndex]].stableId == focusedStableId)
            {
                g_selectedFilteredIndex = filteredIndex;
                break;
            }
        }
    }
    g_selectedSourcePaths.erase(
        std::remove_if(g_selectedSourcePaths.begin(), g_selectedSourcePaths.end(), [](const std::wstring& sourcePath) {
            return std::none_of(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
                return SamePath(item.sourcePath, sourcePath);
            });
        }),
        g_selectedSourcePaths.end());
    g_selectedRegionIds.erase(
        std::remove_if(g_selectedRegionIds.begin(), g_selectedRegionIds.end(), [](const std::wstring& regionId) {
            return !RegionExists(regionId);
        }),
    g_selectedRegionIds.end());
    if (g_hwnd) RequestSearchRepaint(g_hwnd, true);
}

void RequestCatalogRefresh(DWORD testDelayMilliseconds)
{
    if (!g_shellBroker.IsRunning())
    {
        g_catalogStatus = L"Shell broker is not running; catalog refresh was not queued.";
        return;
    }
    g_catalogStarted = true;
    if (g_catalogStartTick == 0) g_catalogStartTick = GetTickCount64();
    const auto requestedIdentity = llp::persistence::NormalizeFolderIdentity(g_settings.launchpadFolder);
    if (!g_catalogFolderIdentity.empty()
        && CompareStringOrdinal(g_catalogFolderIdentity.c_str(), -1, requestedIdentity.c_str(), -1, TRUE) != CSTR_EQUAL)
    {
        ReleaseAllResidentIcons();
        g_items.clear();
        g_missingLayoutItems.clear();
        g_regions.clear();
        AddDefaultRegion();
        RebuildSearchIndex();
        RebuildFiltered();
        if (g_hwnd) RequestSearchRepaint(g_hwnd, true);
    }
    const uint64_t generation = ++g_requestedCatalogGeneration;
    const auto requestId = g_shellBroker.RequestCatalog(
        GetLightLaunchpadDataPath(),
        g_settings.launchpadFolder,
        generation,
        testDelayMilliseconds);
    g_catalogRefreshPending = requestId != 0;
    g_catalogStatus = requestId != 0 ? L"Catalog refresh queued on Shell STA." : L"Catalog refresh queue failed.";
}

void ReloadData()
{
    RequestCatalogRefresh();
}

void QueueItemIcon(LaunchItem& item)
{
    if (item.icon)
    {
        item.iconLastUsed = ++g_iconUseCounter;
        return;
    }
    if (item.iconRequestPending || !g_shellBroker.IsRunning()) return;
    if (item.stableId.empty()) item.stableId = llp::catalog::StableItemId(item.sourcePath);
    item.iconRequestPending = g_shellBroker.RequestIcon(item.stableId, item.sourcePath, IconSizePx()) != 0;
}

void RebuildSearchIndex()
{
    std::vector<llp::search::Item> items;
    items.reserve(g_items.size());
    for (const auto& item : g_items)
    {
        llp::search::Item indexed;
        indexed.stableId = item.stableId;
        indexed.displayName = item.displayName;
        indexed.aliases = item.aliases;
        indexed.subtitle = item.subtitle;
        indexed.sourcePath = item.sourcePath;
        items.push_back(std::move(indexed));
    }
    g_searchHistory.SetTrackingEnabled(g_settings.trackLaunchHistory);
    g_searchIndex.Rebuild(items, g_searchHistory);
}

llp::stats::InputStatsStore g_inputStats;
llp::hotwords::HotwordStore g_hotwords;
std::vector<llp::hotwords::MatchResult> g_activeHotwordMatches;
std::vector<llp::hotwords::WindowEntry> g_activeWindowMatches;
HBRUSH g_settingsBgBrush = nullptr;
HBRUSH g_settingsCardBrush = nullptr;
bool g_settingsThemeDark = false;
llp::everything::EverythingBridge g_everythingBridge;
std::mutex g_everythingMutex;
llp::everything::QueryResponse g_everythingPendingResponse;
bool g_hasEverythingPendingResponse = false;
std::uint64_t g_everythingQueryGeneration = 0;
std::vector<llp::everything::FileResult> g_everythingActiveResults;
std::wstring g_everythingActiveQuery;
std::wstring g_everythingDispatchedQuery;
bool g_everythingDetected = false;

void StripExternalEverythingItems()
{
    auto it = std::remove_if(g_items.begin(), g_items.end(), [](LaunchItem& item) {
        if (!item.isExternalFile) return false;
        if (item.icon)
        {
            DestroyIcon(item.icon);
            item.icon = nullptr;
        }
        return true;
    });
    g_items.erase(it, g_items.end());
}

void HandleEverythingResults()
{
    llp::everything::QueryResponse response;
    {
        std::lock_guard<std::mutex> lock(g_everythingMutex);
        if (!g_hasEverythingPendingResponse) return;
        response = std::move(g_everythingPendingResponse);
        g_hasEverythingPendingResponse = false;
    }
    g_everythingDetected = response.everythingAvailable;
    if (!IsSpotlightMode() || response.generation != g_everythingQueryGeneration || response.originalQuery != SearchCommittedText())
    {
        return;
    }
    g_everythingActiveQuery = response.originalQuery;
    g_everythingActiveResults = std::move(response.items);
    RebuildFiltered();
    if (g_hwnd && IsWindowVisible(g_hwnd))
    {
        for (const int index : g_filtered)
        {
            if (index >= 0 && index < static_cast<int>(g_items.size()) && g_items[index].isExternalFile)
            {
                QueueItemIcon(g_items[index]);
            }
        }
        RequestSearchRepaint(g_hwnd, true);
    }
}

void RebuildFiltered()
{
    std::wstring focusedStableId;
    if (!IsSpotlightMode() && g_selectedFilteredIndex >= 0 && g_selectedFilteredIndex < static_cast<int>(g_filtered.size()))
    {
        const int itemIndex = g_filtered[g_selectedFilteredIndex];
        if (itemIndex >= 0 && itemIndex < static_cast<int>(g_items.size())) focusedStableId = g_items[itemIndex].stableId;
    }
    StripExternalEverythingItems();
    g_filtered.clear();
    g_filtered.reserve(g_items.size() + 12);
    g_filterScores.assign(g_items.size(), 0);
    const std::wstring query = SearchCommittedText();
    g_activeHotwordMatches.clear();
    g_activeWindowMatches.clear();
    const bool windowSwitchMode = IsSpotlightMode() && query.size() >= 2 && (query[0] == L'w' || query[0] == L'W') && query[1] == L' ';
    if (windowSwitchMode)
    {
        g_activeWindowMatches = llp::hotwords::EnumerateSwitchableWindows(query.substr(2), g_hwnd);
        for (size_t wi = 0; wi < g_activeWindowMatches.size(); ++wi)
        {
            const auto& win = g_activeWindowMatches[wi];
            LaunchItem wItem;
            wItem.displayName = win.title;
            wItem.subtitle = (IsChineseLanguage(g_settings.language) ? L"[窗口切换]  " : L"[Switch Window]  ") + win.processName;
            wItem.stableId = L"window:" + std::to_wstring(wi);
            wItem.isExternalFile = true;
            const int newIndex = static_cast<int>(g_items.size());
            g_items.push_back(std::move(wItem));
            g_filterScores.push_back(50000 - static_cast<int>(wi));
            g_filtered.push_back(newIndex);
        }
    }
    const bool explicitHotwordPrefix = !windowSwitchMode && IsSpotlightMode() && !query.empty() && (query[0] == L'>' || query[0] == L':' || query[0] == L'：');
    if (IsSpotlightMode() && !query.empty())
    {
        g_activeHotwordMatches = g_hotwords.MatchQuery(query, g_settings.enableHotwordsNoPrefix);
    }
    const auto calcResult = (IsSpotlightMode() && g_settings.enableInlineCalculator && !explicitHotwordPrefix)
        ? llp::hotwords::EvaluateInlineCalculator(query)
        : llp::hotwords::CalcResult{};

    const auto everythingParsed = (IsSpotlightMode() && !explicitHotwordPrefix && !calcResult.valid)
        ? llp::everything::ParseSpotlightQuery(query)
        : llp::everything::ParsedQuery{};

    if (calcResult.valid)
    {
        LaunchItem calcItem;
        calcItem.displayName = L"= " + calcResult.displayValue;
        calcItem.subtitle = calcResult.expression + Text(L"  ·  Press Enter to copy result", L"  ·  按 Enter 复制结果到剪贴板");
        calcItem.stableId = L"calc:" + calcResult.copyValue;
        calcItem.isExternalFile = true;
        const int newIndex = static_cast<int>(g_items.size());
        g_items.push_back(std::move(calcItem));
        g_filterScores.push_back(99999);
        g_filtered.push_back(newIndex);
    }

    if (query.empty() && !IsSpotlightMode())
    {
        for (int itemIndex = 0; itemIndex < static_cast<int>(g_items.size()); ++itemIndex) g_filtered.push_back(itemIndex);
    }
    else if (!windowSwitchMode && !explicitHotwordPrefix && (!IsSpotlightMode() || everythingParsed.mode != llp::everything::QueryMode::FilesOnly))
    {
        llp::search::QueryOptions options;
        options.spotlight = IsSpotlightMode();
        options.showRecentAndFavorites = g_settings.showRecentAndFavorites;
        options.emptyLimit = 10;
        const std::wstring appQuery = IsSpotlightMode() ? everythingParsed.appQuery : query;
        const auto results = g_searchIndex.Query(appQuery, options);
        for (const auto& result : results)
        {
            auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
                return !item.isExternalFile && item.stableId == result.stableId;
            });
            if (found == g_items.end()) continue;
            const int itemIndex = static_cast<int>(found - g_items.begin());
            g_filterScores[itemIndex] = result.score;
            g_filtered.push_back(itemIndex);
        }
    }

    if (IsSpotlightMode())
    {
        if (!g_settings.enableEverythingSearch || everythingParsed.mode == llp::everything::QueryMode::None)
        {
            g_everythingBridge.CancelPending();
            g_everythingDispatchedQuery.clear();
            g_everythingActiveQuery.clear();
            g_everythingActiveResults.clear();
        }
        else
        {
            if (g_everythingDispatchedQuery != query)
            {
                g_everythingDispatchedQuery = query;
                const std::uint32_t maxResults = everythingParsed.mode == llp::everything::QueryMode::FilesOnly ? 12u : 8u;
                g_everythingBridge.RequestQuery(++g_everythingQueryGeneration, query, maxResults);
            }
            if (g_everythingActiveQuery == query && !g_everythingActiveResults.empty())
            {
                for (const auto& file : g_everythingActiveResults)
                {
                    const bool duplicate = std::any_of(g_items.begin(), g_items.end(), [&](const LaunchItem& existing) {
                        return SamePath(existing.sourcePath, file.fullPath);
                    });
                    if (duplicate) continue;
                    LaunchItem external;
                    external.sourcePath = file.fullPath;
                    external.displayName = file.name.empty() ? file.fullPath : file.name;
                    external.subtitle = file.directory;
                    external.stableId = L"everything:" + file.fullPath;
                    external.isExternalFile = true;
                    const int newIndex = static_cast<int>(g_items.size());
                    g_items.push_back(std::move(external));
                    g_filterScores.push_back(1);
                    g_filtered.push_back(newIndex);
                }
            }
        }

        if (!g_activeHotwordMatches.empty())
        {
            for (size_t hi = 0; hi < g_activeHotwordMatches.size(); ++hi)
            {
                const auto& m = g_activeHotwordMatches[hi];
                LaunchItem hw;
                hw.displayName = m.entry.title + (m.argument.empty() ? L"" : (L" · " + m.argument));
                hw.subtitle = (IsChineseLanguage(g_settings.language) ? L"[热词指令]  >" : L"[Hotword]  >") + m.entry.trigger;
                hw.stableId = L"hotword:" + std::to_wstring(hi);
                hw.isExternalFile = true;
                const int newIndex = static_cast<int>(g_items.size());
                g_items.push_back(std::move(hw));
                g_filterScores.push_back(m.score);
                g_filtered.push_back(newIndex);
            }
        }

        std::vector<std::wstring> stableIds;
        stableIds.reserve(g_filtered.size());
        for (const int itemIndex : g_filtered)
        {
            stableIds.push_back(itemIndex >= 0 && itemIndex < static_cast<int>(g_items.size())
                ? g_items[itemIndex].stableId
                : std::wstring{});
        }
        g_spotlightState.ResultsChanged(stableIds);
        g_selectedFilteredIndex = g_spotlightState.FocusedResultIndex();
        return;
    }

    g_everythingBridge.CancelPending();
    g_everythingDispatchedQuery.clear();
    g_everythingActiveQuery.clear();
    g_everythingActiveResults.clear();

    g_selectedFilteredIndex = -1;
    if (!focusedStableId.empty())
    {
        for (int filteredIndex = 0; filteredIndex < static_cast<int>(g_filtered.size()); ++filteredIndex)
        {
            if (g_items[g_filtered[filteredIndex]].stableId == focusedStableId)
            {
                g_selectedFilteredIndex = filteredIndex;
                break;
            }
        }
    }
    if (g_selectedFilteredIndex < 0 && !g_filtered.empty()) g_selectedFilteredIndex = 0;
}

HICON LoadEmbeddedAppIcon(int width = 0, int height = 0)
{
    HICON icon = reinterpret_cast<HICON>(
        LoadImageW(
            g_instance,
            AppIconResourceName,
            IMAGE_ICON,
            width,
            height,
            LR_DEFAULTSIZE | LR_SHARED));
    if (icon)
    {
        return icon;
    }

    return LoadIconW(nullptr, IDI_APPLICATION);
}

HICON LoadTrayIcon()
{
    return LoadEmbeddedAppIcon(GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
}

void PopulateTrayIconData(NOTIFYICONDATAW& nid)
{
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WmTray;
    nid.hIcon = LoadTrayIcon();
    CopyText(nid.szTip, ARRAYSIZE(nid.szTip), L"LightLaunchpad Native UI");
}

std::wstring CurrentExecutablePath()
{
    wchar_t exe[MAX_PATH] = L"";
    const DWORD length = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    if (length == 0 || length >= ARRAYSIZE(exe))
    {
        return {};
    }

    return exe;
}

bool ReadRegistryString(HKEY key, const wchar_t* name, std::wstring& value)
{
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS
        || (type != REG_SZ && type != REG_EXPAND_SZ)
        || bytes == 0)
    {
        return false;
    }

    std::wstring buffer(bytes / sizeof(wchar_t), L'\0');
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer.data()), &bytes) != ERROR_SUCCESS)
    {
        return false;
    }

    while (!buffer.empty() && buffer.back() == L'\0') buffer.pop_back();
    value = buffer;
    return true;
}

std::wstring StableInstallPath()
{
    wchar_t localAppData[MAX_PATH] = L"";
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData));
    if (length == 0 || length >= ARRAYSIZE(localAppData))
    {
        return {};
    }

    return JoinPath(localAppData, L"Programs\\LightLaunchpad\\LightLaunchpad.NativeUi.exe");
}

std::wstring StartupCommand()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    {
        return L"not configured";
    }

    std::wstring command;
    const bool found = ReadRegistryString(key, L"LightLaunchpad", command);
    RegCloseKey(key);
    return found ? command : L"not configured";
}

bool IsCurrentExecutableAtStableInstallPath()
{
    const auto executablePath = CurrentExecutablePath();
    const auto stablePath = StableInstallPath();
    return !executablePath.empty()
        && !stablePath.empty()
        && CompareStringOrdinal(executablePath.c_str(), -1, stablePath.c_str(), -1, TRUE) == CSTR_EQUAL;
}

std::wstring RendererDiagnostics()
{
    if (!g_hwnd || (!g_d2dFactory && !IsWindowVisible(g_hwnd))) return L"not initialized";
    return g_d2dFactory ? L"Direct2D" : L"GDI fallback";
}

std::wstring DpiDiagnostics()
{
    UINT dpi = 0;
    if (g_hwnd)
    {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        if (getDpiForWindow)
        {
            dpi = getDpiForWindow(g_hwnd);
        }
    }

    return dpi > 0
        ? L"PerMonitorV2 / " + std::to_wstring(dpi) + L" DPI"
        : L"PerMonitorV2 (manifest; window not initialized)";
}

std::wstring MonitorDiagnostics()
{
    if (!g_hwnd) return L"not initialized";
    const HMONITOR monitor = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW info = {};
    info.cbSize = sizeof(info);
    if (!monitor || !GetMonitorInfoW(monitor, &info))
    {
        return L"unavailable";
    }

    return info.szDevice;
}

std::wstring HotkeyDiagnostics()
{
    if (!g_hwnd) return L"not initialized";
    if (g_diagnosticsUiMode) return L"disabled in diagnostics UI";
    return g_hotkeyRegistered ? L"registered: " + g_settings.hotkey : L"registration failed: " + g_settings.hotkey;
}

std::wstring BuildId()
{
    return std::wstring(LLP_BUILD_CHANNEL_WIDE) + L":" + LLP_BUILD_COMMIT_WIDE;
}

std::string BuildDiagnosticsJson()
{
    const auto executablePath = CurrentExecutablePath();
    std::string json = "{\r\n";
    json += "  \"productName\": \"LightLaunchpad\",\r\n";
    json += "  \"version\": \"" + EscapeJson(LLP_BUILD_VERSION_WIDE) + "\",\r\n";
    json += "  \"commit\": \"" + EscapeJson(LLP_BUILD_COMMIT_WIDE) + "\",\r\n";
    json += "  \"channel\": \"" + EscapeJson(LLP_BUILD_CHANNEL_WIDE) + "\",\r\n";
    json += "  \"buildId\": \"" + EscapeJson(BuildId()) + "\",\r\n";
    json += "  \"singletonName\": \"" + EscapeJson(LLP_SINGLETON_NAME_WIDE) + "\",\r\n";
    json += "  \"windowClass\": \"" + EscapeJson(LLP_WINDOW_CLASS_NAME_WIDE) + "\",\r\n";
    json += "  \"executablePath\": \"" + EscapeJson(executablePath) + "\",\r\n";
    json += "  \"stableInstallPath\": \"" + EscapeJson(StableInstallPath()) + "\",\r\n";
    json += std::string("  \"isStableInstall\": ") + (IsCurrentExecutableAtStableInstallPath() ? "true" : "false") + ",\r\n";
    json += "  \"renderer\": \"" + EscapeJson(RendererDiagnostics()) + "\",\r\n";
    json += "  \"dpiAwareness\": \"" + EscapeJson(DpiDiagnostics()) + "\",\r\n";
    json += "  \"monitor\": \"" + EscapeJson(MonitorDiagnostics()) + "\",\r\n";
    json += "  \"startupPath\": \"" + EscapeJson(StartupCommand()) + "\",\r\n";
    json += "  \"hotkeyStatus\": \"" + EscapeJson(HotkeyDiagnostics()) + "\"\r\n";
    json += "}\r\n";
    return json;
}

const char* MaterialRenderPathName(llp::material::RenderPath path)
{
    switch (path)
    {
    case llp::material::RenderPath::HighFidelity: return "high-fidelity";
    case llp::material::RenderPath::Solid: return "solid";
    case llp::material::RenderPath::Fallback:
    default: return "fallback";
    }
}

const char* MaterialFailureName(llp::material::FailureReason failure)
{
    switch (failure)
    {
    case llp::material::FailureReason::None: return "None";
    case llp::material::FailureReason::UnsupportedOs: return "UnsupportedOs";
    case llp::material::FailureReason::DisplayAffinityUnavailable: return "DisplayAffinityUnavailable";
    case llp::material::FailureReason::AdapterUnavailable: return "AdapterUnavailable";
    case llp::material::FailureReason::DuplicationUnavailable: return "DuplicationUnavailable";
    case llp::material::FailureReason::FirstFrameTimeout: return "FirstFrameTimeout";
    case llp::material::FailureReason::CompositionUnavailable: return "CompositionUnavailable";
    case llp::material::FailureReason::DeviceRemoved: return "DeviceRemoved";
    case llp::material::FailureReason::AccessLost: return "AccessLost";
    case llp::material::FailureReason::ForcedForTest: return "ForcedForTest";
    default: return "Unknown";
    }
}

const char* MaterialStateName(llp::material::LifecycleState state)
{
    switch (state)
    {
    case llp::material::LifecycleState::Hidden: return "hidden";
    case llp::material::LifecycleState::Starting: return "starting";
    case llp::material::LifecycleState::Live: return "live";
    case llp::material::LifecycleState::Rebuilding: return "rebuilding";
    case llp::material::LifecycleState::Fallback: return "fallback";
    case llp::material::LifecycleState::FrozenEvidence: return "frozen-evidence";
    case llp::material::LifecycleState::Stopping: return "stopping";
    default: return "unknown";
    }
}

std::string MaterialEvidenceHash(std::uint64_t hash)
{
    if (hash == 0) return {};
    char text[17] = {};
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(hash));
    return text;
}

bool WriteMaterialProbeState(HWND hwnd)
{
    auto* state = reinterpret_cast<MaterialProbeHostState*>(
        GetPropW(hwnd, MaterialProbeProperty));
    return state && WriteMaterialProbeState(*state);
}

bool WriteMaterialProbeState(MaterialProbeHostState& state)
{
    if (!state.renderer || state.outputPath.empty()) return false;
    const auto diagnostics = state.renderer->SnapshotDiagnostics();
    const std::uint64_t generation = ++state.probeGeneration;
    RECT window = {};
    if (g_hwnd) GetWindowRect(g_hwnd, &window);
    MONITORINFOEXW monitorInfo = {};
    monitorInfo.cbSize = sizeof(monitorInfo);
    const HMONITOR monitor = g_hwnd
        ? MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST)
        : nullptr;
    if (monitor) GetMonitorInfoW(monitor, &monitorInfo);
    Json document = {
        { "probeGeneration", generation },
        { "path", MaterialRenderPathName(diagnostics.path) },
        { "failure", MaterialFailureName(diagnostics.failure) },
        { "state", MaterialStateName(diagnostics.state) },
        { "adapter", llp::persistence::WideToUtf8(diagnostics.adapter) },
        { "output", llp::persistence::WideToUtf8(diagnostics.output) },
        { "dpi", diagnostics.dpi },
        { "acquiredFrames", diagnostics.acquiredFrames },
        { "desktopSourceWidth", diagnostics.desktopSourceWidth },
        { "desktopHashScope", "copied-native-source-rectangle" },
        { "desktopSourceHeight", diagnostics.desktopSourceHeight },
        { "desktopCopy", { diagnostics.desktopCopy.left, diagnostics.desktopCopy.top,
            diagnostics.desktopCopy.right, diagnostics.desktopCopy.bottom } },
        { "presentedFrames", diagnostics.presentedFrames },
        { "droppedScenes", diagnostics.droppedScenes },
        { "deviceRebuilds", diagnostics.deviceRebuilds },
        { "lastFrameIdentity", diagnostics.lastFrameIdentity },
        { "firstFrameMs", diagnostics.firstFrameMs },
        { "frameP95Ms", diagnostics.frameP95Ms },
        { "workerCleanupComplete", diagnostics.workerCleanupComplete },
        { "workerCleanupActivation", diagnostics.workerCleanupActivation },
        { "evidenceFrozen", diagnostics.evidenceFrozen },
        { "evidenceBaselineCaptured", diagnostics.evidenceBaselineCaptured },
        { "evidenceBaselineDesktopHash", MaterialEvidenceHash(diagnostics.evidenceBaselineDesktopHash) },
        { "evidenceBaselineFrameIdentity", diagnostics.evidenceBaselineFrameIdentity },
        { "evidenceBaselineSceneGeneration", diagnostics.evidenceBaselineSceneGeneration },
        { "evidenceCandidateCaptured", diagnostics.evidenceCandidateCaptured },
        { "evidenceCandidateDesktopHash", MaterialEvidenceHash(diagnostics.evidenceCandidateDesktopHash) },
        { "evidenceCandidateFrameIdentity", diagnostics.evidenceCandidateFrameIdentity },
        { "evidenceFreezeCommitSucceeded", diagnostics.evidenceFreezeCommitSucceeded },
        { "evidenceFreezeDesktopHash", MaterialEvidenceHash(diagnostics.evidenceFreezeDesktopHash) },
        { "evidenceFreezeFrameIdentity", diagnostics.evidenceFreezeFrameIdentity },
        { "evidenceFreezeSceneGeneration", diagnostics.evidenceFreezeSceneGeneration },
        { "reducedMotion", diagnostics.reducedMotion },
        { "statusPublications", diagnostics.statusPublications },
        { "diagnosticsCaptureStepStringCopies", diagnostics.diagnosticsCaptureStepStringCopies },
        { "diagnosticsCaptureStepVectorCopies", diagnostics.diagnosticsCaptureStepVectorCopies },
        { "committedActivation", diagnostics.committedActivation },
        { "presentedSceneGeneration", diagnostics.presentedSceneGeneration },
        { "monitorDevice", llp::persistence::WideToUtf8(monitorInfo.szDevice) },
        { "monitorBounds", Json{
            { "left", monitorInfo.rcMonitor.left },
            { "top", monitorInfo.rcMonitor.top },
            { "right", monitorInfo.rcMonitor.right },
            { "bottom", monitorInfo.rcMonitor.bottom }
        } },
        { "windowRect", Json{
            { "left", window.left },
            { "top", window.top },
            { "right", window.right },
            { "bottom", window.bottom }
        } },
        { "hiddenAcquiredFrames", diagnostics.state == llp::material::LifecycleState::Hidden
            ? diagnostics.acquiredFrames : 0 },
        { "hiddenPresentedFrames", diagnostics.state == llp::material::LifecycleState::Hidden
            ? diagnostics.presentedFrames : 0 }
    };
    const std::string serialized = document.dump(2) + "\n";
    const bool outputWritten = WriteFileUtf8(state.outputPath, serialized);
    if (!state.readyWritten && !state.readyPath.empty())
    {
        state.readyWritten = WriteFileUtf8(state.readyPath, serialized);
    }
    return outputWritten && (state.readyPath.empty() || state.readyWritten);
}

std::string BuildPersistenceProbeJson(bool settingsSaved, bool layoutSaved)
{
    Json document;
    document["settings"] = {
        { "schemaVersion", llp::persistence::CurrentSchemaVersion },
        { "launchpadFolder", llp::persistence::WideToUtf8(g_settings.launchpadFolder) },
        { "hotkey", llp::persistence::WideToUtf8(g_settings.hotkey) },
        { "spotlightWidth", g_settings.spotlightWidth },
        { "migrated", g_settingsMigrated },
        { "recoveredFromBackup", g_settingsRecoveredFromBackup },
        { "error", llp::persistence::WideToUtf8(g_settingsPersistenceError) },
        { "saveSucceeded", settingsSaved }
    };
    document["layout"] = {
        { "schemaVersion", llp::persistence::CurrentSchemaVersion },
        { "path", llp::persistence::WideToUtf8(GetLayoutPath()) },
        { "folderIdentity", llp::persistence::WideToUtf8(llp::persistence::NormalizeFolderIdentity(g_settings.launchpadFolder)) },
        { "migratedLegacy", g_layoutMigrated },
        { "recoveredFromBackup", g_layoutRecoveredFromBackup },
        { "quarantinePath", llp::persistence::WideToUtf8(g_layoutQuarantinePath) },
        { "error", llp::persistence::WideToUtf8(g_layoutPersistenceError) },
        { "saveSucceeded", layoutSaved },
        { "regions", Json::array() },
        { "items", Json::array() },
        { "missingItems", Json::array() }
    };
    for (const auto& region : OrderedRegions())
    {
        document["layout"]["regions"].push_back({
            { "id", llp::persistence::WideToUtf8(region.id) },
            { "name", llp::persistence::WideToUtf8(region.name) },
            { "order", region.order }
        });
    }
    auto appendProbeItem = [](Json& target, const LaunchItem& item) {
        target.push_back({
            { "sourcePath", llp::persistence::WideToUtf8(item.sourcePath) },
            { "displayName", llp::persistence::WideToUtf8(item.displayName) },
            { "regionId", llp::persistence::WideToUtf8(item.regionId) },
            { "order", item.order }
        });
    };
    for (const auto& item : g_items) appendProbeItem(document["layout"]["items"], item);
    for (const auto& item : g_missingLayoutItems) appendProbeItem(document["layout"]["missingItems"], item);
    return document.dump(2) + "\n";
}

int RunPersistenceProbe(const std::wstring& outputPath, bool resave)
{
    LoadSettings();
    g_requestedCatalogGeneration = 1;
    ApplyCatalogSnapshot(llp::catalog::LoadSnapshot(GetLightLaunchpadDataPath(), g_settings.launchpadFolder, 1));
    const bool settingsSaved = !resave || SaveSettings(g_settings);
    const bool layoutSaved = !resave || SaveLayout();
    const bool probeSaved = WriteFileUtf8(outputPath, BuildPersistenceProbeJson(settingsSaved, layoutSaved));
    return settingsSaved && layoutSaved && probeSaved ? 0 : 2;
}

std::wstring BuildDiagnosticsSummary()
{
    std::wstring summary;
    summary += L"Version: " LLP_BUILD_VERSION_WIDE L"\r\n";
    summary += L"Commit: " LLP_BUILD_COMMIT_WIDE L"\r\n";
    summary += L"Channel: " LLP_BUILD_CHANNEL_WIDE L"\r\n";
    summary += L"Build ID: " + BuildId() + L"\r\n";
    summary += L"IPC class: " LLP_WINDOW_CLASS_NAME_WIDE L"\r\n";
    summary += L"Executable: " + CurrentExecutablePath() + L"\r\n";
    summary += L"Stable install: " + StableInstallPath() + L"\r\n";
    summary += std::wstring(L"Running stable: ") + (IsCurrentExecutableAtStableInstallPath() ? L"yes" : L"no") + L"\r\n";
    summary += L"Renderer: " + RendererDiagnostics() + L"\r\n";
    summary += L"DPI: " + DpiDiagnostics() + L"\r\n";
    summary += L"Monitor: " + MonitorDiagnostics() + L"\r\n";
    summary += L"Startup: " + StartupCommand() + L"\r\n";
    summary += L"Hotkey: " + HotkeyDiagnostics() + L"\r\n";
    summary += L"Settings status: " + g_settingsStatus + L"\r\n";
    summary += L"Catalog: " + g_catalogStatus + L"\r\n";
    summary += L"Catalog generation: " + std::to_wstring(g_catalogGeneration) + L"\r\n";
    summary += L"Recent/favorites visible: " + std::wstring(g_settings.showRecentAndFavorites ? L"yes" : L"no") + L"\r\n";
    summary += L"Launch history tracking: " + std::wstring(g_settings.trackLaunchHistory ? L"enabled" : L"disabled") + L"\r\n";
    summary += L"Search history: " + g_searchHistoryStatus + L"\r\n";
    summary += L"Shell broker thread: " + (g_catalogBrokerThreadId == 0 ? L"not published" : std::to_wstring(g_catalogBrokerThreadId));
    return summary;
}

std::wstring CommandLineValue(const wchar_t* name)
{
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (!arguments)
    {
        return {};
    }

    std::wstring outputPath;
    for (int index = 1; index + 1 < argumentCount; ++index)
    {
        if (lstrcmpiW(arguments[index], name) == 0)
        {
            outputPath = arguments[index + 1];
            break;
        }
    }
    LocalFree(arguments);
    return outputPath;
}

std::wstring DiagnosticsFileFromCommandLine()
{
    return CommandLineValue(L"--diagnostics-file");
}

bool CommandLineHasArgument(const wchar_t* expected)
{
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (!arguments)
    {
        return false;
    }

    bool found = false;
    for (int index = 1; index < argumentCount; ++index)
    {
        if (lstrcmpiW(arguments[index], expected) == 0)
        {
            found = true;
            break;
        }
    }
    LocalFree(arguments);
    return found;
}

bool HasDevelopmentOnlyCommandLineArgument()
{
    constexpr const wchar_t* arguments[] = {
        L"--adaptive-test-dpi",
        L"--adaptive-test-text-scale",
        L"--adaptive-test-high-contrast",
        L"--adaptive-test-transparency",
        L"--adaptive-test-animations",
        L"--catalog-broker-probe-file",
        L"--catalog-broker-delay-ms",
        L"--shell-import-probe-file",
        L"--shell-import-root",
        L"--shell-import-destination",
        L"--shell-import-repeat",
        L"--text-input-probe-file",
        L"--text-input-ready-file",
        L"--spotlight-flow-probe-file",
        L"--spotlight-flow-ready-file",
        L"--launchpad-flow-probe-file",
        L"--launchpad-flow-ready-file",
        L"--organization-probe-file",
        L"--organization-probe-root",
        L"--region-undo-probe-file",
        L"--region-undo-probe-region",
        L"--persistence-probe-file",
        L"--persistence-resave",
        L"--startup-probe-file",
        L"--startup-registry-subkey",
        L"--exit-after-startup-probe",
        L"--simulate-taskbar-created",
        L"--material-probe-file",
        L"--material-probe-ready-file",
        L"--material-evidence",
        L"--material-force-failure",
        L"--test-monitor-device",
        L"--spotlight-ownership-probe",
        L"--spotlight-force-transparent-transition-failure",
        L"--spotlight-force-hide-scene-race",
        L"--spotlight-force-latest-hide-race",
        L"--spotlight-force-compose-hide-lifetime",
        L"--spotlight-force-self-capture-evidence"
    };
    for (const auto* argument : arguments)
    {
        if (CommandLineHasArgument(argument)) return true;
    }
    return false;
}

int CommandLineIntValue(const wchar_t* name, int fallback, int minimum, int maximum)
{
    const auto value = CommandLineValue(name);
    if (value.empty()) return fallback;
    wchar_t* end = nullptr;
    const long parsed = std::wcstol(value.c_str(), &end, 10);
    if (!end || *end != L'\0') return fallback;
    return std::clamp(static_cast<int>(parsed), minimum, maximum);
}

void ApplyAdaptiveTestOverrides()
{
    if (CompareStringOrdinal(LLP_BUILD_CHANNEL_WIDE, -1, L"development", -1, TRUE) != CSTR_EQUAL) return;
    const int dpi = CommandLineIntValue(L"--adaptive-test-dpi", 0, 0, 768);
    const int textScale = CommandLineIntValue(L"--adaptive-test-text-scale", 0, 0, 225);
    const int highContrast = CommandLineIntValue(L"--adaptive-test-high-contrast", -1, -1, 1);
    const int transparency = CommandLineIntValue(L"--adaptive-test-transparency", -1, -1, 1);
    const int animations = CommandLineIntValue(L"--adaptive-test-animations", -1, -1, 1);
    g_adaptiveTestOverridesActive = dpi > 0 || textScale > 0 || highContrast >= 0 || transparency >= 0 || animations >= 0;
    if (dpi > 0)
    {
        g_testDpiOverride = static_cast<UINT>(dpi);
        g_windowDpi = g_testDpiOverride;
    }
    if (textScale > 0) g_adaptiveEnvironment.textScalePercent = textScale;
    if (highContrast >= 0) g_adaptiveEnvironment.highContrast = highContrast != 0;
    if (transparency >= 0) g_adaptiveEnvironment.transparencyEnabled = transparency != 0;
    if (animations >= 0) g_adaptiveEnvironment.animationsEnabled = animations != 0;
    if (g_adaptiveEnvironment.highContrast && highContrast >= 0)
    {
        g_adaptiveEnvironment.systemWindow = { 0, 0, 0 };
        g_adaptiveEnvironment.systemWindowText = { 255, 255, 255 };
        g_adaptiveEnvironment.systemHighlight = { 255, 255, 0 };
        g_adaptiveEnvironment.systemHighlightText = { 0, 0, 0 };
    }
    g_adaptivePolicy = llp::adaptive::ResolvePolicy(g_adaptiveEnvironment);
    g_adaptivePolicy.reducedMotion = g_adaptivePolicy.reducedMotion || g_settings.reduceMotion;
}

std::string ReadSmallFileUtf8(const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024)
    {
        CloseHandle(file);
        return {};
    }
    std::string result(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    const bool succeeded = result.empty()
        || (ReadFile(file, result.data(), static_cast<DWORD>(result.size()), &read, nullptr) && read == result.size());
    CloseHandle(file);
    return succeeded ? result : std::string{};
}

std::string BuildOrganizationProbeJson()
{
    Json document = {
        { "brokerApartment", llp::persistence::WideToUtf8(g_organizationProbe.apartment) },
        { "uiThreadId", GetCurrentThreadId() },
        { "brokerThreadId", g_organizationProbe.brokerThreadId },
        { "batchRemoved", g_organizationProbe.batchRemoved },
        { "batchFailed", g_organizationProbe.batchFailed },
        { "batchUndoToken", g_organizationProbe.batchUndoToken },
        { "batchAbsentAfterRecycle", g_organizationProbe.batchAbsentAfterRecycle },
        { "batchRestored", g_organizationProbe.batchRestored },
        { "batchRestoreFailed", g_organizationProbe.batchRestoreFailed },
        { "batchContentsRestored", g_organizationProbe.batchContentsRestored },
        { "collisionUndoToken", g_organizationProbe.collisionUndoToken },
        { "collisionRestoreFailed", g_organizationProbe.collisionRestoreFailed },
        { "collisionPreserved", g_organizationProbe.collisionPreserved },
        { "retryRestored", g_organizationProbe.retryRestored },
        { "retryContentRestored", g_organizationProbe.retryContentRestored },
        { "completed", g_organizationProbe.stage == 5 }
    };
    return document.dump(2) + "\n";
}

std::string BuildRegionUndoProbeJson()
{
    Json document = {
        { "regionDeleted", g_regionUndoProbe.regionDeleted },
        { "itemsMovedToUncategorized", g_regionUndoProbe.itemsMovedToUncategorized },
        { "sourceFilesPreserved", g_regionUndoProbe.sourceFilesPreserved },
        { "undoAvailable", g_regionUndoProbe.undoAvailable },
        { "regionRestored", g_regionUndoProbe.regionRestored },
        { "placementsRestored", g_regionUndoProbe.placementsRestored },
        { "exactOrderRestored", g_regionUndoProbe.exactOrderRestored }
    };
    return document.dump(2) + "\n";
}

void RunRegionUndoProbe()
{
    std::vector<llp::organization::LayoutItem> before;
    std::vector<std::wstring> beforeOrder;
    for (const auto& item : g_items)
    {
        before.push_back(OrganizationItem(item));
        beforeOrder.push_back(item.sourcePath);
    }
    DeleteSelectedRegions({ g_regionUndoProbe.regionId });
    g_regionUndoProbe.regionDeleted = !RegionExists(g_regionUndoProbe.regionId);
    g_regionUndoProbe.itemsMovedToUncategorized = std::all_of(before.begin(), before.end(), [&](const llp::organization::LayoutItem& snapshot) {
        if (CompareStringOrdinal(snapshot.regionId.c_str(), -1, g_regionUndoProbe.regionId.c_str(), -1, TRUE) != CSTR_EQUAL) return true;
        const auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
            return SamePath(item.sourcePath, snapshot.sourcePath);
        });
        return found != g_items.end() && IsUncategorizedRegion(found->regionId);
    });
    g_regionUndoProbe.sourceFilesPreserved = std::all_of(before.begin(), before.end(), [](const llp::organization::LayoutItem& snapshot) {
        return ProbeFileExists(snapshot.sourcePath);
    });
    g_regionUndoProbe.undoAvailable = g_organizationState.CanUndo(GetTickCount64());
    RequestOrganizationUndo();
    g_regionUndoProbe.regionRestored = RegionExists(g_regionUndoProbe.regionId);
    g_regionUndoProbe.placementsRestored = std::all_of(before.begin(), before.end(), [&](const llp::organization::LayoutItem& snapshot) {
        const auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
            return SamePath(item.sourcePath, snapshot.sourcePath);
        });
        return found != g_items.end()
            && CompareStringOrdinal(found->regionId.c_str(), -1, snapshot.regionId.c_str(), -1, TRUE) == CSTR_EQUAL
            && found->order == snapshot.order;
    });
    g_regionUndoProbe.exactOrderRestored = g_items.size() == beforeOrder.size();
    for (size_t index = 0; g_regionUndoProbe.exactOrderRestored && index < beforeOrder.size(); ++index)
    {
        g_regionUndoProbe.exactOrderRestored = SamePath(g_items[index].sourcePath, beforeOrder[index]);
    }
    WriteFileUtf8(g_regionUndoProbe.outputPath, BuildRegionUndoProbeJson());
    g_regionUndoProbe.active = false;
    DestroyWindow(g_hwnd);
}

std::string BuildCatalogBrokerProbeJson()
{
    Json document = {
        { "brokerApartment", llp::persistence::WideToUtf8(g_catalogBrokerProbe.apartment) },
        { "uiThreadId", GetCurrentThreadId() },
        { "brokerThreadId", g_catalogBrokerProbe.brokerThreadId },
        { "cachedItemCountBeforeRefresh", g_catalogBrokerProbe.cachedItemCountBeforeRefresh },
        { "cachedItemCountDuringRefresh", g_catalogBrokerProbe.cachedItemCountDuringRefresh },
        { "cachedStableIdBeforeRefresh", llp::persistence::WideToUtf8(g_catalogBrokerProbe.cachedStableIdBeforeRefresh) },
        { "cachedStableIdAfterRefresh", g_items.empty() ? "" : llp::persistence::WideToUtf8(g_items.front().stableId) },
        { "inputEcho", llp::persistence::WideToUtf8(SearchCommittedText()) },
        { "inputResponseMs", g_catalogBrokerProbe.inputResponseMilliseconds },
        { "refreshMs", g_catalogBrokerProbe.refreshMilliseconds },
        { "catalogGeneration", g_catalogGeneration },
        { "shutdownPersistenceQueued", g_catalogBrokerProbe.shutdownPersistenceQueued },
        { "shutdownHistoryPersistenceQueued", g_catalogBrokerProbe.shutdownHistoryPersistenceQueued }
    };
    return document.dump(2) + "\n";
}

std::string BuildTextInputProbeJson()
{
    Json document = {
        { "text", llp::persistence::WideToUtf8(g_searchInput.Text()) },
        { "displayText", llp::persistence::WideToUtf8(g_searchInput.DisplayText()) },
        { "caret", g_searchInput.Caret() },
        { "anchor", g_searchInput.Anchor() },
        { "selectionStart", g_searchInput.SelectionStart() },
        { "selectionEnd", g_searchInput.SelectionEnd() },
        { "composing", g_searchInput.IsComposing() },
        { "candidatePositionApplied", g_imeCandidatePositionApplied },
        { "candidateX", g_lastImeCandidatePoint.x },
        { "candidateY", g_lastImeCandidatePoint.y },
        { "accessibilityReady", g_searchAccessibilityReady },
        { "windowVisible", g_textInputProbeWindowWasVisible }
    };
    return document.dump(2) + "\n";
}

std::string BuildTextInputReadyJson()
{
    RECT client = {};
    if (g_hwnd) GetClientRect(g_hwnd, &client);
    const auto metrics = CurrentSceneMetrics(client);
    const auto jsonRect = [](const llp::geometry::Rect& rect) {
        return Json{
            { "left", rect.left },
            { "top", rect.top },
            { "right", rect.right },
            { "bottom", rect.bottom }
        };
    };
    const Json document = {
        { "effectiveDpi", g_windowDpi },
        { "textScalePercent", g_adaptivePolicy.textScalePercent },
        { "scene", Json{
            { "search", jsonRect(metrics.search) },
            { "searchText", jsonRect(metrics.searchText) }
        } }
    };
    return document.dump(2) + "\n";
}

std::string BuildSpotlightFlowProbeJson()
{
    Json requestedPaths = Json::array();
    for (const auto& path : g_spotlightFlowProbe.requestedPaths) requestedPaths.push_back(llp::persistence::WideToUtf8(path));
    Json focusedResultPaths = Json::array();
    for (const auto& path : g_spotlightFlowProbe.focusedResultPaths) focusedResultPaths.push_back(llp::persistence::WideToUtf8(path));
    Json document = {
        { "configuredHotkey", llp::persistence::WideToUtf8(g_settings.hotkey) },
        { "hotkeyMessages", g_spotlightFlowProbe.hotkeyMessages },
        { "searchFocusedOnOpen", g_spotlightFlowProbe.searchFocusedOnOpen },
        { "selectedIndexOnOpen", g_spotlightFlowProbe.selectedIndexOnOpen },
        { "inputReadyMs", g_spotlightFlowProbe.inputReadyMilliseconds },
        { "searchEnterLaunches", g_spotlightFlowProbe.searchEnterLaunches },
        { "resultEnterLaunches", g_spotlightFlowProbe.resultEnterLaunches },
        { "successfulLaunches", g_spotlightFlowProbe.successfulLaunches },
        { "materialSceneGeneration", g_spotlightFlowProbe.materialSceneGeneration },
        { "materialPresentedFrames", g_spotlightFlowProbe.materialPresentedFrames },
        { "materialPath", g_spotlightFlowProbe.materialPath },
        { "materialFailure", g_spotlightFlowProbe.materialFailure },
        { "materialState", g_spotlightFlowProbe.materialState },
        { "requestedPaths", requestedPaths },
        { "focusedResultPaths", focusedResultPaths },
        { "finalFocus", g_spotlightState.Focus() == llp::interaction::FocusArea::Search
            ? "search"
            : (g_spotlightState.Focus() == llp::interaction::FocusArea::Results ? "results" : "auxiliary") },
        { "finalFocusedIndex", g_spotlightState.FocusedResultIndex() }
    };
    return document.dump(2) + "\n";
}

std::string BuildLaunchpadFlowProbeJson()
{
    Json requestedPaths = Json::array();
    for (const auto& path : g_launchpadFlowProbe.requestedPaths) requestedPaths.push_back(llp::persistence::WideToUtf8(path));
    Json document = {
        { "configuredHotkey", llp::persistence::WideToUtf8(g_settings.hotkey) },
        { "hotkeyMessages", g_launchpadFlowProbe.hotkeyMessages },
        { "modeTransitions", g_launchpadFlowProbe.modeTransitions },
        { "browsePresses", g_launchpadFlowProbe.browsePresses },
        { "browseClickLaunches", g_launchpadFlowProbe.browseClickLaunches },
        { "editSelectionClicks", g_launchpadFlowProbe.editSelectionClicks },
        { "maxSelectedItems", g_launchpadFlowProbe.maxSelectedItems },
        { "marqueeBegins", g_launchpadFlowProbe.marqueeBegins },
        { "itemDragBegins", g_launchpadFlowProbe.itemDragBegins },
        { "regionDragBegins", g_launchpadFlowProbe.regionDragBegins },
        { "blockedBrowseDrags", g_launchpadFlowProbe.blockedBrowseDrags },
        { "successfulLaunches", g_launchpadFlowProbe.successfulLaunches },
        { "requestedPaths", requestedPaths },
        { "finalMode", g_launchpadState.IsEditing() ? "edit" : "browse" },
        { "finalSelectedItems", g_selectedSourcePaths.size() }
    };
    return document.dump(2) + "\n";
}

bool WriteSpotlightFlowReadyState(bool readOnlySnapshot)
{
    if (!g_spotlightFlowProbe.active || g_spotlightFlowProbe.readyPath.empty()) return false;
    const auto material = g_materialRenderer.SnapshotDiagnostics();
    if (g_materialSceneGeneration > 0
        && (material.state == llp::material::LifecycleState::Live
            || material.state == llp::material::LifecycleState::Fallback
            || material.state == llp::material::LifecycleState::FrozenEvidence))
    {
        g_spotlightFlowProbe.materialSceneGeneration = g_materialSceneGeneration;
        g_spotlightFlowProbe.materialPresentedFrames = std::max(
            g_spotlightFlowProbe.materialPresentedFrames,
            material.presentedFrames);
        g_spotlightFlowProbe.materialPath = MaterialRenderPathName(material.path);
        g_spotlightFlowProbe.materialFailure = MaterialFailureName(material.failure);
        g_spotlightFlowProbe.materialState = MaterialStateName(material.state);
    }
    std::string focus = "search";
    if (g_spotlightState.Focus() == llp::interaction::FocusArea::Results) focus = "results";
    else if (g_spotlightState.Focus() == llp::interaction::FocusArea::Auxiliary) focus = "auxiliary";
    std::wstring focusedResultPath;
    if (g_selectedFilteredIndex >= 0 && g_selectedFilteredIndex < static_cast<int>(g_filtered.size()))
    {
        const int itemIndex = g_filtered[g_selectedFilteredIndex];
        if (itemIndex >= 0 && itemIndex < static_cast<int>(g_items.size())) focusedResultPath = g_items[itemIndex].sourcePath;
    }
    RECT client = {};
    RECT window = {};
    if (g_hwnd)
    {
        GetClientRect(g_hwnd, &client);
        GetWindowRect(g_hwnd, &window);
    }
    const auto metrics = CurrentSceneMetrics(client);
    const auto jsonRect = [](const llp::geometry::Rect& rect) {
        return Json{
            { "left", rect.left },
            { "top", rect.top },
            { "right", rect.right },
            { "bottom", rect.bottom }
        };
    };
    const auto jsonColor = [](const llp::adaptive::Color& color) {
        return Json{
            { "red", color.red }, { "green", color.green }, { "blue", color.blue }
        };
    };
    const auto jsonInk = [&jsonColor](const llp::material::InkStyle& ink) {
        return Json{
            { "foreground", jsonColor(ink.foreground) },
            { "haloEnabled", ink.haloEnabled }
        };
    };
    const char* monitorSource = g_lastMonitorSource == llp::adaptive::MonitorSource::Foreground
        ? "foreground"
        : (g_lastMonitorSource == llp::adaptive::MonitorSource::Cursor ? "cursor" : "primary");
    const HWND foregroundWindow = GetForegroundWindow();
    DWORD foregroundProcessId = 0;
    if (foregroundWindow) GetWindowThreadProcessId(foregroundWindow, &foregroundProcessId);
    MONITORINFOEXW monitorInfo = {};
    monitorInfo.cbSize = sizeof(monitorInfo);
    HMONITOR windowMonitor = nullptr;
    if (g_testMonitorDevice.empty())
        windowMonitor = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST);
    else if (readOnlySnapshot)
    {
        if (!ResolveRequestedTestMonitor(windowMonitor, &monitorInfo)) return false;
    }
    else windowMonitor = SpotlightTargetMonitor();
    if (windowMonitor) GetMonitorInfoW(windowMonitor, &monitorInfo);
    Json firstHit = nullptr;
    if (!g_hits.empty())
    {
        firstHit = Json{
            { "left", g_hits.front().bounds.left },
            { "top", g_hits.front().bounds.top },
            { "right", g_hits.front().bounds.right },
            { "bottom", g_hits.front().bounds.bottom },
            { "filteredIndex", g_hits.front().itemIndex }
        };
    }
    const RECT ownershipProbe = SpotlightOwnershipProbeRect(
        client.right - client.left,
        client.bottom - client.top);
    Json presentedItemStableIds = Json::array();
    for (const auto& stableId : material.presentedItemStableIds)
    {
        presentedItemStableIds.push_back(llp::persistence::WideToUtf8(stableId));
    }
    Json presentedItemSourcePaths = Json::array();
    for (const auto& sourcePath : material.presentedItemSourcePaths)
    {
        presentedItemSourcePaths.push_back(llp::persistence::WideToUtf8(sourcePath));
    }
    Json fallbackItemStableIds = Json::array();
    for (const auto& stableId : g_spotlightFallbackPaintEvidence.itemStableIds)
    {
        fallbackItemStableIds.push_back(llp::persistence::WideToUtf8(stableId));
    }
    Json fallbackItemTitles = Json::array();
    for (const auto& title : g_spotlightFallbackPaintEvidence.itemTitles)
    {
        fallbackItemTitles.push_back(llp::persistence::WideToUtf8(title));
    }
    Json fallbackItemBounds = Json::array();
    for (const auto& bounds : g_spotlightFallbackPaintEvidence.itemBounds)
    {
        fallbackItemBounds.push_back(jsonRect({ bounds.left, bounds.top, bounds.right, bounds.bottom }));
    }
    Json fallbackItemIconTops = g_spotlightFallbackPaintEvidence.itemIconTops;
    Json fallbackItemTitleTops = g_spotlightFallbackPaintEvidence.itemTitleTops;
    Json committedCaptionInk = Json::array();
    for (const auto& caption : material.contentPresentation.captions)
    {
        committedCaptionInk.push_back(Json{
            { "bounds", jsonRect(caption.bounds) },
            { "ink", jsonInk(caption.ink) }
        });
    }
    const Json ready = {
        { "readySnapshotProtocolVersion", 1 },
        { "itemCount", g_items.size() },
        { "filteredCount", g_filtered.size() },
        { "displayMode", llp::persistence::WideToUtf8(g_settings.displayMode) },
        { "catalogGeneration", g_catalogGeneration },
        { "focus", focus },
        { "searchValue", llp::persistence::WideToUtf8(SearchCommittedText()) },
        { "searchComposing", g_searchInput.IsComposing() },
        { "windowVisible", g_hwnd && IsWindowVisible(g_hwnd) },
        { "directRendererResident", g_d2dFactory || g_dwriteFactory || g_d2dDcRenderTarget },
        { "spotlightLayerResident", g_spotlightLayerBuffer.baseBits || g_spotlightLayerBuffer.fullBits },
        { "spotlightBackdropResident", g_spotlightBackdrop.bits != nullptr },
        { "hiddenHeapOptimizeCalls", g_hiddenHeapOptimizeCalls },
        { "hiddenHeapOptimizeSuccesses", g_hiddenHeapOptimizeSuccesses },
        { "hiddenHeapOptimizeLastMs", g_hiddenHeapOptimizeLastMs },
        { "hiddenHeapOptimizeMaxMs", g_hiddenHeapOptimizeMaxMs },
        { "residentIconCount", std::count_if(g_items.begin(), g_items.end(), [](const LaunchItem& item) { return item.icon != nullptr; }) },
        { "pendingIconCount", std::count_if(g_items.begin(), g_items.end(), [](const LaunchItem& item) { return item.iconRequestPending; }) },
        { "hiddenIconResults", g_spotlightFlowProbe.hiddenIconResults },
        { "motionActive", g_motionFrame.active },
        { "motionTargetVisible", g_motionFrame.targetVisible },
        { "motionOpacity", g_motionFrame.opacity },
        { "motionOffsetYDip", g_motionFrame.offsetYDip },
        { "motionOpticalPress", g_motionFrame.opticalPress },
        { "hotkeyInputReadyMs", g_spotlightFlowProbe.inputReadyMilliseconds },
        { "openTimingCount", g_spotlightFlowProbe.openTimingCount },
        { "lastOpenTiming", Json{
            { "catalogLayoutMs", g_spotlightFlowProbe.lastOpenTiming.catalogLayoutMs },
            { "backdropMs", g_spotlightFlowProbe.lastOpenTiming.backdropMs },
            { "sceneSnapshotMs", g_spotlightFlowProbe.lastOpenTiming.sceneSnapshotMs },
            { "directPaintMs", g_spotlightFlowProbe.lastOpenTiming.directPaintMs },
            { "rendererDispatchMs", g_spotlightFlowProbe.lastOpenTiming.rendererDispatchMs },
            { "focusMs", g_spotlightFlowProbe.lastOpenTiming.focusMs },
            { "totalMs", g_spotlightFlowProbe.lastOpenTiming.totalMs }
        } },
        { "foregroundWindow", static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(foregroundWindow)) },
        { "foregroundProcessId", foregroundProcessId },
        { "focusedResultPath", llp::persistence::WideToUtf8(focusedResultPath) },
        { "effectiveDpi", g_windowDpi },
        { "textScalePercent", g_adaptivePolicy.textScalePercent },
        { "monitorSource", g_testMonitorDevice.empty() ? monitorSource : "test-device" },
        { "monitorDevice", llp::persistence::WideToUtf8(monitorInfo.szDevice) },
        { "monitorBounds", Json{
            { "left", monitorInfo.rcMonitor.left },
            { "top", monitorInfo.rcMonitor.top },
            { "right", monitorInfo.rcMonitor.right },
            { "bottom", monitorInfo.rcMonitor.bottom }
        } },
        { "highContrast", g_adaptivePolicy.highContrast },
        { "solidSurface", g_adaptivePolicy.solidSurface },
        { "reducedMotion", g_adaptivePolicy.reducedMotion },
        { "testOverridesActive", g_adaptiveTestOverridesActive },
        { "materialSceneGeneration", g_materialSceneGeneration },
        { "materialAdapter", llp::persistence::WideToUtf8(material.adapter) },
        { "materialOutput", llp::persistence::WideToUtf8(material.output) },
        { "materialAcquiredFrames", material.acquiredFrames },
        { "materialDesktopSourceWidth", material.desktopSourceWidth },
        { "materialDesktopHashScope", "copied-native-source-rectangle" },
        { "materialDesktopSourceHeight", material.desktopSourceHeight },
        { "materialDesktopCopy", { material.desktopCopy.left, material.desktopCopy.top,
            material.desktopCopy.right, material.desktopCopy.bottom } },
        { "materialPresentedFrames", material.presentedFrames },
        { "materialDroppedScenes", material.droppedScenes },
        { "materialDeviceRebuilds", material.deviceRebuilds },
        { "materialLastFrameIdentity", material.lastFrameIdentity },
        { "materialFirstFrameMs", material.firstFrameMs },
        { "materialFrameP95Ms", material.frameP95Ms },
        { "materialWorkerCleanupComplete", material.workerCleanupComplete },
        { "materialWorkerCleanupActivation", material.workerCleanupActivation },
        { "materialPath", MaterialRenderPathName(material.path) },
        { "materialFailure", MaterialFailureName(material.failure) },
        { "materialState", MaterialStateName(material.state) },
        { "materialRequestedActivation", g_requestedMaterialActivation },
        { "materialRequestedSceneGeneration", g_requestedMaterialSceneGeneration },
        { "materialCommittedActivation", material.committedActivation },
        { "materialPresentedSceneGeneration", material.presentedSceneGeneration },
        { "materialPresentedDesktopFrameIdentity", material.presentedDesktopFrameIdentity },
        { "materialEvidenceBaselineCaptured", material.evidenceBaselineCaptured },
        { "materialEvidenceBaselineDesktopHash", MaterialEvidenceHash(material.evidenceBaselineDesktopHash) },
        { "materialEvidenceBaselineFrameIdentity", material.evidenceBaselineFrameIdentity },
        { "materialEvidenceBaselineSceneGeneration", material.evidenceBaselineSceneGeneration },
        { "materialEvidenceCandidateCaptured", material.evidenceCandidateCaptured },
        { "materialEvidenceCandidateDesktopHash", MaterialEvidenceHash(material.evidenceCandidateDesktopHash) },
        { "materialEvidenceCandidateFrameIdentity", material.evidenceCandidateFrameIdentity },
        { "materialEvidenceFreezeCommitSucceeded", material.evidenceFreezeCommitSucceeded },
        { "materialEvidenceFreezeDesktopHash", MaterialEvidenceHash(material.evidenceFreezeDesktopHash) },
        { "materialEvidenceFreezeFrameIdentity", material.evidenceFreezeFrameIdentity },
        { "materialEvidenceFreezeSceneGeneration", material.evidenceFreezeSceneGeneration },
        { "materialPresentationEvidenceItemCopies", material.presentationEvidenceItemCopies },
        { "materialHostIdentityCopies", g_materialHostIdentityCopies },
        { "materialQueuedSceneGeneration", material.queuedSceneGeneration },
        { "materialCurrentSceneGeneration", material.currentSceneGeneration },
        { "materialShowQueued", material.showQueued },
        { "materialRebuildQueued", material.rebuildQueued },
        { "materialComposeLifetimeProbeEntered", material.composeLifetimeProbeEntered },
        { "materialComposeLifetimeProbeCompleted", material.composeLifetimeProbeCompleted },
        { "materialComposeSceneExpiredDuringHide", material.composeSceneExpiredDuringHide },
        { "materialAuxiliaryRendered", material.auxiliaryRendered },
        { "materialAuxiliarySceneGeneration", material.auxiliarySceneGeneration },
        { "materialAuxiliaryBounds", jsonRect(material.auxiliaryBounds) },
        { "materialAuxiliaryText", llp::persistence::WideToUtf8(material.auxiliaryText) },
        { "materialAuxiliaryFocused", material.auxiliaryFocused },
        { "materialPresentedItemStableIds", presentedItemStableIds },
        { "materialPresentedItemSourcePaths", presentedItemSourcePaths },
        { "spotlightFallbackRegionHeaderCount", g_spotlightFallbackPaintEvidence.regionHeaderCount },
        { "spotlightFallbackFavoriteBadgeCount", g_spotlightFallbackPaintEvidence.favoriteBadgeCount },
        { "spotlightFallbackPresentedItemStableIds", fallbackItemStableIds },
        { "spotlightFallbackPresentedItemTitles", fallbackItemTitles },
        { "spotlightFallbackPresentedItemBounds", fallbackItemBounds },
        { "spotlightFallbackPresentedItemIconTops", fallbackItemIconTops },
        { "spotlightFallbackPresentedItemTitleTops", fallbackItemTitleTops },
        { "materialDirectLayerTransparent", g_spotlightLayerBuffer.directPixelsTransparent },
        { "materialDirectLayerHitMaskAlpha", g_spotlightLayerBuffer.directPixelsTransparent ? 1 : 0 },
        { "materialTransparentTransitionFailureInjected", g_spotlightDirectTransitionFailureEvidence.injected },
        { "materialTransitionFailureState", MaterialStateName(g_spotlightDirectTransitionFailureEvidence.failureState) },
        { "materialTransitionFailurePath", MaterialRenderPathName(g_spotlightDirectTransitionFailureEvidence.failurePath) },
        { "materialTransitionDirectTransparentAfterHandler", g_spotlightDirectTransitionFailureEvidence.directTransparentAfterFailureHandler },
        { "materialTransitionFallbackRestoredAfterHidden", g_spotlightDirectTransitionFailureEvidence.fallbackRestoredAfterHidden },
        { "materialTransitionFallbackRestoreState", MaterialStateName(g_spotlightDirectTransitionFailureEvidence.fallbackRestoreState) },
        { "materialTransitionPreHiddenStatusCallbacks", g_spotlightDirectTransitionFailureEvidence.preHiddenStatusCallbacks },
        { "materialTransitionStoppingStatusCallbackSynchronous", g_spotlightDirectTransitionFailureEvidence.stoppingStatusCallbackSynchronous },
        { "materialTransitionDirectTransparentAfterPreHiddenCallbacks", g_spotlightDirectTransitionFailureEvidence.directTransparentAfterPreHiddenCallbacks },
        { "materialTransitionWindowHiddenAfterFailureHandler", g_spotlightDirectTransitionFailureEvidence.windowHiddenAfterFailureHandler },
        { "materialTransitionWindowHiddenDuringPreHiddenCallbacks", g_spotlightDirectTransitionFailureEvidence.windowHiddenDuringPreHiddenCallbacks },
        { "materialTransitionPreHiddenVisibleOpaqueOverlapCallbacks", g_spotlightDirectTransitionFailureEvidence.preHiddenVisibleOpaqueOverlapCallbacks },
        { "materialTransitionPreHiddenOpaqueFallbackPaints", g_spotlightDirectTransitionFailureEvidence.preHiddenOpaqueFallbackPaints },
        { "materialTransitionHiddenFallbackRestorePaints", g_spotlightDirectTransitionFailureEvidence.hiddenFallbackRestorePaints },
        { "materialTransitionWindowVisibleAfterHiddenRestore", g_spotlightDirectTransitionFailureEvidence.windowVisibleAfterHiddenRestore },
        { "launchpadModeTransitionPaintedBeforeApplyReturn", g_spotlightFlowProbe.launchpadModeTransitionPaintedBeforeApplyReturn },
        { "launchpadModeTransitionLayeredAfterApply", g_spotlightFlowProbe.launchpadModeTransitionLayeredAfterApply },
        { "materialHideSceneRaceInjected", g_spotlightFlowProbe.hideSceneRaceInjected },
        { "materialHideSceneRaceActivation", g_spotlightFlowProbe.hideSceneRaceActivation },
        { "materialHideSceneRaceGeneration", g_spotlightFlowProbe.hideSceneRaceGeneration },
        { "materialLatestHideRaceInjected", g_spotlightFlowProbe.latestHideRaceInjected },
        { "materialLatestHideRaceMode", llp::persistence::WideToUtf8(g_spotlightFlowProbe.latestHideRaceMode) },
        { "materialLatestHideRaceActivation", g_spotlightFlowProbe.latestHideRaceActivation },
        { "materialLatestHideRaceGeneration", g_spotlightFlowProbe.latestHideRaceGeneration },
        { "materialComposeHideLifetimeInjected", g_spotlightFlowProbe.composeHideLifetimeInjected },
        { "spotlightSelfCaptureEvidenceActive", g_spotlightSelfCaptureEvidence.active },
        { "spotlightSelfCaptureEvidenceCaptured", g_spotlightSelfCaptureEvidence.captured },
        { "spotlightSelfCaptureMainMarkerPixels", g_spotlightSelfCaptureEvidence.mainMarkerPixels },
        { "spotlightSelfCaptureSettingsMarkerPixels", g_spotlightSelfCaptureEvidence.settingsMarkerPixels },
        { "settingsWindowExists", g_settingsHwnd && IsWindow(g_settingsHwnd) },
        { "materialOwnershipProbeBounds", Json{
            { "left", ownershipProbe.left },
            { "top", ownershipProbe.top },
            { "right", ownershipProbe.right },
            { "bottom", ownershipProbe.bottom }
        } },
        { "hitCount", g_hits.size() },
        { "firstHit", firstHit },
        { "contentPresentation", Json{
            { "source", "committed-backend-style-not-pixel-proof" },
            { "valid", material.contentPresentation.valid },
            { "revision", material.contentPresentation.revision },
            { "sceneGeneration", material.contentPresentation.sceneGeneration },
            { "desktopFrameIdentity", material.contentPresentation.desktopFrameIdentity },
            { "luminanceFrameIdentity", material.contentPresentation.luminanceFrameIdentity },
            { "luminanceValid", material.contentPresentation.luminanceValid },
            { "search", jsonInk(material.contentPresentation.search) },
            { "focusRim", jsonInk(material.contentPresentation.focusRim) },
            { "auxiliaryText", jsonInk(material.contentPresentation.auxiliaryText) },
            { "auxiliaryRim", jsonInk(material.contentPresentation.auxiliaryRim) },
            { "auxiliaryBounds", jsonRect(material.contentPresentation.auxiliaryBounds) },
            { "auxiliaryLabel", llp::persistence::WideToUtf8(material.contentPresentation.auxiliaryLabel) },
            { "auxiliaryFocused", material.contentPresentation.auxiliaryFocused },
            { "captions", std::move(committedCaptionInk) }
        } },
        { "contentPalette", Json{
            { "source", "submitted-scene-policy-not-pixel-proof" },
            { "text", jsonColor(g_adaptivePolicy.text) },
            { "focus", jsonColor(g_adaptivePolicy.focus) },
            { "focusText", jsonColor(g_adaptivePolicy.focusText) },
            { "focusRim", jsonColor(llp::material::ResolveFocusRimColor(g_adaptivePolicy)) }
        } },
        { "contentRaster", Json{
            { "source", "submitted-scene-raster-and-style-not-pixel-proof" },
            { "iconSizePx", IconSizePx() },
            { "textHaloRadiusDip", llp::material::TextHaloRadiusDip },
            { "textHaloRadiusPx", g_adaptivePolicy.solidSurface ? 0.0f :
                llp::material::TextHaloRadiusDip * std::max<UINT>(1, g_windowDpi) / 96.0f },
            { "focusRimWidthDip", llp::material::FocusRimWidthDip },
            { "focusHaloWidthDip", llp::material::FocusHaloWidthDip },
            { "focusRimWidthPx", llp::material::ResolveFocusRimWidthPx(static_cast<int>(g_windowDpi)) },
            { "focusHaloWidthPx", llp::material::ResolveFocusHaloWidthPx(static_cast<int>(g_windowDpi)) },
            { "focusRasterOffsetPx", llp::material::ResolveFocusRasterOffsetPx(static_cast<int>(g_windowDpi)) }
        } },
        { "searchPresentation", Json{
            { "displayText", llp::persistence::WideToUtf8(g_searchInput.DisplayText()) },
            { "caret", g_searchInput.DisplayCaret() },
            { "selectionStart", g_searchInput.SelectionStart() },
            { "selectionEnd", g_searchInput.SelectionEnd() },
            { "compositionStart", g_searchInput.CompositionStart() },
            { "compositionEnd", g_searchInput.CompositionEnd() },
            { "horizontalOffsetPx", g_searchTextOffset },
            { "active", g_spotlightState.Focus() == llp::interaction::FocusArea::Search },
            { "composing", g_searchInput.IsComposing() }
        } },
        { "auxiliaryPresentation", Json{
            { "source", "submitted-host-state-not-pixel-proof" },
            { "bounds", jsonRect(metrics.auxiliary) },
            { "text", llp::persistence::WideToUtf8(L"...") },
            { "focused", g_spotlightState.Focus() == llp::interaction::FocusArea::Auxiliary }
        } },
        { "windowRect", Json{
            { "left", window.left },
            { "top", window.top },
            { "right", window.right },
            { "bottom", window.bottom }
        } },
        { "scene", Json{
            { "search", jsonRect(metrics.search) },
            { "searchText", jsonRect(metrics.searchText) },
            { "contentClip", jsonRect(metrics.contentClip) },
            { "auxiliary", jsonRect(metrics.auxiliary) },
            { "tileSizePx", metrics.tileSizePx },
            { "gapPx", metrics.gapPx },
            { "searchFontPx", metrics.searchFontPx },
            { "tileFontPx", metrics.tileFontPx }
        } }
    };
    return WriteFileUtf8(g_spotlightFlowProbe.readyPath, ready.dump(2) + "\n");
}

bool WriteLaunchpadFlowReadyState()
{
    if (!g_launchpadFlowProbe.active || g_launchpadFlowProbe.readyPath.empty()) return false;
    Json itemPaths = Json::array();
    for (const auto& item : g_items) itemPaths.push_back(llp::persistence::WideToUtf8(item.sourcePath));
    Json hitBounds = Json::array();
    for (const auto& hit : g_hits)
    {
        hitBounds.push_back(Json{
            { "left", hit.bounds.left },
            { "top", hit.bounds.top },
            { "right", hit.bounds.right },
            { "bottom", hit.bounds.bottom },
            { "filteredIndex", hit.itemIndex }
        });
    }
    Json regionBounds = Json::array();
    for (const auto& region : g_regionHits)
    {
        regionBounds.push_back(Json{
            { "left", region.headerBounds.left },
            { "top", region.headerBounds.top },
            { "right", region.headerBounds.right },
            { "bottom", region.headerBounds.bottom }
        });
    }
    RECT client = {};
    if (g_hwnd) GetClientRect(g_hwnd, &client);
    const RECT edit = LaunchpadEditRect(client);
    const auto metrics = CurrentSceneMetrics(client);
    const Json ready = {
        { "itemCount", g_items.size() },
        { "filteredCount", g_filtered.size() },
        { "displayMode", llp::persistence::WideToUtf8(g_settings.displayMode) },
        { "catalogGeneration", g_catalogGeneration },
        { "lastPointerX", g_launchpadFlowProbe.lastPointerX },
        { "lastPointerY", g_launchpadFlowProbe.lastPointerY },
        { "lastHitCount", g_launchpadFlowProbe.lastHitCount },
        { "lastMatchedIndex", g_launchpadFlowProbe.lastMatchedIndex },
        { "browsePresses", g_launchpadFlowProbe.browsePresses },
        { "browseClickLaunches", g_launchpadFlowProbe.browseClickLaunches },
        { "requestedPaths", g_launchpadFlowProbe.requestedPaths.size() },
        { "itemPaths", itemPaths },
        { "hitBounds", hitBounds },
        { "regionBounds", regionBounds },
        { "editBounds", Json{
            { "left", edit.left },
            { "top", edit.top },
            { "right", edit.right },
            { "bottom", edit.bottom }
        } },
        { "undoBounds", Json{
            { "left", metrics.undo.left },
            { "top", metrics.undo.top },
            { "right", metrics.undo.right },
            { "bottom", metrics.undo.bottom }
        } },
        { "contentClip", Json{
            { "left", metrics.contentClip.left },
            { "top", metrics.contentClip.top },
            { "right", metrics.contentClip.right },
            { "bottom", metrics.contentClip.bottom }
        } }
    };
    return WriteFileUtf8(g_launchpadFlowProbe.readyPath, ready.dump(2) + "\n");
}

std::string BuildShellImportProbeJson()
{
    Json document = {
        { "brokerApartment", llp::persistence::WideToUtf8(g_shellImportProbe.apartment) },
        { "brokerThreadId", g_shellImportProbe.brokerThreadId },
        { "firstImported", g_shellImportProbe.firstImported },
        { "secondImported", g_shellImportProbe.secondImported },
        { "skippedReparsePoints", g_shellImportProbe.firstSkippedReparsePoints }
    };
    return document.dump(2) + "\n";
}

bool ProbeFileExists(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void FinishOrganizationProbe()
{
    WriteFileUtf8(g_organizationProbe.outputPath, BuildOrganizationProbeJson());
    g_organizationProbe.active = false;
    DestroyWindow(g_hwnd);
}

bool HandleOrganizationProbeResult(const llp::shell::Result& result)
{
    if (!g_organizationProbe.active) return false;
    g_organizationProbe.brokerThreadId = result.brokerThreadId;
    g_organizationProbe.apartment = result.apartment;

    if (g_organizationProbe.stage == 0 && result.kind == llp::shell::ResultKind::Recycle)
    {
        g_organizationProbe.batchRemoved = static_cast<int>(result.affectedPaths.size());
        g_organizationProbe.batchFailed = result.failed;
        g_organizationProbe.batchUndoToken = result.undoToken;
        g_organizationProbe.batchAbsentAfterRecycle = !ProbeFileExists(g_organizationProbe.firstPath)
            && !ProbeFileExists(g_organizationProbe.secondPath);
        g_organizationProbe.stage = 1;
        if (g_shellBroker.RequestRestore(result.undoToken) == 0) FinishOrganizationProbe();
        return true;
    }
    if (g_organizationProbe.stage == 1 && result.kind == llp::shell::ResultKind::Restore)
    {
        g_organizationProbe.batchRestored = static_cast<int>(result.affectedPaths.size());
        g_organizationProbe.batchRestoreFailed = result.failed;
        g_organizationProbe.batchContentsRestored = ReadSmallFileUtf8(g_organizationProbe.firstPath) == "alpha"
            && ReadSmallFileUtf8(g_organizationProbe.secondPath) == "bravo";
        g_organizationProbe.stage = 2;
        if (g_shellBroker.RequestRecycle(g_organizationProbe.root, { g_organizationProbe.thirdPath }) == 0) FinishOrganizationProbe();
        return true;
    }
    if (g_organizationProbe.stage == 2 && result.kind == llp::shell::ResultKind::Recycle)
    {
        g_organizationProbe.collisionUndoToken = result.undoToken;
        if (!WriteFileUtf8(g_organizationProbe.thirdPath, "collision"))
        {
            FinishOrganizationProbe();
            return true;
        }
        g_organizationProbe.stage = 3;
        if (g_shellBroker.RequestRestore(result.undoToken) == 0) FinishOrganizationProbe();
        return true;
    }
    if (g_organizationProbe.stage == 3 && result.kind == llp::shell::ResultKind::Restore)
    {
        g_organizationProbe.collisionRestoreFailed = result.failed;
        g_organizationProbe.collisionPreserved = result.affectedPaths.empty()
            && ReadSmallFileUtf8(g_organizationProbe.thirdPath) == "collision";
        if (!DeleteFileW(g_organizationProbe.thirdPath.c_str()))
        {
            FinishOrganizationProbe();
            return true;
        }
        g_organizationProbe.stage = 4;
        if (g_shellBroker.RequestRestore(g_organizationProbe.collisionUndoToken) == 0) FinishOrganizationProbe();
        return true;
    }
    if (g_organizationProbe.stage == 4 && result.kind == llp::shell::ResultKind::Restore)
    {
        g_organizationProbe.retryRestored = static_cast<int>(result.affectedPaths.size());
        g_organizationProbe.retryContentRestored = ReadSmallFileUtf8(g_organizationProbe.thirdPath) == "charlie";
        g_organizationProbe.stage = 5;
        FinishOrganizationProbe();
        return true;
    }

    FinishOrganizationProbe();
    return true;
}

bool ReadRegistryDword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& value)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    DWORD type = 0;
    DWORD bytes = sizeof(value);
    const LONG result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &bytes);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_DWORD && bytes == sizeof(value);
}

llp::adaptive::Color AdaptiveColor(COLORREF color)
{
    return {
        static_cast<std::uint8_t>(GetRValue(color)),
        static_cast<std::uint8_t>(GetGValue(color)),
        static_cast<std::uint8_t>(GetBValue(color))
    };
}

COLORREF WindowsColor(llp::adaptive::Color color)
{
    return RGB(color.red, color.green, color.blue);
}

void RefreshAdaptiveEnvironment()
{
    llp::adaptive::Environment next;
    HIGHCONTRASTW highContrast = {};
    highContrast.cbSize = sizeof(highContrast);
    next.highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(highContrast), &highContrast, 0)
        && (highContrast.dwFlags & HCF_HIGHCONTRASTON) != 0;

    BOOL animationsEnabled = TRUE;
    next.animationsEnabled = !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled, 0)
        || animationsEnabled != FALSE;

    DWORD value = 0;
    next.transparencyEnabled = !ReadRegistryDword(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"EnableTransparency",
        value) || value != 0;
    next.darkMode = ReadRegistryDword(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",
        value) && value == 0;
    next.textScalePercent = ReadRegistryDword(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Accessibility",
        L"TextScaleFactor",
        value)
        ? static_cast<int>(value)
        : 100;
    next.systemWindow = AdaptiveColor(GetSysColor(COLOR_WINDOW));
    next.systemWindowText = AdaptiveColor(GetSysColor(COLOR_WINDOWTEXT));
    next.systemHighlight = AdaptiveColor(GetSysColor(COLOR_HIGHLIGHT));
    next.systemHighlightText = AdaptiveColor(GetSysColor(COLOR_HIGHLIGHTTEXT));

    next.animationsEnabled = next.animationsEnabled && !g_settings.reduceMotion;
    const auto nextPolicy = llp::adaptive::ResolvePolicy(next);
    const bool scaleChanged = nextPolicy.textScalePercent != g_adaptivePolicy.textScalePercent;
    g_adaptiveEnvironment = next;
    g_adaptivePolicy = nextPolicy;
    g_motionTimeline.SetReducedMotion(g_adaptivePolicy.reducedMotion);
    if (scaleChanged && g_hwnd) ResetScaleSensitiveResources();
}

void HandleShellBrokerResult(LPARAM lParam)
{
    std::unique_ptr<llp::shell::Result> result(reinterpret_cast<llp::shell::Result*>(lParam));
    if (!result) return;
    g_catalogBrokerThreadId = result->brokerThreadId;
    if (HandleOrganizationProbeResult(*result)) return;
    switch (result->kind)
    {
    case llp::shell::ResultKind::Catalog:
        if (g_catalogBrokerProbe.active)
        {
            g_catalogBrokerProbe.brokerThreadId = result->brokerThreadId;
            g_catalogBrokerProbe.apartment = result->apartment;
            if (g_catalogBrokerProbe.stage == 0)
            {
                if (!result->snapshot) break;
                ApplyCatalogSnapshot(*result->snapshot, result->history.get(), result->historyWritable);
                g_catalogBrokerProbe.cachedItemCountBeforeRefresh = g_items.size();
                if (!g_items.empty()) g_catalogBrokerProbe.cachedStableIdBeforeRefresh = g_items.front().stableId;
                g_catalogBrokerProbe.stage = 1;
                PostMessageW(g_hwnd, WM_HOTKEY, static_cast<WPARAM>(g_activeHotkeyId), 0);
            }
            else
            {
                g_catalogBrokerProbe.refreshMilliseconds = result->elapsedMilliseconds;
                if (!result->snapshot) break;
                ApplyCatalogSnapshot(*result->snapshot, result->history.get(), result->historyWritable);
                if (!g_items.empty()) g_items.front().displayName = L"Shutdown Flush Sentinel";
                g_catalogBrokerProbe.shutdownPersistenceQueued = SaveLayout();
                g_catalogBrokerProbe.shutdownHistoryPersistenceQueued = SaveSearchHistory();
                const bool saved = WriteFileUtf8(g_catalogBrokerProbe.outputPath, BuildCatalogBrokerProbeJson());
                g_catalogBrokerProbe.active = false;
                DestroyWindow(g_hwnd);
                if (!saved) PostQuitMessage(2);
            }
        }
        else
        {
            if (result->snapshot)
            {
                ApplyCatalogSnapshot(*result->snapshot, result->history.get(), result->historyWritable);
                static bool s_initialImportChecked = false;
                if (!s_initialImportChecked && !g_settings.initialImportCompleted
                    && !g_regionUndoProbe.active && !g_spotlightFlowProbe.active
                    && !g_launchpadFlowProbe.active && !g_catalogBrokerProbe.active)
                {
                    s_initialImportChecked = true;
                    const bool hasLocalApps = std::any_of(g_items.begin(), g_items.end(), [](const LaunchItem& item) {
                        return !item.isExternalFile;
                    });
                    if (!hasLocalApps && g_shellBroker.IsRunning())
                    {
                        const auto appData = GetAppDataPath();
                        const auto programData = GetProgramDataPath();
                        if (!appData.empty())
                        {
                            g_shellBroker.RequestImportTree(JoinPath(appData, L"Microsoft\\Windows\\Start Menu\\Programs"), g_settings.launchpadFolder);
                        }
                        if (!programData.empty())
                        {
                            g_shellBroker.RequestImportTree(JoinPath(programData, L"Microsoft\\Windows\\Start Menu\\Programs"), g_settings.launchpadFolder);
                        }
                        PWSTR desktopRaw = nullptr;
                        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktopRaw)) && desktopRaw)
                        {
                            std::vector<std::wstring> desktopShortcuts;
                            WIN32_FIND_DATAW fd = {};
                            HANDLE find = FindFirstFileW(JoinPath(desktopRaw, L"*").c_str(), &fd);
                            if (find != INVALID_HANDLE_VALUE)
                            {
                                do
                                {
                                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                                    const std::wstring name = fd.cFileName;
                                    const std::wstring lower = ToLower(name);
                                    if ((lower.size() > 4 && (lower.compare(lower.size() - 4, 4, L".lnk") == 0 || lower.compare(lower.size() - 4, 4, L".url") == 0))
                                        && lower.find(L"lightlaunchpad") == std::wstring::npos)
                                    {
                                        desktopShortcuts.push_back(JoinPath(desktopRaw, name.c_str()));
                                    }
                                } while (FindNextFileW(find, &fd));
                                FindClose(find);
                            }
                            CoTaskMemFree(desktopRaw);
                            if (!desktopShortcuts.empty())
                            {
                                g_shellBroker.RequestImportPaths(desktopShortcuts, g_settings.launchpadFolder);
                            }
                        }
                    }
                    g_settings.initialImportCompleted = true;
                    SaveSettings(g_settings);
                }
                if (g_regionUndoProbe.active)
                {
                    RunRegionUndoProbe();
                    break;
                }
                if (g_spotlightFlowProbe.active) g_spotlightFlowProbe.readyWritten = WriteSpotlightFlowReadyState();
                if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.readyWritten = WriteLaunchpadFlowReadyState();
            }
        }
        break;
    case llp::shell::ResultKind::Icon:
    {
        auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
            return item.stableId == result->stableId;
        });
        if (found != g_items.end())
        {
            found->iconRequestPending = false;
            if (g_spotlightFlowProbe.active && !IsWindowVisible(g_hwnd) && result->icon)
            {
                ++g_spotlightFlowProbe.hiddenIconResults;
            }
            if (IsWindowVisible(g_hwnd) && result->icon && result->iconSize == IconSizePx())
            {
                ReleaseItemIcon(*found);
                found->icon = result->icon;
                found->iconLastUsed = ++g_iconUseCounter;
                result->icon = nullptr;
                RequestSearchRepaint(g_hwnd, false);
            }
            else if (IsWindowVisible(g_hwnd) && result->iconSize != IconSizePx())
            {
                QueueItemIcon(*found);
            }
        }
        if (result->icon) DestroyIcon(result->icon);
        break;
    }
    case llp::shell::ResultKind::ImportTree:
        if (g_shellImportProbe.active)
        {
            g_shellImportProbe.brokerThreadId = result->brokerThreadId;
            g_shellImportProbe.apartment = result->apartment;
            if (g_shellImportProbe.stage == 0)
            {
                g_shellImportProbe.firstImported = result->imported;
                g_shellImportProbe.firstSkippedReparsePoints = result->skippedReparsePoints;
                g_shellImportProbe.stage = 1;
                g_shellBroker.RequestImportTree(g_shellImportProbe.root, g_shellImportProbe.destination);
            }
            else
            {
                g_shellImportProbe.secondImported = result->imported;
                const bool saved = WriteFileUtf8(g_shellImportProbe.outputPath, BuildShellImportProbeJson());
                g_shellImportProbe.active = false;
                DestroyWindow(g_hwnd);
                if (!saved) PostQuitMessage(2);
            }
        }
        else
        {
            RequestCatalogRefresh();
            if (!result->succeeded && !result->error.empty())
            {
                MessageBoxW(g_hwnd, result->error.c_str(), L"LightLaunchpad import", MB_ICONWARNING | MB_OK);
            }
        }
        break;
    case llp::shell::ResultKind::Recycle:
    {
        const auto completion = g_organizationState.CompleteRecycle(
            result->requestId,
            result->affectedPaths,
            result->failed,
            result->undoToken,
            GetTickCount64());
        if (completion.foundRequest && !completion.removedItems.empty())
        {
            const auto removedPaths = OrganizationPaths(completion.removedItems);
            RemoveItemsFromLayout(removedPaths);
            g_missingLayoutItems.erase(
                std::remove_if(g_missingLayoutItems.begin(), g_missingLayoutItems.end(), [&](const LaunchItem& item) {
                    return ContainsPath(removedPaths, item.sourcePath);
                }),
                g_missingLayoutItems.end());
            SortItems();
            SaveLayout();
            RebuildFiltered();
            RequestSearchRepaint(g_hwnd, true);
        }
        RequestCatalogRefresh();
        if (!completion.foundRequest)
        {
            SetOrganizationFeedback(Text(L"The delete result could not be matched; the catalog will refresh without discarding layout data.", L"无法匹配删除结果；目录将刷新，布局数据不会被丢弃。"), true, false, 6000);
        }
        else if (completion.removedItems.empty())
        {
            SetOrganizationFeedback(Text(L"Nothing was deleted. Check the files and try again.", L"未删除任何项目。请检查文件后重试。"), true, false, 6000);
        }
        else if (completion.partialFailure)
        {
            SetOrganizationFeedback(
                Text(L"Moved ", L"已移动 ") + ItemCountText(completion.removedItems.size())
                    + Text(L"; ", L"；") + ItemCountText(completion.failedCount)
                    + Text(L" could not be deleted.", L"无法删除。"),
                true,
                completion.canUndo);
        }
        else
        {
            SetOrganizationFeedback(
                Text(L"Moved ", L"已将 ") + ItemCountText(completion.removedItems.size())
                    + Text(L" to the Recycle Bin.", L"移到回收站。"),
                false,
                completion.canUndo);
        }
        break;
    }
    case llp::shell::ResultKind::Restore:
    {
        const auto completion = g_organizationState.CompleteRestore(
            result->undoToken,
            result->affectedPaths,
            result->failed,
            GetTickCount64());
        if (completion.foundUndo && !completion.restoredItems.empty())
        {
            RestoreOrganizationItems(completion.restoredItems);
            SaveLayout();
            RebuildSearchIndex();
            RebuildFiltered();
            RequestSearchRepaint(g_hwnd, true);
        }
        RequestCatalogRefresh();
        if (!completion.foundUndo)
        {
            SetOrganizationFeedback(Text(L"The undo record is no longer available; the catalog will refresh safely.", L"撤销记录已不可用；目录将安全刷新。"), true, false, 6000);
        }
        else if (completion.stillMissingItems.empty())
        {
            SetOrganizationFeedback(
                Text(L"Restored ", L"已恢复 ") + ItemCountText(completion.restoredItems.size()) + Text(L".", L"。"),
                false,
                false,
                4000);
        }
        else
        {
            SetOrganizationFeedback(
                Text(L"Restored ", L"已恢复 ") + ItemCountText(completion.restoredItems.size())
                    + Text(L"; ", L"；") + ItemCountText(completion.failedCount)
                    + Text(L" still could not be restored. Resolve path conflicts and choose Undo again.", L"仍无法恢复。请解决路径冲突后再次选择撤销。"),
                true,
                g_organizationState.CanUndo(GetTickCount64()));
        }
        break;
    }
    case llp::shell::ResultKind::Launch:
        if (g_spotlightFlowProbe.active && result->succeeded) g_spotlightFlowProbe.successfulLaunches++;
        if (g_launchpadFlowProbe.active && result->succeeded) g_launchpadFlowProbe.successfulLaunches++;
        if (result->succeeded && !result->stableId.empty() && g_settings.trackLaunchHistory)
        {
            g_searchHistory.RecordLaunch(result->stableId, CurrentUnixMilliseconds());
            RebuildSearchIndex();
            RebuildFiltered();
            SaveSearchHistory();
        }
        if (!result->succeeded && !result->error.empty())
        {
            MessageBoxW(g_hwnd, result->error.c_str(), L"LightLaunchpad Shell operation", MB_ICONWARNING | MB_OK);
        }
        break;
    case llp::shell::ResultKind::OpenFolder:
    case llp::shell::ResultKind::OpenLocation:
        if (!result->succeeded && !result->error.empty())
        {
            MessageBoxW(g_hwnd, result->error.c_str(), L"LightLaunchpad Shell operation", MB_ICONWARNING | MB_OK);
        }
        break;
    case llp::shell::ResultKind::Persistence:
        if (CompareStringOrdinal(result->persistencePath.c_str(), -1, GetSearchHistoryPath().c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            g_searchHistoryStatus = result->succeeded ? L"Search history saved atomically." : result->error;
            if (result->requestId == g_historyPersistence.PendingClearRequestId())
            {
                CompleteHistoryClear(*result);
                if (result->succeeded)
                {
                    RebuildSearchIndex();
                    RebuildFiltered();
                    RequestSearchRepaint(g_hwnd, true);
                }
                g_settingsStatus = result->succeeded
                    ? Text(L"Launch history cleared. Favorites were kept.", L"启动历史已清除，收藏已保留。")
                    : Text(L"History could not be cleared. Prior history was kept.", L"无法清除历史，原历史已保留。");
                if (g_settingsHwnd)
                {
                    SetWindowTextW(GetDlgItem(g_settingsHwnd, ControlId(SettingsControlId::Status)), g_settingsStatus.c_str());
                    EnableWindow(GetDlgItem(g_settingsHwnd, ControlId(SettingsControlId::ClearHistory)), TRUE);
                    LayoutSettingsWindow(g_settingsHwnd);
                }
                break;
            }
            if (!result->succeeded)
            {
                MessageBoxW(g_hwnd, result->error.c_str(), L"LightLaunchpad search history", MB_ICONWARNING | MB_OK);
            }
            break;
        }
        if (result->succeeded)
        {
            g_layoutPersistenceError.clear();
        }
        else
        {
            g_layoutPersistenceError = result->error;
            MessageBoxW(g_hwnd, result->error.c_str(), L"LightLaunchpad layout save", MB_ICONWARNING | MB_OK);
        }
        break;
    }
}

std::wstring DefaultStartupLogPath()
{
    wchar_t localAppData[MAX_PATH] = L"";
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData));
    if (length == 0 || length >= ARRAYSIZE(localAppData)) return {};
    return JoinPath(JoinPath(JoinPath(localAppData, L"LightLaunchpad"), L"logs"), L"apphost.log");
}

void AppendStartupLog(const wchar_t* stage, bool succeeded, const std::wstring& detail = {})
{
    if (g_startupLogPath.empty()) return;
    const ULONGLONG elapsed = g_processStartTick == 0 ? 0 : GetTickCount64() - g_processStartTick;
    std::string line = "{\"elapsedMs\":" + std::to_string(elapsed)
        + ",\"stage\":\"" + EscapeJson(stage)
        + "\",\"success\":" + (succeeded ? "true" : "false")
        + ",\"detail\":\"" + EscapeJson(detail) + "\"}\r\n";
    if (line.size() > MaxStartupLogBytes) line.resize(MaxStartupLogBytes);
    if (!EnsureParentDirectory(g_startupLogPath)) return;

    WIN32_FILE_ATTRIBUTE_DATA attributes = {};
    ULONGLONG existingSize = 0;
    if (GetFileAttributesExW(g_startupLogPath.c_str(), GetFileExInfoStandard, &attributes))
    {
        existingSize = (static_cast<ULONGLONG>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;
    }
    const bool resetLog = existingSize + line.size() > MaxStartupLogBytes;
    HANDLE file = CreateFileW(
        g_startupLogPath.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        resetLog ? CREATE_ALWAYS : OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    if (!resetLog) SetFilePointer(file, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(file);
}

std::string BuildStartupProbeJson()
{
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG shellReadyMs = g_shellReadyTick == 0 ? now - g_processStartTick : g_shellReadyTick - g_processStartTick;
    const ULONGLONG settingsLoadedMs = g_settingsLoadedTick == 0 ? 0 : g_settingsLoadedTick - g_processStartTick;
    const bool catalogStartedBeforeShell = g_catalogStarted
        && g_catalogStartTick != 0
        && (g_shellReadyTick == 0 || g_catalogStartTick <= g_shellReadyTick);
    std::string json = "{\r\n";
    json += "  \"processRole\": \"primary\",\r\n";
    json += std::string("  \"windowCreated\": ") + (g_hwnd ? "true" : "false") + ",\r\n";
    json += std::string("  \"catalogStartedBeforeShell\": ") + (catalogStartedBeforeShell ? "true" : "false") + ",\r\n";
    json += "  \"settingsLoadedMs\": " + std::to_string(settingsLoadedMs) + ",\r\n";
    json += "  \"shellReadyMs\": " + std::to_string(shellReadyMs) + ",\r\n";
    json += "  \"trayAddAttempts\": " + std::to_string(g_trayAddAttempts) + ",\r\n";
    json += std::string("  \"trayAdded\": ") + (g_trayIconAdded ? "true" : "false") + ",\r\n";
    json += std::string("  \"hotkeyRegistered\": ") + (g_hotkeyRegistered ? "true" : "false") + ",\r\n";
    json += "  \"taskbarRecoveryCount\": " + std::to_string(g_taskbarRecoveryCount) + ",\r\n";
    json += "  \"logPath\": \"" + EscapeJson(g_startupLogPath) + "\"\r\n";
    json += "}\r\n";
    return json;
}

enum class SecondaryActivationResult
{
    Activated,
    VersionOrChannelMismatch,
    Failed
};

bool WriteActivationReport(const std::wstring& path, const wchar_t* status, ULONGLONG elapsedMs)
{
    if (path.empty()) return true;
    std::string json = "{\r\n";
    json += "  \"status\": \"" + EscapeJson(status) + "\",\r\n";
    json += "  \"requestBuildId\": \"" + EscapeJson(BuildId()) + "\",\r\n";
    json += "  \"channel\": \"" + EscapeJson(LLP_BUILD_CHANNEL_WIDE) + "\",\r\n";
    json += "  \"windowClass\": \"" + EscapeJson(LLP_WINDOW_CLASS_NAME_WIDE) + "\",\r\n";
    json += "  \"elapsedMs\": " + std::to_string(elapsedMs) + "\r\n";
    json += "}\r\n";
    return WriteFileUtf8(path, json);
}

SecondaryActivationResult ActivatePrimaryInstance(const std::wstring& reportPath)
{
    const ULONGLONG start = GetTickCount64();
    HWND target = nullptr;
    while (GetTickCount64() - start < ActivationIpcTimeoutMs)
    {
        target = FindWindowW(LLP_WINDOW_CLASS_NAME_WIDE, nullptr);
        if (target) break;
        Sleep(25);
    }

    if (!target)
    {
        const auto elapsed = GetTickCount64() - start;
        WriteActivationReport(reportPath, L"activation-failed", elapsed);
        AppendStartupLog(L"secondary-activation", false, L"primary window not found");
        return SecondaryActivationResult::Failed;
    }

    const std::wstring payload = BuildId();
    COPYDATASTRUCT copyData = {};
    copyData.dwData = ActivationCopyDataId;
    copyData.cbData = static_cast<DWORD>((payload.size() + 1) * sizeof(wchar_t));
    copyData.lpData = const_cast<wchar_t*>(payload.c_str());
    DWORD_PTR response = 0;
    const LRESULT delivered = SendMessageTimeoutW(
        target,
        WM_COPYDATA,
        0,
        reinterpret_cast<LPARAM>(&copyData),
        SMTO_ABORTIFHUNG | SMTO_BLOCK,
        ActivationIpcTimeoutMs,
        &response);
    const auto elapsed = GetTickCount64() - start;
    if (!delivered || (response != 1 && response != 2))
    {
        WriteActivationReport(reportPath, L"activation-failed", elapsed);
        AppendStartupLog(L"secondary-activation", false, L"IPC timed out or was rejected");
        return SecondaryActivationResult::Failed;
    }

    if (response == 2)
    {
        WriteActivationReport(reportPath, L"version-or-channel-mismatch", elapsed);
        AppendStartupLog(L"secondary-activation", true, L"version or channel mismatch reported");
        return SecondaryActivationResult::VersionOrChannelMismatch;
    }

    WriteActivationReport(reportPath, L"activated", elapsed);
    AppendStartupLog(L"secondary-activation", true, L"existing instance activated");
    return SecondaryActivationResult::Activated;
}

bool AddTrayIcon()
{
    ++g_trayAddAttempts;
    ++g_trayRetryAttempts;
    NOTIFYICONDATAW nid = {};
    PopulateTrayIconData(nid);
    g_trayIconAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    if (g_trayIconAdded)
    {
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
        KillTimer(g_hwnd, TrayIconRetryTimerId);
        AppendStartupLog(L"tray-added", true, L"attempt=" + std::to_wstring(g_trayRetryAttempts));
        return true;
    }

    AppendStartupLog(L"tray-add", false, L"attempt=" + std::to_wstring(g_trayRetryAttempts));
    if (g_hwnd && g_trayRetryAttempts < TrayIconRetryMaxAttempts)
    {
        SetTimer(g_hwnd, TrayIconRetryTimerId, TrayIconRetryMs, nullptr);
    }
    else if (g_hwnd)
    {
        KillTimer(g_hwnd, TrayIconRetryTimerId);
        AppendStartupLog(L"tray-retry-exhausted", false, std::to_wstring(TrayIconRetryMaxAttempts));
    }
    return false;
}

void RemoveTrayIcon()
{
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayIconAdded = false;
}

void ReaddTrayIcon()
{
    RemoveTrayIcon();
    AddTrayIcon();
}

std::wstring JoinHotkeyParts(const std::vector<std::wstring>& parts)
{
    std::wstring value;
    for (const auto& part : parts)
    {
        if (!value.empty()) value += L"+";
        value += part;
    }
    return value;
}

std::wstring HotkeyKeyName(WPARAM virtualKey)
{
    if (virtualKey >= L'A' && virtualKey <= L'Z')
    {
        return std::wstring(1, static_cast<wchar_t>(virtualKey));
    }

    if (virtualKey >= L'0' && virtualKey <= L'9')
    {
        return std::wstring(1, static_cast<wchar_t>(virtualKey));
    }

    return {};
}

std::wstring NormalizeHotkeyText(const std::wstring& value)
{
    const std::wstring trimmed = Trim(value);
    const std::wstring lowered = ToLower(trimmed);
    std::vector<std::wstring> parts;
    if (lowered.find(L"ctrl") != std::wstring::npos || lowered.find(L"control") != std::wstring::npos) parts.push_back(L"Ctrl");
    if (lowered.find(L"alt") != std::wstring::npos) parts.push_back(L"Alt");
    if (lowered.find(L"shift") != std::wstring::npos) parts.push_back(L"Shift");
    if (lowered.find(L"win") != std::wstring::npos || lowered.find(L"windows") != std::wstring::npos) parts.push_back(L"Win");

    const auto plus = trimmed.find_last_of(L'+');
    const std::wstring keyText = Trim(plus == std::wstring::npos ? trimmed : trimmed.substr(plus + 1));
    if (keyText.size() == 1)
    {
        const wchar_t key = static_cast<wchar_t>(std::towupper(keyText[0]));
        if ((key >= L'A' && key <= L'Z') || (key >= L'0' && key <= L'9'))
        {
            parts.push_back(std::wstring(1, key));
        }
    }

    if (parts.empty() || parts.back().size() != 1)
    {
        return L"Alt+D";
    }

    if (parts.size() == 1)
    {
        parts.insert(parts.begin(), L"Alt");
    }

    return JoinHotkeyParts(parts);
}

std::wstring FormatHotkeyFromKeyPress(WPARAM virtualKey)
{
    const std::wstring keyName = HotkeyKeyName(virtualKey);
    if (keyName.empty())
    {
        return {};
    }

    std::vector<std::wstring> parts;
    if (GetKeyState(VK_CONTROL) & 0x8000) parts.push_back(L"Ctrl");
    if (GetKeyState(VK_MENU) & 0x8000) parts.push_back(L"Alt");
    if (GetKeyState(VK_SHIFT) & 0x8000) parts.push_back(L"Shift");
    if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) parts.push_back(L"Win");
    if (parts.empty())
    {
        return {};
    }

    parts.push_back(keyName);
    return JoinHotkeyParts(parts);
}

void ResolveHotkey(const std::wstring& hotkey, UINT& modifiers, UINT& key)
{
    const auto hotkeyText = NormalizeHotkeyText(hotkey);
    auto normalized = ToLower(hotkeyText);
    modifiers = 0;
    key = L'D';
    if (normalized.find(L"alt") != std::wstring::npos) modifiers |= MOD_ALT;
    if (normalized.find(L"ctrl") != std::wstring::npos || normalized.find(L"control") != std::wstring::npos) modifiers |= MOD_CONTROL;
    if (normalized.find(L"shift") != std::wstring::npos) modifiers |= MOD_SHIFT;
    if (normalized.find(L"win") != std::wstring::npos || normalized.find(L"windows") != std::wstring::npos) modifiers |= MOD_WIN;
    const auto plus = hotkeyText.find_last_of(L'+');
    wchar_t candidate = plus != std::wstring::npos && plus + 1 < hotkeyText.size()
        ? static_cast<wchar_t>(std::towupper(hotkeyText[plus + 1]))
        : L'D';
    if ((candidate >= L'A' && candidate <= L'Z') || (candidate >= L'0' && candidate <= L'9'))
    {
        key = candidate;
    }
    if (modifiers == 0) modifiers = MOD_ALT;
}

bool RegisterCurrentHotkey()
{
    g_hotkeyRegistered = false;
    g_activeHotkeyId = HotkeyId;
    if (!g_hwnd) return false;
    UINT modifiers = 0;
    UINT key = 0;
    ResolveHotkey(g_settings.hotkey, modifiers, key);
    modifiers |= MOD_NOREPEAT;
    g_hotkeyRegistered = RegisterHotKey(g_hwnd, g_activeHotkeyId, modifiers, key) != FALSE;
    if (!g_hotkeyRegistered)
    {
        g_settingsStatus = L"Hotkey registration failed at startup for " + g_settings.hotkey
            + L" (Windows error " + std::to_wstring(GetLastError()) + L").";
    }
    return g_hotkeyRegistered;
}

void ActivateSearchInput()
{
    const bool gainedFocus = !g_searchInputActive || GetFocus() != g_hwnd;
    if (IsSpotlightMode())
    {
        g_spotlightState.FocusSearch();
        g_selectedFilteredIndex = -1;
    }
    else g_selectedFilteredIndex = -1;
    g_searchInputActive = true;
    if (g_hwnd)
    {
        SetFocus(g_hwnd);
        UpdateImeWindowPosition(g_hwnd);
    }
    if (gainedFocus) g_searchAccessibility.NotifyFocusChanged();
}

void ResetSearchForOpen()
{
    if (!g_settings.resetSearchOnOpen)
    {
        return;
    }

    g_searchInput.Reset(L"");
    g_scrollOffset = 0;
    g_selectedFilteredIndex = -1;
}

std::wstring ReadImeCompositionString(HWND hwnd, DWORD index)
{
    HIMC context = ImmGetContext(hwnd);
    if (!context)
    {
        return {};
    }

    const LONG byteCount = ImmGetCompositionStringW(context, index, nullptr, 0);
    if (byteCount <= 0)
    {
        ImmReleaseContext(hwnd, context);
        return {};
    }

    std::wstring text(static_cast<size_t>(byteCount / sizeof(wchar_t)), L'\0');
    ImmGetCompositionStringW(context, index, text.data(), byteCount);
    ImmReleaseContext(hwnd, context);
    return text;
}

LONG ReadImeCompositionCursor(HWND hwnd)
{
    HIMC context = ImmGetContext(hwnd);
    if (!context) return 0;
    const LONG cursor = ImmGetCompositionStringW(context, GCS_CURSORPOS, nullptr, 0);
    ImmReleaseContext(hwnd, context);
    return std::max<LONG>(0, cursor);
}

void UpdateSearchComposition(HWND hwnd, LPARAM compositionFlags)
{
    ActivateSearchInput();

    if (compositionFlags & GCS_RESULTSTR)
    {
        const std::wstring result = ReadImeCompositionString(hwnd, GCS_RESULTSTR);
        if (!g_searchInput.IsComposing()) g_searchInput.BeginComposition();
        if (g_searchInput.CommitComposition(result))
        {
            g_scrollOffset = 0;
            RebuildFiltered();
        }
        RequestSearchRepaint(hwnd, true);
        g_searchAccessibility.NotifyTextChanged();
        g_searchAccessibility.NotifySelectionChanged();
        return;
    }

    if (compositionFlags & GCS_COMPSTR)
    {
        const auto composition = ReadImeCompositionString(hwnd, GCS_COMPSTR);
        g_searchInput.UpdateComposition(composition, static_cast<size_t>(ReadImeCompositionCursor(hwnd)));
        RebuildFiltered();
        RequestSearchRepaint(hwnd, false);
        g_searchAccessibility.NotifyTextChanged();
        g_searchAccessibility.NotifySelectionChanged();
    }
}

bool IsSpotlightMode()
{
    return ContainsIgnoreCase(g_settings.displayMode, L"Spotlight");
}

bool ApplyDwmRoundedCorners()
{
    if (!g_hwnd) return false;
    const DWORD cornerPreference = IsSpotlightMode() ? DWMWCP_DONOTROUND : DWMWCP_ROUND;
    return SUCCEEDED(DwmSetWindowAttribute(
        g_hwnd,
        DWMWA_WINDOW_CORNER_PREFERENCE,
        &cornerPreference,
        sizeof(cornerPreference)));
}

void SetSpotlightLayeredOpacity(BYTE alpha)
{
    if (!g_hwnd) return;

    LONG_PTR style = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    if (IsSpotlightMode())
    {
        if ((style & WS_EX_LAYERED) == 0)
        {
            SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, style | WS_EX_LAYERED);
        }
        g_spotlightPaintOpacity = SpotlightGlassAlpha > 0
            ? static_cast<BYTE>(std::clamp(static_cast<int>(std::round(alpha * 255.0 / SpotlightGlassAlpha)), 0, 255))
            : alpha;
        if (IsWindowVisible(g_hwnd))
        {
            PaintSpotlightLayeredWindow(false);
        }
        return;
    }

    if (style & WS_EX_LAYERED)
    {
        SetLayeredWindowAttributes(g_hwnd, 0, 255, LWA_ALPHA);
        SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, style & ~WS_EX_LAYERED);
    }
}

bool IsSpotlightBaseLayerPass()
{
    return g_spotlightLayerBasePass;
}

void ApplyGlassBackdrop()
{
    if (!g_hwnd) return;

    const bool spotlight = IsSpotlightMode();
    const bool allowSystemBackdrop = !spotlight && !g_adaptivePolicy.solidSurface;
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto setWindowCompositionAttribute = user32
        ? reinterpret_cast<SetWindowCompositionAttributeFn>(GetProcAddress(user32, "SetWindowCompositionAttribute"))
        : nullptr;
    if (setWindowCompositionAttribute)
    {
        AccentPolicy policy = {};
        policy.accentState = allowSystemBackdrop ? ACCENT_ENABLE_ACRYLICBLURBEHIND : ACCENT_DISABLED;
        policy.accentFlags = allowSystemBackdrop ? 2 : 0;
        policy.gradientColor = allowSystemBackdrop ? 0xC4282520 : 0;
        WindowCompositionAttribData data = {};
        data.attribute = 19;
        data.data = &policy;
        data.dataSize = sizeof(policy);
        setWindowCompositionAttribute(g_hwnd, &data);
    }

    DWM_BLURBEHIND blur = {};
    blur.dwFlags = DWM_BB_ENABLE;
    blur.fEnable = allowSystemBackdrop ? TRUE : FALSE;
    DwmEnableBlurBehindWindow(g_hwnd, &blur);

    const DWORD backdrop = allowSystemBackdrop ? DWMSBT_TRANSIENTWINDOW : DWMSBT_NONE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop, sizeof(backdrop));
    const DWORD borderColor = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_BORDER_COLOR, &borderColor, sizeof(borderColor));
    ApplyDwmRoundedCorners();
    SetSpotlightLayeredOpacity(spotlight && !g_adaptivePolicy.solidSurface ? SpotlightGlassAlpha : 255);
}

void ApplySpotlightWindowRegion(int width, int height)
{
    if (!g_hwnd) return;

    ApplyDwmRoundedCorners();
    // Keep the real window rectangular, then make the glass exterior transparent with a color key.
    SetWindowRgn(g_hwnd, nullptr, TRUE);

    RECT client = { 0, 0, std::max(1, width), std::max(1, height) };
    InvalidateRect(g_hwnd, &client, FALSE);
}


void ReleaseSpotlightBackdrop()
{
    SafeRelease(g_spotlightBackdropD2dBitmap);
    if (g_spotlightBackdrop.dc && g_spotlightBackdrop.oldBitmap)
    {
        SelectObject(g_spotlightBackdrop.dc, g_spotlightBackdrop.oldBitmap);
    }
    if (g_spotlightBackdrop.bitmap) DeleteObject(g_spotlightBackdrop.bitmap);
    if (g_spotlightBackdrop.dc) DeleteDC(g_spotlightBackdrop.dc);
    g_spotlightBackdrop = {};
    g_spotlightLayerDirty = true;
}

RECT DrawSpotlightSelfCaptureMarker(HWND window, COLORREF color, int inset)
{
    RECT screenMarker = {};
    if (!window || !IsWindowVisible(window)) return screenMarker;
    const RECT clientMarker = { inset, inset, inset + 64, inset + 64 };
    HDC dc = GetDC(window);
    if (!dc) return screenMarker;
    HBRUSH brush = CreateSolidBrush(color);
    if (brush)
    {
        FillRect(dc, &clientMarker, brush);
        DeleteObject(brush);
    }
    ReleaseDC(window, dc);
    POINT topLeft = { clientMarker.left, clientMarker.top };
    POINT bottomRight = { clientMarker.right, clientMarker.bottom };
    ClientToScreen(window, &topLeft);
    ClientToScreen(window, &bottomRight);
    return { topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
}

int CountSpotlightSelfCaptureMarkerPixels(
    const RECT& windowRect,
    const RECT& markerRect,
    DWORD expected)
{
    if (!g_spotlightBackdrop.bits) return 0;
    const RECT local = {
        std::max(0L, markerRect.left - windowRect.left),
        std::max(0L, markerRect.top - windowRect.top),
        std::min(static_cast<LONG>(g_spotlightBackdrop.width), markerRect.right - windowRect.left),
        std::min(static_cast<LONG>(g_spotlightBackdrop.height), markerRect.bottom - windowRect.top)
    };
    if (local.right <= local.left || local.bottom <= local.top) return 0;
    const DWORD* pixels = reinterpret_cast<const DWORD*>(g_spotlightBackdrop.bits);
    int count = 0;
    for (LONG y = local.top; y < local.bottom; ++y)
    {
        for (LONG x = local.left; x < local.right; ++x)
        {
            if ((pixels[static_cast<size_t>(y) * g_spotlightBackdrop.width + x] & 0x00FFFFFFu)
                == expected) ++count;
        }
    }
    return count;
}

bool CaptureSpotlightBackdrop(const RECT& windowRect)
{
    ReleaseSpotlightBackdrop();

    const int width = std::max(1, static_cast<int>(windowRect.right - windowRect.left));
    const int height = std::max(1, static_cast<int>(windowRect.bottom - windowRect.top));

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) return false;

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    HDC captureDc = CreateCompatibleDC(screenDc);
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screenDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!captureDc || !bitmap || !bits)
    {
        if (bitmap) DeleteObject(bitmap);
        if (captureDc) DeleteDC(captureDc);
        ReleaseDC(nullptr, screenDc);
        return false;
    }

    HGDIOBJ oldBitmap = SelectObject(captureDc, bitmap);
    const BOOL copied = BitBlt(
        captureDc,
        0,
        0,
        width,
        height,
        screenDc,
        windowRect.left,
        windowRect.top,
        SRCCOPY | CAPTUREBLT);
    ReleaseDC(nullptr, screenDc);

    if (!copied)
    {
        SelectObject(captureDc, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(captureDc);
        return false;
    }

    g_spotlightBackdrop.width = width;
    g_spotlightBackdrop.height = height;
    g_spotlightBackdrop.dc = captureDc;
    g_spotlightBackdrop.bitmap = bitmap;
    g_spotlightBackdrop.oldBitmap = oldBitmap;
    g_spotlightBackdrop.bits = bits;
    if (g_spotlightSelfCaptureEvidence.active)
    {
        g_spotlightSelfCaptureEvidence.captured = true;
        g_spotlightSelfCaptureEvidence.mainMarkerPixels = CountSpotlightSelfCaptureMarkerPixels(
            windowRect,
            g_spotlightSelfCaptureEvidence.mainMarker,
            0x00FF00FFu);
        g_spotlightSelfCaptureEvidence.settingsMarkerPixels = CountSpotlightSelfCaptureMarkerPixels(
            windowRect,
            g_spotlightSelfCaptureEvidence.settingsMarker,
            0x0000FF00u);
    }
    llp::backdrop::Blur(
        reinterpret_cast<std::uint32_t*>(g_spotlightBackdrop.bits), width, height, 12);
    g_spotlightLayerDirty = true;
    return true;
}

UINT DpiForMonitor(HMONITOR monitor)
{
    if (!monitor) return 96;
    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    if (shcore)
    {
        using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
        const auto getDpiForMonitor = reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor"));
        UINT x = 96;
        UINT y = 96;
        const HRESULT result = getDpiForMonitor ? getDpiForMonitor(monitor, 0, &x, &y) : E_NOTIMPL;
        FreeLibrary(shcore);
        if (SUCCEEDED(result) && x > 0) return x;
    }
    return g_windowDpi > 0 ? g_windowDpi : 96;
}

struct TestMonitorLookup
{
    const std::wstring* requestedDevice = nullptr;
    HMONITOR monitor = nullptr;
    MONITORINFOEXW info = {};
};

BOOL CALLBACK FindRequestedTestMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM context)
{
    auto* lookup = reinterpret_cast<TestMonitorLookup*>(context);
    if (!lookup || !lookup->requestedDevice) return FALSE;

    MONITORINFOEXW info = {};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return TRUE;
    if (CompareStringOrdinal(
            info.szDevice, -1, lookup->requestedDevice->c_str(), -1, TRUE) != CSTR_EQUAL)
    {
        return TRUE;
    }

    lookup->monitor = monitor;
    lookup->info = info;
    return FALSE;
}

bool ResolveRequestedTestMonitor(HMONITOR& monitor, MONITORINFOEXW* info = nullptr)
{
    monitor = nullptr;
    if (g_testMonitorDevice.empty()) return false;
    TestMonitorLookup lookup;
    lookup.requestedDevice = &g_testMonitorDevice;
    lookup.info.cbSize = sizeof(lookup.info);
    EnumDisplayMonitors(
        nullptr,
        nullptr,
        FindRequestedTestMonitor,
        reinterpret_cast<LPARAM>(&lookup));
    if (!lookup.monitor) return false;
    monitor = lookup.monitor;
    if (info) *info = lookup.info;
    return true;
}

HMONITOR SpotlightTargetMonitor()
{
    if (!g_testMonitorDevice.empty())
    {
        HMONITOR testMonitor = nullptr;
        if (ResolveRequestedTestMonitor(testMonitor)) return testMonitor;
        AppendStartupLog(L"test-monitor", false, L"Requested monitor is no longer available: " + g_testMonitorDevice);
        if (g_hwnd) ShowWindow(g_hwnd, SW_HIDE);
        PostQuitMessage(2);
        return nullptr;
    }

    HWND foreground = GetForegroundWindow();
    const bool foregroundUsable = foreground
        && foreground != g_hwnd
        && foreground != g_settingsHwnd
        && IsWindow(foreground);
    HMONITOR foregroundMonitor = foregroundUsable
        ? MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL)
        : nullptr;

    POINT cursor = {};
    const bool cursorAvailable = GetCursorPos(&cursor) != FALSE;
    HMONITOR cursorMonitor = cursorAvailable
        ? MonitorFromPoint(cursor, MONITOR_DEFAULTTONULL)
        : nullptr;

    if (cursorMonitor != nullptr)
    {
        g_lastMonitorSource = llp::adaptive::MonitorSource::Cursor;
        return cursorMonitor;
    }
    if (foregroundMonitor != nullptr)
    {
        g_lastMonitorSource = llp::adaptive::MonitorSource::Foreground;
        return foregroundMonitor;
    }
    g_lastMonitorSource = llp::adaptive::MonitorSource::Primary;
    return MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
}

void PositionWindow()
{
    const bool spotlight = IsSpotlightMode();
    if (spotlight)
    {
        const HMONITOR monitor = SpotlightTargetMonitor();
        MONITORINFO info = {};
        info.cbSize = sizeof(info);
        if (!monitor || !GetMonitorInfoW(monitor, &info))
        {
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &info.rcWork, 0);
        }
        const RECT work = info.rcWork;
        const UINT targetDpi = g_testDpiOverride > 0 ? g_testDpiOverride : DpiForMonitor(monitor);
        if (targetDpi != g_windowDpi)
        {
            g_windowDpi = targetDpi;
            ResetScaleSensitiveResources();
        }
        const int workWidth = static_cast<int>(work.right - work.left);
        const int workHeight = static_cast<int>(work.bottom - work.top);
        const int width = std::clamp(ScaleDip(g_settings.spotlightWidth), std::min(ScaleDip(520), workWidth), workWidth);
        const int height = std::clamp(ScaleDip(g_settings.spotlightHeight), std::min(ScaleDip(420), workHeight), workHeight);
        ApplySpotlightWindowRegion(width, height);
        const int centerX = work.left + (workWidth - width) / 2;
        const int centerY = work.top + (workHeight - height) / 2;
        int targetX = centerX;
        int targetY = centerY;
        const int edgeMargin = ScaleDip(24);
        const int belowGap = ScaleDip(18);
        const int minX = work.left + edgeMargin;
        const int maxX = work.right - width - edgeMargin;
        const int minY = work.top + edgeMargin;
        const int maxY = work.bottom - height - edgeMargin;
        POINT cursor = {};
        if (g_settings.spotlightMouseBiasPercent > 0 && GetCursorPos(&cursor) != FALSE)
        {
            const double bias = std::clamp(g_settings.spotlightMouseBiasPercent, 0, 100) / 100.0;
            const double dx = static_cast<double>(cursor.x) - (work.left + workWidth * 0.5);
            targetX = centerX + static_cast<int>(std::lround(dx * bias));
            // Place search bar directly below cursor whenever possible, clamped safely inside work area.
            targetY = cursor.y + belowGap;
        }
        const int finalX = minX <= maxX ? std::clamp(targetX, minX, maxX) : centerX;
        const int finalY = minY <= maxY ? std::clamp(targetY, minY, maxY) : centerY;
        SetWindowPos(
            g_hwnd,
            HWND_TOPMOST,
            finalX,
            finalY,
            width,
            height,
            SWP_NOACTIVATE);
        ApplyGlassBackdrop();
    }
    else
    {
        if (!g_testMonitorDevice.empty())
        {
            HMONITOR monitor = nullptr;
            MONITORINFOEXW info = {};
            if (!ResolveRequestedTestMonitor(monitor, &info))
            {
                AppendStartupLog(L"test-monitor", false, L"Requested monitor is no longer available: " + g_testMonitorDevice);
                ShowWindow(g_hwnd, SW_HIDE);
                PostQuitMessage(2);
                return;
            }
            const RECT bounds = info.rcMonitor;
            const UINT targetDpi = g_testDpiOverride > 0 ? g_testDpiOverride : DpiForMonitor(monitor);
            if (targetDpi != g_windowDpi)
            {
                g_windowDpi = targetDpi;
                ResetScaleSensitiveResources();
            }
            const int width = bounds.right - bounds.left;
            const int height = bounds.bottom - bounds.top;
            ApplySpotlightWindowRegion(width, height);
            SetWindowPos(g_hwnd, HWND_TOPMOST, bounds.left, bounds.top, width, height, SWP_NOACTIVATE);
            return;
        }
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        const UINT nextDpi = g_testDpiOverride > 0
            ? g_testDpiOverride
            : (getDpiForWindow && g_hwnd ? getDpiForWindow(g_hwnd) : 96);
        if (g_testDpiOverride == 0 && nextDpi > 0 && nextDpi != g_windowDpi)
        {
            g_windowDpi = nextDpi;
            ResetScaleSensitiveResources();
        }
        const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        ApplySpotlightWindowRegion(width, height);
        SetWindowPos(
            g_hwnd,
            HWND_TOPMOST,
            GetSystemMetrics(SM_XVIRTUALSCREEN),
            GetSystemMetrics(SM_YVIRTUALSCREEN),
            width,
            height,
            SWP_NOACTIVATE);
        ApplyGlassBackdrop();
    }
}

void PrewarmNativeUiForShow()
{
    InitializeDirectRenderer();
    if (!g_hwnd || g_filtered.empty()) return;

    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const int preloadTop = g_scrollOffset + ContentClipTop() - TileSize();
    const int preloadBottom = g_scrollOffset + client.bottom + TileSize();
    int loaded = 0;
    const int preloadLimit = std::max(48, CalculateColumnCount(client) * 5);
    for (const auto& hit : BuildContentHitTiles())
    {
        if (hit.itemIndex < 0 || hit.itemIndex >= static_cast<int>(g_filtered.size())) continue;
        if (hit.bounds.bottom < preloadTop || hit.bounds.top > preloadBottom) continue;
        QueueItemIcon(g_items[g_filtered[hit.itemIndex]]);
        loaded++;
        if (loaded >= preloadLimit) break;
    }
}

llp::material::FailureReason MaterialForcedFailureFromCommandLine()
{
    if (CompareStringOrdinal(
            LLP_BUILD_CHANNEL_WIDE, -1, L"development", -1, TRUE) != CSTR_EQUAL)
    {
        return llp::material::FailureReason::None;
    }
    const std::wstring value = CommandLineValue(L"--material-force-failure");
    if (CompareStringOrdinal(value.c_str(), -1, L"initialization", -1, TRUE) == CSTR_EQUAL)
    {
        return llp::material::FailureReason::CompositionUnavailable;
    }
    if (CompareStringOrdinal(value.c_str(), -1, L"duplication", -1, TRUE) == CSTR_EQUAL)
    {
        return llp::material::FailureReason::DuplicationUnavailable;
    }
    if (CompareStringOrdinal(value.c_str(), -1, L"access-lost", -1, TRUE) == CSTR_EQUAL)
    {
        return llp::material::FailureReason::AccessLost;
    }
    return llp::material::FailureReason::None;
}

llp::material::ShowRequest CurrentMaterialShowRequest(std::uint64_t requiredSceneGeneration)
{
    llp::material::ShowRequest request;
    RECT windowRect = {};
    GetWindowRect(g_hwnd, &windowRect);
    request.window = g_hwnd;
    request.monitor = g_testMonitorDevice.empty()
        ? MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST)
        : SpotlightTargetMonitor();
    request.windowDesktop = {
        windowRect.left, windowRect.top, windowRect.right, windowRect.bottom
    };
    request.dpi = static_cast<int>(g_windowDpi);
    request.policy = g_adaptivePolicy;
    request.developmentEvidence = SpotlightOwnershipProbeEnabled();
    llp::geometry::MetricsRequest captureMetrics;
    captureMetrics.dpi = request.dpi;
    captureMetrics.textScalePercent = 225;
    captureMetrics.tileSizeDip = 72 + 72; // Largest supported icon + tile chrome.
    captureMetrics.spotlight = true;
    request.maximumChildSizePx = llp::geometry::BuildSceneMetrics(captureMetrics).tileSizePx;
    request.forcedFailure = MaterialForcedFailureFromCommandLine();
    request.statusMessage = WmMaterialRendererStatus;
    request.activation = ++g_materialActivation;
    request.requiredSceneGeneration = requiredSceneGeneration;
    request.developmentStoppingBarrier = SpotlightHideSceneRaceProbeEnabled()
        || !SpotlightLatestHideRaceProbeMode().empty()
        || SpotlightTransparentTransitionFailureProbeEnabled();
    request.developmentComposeLifetimeProbe = SpotlightComposeHideLifetimeProbeEnabled();
    g_requestedMaterialActivation = request.activation;
    g_requestedMaterialSceneGeneration = requiredSceneGeneration;
    return request;
}

void RebuildVisibleMaterialRenderer()
{
    if (!g_hwnd || !IsSpotlightMode() || !IsWindowVisible(g_hwnd)) return;
    if (g_materialRenderer.SnapshotDiagnostics().state
        == llp::material::LifecycleState::FrozenEvidence) return;
    g_spotlightFallbackRestorePending = false;
    g_spotlightFallbackRestoreActivation = 0;
    RECT client = {};
    std::shared_ptr<const llp::material::SceneSnapshot> scene;
    if (GetClientRect(g_hwnd, &client))
    {
        scene = BuildMaterialSceneSnapshot(client);
        g_materialRenderer.Submit(scene);
    }
    PaintSpotlightLayeredWindow(g_spotlightLayerDirty);
    g_materialRenderer.Rebuild(CurrentMaterialShowRequest(scene ? scene->generation : 0));
    if (g_spotlightFlowProbe.active) WriteSpotlightFlowReadyState();
}

void RebuildMaterialAfterDesktopEnvironmentChange(HWND hwnd, bool reposition)
{
    if (auto* state = reinterpret_cast<MaterialProbeHostState*>(
            GetPropW(hwnd, MaterialProbeProperty)); state && state->renderer)
    {
        if (reposition) PositionWindow();
        RECT windowRect = {};
        GetWindowRect(hwnd, &windowRect);
        state->request.monitor = g_testMonitorDevice.empty()
            ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
            : SpotlightTargetMonitor();
        state->request.windowDesktop = {
            windowRect.left, windowRect.top, windowRect.right, windowRect.bottom };
        state->request.dpi = static_cast<int>(g_windowDpi);
        state->request.policy = g_adaptivePolicy;
        state->request.forcedFailure = llp::material::FailureReason::None;
        state->request.developmentRecoverAfterAccessLoss = false;
        state->request.developmentFailAccessLossRebuild = false;
        state->renderer->Rebuild(state->request);
        return;
    }
    if (!IsWindowVisible(hwnd)) return;
    if (reposition) PositionWindow();
    if (IsSpotlightMode()) RebuildVisibleMaterialRenderer();
    RequestSearchRepaint(hwnd, true);
}

void CALLBACK DesktopSwitchWinEvent(
    HWINEVENTHOOK,
    DWORD event,
    HWND,
    LONG,
    LONG,
    DWORD,
    DWORD)
{
    if (event == EVENT_SYSTEM_DESKTOPSWITCH && g_hwnd)
    {
        PostMessageW(g_hwnd, WmDesktopSwitch, 0, 0);
    }
}

void ShowSpotlightImmediately()
{
    if (!g_hwnd) return;
    if (!g_motionTimeline.IsActive(MotionNowMs()))
    {
        SetSpotlightLayeredOpacity(g_adaptivePolicy.solidSurface ? 255 : SpotlightGlassAlpha);
    }
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

void HideSpotlightImmediately()
{
    if (!g_hwnd || !IsWindowVisible(g_hwnd))
    {
        return;
    }

    ShowWindow(g_hwnd, SW_HIDE);
    SetSpotlightLayeredOpacity(g_adaptivePolicy.solidSurface ? 255 : SpotlightGlassAlpha);
}

double MotionNowMs()
{
    static const double frequency = []() {
        LARGE_INTEGER value = {};
        return QueryPerformanceFrequency(&value) && value.QuadPart > 0
            ? static_cast<double>(value.QuadPart)
            : 1000.0;
    }();
    LARGE_INTEGER counter = {};
    if (!QueryPerformanceCounter(&counter))
    {
        return static_cast<double>(GetTickCount64());
    }
    return static_cast<double>(counter.QuadPart) * 1000.0 / frequency;
}

void StartMotionTimer()
{
    if (g_hwnd) SetTimer(g_hwnd, MotionTimerId, 16, nullptr);
}

void StopMotionTimer()
{
    if (g_hwnd) KillTimer(g_hwnd, MotionTimerId);
}

void FinishHideNativeUi()
{
    if (!g_hwnd) return;
    StopMotionTimer();
    g_motionFrame = g_motionTimeline.Sample(MotionNowMs());
    if (IsSpotlightMode())
    {
        g_hiddenFootprintNeedsPostRendererTrim = true;
        g_materialRenderer.Hide();
        HideSpotlightImmediately();
    }
    else
    {
        ShowWindow(g_hwnd, SW_HIDE);
    }
    TrimHiddenFootprint();
    g_motionTimeline.Reset(false, MotionNowMs());
    g_spotlightLighting = {};
    g_motionFocusInitialized = false;
}

llp::material::MotionVisual MaterialMotionVisual(const llp::motion::Frame& frame)
{
    llp::material::MotionVisual visual;
    visual.opacity = static_cast<float>(frame.opacity);
    visual.offsetY = static_cast<float>(
        frame.offsetYDip * static_cast<double>(std::max<UINT>(1, g_windowDpi)) / 96.0);
    visual.overlayOpacity = static_cast<float>(frame.overlayOpacity);
    visual.contentOpacity = 1.0f;
    return visual;
}

void UpdateSpotlightLighting(HWND window, POINT point, bool hasPointer, bool pressed)
{
    // Pointer position is event-driven. The held optical channel shares the
    // existing finite motion ticks and never starts a hidden/settled timer.
    if (!IsSpotlightMode() || !IsWindowVisible(window)
        || !g_motionTimeline.TargetVisible()
        || g_adaptivePolicy.solidSurface || g_adaptivePolicy.reducedMotion) return;
    const double now = MotionNowMs();
    g_spotlightLighting.pointerX = static_cast<float>(point.x);
    g_spotlightLighting.pointerY = static_cast<float>(point.y);
    g_spotlightLighting.hasPointer = hasPointer;
    g_motionTimeline.SetOpticalPress(hasPointer && pressed, now);
    g_spotlightLighting.interactionStrength = static_cast<float>(g_motionTimeline.Sample(now).opticalPress);
    g_materialRenderer.SetLighting(g_spotlightLighting);
    if (g_motionTimeline.IsActive(now)) StartMotionTimer();
}

void ApplyMotionFrame(bool forcePaint)
{
    if (!g_hwnd) return;
    const double now = MotionNowMs();
    const double previousPress = g_motionFrame.press;
    g_motionFrame = g_motionTimeline.Sample(now);

    if (IsSpotlightMode())
    {
        const auto visual = MaterialMotionVisual(g_motionFrame);

        const auto diagnostics = g_materialRenderer.SnapshotDiagnostics();
        const bool rendererOwnsMotion = diagnostics.path == llp::material::RenderPath::HighFidelity
            || diagnostics.state == llp::material::LifecycleState::Starting;
        if (rendererOwnsMotion)
        {
            g_materialRenderer.SetMotion(visual);
            // Pointer events can publish an intermediate strength before the
            // first motion tick. Compare the latest submitted value so closing
            // in that interval still sends zero, even if the last frame was zero.
            if (g_spotlightLighting.interactionStrength != static_cast<float>(g_motionFrame.opticalPress))
            {
                g_spotlightLighting.interactionStrength = static_cast<float>(g_motionFrame.opticalPress);
                g_materialRenderer.SetLighting(g_spotlightLighting);
            }
        }
        else if (IsWindowVisible(g_hwnd))
        {
            const BYTE baseAlpha = g_adaptivePolicy.solidSurface ? 255 : SpotlightGlassAlpha;
            const BYTE alpha = static_cast<BYTE>(std::clamp(
                static_cast<int>(std::lround(static_cast<double>(baseAlpha) * g_motionFrame.opacity)),
                0,
                255));
            // Do not synchronously rebuild the full layered bitmap on the
            // opening call.  The input contract is "visible and focusable"
            // first; the 16 ms motion tick presents the first composed frame.
            // This keeps fallback startup bounded without dropping the fade.
            if (forcePaint && g_motionFrame.active && g_motionFrame.targetVisible)
            {
                g_spotlightLayerDirty = true;
                InvalidateRect(g_hwnd, nullptr, FALSE);
            }
            else
            {
                // Opacity is a layered-window blend property, not new pixels.
                // SetSpotlightLayeredOpacity presents the retained bitmap and
                // repaints it only when dirty. Press feedback changes pixels;
                // normal scene/focus changes already mark the layer dirty.
                if ((forcePaint && g_motionFrame.targetVisible)
                    || previousPress != g_motionFrame.press)
                {
                    g_spotlightLayerDirty = true;
                }
                SetSpotlightLayeredOpacity(alpha);
            }
        }
    }

    if (IsWindowVisible(g_hwnd)
        && (!IsSpotlightMode() ? (forcePaint || g_motionFrame.active)
            : (forcePaint && g_motionFrame.targetVisible)))
    {
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }

    if (g_motionFrame.active)
    {
        StartMotionTimer();
    }
    else if (!g_motionFrame.targetVisible && IsWindowVisible(g_hwnd))
    {
        FinishHideNativeUi();
    }
    else
    {
        StopMotionTimer();
    }
}

void ShowNativeUi()
{
    if (HWND fg = GetForegroundWindow())
    {
        DWORD fgPid = 0;
        GetWindowThreadProcessId(fg, &fgPid);
        if (fgPid != 0 && fgPid != GetCurrentProcessId()) g_lastExternalForegroundHwnd = fg;
    }
    const double now = MotionNowMs();
    const bool measureOpen = g_spotlightFlowProbe.active && IsSpotlightMode();
    SpotlightOpenTiming timing;
    double phaseStarted = measureOpen ? now : 0;
    const auto recordPhase = [&](double& value) {
        if (!measureOpen) return;
        const double completed = MotionNowMs();
        value = completed - phaseStarted;
        phaseStarted = completed;
    };
    g_motionTimeline.SetReducedMotion(g_adaptivePolicy.reducedMotion);
    if (IsSpotlightMode() && IsWindowVisible(g_hwnd))
    {
        // A second Alt+D reverses the in-flight close from its current frame;
        // it never queues a stale open behind the close animation.
        if (g_motionTimeline.IsClosing(now))
        {
            g_motionTimeline.SetVisible(true, now);
            // Reopening during the close window keeps the current query so a
            // rapid Alt+D cannot lose text, while restoring the normal search
            // focus contract for the new activation.
            g_spotlightState.Open();
            RebuildFiltered();
            g_searchInputActive = true;
            ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
            SetForegroundWindow(g_hwnd);
            ActivateSearchInput();
            ApplyMotionFrame(true);
            return;
        }
        if (g_motionTimeline.TargetVisible())
        {
            ActivateSearchInput();
            return;
        }
    }

    g_spotlightFallbackRestorePending = false;
    g_spotlightFallbackRestoreActivation = 0;
    if (!g_catalogRefreshPending)
    {
        const DWORD probeDelay = g_catalogBrokerProbe.active && g_catalogBrokerProbe.stage == 1
            ? g_catalogBrokerProbe.delayMilliseconds
            : 0;
        RequestCatalogRefresh(probeDelay);
    }
    if (IsSpotlightMode()) g_spotlightState.Open();
    else
    {
        g_launchpadState.Open();
        ResetDragState();
        ClearAllSelection();
    }
    ResetSearchForOpen();
    RebuildFiltered();
    PositionWindow();
    recordPhase(timing.catalogLayoutMs);
    if (IsSpotlightMode())
    {
        g_motionTimeline.Reset(false, now);
        g_spotlightLighting = {};
        g_motionTimeline.SetVisible(true, now);
        g_motionTimeline.SetFocus(true, now);
        g_motionFocusInitialized = true;
        g_motionFocusArea = llp::interaction::FocusArea::Search;
        SetSpotlightLayeredOpacity(0);
        RECT windowRect = {};
        GetWindowRect(g_hwnd, &windowRect);
        if (!g_adaptivePolicy.solidSurface) CaptureSpotlightBackdrop(windowRect);
        else ReleaseSpotlightBackdrop();
        recordPhase(timing.backdropMs);
        RECT client = {};
        GetClientRect(g_hwnd, &client);
        auto scene = BuildMaterialSceneSnapshot(client);
        recordPhase(timing.sceneSnapshotMs);
        PaintSpotlightLayeredWindow(true);
        recordPhase(timing.directPaintMs);
        g_materialRenderer.Submit(scene);
        // Publish the first motion sample atomically with Show, before the
        // renderer thread can create and commit an opaque default tree.
        g_materialRenderer.Show(CurrentMaterialShowRequest(scene->generation),
            MaterialMotionVisual(g_motionTimeline.Sample(MotionNowMs())));
        recordPhase(timing.rendererDispatchMs);
    }
    else
    {
        g_motionTimeline.Reset(true, now);
        ReleaseSpotlightBackdrop();
    }
    g_searchInputActive = true;
    PrewarmNativeUiForShow();
    if (IsSpotlightMode())
    {
        ShowSpotlightImmediately();
    }
    else
    {
        SetSpotlightLayeredOpacity(255);
        ShowWindow(g_hwnd, SW_SHOW);
    }
    SetForegroundWindow(g_hwnd);
    ActivateSearchInput();
    ApplyMotionFrame(true);
    InvalidateRect(g_hwnd, nullptr, TRUE);
    if (measureOpen)
    {
        recordPhase(timing.focusMs);
        timing.totalMs = MotionNowMs() - now;
        g_spotlightFlowProbe.lastOpenTiming = timing;
        ++g_spotlightFlowProbe.openTimingCount;
    }
    if (g_spotlightFlowProbe.active) WriteSpotlightFlowReadyState();
    if (g_catalogBrokerProbe.active
        && g_catalogBrokerProbe.stage == 1
        && g_catalogBrokerProbe.inputPostedTick == 0)
    {
        g_catalogBrokerProbe.inputPostedTick = GetTickCount64();
        PostMessageW(g_hwnd, WM_CHAR, L'x', 0);
    }
}

void HideNativeUi()
{
    const double now = MotionNowMs();
    g_motionTimeline.SetReducedMotion(g_adaptivePolicy.reducedMotion);
    if (!g_hwnd || !IsWindowVisible(g_hwnd))
    {
        FinishHideNativeUi();
        return;
    }

    g_spotlightFallbackRestorePending = false;
    g_spotlightFallbackRestoreActivation = 0;
    g_searchInputActive = false;
    g_searchInput.CancelComposition();
    g_searchPointerSelecting = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    if (IsSpotlightMode())
    {
        g_motionTimeline.SetVisible(false, now);
        ApplyMotionFrame(true);
    }
    else
    {
        FinishHideNativeUi();
    }
}

void ToggleNativeUi()
{
    if (IsWindowVisible(g_hwnd) && g_motionTimeline.TargetVisible())
    {
        HideNativeUi();
    }
    else
    {
        ShowNativeUi();
    }
}

void LaunchItemAtFilteredIndex(int filteredIndex)
{
    if (filteredIndex < 0 || filteredIndex >= static_cast<int>(g_filtered.size())) return;
    auto& item = g_items[g_filtered[filteredIndex]];
    if (item.stableId.rfind(L"window:", 0) == 0)
    {
        const size_t wi = static_cast<size_t>(std::wcstoul(item.stableId.c_str() + 7, nullptr, 10));
        if (wi < g_activeWindowMatches.size())
        {
            HWND target = g_activeWindowMatches[wi].hwnd;
            HideNativeUi();
            llp::hotwords::ActivateWindow(target);
        }
        return;
    }
    if (item.stableId.rfind(L"calc:", 0) == 0)
    {
        llp::hotwords::CopyTextToClipboard(g_hwnd, item.stableId.substr(5));
        HideNativeUi();
        return;
    }
    if (item.stableId.rfind(L"hotword:", 0) == 0)
    {
        const size_t idx = static_cast<size_t>(std::wcstoul(item.stableId.c_str() + 8, nullptr, 10));
        if (idx < g_activeHotwordMatches.size())
        {
            const auto matchCopy = g_activeHotwordMatches[idx];
            HideNativeUi();
            std::wstring statusOut;
            bool openSettings = false;
            bool openStats = false;
            llp::hotwords::ExecuteHotword(matchCopy, g_hwnd, statusOut, openSettings, openStats, g_lastExternalForegroundHwnd);
            g_settingsStatus = statusOut;
            if (openStats)
            {
                g_settings.lastSettingsPage = 5;
                ShowSettingsWindow();
            }
            else if (openSettings)
            {
                g_settings.lastSettingsPage = 0;
                ShowSettingsWindow();
            }
        }
        return;
    }
    if (g_shellBroker.RequestLaunch(item.sourcePath) != 0)
    {
        if (g_spotlightFlowProbe.active) g_spotlightFlowProbe.requestedPaths.push_back(item.sourcePath);
        if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.requestedPaths.push_back(item.sourcePath);
        HideNativeUi();
    }
    else MessageBoxW(g_hwnd, L"The Shell broker is unavailable; the item was not launched.", L"LightLaunchpad launch", MB_ICONWARNING | MB_OK);
}

bool HasExceededDragThreshold(POINT point)
{
    return std::abs(point.x - g_dragStart.x) >= GetSystemMetrics(SM_CXDRAG)
        || std::abs(point.y - g_dragStart.y) >= GetSystemMetrics(SM_CYDRAG);
}

struct RegionDropCandidate
{
    RECT bounds;
    const LaunchItem* item = nullptr;
};

DropTarget InsertionOrderFromRegionHits(const std::wstring& regionId, POINT point)
{
    std::vector<RegionDropCandidate> candidates;
    for (const auto& hit : g_hits)
    {
        if (hit.itemIndex < 0 || hit.itemIndex >= static_cast<int>(g_filtered.size())) continue;
        const auto& item = g_items[g_filtered[hit.itemIndex]];
        if (CompareStringOrdinal(item.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) != CSTR_EQUAL) continue;
        if (ContainsPath(g_dragSourcePaths, item.sourcePath)) continue;
        candidates.push_back({ hit.bounds, &item });
    }

    if (candidates.empty())
    {
        return { regionId, CountItemsInRegion(regionId, g_dragSourcePaths), true };
    }

    std::sort(candidates.begin(), candidates.end(), [](const RegionDropCandidate& left, const RegionDropCandidate& right) {
        const int leftMid = left.bounds.top + (left.bounds.bottom - left.bounds.top) / 2;
        const int rightMid = right.bounds.top + (right.bounds.bottom - right.bounds.top) / 2;
        if (std::abs(leftMid - rightMid) > 8) return leftMid < rightMid;
        return left.bounds.left < right.bounds.left;
    });

    const int rowSlack = std::max(8, TileGap() / 2);
    int lastSameRow = -1;
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i)
    {
        const auto& candidate = candidates[i];
        if (point.y < candidate.bounds.top - rowSlack)
        {
            if (lastSameRow >= 0)
            {
                return {
                    regionId,
                    InsertionOrderForTargetItem(*candidates[lastSameRow].item, true, g_dragSourcePaths),
                    true
                };
            }

            return {
                regionId,
                InsertionOrderForTargetItem(*candidate.item, false, g_dragSourcePaths),
                true
            };
        }

        const bool sameRow = point.y >= candidate.bounds.top - rowSlack
            && point.y <= candidate.bounds.bottom + rowSlack;
        if (sameRow)
        {
            lastSameRow = i;
            const int midpoint = candidate.bounds.left + (candidate.bounds.right - candidate.bounds.left) / 2;
            if (point.x < midpoint)
            {
                return {
                    regionId,
                    InsertionOrderForTargetItem(*candidate.item, false, g_dragSourcePaths),
                    true
                };
            }
        }
    }

    return {
        regionId,
        InsertionOrderForTargetItem(*candidates.back().item, true, g_dragSourcePaths),
        true
    };
}

DropTarget FindDropTargetWithinRegion(const std::wstring& regionId, POINT point)
{
    return InsertionOrderFromRegionHits(regionId, point);
}

DropTarget FindDropTarget(POINT point)
{
    if (!SearchDisplayText().empty()) return {};

    for (const auto& hit : g_hits)
    {
        if (!PtInRect(&hit.bounds, point)) continue;
        if (hit.itemIndex < 0 || hit.itemIndex >= static_cast<int>(g_filtered.size())) continue;
        const auto& item = g_items[g_filtered[hit.itemIndex]];
        const int midpoint = hit.bounds.left + (hit.bounds.right - hit.bounds.left) / 2;
        return { item.regionId, InsertionOrderForTargetItem(item, point.x >= midpoint, g_dragSourcePaths), true };
    }

    for (const auto& regionHit : g_regionHits)
    {
        if (PtInRect(&regionHit.bounds, point))
        {
            return FindDropTargetWithinRegion(regionHit.regionId, point);
        }
    }

    if (!g_regionHits.empty())
    {
        const auto* target = &g_regionHits.front();
        for (const auto& regionHit : g_regionHits)
        {
            if (point.y >= regionHit.bounds.top)
            {
                target = &regionHit;
            }
        }
        return FindDropTargetWithinRegion(target->regionId, point);
    }

    return {};
}

bool SameDropTarget(const DropTarget& left, const DropTarget& right)
{
    if (left.valid != right.valid) return false;
    if (!left.valid) return true;
    return left.order == right.order
        && CompareStringOrdinal(left.regionId.c_str(), -1, right.regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
}

void UpdateStableDropTarget(POINT point)
{
    const DropTarget candidate = FindDropTarget(point);
    if (!g_dropTarget.valid || SameDropTarget(candidate, g_dropTarget))
    {
        g_dropTarget = candidate;
        g_pendingDropTarget = {};
        g_pendingDropTargetSince = 0;
        return;
    }

    const DWORD now = GetTickCount();
    if (!SameDropTarget(candidate, g_pendingDropTarget))
    {
        g_pendingDropTarget = candidate;
        g_pendingDropTargetSince = now;
        return;
    }

    if (now - g_pendingDropTargetSince >= DragTargetSettleMs)
    {
        g_dropTarget = candidate;
        g_pendingDropTarget = {};
        g_pendingDropTargetSince = 0;
    }
}

RegionDropTarget FindRegionDropTarget(POINT point)
{
    for (const auto& regionHit : g_regionHits)
    {
        if (!PtInRect(&regionHit.bounds, point)) continue;
        const int midpoint = regionHit.headerBounds.top + (regionHit.headerBounds.bottom - regionHit.headerBounds.top) / 2;
        return { regionHit.regionId, point.y >= midpoint, true };
    }

    if (!g_regionHits.empty())
    {
        const auto* target = &g_regionHits.front();
        for (const auto& regionHit : g_regionHits)
        {
            if (point.y >= regionHit.bounds.top)
            {
                target = &regionHit;
            }
        }
        return { target->regionId, true, true };
    }

    return {};
}

void ResetDragState()
{
    g_mouseDown = false;
    g_pressedFilteredIndex = -1;
    g_dragActive = false;
    g_dragMode = DragMode::None;
    g_dragFilteredIndex = -1;
    g_pendingRegionDragId.clear();
    g_regionDragId.clear();
    g_dragSourcePaths.clear();
    g_dropTarget = {};
    g_pendingDropTarget = {};
    g_pendingDropTargetSince = 0;
    g_regionDropTarget = {};
    g_dragVisualOffsets.clear();
}

void SetLaunchpadEditing(bool editing)
{
    if (IsSpotlightMode()) return;
    const bool changed = g_launchpadState.IsEditing() != editing;
    KillTimer(g_hwnd, DragAnimationTimerId);
    if (g_selectionBoxActive)
    {
        g_selectionBoxActive = false;
        if (GetCapture() == g_hwnd) ReleaseCapture();
    }
    ResetDragState();
    ClearAllSelection();
    if (editing) g_launchpadState.EnterEdit();
    else g_launchpadState.ExitEdit();
    if (changed && g_launchpadFlowProbe.active) g_launchpadFlowProbe.modeTransitions++;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void BeginDrag(HWND hwnd, POINT point)
{
    if (!g_launchpadState.AllowsItemDrag()) return;
    if (g_dragFilteredIndex < 0 || g_dragFilteredIndex >= static_cast<int>(g_filtered.size())) return;
    if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.itemDragBegins++;
    g_dragActive = true;
    g_dragMode = DragMode::Items;
    g_dragCurrent = point;
    g_dragSourcePaths = ResolveDragSourcePaths(g_items[g_filtered[g_dragFilteredIndex]]);
    g_dropTarget = FindDropTarget(point);
    g_pendingDropTarget = {};
    g_pendingDropTargetSince = 0;
    g_dragVisualOffsets.clear();
    SetTimer(hwnd, DragAnimationTimerId, 16, nullptr);
    SetCapture(hwnd);
}

void BeginRegionDrag(HWND hwnd, POINT point)
{
    if (!g_launchpadState.AllowsRegionDrag()) return;
    if (g_pendingRegionDragId.empty()) return;
    if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.regionDragBegins++;
    g_dragActive = true;
    g_dragMode = DragMode::Region;
    g_dragCurrent = point;
    g_regionDragId = g_pendingRegionDragId;
    g_regionDropTarget = FindRegionDropTarget(point);
    SetTimer(hwnd, DragAnimationTimerId, 16, nullptr);
    SetCapture(hwnd);
}

void UpdateDrag(POINT point)
{
    if (!g_dragActive) return;
    g_dragCurrent = point;
    if (g_dragMode == DragMode::Region)
    {
        g_regionDropTarget = FindRegionDropTarget(point);
    }
    else
    {
        UpdateStableDropTarget(point);
    }
}

void CompleteDrag(HWND hwnd)
{
    const std::vector<std::wstring> movedPaths = g_dragSourcePaths;
    if (g_dragActive && g_dropTarget.valid && !g_dragSourcePaths.empty())
    {
        MoveItemsToTarget(g_dragSourcePaths, g_dropTarget);
        SortItems();
        SaveLayout();
        RebuildFiltered();
        g_selectedSourcePaths = movedPaths;
        g_selectedRegionIds.clear();
        g_selectedFilteredIndex = -1;
        for (int i = 0; i < static_cast<int>(g_filtered.size()); ++i)
        {
            if (ContainsPath(movedPaths, g_items[g_filtered[i]].sourcePath))
            {
                g_selectedFilteredIndex = i;
                break;
            }
        }
    }

    KillTimer(hwnd, DragAnimationTimerId);
    if (GetCapture() == hwnd)
    {
        ReleaseCapture();
    }
    ResetDragState();
    InvalidateRect(hwnd, nullptr, TRUE);
}

void CompleteRegionDrag(HWND hwnd)
{
    if (g_dragActive && g_regionDropTarget.valid && !g_regionDragId.empty())
    {
        MoveRegionToTarget(g_regionDragId, g_regionDropTarget);
        SortItems();
        SaveLayout();
        RebuildFiltered();
    }

    KillTimer(hwnd, DragAnimationTimerId);
    if (GetCapture() == hwnd)
    {
        ReleaseCapture();
    }
    ResetDragState();
    InvalidateRect(hwnd, nullptr, TRUE);
}

void CancelDrag(HWND hwnd)
{
    KillTimer(hwnd, DragAnimationTimerId);
    if (GetCapture() == hwnd)
    {
        ReleaseCapture();
    }
    ResetDragState();
    InvalidateRect(hwnd, nullptr, FALSE);
}

bool ShouldUseDragAvoidancePreview()
{
    return g_dragActive
        && g_dragMode == DragMode::Items
        && g_dropTarget.valid
        && SearchDisplayText().empty()
        && !g_dragSourcePaths.empty();
}

bool ShouldTrackDragAvoidancePreview()
{
    return g_dragActive
        && g_dragMode == DragMode::Items
        && SearchDisplayText().empty()
        && !g_dragSourcePaths.empty();
}

bool ShouldHideTileForDragPreview(const LaunchItem& item)
{
    return ShouldUseDragAvoidancePreview() && ContainsPath(g_dragSourcePaths, item.sourcePath);
}

int ItemSlotInRegion(const LaunchItem& item)
{
    int slot = 0;
    for (const auto& candidate : g_items)
    {
        if (CompareStringOrdinal(candidate.regionId.c_str(), -1, item.regionId.c_str(), -1, TRUE) != CSTR_EQUAL) continue;
        if (candidate.order < item.order)
        {
            slot++;
        }
    }
    return slot;
}

int CountNonDraggedItemsBefore(const std::wstring& regionId, int order)
{
    int count = 0;
    for (const auto& item : g_items)
    {
        if (CompareStringOrdinal(item.regionId.c_str(), -1, regionId.c_str(), -1, TRUE) != CSTR_EQUAL) continue;
        if (ContainsPath(g_dragSourcePaths, item.sourcePath)) continue;
        if (item.order < order)
        {
            count++;
        }
    }
    return count;
}

int DragPreviewSlotForItem(const LaunchItem& item)
{
    int previewSlot = CountNonDraggedItemsBefore(item.regionId, item.order);
    if (CompareStringOrdinal(item.regionId.c_str(), -1, g_dropTarget.regionId.c_str(), -1, TRUE) == CSTR_EQUAL
        && previewSlot >= g_dropTarget.order)
    {
        previewSlot += static_cast<int>(g_dragSourcePaths.size());
    }
    return previewSlot;
}

DragVisualOffset& VisualOffsetForItem(const std::wstring& sourcePath)
{
    auto found = std::find_if(g_dragVisualOffsets.begin(), g_dragVisualOffsets.end(), [&](const DragVisualOffset& offset) {
        return SamePath(offset.sourcePath, sourcePath);
    });
    if (found != g_dragVisualOffsets.end())
    {
        return *found;
    }

    g_dragVisualOffsets.push_back({ sourcePath, 0.0, 0.0 });
    return g_dragVisualOffsets.back();
}

bool IsDropHintItem(const LaunchItem& item)
{
    if (!ShouldUseDragAvoidancePreview()) return false;
    if (ContainsPath(g_dragSourcePaths, item.sourcePath)) return false;
    if (CompareStringOrdinal(item.regionId.c_str(), -1, g_dropTarget.regionId.c_str(), -1, TRUE) != CSTR_EQUAL) return false;

    const int remainingCount = CountItemsInRegion(item.regionId, g_dragSourcePaths);
    if (remainingCount <= 0) return false;
    const int slot = CountNonDraggedItemsBefore(item.regionId, item.order);
    const int hintSlot = std::clamp(g_dropTarget.order, 0, remainingCount - 1);
    return slot == hintSlot;
}

BYTE DragIconAlphaForItem(const LaunchItem& item)
{
    (void)item;
    return 255;
}

void ApplyDragAvoidanceOffset(RECT& visualTileRect, const LaunchItem& item, int tileSize, int gap, int columns)
{
    if (!ShouldTrackDragAvoidancePreview()) return;
    if (ContainsPath(g_dragSourcePaths, item.sourcePath)) return;

    int targetDx = 0;
    int targetDy = 0;
    if (ShouldUseDragAvoidancePreview())
    {
        const int currentSlot = ItemSlotInRegion(item);
        const int previewSlot = DragPreviewSlotForItem(item);
        const int stride = tileSize + gap;
        const int currentColumn = currentSlot % columns;
        const int currentRow = currentSlot / columns;
        const int previewColumn = previewSlot % columns;
        const int previewRow = previewSlot / columns;
        targetDx = (previewColumn - currentColumn) * stride;
        targetDy = (previewRow - currentRow) * stride;
    }

    auto& offset = VisualOffsetForItem(item.sourcePath);
    if (g_adaptivePolicy.reducedMotion)
    {
        offset.dx = targetDx;
        offset.dy = targetDy;
        OffsetRect(&visualTileRect, targetDx, targetDy);
        return;
    }
    offset.dx += (targetDx - offset.dx) * DragReflowSmoothing;
    offset.dy += (targetDy - offset.dy) * DragReflowSmoothing;
    if (std::abs(targetDx - offset.dx) < 0.45) offset.dx = targetDx;
    if (std::abs(targetDy - offset.dy) < 0.45) offset.dy = targetDy;
    OffsetRect(&visualTileRect, static_cast<int>(std::round(offset.dx)), static_cast<int>(std::round(offset.dy)));
}

void DrawRoundedRect(HDC dc, const RECT& rect, COLORREF fill, COLORREF stroke, int radius)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, stroke);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void DrawTextClipped(HDC dc, const std::wstring& text, RECT rect, UINT format, COLORREF color)
{
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, format);
}

bool InitializeDirectRenderer()
{
    if (g_d2dFactory && g_dwriteFactory && g_searchTextFormat && g_tileTextFormat && g_headerTextFormat && g_iconTextFormat)
    {
        return true;
    }

    if (!g_d2dFactory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2dFactory)))
    {
        return false;
    }

    if (!g_dwriteFactory && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_dwriteFactory))))
    {
        return false;
    }

    if (!g_searchTextFormat)
    {
        g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(ScaleTextDip(26)), L"", &g_searchTextFormat);
    }
    if (!g_tileTextFormat)
    {
        g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(ScaleTextDip(15)), L"", &g_tileTextFormat);
    }
    if (!g_headerTextFormat)
    {
        g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(ScaleTextDip(18)), L"", &g_headerTextFormat);
    }
    if (!g_iconTextFormat)
    {
        g_dwriteFactory->CreateTextFormat(L"Segoe Fluent Icons", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(ScaleTextDip(17)), L"", &g_iconTextFormat);
    }

    return g_searchTextFormat && g_tileTextFormat && g_headerTextFormat && g_iconTextFormat;
}

void DestroyDirectRenderer()
{
    SafeRelease(g_spotlightBackdropD2dBitmap);
    SafeRelease(g_d2dDcRenderTarget);
    SafeRelease(g_searchTextFormat);
    SafeRelease(g_tileTextFormat);
    SafeRelease(g_headerTextFormat);
    SafeRelease(g_iconTextFormat);
    SafeRelease(g_dwriteFactory);
    SafeRelease(g_d2dFactory);
}

D2D1_COLOR_F D2DColor(COLORREF color)
{
    return D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f, GetBValue(color) / 255.0f, 1.0f);
}

D2D1_COLOR_F D2DColorAlpha(COLORREF color, float alpha)
{
    return D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f, GetBValue(color) / 255.0f, alpha);
}

D2D1_RECT_F D2DRect(const RECT& rect)
{
    return D2D1::RectF(static_cast<float>(rect.left), static_cast<float>(rect.top), static_cast<float>(rect.right), static_cast<float>(rect.bottom));
}

D2D1_ROUNDED_RECT SpotlightRoundedRect(const RECT& client, float inset)
{
    const float radius = std::max(0.0f, static_cast<float>(ScaleDip(SpotlightCornerRadius)) - inset);
    return D2D1::RoundedRect(
        D2D1::RectF(
            static_cast<float>(client.left) + inset,
            static_cast<float>(client.top) + inset,
            static_cast<float>(client.right) - inset,
            static_cast<float>(client.bottom) - inset),
        radius,
        radius);
}

bool IsPointInsideRoundedRect(POINT point, const RECT& rect, int radius)
{
    if (!PtInRect(&rect, point)) return false;
    const int r = std::max(1, radius);
    const int left = rect.left;
    const int right = rect.right;
    const int top = rect.top;
    const int bottom = rect.bottom;

    if ((point.x >= left + r && point.x < right - r) || (point.y >= top + r && point.y < bottom - r))
    {
        return true;
    }

    const int cx = point.x < left + r ? left + r : right - r - 1;
    const int cy = point.y < top + r ? top + r : bottom - r - 1;
    const int dx = point.x - cx;
    const int dy = point.y - cy;
    return dx * dx + dy * dy <= r * r;
}

bool IsPointInsideSpotlightGlass(POINT point)
{
    if (!g_hwnd || !IsSpotlightMode()) return true;
    RECT client = {};
    GetClientRect(g_hwnd, &client);
    return IsPointInsideRoundedRect(point, client, ScaleDip(SpotlightCornerRadius));
}

void DrawLiquidGlassSpecularSheen(ID2D1DCRenderTarget* target, const D2D1_ROUNDED_RECT& panel, const RECT& client)
{
    ID2D1GradientStopCollection* sheenStops = nullptr;
    ID2D1LinearGradientBrush* sheenBrush = nullptr;
    D2D1_GRADIENT_STOP stops[] = {
        { 0.0f, D2DColorAlpha(RGB(246, 252, 255), 0.28f) },
        { 0.16f, D2DColorAlpha(RGB(176, 218, 255), 0.11f) },
        { 0.36f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) },
        { 0.68f, D2DColorAlpha(RGB(150, 194, 232), 0.065f) },
        { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &sheenStops)) && sheenStops)
    {
        const float width = static_cast<float>(client.right - client.left);
        const float height = static_cast<float>(client.bottom - client.top);
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(client.left) + width * 0.03f, static_cast<float>(client.top) - height * 0.06f),
            D2D1::Point2F(static_cast<float>(client.right) - width * 0.10f, static_cast<float>(client.top) + height * 0.62f));
        target->CreateLinearGradientBrush(props, sheenStops, &sheenBrush);
    }

    if (sheenBrush)
    {
        target->FillRoundedRectangle(panel, sheenBrush);
    }

    SafeRelease(sheenBrush);
    SafeRelease(sheenStops);
}

void DrawLiquidGlassInnerShadow(ID2D1DCRenderTarget* target, const D2D1_ROUNDED_RECT& panel, const RECT& client)
{
    ID2D1GradientStopCollection* shadowStops = nullptr;
    ID2D1LinearGradientBrush* shadowBrush = nullptr;
    D2D1_GRADIENT_STOP stops[] = {
        { 0.0f, D2DColorAlpha(RGB(3, 8, 18), 0.0f) },
        { 0.56f, D2DColorAlpha(RGB(3, 8, 18), 0.0f) },
        { 1.0f, D2DColorAlpha(RGB(3, 8, 18), 0.24f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &shadowStops)) && shadowStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(client.left), static_cast<float>(client.top)),
            D2D1::Point2F(static_cast<float>(client.left), static_cast<float>(client.bottom)));
        target->CreateLinearGradientBrush(props, shadowStops, &shadowBrush);
    }
    if (shadowBrush)
    {
        target->FillRoundedRectangle(panel, shadowBrush);
    }

    for (int inset = 1; inset <= 5; ++inset)
    {
        ID2D1SolidColorBrush* strokeBrush = nullptr;
        const float alpha = 0.105f - inset * 0.014f;
        target->CreateSolidColorBrush(D2DColorAlpha(RGB(2, 7, 16), std::max(0.025f, alpha)), &strokeBrush);
        if (strokeBrush)
        {
            const float edgeInset = static_cast<float>(inset) + 0.5f;
            target->DrawRoundedRectangle(
                SpotlightRoundedRect(client, edgeInset),
                strokeBrush,
                1.0f);
        }
        SafeRelease(strokeBrush);
    }

    SafeRelease(shadowBrush);
    SafeRelease(shadowStops);
}

void DrawLiquidGlassRimLight(ID2D1DCRenderTarget* target, const RECT& client)
{
    for (int inset = 0; inset < SpotlightGlassRimLayers; ++inset)
    {
        ID2D1SolidColorBrush* brush = nullptr;
        const COLORREF edgeColor = inset == 0
            ? RGB(250, 255, 255)
            : (inset < 3 ? RGB(150, 208, 246) : RGB(54, 90, 128));
        const float alpha = inset == 0
            ? 0.34f
            : (inset < 3 ? std::max(0.10f, 0.20f - inset * 0.035f) : std::max(0.025f, 0.10f - inset * 0.008f));
        target->CreateSolidColorBrush(D2DColorAlpha(edgeColor, alpha), &brush);
        if (brush)
        {
            const float pixelAlignedInset = static_cast<float>(SpotlightPanelInset + inset) + 0.5f;
            target->DrawRoundedRectangle(SpotlightRoundedRect(client, pixelAlignedInset), brush, 1.0f);
        }
        SafeRelease(brush);
    }
}

void RenderSpotlightGlassDirect2D(ID2D1DCRenderTarget* target, const RECT& client)
{
    target->Clear(D2DColor(SpotlightTransparentKey));

    ID2D1Bitmap* backdrop = GetSpotlightBackdropD2dBitmap(target);
    if (backdrop)
    {
        const auto destRect = D2D1::RectF(static_cast<float>(client.left), static_cast<float>(client.top), static_cast<float>(client.right), static_cast<float>(client.bottom));
        target->DrawBitmap(backdrop, &destRect, 0.52f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    ID2D1GradientStopCollection* glassStops = nullptr;
    ID2D1LinearGradientBrush* glassBrush = nullptr;
    D2D1_GRADIENT_STOP stops[] = {
        { 0.0f, D2DColorAlpha(RGB(76, 94, 116), 0.38f) },
        { 0.32f, D2DColorAlpha(RGB(42, 58, 80), 0.44f) },
        { 0.72f, D2DColorAlpha(RGB(18, 32, 54), 0.53f) },
        { 1.0f, D2DColorAlpha(RGB(7, 17, 32), 0.60f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &glassStops)) && glassStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(client.left), static_cast<float>(client.top)),
            D2D1::Point2F(static_cast<float>(client.right), static_cast<float>(client.bottom)));
        target->CreateLinearGradientBrush(props, glassStops, &glassBrush);
    }

    const auto panel = SpotlightRoundedRect(client, 0.0f);
    if (glassBrush)
    {
        target->FillRoundedRectangle(panel, glassBrush);
    }

    ID2D1GradientStopCollection* depthStops = nullptr;
    ID2D1RadialGradientBrush* depthBrush = nullptr;
    D2D1_GRADIENT_STOP depth[] = {
        { 0.0f, D2DColorAlpha(RGB(112, 154, 188), 0.18f) },
        { 0.46f, D2DColorAlpha(RGB(62, 102, 136), 0.060f) },
        { 1.0f, D2DColorAlpha(RGB(4, 12, 26), 0.30f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(depth, ARRAYSIZE(depth), &depthStops)) && depthStops)
    {
        const auto props = D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(client.left) + (client.right - client.left) * 0.36f, static_cast<float>(client.top) + (client.bottom - client.top) * 0.18f),
            D2D1::Point2F(0.0f, 0.0f),
            static_cast<float>(client.right - client.left) * 0.82f,
            static_cast<float>(client.bottom - client.top) * 0.78f);
        target->CreateRadialGradientBrush(props, depthStops, &depthBrush);
    }
    if (depthBrush)
    {
        target->FillRoundedRectangle(panel, depthBrush);
    }

    ID2D1GradientStopCollection* ambientStops = nullptr;
    ID2D1RadialGradientBrush* ambientBrush = nullptr;
    D2D1_GRADIENT_STOP ambient[] = {
        { 0.0f, D2DColorAlpha(RGB(88, 142, 180), 0.12f) },
        { 0.42f, D2DColorAlpha(RGB(56, 104, 146), 0.042f) },
        { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(ambient, ARRAYSIZE(ambient), &ambientStops)) && ambientStops)
    {
        const auto props = D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(client.left) + (client.right - client.left) * 0.70f, static_cast<float>(client.top) + (client.bottom - client.top) * 0.28f),
            D2D1::Point2F(0.0f, 0.0f),
            static_cast<float>(client.right - client.left) * 0.62f,
            static_cast<float>(client.bottom - client.top) * 0.58f);
        target->CreateRadialGradientBrush(props, ambientStops, &ambientBrush);
    }
    if (ambientBrush)
    {
        target->FillRoundedRectangle(panel, ambientBrush);
    }

    DrawLiquidGlassSpecularSheen(target, panel, client);
    DrawLiquidGlassInnerShadow(target, panel, client);

    SafeRelease(ambientBrush);
    SafeRelease(ambientStops);
    SafeRelease(depthBrush);
    SafeRelease(depthStops);
    SafeRelease(glassBrush);
    SafeRelease(glassStops);
}

void RenderLaunchpadBackdropDirect2D(ID2D1DCRenderTarget* target, const RECT& client)
{
    target->Clear(D2DColor(RGB(24, 29, 38)));

    ID2D1SolidColorBrush* baseBrush = nullptr;
    ID2D1SolidColorBrush* topHighlightBrush = nullptr;
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(38, 46, 58), 0.72f), &baseBrush);
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(255, 255, 255), 0.08f), &topHighlightBrush);
    if (baseBrush) target->FillRectangle(D2DRect(client), baseBrush);
    if (topHighlightBrush)
    {
        const LONG highlightHeight = std::max<LONG>(80, (client.bottom - client.top) / 5);
        RECT topGlow = { client.left, client.top, client.right, client.top + highlightHeight };
        target->FillRectangle(D2DRect(topGlow), topHighlightBrush);
    }
    SafeRelease(baseBrush);
    SafeRelease(topHighlightBrush);
}

void DrawGlassBackground(ID2D1DCRenderTarget* target, const RECT& client)
{
    if (g_adaptivePolicy.solidSurface)
    {
        if (IsSpotlightMode()) target->Clear(D2DColor(SpotlightTransparentKey));
        ID2D1SolidColorBrush* surface = nullptr;
        ID2D1SolidColorBrush* boundary = nullptr;
        target->CreateSolidColorBrush(D2DColor(WindowsColor(g_adaptivePolicy.surface)), &surface);
        target->CreateSolidColorBrush(D2DColor(WindowsColor(g_adaptivePolicy.boundary)), &boundary);
        if (surface)
        {
            if (IsSpotlightMode()) target->FillRoundedRectangle(SpotlightRoundedRect(client, 0.0f), surface);
            else target->FillRectangle(D2DRect(client), surface);
        }
        if (boundary && IsSpotlightMode()) target->DrawRoundedRectangle(SpotlightRoundedRect(client, 0.5f), boundary, std::max(1.0f, static_cast<float>(ScaleDip(1))));
        SafeRelease(boundary);
        SafeRelease(surface);
        return;
    }
    if (IsSpotlightMode())
    {
        RenderSpotlightGlassDirect2D(target, client);
        return;
    }

    RenderLaunchpadBackdropDirect2D(target, client);
}

void RenderSpotlightGlassGdiSpecular(HDC dc, const RECT& client)
{
    const int height = client.bottom - client.top;
    RECT band = {
        client.left,
        client.top,
        client.right,
        client.top + std::max(58, height * 34 / 100)
    };

    TRIVERTEX vertices[2] = {};
    vertices[0].x = band.left;
    vertices[0].y = band.top;
    vertices[0].Red = 116 << 8;
    vertices[0].Green = 144 << 8;
    vertices[0].Blue = 166 << 8;
    vertices[0].Alpha = 0xFFFF;

    vertices[1].x = band.right;
    vertices[1].y = band.bottom;
    vertices[1].Red = 36 << 8;
    vertices[1].Green = 52 << 8;
    vertices[1].Blue = 74 << 8;
    vertices[1].Alpha = 0xFFFF;

    GRADIENT_RECT upper = { 0, 1 };
    GradientFill(dc, vertices, 2, &upper, 1, GRADIENT_FILL_RECT_V);

    HPEN topGlint = CreatePen(PS_SOLID, 1, RGB(218, 238, 250));
    HGDIOBJ oldPen = SelectObject(dc, topGlint);
    MoveToEx(dc, client.left + ScaleDip(SpotlightCornerRadius), client.top + ScaleDip(1), nullptr);
    LineTo(dc, client.right - ScaleDip(SpotlightCornerRadius), client.top + ScaleDip(1));
    SelectObject(dc, oldPen);
    DeleteObject(topGlint);
}

void RenderSpotlightGlassGdi(HDC dc, const RECT& client)
{
    const int saved = SaveDC(dc);
    HBRUSH transparent = CreateSolidBrush(SpotlightTransparentKey);
    FillRect(dc, &client, transparent);
    DeleteObject(transparent);

    const int radius = std::max(1, ScaleDip(SpotlightCornerRadius) * 2);
    HRGN clip = CreateRoundRectRgn(client.left, client.top, client.right + 1, client.bottom + 1, radius, radius);
    if (clip)
    {
        SelectClipRgn(dc, clip);
    }

    TRIVERTEX vertices[3] = {};
    vertices[0].x = client.left;
    vertices[0].y = client.top;
    vertices[0].Red = 82 << 8;
    vertices[0].Green = 100 << 8;
    vertices[0].Blue = 118 << 8;
    vertices[0].Alpha = 0xFFFF;

    vertices[1].x = client.right;
    vertices[1].y = client.top + ((client.bottom - client.top) * 46 / 100);
    vertices[1].Red = 48 << 8;
    vertices[1].Green = 62 << 8;
    vertices[1].Blue = 80 << 8;
    vertices[1].Alpha = 0xFFFF;

    vertices[2].x = client.right;
    vertices[2].y = client.bottom;
    vertices[2].Red = 16 << 8;
    vertices[2].Green = 26 << 8;
    vertices[2].Blue = 42 << 8;
    vertices[2].Alpha = 0xFFFF;

    GRADIENT_RECT upper = { 0, 1 };
    GRADIENT_RECT lower = { 1, 2 };
    GradientFill(dc, vertices, 3, &upper, 1, GRADIENT_FILL_RECT_V);
    GradientFill(dc, vertices, 3, &lower, 1, GRADIENT_FILL_RECT_V);
    RenderSpotlightGlassGdiSpecular(dc, client);

    if (clip)
    {
        DeleteObject(clip);
    }
    RestoreDC(dc, saved);
}

void DrawGlassBackground(HDC dc, const RECT& client)
{
    const bool spotlight = IsSpotlightMode();
    if (g_adaptivePolicy.solidSurface)
    {
        const int saved = SaveDC(dc);
        HBRUSH transparent = CreateSolidBrush(SpotlightTransparentKey);
        if (spotlight) FillRect(dc, &client, transparent);
        DeleteObject(transparent);
        HRGN clip = nullptr;
        if (spotlight)
        {
            const int radius = ScaleDip(SpotlightCornerRadius) * 2;
            clip = CreateRoundRectRgn(client.left, client.top, client.right + 1, client.bottom + 1, radius, radius);
            if (clip) SelectClipRgn(dc, clip);
        }
        HBRUSH background = CreateSolidBrush(WindowsColor(g_adaptivePolicy.surface));
        FillRect(dc, &client, background);
        DeleteObject(background);
        if (spotlight)
        {
            HPEN pen = CreatePen(PS_SOLID, std::max(1, ScaleDip(1)), WindowsColor(g_adaptivePolicy.boundary));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
            RoundRect(dc, client.left, client.top, client.right, client.bottom, ScaleDip(SpotlightCornerRadius) * 2, ScaleDip(SpotlightCornerRadius) * 2);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
        if (clip) DeleteObject(clip);
        RestoreDC(dc, saved);
        return;
    }
    if (spotlight)
    {
        RenderSpotlightGlassGdi(dc, client);
        return;
    }

    HBRUSH background = CreateSolidBrush(spotlight ? RGB(44, 52, 64) : RGB(24, 29, 38));
    FillRect(dc, &client, background);
    DeleteObject(background);

    const LONG highlightHeight = std::max<LONG>(80, (client.bottom - client.top) / 5);
    RECT topGlow = { client.left, client.top, client.right, client.top + highlightHeight };
    HBRUSH glow = CreateSolidBrush(spotlight ? RGB(72, 82, 96) : RGB(38, 46, 58));
    FillRect(dc, &topGlow, glow);
    DeleteObject(glow);
}

void DrawSoftWindowEdge(ID2D1DCRenderTarget* target, const RECT& client)
{
    const bool spotlight = IsSpotlightMode();
    if (spotlight)
    {
        DrawLiquidGlassRimLight(target, client);
        return;
    }

    const int layers = spotlight ? SpotlightEdgeLayers : 5;
    for (int inset = 0; inset < layers; ++inset)
    {
        ID2D1SolidColorBrush* brush = nullptr;
        const float alpha = spotlight
            ? std::max(0.010f, 0.070f - inset * 0.0055f)
            : std::max(0.04f, 0.22f - inset * 0.035f);
        const COLORREF edgeColor = spotlight
            ? (inset < 3 ? RGB(214, 234, 248) : RGB(112, 150, 184))
            : (inset < 2 ? RGB(238, 248, 255) : RGB(130, 178, 220));
        target->CreateSolidColorBrush(D2DColorAlpha(edgeColor, std::max(0.04f, alpha)), &brush);
        if (brush)
        {
            const float pixelAlignedInset = spotlight
                ? static_cast<float>(SpotlightPanelInset + inset) + 0.5f
                : static_cast<float>(inset) + 0.5f;
            const auto rounded = spotlight
                ? SpotlightRoundedRect(client, pixelAlignedInset)
                : D2D1::RoundedRect(
                    D2D1::RectF(
                        static_cast<float>(client.left) + pixelAlignedInset,
                        static_cast<float>(client.top) + pixelAlignedInset,
                        static_cast<float>(client.right) - pixelAlignedInset,
                        static_cast<float>(client.bottom) - pixelAlignedInset),
                    0.0f,
                    0.0f);
            target->DrawRoundedRectangle(rounded, brush, 1.0f);
        }
        SafeRelease(brush);
    }
}

void DrawSoftWindowEdge(HDC dc, const RECT& client)
{
    const bool spotlight = IsSpotlightMode();
    const int layers = spotlight ? SpotlightGlassRimLayers : 5;
    for (int inset = 0; inset < layers; ++inset)
    {
        const int shade = spotlight ? 152 - inset * 8 : 92 + inset * 18;
        const COLORREF color = spotlight
            ? (inset < 2
                ? RGB(std::max(120, shade + 28), std::max(148, shade + 34), std::max(166, shade + 42))
                : RGB(std::max(44, shade - 52), std::max(72, shade - 24), std::max(98, shade + 6)))
            : RGB(shade, shade + 18, shade + 38);
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        const int edgeInset = spotlight ? SpotlightPanelInset + inset : inset;
        const int radius = spotlight ? std::max(1, (ScaleDip(SpotlightCornerRadius) - edgeInset) * 2) : 0;
        RoundRect(dc, client.left + edgeInset, client.top + edgeInset, client.right - edgeInset, client.bottom - edgeInset, radius, radius);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
}

void DrawRoundedRectDirect(ID2D1DCRenderTarget* target, const RECT& rect, COLORREF fill, COLORREF stroke, float radius)
{
    ID2D1SolidColorBrush* fillBrush = nullptr;
    ID2D1SolidColorBrush* strokeBrush = nullptr;
    target->CreateSolidColorBrush(D2DColor(fill), &fillBrush);
    target->CreateSolidColorBrush(D2DColor(stroke), &strokeBrush);
    const auto rounded = D2D1::RoundedRect(D2DRect(rect), radius, radius);
    if (fillBrush) target->FillRoundedRectangle(rounded, fillBrush);
    if (strokeBrush) target->DrawRoundedRectangle(rounded, strokeBrush, 1.0f);
    SafeRelease(fillBrush);
    SafeRelease(strokeBrush);
}

ID2D1Bitmap* GetSpotlightBackdropD2dBitmap(ID2D1DCRenderTarget* target)
{
    if (!target || !g_spotlightBackdrop.bits || g_spotlightBackdrop.width <= 0 || g_spotlightBackdrop.height <= 0)
    {
        return nullptr;
    }

    if (g_spotlightBackdropD2dBitmap)
    {
        return g_spotlightBackdropD2dBitmap;
    }

    const auto bitmapProps = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    const UINT32 pitch = static_cast<UINT32>(g_spotlightBackdrop.width * sizeof(DWORD));
    target->CreateBitmap(
        D2D1::SizeU(static_cast<UINT32>(g_spotlightBackdrop.width), static_cast<UINT32>(g_spotlightBackdrop.height)),
        g_spotlightBackdrop.bits,
        pitch,
        bitmapProps,
        &g_spotlightBackdropD2dBitmap);
    return g_spotlightBackdropD2dBitmap;
}

void DrawSearchLiquidMaterialWash(ID2D1DCRenderTarget* target, const D2D1_ROUNDED_RECT& rounded, const RECT& rect, bool active)
{
    ID2D1GradientStopCollection* washStops = nullptr;
    ID2D1LinearGradientBrush* washBrush = nullptr;
    D2D1_GRADIENT_STOP stops[] = {
        { 0.0f, D2DColorAlpha(RGB(246, 252, 255), active ? 0.46f : 0.34f) },
        { 0.36f, D2DColorAlpha(RGB(202, 234, 255), active ? 0.32f : 0.22f) },
        { 1.0f, D2DColorAlpha(RGB(148, 214, 255), active ? 0.24f : 0.16f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &washStops)) && washStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top)),
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.bottom)));
        target->CreateLinearGradientBrush(props, washStops, &washBrush);
    }
    if (washBrush)
    {
        target->FillRoundedRectangle(rounded, washBrush);
    }

    ID2D1GradientStopCollection* bloomStops = nullptr;
    ID2D1RadialGradientBrush* bloomBrush = nullptr;
    D2D1_GRADIENT_STOP bloom[] = {
        { 0.0f, D2DColorAlpha(RGB(255, 255, 255), active ? 0.18f : 0.12f) },
        { 0.50f, D2DColorAlpha(RGB(190, 230, 255), active ? 0.070f : 0.040f) },
        { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(bloom, ARRAYSIZE(bloom), &bloomStops)) && bloomStops)
    {
        const auto props = D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left) + (rect.right - rect.left) * 0.18f, static_cast<float>(rect.top) + (rect.bottom - rect.top) * 0.26f),
            D2D1::Point2F(0.0f, 0.0f),
            static_cast<float>(rect.right - rect.left) * 0.54f,
            static_cast<float>(rect.bottom - rect.top) * 1.18f);
        target->CreateRadialGradientBrush(props, bloomStops, &bloomBrush);
    }
    if (bloomBrush)
    {
        target->FillRoundedRectangle(rounded, bloomBrush);
    }

    SafeRelease(bloomBrush);
    SafeRelease(bloomStops);
    SafeRelease(washBrush);
    SafeRelease(washStops);
}

void DrawSearchLiquidMaterialWash(HDC dc, const RECT& rect, bool active)
{
    HDC washDc = CreateCompatibleDC(dc);
    if (!washDc) return;

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = std::max<LONG>(1, rect.right - rect.left);
    info.bmiHeader.biHeight = -std::max<LONG>(1, rect.bottom - rect.top);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP washBitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!washBitmap || !bits)
    {
        if (washBitmap) DeleteObject(washBitmap);
        DeleteDC(washDc);
        return;
    }

    HGDIOBJ oldBitmap = SelectObject(washDc, washBitmap);
    RECT local = { 0, 0, info.bmiHeader.biWidth, -info.bmiHeader.biHeight };
    HBRUSH brush = CreateSolidBrush(active ? RGB(222, 242, 255) : RGB(210, 232, 248));
    FillRect(washDc, &local, brush);
    DeleteObject(brush);

    const int saved = SaveDC(dc);
    HRGN clip = CreateRoundRectRgn(rect.left, rect.top, rect.right + 1, rect.bottom + 1, ScaleDip(SpotlightSearchCornerRadius) * 2, ScaleDip(SpotlightSearchCornerRadius) * 2);
    if (clip)
    {
        SelectClipRgn(dc, clip);
    }
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, static_cast<BYTE>(active ? 78 : 56), 0 };
    AlphaBlend(dc, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, washDc, 0, 0, local.right, local.bottom, blend);
    if (clip)
    {
        DeleteObject(clip);
    }
    RestoreDC(dc, saved);

    SelectObject(washDc, oldBitmap);
    DeleteObject(washBitmap);
    DeleteDC(washDc);
}

void DrawSearchHorizontalGlassRim(ID2D1DCRenderTarget* target, const D2D1_ROUNDED_RECT& rounded, const RECT& rect, bool active)
{
    if (!target || !g_d2dFactory) return;

    ID2D1RoundedRectangleGeometry* mask = nullptr;
    ID2D1Layer* layer = nullptr;
    if (SUCCEEDED(g_d2dFactory->CreateRoundedRectangleGeometry(rounded, &mask))
        && SUCCEEDED(target->CreateLayer(nullptr, &layer))
        && mask
        && layer)
    {
        const float rim = active ? 8.0f : 6.0f;
        target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), mask), layer);

        ID2D1GradientStopCollection* topStops = nullptr;
        ID2D1LinearGradientBrush* topBrush = nullptr;
        D2D1_GRADIENT_STOP top[] = {
            { 0.0f, D2DColorAlpha(RGB(255, 255, 255), active ? 0.52f : 0.36f) },
            { 0.55f, D2DColorAlpha(RGB(190, 232, 255), active ? 0.18f : 0.10f) },
            { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
        };
        if (SUCCEEDED(target->CreateGradientStopCollection(top, ARRAYSIZE(top), &topStops)) && topStops)
        {
            const auto props = D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top)),
                D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top) + rim));
            target->CreateLinearGradientBrush(props, topStops, &topBrush);
        }
        if (topBrush)
        {
            target->FillRectangle(
                D2D1::RectF(static_cast<float>(rect.left), static_cast<float>(rect.top), static_cast<float>(rect.right), static_cast<float>(rect.top) + rim),
                topBrush);
        }

        ID2D1GradientStopCollection* bottomStops = nullptr;
        ID2D1LinearGradientBrush* bottomBrush = nullptr;
        D2D1_GRADIENT_STOP bottom[] = {
            { 0.0f, D2DColorAlpha(RGB(118, 186, 232), 0.0f) },
            { 0.45f, D2DColorAlpha(RGB(138, 204, 246), active ? 0.12f : 0.070f) },
            { 1.0f, D2DColorAlpha(RGB(232, 250, 255), active ? 0.28f : 0.18f) }
        };
        if (SUCCEEDED(target->CreateGradientStopCollection(bottom, ARRAYSIZE(bottom), &bottomStops)) && bottomStops)
        {
            const auto props = D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.bottom) - rim),
                D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.bottom)));
            target->CreateLinearGradientBrush(props, bottomStops, &bottomBrush);
        }
        if (bottomBrush)
        {
            target->FillRectangle(
                D2D1::RectF(static_cast<float>(rect.left), static_cast<float>(rect.bottom) - rim, static_cast<float>(rect.right), static_cast<float>(rect.bottom)),
                bottomBrush);
        }

        target->PopLayer();

        SafeRelease(bottomBrush);
        SafeRelease(bottomStops);
        SafeRelease(topBrush);
        SafeRelease(topStops);
    }

    SafeRelease(layer);
    SafeRelease(mask);
}

void DrawSearchHorizontalGlassRim(HDC dc, const RECT& rect, bool active)
{
    const int saved = SaveDC(dc);
    HRGN clip = CreateRoundRectRgn(rect.left, rect.top, rect.right + 1, rect.bottom + 1, ScaleDip(SpotlightSearchCornerRadius) * 2, ScaleDip(SpotlightSearchCornerRadius) * 2);
    if (clip)
    {
        SelectClipRgn(dc, clip);
    }

    HPEN topPen = CreatePen(PS_SOLID, active ? 3 : 2, active ? RGB(246, 254, 255) : RGB(220, 242, 252));
    HPEN bottomPen = CreatePen(PS_SOLID, active ? 2 : 1, active ? RGB(166, 226, 255) : RGB(132, 190, 226));
    HGDIOBJ oldPen = SelectObject(dc, topPen);
    MoveToEx(dc, rect.left + ScaleDip(SpotlightSearchCornerRadius), rect.top + ScaleDip(2), nullptr);
    LineTo(dc, rect.right - ScaleDip(SpotlightSearchCornerRadius), rect.top + ScaleDip(2));
    SelectObject(dc, bottomPen);
    MoveToEx(dc, rect.left + ScaleDip(SpotlightSearchCornerRadius), rect.bottom - ScaleDip(2), nullptr);
    LineTo(dc, rect.right - ScaleDip(SpotlightSearchCornerRadius), rect.bottom - ScaleDip(2));
    SelectObject(dc, oldPen);
    DeleteObject(bottomPen);
    DeleteObject(topPen);

    if (clip)
    {
        DeleteObject(clip);
    }
    RestoreDC(dc, saved);
}

void DrawSearchFocusGlow(ID2D1DCRenderTarget* target, const RECT& rect, bool active)
{
    ID2D1SolidColorBrush* haloBrush = nullptr;
    ID2D1SolidColorBrush* innerBrush = nullptr;
    const float activeBoost = active ? 1.0f : 0.58f;
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(126, 210, 255), 0.18f * activeBoost), &haloBrush);
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(244, 252, 255), 0.10f * activeBoost), &innerBrush);
    if (haloBrush)
    {
        const auto halo = D2D1::RoundedRect(
            D2D1::RectF(static_cast<float>(rect.left) - 1.5f, static_cast<float>(rect.top) - 1.5f, static_cast<float>(rect.right) + 1.5f, static_cast<float>(rect.bottom) + 1.5f),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius + 2)),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius + 2)));
        target->DrawRoundedRectangle(halo, haloBrush, active ? 3.0f : 2.0f);
    }
    if (innerBrush)
    {
        const auto inner = D2D1::RoundedRect(
            D2D1::RectF(static_cast<float>(rect.left) + 3.0f, static_cast<float>(rect.top) + 3.0f, static_cast<float>(rect.right) - 3.0f, static_cast<float>(rect.bottom) - 3.0f),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius - 3)),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius - 3)));
        target->DrawRoundedRectangle(inner, innerBrush, 1.0f);
    }
    SafeRelease(innerBrush);
    SafeRelease(haloBrush);
}

void DrawSearchFocusGlow(HDC dc, const RECT& rect, bool active)
{
    HPEN haloPen = CreatePen(PS_SOLID, active ? 3 : 2, active ? RGB(126, 210, 255) : RGB(94, 144, 184));
    HGDIOBJ oldPen = SelectObject(dc, haloPen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    RoundRect(dc, rect.left - ScaleDip(1), rect.top - ScaleDip(1), rect.right + ScaleDip(1), rect.bottom + ScaleDip(1), ScaleDip(SpotlightSearchCornerRadius + 2) * 2, ScaleDip(SpotlightSearchCornerRadius + 2) * 2);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(haloPen);
}

void DrawSearchFocusLens(ID2D1DCRenderTarget* target, const D2D1_ROUNDED_RECT& rounded, const RECT& rect, bool active)
{
    ID2D1SolidColorBrush* shadow = nullptr;
    ID2D1SolidColorBrush* fill = nullptr;
    ID2D1SolidColorBrush* rim = nullptr;
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(4, 12, 24), active ? 0.20f : 0.13f), &shadow);
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(210, 238, 255), active ? 0.16f : 0.10f), &fill);
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(226, 248, 255), active ? 0.50f : 0.28f), &rim);
    if (shadow)
    {
        auto shadowBounds = rounded;
        shadowBounds.rect.top += 2.0f;
        shadowBounds.rect.bottom += 2.0f;
        target->FillRoundedRectangle(shadowBounds, shadow);
    }
    if (fill) target->FillRoundedRectangle(rounded, fill);
    if (rim) target->DrawRoundedRectangle(rounded, rim, active ? 1.2f : 0.9f);
    SafeRelease(rim);
    SafeRelease(fill);
    SafeRelease(shadow);
}

void DrawSearchFocusLens(HDC dc, const RECT& rect, bool active)
{
    RECT shadowRect = rect;
    OffsetRect(&shadowRect, 0, ScaleDip(2));
    DrawRoundedRect(dc, shadowRect, RGB(28, 42, 58), RGB(28, 42, 58), ScaleDip(SpotlightSearchCornerRadius));
    DrawRoundedRect(
        dc,
        rect,
        active ? RGB(198, 230, 250) : RGB(172, 204, 226),
        active ? RGB(232, 250, 255) : RGB(198, 230, 246),
        ScaleDip(SpotlightSearchCornerRadius));
}

void DrawSearchLiquidSpecular(ID2D1DCRenderTarget* target, const D2D1_ROUNDED_RECT& rounded, const RECT& rect, bool active)
{
    ID2D1GradientStopCollection* sheenStops = nullptr;
    ID2D1LinearGradientBrush* sheenBrush = nullptr;
    D2D1_GRADIENT_STOP sheen[] = {
        { 0.0f, D2DColorAlpha(RGB(246, 252, 255), active ? 0.18f : 0.12f) },
        { 0.24f, D2DColorAlpha(RGB(164, 216, 255), active ? 0.080f : 0.050f) },
        { 0.48f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) },
        { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(sheen, ARRAYSIZE(sheen), &sheenStops)) && sheenStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top)),
            D2D1::Point2F(static_cast<float>(rect.right), static_cast<float>(rect.bottom)));
        target->CreateLinearGradientBrush(props, sheenStops, &sheenBrush);
    }
    if (sheenBrush)
    {
        target->FillRoundedRectangle(rounded, sheenBrush);
    }

    ID2D1GradientStopCollection* shadowStops = nullptr;
    ID2D1LinearGradientBrush* shadowBrush = nullptr;
    D2D1_GRADIENT_STOP shadow[] = {
        { 0.0f, D2DColorAlpha(RGB(1, 5, 12), 0.0f) },
        { 0.60f, D2DColorAlpha(RGB(1, 5, 12), 0.0f) },
        { 1.0f, D2DColorAlpha(RGB(1, 5, 12), active ? 0.14f : 0.10f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(shadow, ARRAYSIZE(shadow), &shadowStops)) && shadowStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top)),
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.bottom)));
        target->CreateLinearGradientBrush(props, shadowStops, &shadowBrush);
    }
    if (shadowBrush)
    {
        target->FillRoundedRectangle(rounded, shadowBrush);
    }

    SafeRelease(shadowBrush);
    SafeRelease(shadowStops);
    SafeRelease(sheenBrush);
    SafeRelease(sheenStops);
}

void DrawSearchGlassSurface(ID2D1DCRenderTarget* target, const RECT& rect, bool active)
{
    if (g_adaptivePolicy.solidSurface)
    {
        const auto rounded = D2D1::RoundedRect(
            D2DRect(rect),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius)),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius)));
        ID2D1SolidColorBrush* fill = nullptr;
        ID2D1SolidColorBrush* stroke = nullptr;
        target->CreateSolidColorBrush(D2DColor(WindowsColor(active ? g_adaptivePolicy.focus : g_adaptivePolicy.surface)), &fill);
        target->CreateSolidColorBrush(D2DColor(WindowsColor(g_adaptivePolicy.boundary)), &stroke);
        if (fill) target->FillRoundedRectangle(rounded, fill);
        if (stroke) target->DrawRoundedRectangle(rounded, stroke, std::max(1.0f, static_cast<float>(ScaleDip(1))));
        SafeRelease(stroke);
        SafeRelease(fill);
        return;
    }
    const auto rounded = D2D1::RoundedRect(D2DRect(rect), static_cast<float>(ScaleDip(SpotlightSearchCornerRadius)), static_cast<float>(ScaleDip(SpotlightSearchCornerRadius)));

    DrawSearchFocusLens(target, rounded, rect, active);
    DrawSearchLiquidMaterialWash(target, rounded, rect, active);
    DrawSearchHorizontalGlassRim(target, rounded, rect, active);

    ID2D1GradientStopCollection* fillStops = nullptr;
    ID2D1LinearGradientBrush* fillBrush = nullptr;
    D2D1_GRADIENT_STOP stops[] = {
        { 0.0f, D2DColorAlpha(RGB(250, 254, 255), active ? 0.18f : 0.12f) },
        { 0.46f, D2DColorAlpha(RGB(194, 230, 255), active ? 0.12f : 0.075f) },
        { 1.0f, D2DColorAlpha(RGB(76, 144, 196), active ? 0.13f : 0.085f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &fillStops)) && fillStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top)),
            D2D1::Point2F(static_cast<float>(rect.right), static_cast<float>(rect.bottom)));
        target->CreateLinearGradientBrush(props, fillStops, &fillBrush);
    }

    if (fillBrush)
    {
        target->FillRoundedRectangle(rounded, fillBrush);
    }

    ID2D1GradientStopCollection* glowStops = nullptr;
    ID2D1RadialGradientBrush* glowBrush = nullptr;
    D2D1_GRADIENT_STOP glow[] = {
        { 0.0f, D2DColorAlpha(active ? RGB(204, 238, 255) : RGB(220, 238, 250), active ? 0.18f : 0.08f) },
        { 0.62f, D2DColorAlpha(RGB(126, 190, 232), active ? 0.055f : 0.026f) },
        { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(glow, ARRAYSIZE(glow), &glowStops)) && glowStops)
    {
        const auto props = D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left) + (rect.right - rect.left) * 0.20f, static_cast<float>(rect.top) + (rect.bottom - rect.top) * 0.28f),
            D2D1::Point2F(0.0f, 0.0f),
            static_cast<float>(rect.right - rect.left) * 0.54f,
            static_cast<float>(rect.bottom - rect.top) * 1.12f);
        target->CreateRadialGradientBrush(props, glowStops, &glowBrush);
    }
    if (glowBrush)
    {
        target->FillRoundedRectangle(rounded, glowBrush);
    }

    DrawSearchLiquidSpecular(target, rounded, rect, active);
    DrawSearchFocusGlow(target, rect, active);

    ID2D1SolidColorBrush* strokeBrush = nullptr;
    ID2D1SolidColorBrush* innerBrush = nullptr;
    target->CreateSolidColorBrush(D2DColorAlpha(active ? RGB(224, 248, 255) : RGB(196, 232, 252), active ? 0.74f : 0.42f), &strokeBrush);
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(255, 255, 255), active ? 0.22f : 0.13f), &innerBrush);
    if (strokeBrush)
    {
        target->DrawRoundedRectangle(rounded, strokeBrush, active ? 1.20f : 0.90f);
    }
    if (innerBrush)
    {
        target->DrawRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(static_cast<float>(rect.left) + 2.0f, static_cast<float>(rect.top) + 2.0f, static_cast<float>(rect.right) - 2.0f, static_cast<float>(rect.bottom) - 2.0f),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius - 2)),
            static_cast<float>(ScaleDip(SpotlightSearchCornerRadius - 2))), innerBrush, 1.0f);
    }
    SafeRelease(innerBrush);
    SafeRelease(strokeBrush);
    SafeRelease(glowBrush);
    SafeRelease(glowStops);
    SafeRelease(fillBrush);
    SafeRelease(fillStops);
}

void DrawSearchGlassSurface(HDC dc, const RECT& rect, bool active)
{
    if (g_adaptivePolicy.solidSurface)
    {
        DrawRoundedRect(
            dc,
            rect,
            WindowsColor(active ? g_adaptivePolicy.focus : g_adaptivePolicy.surface),
            WindowsColor(g_adaptivePolicy.boundary),
            ScaleDip(SpotlightSearchCornerRadius));
        return;
    }
    DrawSearchFocusLens(dc, rect, active);
    DrawSearchLiquidMaterialWash(dc, rect, active);
    DrawSearchHorizontalGlassRim(dc, rect, active);

    HBRUSH fill = CreateSolidBrush(active ? RGB(170, 214, 242) : RGB(136, 178, 210));
    HPEN pen = CreatePen(PS_SOLID, 1, active ? RGB(222, 248, 255) : RGB(180, 224, 248));
    HGDIOBJ oldBrush = SelectObject(dc, fill);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, ScaleDip(SpotlightSearchCornerRadius) * 2, ScaleDip(SpotlightSearchCornerRadius) * 2);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(fill);
    DrawSearchFocusGlow(dc, rect, active);
}

void DrawAppTileSurface(ID2D1DCRenderTarget* target, const RECT& rect, TileVisualState state)
{
    if (state == TileVisualState::Normal) return;
    if (g_adaptivePolicy.solidSurface)
    {
        const bool emphasized = state == TileVisualState::KeyboardFocus
            || state == TileVisualState::Selected
            || state == TileVisualState::MultiSelected
            || state == TileVisualState::Pressed;
        DrawRoundedRectDirect(
            target,
            rect,
            WindowsColor(emphasized ? g_adaptivePolicy.focus : g_adaptivePolicy.surface),
            WindowsColor(g_adaptivePolicy.boundary),
            static_cast<float>(ScaleDip(14)));
        return;
    }
    if (state != TileVisualState::KeyboardFocus)
    {
        COLORREF fill = RGB(28, 45, 64);
        COLORREF rim = RGB(82, 108, 136);
        if (state == TileVisualState::Selected) { fill = RGB(34, 82, 112); rim = RGB(112, 185, 226); }
        else if (state == TileVisualState::MultiSelected) { fill = RGB(45, 72, 116); rim = RGB(150, 174, 238); }
        else if (state == TileVisualState::Pressed)
        {
            const int pressLift = static_cast<int>(std::lround(g_motionFrame.press * 14.0));
            fill = RGB(22 + pressLift, 54 + pressLift, 82 + pressLift);
            rim = RGB(154 + static_cast<int>(std::lround(g_motionFrame.press * 24.0)), 210, 244);
        }
        else if (state == TileVisualState::DragSource) { fill = RGB(70, 62, 46); rim = RGB(210, 180, 116); }
        else if (state == TileVisualState::DropTarget) { fill = RGB(36, 78, 68); rim = RGB(116, 202, 174); }
        DrawRoundedRectDirect(target, rect, fill, rim, 14.0f);
        if (state == TileVisualState::MultiSelected)
        {
            RECT inner = { rect.left + 3, rect.top + 3, rect.right - 3, rect.bottom - 3 };
            DrawRoundedRectDirect(target, inner, fill, RGB(205, 218, 255), 11.0f);
        }
        return;
    }

    const auto rounded = D2D1::RoundedRect(D2DRect(rect), 14.0f, 14.0f);

    ID2D1GradientStopCollection* fillStops = nullptr;
    ID2D1LinearGradientBrush* fillBrush = nullptr;
    D2D1_GRADIENT_STOP stops[] = {
        { 0.0f, D2DColorAlpha(RGB(132, 174, 210), 0.22f) },
        { 0.46f, D2DColorAlpha(RGB(42, 86, 124), 0.28f) },
        { 1.0f, D2DColorAlpha(RGB(8, 22, 42), 0.38f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &fillStops)) && fillStops)
    {
        const auto props = D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(static_cast<float>(rect.left), static_cast<float>(rect.top)),
            D2D1::Point2F(static_cast<float>(rect.right), static_cast<float>(rect.bottom)));
        target->CreateLinearGradientBrush(props, fillStops, &fillBrush);
    }
    if (fillBrush)
    {
        target->FillRoundedRectangle(rounded, fillBrush);
    }

    ID2D1SolidColorBrush* rimBrush = nullptr;
    ID2D1SolidColorBrush* innerBrush = nullptr;
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(172, 226, 255), 0.58f), &rimBrush);
    target->CreateSolidColorBrush(D2DColorAlpha(RGB(255, 255, 255), 0.12f), &innerBrush);
    if (rimBrush)
    {
        target->DrawRoundedRectangle(rounded, rimBrush, 1.35f);
    }
    if (innerBrush)
    {
        target->DrawRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(static_cast<float>(rect.left) + 2.0f, static_cast<float>(rect.top) + 2.0f, static_cast<float>(rect.right) - 2.0f, static_cast<float>(rect.bottom) - 2.0f),
            12.0f,
            12.0f), innerBrush, 1.0f);
    }
    SafeRelease(innerBrush);
    SafeRelease(rimBrush);
    SafeRelease(fillBrush);
    SafeRelease(fillStops);
}

void DrawIconBackplateDirect(ID2D1DCRenderTarget* target, const RECT& rect, bool selected)
{
    if (IsSpotlightBaseLayerPass()) return;

    const float tileWidth = static_cast<float>(rect.right - rect.left);
    const float icon = static_cast<float>(IconSizePx());
    const D2D1_POINT_2F center = D2D1::Point2F(
        static_cast<float>(rect.left) + tileWidth * 0.5f,
        static_cast<float>(rect.top) + 14.0f + icon * 0.54f);

    ID2D1GradientStopCollection* shadowStops = nullptr;
    ID2D1RadialGradientBrush* shadowBrush = nullptr;
    D2D1_GRADIENT_STOP shadow[] = {
        { 0.0f, D2DColorAlpha(RGB(4, 8, 14), selected ? 0.22f : 0.15f) },
        { 0.55f, D2DColorAlpha(RGB(4, 8, 14), selected ? 0.10f : 0.060f) },
        { 1.0f, D2DColorAlpha(RGB(4, 8, 14), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(shadow, ARRAYSIZE(shadow), &shadowStops)) && shadowStops)
    {
        const auto props = D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(center.x, center.y + icon * 0.16f),
            D2D1::Point2F(0.0f, 0.0f),
            icon * 0.78f,
            icon * 0.64f);
        target->CreateRadialGradientBrush(props, shadowStops, &shadowBrush);
    }
    if (shadowBrush)
    {
        target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y + icon * 0.16f), icon * 0.78f, icon * 0.64f), shadowBrush);
    }

    ID2D1GradientStopCollection* glowStops = nullptr;
    ID2D1RadialGradientBrush* glowBrush = nullptr;
    D2D1_GRADIENT_STOP glow[] = {
        { 0.0f, D2DColorAlpha(RGB(196, 226, 248), selected ? 0.18f : 0.105f) },
        { 0.42f, D2DColorAlpha(RGB(126, 170, 206), selected ? 0.080f : 0.040f) },
        { 1.0f, D2DColorAlpha(RGB(255, 255, 255), 0.0f) }
    };
    if (SUCCEEDED(target->CreateGradientStopCollection(glow, ARRAYSIZE(glow), &glowStops)) && glowStops)
    {
        const auto props = D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(center.x - icon * 0.10f, center.y - icon * 0.12f),
            D2D1::Point2F(0.0f, 0.0f),
            icon * 0.72f,
            icon * 0.56f);
        target->CreateRadialGradientBrush(props, glowStops, &glowBrush);
    }
    if (glowBrush)
    {
        target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(center.x - icon * 0.10f, center.y - icon * 0.12f), icon * 0.72f, icon * 0.56f), glowBrush);
    }

    SafeRelease(glowBrush);
    SafeRelease(glowStops);
    SafeRelease(shadowBrush);
    SafeRelease(shadowStops);
}

void DrawAppTileSurface(HDC dc, const RECT& rect, TileVisualState state)
{
    if (state == TileVisualState::Normal) return;
    if (g_adaptivePolicy.solidSurface)
    {
        const bool emphasized = state == TileVisualState::KeyboardFocus
            || state == TileVisualState::Selected
            || state == TileVisualState::MultiSelected
            || state == TileVisualState::Pressed;
        DrawRoundedRect(
            dc,
            rect,
            WindowsColor(emphasized ? g_adaptivePolicy.focus : g_adaptivePolicy.surface),
            WindowsColor(g_adaptivePolicy.boundary),
            ScaleDip(14));
        return;
    }
    if (state == TileVisualState::KeyboardFocus)
    {
        DrawRoundedRect(dc, rect, RGB(42, 82, 118), RGB(130, 190, 255), 12);
        return;
    }
    COLORREF fill = RGB(28, 45, 64);
    COLORREF rim = RGB(82, 108, 136);
    if (state == TileVisualState::Selected) { fill = RGB(34, 82, 112); rim = RGB(112, 185, 226); }
    else if (state == TileVisualState::MultiSelected) { fill = RGB(45, 72, 116); rim = RGB(150, 174, 238); }
    else if (state == TileVisualState::Pressed)
    {
        const int pressLift = static_cast<int>(std::lround(g_motionFrame.press * 14.0));
        fill = RGB(22 + pressLift, 54 + pressLift, 82 + pressLift);
        rim = RGB(154 + static_cast<int>(std::lround(g_motionFrame.press * 24.0)), 210, 244);
    }
    else if (state == TileVisualState::DragSource) { fill = RGB(70, 62, 46); rim = RGB(210, 180, 116); }
    else if (state == TileVisualState::DropTarget) { fill = RGB(36, 78, 68); rim = RGB(116, 202, 174); }
    DrawRoundedRect(dc, rect, fill, rim, 12);
    if (state == TileVisualState::MultiSelected)
    {
        RECT inner = { rect.left + 3, rect.top + 3, rect.right - 3, rect.bottom - 3 };
        DrawRoundedRect(dc, inner, fill, RGB(205, 218, 255), 10);
    }
}

void DrawTextDirect(
    ID2D1DCRenderTarget* target,
    IDWriteTextFormat* format,
    const std::wstring& text,
    const RECT& rect,
    COLORREF color,
    DWRITE_TEXT_ALIGNMENT alignment,
    DWRITE_PARAGRAPH_ALIGNMENT paragraph,
    DWRITE_WORD_WRAPPING wrapping)
{
    ID2D1SolidColorBrush* brush = nullptr;
    target->CreateSolidColorBrush(D2DColor(color), &brush);
    if (!brush) return;
    format->SetTextAlignment(alignment);
    format->SetParagraphAlignment(paragraph);
    format->SetWordWrapping(wrapping);
    target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format, D2DRect(rect), brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    SafeRelease(brush);
}

float MeasureTextWidthDirect(IDWriteTextFormat* format, const std::wstring& text)
{
    if (!g_dwriteFactory || !format || text.empty()) return 0.0f;

    IDWriteTextLayout* layout = nullptr;
    HRESULT hr = g_dwriteFactory->CreateTextLayout(
        text.c_str(),
        static_cast<UINT32>(text.size()),
        format,
        4096.0f,
        64.0f,
        &layout);
    if (FAILED(hr) || !layout) return 0.0f;

    DWRITE_TEXT_METRICS metrics = {};
    layout->GetMetrics(&metrics);
    SafeRelease(layout);
    return metrics.widthIncludingTrailingWhitespace;
}

int MeasureTextWidthGdi(HDC dc, const std::wstring& text)
{
    if (text.empty()) return 0;
    SIZE size = {};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    return size.cx;
}

void UpdateSearchTextOffset(int caretWidth, int totalWidth, int visibleWidth)
{
    if (totalWidth <= visibleWidth)
    {
        g_searchTextOffset = 0;
        return;
    }
    const int margin = 6;
    if (caretWidth - g_searchTextOffset > visibleWidth - margin)
        g_searchTextOffset = caretWidth - visibleWidth + margin;
    else if (caretWidth - g_searchTextOffset < margin)
        g_searchTextOffset = std::max(0, caretWidth - margin);
    g_searchTextOffset = std::clamp(g_searchTextOffset, 0, std::max(0, totalWidth - visibleWidth + margin));
}

TileVisualState ResolveTileVisualState(const LaunchItem& item, int filteredIndex)
{
    if (g_dragActive && ContainsPath(g_dragSourcePaths, item.sourcePath)) return TileVisualState::DragSource;
    if (IsDropHintItem(item)) return TileVisualState::DropTarget;
    if (filteredIndex == g_pressedFilteredIndex) return TileVisualState::Pressed;
    if (!IsSpotlightMode() && g_launchpadState.IsEditing() && IsSelected(item.sourcePath))
    {
        return g_selectedSourcePaths.size() > 1 ? TileVisualState::MultiSelected : TileVisualState::Selected;
    }
    if (filteredIndex == g_selectedFilteredIndex
        && (IsSpotlightMode() ? g_spotlightState.Focus() == llp::interaction::FocusArea::Results : !g_searchInputActive))
    {
        return TileVisualState::KeyboardFocus;
    }
    if (filteredIndex == g_hoveredFilteredIndex) return TileVisualState::Hover;
    return TileVisualState::Normal;
}

RECT SearchCaretRect(const RECT& textRect, int prefixWidth)
{
    const int x = std::clamp(textRect.left + prefixWidth + 2, textRect.left + 1, textRect.right - 2);
    return { x, textRect.top + 15, x + 2, textRect.bottom - 15 };
}

void DrawSearchCaret(ID2D1DCRenderTarget* target, const RECT& textRect, int prefixWidth)
{
    if (!g_searchInputActive) return;
    ID2D1SolidColorBrush* brush = nullptr;
    const COLORREF caretColor = g_adaptivePolicy.solidSurface
        ? WindowsColor(g_searchInputActive ? g_adaptivePolicy.focusText : g_adaptivePolicy.text)
        : RGB(34, 54, 72);
    target->CreateSolidColorBrush(D2DColor(caretColor), &brush);
    if (brush)
    {
        target->FillRectangle(D2DRect(SearchCaretRect(textRect, prefixWidth)), brush);
    }
    SafeRelease(brush);
}

void DrawSearchCaret(HDC dc, const RECT& textRect, int prefixWidth)
{
    if (!g_searchInputActive) return;
    const RECT caret = SearchCaretRect(textRect, prefixWidth);
    const COLORREF caretColor = g_adaptivePolicy.solidSurface
        ? WindowsColor(g_searchInputActive ? g_adaptivePolicy.focusText : g_adaptivePolicy.text)
        : RGB(34, 54, 72);
    HBRUSH brush = CreateSolidBrush(caretColor);
    FillRect(dc, &caret, brush);
    DeleteObject(brush);
}

void DrawSearchSurface(ID2D1DCRenderTarget* target, const RECT& client)
{
    const RECT searchRect = SearchRect(client);
    const RECT textRect = SearchTextRect(searchRect);
    DrawSearchGlassSurface(target, searchRect, g_searchInputActive);
    if (IsSpotlightBaseLayerPass()) return;
    const std::wstring displayText = SearchDisplayText();
    const size_t displayCaret = std::min(g_searchInput.DisplayCaret(), displayText.size());
    const int caretWidth = static_cast<int>(std::ceil(MeasureTextWidthDirect(g_searchTextFormat, displayText.substr(0, displayCaret))));
    const int totalWidth = static_cast<int>(std::ceil(MeasureTextWidthDirect(g_searchTextFormat, displayText)));
    const int visibleWidth = std::max(1L, textRect.right - textRect.left - 4);
    UpdateSearchTextOffset(caretWidth, totalWidth, visibleWidth);
    RECT drawRect = { textRect.left - g_searchTextOffset, textRect.top, textRect.left - g_searchTextOffset + std::max(visibleWidth, totalWidth + 8), textRect.bottom };
    target->PushAxisAlignedClip(D2DRect(textRect), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (g_searchInput.HasSelection() && !g_searchInput.IsComposing())
    {
        const int selectionStart = static_cast<int>(std::ceil(MeasureTextWidthDirect(g_searchTextFormat, displayText.substr(0, g_searchInput.SelectionStart()))));
        const int selectionEnd = static_cast<int>(std::ceil(MeasureTextWidthDirect(g_searchTextFormat, displayText.substr(0, g_searchInput.SelectionEnd()))));
        RECT selectionRect = { drawRect.left + selectionStart, textRect.top + 8, drawRect.left + selectionEnd, textRect.bottom - 8 };
        ID2D1SolidColorBrush* selectionBrush = nullptr;
        target->CreateSolidColorBrush(
            g_adaptivePolicy.solidSurface
                ? D2DColor(WindowsColor(g_adaptiveEnvironment.systemHighlight))
                : D2DColorAlpha(RGB(58, 140, 255), 0.28f),
            &selectionBrush);
        if (selectionBrush) target->FillRectangle(D2DRect(selectionRect), selectionBrush);
        SafeRelease(selectionBrush);
    }
    DrawTextDirect(
        target,
        g_searchTextFormat,
        displayText,
        drawRect,
        g_adaptivePolicy.solidSurface
            ? WindowsColor(g_searchInputActive ? g_adaptivePolicy.focusText : g_adaptivePolicy.text)
            : (displayText.empty() ? RGB(110, 132, 150) : RGB(34, 54, 72)),
        DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_WORD_WRAPPING_NO_WRAP);
    if (g_searchInput.IsComposing() && g_searchInput.CompositionEnd() > g_searchInput.CompositionStart())
    {
        const int compositionStart = static_cast<int>(std::ceil(MeasureTextWidthDirect(g_searchTextFormat, displayText.substr(0, g_searchInput.CompositionStart()))));
        const int compositionEnd = static_cast<int>(std::ceil(MeasureTextWidthDirect(g_searchTextFormat, displayText.substr(0, g_searchInput.CompositionEnd()))));
        ID2D1SolidColorBrush* compositionBrush = nullptr;
        target->CreateSolidColorBrush(D2DColor(RGB(58, 120, 210)), &compositionBrush);
        if (compositionBrush)
        {
            target->DrawLine(
                D2D1::Point2F(static_cast<float>(drawRect.left + compositionStart), static_cast<float>(textRect.bottom - 10)),
                D2D1::Point2F(static_cast<float>(drawRect.left + compositionEnd), static_cast<float>(textRect.bottom - 10)),
                compositionBrush,
                1.5f);
        }
        SafeRelease(compositionBrush);
    }
    DrawSearchCaret(target, textRect, caretWidth - g_searchTextOffset);
    target->PopAxisAlignedClip();
}

void DrawSearchSurface(HDC dc, const RECT& client)
{
    HFONT searchFont = CreateFontW(ScaleTextDip(26), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    const RECT searchRect = SearchRect(client);
    const RECT textRect = SearchTextRect(searchRect);
    DrawSearchGlassSurface(dc, searchRect, g_searchInputActive);
    if (IsSpotlightBaseLayerPass())
    {
        DeleteObject(searchFont);
        return;
    }
    HGDIOBJ oldFont = SelectObject(dc, searchFont);
    const std::wstring displayText = SearchDisplayText();
    const size_t displayCaret = std::min(g_searchInput.DisplayCaret(), displayText.size());
    const int caretWidth = MeasureTextWidthGdi(dc, displayText.substr(0, displayCaret));
    const int totalWidth = MeasureTextWidthGdi(dc, displayText);
    const int visibleWidth = std::max(1L, textRect.right - textRect.left - 4);
    UpdateSearchTextOffset(caretWidth, totalWidth, visibleWidth);
    RECT drawRect = { textRect.left - g_searchTextOffset, textRect.top, textRect.left - g_searchTextOffset + std::max(visibleWidth, totalWidth + 8), textRect.bottom };
    const int savedDc = SaveDC(dc);
    IntersectClipRect(dc, textRect.left, textRect.top, textRect.right, textRect.bottom);
    if (g_searchInput.HasSelection() && !g_searchInput.IsComposing())
    {
        const int selectionStart = MeasureTextWidthGdi(dc, displayText.substr(0, g_searchInput.SelectionStart()));
        const int selectionEnd = MeasureTextWidthGdi(dc, displayText.substr(0, g_searchInput.SelectionEnd()));
        RECT selectionRect = { drawRect.left + selectionStart, textRect.top + 8, drawRect.left + selectionEnd, textRect.bottom - 8 };
        HBRUSH selectionBrush = CreateSolidBrush(
            g_adaptivePolicy.solidSurface
                ? WindowsColor(g_adaptiveEnvironment.systemHighlight)
                : RGB(188, 218, 250));
        FillRect(dc, &selectionRect, selectionBrush);
        DeleteObject(selectionBrush);
    }
    DrawTextClipped(
        dc,
        displayText,
        drawRect,
        DT_LEFT | DT_SINGLELINE | DT_VCENTER,
        g_adaptivePolicy.solidSurface
            ? WindowsColor(g_searchInputActive ? g_adaptivePolicy.focusText : g_adaptivePolicy.text)
            : (displayText.empty() ? RGB(110, 132, 150) : RGB(34, 54, 72)));
    if (g_searchInput.IsComposing() && g_searchInput.CompositionEnd() > g_searchInput.CompositionStart())
    {
        const int compositionStart = MeasureTextWidthGdi(dc, displayText.substr(0, g_searchInput.CompositionStart()));
        const int compositionEnd = MeasureTextWidthGdi(dc, displayText.substr(0, g_searchInput.CompositionEnd()));
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(58, 120, 210));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        MoveToEx(dc, drawRect.left + compositionStart, textRect.bottom - 10, nullptr);
        LineTo(dc, drawRect.left + compositionEnd, textRect.bottom - 10);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
    DrawSearchCaret(dc, textRect, caretWidth - g_searchTextOffset);
    RestoreDC(dc, savedDc);
    SelectObject(dc, oldFont);
    DeleteObject(searchFont);
}

void DrawSpotlightAuxiliary(ID2D1DCRenderTarget* target, const RECT& client)
{
    if (!IsSpotlightMode() || IsSpotlightBaseLayerPass()) return;
    const bool focused = g_spotlightState.Focus() == llp::interaction::FocusArea::Auxiliary;
    const RECT rect = SpotlightAuxiliaryRect(client);
    DrawRoundedRectDirect(
        target,
        rect,
        g_adaptivePolicy.solidSurface ? WindowsColor(focused ? g_adaptivePolicy.focus : g_adaptivePolicy.surface) : (focused ? RGB(110, 174, 232) : RGB(70, 91, 116)),
        g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : (focused ? RGB(224, 243, 255) : RGB(138, 164, 190)),
        static_cast<float>(ScaleDip(18)));
    DrawTextDirect(
        target,
        g_tileTextFormat,
        L"...",
        rect,
        g_adaptivePolicy.solidSurface ? WindowsColor(focused ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : (focused ? RGB(18, 48, 74) : RGB(232, 241, 250)),
        DWRITE_TEXT_ALIGNMENT_CENTER,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_WORD_WRAPPING_NO_WRAP);
}

void DrawSpotlightAuxiliary(HDC dc, const RECT& client)
{
    if (!IsSpotlightMode() || IsSpotlightBaseLayerPass()) return;
    const bool focused = g_spotlightState.Focus() == llp::interaction::FocusArea::Auxiliary;
    const RECT rect = SpotlightAuxiliaryRect(client);
    DrawRoundedRect(
        dc,
        rect,
        g_adaptivePolicy.solidSurface ? WindowsColor(focused ? g_adaptivePolicy.focus : g_adaptivePolicy.surface) : (focused ? RGB(110, 174, 232) : RGB(70, 91, 116)),
        g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : (focused ? RGB(224, 243, 255) : RGB(138, 164, 190)),
        ScaleDip(18));
    HFONT font = CreateFontW(ScaleTextDip(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    DrawTextClipped(dc, L"...", rect, DT_CENTER | DT_SINGLELINE | DT_VCENTER, g_adaptivePolicy.solidSurface ? WindowsColor(focused ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : (focused ? RGB(18, 48, 74) : RGB(232, 241, 250)));
    SelectObject(dc, oldFont);
    DeleteObject(font);
}

void DrawLaunchpadModeControl(ID2D1DCRenderTarget* target, const RECT& client)
{
    if (IsSpotlightMode() || IsSpotlightBaseLayerPass()) return;
    const bool editing = g_launchpadState.IsEditing();
    const RECT rect = LaunchpadEditRect(client);
    DrawRoundedRectDirect(
        target,
        rect,
        g_adaptivePolicy.solidSurface ? WindowsColor(editing ? g_adaptivePolicy.focus : g_adaptivePolicy.surface) : (editing ? RGB(86, 158, 224) : RGB(39, 57, 78)),
        g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : (editing ? RGB(220, 241, 255) : RGB(128, 151, 178)),
        static_cast<float>(ScaleDip(18)));
    DrawTextDirect(
        target,
        g_tileTextFormat,
        editing ? L"Done" : L"Edit",
        rect,
        g_adaptivePolicy.solidSurface ? WindowsColor(editing ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : (editing ? RGB(18, 48, 74) : RGB(232, 241, 250)),
        DWRITE_TEXT_ALIGNMENT_CENTER,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_WORD_WRAPPING_NO_WRAP);
}

void DrawLaunchpadModeControl(HDC dc, const RECT& client)
{
    if (IsSpotlightMode() || IsSpotlightBaseLayerPass()) return;
    const bool editing = g_launchpadState.IsEditing();
    const RECT rect = LaunchpadEditRect(client);
    DrawRoundedRect(
        dc,
        rect,
        g_adaptivePolicy.solidSurface ? WindowsColor(editing ? g_adaptivePolicy.focus : g_adaptivePolicy.surface) : (editing ? RGB(86, 158, 224) : RGB(39, 57, 78)),
        g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : (editing ? RGB(220, 241, 255) : RGB(128, 151, 178)),
        ScaleDip(18));
    HFONT font = CreateFontW(ScaleTextDip(15), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    DrawTextClipped(dc, editing ? L"Done" : L"Edit", rect, DT_CENTER | DT_SINGLELINE | DT_VCENTER, g_adaptivePolicy.solidSurface ? WindowsColor(editing ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : (editing ? RGB(18, 48, 74) : RGB(232, 241, 250)));
    SelectObject(dc, oldFont);
    DeleteObject(font);
}

void DrawOrganizationFeedback(HDC dc, const RECT& client)
{
    if (IsSpotlightMode() || g_organizationFeedback.text.empty()) return;
    const RECT rect = OrganizationFeedbackRect(client);
    DrawRoundedRect(
        dc,
        rect,
        g_adaptivePolicy.solidSurface
            ? WindowsColor(g_organizationFeedback.warning ? g_adaptivePolicy.focus : g_adaptivePolicy.surface)
            : (g_organizationFeedback.warning ? RGB(74, 52, 42) : RGB(34, 54, 70)),
        g_adaptivePolicy.solidSurface
            ? WindowsColor(g_adaptivePolicy.boundary)
            : (g_organizationFeedback.warning ? RGB(224, 170, 116) : RGB(118, 184, 226)),
        ScaleDip(16));
    RECT textRect = { rect.left + ScaleDip(18), rect.top + ScaleDip(5), rect.right - ScaleDip(18), rect.bottom - ScaleDip(5) };
    if (g_organizationFeedback.hasUndo) textRect.right = OrganizationUndoRect(client).left;
    HFONT font = CreateFontW(ScaleTextDip(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    DrawTextClipped(dc, g_organizationFeedback.text, textRect, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, g_adaptivePolicy.solidSurface ? WindowsColor(g_organizationFeedback.warning ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : RGB(242, 247, 252));
    if (g_organizationFeedback.hasUndo)
    {
        const RECT undoRect = OrganizationUndoRect(client);
        HPEN divider = CreatePen(PS_SOLID, std::max(1, ScaleDip(1)), g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : RGB(104, 142, 174));
        HGDIOBJ oldPen = SelectObject(dc, divider);
        MoveToEx(dc, undoRect.left, undoRect.top + ScaleDip(10), nullptr);
        LineTo(dc, undoRect.left, undoRect.bottom - ScaleDip(10));
        SelectObject(dc, oldPen);
        DeleteObject(divider);
        DrawTextClipped(dc, Text(L"Undo", L"撤销"), undoRect, DT_CENTER | DT_SINGLELINE | DT_VCENTER, g_adaptivePolicy.solidSurface ? WindowsColor(g_organizationFeedback.warning ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : RGB(156, 216, 255));
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
}

struct PendingIconDraw
{
    HICON icon = nullptr;
    int x = 0;
    int y = 0;
    int size = 0;
    BYTE alpha = 255;
};

bool GetIconOpaqueBounds(HICON icon, RECT& bounds, int& width, int& height)
{
    ICONINFO iconInfo = {};
    if (!icon || !GetIconInfo(icon, &iconInfo)) return false;

    bool foundBounds = false;
    BITMAP bitmap = {};
    HBITMAP colorBitmap = iconInfo.hbmColor;
    if (colorBitmap && GetObject(colorBitmap, sizeof(bitmap), &bitmap) == sizeof(bitmap))
    {
        width = bitmap.bmWidth;
        height = bitmap.bmHeight;
        if (width > 0 && height > 0)
        {
            BITMAPINFO info = {};
            info.bmiHeader.biSize = sizeof(info.bmiHeader);
            info.bmiHeader.biWidth = width;
            info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;

            std::vector<DWORD> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
            HDC scanDc = CreateCompatibleDC(nullptr);
            if (scanDc && GetDIBits(scanDc, colorBitmap, 0, height, pixels.data(), &info, DIB_RGB_COLORS) == height)
            {
                int minX = width;
                int minY = height;
                int maxX = -1;
                int maxY = -1;
                for (int y = 0; y < height; ++y)
                {
                    for (int x = 0; x < width; ++x)
                    {
                        const DWORD pixel = pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
                        const BYTE alpha = static_cast<BYTE>((pixel >> 24) & 0xFF);
                        if (alpha <= 12) continue;
                        minX = std::min(minX, x);
                        minY = std::min(minY, y);
                        maxX = std::max(maxX, x);
                        maxY = std::max(maxY, y);
                    }
                }

                if (maxX >= minX && maxY >= minY)
                {
                    bounds.left = std::max(0, minX - 2);
                    bounds.top = std::max(0, minY - 2);
                    bounds.right = std::min(width, maxX + 3);
                    bounds.bottom = std::min(height, maxY + 3);
                    foundBounds = true;
                }
            }
            if (scanDc) DeleteDC(scanDc);
        }
    }

    if (iconInfo.hbmColor) DeleteObject(iconInfo.hbmColor);
    if (iconInfo.hbmMask) DeleteObject(iconInfo.hbmMask);
    return foundBounds;
}

bool GetCachedIconOpaqueBounds(HICON icon, RECT& bounds, int& width, int& height)
{
    auto found = std::find_if(g_iconBoundsCache.begin(), g_iconBoundsCache.end(), [&](const IconOpaqueBoundsCacheEntry& entry) {
        return entry.icon == icon;
    });
    if (found != g_iconBoundsCache.end())
    {
        bounds = found->bounds;
        width = found->width;
        height = found->height;
        return found->hasBounds;
    }

    const bool hasBounds = GetIconOpaqueBounds(icon, bounds, width, height);
    g_iconBoundsCache.push_back({ icon, hasBounds, bounds, width, height });
    return hasBounds;
}

bool DrawIconWithAlpha(HDC dc, int x, int y, HICON icon, int size, BYTE alpha)
{
    if (alpha == 255)
    {
        return DrawIconEx(dc, x, y, icon, size, size, 0, nullptr, DI_NORMAL) != FALSE;
    }

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC iconDc = CreateCompatibleDC(dc);
    bool drawn = false;
    if (bitmap && iconDc && bits)
    {
        std::memset(bits, 0, static_cast<size_t>(size) * static_cast<size_t>(size) * sizeof(DWORD));
        HGDIOBJ oldBitmap = SelectObject(iconDc, bitmap);
        DrawIconEx(iconDc, 0, 0, icon, size, size, 0, nullptr, DI_NORMAL);
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA };
        drawn = AlphaBlend(dc, x, y, size, size, iconDc, 0, 0, size, size, blend) != FALSE;
        SelectObject(iconDc, oldBitmap);
    }

    if (bitmap) DeleteObject(bitmap);
    if (iconDc) DeleteDC(iconDc);
    return drawn;
}

void DrawFittedIcon(HDC dc, int x, int y, HICON icon, int size, BYTE alpha = 255)
{
    RECT opaqueBounds = {};
    int sourceWidth = 0;
    int sourceHeight = 0;
    if (!GetCachedIconOpaqueBounds(icon, opaqueBounds, sourceWidth, sourceHeight))
    {
        DrawIconWithAlpha(dc, x, y, icon, size, alpha);
        return;
    }

    const int cropWidth = opaqueBounds.right - opaqueBounds.left;
    const int cropHeight = opaqueBounds.bottom - opaqueBounds.top;
    if (cropWidth <= 0 || cropHeight <= 0 || sourceWidth <= 0 || sourceHeight <= 0)
    {
        DrawIconWithAlpha(dc, x, y, icon, size, alpha);
        return;
    }

    const bool hasMeaningfulPadding = cropWidth < static_cast<int>(sourceWidth * 0.86)
        || cropHeight < static_cast<int>(sourceHeight * 0.86);
    if (!hasMeaningfulPadding)
    {
        DrawIconWithAlpha(dc, x, y, icon, size, alpha);
        return;
    }

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = sourceWidth;
    info.bmiHeader.biHeight = -sourceHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC sourceDc = CreateCompatibleDC(dc);
    bool drawn = false;
    if (bitmap && sourceDc && bits)
    {
        std::memset(bits, 0, static_cast<size_t>(sourceWidth) * static_cast<size_t>(sourceHeight) * sizeof(DWORD));
        HGDIOBJ oldBitmap = SelectObject(sourceDc, bitmap);
        DrawIconEx(sourceDc, 0, 0, icon, sourceWidth, sourceHeight, 0, nullptr, DI_NORMAL);

        const double scale = std::min(size / static_cast<double>(cropWidth), size / static_cast<double>(cropHeight));
        const int targetWidth = std::max(1, static_cast<int>(std::round(cropWidth * scale)));
        const int targetHeight = std::max(1, static_cast<int>(std::round(cropHeight * scale)));
        const int targetX = x + (size - targetWidth) / 2;
        const int targetY = y + (size - targetHeight) / 2;
        const int previousMode = SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA };
        drawn = AlphaBlend(
            dc,
            targetX,
            targetY,
            targetWidth,
            targetHeight,
            sourceDc,
            opaqueBounds.left,
            opaqueBounds.top,
            cropWidth,
            cropHeight,
            blend) != FALSE;
        SetStretchBltMode(dc, previousMode);
        SelectObject(sourceDc, oldBitmap);
    }

    if (bitmap) DeleteObject(bitmap);
    if (sourceDc) DeleteDC(sourceDc);

    if (!drawn)
    {
        DrawIconWithAlpha(dc, x, y, icon, size, alpha);
    }
}

void DrawDragFeedback(HDC dc)
{
    if (!g_dragActive) return;

    if (g_dragMode == DragMode::Region && g_regionDropTarget.valid)
    {
        for (const auto& regionHit : g_regionHits)
        {
            if (CompareStringOrdinal(regionHit.regionId.c_str(), -1, g_regionDropTarget.regionId.c_str(), -1, TRUE) != CSTR_EQUAL) continue;
            const int y = g_regionDropTarget.insertAfter ? regionHit.headerBounds.bottom + 3 : regionHit.headerBounds.top - 3;
            RECT marker = { regionHit.headerBounds.left, y, regionHit.headerBounds.right, y + 6 };
            DrawRoundedRect(dc, marker, RGB(78, 88, 102), RGB(142, 154, 170), 4);
            break;
        }

        RECT ghost = { g_dragCurrent.x + 16, g_dragCurrent.y + 16, g_dragCurrent.x + 180, g_dragCurrent.y + 58 };
        DrawRoundedRect(dc, ghost, RGB(42, 56, 76), RGB(120, 185, 255), 12);
        RECT text = { ghost.left + 12, ghost.top + 4, ghost.right - 12, ghost.bottom - 4 };
        DrawTextClipped(dc, RegionName(g_regionDragId), text, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, RGB(242, 248, 255));
        return;
    }

    if (!g_dropTarget.valid) return;

    RECT ghost = { g_dragCurrent.x + 16, g_dragCurrent.y + 16, g_dragCurrent.x + 162, g_dragCurrent.y + 58 };
    DrawRoundedRect(dc, ghost, RGB(42, 52, 66), RGB(132, 148, 168), 12);
    if (g_dragFilteredIndex >= 0 && g_dragFilteredIndex < static_cast<int>(g_filtered.size()))
    {
        RECT text = { ghost.left + 12, ghost.top + 4, ghost.right - 12, ghost.bottom - 4 };
        const auto label = g_dragSourcePaths.size() > 1
            ? std::to_wstring(g_dragSourcePaths.size()) + L" apps"
            : g_items[g_filtered[g_dragFilteredIndex]].displayName;
        DrawTextClipped(dc, label, text, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, RGB(242, 248, 255));
    }
}

void DrawSubtleSelectionOutline(HDC dc, const RECT& rect);

void DrawSelectionBox(HDC dc)
{
    if (!g_selectionBoxActive) return;

    RECT rect = SelectionViewportRect();
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width < 2 || height < 2) return;

    DrawSubtleSelectionOutline(dc, rect);
}

void DrawSubtleSelectionOutline(HDC dc, const RECT& rect)
{
    HPEN outerPen = CreatePen(PS_SOLID, 1, RGB(74, 88, 104));
    HPEN innerPen = CreatePen(PS_SOLID, 1, RGB(150, 166, 182));
    HGDIOBJ oldPen = SelectObject(dc, outerPen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    Rectangle(dc, rect.left, rect.top, rect.right, rect.bottom);
    SelectObject(dc, innerPen);
    Rectangle(dc, rect.left + 1, rect.top + 1, rect.right - 1, rect.bottom - 1);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(innerPen);
    DeleteObject(outerPen);
}

struct RenderLayoutMetrics
{
    int tileSize = 0;
    int gap = 0;
    int left = 0;
    int right = 0;
    int columns = 1;
    int initialY = 0;
    RECT contentClip = {};
    bool groupByRegion = true;
};

RenderLayoutMetrics CreateRenderLayoutMetrics(const RECT& client)
{
    const auto sceneMetrics = CurrentSceneMetrics(client);
    RenderLayoutMetrics metrics = {};
    metrics.tileSize = sceneMetrics.tileSizePx;
    metrics.gap = sceneMetrics.gapPx;
    metrics.left = sceneMetrics.contentLeftPx;
    metrics.right = client.right - metrics.left;
    metrics.columns = CalculateColumnCount(client);
    metrics.initialY = sceneMetrics.initialContentTopPx - g_scrollOffset;
    metrics.contentClip = WinMetricsRect(sceneMetrics.contentClip);
    metrics.groupByRegion = SearchCommittedText().empty();
    return metrics;
}

void ResetRenderHitState()
{
    g_hits.clear();
    g_regionHits.clear();
}

void RenderFrameDirect2D(ID2D1DCRenderTarget* target, const RECT& client)
{
    DrawGlassBackground(target, client);
    DrawSearchSurface(target, client);
    DrawLaunchpadModeControl(target, client);
}

void RenderFrameGdi(HDC dc, const RECT& client)
{
    DrawGlassBackground(dc, client);
    DrawSearchSurface(dc, client);
    DrawLaunchpadModeControl(dc, client);
}

void RenderDeferredIconOverlay(HDC dc, const RECT& client, const std::vector<PendingIconDraw>& pendingIcons)
{
    int savedDc = SaveDC(dc);
    const RECT contentClip = ContentClipRect(client);
    HRGN clip = CreateRectRgn(contentClip.left, contentClip.top, contentClip.right, contentClip.bottom);
    SelectClipRgn(dc, clip);
    for (const auto& icon : pendingIcons)
    {
        DrawFittedIcon(dc, icon.x, icon.y, icon.icon, icon.size, icon.alpha);
    }
    DrawDragFeedback(dc);
    DrawSelectionBox(dc);
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
    RestoreDC(dc, savedDc);
}

void DrawFavoriteBadge(ID2D1DCRenderTarget* target, const RECT& bounds)
{
    DrawTextDirect(
        target,
        g_iconTextFormat,
        L"\xE735",
        bounds,
        RGB(255, 210, 92),
        DWRITE_TEXT_ALIGNMENT_CENTER,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_WORD_WRAPPING_NO_WRAP);
    if (SpotlightFallbackPaintEvidenceEnabled())
    {
        ++g_spotlightFallbackPaintEvidence.favoriteBadgeCount;
    }
}

void DrawFavoriteBadge(HDC dc, const RECT& bounds)
{
    DrawTextClipped(
        dc,
        L"\xE735",
        bounds,
        DT_CENTER | DT_SINGLELINE | DT_VCENTER,
        RGB(255, 210, 92));
    if (SpotlightFallbackPaintEvidenceEnabled())
    {
        ++g_spotlightFallbackPaintEvidence.favoriteBadgeCount;
    }
}

bool PaintContentDirect2D(HDC dc, const RECT& client)
{
    if (!InitializeDirectRenderer()) return false;

    if (!g_d2dDcRenderTarget)
    {
        auto props = D2D1::RenderTargetProperties(
            IsSpotlightMode() ? D2D1_RENDER_TARGET_TYPE_SOFTWARE : D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        if (FAILED(g_d2dFactory->CreateDCRenderTarget(&props, &g_d2dDcRenderTarget)) || !g_d2dDcRenderTarget)
        {
            return false;
        }
    }

    ID2D1DCRenderTarget* target = g_d2dDcRenderTarget;
    if (FAILED(target->BindDC(dc, &client)))
    {
        return false;
    }

    ResetRenderHitState();
    std::vector<PendingIconDraw> pendingIcons;
    const RenderLayoutMetrics metrics = CreateRenderLayoutMetrics(client);
    const bool baseLayerOnly = IsSpotlightBaseLayerPass();

    target->BeginDraw();
    RenderFrameDirect2D(target, client);

    target->PushAxisAlignedClip(D2DRect(metrics.contentClip), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const auto scene = BuildCurrentSceneGeometry(client);
    g_contentHeight = scene.contentHeight;
    for (const auto& region : scene.regions)
    {
        const RECT bounds = WinRect(region.viewportBounds);
        if (IsRegionSelected(region.regionId))
        {
            RECT selectedRect = { bounds.left, bounds.top - ScaleDip(4), bounds.right, bounds.top + ScaleDip(32) };
            DrawRoundedRectDirect(
                target,
                selectedRect,
                g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.focus) : RGB(30, 66, 96),
                g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : RGB(118, 178, 238),
                static_cast<float>(ScaleDip(10)));
        }
        if (!baseLayerOnly)
        {
            if (SpotlightFallbackPaintEvidenceEnabled())
            {
                ++g_spotlightFallbackPaintEvidence.regionHeaderCount;
            }
            RECT headerRect = { bounds.left + ScaleDip(8), bounds.top, bounds.right, bounds.bottom };
            DrawTextDirect(target, g_headerTextFormat, RegionName(region.regionId), headerRect, g_adaptivePolicy.solidSurface ? WindowsColor(IsRegionSelected(region.regionId) ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : RGB(220, 232, 248), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        g_regionHits.push_back({ bounds, bounds, region.regionId });
    }
    if (scene.items.empty() && scene.regions.empty() && !baseLayerOnly)
    {
        RECT emptyRect = { metrics.left, metrics.initialY + ScaleDip(60), metrics.right, metrics.initialY + ScaleDip(120) };
        const bool initialSpotlight = IsSpotlightMode() && SearchCommittedText().empty();
        DrawTextDirect(
            target,
            g_headerTextFormat,
            initialSpotlight ? L"Type to search" : L"No matching apps",
            emptyRect,
            g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.text) : (initialSpotlight ? RGB(138, 164, 190) : RGB(210, 220, 235)),
            DWRITE_TEXT_ALIGNMENT_CENTER,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
            DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    for (const auto& slot : scene.items)
    {
        if (slot.filteredIndex < 0 || slot.filteredIndex >= static_cast<int>(g_filtered.size())) continue;
        auto& item = g_items[g_filtered[slot.filteredIndex]];
        RECT visualTileRect = WinRect(slot.viewportBounds);
        const bool hideTileForDrag = ShouldHideTileForDragPreview(item);
        if (!hideTileForDrag) ApplyDragAvoidanceOffset(visualTileRect, item, metrics.tileSize, metrics.gap, metrics.columns);
        auto regionHit = std::find_if(g_regionHits.begin(), g_regionHits.end(), [&](const RegionHit& hit) {
            return CompareStringOrdinal(hit.regionId.c_str(), -1, item.regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
        });
        if (!hideTileForDrag && regionHit != g_regionHits.end()) regionHit->bounds.bottom = std::max(regionHit->bounds.bottom, visualTileRect.bottom + metrics.gap);
        if (!hideTileForDrag && visualTileRect.bottom >= ContentClipTop() && visualTileRect.top <= client.bottom)
        {
            const TileVisualState visualState = IsSpotlightMode()
                ? (g_spotlightState.Focus() == llp::interaction::FocusArea::Results
                        && slot.filteredIndex == g_spotlightState.FocusedResultIndex()
                    ? TileVisualState::KeyboardFocus
                    : TileVisualState::Normal)
                : ResolveTileVisualState(item, slot.filteredIndex);
            const bool emphasizedIcon = visualState != TileVisualState::Normal && visualState != TileVisualState::Hover;
            if (!IsSpotlightMode() || visualState == TileVisualState::KeyboardFocus)
            {
                DrawAppTileSurface(target, visualTileRect, visualState);
            }
            if (!baseLayerOnly)
            {
                if (SpotlightFallbackPaintEvidenceEnabled())
                {
                    g_spotlightFallbackPaintEvidence.itemStableIds.push_back(item.stableId);
                    g_spotlightFallbackPaintEvidence.itemTitles.push_back(item.displayName);
                    g_spotlightFallbackPaintEvidence.itemBounds.push_back(visualTileRect);
                    g_spotlightFallbackPaintEvidence.itemIconTops.push_back(visualTileRect.top + 8);
                    g_spotlightFallbackPaintEvidence.itemTitleTops.push_back(
                        visualTileRect.bottom - std::max(36, CurrentSceneMetrics(client).tileFontPx * 2));
                }
                if (!IsSpotlightMode()) DrawIconBackplateDirect(target, visualTileRect, emphasizedIcon);
                QueueItemIcon(item);
                if (item.icon)
                {
                    const int icon = IconSizePx();
                    const int iconX = visualTileRect.left + (metrics.tileSize - icon) / 2;
                    const int iconY = visualTileRect.top + (IsSpotlightMode() ? 8 : ScaleDip(14));
                    pendingIcons.push_back({ item.icon, iconX, iconY, icon, DragIconAlphaForItem(item) });
                }
                const auto sceneMetrics = CurrentSceneMetrics(client);
                RECT labelRect = IsSpotlightMode()
                    ? RECT{
                        visualTileRect.left,
                        visualTileRect.bottom - std::max(36, sceneMetrics.tileFontPx * 2),
                        visualTileRect.right,
                        visualTileRect.bottom }
                    : RECT{
                        visualTileRect.left + ScaleDip(8),
                        visualTileRect.top + IconSizePx() + ScaleDip(24),
                        visualTileRect.right - ScaleDip(8),
                        visualTileRect.bottom - ScaleDip(8) };
                const bool emphasized = visualState == TileVisualState::KeyboardFocus
                    || visualState == TileVisualState::Selected
                    || visualState == TileVisualState::MultiSelected
                    || visualState == TileVisualState::Pressed;
                const COLORREF labelColor = g_adaptivePolicy.solidSurface
                    ? WindowsColor(emphasized ? g_adaptivePolicy.focusText : g_adaptivePolicy.text)
                    : (IsDropHintItem(item) ? RGB(168, 184, 202) : RGB(238, 244, 252));
                DrawTextDirect(
                    target,
                    g_tileTextFormat,
                    item.displayName,
                    labelRect,
                    labelColor,
                    IsSpotlightMode() ? DWRITE_TEXT_ALIGNMENT_LEADING : DWRITE_TEXT_ALIGNMENT_CENTER,
                    DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
                    DWRITE_WORD_WRAPPING_WRAP);
                if (!IsSpotlightMode() && g_searchHistory.Get(item.stableId).favorite)
                {
                    RECT favoriteRect = { visualTileRect.right - ScaleDip(30), visualTileRect.top + ScaleDip(6), visualTileRect.right - ScaleDip(8), visualTileRect.top + ScaleDip(28) };
                    DrawFavoriteBadge(target, favoriteRect);
                }
            }
            g_hits.push_back({ visualTileRect, slot.filteredIndex });
        }
        g_contentHeight = std::max(g_contentHeight, static_cast<int>(visualTileRect.bottom) + g_scrollOffset + metrics.gap + ScaleDip(44));
    }

    target->PopAxisAlignedClip();
    DrawSpotlightAuxiliary(target, client);
    DrawSoftWindowEdge(target, client);

    const HRESULT drawn = target->EndDraw();
    if (FAILED(drawn))
    {
        SafeRelease(g_spotlightBackdropD2dBitmap);
        SafeRelease(g_d2dDcRenderTarget);
        return false;
    }

    if (!baseLayerOnly)
    {
        RenderDeferredIconOverlay(dc, client, pendingIcons);
        DrawOrganizationFeedback(dc, client);
    }
    TrimResidentIcons();
    return true;
}

void PaintContent(HDC dc, const RECT& client)
{
    ResetRenderHitState();
    const RenderLayoutMetrics metrics = CreateRenderLayoutMetrics(client);
    const bool baseLayerOnly = IsSpotlightBaseLayerPass();
    RenderFrameGdi(dc, client);

    HFONT tileFont = CreateFontW(ScaleTextDip(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT headerFont = CreateFontW(ScaleTextDip(18), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT iconFont = CreateFontW(ScaleTextDip(17), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe Fluent Icons");

    const int savedDc = SaveDC(dc);
    HRGN contentClip = CreateRectRgn(metrics.contentClip.left, metrics.contentClip.top, metrics.contentClip.right, metrics.contentClip.bottom);
    SelectClipRgn(dc, contentClip);

    SelectObject(dc, headerFont);
    const auto scene = BuildCurrentSceneGeometry(client);
    g_contentHeight = scene.contentHeight;
    for (const auto& region : scene.regions)
    {
        const RECT bounds = WinRect(region.viewportBounds);
        if (IsRegionSelected(region.regionId))
        {
            RECT selectedRect = { bounds.left, bounds.top - ScaleDip(4), bounds.right, bounds.top + ScaleDip(32) };
            DrawRoundedRect(
                dc,
                selectedRect,
                g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.focus) : RGB(30, 66, 96),
                g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.boundary) : RGB(118, 178, 238),
                ScaleDip(10));
        }
        if (!baseLayerOnly)
        {
            if (SpotlightFallbackPaintEvidenceEnabled())
            {
                ++g_spotlightFallbackPaintEvidence.regionHeaderCount;
            }
            RECT headerRect = { bounds.left + ScaleDip(8), bounds.top, bounds.right, bounds.bottom };
            DrawTextClipped(dc, RegionName(region.regionId), headerRect, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, g_adaptivePolicy.solidSurface ? WindowsColor(IsRegionSelected(region.regionId) ? g_adaptivePolicy.focusText : g_adaptivePolicy.text) : RGB(220, 232, 248));
        }
        g_regionHits.push_back({ bounds, bounds, region.regionId });
    }
    if (scene.items.empty() && scene.regions.empty() && !baseLayerOnly)
    {
        RECT emptyRect = { metrics.left, metrics.initialY + ScaleDip(60), metrics.right, metrics.initialY + ScaleDip(120) };
        const bool initialSpotlight = IsSpotlightMode() && SearchCommittedText().empty();
        DrawTextClipped(
            dc,
            initialSpotlight ? L"Type to search" : L"No matching apps",
            emptyRect,
            DT_CENTER | DT_SINGLELINE | DT_VCENTER,
            g_adaptivePolicy.solidSurface ? WindowsColor(g_adaptivePolicy.text) : (initialSpotlight ? RGB(138, 164, 190) : RGB(210, 220, 235)));
    }
    for (const auto& slot : scene.items)
    {
        if (slot.filteredIndex < 0 || slot.filteredIndex >= static_cast<int>(g_filtered.size())) continue;
        auto& item = g_items[g_filtered[slot.filteredIndex]];
        RECT visualTileRect = WinRect(slot.viewportBounds);
        const bool hideTileForDrag = ShouldHideTileForDragPreview(item);
        if (!hideTileForDrag) ApplyDragAvoidanceOffset(visualTileRect, item, metrics.tileSize, metrics.gap, metrics.columns);
        auto regionHit = std::find_if(g_regionHits.begin(), g_regionHits.end(), [&](const RegionHit& hit) {
            return CompareStringOrdinal(hit.regionId.c_str(), -1, item.regionId.c_str(), -1, TRUE) == CSTR_EQUAL;
        });
        if (!hideTileForDrag && regionHit != g_regionHits.end()) regionHit->bounds.bottom = std::max(regionHit->bounds.bottom, visualTileRect.bottom + metrics.gap);
        if (!hideTileForDrag && visualTileRect.bottom >= ContentClipTop() && visualTileRect.top <= client.bottom)
        {
            const TileVisualState visualState = IsSpotlightMode()
                ? (g_spotlightState.Focus() == llp::interaction::FocusArea::Results
                        && slot.filteredIndex == g_spotlightState.FocusedResultIndex()
                    ? TileVisualState::KeyboardFocus
                    : TileVisualState::Normal)
                : ResolveTileVisualState(item, slot.filteredIndex);
            if (!IsSpotlightMode() || visualState == TileVisualState::KeyboardFocus)
            {
                DrawAppTileSurface(dc, visualTileRect, visualState);
            }
            if (!baseLayerOnly)
            {
                if (SpotlightFallbackPaintEvidenceEnabled())
                {
                    g_spotlightFallbackPaintEvidence.itemStableIds.push_back(item.stableId);
                    g_spotlightFallbackPaintEvidence.itemTitles.push_back(item.displayName);
                    g_spotlightFallbackPaintEvidence.itemBounds.push_back(visualTileRect);
                    g_spotlightFallbackPaintEvidence.itemIconTops.push_back(visualTileRect.top + 8);
                    g_spotlightFallbackPaintEvidence.itemTitleTops.push_back(
                        visualTileRect.bottom - std::max(36, CurrentSceneMetrics(client).tileFontPx * 2));
                }
                QueueItemIcon(item);
                if (item.icon)
                {
                    const int icon = IconSizePx();
                    const int iconX = visualTileRect.left + (metrics.tileSize - icon) / 2;
                    const int iconY = visualTileRect.top + (IsSpotlightMode() ? 8 : ScaleDip(14));
                    DrawFittedIcon(dc, iconX, iconY, item.icon, icon, DragIconAlphaForItem(item));
                }
                SelectObject(dc, tileFont);
                const auto sceneMetrics = CurrentSceneMetrics(client);
                RECT labelRect = IsSpotlightMode()
                    ? RECT{
                        visualTileRect.left,
                        visualTileRect.bottom - std::max(36, sceneMetrics.tileFontPx * 2),
                        visualTileRect.right,
                        visualTileRect.bottom }
                    : RECT{
                        visualTileRect.left + ScaleDip(8),
                        visualTileRect.top + IconSizePx() + ScaleDip(24),
                        visualTileRect.right - ScaleDip(8),
                        visualTileRect.bottom - ScaleDip(8) };
                const bool emphasized = visualState == TileVisualState::KeyboardFocus
                    || visualState == TileVisualState::Selected
                    || visualState == TileVisualState::MultiSelected
                    || visualState == TileVisualState::Pressed;
                const COLORREF labelColor = g_adaptivePolicy.solidSurface
                    ? WindowsColor(emphasized ? g_adaptivePolicy.focusText : g_adaptivePolicy.text)
                    : (IsDropHintItem(item) ? RGB(168, 184, 202) : RGB(238, 244, 252));
                DrawTextClipped(
                    dc,
                    item.displayName,
                    labelRect,
                    (IsSpotlightMode() ? DT_LEFT : DT_CENTER) | DT_WORDBREAK | DT_END_ELLIPSIS,
                    labelColor);
                if (!IsSpotlightMode() && g_searchHistory.Get(item.stableId).favorite)
                {
                    RECT favoriteRect = { visualTileRect.right - ScaleDip(30), visualTileRect.top + ScaleDip(6), visualTileRect.right - ScaleDip(8), visualTileRect.top + ScaleDip(28) };
                    SelectObject(dc, iconFont);
                    DrawFavoriteBadge(dc, favoriteRect);
                }
            }
            g_hits.push_back({ visualTileRect, slot.filteredIndex });
        }
        g_contentHeight = std::max(g_contentHeight, static_cast<int>(visualTileRect.bottom) + g_scrollOffset + metrics.gap + ScaleDip(44));
    }

    if (!baseLayerOnly)
    {
        DrawDragFeedback(dc);
        DrawSelectionBox(dc);
    }
    SelectClipRgn(dc, nullptr);
    DeleteObject(contentClip);
    RestoreDC(dc, savedDc);
    DrawSpotlightAuxiliary(dc, client);
    DrawOrganizationFeedback(dc, client);
    DrawSoftWindowEdge(dc, client);
    TrimResidentIcons();

    DeleteObject(tileFont);
    DeleteObject(headerFont);
    DeleteObject(iconFont);
}

void ReleaseSpotlightLayerBuffer()
{
    if (g_spotlightLayerBuffer.baseDc && g_spotlightLayerBuffer.oldBaseBitmap)
    {
        SelectObject(g_spotlightLayerBuffer.baseDc, g_spotlightLayerBuffer.oldBaseBitmap);
    }
    if (g_spotlightLayerBuffer.fullDc && g_spotlightLayerBuffer.oldFullBitmap)
    {
        SelectObject(g_spotlightLayerBuffer.fullDc, g_spotlightLayerBuffer.oldFullBitmap);
    }
    if (g_spotlightLayerBuffer.baseBitmap) DeleteObject(g_spotlightLayerBuffer.baseBitmap);
    if (g_spotlightLayerBuffer.fullBitmap) DeleteObject(g_spotlightLayerBuffer.fullBitmap);
    if (g_spotlightLayerBuffer.baseDc) DeleteDC(g_spotlightLayerBuffer.baseDc);
    if (g_spotlightLayerBuffer.fullDc) DeleteDC(g_spotlightLayerBuffer.fullDc);
    g_spotlightLayerBuffer = {};
    g_spotlightLayerDirty = true;
}

bool EnsureSpotlightLayerBuffer(int width, int height)
{
    if (width <= 0 || height <= 0) return false;
    if (g_spotlightLayerBuffer.baseDc
        && g_spotlightLayerBuffer.fullDc
        && g_spotlightLayerBuffer.baseBitmap
        && g_spotlightLayerBuffer.fullBitmap
        && g_spotlightLayerBuffer.baseBits
        && g_spotlightLayerBuffer.fullBits
        && g_spotlightLayerBuffer.width == width
        && g_spotlightLayerBuffer.height == height)
    {
        return true;
    }

    ReleaseSpotlightLayerBuffer();

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) return false;

    g_spotlightLayerBuffer.baseDc = CreateCompatibleDC(screenDc);
    g_spotlightLayerBuffer.fullDc = CreateCompatibleDC(screenDc);
    g_spotlightLayerBuffer.baseBitmap = CreateDIBSection(screenDc, &info, DIB_RGB_COLORS, &g_spotlightLayerBuffer.baseBits, nullptr, 0);
    g_spotlightLayerBuffer.fullBitmap = CreateDIBSection(screenDc, &info, DIB_RGB_COLORS, &g_spotlightLayerBuffer.fullBits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (!g_spotlightLayerBuffer.baseDc
        || !g_spotlightLayerBuffer.fullDc
        || !g_spotlightLayerBuffer.baseBitmap
        || !g_spotlightLayerBuffer.fullBitmap
        || !g_spotlightLayerBuffer.baseBits
        || !g_spotlightLayerBuffer.fullBits)
    {
        ReleaseSpotlightLayerBuffer();
        return false;
    }

    g_spotlightLayerBuffer.oldBaseBitmap = SelectObject(g_spotlightLayerBuffer.baseDc, g_spotlightLayerBuffer.baseBitmap);
    g_spotlightLayerBuffer.oldFullBitmap = SelectObject(g_spotlightLayerBuffer.fullDc, g_spotlightLayerBuffer.fullBitmap);
    g_spotlightLayerBuffer.width = width;
    g_spotlightLayerBuffer.height = height;
    g_spotlightLayerDirty = true;
    return true;
}

void ApplySpotlightPerPixelAlpha(DWORD* basePixels, DWORD* fullPixels, int width, int height)
{
    if (!basePixels || !fullPixels || width <= 0 || height <= 0) return;
    const RECT client = { 0, 0, width, height };
    const auto metrics = CurrentSceneMetrics(client);
    llp::spotlight::AlphaParameters parameters;
    parameters.cornerRadiusPx = ScaleDip(SpotlightCornerRadius);
    parameters.contentClip = metrics.contentClip;
    parameters.auxiliary = metrics.auxiliary;
    parameters.featherSizePx = SpotlightContentFeatherSize;
    parameters.glassAlpha = SpotlightGlassAlpha;
    llp::spotlight::ApplyAlpha(reinterpret_cast<const std::uint32_t*>(basePixels),
        reinterpret_cast<std::uint32_t*>(fullPixels), width, height, parameters);
}

RECT SpotlightOwnershipProbeRect(int width, int height)
{
    return { 2, 2, std::min(width, 18), std::min(height, 18) };
}

bool SpotlightOwnershipProbeEnabled()
{
    return SpotlightDevelopmentFlowProbeEnabled()
        && CommandLineHasArgument(L"--spotlight-ownership-probe");
}

bool SpotlightDevelopmentFlowProbeEnabled()
{
    return g_spotlightFlowProbe.active
        && CompareStringOrdinal(
            LLP_BUILD_CHANNEL_WIDE, -1, L"development", -1, TRUE) == CSTR_EQUAL;
}

bool SpotlightTransparentTransitionFailureProbeEnabled()
{
    return SpotlightDevelopmentFlowProbeEnabled()
        && CommandLineHasArgument(L"--spotlight-force-transparent-transition-failure");
}

bool SpotlightHideSceneRaceProbeEnabled()
{
    return SpotlightDevelopmentFlowProbeEnabled()
        && CommandLineHasArgument(L"--spotlight-force-hide-scene-race");
}

std::wstring SpotlightLatestHideRaceProbeMode()
{
    if (!SpotlightDevelopmentFlowProbeEnabled()) return L"";
    const auto mode = CommandLineValue(L"--spotlight-force-latest-hide-race");
    if (CompareStringOrdinal(mode.c_str(), -1, L"show-hide", -1, TRUE) == CSTR_EQUAL) return L"show-hide";
    if (CompareStringOrdinal(mode.c_str(), -1, L"submit-hide", -1, TRUE) == CSTR_EQUAL) return L"submit-hide";
    return L"";
}

bool SpotlightComposeHideLifetimeProbeEnabled()
{
    return SpotlightDevelopmentFlowProbeEnabled()
        && CommandLineHasArgument(L"--spotlight-force-compose-hide-lifetime");
}

bool SpotlightSelfCaptureProbeEnabled()
{
    return SpotlightDevelopmentFlowProbeEnabled()
        && CommandLineHasArgument(L"--spotlight-force-self-capture-evidence");
}

bool SpotlightFallbackPaintEvidenceEnabled()
{
    return SpotlightOwnershipProbeEnabled();
}

void StampSpotlightOwnershipProbe(DWORD* pixels, int width, int height)
{
    if (!pixels || !SpotlightOwnershipProbeEnabled()) return;
    const RECT marker = SpotlightOwnershipProbeRect(width, height);
    for (int y = marker.top; y < marker.bottom; ++y)
    {
        for (int x = marker.left; x < marker.right; ++x)
        {
            pixels[static_cast<size_t>(y) * width + x] = 0xFFFF00FF;
        }
    }
}

bool PaintIntoDib(HDC dc, const RECT& client, bool glassBaseOnly)
{
    if (!glassBaseOnly && SpotlightFallbackPaintEvidenceEnabled())
    {
        g_spotlightFallbackPaintEvidence = {};
    }
    g_spotlightLayerBasePass = glassBaseOnly;
    const bool drawn = PaintContentDirect2D(dc, client);
    if (!drawn)
    {
        if (!glassBaseOnly && SpotlightFallbackPaintEvidenceEnabled())
        {
            g_spotlightFallbackPaintEvidence = {};
        }
        PaintContent(dc, client);
    }
    g_spotlightLayerBasePass = false;
    return true;
}

bool PaintSpotlightLayeredWindow(bool repaint)
{
    if (!g_hwnd || !IsSpotlightMode()) return false;

    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const int width = std::max(1, static_cast<int>(client.right - client.left));
    const int height = std::max(1, static_cast<int>(client.bottom - client.top));
    if (!EnsureSpotlightLayerBuffer(width, height)) return false;

    if (repaint || g_spotlightLayerDirty)
    {
        const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * sizeof(DWORD);
        std::memset(g_spotlightLayerBuffer.baseBits, 0, bytes);
        std::memset(g_spotlightLayerBuffer.fullBits, 0, bytes);

        PaintIntoDib(g_spotlightLayerBuffer.baseDc, client, true);
        PaintIntoDib(g_spotlightLayerBuffer.fullDc, client, false);
        ApplySpotlightPerPixelAlpha(
            reinterpret_cast<DWORD*>(g_spotlightLayerBuffer.baseBits),
            reinterpret_cast<DWORD*>(g_spotlightLayerBuffer.fullBits),
            width,
            height);
        StampSpotlightOwnershipProbe(
            reinterpret_cast<DWORD*>(g_spotlightLayerBuffer.fullBits),
            width,
            height);
        g_spotlightLayerDirty = false;
    }

    RECT windowRect = {};
    GetWindowRect(g_hwnd, &windowRect);
    POINT dst = { windowRect.left, windowRect.top };
    POINT src = { 0, 0 };
    SIZE size = { width, height };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, g_spotlightPaintOpacity, AC_SRC_ALPHA };
    HDC screenDc = GetDC(nullptr);
    if (!screenDc) return false;
    const BOOL updated = UpdateLayeredWindow(g_hwnd, screenDc, &dst, &size, g_spotlightLayerBuffer.fullDc, &src, 0, &blend, ULW_ALPHA);
    ReleaseDC(nullptr, screenDc);
    if (updated) g_spotlightLayerBuffer.directPixelsTransparent = false;
    return updated != FALSE;
}

bool PresentTransparentSpotlightDirectLayer()
{
    if (!g_hwnd || !IsSpotlightMode()) return false;

    if (SpotlightTransparentTransitionFailureProbeEnabled()
        && !g_spotlightDirectTransitionFailureEvidence.injected)
    {
        g_spotlightDirectTransitionFailureEvidence.injected = true;
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }

    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const int width = std::max(1, static_cast<int>(client.right - client.left));
    const int height = std::max(1, static_cast<int>(client.bottom - client.top));
    if (!EnsureSpotlightLayerBuffer(width, height)) return false;
    if (g_spotlightLayerBuffer.directPixelsTransparent) return true;

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) return false;
    HDC transparentDc = CreateCompatibleDC(screenDc);
    void* transparentBits = nullptr;
    HBITMAP transparentBitmap = CreateDIBSection(
        screenDc, &info, DIB_RGB_COLORS, &transparentBits, nullptr, 0);
    if (!transparentDc || !transparentBitmap || !transparentBits)
    {
        if (transparentBitmap) DeleteObject(transparentBitmap);
        if (transparentDc) DeleteDC(transparentDc);
        ReleaseDC(nullptr, screenDc);
        return false;
    }

    HGDIOBJ oldBitmap = SelectObject(transparentDc, transparentBitmap);
    // User32 hit-tests this layered bitmap, not the visible DComp surface.
    // Alpha zero would let real mouse input pass through the entire glass.
    // Keep only a minimal rounded input mask; retain the original fallback
    // buffers until UpdateLayeredWindow succeeds, including on failure.
    llp::spotlight::FillCompositionHitMask(
        reinterpret_cast<std::uint32_t*>(transparentBits), width, height,
        ScaleDip(SpotlightCornerRadius));
    RECT windowRect = {};
    GetWindowRect(g_hwnd, &windowRect);
    POINT dst = { windowRect.left, windowRect.top };
    POINT src = { 0, 0 };
    SIZE size = { width, height };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    const BOOL updated = UpdateLayeredWindow(
        g_hwnd, screenDc, &dst, &size, transparentDc, &src, 0, &blend, ULW_ALPHA);

    SelectObject(transparentDc, oldBitmap);
    DeleteObject(transparentBitmap);
    DeleteDC(transparentDc);
    ReleaseDC(nullptr, screenDc);
    if (updated) g_spotlightLayerBuffer.directPixelsTransparent = true;
    return updated != FALSE;
}

void RequestSearchRepaint(HWND hwnd, bool erase)
{
    if (!IsWindowVisible(hwnd)) return;
    if (IsSpotlightMode())
    {
        SubmitMaterialSceneIfVisible();
        const auto diagnostics = g_materialRenderer.SnapshotDiagnostics();
        if (diagnostics.path == llp::material::RenderPath::HighFidelity
            && (diagnostics.state == llp::material::LifecycleState::Live
                || diagnostics.state == llp::material::LifecycleState::FrozenEvidence))
        {
            InvalidateRect(hwnd, nullptr, erase ? TRUE : FALSE);
            return;
        }
        g_spotlightLayerDirty = true;
        PaintSpotlightLayeredWindow(true);
        return;
    }

    InvalidateRect(hwnd, nullptr, erase ? TRUE : FALSE);
}

void PaintWindow(HWND hwnd)
{
    if (!IsWindowVisible(hwnd))
    {
        PAINTSTRUCT ps = {};
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return;
    }
    if (IsSpotlightMode())
    {
        const auto diagnostics = g_materialRenderer.SnapshotDiagnostics();
        if (diagnostics.path == llp::material::RenderPath::HighFidelity
            && (diagnostics.state == llp::material::LifecycleState::Live
                || diagnostics.state == llp::material::LifecycleState::FrozenEvidence))
        {
            PAINTSTRUCT ps = {};
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return;
        }
        PAINTSTRUCT ps = {};
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        PaintSpotlightLayeredWindow();
        return;
    }

    PAINTSTRUCT ps = {};
    HDC screenDc = BeginPaint(hwnd, &ps);
    RECT client = {};
    GetClientRect(hwnd, &client);

    HDC memoryDc = CreateCompatibleDC(screenDc);
    HBITMAP bitmap = CreateCompatibleBitmap(screenDc, client.right - client.left, client.bottom - client.top);
    HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);

    if (!PaintContentDirect2D(memoryDc, client))
    {
        PaintContent(memoryDc, client);
    }
    BitBlt(screenDc, 0, 0, client.right - client.left, client.bottom - client.top, memoryDc, 0, 0, SRCCOPY);

    if (g_spotlightFlowProbe.launchpadModeTransitionPaintInProgress)
    {
        g_spotlightFlowProbe.launchpadModeTransitionPaintObserved = true;
    }

    SelectObject(memoryDc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memoryDc);
    EndPaint(hwnd, &ps);
}

void ClampScroll()
{
    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const int clientHeight = static_cast<int>(client.bottom - client.top);
    const int maxScroll = std::max(0, g_contentHeight - clientHeight + 24);
    g_scrollOffset = std::clamp(g_scrollOffset, 0, maxScroll);
}

int CalculateColumnCount(const RECT& client)
{
    return BuildCurrentSceneGeometry(client).columns;
}

bool EstimateTileBoundsForFilteredIndex(int targetFilteredIndex, RECT& bounds)
{
    if (targetFilteredIndex < 0 || targetFilteredIndex >= static_cast<int>(g_filtered.size())) return false;

    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const auto scene = BuildCurrentSceneGeometry(client);
    const auto* item = scene.FindItem(targetFilteredIndex);
    if (!item) return false;
    bounds = WinRect(item->viewportBounds);
    return true;
}

void ScrollSelectedIntoView()
{
    RECT bounds = {};
    if (!EstimateTileBoundsForFilteredIndex(g_selectedFilteredIndex, bounds)) return;

    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const int topLimit = ContentClipTop();
    const int bottomLimit = client.bottom - 24;
    if (bounds.top < topLimit)
    {
        g_scrollOffset -= topLimit - bounds.top;
    }
    else if (bounds.bottom > bottomLimit)
    {
        g_scrollOffset += bounds.bottom - bottomLimit;
    }
    ClampScroll();
}

void ApplySpotlightInteractionState(bool scrollFocusedResult)
{
    if (!IsSpotlightMode()) return;
    const auto currentFocus = g_spotlightState.Focus();
    const double now = MotionNowMs();
    if (!g_motionFocusInitialized || currentFocus != g_motionFocusArea)
    {
        if (g_motionFocusInitialized) g_motionTimeline.Press(now);
        g_motionFocusInitialized = true;
        g_motionFocusArea = currentFocus;
    }
    g_selectedFilteredIndex = g_spotlightState.FocusedResultIndex();
    if (g_spotlightFlowProbe.active
        && g_selectedFilteredIndex >= 0
        && g_selectedFilteredIndex < static_cast<int>(g_filtered.size()))
    {
        g_spotlightFlowProbe.focusedResultPaths.push_back(g_items[g_filtered[g_selectedFilteredIndex]].sourcePath);
    }
    g_searchInputActive = g_spotlightState.Focus() == llp::interaction::FocusArea::Search;
    if (scrollFocusedResult && g_selectedFilteredIndex >= 0) ScrollSelectedIntoView();
    if (g_searchInputActive) UpdateImeWindowPosition(g_hwnd);
    g_searchAccessibility.NotifyFocusChanged();
    RequestSearchRepaint(g_hwnd, false);
    ApplyMotionFrame();
}

bool EnterSpotlightResults()
{
    if (!IsSpotlightMode() || !g_spotlightState.EnterResults()) return false;
    ApplySpotlightInteractionState(true);
    return true;
}

bool MoveSpotlightResult(llp::interaction::Direction direction)
{
    if (!IsSpotlightMode()) return false;
    RECT client = {};
    GetClientRect(g_hwnd, &client);
    if (!g_spotlightState.MoveResult(direction, CalculateColumnCount(client))) return false;
    ApplySpotlightInteractionState(true);
    return true;
}

void SelectFilteredIndex(int index)
{
    if (g_filtered.empty()) return;
    g_selectedFilteredIndex = std::clamp(index, 0, static_cast<int>(g_filtered.size()) - 1);
    if (IsSpotlightMode())
    {
        g_spotlightState.FocusResult(g_selectedFilteredIndex);
        ApplySpotlightInteractionState(true);
        return;
    }
    g_searchInputActive = false;
    g_searchAccessibility.NotifyFocusChanged();
    const auto& item = g_items[g_filtered[g_selectedFilteredIndex]];
    if (g_launchpadState.IsEditing()) SetSingleSelection(item.sourcePath);
    else ClearAllSelection();
    ScrollSelectedIntoView();
    RequestSearchRepaint(g_hwnd, false);
}

void MoveSelectionHorizontal(int delta)
{
    if (g_filtered.empty()) return;
    SelectFilteredIndex(g_selectedFilteredIndex + delta);
}

void MoveSelectionVertical(int delta)
{
    if (g_filtered.empty()) return;
    RECT client = {};
    GetClientRect(g_hwnd, &client);
    const int columns = CalculateColumnCount(client);
    if (!IsSpotlightMode() && delta < 0 && g_selectedFilteredIndex >= 0 && g_selectedFilteredIndex < columns)
    {
        ActivateSearchInput();
        RequestSearchRepaint(g_hwnd, false);
        return;
    }
    SelectFilteredIndex(g_selectedFilteredIndex + delta * columns);
}

std::wstring GetControlText(HWND hwnd, int controlId, int maxChars = 2048)
{
    std::wstring value(static_cast<size_t>(maxChars), L'\0');
    const int length = GetDlgItemTextW(hwnd, controlId, value.data(), maxChars);
    value.resize(std::max(0, length));
    return value;
}

void SetControlText(HWND hwnd, SettingsControlId id, const std::wstring& value)
{
    SetDlgItemTextW(hwnd, ControlId(id), value.c_str());
}

HFONT UiFont()
{
    if (!g_uiFont)
    {
        g_uiFont = CreateFontW(-llp::geometry::ScaleTextDip(16, static_cast<int>(g_settingsDpi), g_adaptivePolicy.textScalePercent), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    }
    return g_uiFont;
}

HWND ApplyControlFont(HWND control)
{
    if (control)
    {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(UiFont()), TRUE);
        SetWindowTheme(control, L"Explorer", nullptr);
    }
    return control;
}

LRESULT CALLBACK HotkeyEditSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR subclassId, DWORD_PTR data)
{
    (void)subclassId;
    (void)data;

    switch (message)
    {
    case WM_GETDLGCODE:
        if (lParam)
        {
            const auto* key = reinterpret_cast<const MSG*>(lParam);
            if (key->wParam == VK_TAB || key->wParam == VK_ESCAPE || key->wParam == VK_RETURN) return 0;
        }
        return DLGC_WANTALLKEYS;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    {
        const std::wstring hotkey = FormatHotkeyFromKeyPress(wParam);
        if (!hotkey.empty())
        {
            SetWindowTextW(hwnd, hotkey.c_str());
            SendMessageW(hwnd, EM_SETSEL, hotkey.size(), hotkey.size());
            return 0;
        }
        break;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, HotkeyEditSubclassProc, HotkeyEditSubclassId);
        break;
    }

    return DefSubclassProc(hwnd, message, wParam, lParam);
}

HWND CreateSettingsLabel(HWND parent, SettingsControlId id, int x, int y)
{
    return ApplyControlFont(CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, x, y + 5, 150, 24, parent, reinterpret_cast<HMENU>(ControlId(id)), g_instance, nullptr));
}

HWND CreateSettingsEdit(HWND parent, SettingsControlId id, int x, int y, int width)
{
    HWND edit = ApplyControlFont(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, width, 26, parent, reinterpret_cast<HMENU>(ControlId(id)), g_instance, nullptr));
    if (id == SettingsControlId::Hotkey && edit)
    {
        SetWindowSubclass(edit, HotkeyEditSubclassProc, HotkeyEditSubclassId, 0);
    }
    return edit;
}

HWND CreateSettingsCombo(HWND parent, SettingsControlId id, int x, int y, int width)
{
    return ApplyControlFont(CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, x, y, width, 140, parent, reinterpret_cast<HMENU>(ControlId(id)), g_instance, nullptr));
}

void ResetDisplayModeCombo(HWND hwnd, const std::wstring& language)
{
    HWND combo = GetDlgItem(hwnd, ControlId(SettingsControlId::DisplayMode));
    const int current = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(IsChineseLanguage(language) ? L"启动台" : L"Launchpad"));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(IsChineseLanguage(language) ? L"聚焦" : L"Spotlight"));
    SendMessageW(combo, CB_SETCURSEL, current == 1 ? 1 : 0, 0);
}

void ResetLanguageCombo(HWND hwnd)
{
    HWND combo = GetDlgItem(hwnd, ControlId(SettingsControlId::Language));
    const int current = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English"));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"中文"));
    SendMessageW(combo, CB_SETCURSEL, current == 1 ? 1 : 0, 0);
}

void ResetIconSizeCombo(HWND hwnd, const std::wstring& language)
{
    HWND combo = GetDlgItem(hwnd, ControlId(SettingsControlId::IconSize));
    const int current = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(IsChineseLanguage(language) ? L"小" : L"Small"));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(IsChineseLanguage(language) ? L"中" : L"Medium"));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(IsChineseLanguage(language) ? L"大" : L"Large"));
    SendMessageW(combo, CB_SETCURSEL, current >= 0 ? current : 1, 0);
}

void SetIconSizeSelection(HWND hwnd)
{
    const int index = g_settings.iconSize <= 44
        ? 0
        : (g_settings.iconSize >= 64 ? 2 : 1);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::IconSize), CB_SETCURSEL, index, 0);
}

std::wstring SettingsWindowLanguage(HWND hwnd)
{
    HWND combo = GetDlgItem(hwnd, ControlId(SettingsControlId::Language));
    const int index = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    return index == 1 ? L"Chinese" : L"English";
}

const wchar_t* SettingsText(HWND hwnd, const wchar_t* english, const wchar_t* chinese)
{
    return IsChineseLanguage(SettingsWindowLanguage(hwnd)) ? chinese : english;
}

int GlassPresetIndex(const std::wstring& preset)
{
    if (ContainsIgnoreCase(preset, L"Frosted")) return 1;
    if (ContainsIgnoreCase(preset, L"Tinted")) return 2;
    if (ContainsIgnoreCase(preset, L"Custom")) return 3;
    return 0;
}

std::wstring GlassPresetNameFromIndex(int index)
{
    if (index == 1) return L"Frosted";
    if (index == 2) return L"Tinted";
    if (index == 3) return L"Custom";
    return L"Crystal";
}

void ApplyGlassPresetValues(Settings& s, int presetIndex)
{
    s.glassPreset = GlassPresetNameFromIndex(presetIndex);
    if (presetIndex == 0) { s.glassBlurPercent = 6; s.glassTintPercent = 2; s.glassRefractionPx = 30; s.glassRimPercent = 95; }
    else if (presetIndex == 1) { s.glassBlurPercent = 34; s.glassTintPercent = 10; s.glassRefractionPx = 20; s.glassRimPercent = 75; }
    else if (presetIndex == 2) { s.glassBlurPercent = 62; s.glassTintPercent = 24; s.glassRefractionPx = 14; s.glassRimPercent = 60; }
}

void ResetGlassPresetCombo(HWND hwnd, const std::wstring& language)
{
    HWND combo = GetDlgItem(hwnd, ControlId(SettingsControlId::GlassPreset));
    if (!combo) return;
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    if (IsChineseLanguage(language))
    {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"清澈水滴 (Crystal)"));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"柔焦冰晶 (Frosted)"));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"深雾磨砂 (Tinted)"));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"自定义 (Custom)"));
    }
    else
    {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Crystal (Ultra-clear)"));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Frosted (Balanced)"));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Tinted (Deep Frost)"));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Custom"));
    }
    SendMessageW(combo, CB_SETCURSEL, GlassPresetIndex(g_settings.glassPreset), 0);
}

void ApplyLanguageToSettingsWindow(HWND hwnd)
{
    const auto language = SettingsWindowLanguage(hwnd);
    SetWindowTextW(hwnd, IsChineseLanguage(language) ? L"LightLaunchpad 设置" : L"LightLaunchpad Settings");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::FolderLabel), IsChineseLanguage(language) ? L"启动台文件夹" : L"Launchpad folder");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::HotkeyLabel), IsChineseLanguage(language) ? L"快捷键" : L"Hotkey");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::IconSizeLabel), IsChineseLanguage(language) ? L"APP 大小" : L"App size");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::DisplayModeLabel), IsChineseLanguage(language) ? L"打开方式" : L"Open mode");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::LanguageLabel), IsChineseLanguage(language) ? L"语言" : L"Language");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::SpotlightSizeLabel), IsChineseLanguage(language) ? L"聚焦窗口大小" : L"Spotlight size");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::AppSpacingLabel), IsChineseLanguage(language) ? L"APP 间距" : L"App spacing");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::WheelSensitivityLabel), IsChineseLanguage(language) ? L"滚轮灵敏度" : L"Wheel sensitivity");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::StartWithWindows), IsChineseLanguage(language) ? L"随 Windows 启动" : L"Start with Windows");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::ResetSearchOnOpen), IsChineseLanguage(language) ? L"打开时清空搜索栏" : L"Reset search on open");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::DiagnosticsLabel), IsChineseLanguage(language) ? L"关于与诊断" : L"About & Diagnostics");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::Save), IsChineseLanguage(language) ? L"完成" : L"Done");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::Apply), IsChineseLanguage(language) ? L"保存更改" : L"Save changes");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::Cancel), IsChineseLanguage(language) ? L"关闭" : L"Close");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::Browse), IsChineseLanguage(language) ? L"浏览…" : L"Browse…");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::ShowRecentAndFavorites), IsChineseLanguage(language) ? L"空搜索显示最近使用与收藏" : L"Show recent apps and favorites when search is empty");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::TrackLaunchHistory), IsChineseLanguage(language) ? L"在本机记录启动历史" : L"Keep launch history on this device");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::ReduceMotion), IsChineseLanguage(language) ? L"减少动态效果（始终尊重系统设置）" : L"Reduce motion (system preference is always respected)");
    const bool evRunning = llp::everything::IsEverythingRunning();
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::EnableEverythingSearch),
        IsChineseLanguage(language)
            ? (evRunning ? L"启用 Everything 全盘文件搜索（已连接）" : L"启用 Everything 全盘文件搜索（未检测到标准版）")
            : (evRunning ? L"Enable Everything file search (Connected)" : L"Enable Everything file search (Not detected)"));
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::GlassPresetLabel), IsChineseLanguage(language) ? L"液态玻璃模式预设" : L"Liquid Glass preset");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::GlassBlurLabel), IsChineseLanguage(language) ? L"玻璃模糊度 (0–100%)" : L"Glass blur (0–100%)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::GlassTintLabel), IsChineseLanguage(language) ? L"玻璃雾度 / 着色 (0–60%)" : L"Glass tint / haze (0–60%)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::GlassRefractionLabel), IsChineseLanguage(language) ? L"边缘折射强度 (0–45 px)" : L"Edge refraction (0–45 px)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::GlassRimLabel), IsChineseLanguage(language) ? L"镜面边缘高光 (0–100%)" : L"Specular rim light (0–100%)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::MouseBiasLabel), IsChineseLanguage(language) ? L"聚焦向鼠标偏移强度 (0–100%，0 为居中)" : L"Cursor position bias (0–100%, 0 = centered)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::EnableInputStats), IsChineseLanguage(language) ? L"启用本地键鼠统计（纯本地聚合计数，绝不记录输入文本）" : L"Enable local input stats (aggregate counts only, zero text logged)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::ClearInputStats), IsChineseLanguage(language) ? L"清空键鼠统计数据" : L"Clear input stats");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::ClearHistory), IsChineseLanguage(language) ? L"清除启动历史（保留收藏）" : L"Clear launch history (keep favorites)");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::CategoryAccessibilityLabel), IsChineseLanguage(language) ? L"设置分类" : L"Settings categories");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::WidthAccessibilityLabel), IsChineseLanguage(language) ? L"Spotlight 宽度" : L"Spotlight width");
    SetDlgItemTextW(hwnd, ControlId(SettingsControlId::HeightAccessibilityLabel), IsChineseLanguage(language) ? L"Spotlight 高度" : L"Spotlight height");
    const wchar_t* english[] = { L"General", L"Search & Hotkey", L"Appearance", L"Apps & Layout", L"Input Stats", L"Advanced" };
    const wchar_t* chinese[] = { L"常规", L"搜索与热键", L"外观", L"应用与布局", L"键鼠统计", L"高级" };
    HWND category = GetDlgItem(hwnd, ControlId(SettingsControlId::Category));
    SendMessageW(category, LB_RESETCONTENT, 0, 0);
    for (int page = 0; page < 6; ++page)
        SendMessageW(category, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(IsChineseLanguage(language) ? chinese[page] : english[page]));
    SendMessageW(category, LB_SETCURSEL, g_settings.lastSettingsPage, 0);
    ResetIconSizeCombo(hwnd, language);
    ResetDisplayModeCombo(hwnd, language);
    ResetGlassPresetCombo(hwnd, language);
}

void PopulateSettingsWindow(HWND hwnd)
{
    const bool wasUpdating = g_settingsUpdating;
    g_settingsUpdating = true;
    SetControlText(hwnd, SettingsControlId::LaunchpadFolder, g_settings.launchpadFolder);
    SetControlText(hwnd, SettingsControlId::Hotkey, g_settings.hotkey);
    SetControlText(hwnd, SettingsControlId::SpotlightWidth, std::to_wstring(g_settings.spotlightWidth));
    SetControlText(hwnd, SettingsControlId::SpotlightHeight, std::to_wstring(g_settings.spotlightHeight));
    SetControlText(hwnd, SettingsControlId::AppSpacing, std::to_wstring(g_settings.appSpacing));
    SetControlText(hwnd, SettingsControlId::WheelSensitivity, FormatDouble(g_settings.wheelSensitivity));
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::Language), CB_SETCURSEL, IsChineseLanguage(g_settings.language) ? 1 : 0, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::StartWithWindows), BM_SETCHECK, g_settings.startWithWindows ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::ResetSearchOnOpen), BM_SETCHECK, g_settings.resetSearchOnOpen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::ShowRecentAndFavorites), BM_SETCHECK, g_settings.showRecentAndFavorites ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::TrackLaunchHistory), BM_SETCHECK, g_settings.trackLaunchHistory ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::ReduceMotion), BM_SETCHECK, g_settings.reduceMotion ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::EnableEverythingSearch), BM_SETCHECK, g_settings.enableEverythingSearch ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::EnableInputStats), BM_SETCHECK, g_settings.enableInputStats ? BST_CHECKED : BST_UNCHECKED, 0);
    llp::stats::UpdateInputStatsPanel(GetDlgItem(hwnd, ControlId(SettingsControlId::InputStatsCanvas)),
        g_inputStats.GetSnapshot(), g_adaptivePolicy.darkMode, IsChineseLanguage(g_settings.language), static_cast<int>(g_settingsDpi));
    SetControlText(hwnd, SettingsControlId::GlassBlur, std::to_wstring(g_settings.glassBlurPercent));
    SetControlText(hwnd, SettingsControlId::GlassTint, std::to_wstring(g_settings.glassTintPercent));
    SetControlText(hwnd, SettingsControlId::GlassRefraction, std::to_wstring(g_settings.glassRefractionPx));
    SetControlText(hwnd, SettingsControlId::GlassRim, std::to_wstring(g_settings.glassRimPercent));
    SetControlText(hwnd, SettingsControlId::MouseBias, std::to_wstring(g_settings.spotlightMouseBiasPercent));
    EnableWindow(GetDlgItem(hwnd, ControlId(SettingsControlId::ClearHistory)),
        g_searchHistoryLoaded && g_searchHistoryWritable && !g_historyPersistence.PendingClearRequestId());
    SetControlText(hwnd, SettingsControlId::DiagnosticsSummary, BuildDiagnosticsSummary());
    ApplyLanguageToSettingsWindow(hwnd);
    // The combo must contain its localized choices before restoring a value.
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::DisplayMode), CB_SETCURSEL, IsSpotlightMode() ? 1 : 0, 0);
    SetIconSizeSelection(hwnd);
    SetControlText(hwnd, SettingsControlId::Status, g_settingsStatus.empty()
        ? SettingsText(hwnd, L"Changes are saved automatically after validation.", L"更改通过验证后自动保存。") : g_settingsStatus);
    g_settingsUpdating = wasUpdating;
}

Settings ReadSettingsWindowCandidate(HWND hwnd)
{
    Settings candidate = g_settings;
    candidate.launchpadFolder = Trim(GetControlText(hwnd, ControlId(SettingsControlId::LaunchpadFolder)));
    candidate.hotkey = NormalizeHotkeyText(GetControlText(hwnd, ControlId(SettingsControlId::Hotkey)));
    if (candidate.launchpadFolder.empty())
    {
        const auto profile = GetUserProfilePath();
        candidate.launchpadFolder = profile.empty() ? L"Launchpad" : JoinPath(profile, L"Launchpad");
    }
    // The catalog's directory-creation API requires a fully qualified path.
    // Resolve the same value that will be persisted, preserving its casing.
    const DWORD pathLength = GetFullPathNameW(candidate.launchpadFolder.c_str(), 0, nullptr, nullptr);
    if (pathLength)
    {
        std::vector<wchar_t> fullPath(static_cast<size_t>(pathLength) + 1, L'\0');
        const DWORD copied = GetFullPathNameW(candidate.launchpadFolder.c_str(), static_cast<DWORD>(fullPath.size()), fullPath.data(), nullptr);
        if (copied && copied < fullPath.size()) candidate.launchpadFolder.assign(fullPath.data(), copied);
    }
    if (candidate.hotkey.empty()) candidate.hotkey = L"Alt+D";

    const int displayIndex = static_cast<int>(SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::DisplayMode), CB_GETCURSEL, 0, 0));
    const int languageIndex = static_cast<int>(SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::Language), CB_GETCURSEL, 0, 0));
    const int iconSizeIndex = static_cast<int>(SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::IconSize), CB_GETCURSEL, 0, 0));
    candidate.displayMode = displayIndex == 1 ? L"Spotlight" : L"Launchpad";
    candidate.language = languageIndex == 1 ? L"Chinese" : L"English";
    candidate.iconSize = iconSizeIndex == 0 ? 42 : (iconSizeIndex == 2 ? 72 : 56);
    candidate.spotlightWidth = NormalizeSpotlightWidth(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::SpotlightWidth)).c_str()));
    candidate.spotlightHeight = NormalizeSpotlightHeight(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::SpotlightHeight)).c_str()));
    candidate.appSpacing = NormalizeAppSpacing(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::AppSpacing)).c_str()));
    candidate.wheelSensitivity = NormalizeWheelSensitivity(std::wcstod(GetControlText(hwnd, ControlId(SettingsControlId::WheelSensitivity)).c_str(), nullptr));
    candidate.startWithWindows = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::StartWithWindows), BM_GETCHECK, 0, 0) == BST_CHECKED;
    candidate.resetSearchOnOpen = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::ResetSearchOnOpen), BM_GETCHECK, 0, 0) == BST_CHECKED;
    candidate.showRecentAndFavorites = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::ShowRecentAndFavorites), BM_GETCHECK, 0, 0) == BST_CHECKED;
    candidate.trackLaunchHistory = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::TrackLaunchHistory), BM_GETCHECK, 0, 0) == BST_CHECKED;
    candidate.reduceMotion = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::ReduceMotion), BM_GETCHECK, 0, 0) == BST_CHECKED;
    candidate.enableEverythingSearch = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::EnableEverythingSearch), BM_GETCHECK, 0, 0) == BST_CHECKED;
    candidate.enableInputStats = SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::EnableInputStats), BM_GETCHECK, 0, 0) == BST_CHECKED;
    const int presetIndex = static_cast<int>(SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::GlassPreset), CB_GETCURSEL, 0, 0));
    candidate.glassPreset = GlassPresetNameFromIndex(presetIndex >= 0 ? presetIndex : 0);
    candidate.glassBlurPercent = std::clamp(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::GlassBlur)).c_str()), 0, 100);
    candidate.glassTintPercent = std::clamp(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::GlassTint)).c_str()), 0, 60);
    candidate.glassRefractionPx = std::clamp(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::GlassRefraction)).c_str()), 0, 45);
    candidate.glassRimPercent = std::clamp(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::GlassRim)).c_str()), 0, 100);
    candidate.spotlightMouseBiasPercent = std::clamp(_wtoi(GetControlText(hwnd, ControlId(SettingsControlId::MouseBias)).c_str()), 0, 100);
    return candidate;
}

void LayoutSettingsWindow(HWND hwnd)
{
    SettingsUpdateGuard updatingGuard;
    RECT client = {};
    GetClientRect(hwnd, &client);
    llp::geometry::SettingsMetricsRequest request;
    request.clientWidthPx = static_cast<int>(client.right - client.left);
    request.dpi = static_cast<int>(g_settingsDpi);
    request.textScalePercent = g_adaptivePolicy.textScalePercent;
    const auto metrics = llp::geometry::BuildSettingsMetrics(request);
    const int dpi = static_cast<int>(g_settingsDpi);
    const auto dip = [&](int value) { return llp::geometry::ScaleDip(value, dpi); };
    const auto textDip = [&](int value) { return llp::geometry::ScaleTextDip(value, dpi, g_adaptivePolicy.textScalePercent); };
    const auto move = [&](SettingsControlId id, int x, int y, int width, int height) {
        HWND control = GetDlgItem(hwnd, ControlId(id));
        if (!control) return;
        MoveWindow(control, x, y - g_settingsScrollOffset, std::max(1, width), std::max(1, height), TRUE);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(UiFont()), TRUE);
    };
    const int labelHeight = std::max(metrics.controlHeightPx, textDip(20) + dip(4));
    const int comboHeight = std::max(dip(140), metrics.controlHeightPx * 5);
    const int inset = metrics.sideInsetPx;
    const int navigationWidth = std::min(textDip(170), std::max(dip(100), static_cast<int>(client.right) / 3));
    const int contentLeft = inset + navigationWidth + dip(24);
    const int contentWidth = std::max(dip(120), static_cast<int>(client.right) - contentLeft - inset);
    const int navItemH = std::max(dip(38), textDip(34));
    move(SettingsControlId::Category, inset, dip(20), navigationWidth, navItemH * 6 + dip(16));
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::Category), LB_SETITEMHEIGHT, 0, navItemH);

    std::array<bool, 64> pageControls = {};
    const auto place = [&](SettingsControlId id, int x, int y, int width, int height) {
        pageControls[ControlId(id) - 3001] = true;
        move(id, x, y, width, height);
        ShowWindow(GetDlgItem(hwnd, ControlId(id)), SW_SHOWNA);
    };
    const auto wrappedHeight = [&](SettingsControlId id, int width, int minimum, int horizontalPadding) {
        const auto text = GetControlText(hwnd, ControlId(id));
        RECT measured = { 0, 0, std::max(1, width - horizontalPadding), 0 };
        if (HDC dc = GetDC(hwnd))
        {
            const auto previousFont = SelectObject(dc, UiFont());
            DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &measured, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, previousFont);
            ReleaseDC(hwnd, dc);
        }
        return std::max(minimum, static_cast<int>(measured.bottom) + dip(8));
    };
    int y = dip(24);
    const auto row = [&](SettingsControlId label, SettingsControlId input, bool combo = false) {
        place(label, contentLeft, y, contentWidth, labelHeight);
        y += labelHeight + dip(4);
        place(input, contentLeft, y, contentWidth, combo ? comboHeight : metrics.controlHeightPx);
        y += metrics.controlHeightPx + dip(18);
    };
    const auto toggle = [&](SettingsControlId id) {
        const int height = wrappedHeight(id, contentWidth, std::max(metrics.checkboxHeightPx, textDip(42)), dip(32));
        place(id, contentLeft, y, contentWidth, height);
        y += height + dip(10);
    };
    switch (g_settings.lastSettingsPage)
    {
    case 0:
        row(SettingsControlId::DisplayModeLabel, SettingsControlId::DisplayMode, true);
        row(SettingsControlId::LanguageLabel, SettingsControlId::Language, true);
        toggle(SettingsControlId::StartWithWindows);
        break;
    case 1:
        row(SettingsControlId::HotkeyLabel, SettingsControlId::Hotkey);
        toggle(SettingsControlId::ResetSearchOnOpen);
        toggle(SettingsControlId::ShowRecentAndFavorites);
        toggle(SettingsControlId::TrackLaunchHistory);
        toggle(SettingsControlId::EnableEverythingSearch);
        {
            const int height = wrappedHeight(SettingsControlId::ClearHistory, contentWidth, metrics.buttonHeightPx, dip(24));
            place(SettingsControlId::ClearHistory, contentLeft, y, contentWidth, height);
            y += height + dip(18);
        }
        break;
    case 2:
    {
        place(SettingsControlId::SpotlightSizeLabel, contentLeft, y, contentWidth, labelHeight);
        y += labelHeight + dip(4);
        const int gap = dip(8), separator = dip(24);
        const int numericWidth = (contentWidth - separator - gap * 2) / 2;
        place(SettingsControlId::SpotlightWidth, contentLeft, y, numericWidth, metrics.controlHeightPx);
        place(SettingsControlId::SpotlightSeparator, contentLeft + numericWidth + gap, y, separator, labelHeight);
        place(SettingsControlId::SpotlightHeight, contentLeft + numericWidth + gap * 2 + separator, y, numericWidth, metrics.controlHeightPx);
        y += metrics.controlHeightPx + dip(18);
        row(SettingsControlId::GlassPresetLabel, SettingsControlId::GlassPreset, true);
        row(SettingsControlId::GlassBlurLabel, SettingsControlId::GlassBlur);
        row(SettingsControlId::GlassTintLabel, SettingsControlId::GlassTint);
        row(SettingsControlId::GlassRefractionLabel, SettingsControlId::GlassRefraction);
        row(SettingsControlId::GlassRimLabel, SettingsControlId::GlassRim);
        row(SettingsControlId::MouseBiasLabel, SettingsControlId::MouseBias);
        toggle(SettingsControlId::ReduceMotion);
        break;
    }
    case 3:
        row(SettingsControlId::FolderLabel, SettingsControlId::LaunchpadFolder);
        place(SettingsControlId::Browse, contentLeft, y, contentWidth, metrics.buttonHeightPx);
        y += metrics.buttonHeightPx + dip(18);
        row(SettingsControlId::IconSizeLabel, SettingsControlId::IconSize, true);
        row(SettingsControlId::AppSpacingLabel, SettingsControlId::AppSpacing);
        row(SettingsControlId::WheelSensitivityLabel, SettingsControlId::WheelSensitivity);
        break;
    case 4:
    {
        toggle(SettingsControlId::EnableInputStats);
        const int canvasH = std::max(dip(370), static_cast<int>(client.bottom - client.top) - y - dip(170));
        place(SettingsControlId::InputStatsCanvas, contentLeft, y, contentWidth, canvasH);
        llp::stats::UpdateInputStatsPanel(GetDlgItem(hwnd, ControlId(SettingsControlId::InputStatsCanvas)),
            g_inputStats.GetSnapshot(), g_adaptivePolicy.darkMode, IsChineseLanguage(SettingsWindowLanguage(hwnd)), static_cast<int>(g_settingsDpi));
        y += canvasH + dip(12);
        place(SettingsControlId::ClearInputStats, contentLeft, y, std::min(contentWidth, dip(220)), metrics.buttonHeightPx);
        y += metrics.buttonHeightPx + dip(14);
        break;
    }
    case 5:
        place(SettingsControlId::DiagnosticsLabel, contentLeft, y, contentWidth, labelHeight);
        y += labelHeight + dip(4);
        place(SettingsControlId::DiagnosticsSummary, contentLeft, y, contentWidth, std::max(dip(260), textDip(200)));
        y += std::max(dip(260), textDip(200)) + dip(18);
        break;
    }
    // Do not hide/re-show the active page during a blur save: hiding the next
    // Tab target while Windows is transferring focus discards that focus.
    for (int id = 3001; id <= 3055; ++id)
    {
        if (pageControls[id - 3001] || id == ControlId(SettingsControlId::Save) || id == ControlId(SettingsControlId::Apply)
            || id == ControlId(SettingsControlId::Cancel) || id == ControlId(SettingsControlId::Category)
            || id == ControlId(SettingsControlId::Status)) continue;
        if (HWND control = GetDlgItem(hwnd, id)) ShowWindow(control, SW_HIDE);
    }
    y = std::max(y, dip(222));
    const int statusHeight = wrappedHeight(SettingsControlId::Status, metrics.fullWidthControlPx, textDip(64), 0);
    move(SettingsControlId::Status, inset, y, metrics.fullWidthControlPx, statusHeight);
    y += statusHeight + dip(12);
    const int buttonGap = dip(10);
    const int buttonWidth = std::max(dip(72), (metrics.fullWidthControlPx - buttonGap * 2) / 3);
    move(SettingsControlId::Save, metrics.sideInsetPx, y, buttonWidth, metrics.buttonHeightPx);
    move(SettingsControlId::Apply, metrics.sideInsetPx + buttonWidth + buttonGap, y, buttonWidth, metrics.buttonHeightPx);
    move(SettingsControlId::Cancel, metrics.sideInsetPx + (buttonWidth + buttonGap) * 2, y, buttonWidth, metrics.buttonHeightPx);
    y += metrics.buttonHeightPx + dip(24);
    g_settingsContentHeight = y;

    const int page = std::max(1L, client.bottom - client.top);
    const int maximumOffset = std::max(0, g_settingsContentHeight - page);
    const int previousOffset = g_settingsScrollOffset;
    g_settingsScrollOffset = std::clamp(g_settingsScrollOffset, 0, maximumOffset);
    if (previousOffset != g_settingsScrollOffset)
    {
        LayoutSettingsWindow(hwnd);
        return;
    }
    SCROLLINFO info = {};
    info.cbSize = sizeof(info);
    info.fMask = SIF_PAGE | SIF_POS | SIF_RANGE;
    info.nMin = 0;
    info.nMax = std::max(0, g_settingsContentHeight - 1);
    info.nPage = static_cast<UINT>(page);
    info.nPos = g_settingsScrollOffset;
    SetScrollInfo(hwnd, SB_VERT, &info, TRUE);
}

void ScrollSettingsWindow(HWND hwnd, int requestedOffset)
{
    RECT client = {};
    GetClientRect(hwnd, &client);
    const int maximumOffset = std::max(0, g_settingsContentHeight - static_cast<int>(client.bottom - client.top));
    const int next = std::clamp(requestedOffset, 0, maximumOffset);
    if (next == g_settingsScrollOffset) return;
    g_settingsScrollOffset = next;
    LayoutSettingsWindow(hwnd);
}

struct StartupRegistrationSnapshot
{
    bool valid = false;
    bool exists = false;
    DWORD type = REG_SZ;
    std::wstring value;
};

std::wstring StartupRegistrySubkey()
{
    const auto testSubkey = CommandLineValue(L"--startup-registry-subkey");
    if (CompareStringOrdinal(LLP_BUILD_CHANNEL_WIDE, -1, L"development", -1, TRUE) == CSTR_EQUAL
        && StartsWithIgnoreCase(testSubkey, L"Software\\LightLaunchpad\\Tests\\"))
    {
        return testSubkey;
    }
    return L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

bool CaptureStartupRegistration(StartupRegistrationSnapshot& snapshot)
{
    snapshot = {};
    HKEY key = nullptr;
    const auto subkey = StartupRegistrySubkey();
    const LONG openResult = RegOpenKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, KEY_QUERY_VALUE, &key);
    if (openResult == ERROR_FILE_NOT_FOUND)
    {
        snapshot.valid = true;
        return true;
    }
    if (openResult != ERROR_SUCCESS) return false;

    DWORD type = 0;
    DWORD bytes = 0;
    const LONG sizeResult = RegQueryValueExW(key, L"LightLaunchpad", nullptr, &type, nullptr, &bytes);
    if (sizeResult == ERROR_FILE_NOT_FOUND)
    {
        snapshot.valid = true;
        RegCloseKey(key);
        return true;
    }
    if (sizeResult != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || bytes < sizeof(wchar_t))
    {
        RegCloseKey(key);
        return false;
    }

    std::vector<wchar_t> value((bytes / sizeof(wchar_t)) + 1, L'\0');
    const LONG readResult = RegQueryValueExW(key, L"LightLaunchpad", nullptr, &type, reinterpret_cast<BYTE*>(value.data()), &bytes);
    RegCloseKey(key);
    if (readResult != ERROR_SUCCESS) return false;
    snapshot.valid = true;
    snapshot.exists = true;
    snapshot.type = type;
    snapshot.value = value.data();
    return true;
}

bool WriteStartupRegistrationValue(bool exists, DWORD type, const std::wstring& value)
{
    HKEY key = nullptr;
    const auto subkey = StartupRegistrySubkey();
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
    {
        return false;
    }

    LONG result = ERROR_SUCCESS;
    if (exists)
    {
        result = RegSetValueExW(key, L"LightLaunchpad", 0, type, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    }
    else
    {
        result = RegDeleteValueW(key, L"LightLaunchpad");
        if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
    }

    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool SetStartWithWindows(bool enabled)
{
    if (!enabled) return WriteStartupRegistrationValue(false, REG_SZ, {});
    wchar_t exe[MAX_PATH] = L"";
    if (GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe)) == 0) return false;
    const std::wstring command = L"\"" + std::wstring(exe) + L"\"";
    return WriteStartupRegistrationValue(true, REG_SZ, command);
}

bool RestoreStartupRegistration(const StartupRegistrationSnapshot& snapshot)
{
    return snapshot.valid && WriteStartupRegistrationValue(snapshot.exists, snapshot.type, snapshot.value);
}

void OpenLaunchpadFolder()
{
    if (g_shellBroker.RequestOpenFolder(g_settings.launchpadFolder) == 0)
    {
        MessageBoxW(g_hwnd, L"The Shell broker is unavailable; the launchpad folder was not opened.", L"LightLaunchpad", MB_ICONWARNING | MB_OK);
    }
}

void ImportLaunchableFiles()
{
    std::vector<wchar_t> buffer(32768, L'\0');
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Launchable files (*.lnk;*.url;*.exe;*.com)\0*.lnk;*.url;*.exe;*.com\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = buffer.data();
    ofn.nMaxFile = static_cast<DWORD>(buffer.size());
    ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrTitle = Text(L"Import launchable files", L"导入可启动文件");
    if (!GetOpenFileNameW(&ofn)) return;

    std::vector<std::wstring> sources;
    const wchar_t* cursor = buffer.data();
    std::wstring first = cursor;
    cursor += first.size() + 1;
    if (*cursor == L'\0')
    {
        sources.push_back(first);
    }
    else
    {
        const std::wstring directory = first;
        while (*cursor)
        {
            const std::wstring path = JoinPath(directory, cursor);
            sources.push_back(path);
            cursor += lstrlenW(cursor) + 1;
        }
    }

    if (!sources.empty() && g_shellBroker.RequestImportPaths(sources, g_settings.launchpadFolder) == 0)
    {
        MessageBoxW(g_hwnd, L"The Shell broker is unavailable; no files were imported.", L"LightLaunchpad import", MB_ICONWARNING | MB_OK);
    }
}

void ImportStartMenuApps()
{
    const auto appData = GetAppDataPath();
    const auto programData = GetProgramDataPath();
    int queued = 0;
    if (!appData.empty())
    {
        queued += g_shellBroker.RequestImportTree(JoinPath(appData, L"Microsoft\\Windows\\Start Menu\\Programs"), g_settings.launchpadFolder) != 0 ? 1 : 0;
    }
    if (!programData.empty())
    {
        queued += g_shellBroker.RequestImportTree(JoinPath(programData, L"Microsoft\\Windows\\Start Menu\\Programs"), g_settings.launchpadFolder) != 0 ? 1 : 0;
    }
    if (queued == 0)
    {
        MessageBoxW(g_hwnd, L"The Shell broker is unavailable; Start Menu import was not queued.", L"LightLaunchpad import", MB_ICONWARNING | MB_OK);
    }
}

bool SameHotkey(const std::wstring& left, const std::wstring& right)
{
    const auto normalizedLeft = NormalizeHotkeyText(left);
    const auto normalizedRight = NormalizeHotkeyText(right);
    return CompareStringOrdinal(normalizedLeft.c_str(), -1, normalizedRight.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool ReserveCandidateHotkey(const Settings& candidate, int& reservedId, std::wstring& failure)
{
    reservedId = 0;
    failure.clear();
    if (SameHotkey(candidate.hotkey, g_settings.hotkey) && g_hotkeyRegistered) return true;

    const int candidateId = g_activeHotkeyId == HotkeyId ? CandidateHotkeyId : HotkeyId;
    UnregisterHotKey(g_hwnd, candidateId);
    UINT modifiers = 0;
    UINT key = 0;
    ResolveHotkey(candidate.hotkey, modifiers, key);
    modifiers |= MOD_NOREPEAT;
    if (!RegisterHotKey(g_hwnd, candidateId, modifiers, key))
    {
        const DWORD error = GetLastError();
        failure = L"Hotkey conflict for " + candidate.hotkey
            + L" (Windows error " + std::to_wstring(error) + L"); kept prior setting " + g_settings.hotkey + L" and its registration state.";
        return false;
    }

    reservedId = candidateId;
    return true;
}

void ReleaseReservedHotkey(int reservedId)
{
    if (reservedId != 0 && g_hwnd) UnregisterHotKey(g_hwnd, reservedId);
}

bool ValidateSettingsNumbers(HWND hwnd)
{
    struct Field { SettingsControlId id; double minimum; double maximum; bool integer; };
    const Field fields[] = {
        { SettingsControlId::SpotlightWidth, 520, 1600, true },
        { SettingsControlId::SpotlightHeight, 420, 1000, true },
        { SettingsControlId::GlassBlur, 0, 100, true },
        { SettingsControlId::GlassTint, 0, 60, true },
        { SettingsControlId::GlassRefraction, 0, 45, true },
        { SettingsControlId::GlassRim, 0, 100, true },
        { SettingsControlId::MouseBias, 0, 100, true },
        { SettingsControlId::AppSpacing, 0, 28, true },
        { SettingsControlId::WheelSensitivity, 0.5, 3.0, false }
    };
    for (const auto& field : fields)
    {
        const auto text = Trim(GetControlText(hwnd, ControlId(field.id)));
        wchar_t* end = nullptr;
        const double value = std::wcstod(text.c_str(), &end);
        if (text.empty() || end == text.c_str() || *end != L'\0'
            || !std::isfinite(value) || value < field.minimum || value > field.maximum
            || (field.integer && (std::floor(value) != value || text.find_first_not_of(L"0123456789") != std::wstring::npos)))
        {
            g_settingsStatus = SettingsText(hwnd,
                L"Settings were not saved. Enter a number between ",
                L"设置尚未保存。请输入此范围内的数字：")
                + FormatDouble(field.minimum) + L" – " + FormatDouble(field.maximum);
            g_settings.lastSettingsPage = (field.id == SettingsControlId::AppSpacing || field.id == SettingsControlId::WheelSensitivity) ? 3 : 2;
            SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::Category), LB_SETCURSEL, g_settings.lastSettingsPage, 0);
            g_settingsScrollOffset = 0;
            SetControlText(hwnd, SettingsControlId::DiagnosticsSummary, g_settingsStatus);
            SetControlText(hwnd, SettingsControlId::Status, g_settingsStatus);
            LayoutSettingsWindow(hwnd);
            SetFocus(GetDlgItem(hwnd, ControlId(field.id)));
            SendDlgItemMessageW(hwnd, ControlId(field.id), EM_SETSEL, 0, -1);
            return false;
        }
    }
    return true;
}

bool ValidateSettingsFolder(HWND hwnd, const std::wstring& path)
{
    const size_t prefix = path.rfind(L"\\\\?\\", 0) == 0 ? 4 : 0;
    bool valid = path.find_first_of(L"<>\"|?*", prefix) == std::wstring::npos
        && std::none_of(path.begin() + prefix, path.end(), [](wchar_t ch) { return ch < 32; });
    const auto colon = path.find(L':', prefix);
    valid = valid && (colon == std::wstring::npos
        || (colon == prefix + 1 && std::iswalpha(path[prefix]) && path.find(L':', colon + 1) == std::wstring::npos));
    for (size_t start = prefix; valid && start < path.size();)
    {
        const auto separator = path.find_first_of(L"\\/", start);
        const auto component = path.substr(start, separator == std::wstring::npos ? std::wstring::npos : separator - start);
        auto stem = component.substr(0, component.find(L'.'));
        while (!stem.empty() && stem.back() == L' ') stem.pop_back();
        std::transform(stem.begin(), stem.end(), stem.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towupper(ch)); });
        const bool devicePort = stem.size() == 4 && (stem.compare(0, 3, L"COM") == 0 || stem.compare(0, 3, L"LPT") == 0)
            && std::wstring_view(L"123456789\u00b9\u00b2\u00b3").find(stem[3]) != std::wstring_view::npos;
        valid = stem != L"CON" && stem != L"PRN" && stem != L"AUX" && stem != L"NUL" && !devicePort;
        if (separator == std::wstring::npos) break;
        start = separator + 1;
    }
    std::wstring probe = valid ? llp::persistence::NormalizeFolderIdentity(path) : L"";
    valid = false;
    while (!probe.empty())
    {
        const DWORD attributes = GetFileAttributesW(probe.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES)
        {
            valid = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            break;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) break;
        // Preserve valid new-folder input without creating it before saving.
        // Its nearest existing ancestor must be a directory, not a file.
        const auto separator = probe.find_last_of(L"\\/");
        if (separator == std::wstring::npos) break;
        const size_t parentLength = separator && probe[separator - 1] == L':' ? separator + 1 : separator;
        if (parentLength >= probe.size()) break;
        probe.resize(parentLength);
    }
    if (valid) return true;
    g_settingsStatus = SettingsText(hwnd, L"Settings were not saved. Enter a valid folder path, not a file.", L"设置尚未保存。请输入有效的文件夹路径，而非文件。");
    g_settings.lastSettingsPage = 3;
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::Category), LB_SETCURSEL, 3, 0);
    g_settingsScrollOffset = 0;
    SetControlText(hwnd, SettingsControlId::Status, g_settingsStatus);
    SetControlText(hwnd, SettingsControlId::DiagnosticsSummary, g_settingsStatus);
    LayoutSettingsWindow(hwnd);
    SetFocus(GetDlgItem(hwnd, ControlId(SettingsControlId::LaunchpadFolder)));
    SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::LaunchpadFolder), EM_SETSEL, 0, -1);
    return false;
}

bool ApplySettingsFromWindow(HWND hwnd)
{
    if (g_settingsUpdating) return false;
    SettingsUpdateGuard updatingGuard;
    if (!ValidateSettingsNumbers(hwnd)) return false;
    const Settings previous = g_settings;
    const Settings candidate = ReadSettingsWindowCandidate(hwnd);
    if (!ValidateSettingsFolder(hwnd, candidate.launchpadFolder)) return false;
    const bool previousSpotlight = ContainsIgnoreCase(previous.displayMode, L"Spotlight");
    const bool candidateSpotlight = ContainsIgnoreCase(candidate.displayMode, L"Spotlight");
    const bool visibleModeTransition = previousSpotlight != candidateSpotlight
        && g_hwnd
        && IsWindowVisible(g_hwnd);
    const bool closeSettingsAfterApply = visibleModeTransition && candidateSpotlight;
    int reservedHotkeyId = 0;
    std::wstring hotkeyFailure;
    if (!ReserveCandidateHotkey(candidate, reservedHotkeyId, hotkeyFailure))
    {
        g_settingsStatus = hotkeyFailure;
        AppendStartupLog(L"settings-apply", false, g_settingsStatus);
        PopulateSettingsWindow(hwnd);
        LayoutSettingsWindow(hwnd);
        return false;
    }

    const bool startupChanged = candidate.startWithWindows != previous.startWithWindows;
    StartupRegistrationSnapshot startupSnapshot;
    if (startupChanged)
    {
        if (!CaptureStartupRegistration(startupSnapshot) || !SetStartWithWindows(candidate.startWithWindows))
        {
            ReleaseReservedHotkey(reservedHotkeyId);
            g_settingsStatus = L"Startup registration failed; prior settings and hotkey were kept.";
            AppendStartupLog(L"settings-apply", false, g_settingsStatus);
            PopulateSettingsWindow(hwnd);
            LayoutSettingsWindow(hwnd);
            return false;
        }
    }

    if (!SaveSettings(candidate))
    {
        const bool startupRestored = !startupChanged || RestoreStartupRegistration(startupSnapshot);
        ReleaseReservedHotkey(reservedHotkeyId);
        g_settingsStatus = startupRestored
            ? L"Settings write failed; prior values and hotkey were kept."
            : L"Settings write failed and startup rollback also failed; prior in-memory values and hotkey were kept.";
        AppendStartupLog(L"settings-apply", false, g_settingsStatus);
        PopulateSettingsWindow(hwnd);
        LayoutSettingsWindow(hwnd);
        return false;
    }

    if (reservedHotkeyId != 0)
    {
        UnregisterHotKey(g_hwnd, g_activeHotkeyId);
        g_activeHotkeyId = reservedHotkeyId;
        g_hotkeyRegistered = true;
    }
    g_settings = candidate;
    if (candidate.iconSize != previous.iconSize)
    {
        g_materialIconRasters.clear();
    }
    g_settingsPersistenceError.clear();
    g_settingsStatus = SettingsText(hwnd, L"Settings saved. Active hotkey: ", L"设置已保存。当前热键：") + g_settings.hotkey + L".";
    AppendStartupLog(L"settings-apply", true, g_settingsStatus);
    if (!SamePath(previous.launchpadFolder, candidate.launchpadFolder)) ReloadData();
    g_searchHistory.SetTrackingEnabled(g_settings.trackLaunchHistory);
    RebuildSearchIndex();
    if (previous.enableInputStats != candidate.enableInputStats)
    {
        g_inputStats.SetEnabled(candidate.enableInputStats);
        g_inputStats.SyncRawInputRegistration(g_hwnd);
    }
    if (previous.reduceMotion != candidate.reduceMotion) RefreshAdaptiveEnvironment();
    RebuildFiltered();
    if (visibleModeTransition && !candidateSpotlight)
    {
        g_spotlightFallbackRestorePending = false;
        g_spotlightFallbackRestoreActivation = 0;
        g_spotlightFlowProbe.launchpadModeTransitionPaintInProgress = SpotlightDevelopmentFlowProbeEnabled();
        g_spotlightFlowProbe.launchpadModeTransitionPaintObserved = false;
        g_materialRenderer.Hide();
        g_requestedMaterialActivation = 0;
        g_requestedMaterialSceneGeneration = 0;
        SetSpotlightLayeredOpacity(255);
        ReleaseSpotlightBackdrop();
        ReleaseSpotlightLayerBuffer();
        g_launchpadState.Open();
        ResetDragState();
        ClearAllSelection();
        PositionWindow();
        ApplyGlassBackdrop();
        RedrawWindow(g_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        g_spotlightFlowProbe.launchpadModeTransitionPaintedBeforeApplyReturn =
            g_spotlightFlowProbe.launchpadModeTransitionPaintObserved;
        g_spotlightFlowProbe.launchpadModeTransitionLayeredAfterApply =
            (GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) != 0;
        g_spotlightFlowProbe.launchpadModeTransitionPaintInProgress = false;
    }
    else if (visibleModeTransition)
    {
        g_spotlightFallbackRestorePending = false;
        g_spotlightFallbackRestoreActivation = 0;
        g_spotlightState.Open();
        ResetDragState();
        ClearAllSelection();
        if (SpotlightSelfCaptureProbeEnabled())
        {
            PositionWindow();
            g_spotlightSelfCaptureEvidence = {};
            g_spotlightSelfCaptureEvidence.active = true;
            g_spotlightSelfCaptureEvidence.mainMarker = DrawSpotlightSelfCaptureMarker(
                g_hwnd,
                RGB(255, 0, 255),
                24);
            g_spotlightSelfCaptureEvidence.settingsMarker = DrawSpotlightSelfCaptureMarker(
                hwnd,
                RGB(0, 255, 0),
                16);
            DwmFlush();
        }
        ShowWindow(g_hwnd, SW_HIDE);
        ShowWindow(hwnd, SW_HIDE);
        DwmFlush();
        PositionWindow();
        RECT windowRect = {};
        GetWindowRect(g_hwnd, &windowRect);
        if (!g_adaptivePolicy.solidSurface) CaptureSpotlightBackdrop(windowRect);
        else ReleaseSpotlightBackdrop();
        RECT client = {};
        GetClientRect(g_hwnd, &client);
        auto scene = BuildMaterialSceneSnapshot(client);
        PaintSpotlightLayeredWindow(true);
        g_materialRenderer.Submit(scene);
        g_materialRenderer.Show(CurrentMaterialShowRequest(scene->generation));
        ShowSpotlightImmediately();
        SetForegroundWindow(g_hwnd);
        ActivateSearchInput();
        // The originating combo may still be processing CBN_SELCHANGE. Keep
        // its controls alive until the notification has unwound below.
    }
    else
    {
        const bool geometryChanged = candidate.spotlightWidth != previous.spotlightWidth || candidate.spotlightHeight != previous.spotlightHeight;
        if (candidateSpotlight && geometryChanged) ReleaseSpotlightBackdrop();
        PositionWindow();
        if (candidateSpotlight && g_hwnd && IsWindowVisible(g_hwnd)
            && (geometryChanged || candidate.reduceMotion != previous.reduceMotion))
            RebuildVisibleMaterialRenderer();
    }
    if (!closeSettingsAfterApply && IsWindow(hwnd))
    {
        PopulateSettingsWindow(hwnd);
        LayoutSettingsWindow(hwnd);
    }
    RequestSearchRepaint(g_hwnd, true);
    if (closeSettingsAfterApply && !PostMessageW(hwnd, WmCloseSettingsAfterApply, 0, 0))
        AppendStartupLog(L"settings-close-post", false, std::to_wstring(GetLastError()));
    return true;
}

LRESULT CALLBACK SettingsReadOnlyTextSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR subclassId, DWORD_PTR)
{
    if (message == WM_GETDLGCODE && lParam)
    {
        const auto* key = reinterpret_cast<const MSG*>(lParam);
        if (key->wParam == VK_TAB || key->wParam == VK_ESCAPE || key->wParam == VK_RETURN) return 0;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, SettingsReadOnlyTextSubclassProc, subclassId);
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

void CloseSettingsWindow(HWND hwnd)
{
    const bool wasUpdating = g_settingsUpdating;
    g_settingsUpdating = true;
    DestroyWindow(hwnd);
    g_settingsUpdating = wasUpdating;
}

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        // Native controls derive UIA names from preceding labels, even hidden
        // ones. Keep the category and the two dimensions unambiguous.
        CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 1, 1, hwnd,
            reinterpret_cast<HMENU>(ControlId(SettingsControlId::CategoryAccessibilityLabel)), g_instance, nullptr);
        {
            const BOOL dark = g_adaptivePolicy.darkMode ? TRUE : FALSE;
            DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)); // DWMWA_USE_IMMERSIVE_DARK_MODE
            const DWORD cornerPref = 2; // DWMWCP_ROUND
            DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));
            g_settingsThemeDark = g_adaptivePolicy.darkMode;
            if (g_settingsBgBrush) DeleteObject(g_settingsBgBrush);
            if (g_settingsCardBrush) DeleteObject(g_settingsCardBrush);
            g_settingsBgBrush = CreateSolidBrush(g_settingsThemeDark ? RGB(26, 31, 41) : RGB(243, 246, 250));
            g_settingsCardBrush = CreateSolidBrush(g_settingsThemeDark ? RGB(36, 43, 56) : RGB(255, 255, 255));
        }
        ApplyControlFont(CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
            0, 0, 180, 220, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::Category)), g_instance, nullptr));
        llp::stats::CreateInputStatsPanel(hwnd, g_instance, ControlId(SettingsControlId::InputStatsCanvas), 0, 0, 500, 360);
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 200, 32,
            hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::ClearInputStats)), g_instance, nullptr));
        SetTimer(hwnd, SettingsStatsRefreshTimerId, 1000, nullptr);
        ApplyControlFont(CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 400, 64,
            hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::Status)), g_instance, nullptr));
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 100, 30,
            hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::Browse)), g_instance, nullptr));
        for (const auto id : { SettingsControlId::ShowRecentAndFavorites, SettingsControlId::TrackLaunchHistory, SettingsControlId::ReduceMotion, SettingsControlId::EnableEverythingSearch, SettingsControlId::EnableInputStats })
            ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_MULTILINE,
                0, 0, 400, 44, hwnd, reinterpret_cast<HMENU>(ControlId(id)), g_instance, nullptr));
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_MULTILINE, 0, 0, 400, 30,
            hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::ClearHistory)), g_instance, nullptr));
        const int labelX = 24;
        const int inputX = 184;
        const int inputW = 332;
        int y = 24;
        CreateSettingsLabel(hwnd, SettingsControlId::FolderLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::LaunchpadFolder, inputX, y, inputW);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::HotkeyLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::Hotkey, inputX, y, inputW);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::IconSizeLabel, labelX, y);
        CreateSettingsCombo(hwnd, SettingsControlId::IconSize, inputX, y, inputW);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::DisplayModeLabel, labelX, y);
        CreateSettingsCombo(hwnd, SettingsControlId::DisplayMode, inputX, y, inputW);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::LanguageLabel, labelX, y);
        CreateSettingsCombo(hwnd, SettingsControlId::Language, inputX, y, inputW);
        ResetLanguageCombo(hwnd);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::SpotlightSizeLabel, labelX, y);
        CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 1, 1, hwnd,
            reinterpret_cast<HMENU>(ControlId(SettingsControlId::WidthAccessibilityLabel)), g_instance, nullptr);
        CreateSettingsEdit(hwnd, SettingsControlId::SpotlightWidth, inputX, y, 96);
        ApplyControlFont(CreateWindowW(L"STATIC", L"x", WS_CHILD | WS_VISIBLE | SS_CENTER, inputX + 106, y + 5, 24, 24, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::SpotlightSeparator)), g_instance, nullptr));
        CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 1, 1, hwnd,
            reinterpret_cast<HMENU>(ControlId(SettingsControlId::HeightAccessibilityLabel)), g_instance, nullptr);
        CreateSettingsEdit(hwnd, SettingsControlId::SpotlightHeight, inputX + 140, y, 96);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::AppSpacingLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::AppSpacing, inputX, y, 96);
        y += 38;
        CreateSettingsLabel(hwnd, SettingsControlId::WheelSensitivityLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::WheelSensitivity, inputX, y, 96);
        CreateSettingsLabel(hwnd, SettingsControlId::GlassPresetLabel, labelX, y);
        CreateSettingsCombo(hwnd, SettingsControlId::GlassPreset, inputX, y, inputW);
        CreateSettingsLabel(hwnd, SettingsControlId::GlassBlurLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::GlassBlur, inputX, y, 96);
        CreateSettingsLabel(hwnd, SettingsControlId::GlassTintLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::GlassTint, inputX, y, 96);
        CreateSettingsLabel(hwnd, SettingsControlId::GlassRefractionLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::GlassRefraction, inputX, y, 96);
        CreateSettingsLabel(hwnd, SettingsControlId::GlassRimLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::GlassRim, inputX, y, 96);
        CreateSettingsLabel(hwnd, SettingsControlId::MouseBiasLabel, labelX, y);
        CreateSettingsEdit(hwnd, SettingsControlId::MouseBias, inputX, y, 96);
        y += 38;
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, inputX, y, inputW, 24, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::StartWithWindows)), g_instance, nullptr));
        y += 32;
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, inputX, y, inputW, 24, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::ResetSearchOnOpen)), g_instance, nullptr));
        y += 34;
        CreateSettingsLabel(hwnd, SettingsControlId::DiagnosticsLabel, labelX, y);
        y += 24;
        ApplyControlFont(CreateWindowExW(
            WS_EX_CLIENTEDGE,
            L"EDIT",
            L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
            labelX,
            y,
            492,
            168,
            hwnd,
            reinterpret_cast<HMENU>(ControlId(SettingsControlId::DiagnosticsSummary)),
            g_instance,
            nullptr));
        SetWindowSubclass(GetDlgItem(hwnd, ControlId(SettingsControlId::DiagnosticsSummary)), SettingsReadOnlyTextSubclassProc, 1, 0);
        y += 184;
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, inputX + 48, y, 88, 30, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::Save)), g_instance, nullptr));
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, inputX + 146, y, 88, 30, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::Apply)), g_instance, nullptr));
        ApplyControlFont(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, inputX + 244, y, 88, 30, hwnd, reinterpret_cast<HMENU>(ControlId(SettingsControlId::Cancel)), g_instance, nullptr));
        PopulateSettingsWindow(hwnd);
        SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::SpotlightWidth), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"520–1600"));
        SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::SpotlightHeight), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"420–1000"));
        SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::AppSpacing), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"0–28"));
        SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::WheelSensitivity), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"0.5–3.0"));
        LayoutSettingsWindow(hwnd);
        return 0;
    }
    case WM_DPICHANGED:
    {
        const UINT nextDpi = LOWORD(wParam);
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        if (nextDpi > 0 && nextDpi != g_settingsDpi)
        {
            g_settingsDpi = nextDpi;
            if (g_uiFont)
            {
                DeleteObject(g_uiFont);
                g_uiFont = nullptr;
            }
        }
        if (suggested)
        {
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left, suggested->bottom - suggested->top, SWP_NOACTIVATE | SWP_NOZORDER);
        }
        LayoutSettingsWindow(hwnd);
        return 0;
    }
    case WM_ERASEBKGND:
    {
        RECT r = {}; GetClientRect(hwnd, &r);
        if (g_settingsBgBrush) FillRect(reinterpret_cast<HDC>(wParam), &r, g_settingsBgBrush);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, g_settingsThemeDark ? RGB(238, 243, 250) : RGB(24, 30, 42));
        SetBkColor(hdc, g_settingsThemeDark ? RGB(26, 31, 41) : RGB(243, 246, 250));
        return reinterpret_cast<LRESULT>(g_settingsBgBrush ? g_settingsBgBrush : GetStockObject(NULL_BRUSH));
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, g_settingsThemeDark ? RGB(242, 246, 252) : RGB(20, 24, 32));
        SetBkColor(hdc, g_settingsThemeDark ? RGB(36, 43, 56) : RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(g_settingsCardBrush ? g_settingsCardBrush : GetStockObject(WHITE_BRUSH));
    }
    case WM_DRAWITEM:
    {
        const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (dis && dis->CtlID == static_cast<UINT>(ControlId(SettingsControlId::Category)) && dis->itemID != static_cast<UINT>(-1))
        {
            HDC hdc = dis->hDC;
            RECT rc = dis->rcItem;
            if (g_settingsBgBrush) FillRect(hdc, &rc, g_settingsBgBrush);
            const bool selected = (dis->itemState & ODS_SELECTED) != 0;
            const int s = std::max(1, llp::geometry::ScaleDip(1, static_cast<int>(g_settingsDpi)));
            if (selected)
            {
                RECT pill = { rc.left + 2 * s, rc.top + 3 * s, rc.right - 4 * s, rc.bottom - 3 * s };
                HBRUSH pillBrush = CreateSolidBrush(g_settingsThemeDark ? RGB(44, 56, 76) : RGB(224, 236, 252));
                HPEN pillPen = CreatePen(PS_SOLID, 1, g_settingsThemeDark ? RGB(66, 92, 128) : RGB(180, 210, 248));
                HGDIOBJ oldB = SelectObject(hdc, pillBrush);
                HGDIOBJ oldP = SelectObject(hdc, pillPen);
                RoundRect(hdc, pill.left, pill.top, pill.right, pill.bottom, 10 * s, 10 * s);
                SelectObject(hdc, oldB); SelectObject(hdc, oldP);
                DeleteObject(pillBrush); DeleteObject(pillPen);
                RECT accentBar = { pill.left + 3 * s, pill.top + 7 * s, pill.left + 6 * s, pill.bottom - 7 * s };
                HBRUSH accBrush = CreateSolidBrush(g_settingsThemeDark ? RGB(56, 189, 248) : RGB(0, 122, 255));
                FillRect(hdc, &accentBar, accBrush);
                DeleteObject(accBrush);
            }
            wchar_t label[128] = {};
            const LRESULT len = SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, reinterpret_cast<LPARAM>(label));
            if (len > 0)
            {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, selected
                    ? (g_settingsThemeDark ? RGB(255, 255, 255) : RGB(0, 92, 210))
                    : (g_settingsThemeDark ? RGB(196, 206, 222) : RGB(60, 70, 86)));
                HGDIOBJ oldF = SelectObject(hdc, UiFont());
                RECT tr = { rc.left + 16 * s, rc.top, rc.right - 8 * s, rc.bottom };
                DrawTextW(hdc, label, static_cast<int>(len), &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                SelectObject(hdc, oldF);
            }
            return TRUE;
        }
        break;
    }
    case WM_TIMER:
        if (wParam == SettingsStatsRefreshTimerId && g_settings.lastSettingsPage == 4)
        {
            llp::stats::UpdateInputStatsPanel(GetDlgItem(hwnd, ControlId(SettingsControlId::InputStatsCanvas)),
                g_inputStats.GetSnapshot(), g_adaptivePolicy.darkMode, IsChineseLanguage(SettingsWindowLanguage(hwnd)), static_cast<int>(g_settingsDpi));
            return 0;
        }
        break;
    case WM_SIZE:
        LayoutSettingsWindow(hwnd);
        return 0;
    case WM_VSCROLL:
    {
        int next = g_settingsScrollOffset;
        const int line = std::max(
            llp::geometry::ScaleDip(24, static_cast<int>(g_settingsDpi)),
            llp::geometry::ScaleTextDip(20, static_cast<int>(g_settingsDpi), g_adaptivePolicy.textScalePercent));
        RECT client = {};
        GetClientRect(hwnd, &client);
        switch (LOWORD(wParam))
        {
        case SB_LINEUP: next -= line; break;
        case SB_LINEDOWN: next += line; break;
        case SB_PAGEUP: next -= client.bottom - client.top; break;
        case SB_PAGEDOWN: next += client.bottom - client.top; break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK:
        {
            SCROLLINFO info = {};
            info.cbSize = sizeof(info);
            info.fMask = SIF_TRACKPOS;
            GetScrollInfo(hwnd, SB_VERT, &info);
            next = info.nTrackPos;
            break;
        }
        case SB_TOP: next = 0; break;
        case SB_BOTTOM: next = g_settingsContentHeight; break;
        default: return 0;
        }
        ScrollSettingsWindow(hwnd, next);
        return 0;
    }
    case WM_MOUSEWHEEL:
        ScrollSettingsWindow(hwnd, g_settingsScrollOffset - GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA * std::max(
            llp::geometry::ScaleDip(48, static_cast<int>(g_settingsDpi)),
            llp::geometry::ScaleTextDip(36, static_cast<int>(g_settingsDpi), g_adaptivePolicy.textScalePercent)));
        return 0;
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
        RefreshAdaptiveEnvironment();
        LayoutSettingsWindow(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    case WM_COMMAND:
    {
        if (g_settingsUpdating) return 0;
        const auto id = static_cast<SettingsControlId>(LOWORD(wParam));
        const int notification = HIWORD(wParam);
        if (id == SettingsControlId::Category && notification == LBN_SELCHANGE)
        {
            const int page = static_cast<int>(SendDlgItemMessageW(hwnd, ControlId(id), LB_GETCURSEL, 0, 0));
            if (page < 0 || page > 5) return 0;
            g_settingsUpdating = true;
            const bool valid = ValidateSettingsNumbers(hwnd)
                && ValidateSettingsFolder(hwnd, ReadSettingsWindowCandidate(hwnd).launchpadFolder);
            g_settingsUpdating = false;
            if (!valid) return 0;
            Settings candidate = g_settings;
            candidate.lastSettingsPage = page;
            if (SaveSettings(candidate))
            {
                g_settings.lastSettingsPage = page;
                g_settingsScrollOffset = 0;
                LayoutSettingsWindow(hwnd);
            }
            else
            {
                SendDlgItemMessageW(hwnd, ControlId(id), LB_SETCURSEL, g_settings.lastSettingsPage, 0);
                g_settingsStatus = SettingsText(hwnd, L"Could not save this page. Prior settings were kept.", L"无法保存页面，原设置已保留。");
                SetControlText(hwnd, SettingsControlId::Status, g_settingsStatus);
                LayoutSettingsWindow(hwnd);
            }
            return 0;
        }
        if (id == SettingsControlId::Browse && notification == BN_CLICKED)
        {
            IFileOpenDialog* dialog = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
            {
                DWORD options = 0;
                dialog->GetOptions(&options);
                dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
                dialog->SetTitle(SettingsText(hwnd, L"Choose your Launchpad folder", L"选择启动台文件夹"));
                if (SUCCEEDED(dialog->Show(hwnd)))
                {
                    IShellItem* folder = nullptr;
                    if (SUCCEEDED(dialog->GetResult(&folder)))
                    {
                        PWSTR path = nullptr;
                        if (SUCCEEDED(folder->GetDisplayName(SIGDN_FILESYSPATH, &path)))
                        {
                            SetControlText(hwnd, SettingsControlId::LaunchpadFolder, path);
                            CoTaskMemFree(path);
                            ApplySettingsFromWindow(hwnd);
                        }
                        folder->Release();
                    }
                }
                dialog->Release();
            }
            return 0;
        }
        if (id == SettingsControlId::ClearInputStats && notification == BN_CLICKED)
        {
            if (MessageBoxW(hwnd, SettingsText(hwnd, L"Clear all local keyboard and mouse statistics?", L"清空全部本地键鼠统计数据？"),
                SettingsText(hwnd, L"Clear input stats", L"清空键鼠统计"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES)
            {
                g_inputStats.ClearAll();
                g_inputStats.SaveToFile(GetInputStatsPath(), true);
                llp::stats::UpdateInputStatsPanel(GetDlgItem(hwnd, ControlId(SettingsControlId::InputStatsCanvas)),
                    g_inputStats.GetSnapshot(), g_adaptivePolicy.darkMode, IsChineseLanguage(SettingsWindowLanguage(hwnd)), static_cast<int>(g_settingsDpi));
                g_settingsStatus = SettingsText(hwnd, L"Input statistics cleared.", L"键鼠统计数据已清空。");
                SetControlText(hwnd, SettingsControlId::Status, g_settingsStatus);
            }
            return 0;
        }
        if (id == SettingsControlId::ClearHistory && notification == BN_CLICKED)
        {
            if (g_historyPersistence.PendingClearRequestId()) return 0;
            if (MessageBoxW(hwnd, SettingsText(hwnd, L"Clear local launch counts and recent apps? Favorites will be kept.", L"清除本机启动次数与最近使用记录？收藏将保留。"),
                SettingsText(hwnd, L"Clear launch history", L"清除启动历史"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return 0;
            const bool clearQueued = g_searchHistoryWritable && g_searchHistoryLoaded
                && g_historyPersistence.BeginClear(g_searchHistory, g_shellBroker, GetSearchHistoryPath());
            g_settingsStatus = clearQueued
                ? SettingsText(hwnd, L"Clearing launch history…", L"正在清除启动历史…")
                : SettingsText(hwnd, L"History is not writable. Nothing was cleared.", L"历史不可写入，未清除任何记录。");
            EnableWindow(GetDlgItem(hwnd, ControlId(id)), !clearQueued);
            SetControlText(hwnd, SettingsControlId::Status, g_settingsStatus);
            LayoutSettingsWindow(hwnd);
            return 0;
        }
        if (id == SettingsControlId::GlassPreset && notification == CBN_SELCHANGE)
        {
            const int presetIndex = static_cast<int>(SendDlgItemMessageW(hwnd, ControlId(id), CB_GETCURSEL, 0, 0));
            if (presetIndex >= 0 && presetIndex <= 2)
            {
                Settings temp = g_settings;
                ApplyGlassPresetValues(temp, presetIndex);
                const bool wasUpd = g_settingsUpdating;
                g_settingsUpdating = true;
                SetControlText(hwnd, SettingsControlId::GlassBlur, std::to_wstring(temp.glassBlurPercent));
                SetControlText(hwnd, SettingsControlId::GlassTint, std::to_wstring(temp.glassTintPercent));
                SetControlText(hwnd, SettingsControlId::GlassRefraction, std::to_wstring(temp.glassRefractionPx));
                SetControlText(hwnd, SettingsControlId::GlassRim, std::to_wstring(temp.glassRimPercent));
                g_settingsUpdating = wasUpd;
            }
            ApplySettingsFromWindow(hwnd);
            return 0;
        }
        const bool opticalEditCommitted = notification == EN_KILLFOCUS
            && (id == SettingsControlId::GlassBlur || id == SettingsControlId::GlassTint
                || id == SettingsControlId::GlassRefraction || id == SettingsControlId::GlassRim);
        if (opticalEditCommitted)
        {
            const bool wasUpd = g_settingsUpdating;
            g_settingsUpdating = true;
            SendDlgItemMessageW(hwnd, ControlId(SettingsControlId::GlassPreset), CB_SETCURSEL, 3, 0);
            g_settingsUpdating = wasUpd;
            ApplySettingsFromWindow(hwnd);
            return 0;
        }
        const bool comboChanged = notification == CBN_SELCHANGE
            && (id == SettingsControlId::DisplayMode || id == SettingsControlId::Language || id == SettingsControlId::IconSize);
        const bool toggleChanged = notification == BN_CLICKED
            && (id == SettingsControlId::StartWithWindows || id == SettingsControlId::ResetSearchOnOpen
                || id == SettingsControlId::ShowRecentAndFavorites || id == SettingsControlId::TrackLaunchHistory
                || id == SettingsControlId::ReduceMotion || id == SettingsControlId::EnableEverythingSearch
                || id == SettingsControlId::EnableInputStats);
        const bool editCommitted = notification == EN_KILLFOCUS
            && (id == SettingsControlId::LaunchpadFolder || id == SettingsControlId::Hotkey
                || id == SettingsControlId::SpotlightWidth || id == SettingsControlId::SpotlightHeight
                || id == SettingsControlId::MouseBias
                || id == SettingsControlId::AppSpacing || id == SettingsControlId::WheelSensitivity);
        if (comboChanged || toggleChanged || editCommitted)
        {
            ApplySettingsFromWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ControlId(SettingsControlId::Save) || LOWORD(wParam) == IDOK)
        {
            if (ApplySettingsFromWindow(hwnd) && IsWindow(hwnd)) CloseSettingsWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ControlId(SettingsControlId::Apply))
        {
            ApplySettingsFromWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ControlId(SettingsControlId::Cancel) || LOWORD(wParam) == IDCANCEL)
        {
            CloseSettingsWindow(hwnd);
            return 0;
        }
        break;
    }
    case WmCloseSettingsAfterApply:
        CloseSettingsWindow(hwnd);
        return 0;
    case WM_CLOSE:
        if (!g_settingsUpdating && !ApplySettingsFromWindow(hwnd)) return 0;
        if (!IsWindow(hwnd)) return 0;
        CloseSettingsWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_settingsHwnd == hwnd) g_settingsHwnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

llp::settings_ui::SettingsViewModel BuildSettingsViewModel()
{
    llp::settings_ui::SettingsViewModel vm;
    vm.launchpadFolder = g_settings.launchpadFolder;
    vm.hotkey = g_settings.hotkey;
    vm.displayMode = g_settings.displayMode;
    vm.language = g_settings.language;
    vm.spotlightWidth = g_settings.spotlightWidth;
    vm.spotlightHeight = g_settings.spotlightHeight;
    vm.iconSize = g_settings.iconSize;
    vm.appSpacing = g_settings.appSpacing;
    vm.wheelSensitivity = g_settings.wheelSensitivity;
    vm.startWithWindows = g_settings.startWithWindows;
    vm.resetSearchOnOpen = g_settings.resetSearchOnOpen;
    vm.showRecentAndFavorites = g_settings.showRecentAndFavorites;
    vm.trackLaunchHistory = g_settings.trackLaunchHistory;
    vm.reduceMotion = g_settings.reduceMotion;
    vm.enableEverythingSearch = g_settings.enableEverythingSearch;
    vm.enableInputStats = g_settings.enableInputStats;
    vm.enableHotwordsNoPrefix = g_settings.enableHotwordsNoPrefix;
    vm.enableInlineCalculator = g_settings.enableInlineCalculator;
    vm.hotwords = g_hotwords.Entries();
    vm.glassPreset = g_settings.glassPreset;
    vm.glassBlurPercent = g_settings.glassBlurPercent;
    vm.glassTintPercent = g_settings.glassTintPercent;
    vm.glassRefractionPx = g_settings.glassRefractionPx;
    vm.glassRimPercent = g_settings.glassRimPercent;
    vm.spotlightMouseBiasPercent = g_settings.spotlightMouseBiasPercent;
    vm.lastSettingsPage = g_settings.lastSettingsPage;
    vm.darkMode = g_adaptivePolicy.darkMode;
    vm.everythingAvailable = llp::everything::IsEverythingRunning();
    vm.catalogItemCount = static_cast<int>(g_items.size());
    vm.dataDirectory = GetLightLaunchpadDataPath();
    vm.statusMessage = g_settingsStatus;
    vm.versionLabel = L"V1.14";
    return vm;
}

bool ApplySettingsFromViewModel(const llp::settings_ui::SettingsViewModel& vm, std::wstring& statusOut)
{
    const Settings previous = g_settings;
    Settings candidate = g_settings;
    candidate.launchpadFolder = vm.launchpadFolder;
    candidate.hotkey = vm.hotkey;
    candidate.displayMode = vm.displayMode;
    candidate.language = vm.language;
    candidate.spotlightWidth = std::clamp(vm.spotlightWidth, 540, 1100);
    candidate.spotlightHeight = std::clamp(vm.spotlightHeight, 340, 760);
    candidate.iconSize = std::clamp(vm.iconSize, 40, 84);
    candidate.appSpacing = std::clamp(vm.appSpacing, 6, 24);
    candidate.wheelSensitivity = std::clamp(vm.wheelSensitivity, 0.5, 2.5);
    candidate.startWithWindows = vm.startWithWindows;
    candidate.resetSearchOnOpen = vm.resetSearchOnOpen;
    candidate.showRecentAndFavorites = vm.showRecentAndFavorites;
    candidate.trackLaunchHistory = vm.trackLaunchHistory;
    candidate.reduceMotion = vm.reduceMotion;
    candidate.enableEverythingSearch = vm.enableEverythingSearch;
    candidate.enableInputStats = vm.enableInputStats;
    candidate.enableHotwordsNoPrefix = vm.enableHotwordsNoPrefix;
    candidate.enableInlineCalculator = vm.enableInlineCalculator;
    candidate.glassPreset = vm.glassPreset;
    candidate.glassBlurPercent = std::clamp(vm.glassBlurPercent, 0, 100);
    candidate.glassTintPercent = std::clamp(vm.glassTintPercent, 0, 40);
    candidate.glassRefractionPx = std::clamp(vm.glassRefractionPx, 0, 60);
    candidate.glassRimPercent = std::clamp(vm.glassRimPercent, 0, 150);
    candidate.spotlightMouseBiasPercent = std::clamp(vm.spotlightMouseBiasPercent, 0, 100);

    int reservedHotkeyId = 0;
    std::wstring hotkeyFailure;
    if (!ReserveCandidateHotkey(candidate, reservedHotkeyId, hotkeyFailure))
    {
        statusOut = hotkeyFailure;
        g_settingsStatus = hotkeyFailure;
        return false;
    }

    const bool startupChanged = candidate.startWithWindows != previous.startWithWindows;
    StartupRegistrationSnapshot startupSnapshot;
    if (startupChanged)
    {
        if (!CaptureStartupRegistration(startupSnapshot) || !SetStartWithWindows(candidate.startWithWindows))
        {
            ReleaseReservedHotkey(reservedHotkeyId);
            statusOut = IsChineseLanguage(candidate.language) ? L"开机自启写入失败" : L"Startup registration failed";
            g_settingsStatus = statusOut;
            return false;
        }
    }

    if (!SaveSettings(candidate))
    {
        if (startupChanged) RestoreStartupRegistration(startupSnapshot);
        ReleaseReservedHotkey(reservedHotkeyId);
        statusOut = IsChineseLanguage(candidate.language) ? L"保存配置文件失败" : L"Failed to save settings";
        g_settingsStatus = statusOut;
        return false;
    }

    if (reservedHotkeyId != 0)
    {
        UnregisterHotKey(g_hwnd, g_activeHotkeyId);
        g_activeHotkeyId = reservedHotkeyId;
        g_hotkeyRegistered = true;
    }

    g_settings = candidate;
    if (candidate.iconSize != previous.iconSize) g_materialIconRasters.clear();
    if (!SamePath(previous.launchpadFolder, candidate.launchpadFolder)) ReloadData();
    g_searchHistory.SetTrackingEnabled(g_settings.trackLaunchHistory);
    RebuildSearchIndex();
    if (previous.enableInputStats != candidate.enableInputStats)
    {
        g_inputStats.SetEnabled(candidate.enableInputStats);
        g_inputStats.SyncRawInputRegistration(g_hwnd);
    }
    if (candidate.reduceMotion != previous.reduceMotion) RefreshAdaptiveEnvironment();
    RebuildFiltered();
    const bool geometryChanged = candidate.spotlightWidth != previous.spotlightWidth || candidate.spotlightHeight != previous.spotlightHeight;
    if (geometryChanged) ReleaseSpotlightBackdrop();
    PositionWindow();
    if (ContainsIgnoreCase(candidate.displayMode, L"Spotlight") && g_hwnd && IsWindowVisible(g_hwnd)
        && (geometryChanged || candidate.reduceMotion != previous.reduceMotion))
    {
        RebuildVisibleMaterialRenderer();
    }
    RequestSearchRepaint(g_hwnd, true);

    statusOut = IsChineseLanguage(g_settings.language)
        ? (L"已保存 · " + g_settings.hotkey)
        : (L"Saved · " + g_settings.hotkey);
    g_settingsStatus = statusOut;
    return true;
}

llp::settings_ui::SettingsCallbacks BuildSettingsStudioCallbacks()
{
    llp::settings_ui::SettingsCallbacks cb;
    cb.readState = []() { return BuildSettingsViewModel(); };
    cb.applySettings = [](const llp::settings_ui::SettingsViewModel& vm, std::wstring& statusOut) {
        return ApplySettingsFromViewModel(vm, statusOut);
    };
    cb.previewGlass = [](const llp::settings_ui::SettingsViewModel& vm) {
        g_settings.glassPreset = vm.glassPreset;
        g_settings.glassBlurPercent = std::clamp(vm.glassBlurPercent, 0, 100);
        g_settings.glassTintPercent = std::clamp(vm.glassTintPercent, 0, 40);
        g_settings.glassRefractionPx = std::clamp(vm.glassRefractionPx, 0, 60);
        g_settings.glassRimPercent = std::clamp(vm.glassRimPercent, 0, 150);
        g_settings.spotlightMouseBiasPercent = std::clamp(vm.spotlightMouseBiasPercent, 0, 100);
        if (g_hwnd && IsWindowVisible(g_hwnd)) RequestSearchRepaint(g_hwnd, true);
    };
    cb.browseFolder = [](HWND owner, std::wstring& selectedFolder) -> bool {
        IFileOpenDialog* dialog = nullptr;
        bool ok = false;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        {
            DWORD options = 0;
            dialog->GetOptions(&options);
            dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            dialog->SetTitle(Text(L"Choose your Launchpad folder", L"选择启动台文件夹"));
            if (SUCCEEDED(dialog->Show(owner)))
            {
                IShellItem* folder = nullptr;
                if (SUCCEEDED(dialog->GetResult(&folder)))
                {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(folder->GetDisplayName(SIGDN_FILESYSPATH, &path)))
                    {
                        selectedFolder = path;
                        CoTaskMemFree(path);
                        ok = true;
                    }
                    folder->Release();
                }
            }
            dialog->Release();
        }
        return ok;
    };
    cb.openLaunchpadFolder = []() { OpenLaunchpadFolder(); };
    cb.rescanCatalog = []() { ReloadData(); };
    cb.importSystemShortcuts = []() -> int {
        ImportStartMenuApps();
        return 0;
    };
    cb.clearLaunchHistory = []() {
        if (g_searchHistoryWritable && g_searchHistoryLoaded && !g_historyPersistence.PendingClearRequestId())
        {
            g_historyPersistence.BeginClear(g_searchHistory, g_shellBroker, GetSearchHistoryPath());
        }
    };
    cb.clearInputStats = []() {
        g_inputStats.ClearAll();
        g_inputStats.SaveToFile(GetInputStatsPath(), true);
    };
    cb.openDataDirectory = []() {
        g_shellBroker.RequestOpenFolder(GetLightLaunchpadDataPath());
    };
    cb.exportDiagnostics = [](std::wstring& outPath) -> bool {
        const std::wstring dir = GetLightLaunchpadDataPath();
        outPath = JoinPath(dir, L"diagnostics-summary.txt");
        const std::wstring summary = BuildDiagnosticsSummary();
        const std::string utf8 = llp::persistence::WideToUtf8(summary);
        HANDLE h = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const BOOL ok = WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        CloseHandle(h);
        if (ok) g_shellBroker.RequestOpenFolder(dir);
        return ok != FALSE;
    };
    cb.resetDefaults = []() {
        Settings def;
        def.launchpadFolder = g_settings.launchpadFolder;
        def.initialImportCompleted = g_settings.initialImportCompleted;
        def.language = g_settings.language;
        std::wstring status;
        g_settings = def;
        SaveSettings(g_settings);
        g_inputStats.SetEnabled(g_settings.enableInputStats);
        g_inputStats.SyncRawInputRegistration(g_hwnd);
        RefreshAdaptiveEnvironment();
        RebuildFiltered();
        PositionWindow();
        RequestSearchRepaint(g_hwnd, true);
    };
    cb.readInputStats = []() { g_inputStats.FlushActiveAppFocus(); return g_inputStats.GetSnapshot(); };
    cb.toggleHotword = [](size_t index, bool enabled) {
        g_hotwords.SetEntryEnabled(index, enabled);
        g_hotwords.SaveToFile(GetHotwordsPath());
        RebuildFiltered();
    };
    cb.addHotword = [](const llp::hotwords::HotwordEntry& entry) -> bool {
        if (!g_hotwords.AddOrUpdateEntry(entry)) return false;
        g_hotwords.SaveToFile(GetHotwordsPath());
        RebuildFiltered();
        return true;
    };
    cb.removeHotword = [](size_t index) -> bool {
        if (!g_hotwords.RemoveEntry(index)) return false;
        g_hotwords.SaveToFile(GetHotwordsPath());
        RebuildFiltered();
        return true;
    };
    cb.openHotwordsFile = []() {
        const auto p = GetHotwordsPath();
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) g_hotwords.SaveToFile(p);
        ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    cb.reloadHotwords = []() {
        g_hotwords.LoadFromFile(GetHotwordsPath());
        RebuildFiltered();
    };
    cb.resetHotwords = []() {
        g_hotwords.ResetToDefaults();
        g_hotwords.SaveToFile(GetHotwordsPath());
        RebuildFiltered();
    };
    cb.onPageChanged = [](int page) {
        g_settings.lastSettingsPage = std::clamp(page, 0, 6);
        SaveSettings(g_settings);
    };
    cb.onClosed = []() {
        g_settingsHwnd = nullptr;
    };
    return cb;
}

void ShowSettingsWindow()
{
    if (!g_searchHistoryLoaded && !g_catalogRefreshPending) RequestCatalogRefresh();
    g_settingsHwnd = llp::settings_ui::ShowSettingsStudio(
        g_diagnosticsUiMode ? nullptr : g_hwnd,
        BuildSettingsStudioCallbacks(),
        g_settings.lastSettingsPage);
}

struct TextInputState
{
    std::wstring title;
    std::wstring label;
    std::wstring value;
    bool accepted = false;
    HWND edit = nullptr;
    UINT dpi = 96;
    int textScalePercent = 100;
    HFONT font = nullptr;
    llp::geometry::TextInputMetrics metrics;
};

SIZE TextInputWindowSize(const llp::geometry::TextInputMetrics& metrics, UINT dpi)
{
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    constexpr DWORD extendedStyle = WS_EX_DLGMODALFRAME | WS_EX_TOOLWINDOW;
    RECT bounds = { 0, 0, metrics.clientWidthPx, metrics.clientHeightPx };
    using AdjustWindowRectExForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    const auto adjustForDpi = reinterpret_cast<AdjustWindowRectExForDpiFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    if (adjustForDpi) adjustForDpi(&bounds, style, FALSE, extendedStyle, dpi);
    else AdjustWindowRectEx(&bounds, style, FALSE, extendedStyle);
    return { bounds.right - bounds.left, bounds.bottom - bounds.top };
}

void ApplyTextInputLayout(HWND hwnd, TextInputState& state)
{
    const auto& metrics = state.metrics;
    const auto move = [&](int id, const llp::geometry::Rect& bounds) {
        if (HWND control = GetDlgItem(hwnd, id))
        {
            MoveWindow(
                control,
                bounds.left,
                bounds.top,
                std::max(1, bounds.right - bounds.left),
                std::max(1, bounds.bottom - bounds.top),
                TRUE);
        }
    };
    move(2, metrics.label);
    move(1, metrics.edit);
    move(IDOK, metrics.ok);
    move(IDCANCEL, metrics.cancel);

    HFONT nextFont = CreateFontW(
        -metrics.fontHeightPx,
        0,
        0,
        0,
        FW_NORMAL,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY,
        DEFAULT_PITCH,
        L"Segoe UI");
    if (nextFont)
    {
        for (const int id : { 2, 1, IDOK, IDCANCEL })
        {
            if (HWND control = GetDlgItem(hwnd, id))
            {
                SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(nextFont), TRUE);
                SetWindowTheme(control, L"Explorer", nullptr);
            }
        }
        if (state.font) DeleteObject(state.font);
        state.font = nextFont;
    }
}

void ResizeTextInputWindow(HWND hwnd, TextInputState& state, const RECT* suggested)
{
    const SIZE windowSize = TextInputWindowSize(state.metrics, state.dpi);
    RECT current = {};
    GetWindowRect(hwnd, &current);
    const int x = suggested ? suggested->left : current.left;
    const int y = suggested ? suggested->top : current.top;
    SetWindowPos(
        hwnd,
        nullptr,
        x,
        y,
        windowSize.cx,
        windowSize.cy,
        SWP_NOACTIVATE | SWP_NOZORDER);
    ApplyTextInputLayout(hwnd, state);
}

LRESULT CALLBACK TextInputWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* state = reinterpret_cast<TextInputState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message)
    {
    case WM_CREATE:
    {
        state = reinterpret_cast<TextInputState*>(reinterpret_cast<LPCREATESTRUCTW>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        SetWindowTextW(hwnd, state->title.c_str());
        CreateWindowW(L"STATIC", state->label.c_str(), WS_CHILD | WS_VISIBLE, 0, 0, 1, 1, hwnd, reinterpret_cast<HMENU>(2), g_instance, nullptr);
        state->edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", state->value.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd, reinterpret_cast<HMENU>(1), g_instance, nullptr);
        CreateWindowW(L"BUTTON", Text(L"OK", L"确定"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 1, 1, hwnd, reinterpret_cast<HMENU>(IDOK), g_instance, nullptr);
        CreateWindowW(L"BUTTON", Text(L"Cancel", L"取消"), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 1, 1, hwnd, reinterpret_cast<HMENU>(IDCANCEL), g_instance, nullptr);
        ApplyTextInputLayout(hwnd, *state);
        SendMessageW(state->edit, EM_SETSEL, 0, -1);
        SetFocus(state->edit);
        return 0;
    }
    case WM_DPICHANGED:
        if (state)
        {
            const UINT nextDpi = LOWORD(wParam);
            if (nextDpi > 0) state->dpi = nextDpi;
            state->metrics = llp::geometry::BuildTextInputMetrics({
                static_cast<int>(state->dpi),
                state->textScalePercent
            });
            ResizeTextInputWindow(hwnd, *state, reinterpret_cast<const RECT*>(lParam));
            return 0;
        }
        break;
    case WM_SETTINGCHANGE:
        if (state)
        {
            RefreshAdaptiveEnvironment();
            state->textScalePercent = g_adaptivePolicy.textScalePercent;
            state->metrics = llp::geometry::BuildTextInputMetrics({
                static_cast<int>(state->dpi),
                state->textScalePercent
            });
            ResizeTextInputWindow(hwnd, *state, nullptr);
            return 0;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK && state)
        {
            state->value = GetControlText(hwnd, 1, 512);
            state->accepted = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDCANCEL)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (state && state->font)
        {
            DeleteObject(state->font);
            state->font = nullptr;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

bool ShowTextInputDialog(const std::wstring& title, const std::wstring& label, const std::wstring& initialValue, std::wstring& result)
{
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.hInstance = g_instance;
        wc.lpfnWndProc = TextInputWndProc;
        wc.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = TextInputWindowClassName;
        RegisterClassExW(&wc);
        registered = true;
    }

    TextInputState state;
    state.title = title;
    state.label = label;
    state.value = initialValue;
    state.dpi = g_windowDpi;
    state.textScalePercent = g_adaptivePolicy.textScalePercent;
    state.metrics = llp::geometry::BuildTextInputMetrics({
        static_cast<int>(state.dpi),
        state.textScalePercent
    });
    const SIZE windowSize = TextInputWindowSize(state.metrics, state.dpi);
    ++g_modalDialogDepth;
    HWND dialog = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_TOOLWINDOW,
        TextInputWindowClassName,
        title.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        windowSize.cx,
        windowSize.cy,
        g_hwnd,
        nullptr,
        g_instance,
        &state);
    if (!dialog)
    {
        --g_modalDialogDepth;
        return false;
    }

    EnableWindow(g_hwnd, FALSE);
    ShowWindow(dialog, SW_SHOW);
    SetForegroundWindow(dialog);

    MSG msg = {};
    while (IsWindow(dialog) && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessageW(dialog, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    --g_modalDialogDepth;
    if (state.accepted)
    {
        result = Trim(state.value);
        return !result.empty();
    }
    return false;
}

void ShowTrayMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, TrayOpenCommand, Text(L"Open launchpad", L"打开启动台"));
    AppendMenuW(menu, MF_STRING, TrayOpenFolderCommand, Text(L"Open folder", L"打开文件夹"));
    AppendMenuW(menu, MF_STRING, TrayRefreshCommand, Text(L"Refresh", L"刷新"));
    AppendMenuW(menu, MF_STRING, TrayClipboardCommand, Text(L"Clipboard History (Alt+V)", L"剪贴板历史 (Alt+V)"));
    const auto awakeStatus = llp::quicktools::GetKeepAwakeStatus();
    const std::wstring awakeLabel = awakeStatus.active
        ? (std::wstring(Text(L"Keep Awake (", L"防休眠模式 (")) + awakeStatus.label + L")")
        : Text(L"Keep Awake (Caffeine)", L"防休眠模式（咖啡因）");
    AppendMenuW(menu, MF_STRING | (awakeStatus.active ? MF_CHECKED : MF_UNCHECKED), TrayKeepAwakeCommand, awakeLabel.c_str());
    const auto clickerStatus = llp::quicktools::GetAutoClickerStatus();
    const std::wstring clickerLabel = clickerStatus.active
        ? (std::wstring(Text(L"Auto Clicker (", L"鼠标连点器 (")) + clickerStatus.label + L")\tCtrl+Alt+D")
        : Text(L"Auto Clicker\tCtrl+Alt+D", L"鼠标连点器\tCtrl+Alt+D");
    AppendMenuW(menu, MF_STRING | (clickerStatus.active ? MF_CHECKED : MF_UNCHECKED), TrayAutoClickerCommand, clickerLabel.c_str());
    AppendMenuW(menu, MF_STRING, TrayColorPickerCommand, Text(L"Screen Color Picker (>color)", L"屏幕取色器 (>color)"));
    if (llp::quicktools::GetPinnedImageCount() > 0)
    {
        AppendMenuW(menu, MF_STRING, TrayClosePinsCommand, Text(L"Close All Pinned Images", L"关闭全部屏幕贴图"));
    }
    AppendMenuW(menu, MF_STRING, TrayInputStatsCommand, Text(L"Input Stats", L"键鼠统计"));
    AppendMenuW(menu, MF_STRING, TraySettingsCommand, Text(L"Settings\tCtrl+,", L"设置\tCtrl+,"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, TrayExitCommand, Text(L"Exit", L"退出"));
    POINT point = {};
    GetCursorPos(&point);
    SetForegroundWindow(g_hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, g_hwnd, nullptr);
    DestroyMenu(menu);
}

void HandleTrayNotification(LPARAM lParam)
{
    const UINT event = LOWORD(lParam);
    if (event == NIN_SELECT || event == WM_LBUTTONUP)
    {
        ToggleNativeUi();
        return;
    }

    if (event == WM_CONTEXTMENU || event == WM_RBUTTONUP)
    {
        ShowTrayMenu();
    }
}

void LaunchItemBySourcePath(const std::wstring& sourcePath)
{
    auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& item) {
        return SamePath(item.sourcePath, sourcePath);
    });
    if (found != g_items.end())
    {
        if (g_shellBroker.RequestLaunch(found->sourcePath) != 0) HideNativeUi();
        else MessageBoxW(g_hwnd, L"The Shell broker is unavailable; the item was not launched.", L"LightLaunchpad launch", MB_ICONWARNING | MB_OK);
    }
}

void OpenItemLocation(const std::wstring& sourcePath)
{
    if (g_shellBroker.RequestOpenLocation(sourcePath) == 0)
    {
        MessageBoxW(g_hwnd, L"The Shell broker is unavailable; the item location was not opened.", L"LightLaunchpad", MB_ICONWARNING | MB_OK);
    }
}

void ShowItemContextMenu(POINT point, int filteredIndex)
{
    if (filteredIndex < 0 || filteredIndex >= static_cast<int>(g_filtered.size())) return;
    const auto& item = g_items[g_filtered[filteredIndex]];
    if (g_launchpadState.IsEditing() && !IsSelected(item.sourcePath))
    {
        SetSingleSelection(item.sourcePath);
    }
    g_contextItemPaths = g_launchpadState.IsEditing() ? ResolveDragSourcePaths(item) : std::vector<std::wstring>{ item.sourcePath };

    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, ItemLaunchCommand, Text(L"Launch", L"启动"));
    AppendMenuW(menu, MF_STRING, ItemOpenLocationCommand, Text(L"Open file location", L"打开文件位置"));
    const bool allFavorite = std::all_of(g_contextItemPaths.begin(), g_contextItemPaths.end(), [](const std::wstring& sourcePath) {
        const auto found = std::find_if(g_items.begin(), g_items.end(), [&](const LaunchItem& candidate) {
            return SamePath(candidate.sourcePath, sourcePath);
        });
        return found != g_items.end() && g_searchHistory.Get(found->stableId).favorite;
    });
    AppendMenuW(
        menu,
        MF_STRING,
        allFavorite ? ItemUnfavoriteCommand : ItemFavoriteCommand,
        allFavorite ? Text(L"Remove from Favorites", L"取消收藏") : Text(L"Add to Favorites", L"加入收藏"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (g_launchpadState.IsEditing())
    {
        AppendMenuW(menu, g_contextItemPaths.size() > 1 ? MF_STRING | MF_GRAYED : MF_STRING, ItemRenameCommand, Text(L"Rename", L"重命名"));
        AppendMenuW(menu, MF_STRING, ItemRemoveCommand, g_contextItemPaths.size() > 1 ? Text(L"Delete selected icons", L"删除已选图标") : Text(L"Delete icon", L"删除图标"));
    }
    else AppendMenuW(menu, MF_STRING, WorkspaceToggleEditCommand, Text(L"Edit apps and regions", L"编辑应用与区域"));
    ClientToScreen(g_hwnd, &point);
    SetForegroundWindow(g_hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, g_hwnd, nullptr);
    DestroyMenu(menu);
}

void ShowRegionContextMenu(POINT point, const std::wstring& regionId)
{
    if (!g_launchpadState.IsEditing())
    {
        ShowWorkspaceContextMenu(point);
        return;
    }
    g_contextRegionId = regionId;
    if (!IsRegionSelected(regionId))
    {
        SetSingleRegionSelection(regionId);
    }
    g_contextRegionIds = ResolveRegionContextIds(regionId);
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const UINT deleteFlags = IsUncategorizedRegion(regionId)
        ? MF_STRING | MF_GRAYED
        : MF_STRING;
    const bool canDeleteAny = std::any_of(g_contextRegionIds.begin(), g_contextRegionIds.end(), [](const std::wstring& id) {
        return !IsUncategorizedRegion(id);
    });
    AppendMenuW(menu, MF_STRING, RegionRenameCommand, Text(L"Rename region", L"重命名 region"));
    AppendMenuW(menu, deleteFlags, RegionDeleteCommand, Text(L"Delete region", L"删除 region"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, g_contextRegionIds.empty() ? MF_STRING | MF_GRAYED : MF_STRING, RegionRenameSelectedCommand, Text(L"Rename selected regions", L"重命名已选 region"));
    AppendMenuW(menu, canDeleteAny ? MF_STRING : MF_STRING | MF_GRAYED, RegionDeleteSelectedCommand, Text(L"Delete selected regions", L"删除已选 region"));
    ClientToScreen(g_hwnd, &point);
    SetForegroundWindow(g_hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, g_hwnd, nullptr);
    DestroyMenu(menu);
}

void ShowWorkspaceContextMenu(POINT point)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, WorkspaceToggleEditCommand, g_launchpadState.IsEditing() ? Text(L"Done editing", L"完成编辑") : Text(L"Edit apps and regions", L"编辑应用与区域"));
    AppendMenuW(menu, MF_STRING, TraySettingsCommand, Text(L"Settings\tCtrl+,", L"设置\tCtrl+,"));
    if (g_launchpadState.IsEditing())
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, WorkspaceCreateRegionCommand, Text(L"Create region", L"新建 region"));
        AppendMenuW(menu, MF_STRING, WorkspaceImportFilesCommand, Text(L"Import files", L"导入文件"));
        AppendMenuW(menu, MF_STRING, WorkspaceImportStartMenuCommand, Text(L"Import Start Menu apps", L"导入开始菜单应用"));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, WorkspaceSelectAllCommand, Text(L"Select all", L"全选"));
        AppendMenuW(menu, MF_STRING, WorkspaceClearSelectionCommand, Text(L"Clear selection", L"清除选择"));
    }
    ClientToScreen(g_hwnd, &point);
    SetForegroundWindow(g_hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, g_hwnd, nullptr);
    DestroyMenu(menu);
}

HFONT CreateSearchInputFont()
{
    return CreateFontW(26, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

int MeasureSearchPrefixGdi(HWND hwnd, const std::wstring& text, size_t position)
{
    HDC dc = GetDC(hwnd);
    if (!dc) return 0;
    HFONT font = CreateSearchInputFont();
    HGDIOBJ oldFont = SelectObject(dc, font);
    const int width = MeasureTextWidthGdi(dc, text.substr(0, std::min(position, text.size())));
    SelectObject(dc, oldFont);
    DeleteObject(font);
    ReleaseDC(hwnd, dc);
    return width;
}

size_t SearchTextPositionFromClientX(HWND hwnd, int clientX)
{
    RECT client = {};
    GetClientRect(hwnd, &client);
    const RECT textRect = SearchTextRect(SearchRect(client));
    const std::wstring text = SearchCommittedText();
    const int contentX = clientX - textRect.left + g_searchTextOffset;
    int previousWidth = 0;
    for (size_t position = 1; position <= text.size(); ++position)
    {
        const unsigned int current = static_cast<unsigned short>(text[position - 1]);
        if (current >= 0xD800 && current <= 0xDBFF && position < text.size()) continue;
        const int width = MeasureSearchPrefixGdi(hwnd, text, position);
        if (contentX < previousWidth + (width - previousWidth) / 2) return position - 1;
        previousWidth = width;
    }
    return text.size();
}

POINT SearchCaretClientPoint(HWND hwnd)
{
    RECT client = {};
    GetClientRect(hwnd, &client);
    const RECT textRect = SearchTextRect(SearchRect(client));
    const std::wstring displayText = SearchDisplayText();
    const int caretWidth = MeasureSearchPrefixGdi(hwnd, displayText, g_searchInput.DisplayCaret());
    const int totalWidth = MeasureSearchPrefixGdi(hwnd, displayText, displayText.size());
    UpdateSearchTextOffset(caretWidth, totalWidth, std::max(1L, textRect.right - textRect.left - 4));
    return {
        std::clamp(textRect.left + caretWidth - g_searchTextOffset, textRect.left + 1, textRect.right - 2),
        textRect.bottom - 8
    };
}

void UpdateImeWindowPosition(HWND hwnd)
{
    if (!hwnd) return;
    HIMC context = ImmGetContext(hwnd);
    if (!context) return;
    const POINT caret = SearchCaretClientPoint(hwnd);
    COMPOSITIONFORM composition = {};
    composition.dwStyle = CFS_POINT;
    composition.ptCurrentPos = caret;
    CANDIDATEFORM candidate = {};
    candidate.dwIndex = 0;
    candidate.dwStyle = CFS_CANDIDATEPOS;
    candidate.ptCurrentPos = caret;
    const bool compositionApplied = ImmSetCompositionWindow(context, &composition) != FALSE;
    const bool candidateApplied = ImmSetCandidateWindow(context, &candidate) != FALSE;
    g_lastImeCandidatePoint = caret;
    g_imeCandidatePositionApplied = compositionApplied && candidateApplied;
    ImmReleaseContext(hwnd, context);
}

std::wstring ReadClipboardText(HWND hwnd)
{
    if (!OpenClipboard(hwnd)) return {};
    std::wstring result;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data)
    {
        const wchar_t* text = static_cast<const wchar_t*>(GlobalLock(data));
        if (text)
        {
            result = text;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    std::wstring sanitized;
    sanitized.reserve(result.size());
    bool previousSpace = false;
    for (wchar_t character : result)
    {
        if (character == L'\r' || character == L'\n' || character == L'\t')
        {
            if (!previousSpace && !sanitized.empty()) sanitized.push_back(L' ');
            previousSpace = true;
        }
        else if (character >= 32)
        {
            sanitized.push_back(character);
            previousSpace = character == L' ';
        }
    }
    return sanitized;
}

bool WriteClipboardText(HWND hwnd, const std::wstring& text)
{
    if (text.empty() || !OpenClipboard(hwnd)) return false;
    const SIZE_T bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!data)
    {
        CloseClipboard();
        return false;
    }
    void* destination = GlobalLock(data);
    if (!destination)
    {
        GlobalFree(data);
        CloseClipboard();
        return false;
    }
    std::memcpy(destination, text.c_str(), bytes);
    GlobalUnlock(data);
    bool succeeded = false;
    if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data))
    {
        succeeded = true;
        data = nullptr;
    }
    if (data) GlobalFree(data);
    CloseClipboard();
    return succeeded;
}

void SearchTextChanged(HWND hwnd, bool erase)
{
    g_scrollOffset = 0;
    RebuildFiltered();
    UpdateImeWindowPosition(hwnd);
    RequestSearchRepaint(hwnd, erase);
    g_searchAccessibility.NotifyTextChanged();
    g_searchAccessibility.NotifySelectionChanged();
}

void SearchCaretChanged(HWND hwnd)
{
    UpdateImeWindowPosition(hwnd);
    RequestSearchRepaint(hwnd, false);
    g_searchAccessibility.NotifySelectionChanged();
}

void AccessibilityFocus(void*)
{
    ActivateSearchInput();
}

bool AccessibilitySearchHasFocus(void*)
{
    return IsSpotlightMode()
        ? g_spotlightState.Focus() == llp::interaction::FocusArea::Search
        : g_searchInputActive;
}

void AccessibilityTextChanged(void*)
{
    SearchTextChanged(g_hwnd, true);
}

void AccessibilitySelectionChanged(void*)
{
    SearchCaretChanged(g_hwnd);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WmDesktopSwitch)
    {
        RebuildMaterialAfterDesktopEnvironmentChange(hwnd, false);
        return 0;
    }
    if (message == WmMaterialRendererStatus)
    {
        WriteMaterialProbeState(hwnd);
        const auto* materialProbe = reinterpret_cast<const MaterialProbeHostState*>(
            GetPropW(hwnd, MaterialProbeProperty));
        const auto* statusRenderer = materialProbe && materialProbe->renderer
            ? materialProbe->renderer
            : &g_materialRenderer;
        const auto statusDiagnostics = statusRenderer->SnapshotDiagnostics();
        if (g_hiddenFootprintNeedsPostRendererTrim
            && llp::material::CanFinalizeHiddenWorkerCleanup(statusDiagnostics,
                g_requestedMaterialActivation, IsWindowVisible(hwnd) != FALSE,
                g_motionTimeline.TargetVisible()))
        {
            // The initial trim runs at the animation boundary and intentionally
            // remains non-blocking. This completion also follows backend owner
            // destruction and CoUninitialize; it is not a GPU-retirement fence.
            TrimHiddenFootprint();
            g_hiddenFootprintNeedsPostRendererTrim = false;
        }
        if (SpotlightComposeHideLifetimeProbeEnabled()
            && statusDiagnostics.composeLifetimeProbeEntered
            && !g_spotlightFlowProbe.composeHideLifetimeInjected)
        {
            g_spotlightFlowProbe.composeHideLifetimeInjected = true;
            g_materialRenderer.Hide();
            WriteSpotlightFlowReadyState();
            return 0;
        }
        const auto latestHideRaceMode = SpotlightLatestHideRaceProbeMode();
        if (g_spotlightFallbackRestorePending
            && statusDiagnostics.state == llp::material::LifecycleState::Stopping
            && !latestHideRaceMode.empty()
            && !g_spotlightFlowProbe.latestHideRaceInjected)
        {
            g_spotlightFlowProbe.latestHideRaceInjected = true;
            g_spotlightFlowProbe.latestHideRaceMode = latestHideRaceMode;
            g_spotlightFallbackRestorePending = false;
            g_spotlightFallbackRestoreActivation = 0;
            RECT client = {};
            GetClientRect(hwnd, &client);
            if (latestHideRaceMode == L"show-hide")
            {
                const auto request = CurrentMaterialShowRequest(g_materialSceneGeneration);
                g_spotlightFlowProbe.latestHideRaceActivation = request.activation;
                g_materialRenderer.Show(request);
            }
            else
            {
                auto scene = BuildMaterialSceneSnapshot(client);
                g_spotlightFlowProbe.latestHideRaceGeneration = scene->generation;
                g_materialRenderer.Submit(scene);
            }
            g_materialRenderer.Hide();
            g_materialRenderer.AcknowledgeStoppingStatusForDevelopment();
            WriteSpotlightFlowReadyState();
            return 0;
        }
        if (g_spotlightFallbackRestorePending
            && statusDiagnostics.state == llp::material::LifecycleState::Stopping
            && SpotlightHideSceneRaceProbeEnabled()
            && !g_spotlightFlowProbe.hideSceneRaceInjected)
        {
            g_spotlightFlowProbe.hideSceneRaceInjected = true;
            g_spotlightFallbackRestorePending = false;
            g_spotlightFallbackRestoreActivation = 0;
            RECT client = {};
            GetClientRect(hwnd, &client);
            auto scene = BuildMaterialSceneSnapshot(client);
            g_materialRenderer.Submit(scene);
            const auto request = CurrentMaterialShowRequest(scene->generation);
            g_spotlightFlowProbe.hideSceneRaceActivation = request.activation;
            g_spotlightFlowProbe.hideSceneRaceGeneration = scene->generation;
            g_materialRenderer.Show(request);
            g_materialRenderer.AcknowledgeStoppingStatusForDevelopment();
            WriteSpotlightFlowReadyState();
            return 0;
        }
        if (g_spotlightFallbackRestorePending
            && statusDiagnostics.state != llp::material::LifecycleState::Hidden
            && g_spotlightDirectTransitionFailureEvidence.injected)
        {
            ++g_spotlightDirectTransitionFailureEvidence.preHiddenStatusCallbacks;
            g_spotlightDirectTransitionFailureEvidence.stoppingStatusCallbackSynchronous =
                g_spotlightDirectTransitionFailureEvidence.stoppingStatusCallbackSynchronous
                || InSendMessageEx(nullptr) != ISMEX_NOSEND;
            g_spotlightDirectTransitionFailureEvidence.directTransparentAfterPreHiddenCallbacks =
                g_spotlightDirectTransitionFailureEvidence.directTransparentAfterPreHiddenCallbacks
                && g_spotlightLayerBuffer.directPixelsTransparent;
            const bool windowHidden = !IsWindowVisible(hwnd);
            g_spotlightDirectTransitionFailureEvidence.windowHiddenDuringPreHiddenCallbacks =
                g_spotlightDirectTransitionFailureEvidence.windowHiddenDuringPreHiddenCallbacks
                && windowHidden;
            if (!windowHidden && !g_spotlightLayerBuffer.directPixelsTransparent)
            {
                ++g_spotlightDirectTransitionFailureEvidence.preHiddenVisibleOpaqueOverlapCallbacks;
            }
            if (statusDiagnostics.state == llp::material::LifecycleState::Stopping)
            {
                g_materialRenderer.AcknowledgeStoppingStatusForDevelopment();
            }
        }
        if (g_spotlightFallbackRestorePending
            && statusDiagnostics.state != llp::material::LifecycleState::Hidden)
        {
            if (g_spotlightFlowProbe.active) WriteSpotlightFlowReadyState();
            return 0;
        }
        if (g_spotlightFallbackRestorePending
            && statusDiagnostics.state == llp::material::LifecycleState::Hidden)
        {
            const bool restoreCurrentSpotlight = IsSpotlightMode()
                && g_requestedMaterialActivation == g_spotlightFallbackRestoreActivation;
            if (restoreCurrentSpotlight)
            {
                g_spotlightLayerDirty = true;
                PaintSpotlightLayeredWindow(true);
                ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                SetForegroundWindow(hwnd);
                ActivateSearchInput();
                if (g_spotlightDirectTransitionFailureEvidence.injected)
                {
                    g_spotlightDirectTransitionFailureEvidence.fallbackRestoredAfterHidden =
                        !g_spotlightLayerBuffer.directPixelsTransparent;
                    g_spotlightDirectTransitionFailureEvidence.fallbackRestoreState = statusDiagnostics.state;
                    ++g_spotlightDirectTransitionFailureEvidence.hiddenFallbackRestorePaints;
                    g_spotlightDirectTransitionFailureEvidence.windowVisibleAfterHiddenRestore =
                        IsWindowVisible(hwnd) != FALSE;
                }
            }
            g_spotlightFallbackRestorePending = false;
            g_spotlightFallbackRestoreActivation = 0;
            if (g_spotlightFlowProbe.active) WriteSpotlightFlowReadyState();
            return 0;
        }
        if (IsSpotlightMode() && IsWindowVisible(hwnd))
        {
            const auto diagnostics = statusDiagnostics;
            if (diagnostics.path == llp::material::RenderPath::HighFidelity
                && (diagnostics.state == llp::material::LifecycleState::Live
                    || diagnostics.state == llp::material::LifecycleState::FrozenEvidence)
                && diagnostics.committedActivation == g_requestedMaterialActivation
                && diagnostics.presentedSceneGeneration >= g_requestedMaterialSceneGeneration)
            {
                if (PresentTransparentSpotlightDirectLayer())
                {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                else
                {
                    if (g_spotlightDirectTransitionFailureEvidence.injected)
                    {
                        g_spotlightDirectTransitionFailureEvidence.failureState = diagnostics.state;
                        g_spotlightDirectTransitionFailureEvidence.failurePath = diagnostics.path;
                    }
                    g_spotlightFallbackRestorePending = true;
                    g_spotlightFallbackRestoreActivation = g_requestedMaterialActivation;
                    ShowWindow(hwnd, SW_HIDE);
                    g_materialRenderer.Hide();
                    if (g_spotlightDirectTransitionFailureEvidence.injected)
                    {
                        g_spotlightDirectTransitionFailureEvidence.directTransparentAfterFailureHandler =
                            g_spotlightLayerBuffer.directPixelsTransparent;
                        g_spotlightDirectTransitionFailureEvidence.windowHiddenAfterFailureHandler =
                            !IsWindowVisible(hwnd);
                    }
                }
            }
            else
            {
                g_spotlightLayerDirty = true;
                PaintSpotlightLayeredWindow(true);
                if (g_spotlightFallbackRestorePending
                    && statusDiagnostics.state != llp::material::LifecycleState::Hidden
                    && g_spotlightDirectTransitionFailureEvidence.injected)
                {
                    g_spotlightDirectTransitionFailureEvidence.directTransparentAfterPreHiddenCallbacks =
                        g_spotlightDirectTransitionFailureEvidence.directTransparentAfterPreHiddenCallbacks
                        && g_spotlightLayerBuffer.directPixelsTransparent;
                    if (!g_spotlightLayerBuffer.directPixelsTransparent)
                    {
                        ++g_spotlightDirectTransitionFailureEvidence.preHiddenOpaqueFallbackPaints;
                    }
                }
            }
            if (g_spotlightFlowProbe.active) WriteSpotlightFlowReadyState();
        }
        return 0;
    }
    if (message == WmMaterialProbeControl)
    {
        auto* state = reinterpret_cast<MaterialProbeHostState*>(
            GetPropW(hwnd, MaterialProbeProperty));
        if (state && state->renderer && wParam == 1)
        {
            HideNativeUi();
            state->renderer->Hide();
        }
        else if (state && state->renderer && wParam == 2)
        {
            state->renderer->RequestStatusForDevelopment();
        }
        else if (state && state->renderer && wParam == 3)
        {
            state->renderer->SnapshotCommittedEvidenceForDevelopment();
        }
        else if (state && state->renderer && wParam == 4)
        {
            state->renderer->AcquireUnpresentedEvidenceCandidateForDevelopment();
        }
        return 0;
    }
    if (g_materialEvidenceActive && g_materialEvidenceFreezeMessage != 0
        && message == g_materialEvidenceFreezeMessage)
    {
        auto* state = reinterpret_cast<MaterialProbeHostState*>(
            GetPropW(hwnd, MaterialProbeProperty));
        if (state && state->renderer) state->renderer->FreezeEvidence();
        else g_materialRenderer.FreezeEvidence();
        return 0;
    }
    if (message == g_taskbarCreatedMessage && g_taskbarCreatedMessage != 0)
    {
        if (!g_diagnosticsUiMode)
        {
            ++g_taskbarRecoveryCount;
            g_trayRetryAttempts = 0;
            AppendStartupLog(L"taskbar-created", true, L"restoring tray icon");
            ReaddTrayIcon();
            if (!g_startupProbePath.empty())
            {
                WriteFileUtf8(g_startupProbePath, BuildStartupProbeJson());
            }
        }
        return 0;
    }

    switch (message)
    {
    case WM_GETOBJECT:
        return g_searchAccessibility.HandleGetObject(wParam, lParam);
    case WM_COPYDATA:
    {
        const auto* copyData = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        if (!copyData
            || copyData->dwData != ActivationCopyDataId
            || !copyData->lpData
            || copyData->cbData < sizeof(wchar_t)
            || copyData->cbData > 2048
            || copyData->cbData % sizeof(wchar_t) != 0)
        {
            return 0;
        }
        const auto* requestData = static_cast<const wchar_t*>(copyData->lpData);
        const size_t requestLength = copyData->cbData / sizeof(wchar_t);
        std::wstring requestBuildId(requestData, requestData + requestLength);
        while (!requestBuildId.empty() && requestBuildId.back() == L'\0') requestBuildId.pop_back();
        const bool mismatch = CompareStringOrdinal(requestBuildId.c_str(), -1, BuildId().c_str(), -1, FALSE) != CSTR_EQUAL;
        AppendStartupLog(
            L"activation-request",
            true,
            mismatch ? L"version or channel mismatch" : L"matching build");
        PostMessageW(hwnd, WmActivateInstance, mismatch ? 1 : 0, 0);
        return mismatch ? 2 : 1;
    }
    case WmActivateInstance:
    {
        if (g_diagnosticsUiMode)
        {
            ShowSettingsWindow();
        }
        else
        {
            ShowNativeUi();
        }
        if (wParam != 0 && g_trayIconAdded)
        {
            NOTIFYICONDATAW nid = {};
            PopulateTrayIconData(nid);
            nid.uFlags = NIF_INFO;
            CopyText(nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle), L"LightLaunchpad build mismatch");
            CopyText(nid.szInfo, ARRAYSIZE(nid.szInfo), L"Activated the running instance, but the new executable has a different version or channel.");
            nid.dwInfoFlags = NIIF_WARNING;
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        }
        return 0;
    }
    case WM_NCHITTEST:
    {
        if (IsSpotlightMode())
        {
            POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ScreenToClient(hwnd, &point);
            if (!IsPointInsideSpotlightGlass(point))
            {
                return HTTRANSPARENT;
            }
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    case WM_CLIPBOARDUPDATE:
        if (g_clipboardStore.CaptureFromSystemClipboard(hwnd))
        {
            g_clipboardStore.SaveToFile(GetClipboardHistoryPath());
        }
        return 0;
    case WM_HOTKEY:
        if (wParam == static_cast<WPARAM>(ClipboardHotkeyId))
        {
            llp::clipboard_ui::ToggleClipboardOverlay(hwnd, BuildClipboardOverlayCallbacks());
            return 0;
        }
        if (wParam == static_cast<WPARAM>(AutoClickerHotkeyId))
        {
            llp::quicktools::ToggleAutoClicker();
            return 0;
        }
        if (wParam == static_cast<WPARAM>(g_activeHotkeyId))
        {
            const ULONGLONG started = GetTickCount64();
            ToggleNativeUi();
            if (g_launchpadFlowProbe.active && IsWindowVisible(hwnd))
            {
                g_launchpadFlowProbe.hotkeyMessages++;
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
                WriteLaunchpadFlowReadyState();
            }
            if (g_spotlightFlowProbe.active && IsWindowVisible(hwnd))
            {
                g_spotlightFlowProbe.hotkeyMessages++;
                g_spotlightFlowProbe.inputReadyMilliseconds.push_back(GetTickCount64() - started);
                g_spotlightFlowProbe.selectedIndexOnOpen.push_back(g_selectedFilteredIndex);
                if (g_spotlightState.Focus() == llp::interaction::FocusArea::Search) g_spotlightFlowProbe.searchFocusedOnOpen++;
            }
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == TrayOpenCommand) ShowNativeUi();
        if (LOWORD(wParam) == TrayOpenFolderCommand) OpenLaunchpadFolder();
        if (LOWORD(wParam) == TrayRefreshCommand)
        {
            ReloadData();
            RebuildFiltered();
            RequestSearchRepaint(hwnd, true);
        }
        if (LOWORD(wParam) == TrayClipboardCommand) { llp::clipboard_ui::ToggleClipboardOverlay(hwnd, BuildClipboardOverlayCallbacks()); }
        if (LOWORD(wParam) == TrayKeepAwakeCommand) { llp::quicktools::ToggleKeepAwake(); }
        if (LOWORD(wParam) == TrayAutoClickerCommand) { llp::quicktools::ToggleAutoClicker(); }
        if (LOWORD(wParam) == TrayColorPickerCommand) { llp::quicktools::StartScreenColorPicker(hwnd); }
        if (LOWORD(wParam) == TrayClosePinsCommand) { llp::quicktools::CloseAllPinnedImages(); }
        if (LOWORD(wParam) == TrayInputStatsCommand) { g_settings.lastSettingsPage = 5; ShowSettingsWindow(); }
        if (LOWORD(wParam) == TraySettingsCommand) ShowSettingsWindow();
        if (LOWORD(wParam) == TrayExitCommand) DestroyWindow(hwnd);
        if (LOWORD(wParam) == ItemLaunchCommand && !g_contextItemPaths.empty()) LaunchItemBySourcePath(g_contextItemPaths.front());
        if (LOWORD(wParam) == WorkspaceToggleEditCommand && !IsSpotlightMode()) SetLaunchpadEditing(!g_launchpadState.IsEditing());
        if (LOWORD(wParam) == ItemRenameCommand && g_launchpadState.IsEditing() && g_contextItemPaths.size() == 1) RenameItem(g_contextItemPaths.front());
        if (LOWORD(wParam) == ItemOpenLocationCommand && !g_contextItemPaths.empty()) OpenItemLocation(g_contextItemPaths.front());
        if (LOWORD(wParam) == ItemFavoriteCommand && !g_contextItemPaths.empty()) SetFavoriteForPaths(g_contextItemPaths, true);
        if (LOWORD(wParam) == ItemUnfavoriteCommand && !g_contextItemPaths.empty()) SetFavoriteForPaths(g_contextItemPaths, false);
        if (LOWORD(wParam) == ItemRemoveCommand && g_launchpadState.IsEditing() && !g_contextItemPaths.empty())
        {
            RequestRecycleForPaths(g_contextItemPaths);
        }
        if (LOWORD(wParam) == RegionRenameCommand && g_launchpadState.IsEditing() && !g_contextRegionId.empty())
        {
            RenameRegion(g_contextRegionId);
        }
        if (LOWORD(wParam) == RegionDeleteCommand && g_launchpadState.IsEditing() && !g_contextRegionId.empty())
        {
            DeleteSelectedRegions({ g_contextRegionId });
        }
        if (LOWORD(wParam) == RegionRenameSelectedCommand && g_launchpadState.IsEditing() && !g_contextRegionIds.empty())
        {
            RenameSelectedRegions(g_contextRegionIds);
        }
        if (LOWORD(wParam) == RegionDeleteSelectedCommand && g_launchpadState.IsEditing() && !g_contextRegionIds.empty())
        {
            DeleteSelectedRegions(g_contextRegionIds);
        }
        if (LOWORD(wParam) == WorkspaceCreateRegionCommand && g_launchpadState.IsEditing()) CreateRegion();
        if (LOWORD(wParam) == WorkspaceImportFilesCommand && g_launchpadState.IsEditing()) ImportLaunchableFiles();
        if (LOWORD(wParam) == WorkspaceImportStartMenuCommand && g_launchpadState.IsEditing()) ImportStartMenuApps();
        if (LOWORD(wParam) == WorkspaceSelectAllCommand && g_launchpadState.IsEditing()) SelectAllItems();
        if (LOWORD(wParam) == WorkspaceClearSelectionCommand && g_launchpadState.IsEditing()) ClearAllSelection();
        return 0;
    case WmTray:
        HandleTrayNotification(lParam);
        return 0;
    case WmShellBrokerResult:
        HandleShellBrokerResult(lParam);
        return 0;
    case WmEverythingResults:
        HandleEverythingResults();
        return 0;
    case WM_INPUT:
        g_inputStats.ProcessRawInput(reinterpret_cast<HRAWINPUT>(lParam));
        return 0;
    case WmAdaptiveSnapshot:
        if (wParam == 7)
        {
            return SpotlightDevelopmentFlowProbeEnabled()
                && WriteSpotlightFlowReadyState(true) ? 1 : 0;
        }
        if (g_spotlightFlowProbe.active)
        {
            if (wParam == 6 && SpotlightDevelopmentFlowProbeEnabled() && IsWindowVisible(hwnd))
            {
                // Reuse the broker's existing test delay to keep real Shell icon
                // requests pending across hide; no synthetic result or UI sleep.
                ReleaseAllResidentIcons();
                RequestCatalogRefresh(1000);
                for (const int index : g_filtered) QueueItemIcon(g_items[index]);
            }
            if (SpotlightOwnershipProbeEnabled() && IsSpotlightMode() && IsWindowVisible(hwnd))
            {
                if (wParam == 2)
                {
                    g_materialRenderer.FreezeEvidence();
                    return 0;
                }
                if (wParam == 3)
                {
                    RebuildVisibleMaterialRenderer();
                    return 0;
                }
                if (wParam == 4)
                {
                    g_materialRenderer.SnapshotCommittedEvidenceForDevelopment();
                    return 0;
                }
                if (wParam == 5)
                {
                    g_materialRenderer.AcquireUnpresentedEvidenceCandidateForDevelopment();
                    return 0;
                }
            }
            if (wParam == 1)
            {
                SetOrganizationFeedback(L"Adaptive status announced", false, true, 8000);
            }
            if (IsSpotlightMode()) RequestSearchRepaint(hwnd, false);
            else RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
            WriteSpotlightFlowReadyState();
        }
        return 0;
    case WM_PAINT:
        PaintWindow(hwnd);
        return 0;
    case WM_DPICHANGED:
    {
        const UINT nextDpi = LOWORD(wParam);
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        if (g_testDpiOverride == 0 && nextDpi > 0 && nextDpi != g_windowDpi)
        {
            g_windowDpi = nextDpi;
            ResetScaleSensitiveResources();
        }
        if (suggested)
        {
            SetWindowPos(
                hwnd,
                nullptr,
                suggested->left,
                suggested->top,
                suggested->right - suggested->left,
                suggested->bottom - suggested->top,
                SWP_NOACTIVATE | SWP_NOZORDER);
        }
        ApplySpotlightWindowRegion(
            suggested ? suggested->right - suggested->left : 1,
            suggested ? suggested->bottom - suggested->top : 1);
        ApplyGlassBackdrop();
        ClampScroll();
        if (IsSpotlightMode() && IsWindowVisible(hwnd)) RebuildVisibleMaterialRenderer();
        RequestSearchRepaint(hwnd, true);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        RebuildMaterialAfterDesktopEnvironmentChange(hwnd, true);
        return 0;
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
        RefreshAdaptiveEnvironment();
        ApplyGlassBackdrop();
        if (IsWindowVisible(hwnd)) PositionWindow();
        if (IsSpotlightMode() && IsWindowVisible(hwnd)) RebuildVisibleMaterialRenderer();
        RequestSearchRepaint(hwnd, true);
        return 0;
    case WM_TIMER:
        if (wParam == MotionTimerId)
        {
            ApplyMotionFrame();
            return 0;
        }
        if (wParam == InputStatsSaveTimerId)
        {
            g_inputStats.SaveToFile(GetInputStatsPath());
            if (g_trayIconAdded && g_hwnd)
            {
                const auto snap = g_inputStats.GetSnapshot();
                NOTIFYICONDATAW tipData = {};
                tipData.cbSize = sizeof(tipData);
                tipData.hWnd = g_hwnd;
                tipData.uID = 1;
                tipData.uFlags = NIF_TIP;
                const std::wstring tip = IsChineseLanguage(g_settings.language)
                    ? (L"LightLaunchpad · 今日 " + std::to_wstring(snap.today.keystrokes) + L" 键 · " + std::to_wstring(snap.today.TotalClicks()) + L" 点击")
                    : (L"LightLaunchpad · " + std::to_wstring(snap.today.keystrokes) + L" keys · " + std::to_wstring(snap.today.TotalClicks()) + L" clicks");
                wcsncpy_s(tipData.szTip, tip.c_str(), _TRUNCATE);
                Shell_NotifyIconW(NIM_MODIFY, &tipData);
            }
            return 0;
        }
        if (wParam == OrganizationFeedbackTimerId)
        {
            const auto now = GetTickCount64();
            g_organizationState.Expire(now);
            if (g_organizationFeedback.expiresAt != 0 && now >= g_organizationFeedback.expiresAt)
            {
                ClearOrganizationFeedback();
            }
            return 0;
        }
        if (wParam == TrayIconRetryTimerId)
        {
            AddTrayIcon();
            return 0;
        }
        if (wParam == DragAnimationTimerId && g_dragActive)
        {
            if (g_dragMode == DragMode::Items)
            {
                UpdateStableDropTarget(g_dragCurrent);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    case WM_MOUSEWHEEL:
        g_scrollOffset -= static_cast<int>(std::round((GET_WHEEL_DELTA_WPARAM(wParam) / static_cast<double>(WHEEL_DELTA)) * WheelScrollStep()));
        ClampScroll();
        if (g_selectionBoxActive)
        {
            POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ScreenToClient(hwnd, &point);
            UpdateSelectionBox(point);
            return 0;
        }
        RequestSearchRepaint(hwnd, false);
        return 0;
    case WM_LBUTTONDOWN:
    {
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        UpdateSpotlightLighting(hwnd, point, true, true);
        if (g_launchpadFlowProbe.active)
        {
            g_launchpadFlowProbe.lastPointerX = point.x;
            g_launchpadFlowProbe.lastPointerY = point.y;
            g_launchpadFlowProbe.lastHitCount = static_cast<int>(g_hits.size());
            g_launchpadFlowProbe.lastMatchedIndex = -1;
        }
        if (IsSpotlightMode() && !IsPointInsideSpotlightGlass(point))
        {
            HideNativeUi();
            return 0;
        }
        RECT client = {};
        GetClientRect(hwnd, &client);
        if (!IsSpotlightMode() && g_organizationFeedback.hasUndo)
        {
            const RECT undoRect = OrganizationUndoRect(client);
            if (PtInRect(&undoRect, point))
            {
                RequestOrganizationUndo();
                return 0;
            }
        }
        if (IsSpotlightMode())
        {
            const RECT auxiliaryRect = SpotlightAuxiliaryRect(client);
            if (PtInRect(&auxiliaryRect, point))
            {
                g_spotlightState.FocusAuxiliary();
                ApplySpotlightInteractionState(false);
                HideNativeUi();
                ShowSettingsWindow();
                return 0;
            }
        }
        RECT searchRect = SearchRect(client);
        if (PtInRect(&searchRect, point))
        {
            ActivateSearchInput();
            if (g_searchInput.IsComposing())
            {
                HIMC context = ImmGetContext(hwnd);
                if (context)
                {
                    ImmNotifyIME(context, NI_COMPOSITIONSTR, CPS_CANCEL, 0);
                    ImmReleaseContext(hwnd, context);
                }
                g_searchInput.CancelComposition();
                RebuildFiltered();
            }
            g_searchInput.SetCaret(SearchTextPositionFromClientX(hwnd, point.x), (wParam & MK_SHIFT) != 0);
            g_searchPointerSelecting = true;
            SetCapture(hwnd);
            SearchCaretChanged(hwnd);
            return 0;
        }
        if (!IsSpotlightMode())
        {
            const RECT editRect = LaunchpadEditRect(client);
            if (PtInRect(&editRect, point))
            {
                SetLaunchpadEditing(!g_launchpadState.IsEditing());
                return 0;
            }
        }
        ResetDragState();
        for (const auto& hit : g_hits)
        {
            if (PtInRect(&hit.bounds, point))
            {
                if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.lastMatchedIndex = hit.itemIndex;
                if (IsSpotlightMode())
                {
                    LaunchItemAtFilteredIndex(hit.itemIndex);
                    return 0;
                }
                g_selectedFilteredIndex = hit.itemIndex;
                g_searchInputActive = false;
                g_searchAccessibility.NotifyFocusChanged();
                const auto action = g_launchpadState.ClickItem((wParam & MK_CONTROL) != 0);
                if (action == llp::interaction::LaunchpadClickAction::LaunchItem)
                {
                    if (g_launchpadFlowProbe.active)
                    {
                        g_launchpadFlowProbe.browsePresses++;
                        g_launchpadFlowProbe.blockedBrowseDragRecorded = false;
                        WriteLaunchpadFlowReadyState();
                    }
                    ClearAllSelection();
                    g_pressedFilteredIndex = hit.itemIndex;
                    g_mouseDown = true;
                    g_motionTimeline.Press(MotionNowMs());
                    SetCapture(hwnd);
                    ApplyMotionFrame();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.itemIndex >= 0 && hit.itemIndex < static_cast<int>(g_filtered.size()))
                {
                    const auto& item = g_items[g_filtered[hit.itemIndex]];
                    if (action == llp::interaction::LaunchpadClickAction::ToggleItemSelection)
                    {
                        ToggleSelection(item.sourcePath);
                    }
                    else if (!IsSelected(item.sourcePath))
                    {
                        SetSingleSelection(item.sourcePath);
                    }
                    if (g_launchpadFlowProbe.active)
                    {
                        g_launchpadFlowProbe.editSelectionClicks++;
                        g_launchpadFlowProbe.maxSelectedItems = std::max(g_launchpadFlowProbe.maxSelectedItems, static_cast<int>(g_selectedSourcePaths.size()));
                    }
                }
                g_mouseDown = SearchDisplayText().empty();
                g_dragFilteredIndex = hit.itemIndex;
                g_dragStart = point;
                g_dragCurrent = point;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        if (g_launchpadFlowProbe.active) WriteLaunchpadFlowReadyState();
        if (IsSpotlightMode()) return 0;
        if (g_launchpadState.AllowsSelection()) for (const auto& regionHit : g_regionHits)
        {
            if (PtInRect(&regionHit.headerBounds, point))
            {
                g_searchInputActive = false;
                g_searchAccessibility.NotifyFocusChanged();
                if (wParam & MK_CONTROL)
                {
                    ToggleRegionSelection(regionHit.regionId);
                }
                else if (!IsRegionSelected(regionHit.regionId))
                {
                    SetSingleRegionSelection(regionHit.regionId);
                }
                g_mouseDown = SearchDisplayText().empty();
                g_pendingRegionDragId = regionHit.regionId;
                g_dragStart = point;
                g_dragCurrent = point;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        if (g_launchpadState.AllowsMarquee() && point.y >= ContentClipTop())
        {
            g_selectionBoxAdditive = (wParam & MK_CONTROL) != 0;
            BeginSelectionBox(hwnd, point, g_selectionBoxAdditive);
            return 0;
        }
        ClearAllSelection();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        UpdateSpotlightLighting(hwnd, point, true, (wParam & MK_LBUTTON) != 0);
        int hovered = -1;
        for (const auto& hit : g_hits)
        {
            if (PtInRect(&hit.bounds, point))
            {
                hovered = hit.itemIndex;
                break;
            }
        }
        if (hovered != g_hoveredFilteredIndex)
        {
            g_hoveredFilteredIndex = hovered;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tracking = { sizeof(tracking), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tracking);
        if (g_searchPointerSelecting)
        {
            if ((wParam & MK_LBUTTON) == 0)
            {
                g_searchPointerSelecting = false;
                if (GetCapture() == hwnd) ReleaseCapture();
                return 0;
            }
            g_searchInput.SetCaret(SearchTextPositionFromClientX(hwnd, point.x), true);
            SearchCaretChanged(hwnd);
            return 0;
        }
        if (g_selectionBoxActive)
        {
            UpdateSelectionBox(point);
            return 0;
        }
        if (g_launchpadState.IsEditing() && g_mouseDown && !g_dragActive && HasExceededDragThreshold(point))
        {
            if (g_dragFilteredIndex >= 0)
            {
                BeginDrag(hwnd, point);
            }
            else if (!g_pendingRegionDragId.empty())
            {
                BeginRegionDrag(hwnd, point);
            }
        }
        else if (!IsSpotlightMode() && !g_launchpadState.IsEditing() && g_mouseDown && HasExceededDragThreshold(point)
            && g_launchpadFlowProbe.active && !g_launchpadFlowProbe.blockedBrowseDragRecorded)
        {
            g_launchpadFlowProbe.blockedBrowseDragRecorded = true;
            g_launchpadFlowProbe.blockedBrowseDrags++;
        }
        if (g_dragActive)
        {
            UpdateDrag(point);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        UpdateSpotlightLighting(hwnd, {}, false, false);
        if (g_hoveredFilteredIndex != -1)
        {
            g_hoveredFilteredIndex = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        UpdateSpotlightLighting(hwnd,
            { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) }, true, false);
        if (g_searchPointerSelecting)
        {
            g_searchPointerSelecting = false;
            if (GetCapture() == hwnd) ReleaseCapture();
            SearchCaretChanged(hwnd);
            return 0;
        }
        if (g_selectionBoxActive)
        {
            CompleteSelectionBox(hwnd);
            return 0;
        }
        if (g_dragActive)
        {
            if (g_dragMode == DragMode::Region)
            {
                CompleteRegionDrag(hwnd);
            }
            else
            {
                CompleteDrag(hwnd);
            }
            return 0;
        }
        if (!IsSpotlightMode() && !g_launchpadState.IsEditing() && g_pressedFilteredIndex >= 0)
        {
            POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            const int pressed = g_pressedFilteredIndex;
            bool activate = false;
            for (const auto& hit : g_hits)
            {
                if (hit.itemIndex == pressed && PtInRect(&hit.bounds, point))
                {
                    activate = true;
                    break;
                }
            }
            ResetDragState();
            if (GetCapture() == hwnd) ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            if (activate)
            {
                if (g_launchpadFlowProbe.active) g_launchpadFlowProbe.browseClickLaunches++;
                LaunchItemAtFilteredIndex(pressed);
            }
            return 0;
        }
        ResetDragState();
        return 0;
    case WM_RBUTTONUP:
    {
        if (IsSpotlightMode()) return 0;
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        for (const auto& hit : g_hits)
        {
            if (PtInRect(&hit.bounds, point))
            {
                ShowItemContextMenu(point, hit.itemIndex);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        for (const auto& regionHit : g_regionHits)
        {
            if (PtInRect(&regionHit.headerBounds, point))
            {
                ShowRegionContextMenu(point, regionHit.regionId);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        ShowWorkspaceContextMenu(point);
        return 0;
    }
    case WM_CONTEXTMENU:
        if (!IsSpotlightMode() && GET_X_LPARAM(lParam) == -1 && GET_Y_LPARAM(lParam) == -1)
        {
            POINT point = { llp::geometry::ScaleDip(32, static_cast<int>(g_windowDpi)), ContentClipTop() };
            ShowWorkspaceContextMenu(point);
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    case WM_LBUTTONDBLCLK:
    {
        if (!IsSpotlightMode() && g_launchpadState.IsEditing()) return 0;
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        for (const auto& hit : g_hits)
        {
            if (PtInRect(&hit.bounds, point))
            {
                LaunchItemAtFilteredIndex(hit.itemIndex);
                return 0;
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
    {
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (control && wParam == VK_OEM_COMMA)
        {
            ShowSettingsWindow();
            return 0;
        }
        if (g_searchInput.IsComposing())
        {
            if (wParam == VK_ESCAPE)
            {
                HIMC context = ImmGetContext(hwnd);
                if (context)
                {
                    ImmNotifyIME(context, NI_COMPOSITIONSTR, CPS_CANCEL, 0);
                    ImmReleaseContext(hwnd, context);
                }
                g_searchInput.CancelComposition();
                SearchTextChanged(hwnd, false);
                return 0;
            }
            if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN
                || wParam == VK_HOME || wParam == VK_END || wParam == VK_DELETE || wParam == VK_BACK
                || wParam == VK_RETURN || wParam == VK_TAB)
            {
                return DefWindowProcW(hwnd, message, wParam, lParam);
            }
        }
        if (wParam == VK_ESCAPE)
        {
            if (g_selectionBoxActive) CancelSelectionBox(hwnd);
            else if (g_dragActive) CancelDrag(hwnd);
            else if (IsSpotlightMode())
            {
                const auto action = g_spotlightState.Escape(SearchCommittedText().empty());
                if (action == llp::interaction::EscapeAction::FocusSearch)
                {
                    ApplySpotlightInteractionState(false);
                }
                else if (action == llp::interaction::EscapeAction::ClearQuery)
                {
                    g_searchInput.Reset(L"");
                    SearchTextChanged(hwnd, true);
                }
                else
                {
                    HideNativeUi();
                }
            }
            else if (g_launchpadState.IsEditing()) SetLaunchpadEditing(false);
            else HideNativeUi();
            return 0;
        }
        if (!IsSpotlightMode() && control && wParam == L'E')
        {
            SetLaunchpadEditing(!g_launchpadState.IsEditing());
            return 0;
        }
        if (!IsSpotlightMode() && !g_searchInputActive && control && wParam == L'Z'
            && g_organizationState.CanUndo(GetTickCount64()))
        {
            RequestOrganizationUndo();
            return 0;
        }
        if (IsSpotlightMode() && wParam == VK_TAB)
        {
            g_spotlightState.Tab(shift, true);
            ApplySpotlightInteractionState(true);
            return 0;
        }
        const bool searchFocused = IsSpotlightMode()
            ? g_spotlightState.Focus() == llp::interaction::FocusArea::Search
            : g_searchInputActive;
        if (searchFocused && control && wParam == L'A')
        {
            g_searchInput.SelectAll();
            SearchCaretChanged(hwnd);
            return 0;
        }
        if (searchFocused && control && wParam == L'C')
        {
            WriteClipboardText(hwnd, g_searchInput.SelectedText());
            return 0;
        }
        if (searchFocused && control && wParam == L'X')
        {
            const std::wstring selected = g_searchInput.SelectedText();
            if (WriteClipboardText(hwnd, selected) && g_searchInput.CutSelection()) SearchTextChanged(hwnd, true);
            return 0;
        }
        if (searchFocused && control && wParam == L'V')
        {
            const std::wstring pasted = ReadClipboardText(hwnd);
            if (!pasted.empty() && g_searchInput.InsertText(pasted)) SearchTextChanged(hwnd, true);
            return 0;
        }
        if (searchFocused && control && wParam == L'Z')
        {
            if ((shift ? g_searchInput.Redo() : g_searchInput.Undo())) SearchTextChanged(hwnd, true);
            return 0;
        }
        if (searchFocused && control && wParam == L'Y')
        {
            if (g_searchInput.Redo()) SearchTextChanged(hwnd, true);
            return 0;
        }
        if (wParam == VK_TAB)
        {
            return 0;
        }
        if (wParam == VK_RETURN)
        {
            if (IsSpotlightMode())
            {
                const auto action = g_spotlightState.Enter();
                if (action == llp::interaction::EnterAction::LaunchFirstResult)
                {
                    if (g_spotlightFlowProbe.active) g_spotlightFlowProbe.searchEnterLaunches++;
                    LaunchItemAtFilteredIndex(0);
                }
                else if (action == llp::interaction::EnterAction::LaunchFocusedResult)
                {
                    if (g_spotlightFlowProbe.active) g_spotlightFlowProbe.resultEnterLaunches++;
                    LaunchItemAtFilteredIndex(g_spotlightState.FocusedResultIndex());
                }
                else if (action == llp::interaction::EnterAction::OpenAuxiliary)
                {
                    HideNativeUi();
                    ShowSettingsWindow();
                }
            }
            else if (g_launchpadState.EnterOnFocusedItem() == llp::interaction::LaunchpadEnterAction::LaunchFocusedItem)
            {
                LaunchItemAtFilteredIndex(g_searchInputActive ? 0 : g_selectedFilteredIndex);
            }
            return 0;
        }
        if (wParam == VK_RIGHT)
        {
            if (IsSpotlightMode() && !searchFocused) MoveSpotlightResult(llp::interaction::Direction::Right);
            else if (!IsSpotlightMode() && !searchFocused) MoveSelectionHorizontal(1);
            else
            {
                g_searchInput.MoveCaret(control ? llp::input::Move::WordRight : llp::input::Move::Right, shift);
                SearchCaretChanged(hwnd);
            }
            return 0;
        }
        if (wParam == VK_LEFT)
        {
            if (IsSpotlightMode() && !searchFocused) MoveSpotlightResult(llp::interaction::Direction::Left);
            else if (!IsSpotlightMode() && !searchFocused) MoveSelectionHorizontal(-1);
            else
            {
                g_searchInput.MoveCaret(control ? llp::input::Move::WordLeft : llp::input::Move::Left, shift);
                SearchCaretChanged(hwnd);
            }
            return 0;
        }
        if (wParam == VK_HOME)
        {
            if (IsSpotlightMode() && !searchFocused && !g_filtered.empty())
            {
                g_spotlightState.FocusResult(0);
                ApplySpotlightInteractionState(true);
            }
            else if (!IsSpotlightMode() && !searchFocused && !g_filtered.empty()) SelectFilteredIndex(0);
            else
            {
                g_searchInput.MoveCaret(llp::input::Move::Home, shift);
                SearchCaretChanged(hwnd);
            }
            return 0;
        }
        if (wParam == VK_END)
        {
            if (IsSpotlightMode() && !searchFocused && !g_filtered.empty())
            {
                g_spotlightState.FocusResult(static_cast<int>(g_filtered.size()) - 1);
                ApplySpotlightInteractionState(true);
            }
            else if (!IsSpotlightMode() && !searchFocused && !g_filtered.empty()) SelectFilteredIndex(static_cast<int>(g_filtered.size()) - 1);
            else
            {
                g_searchInput.MoveCaret(llp::input::Move::End, shift);
                SearchCaretChanged(hwnd);
            }
            return 0;
        }
        if (wParam == VK_DELETE)
        {
            if (searchFocused && g_searchInput.DeleteForward(control)) SearchTextChanged(hwnd, true);
            return 0;
        }
        if (wParam == VK_DOWN)
        {
            if (IsSpotlightMode())
            {
                if (searchFocused || g_spotlightState.FocusedResultIndex() < 0) EnterSpotlightResults();
                else MoveSpotlightResult(llp::interaction::Direction::Down);
            }
            else if (searchFocused) SelectFilteredIndex(0);
            else MoveSelectionVertical(1);
            return 0;
        }
        if (wParam == VK_UP)
        {
            if (IsSpotlightMode()) MoveSpotlightResult(llp::interaction::Direction::Up);
            else MoveSelectionVertical(-1);
            return 0;
        }
        return 0;
    }
    case WM_IME_STARTCOMPOSITION:
        ActivateSearchInput();
        g_searchInput.BeginComposition();
        UpdateImeWindowPosition(hwnd);
        RequestSearchRepaint(hwnd, false);
        return 0;
    case WM_IME_COMPOSITION:
        UpdateSearchComposition(hwnd, lParam);
        UpdateImeWindowPosition(hwnd);
        return 0;
    case WM_IME_ENDCOMPOSITION:
        if (g_searchInput.IsComposing())
        {
            g_searchInput.CancelComposition();
            SearchTextChanged(hwnd, false);
        }
        return 0;
    case WM_IME_CHAR:
        ActivateSearchInput();
        if (wParam >= 32 && g_searchInput.HandleLegacyImeCharacter(static_cast<wchar_t>(wParam)))
        {
            SearchTextChanged(hwnd, true);
        }
        return 0;
    case WM_CHAR:
    {
        if (wParam == VK_TAB || wParam == VK_RETURN)
        {
            return 0;
        }
        ActivateSearchInput();
        if (g_searchInput.IsComposing()) return 0;
        bool changed = false;
        if (wParam == VK_BACK)
        {
            changed = g_searchInput.Backspace((GetKeyState(VK_CONTROL) & 0x8000) != 0);
        }
        else if (wParam >= 32)
        {
            changed = g_searchInput.InsertText(std::wstring(1, static_cast<wchar_t>(wParam)));
        }
        if (g_catalogBrokerProbe.active
            && g_catalogBrokerProbe.stage == 1
            && g_catalogBrokerProbe.inputResponseMilliseconds == 0)
        {
            g_catalogBrokerProbe.inputResponseMilliseconds = GetTickCount64() - g_catalogBrokerProbe.inputPostedTick;
            g_catalogBrokerProbe.cachedItemCountDuringRefresh = g_items.size();
        }
        if (changed) SearchTextChanged(hwnd, true);
        return 0;
    }
    case WM_SIZE:
        ClampScroll();
        g_spotlightLayerDirty = true;
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE && IsSpotlightMode() && IsWindowVisible(hwnd) && !g_settingsHwnd && g_modalDialogDepth == 0)
        {
            HideNativeUi();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (reinterpret_cast<HWND>(lParam) != hwnd)
            UpdateSpotlightLighting(hwnd, {}, false, false);
        if (reinterpret_cast<HWND>(lParam) != hwnd) g_searchPointerSelecting = false;
        if (reinterpret_cast<HWND>(lParam) != hwnd && g_selectionBoxActive)
        {
            CancelSelectionBox(hwnd);
        }
        if (reinterpret_cast<HWND>(lParam) != hwnd && g_dragActive)
        {
            KillTimer(hwnd, DragAnimationTimerId);
            ResetDragState();
        }
        return 0;
    case WM_DESTROY:
    {
        if (g_desktopSwitchHook)
        {
            UnhookWinEvent(g_desktopSwitchHook);
            g_desktopSwitchHook = nullptr;
        }
        KillTimer(hwnd, DragAnimationTimerId);
        KillTimer(hwnd, OrganizationFeedbackTimerId);
        if (!g_textInputProbePath.empty()) WriteFileUtf8(g_textInputProbePath, BuildTextInputProbeJson());
        if (g_spotlightFlowProbe.active) WriteFileUtf8(g_spotlightFlowProbe.outputPath, BuildSpotlightFlowProbeJson());
        if (g_launchpadFlowProbe.active) WriteFileUtf8(g_launchpadFlowProbe.outputPath, BuildLaunchpadFlowProbeJson());
        g_materialRenderer.Hide();
        g_materialRenderer.Shutdown();
        llp::quicktools::ShutdownQuickTools();
        KillTimer(hwnd, InputStatsSaveTimerId);
        if (g_foregroundFocusHook) { UnhookWinEvent(g_foregroundFocusHook); g_foregroundFocusHook = nullptr; }
        RemoveClipboardFormatListener(hwnd);
        UnregisterHotKey(hwnd, ClipboardHotkeyId);
        UnregisterHotKey(hwnd, AutoClickerHotkeyId);
        g_clipboardStore.SaveToFile(GetClipboardHistoryPath());
        g_inputStats.UnregisterRawInput();
        g_inputStats.SaveToFile(GetInputStatsPath(), true);
        g_everythingBridge.Shutdown();
        g_searchAccessibility.Shutdown();
        g_shellBroker.Stop();
        MSG pendingBrokerResult = {};
        while (PeekMessageW(&pendingBrokerResult, hwnd, WmShellBrokerResult, WmShellBrokerResult, PM_REMOVE))
        {
            auto* pending = reinterpret_cast<llp::shell::Result*>(pendingBrokerResult.lParam);
            if (pending)
            {
                if (pending->kind == llp::shell::ResultKind::Persistence && pending->requestId == g_historyPersistence.PendingClearRequestId())
                    CompleteHistoryClear(*pending);
                if (pending->icon) DestroyIcon(pending->icon);
                delete pending;
            }
        }
        RemoveTrayIcon();
        UnregisterHotKey(hwnd, g_activeHotkeyId);
        ReleaseSpotlightLayerBuffer();
        ReleaseSpotlightBackdrop();
        DestroyDirectRenderer();
        if (g_uiFont)
        {
            DeleteObject(g_uiFont);
            g_uiFont = nullptr;
        }
        ReleaseAllResidentIcons();
        PostQuitMessage(0);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}
}

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int)
{
    using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(HANDLE);
    const auto setProcessDpiAwarenessContext = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"));
    if (setProcessDpiAwarenessContext)
    {
        setProcessDpiAwarenessContext(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)));
    }
    g_processStartTick = GetTickCount64();
    g_instance = instance;
    const bool materialProbeArgument = CommandLineHasArgument(L"--material-probe-file");
    const bool materialReadyArgument = CommandLineHasArgument(L"--material-probe-ready-file");
    const bool materialEvidenceArgument = CommandLineHasArgument(L"--material-evidence");
    const bool materialFailureArgument = CommandLineHasArgument(L"--material-force-failure");
    const bool spotlightFlowArgument = CommandLineHasArgument(L"--spotlight-flow-probe-file");
    const bool testMonitorArgument = CommandLineHasArgument(L"--test-monitor-device");
    const bool anyMaterialTestArgument = materialProbeArgument || materialReadyArgument
        || materialEvidenceArgument || materialFailureArgument;
    const bool developmentBuild = CompareStringOrdinal(
        LLP_BUILD_CHANNEL_WIDE, -1, L"development", -1, TRUE) == CSTR_EQUAL;
    if (!developmentBuild && HasDevelopmentOnlyCommandLineArgument()) return 2;
    const std::wstring requestedTestMonitorDevice = CommandLineValue(L"--test-monitor-device");
    if (testMonitorArgument && (!developmentBuild || requestedTestMonitorDevice.empty())) return 2;
    const std::wstring materialProbePath = CommandLineValue(L"--material-probe-file");
    const std::wstring materialReadyPath = CommandLineValue(L"--material-probe-ready-file");
    const std::wstring materialFailureText = CommandLineValue(L"--material-force-failure");
    if (anyMaterialTestArgument && materialProbePath.empty() && !spotlightFlowArgument) return 2;
    if (materialReadyArgument && (materialReadyPath.empty() || !materialProbeArgument)) return 2;
    if (materialEvidenceArgument && !materialProbeArgument) return 2;
    llp::material::FailureReason materialForcedFailure = llp::material::FailureReason::None;
    bool materialRecoverAfterAccessLoss = false;
    bool materialFailAccessLossRebuild = false;
    if (materialFailureArgument)
    {
        if (CompareStringOrdinal(materialFailureText.c_str(), -1, L"initialization", -1, TRUE) == CSTR_EQUAL)
        {
            materialForcedFailure = llp::material::FailureReason::CompositionUnavailable;
        }
        else if (CompareStringOrdinal(materialFailureText.c_str(), -1, L"duplication", -1, TRUE) == CSTR_EQUAL)
        {
            materialForcedFailure = llp::material::FailureReason::DuplicationUnavailable;
        }
        else if (CompareStringOrdinal(materialFailureText.c_str(), -1, L"access-lost", -1, TRUE) == CSTR_EQUAL)
        {
            materialForcedFailure = llp::material::FailureReason::AccessLost;
        }
        else if (CompareStringOrdinal(materialFailureText.c_str(), -1, L"access-lost-once", -1, TRUE) == CSTR_EQUAL)
        {
            materialForcedFailure = llp::material::FailureReason::AccessLost;
            materialRecoverAfterAccessLoss = true;
        }
        else if (CompareStringOrdinal(materialFailureText.c_str(), -1, L"access-lost-rebuild-failure", -1, TRUE) == CSTR_EQUAL)
        {
            materialForcedFailure = llp::material::FailureReason::AccessLost;
            materialRecoverAfterAccessLoss = true;
            materialFailAccessLossRebuild = true;
        }
        else
        {
            return 2;
        }
    }
    const bool materialProbeActive = materialProbeArgument;
    std::unique_ptr<llp::material::MaterialRenderer> materialProbeRenderer;
    MaterialProbeHostState materialProbeState;
    g_startupLogPath = CommandLineValue(L"--diagnostics-log-file");
    if (g_startupLogPath.empty()) g_startupLogPath = DefaultStartupLogPath();
    AppendStartupLog(L"process-start", true, BuildId());
    const auto diagnosticsFile = DiagnosticsFileFromCommandLine();
    if (!diagnosticsFile.empty())
    {
        return WriteFileUtf8(diagnosticsFile, BuildDiagnosticsJson()) ? 0 : 2;
    }
    const auto persistenceProbeFile = CommandLineValue(L"--persistence-probe-file");
    if (!persistenceProbeFile.empty())
    {
        return RunPersistenceProbe(persistenceProbeFile, CommandLineHasArgument(L"--persistence-resave"));
    }
    g_catalogBrokerProbe.outputPath = CommandLineValue(L"--catalog-broker-probe-file");
    g_catalogBrokerProbe.active = !g_catalogBrokerProbe.outputPath.empty();
    g_catalogBrokerProbe.delayMilliseconds = static_cast<DWORD>(CommandLineIntValue(L"--catalog-broker-delay-ms", 1200, 0, 10000));
    g_shellImportProbe.outputPath = CommandLineValue(L"--shell-import-probe-file");
    g_shellImportProbe.active = !g_shellImportProbe.outputPath.empty();
    g_shellImportProbe.root = CommandLineValue(L"--shell-import-root");
    g_shellImportProbe.destination = CommandLineValue(L"--shell-import-destination");
    g_shellImportProbe.repeat = CommandLineIntValue(L"--shell-import-repeat", 2, 2, 2);
    g_textInputProbePath = CommandLineValue(L"--text-input-probe-file");
    g_textInputProbeReadyPath = CommandLineValue(L"--text-input-ready-file");
    const bool textInputProbeActive = !g_textInputProbePath.empty();
    g_spotlightFlowProbe.outputPath = CommandLineValue(L"--spotlight-flow-probe-file");
    g_spotlightFlowProbe.readyPath = CommandLineValue(L"--spotlight-flow-ready-file");
    g_spotlightFlowProbe.active = !g_spotlightFlowProbe.outputPath.empty();
    g_launchpadFlowProbe.outputPath = CommandLineValue(L"--launchpad-flow-probe-file");
    g_launchpadFlowProbe.readyPath = CommandLineValue(L"--launchpad-flow-ready-file");
    g_launchpadFlowProbe.active = !g_launchpadFlowProbe.outputPath.empty();
    g_organizationProbe.outputPath = CommandLineValue(L"--organization-probe-file");
    g_organizationProbe.root = CommandLineValue(L"--organization-probe-root");
    g_organizationProbe.active = !g_organizationProbe.outputPath.empty();
    g_organizationProbe.firstPath = JoinPath(g_organizationProbe.root, L"A.lnk");
    g_organizationProbe.secondPath = JoinPath(g_organizationProbe.root, L"B.lnk");
    g_organizationProbe.thirdPath = JoinPath(g_organizationProbe.root, L"C.lnk");
    g_regionUndoProbe.outputPath = CommandLineValue(L"--region-undo-probe-file");
    g_regionUndoProbe.regionId = CommandLineValue(L"--region-undo-probe-region");
    if (g_regionUndoProbe.regionId.empty()) g_regionUndoProbe.regionId = L"work";
    g_regionUndoProbe.active = !g_regionUndoProbe.outputPath.empty();
    const int activeBehaviorProbes = (g_catalogBrokerProbe.active ? 1 : 0)
        + (g_shellImportProbe.active ? 1 : 0)
        + (textInputProbeActive ? 1 : 0)
        + (g_spotlightFlowProbe.active ? 1 : 0)
        + (g_launchpadFlowProbe.active ? 1 : 0)
        + (g_organizationProbe.active ? 1 : 0)
        + (g_regionUndoProbe.active ? 1 : 0)
        + (materialProbeActive ? 1 : 0);
    if (activeBehaviorProbes > 1) return 2;
    if (testMonitorArgument)
    {
        if (activeBehaviorProbes != 1) return 2;
        g_testMonitorDevice = requestedTestMonitorDevice;
        HMONITOR requestedMonitor = nullptr;
        if (!ResolveRequestedTestMonitor(requestedMonitor)) return 2;
    }
    if (g_shellImportProbe.active && (g_shellImportProbe.root.empty() || g_shellImportProbe.destination.empty())) return 2;
    if (g_spotlightFlowProbe.active && g_spotlightFlowProbe.readyPath.empty()) return 2;
    if (g_launchpadFlowProbe.active && g_launchpadFlowProbe.readyPath.empty()) return 2;
    if (g_organizationProbe.active
        && (g_organizationProbe.root.empty()
            || !ProbeFileExists(g_organizationProbe.firstPath)
            || !ProbeFileExists(g_organizationProbe.secondPath)
            || !ProbeFileExists(g_organizationProbe.thirdPath))) return 2;
    g_diagnosticsUiMode = CommandLineHasArgument(L"--diagnostics-ui");
    g_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");
    g_materialEvidenceActive = materialEvidenceArgument;
    if (g_materialEvidenceActive)
    {
        g_materialEvidenceFreezeMessage = RegisterWindowMessageW(
            L"LightLaunchpad.MaterialEvidenceFreeze");
        if (g_materialEvidenceFreezeMessage == 0) return 2;
    }
    const HRESULT coInitializeResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool comInitialized = SUCCEEDED(coInitializeResult);
    HANDLE mutex = CreateMutexW(nullptr, TRUE, LLP_SINGLETON_NAME_WIDE);
    if (!mutex)
    {
        AppendStartupLog(L"singleton-mutex", false, L"CreateMutex failed: " + std::to_wstring(GetLastError()));
        const auto reportPath = CommandLineValue(L"--activation-report-file");
        WriteActivationReport(reportPath, L"mutex-failed", GetTickCount64() - g_processStartTick);
        if (reportPath.empty())
        {
            MessageBoxW(nullptr, L"LightLaunchpad could not establish its single-instance channel.", L"LightLaunchpad startup failed", MB_ICONERROR | MB_OK);
        }
        if (comInitialized) CoUninitialize();
        return 4;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        AppendStartupLog(L"singleton-secondary", true, L"activating existing instance");
        const auto reportPath = CommandLineValue(L"--activation-report-file");
        const auto activationResult = ActivatePrimaryInstance(reportPath);
        CloseHandle(mutex);
        if (comInitialized) CoUninitialize();
        if (activationResult == SecondaryActivationResult::VersionOrChannelMismatch)
        {
            if (reportPath.empty())
            {
                MessageBoxW(nullptr, L"The running LightLaunchpad instance was activated, but this executable has a different version or channel.", L"LightLaunchpad build mismatch", MB_ICONWARNING | MB_OK);
            }
            return 3;
        }
        if (activationResult == SecondaryActivationResult::Failed)
        {
            if (reportPath.empty())
            {
                MessageBoxW(nullptr, L"Another LightLaunchpad process is running, but it could not be activated. Check Diagnostics for the running executable and version.", L"LightLaunchpad activation failed", MB_ICONERROR | MB_OK);
            }
            return 4;
        }
        return 0;
    }
    AppendStartupLog(L"singleton-primary", true, LLP_SINGLETON_NAME_WIDE);

    LoadSettings();
    RefreshAdaptiveEnvironment();
    ApplyAdaptiveTestOverrides();
    g_settingsLoadedTick = GetTickCount64();
    AppendStartupLog(L"settings-loaded", true, g_settings.launchpadFolder);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpfnWndProc = WndProc;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadEmbeddedAppIcon(GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    wc.hIconSm = LoadEmbeddedAppIcon(GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
    wc.lpszClassName = WindowClassName;
    wc.style = CS_DBLCLKS;
    if (!RegisterClassExW(&wc))
    {
        AppendStartupLog(L"window-class", false, L"RegisterClassEx failed: " + std::to_wstring(GetLastError()));
        CloseHandle(mutex);
        if (comInitialized) CoUninitialize();
        return 1;
    }

    g_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        WindowClassName,
        L"LightLaunchpad Native UI",
        WS_POPUP,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        980,
        720,
        nullptr,
        nullptr,
        instance,
        nullptr);

    if (!g_hwnd)
    {
        AppendStartupLog(L"window-created", false, L"CreateWindowEx failed: " + std::to_wstring(GetLastError()));
        CloseHandle(mutex);
        if (comInitialized) CoUninitialize();
        return 1;
    }
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (getDpiForWindow && g_testDpiOverride == 0)
    {
        const UINT initialDpi = getDpiForWindow(g_hwnd);
        if (initialDpi > 0) g_windowDpi = initialDpi;
    }
    AppendStartupLog(L"window-created", true, LLP_WINDOW_CLASS_NAME_WIDE);
    g_desktopSwitchHook = SetWinEventHook(
        EVENT_SYSTEM_DESKTOPSWITCH,
        EVENT_SYSTEM_DESKTOPSWITCH,
        nullptr,
        DesktopSwitchWinEvent,
        0,
        0,
        WINEVENT_OUTOFCONTEXT);
    AppendStartupLog(
        L"desktop-switch-hook",
        g_desktopSwitchHook != nullptr,
        g_desktopSwitchHook ? L"EVENT_SYSTEM_DESKTOPSWITCH" : std::to_wstring(GetLastError()));
    llp::accessibility::Callbacks accessibilityCallbacks;
    accessibilityCallbacks.focus = AccessibilityFocus;
    accessibilityCallbacks.hasFocus = AccessibilitySearchHasFocus;
    accessibilityCallbacks.textChanged = AccessibilityTextChanged;
    accessibilityCallbacks.selectionChanged = AccessibilitySelectionChanged;
    g_searchAccessibilityReady = g_searchAccessibility.Initialize(g_hwnd, &g_searchInput, accessibilityCallbacks);
    AppendStartupLog(L"search-accessibility", g_searchAccessibilityReady, g_searchAccessibilityReady ? L"UIA Value/Text providers ready" : L"provider initialization failed");

    const bool shellBrokerStarted = g_shellBroker.Start(g_hwnd, WmShellBrokerResult);
    AppendStartupLog(L"shell-broker", shellBrokerStarted, shellBrokerStarted ? L"dedicated STA queued" : L"thread creation failed");
    g_inputStats.LoadFromFile(GetInputStatsPath());
    llp::hotwords::SetQuickToolExecutor(llp::quicktools::ExecuteBuiltinQuickTool);
    if (!g_hotwords.LoadFromFile(GetHotwordsPath())) g_hotwords.SaveToFile(GetHotwordsPath());
    g_clipboardStore.SetCacheDirectory(GetClipboardCachePath());
    g_clipboardStore.LoadFromFile(GetClipboardHistoryPath());
    AddClipboardFormatListener(g_hwnd);
    g_inputStats.SetEnabled(g_settings.enableInputStats);
    g_inputStats.SyncRawInputRegistration(g_hwnd);
    if (HWND initFg = GetForegroundWindow())
    {
        DWORD fgPid = 0;
        GetWindowThreadProcessId(initFg, &fgPid);
        if (fgPid != 0 && fgPid != GetCurrentProcessId()) g_lastExternalForegroundHwnd = initFg;
        g_inputStats.OnForegroundWindowChanged(initFg);
    }
    g_foregroundFocusHook = SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND,
        EVENT_SYSTEM_FOREGROUND,
        nullptr,
        [](HWINEVENTHOOK, DWORD, HWND hwndFg, LONG, LONG, DWORD, DWORD) {
            if (hwndFg) g_lastExternalForegroundHwnd = hwndFg;
            g_inputStats.OnForegroundWindowChanged(hwndFg);
        },
        0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    SetTimer(g_hwnd, InputStatsSaveTimerId, 60000, nullptr);
    g_everythingDetected = llp::everything::IsEverythingRunning();
    g_everythingBridge.SetCallback([hwnd = g_hwnd](llp::everything::QueryResponse response) {
        {
            std::lock_guard<std::mutex> lock(g_everythingMutex);
            g_everythingPendingResponse = std::move(response);
            g_hasEverythingPendingResponse = true;
        }
        if (hwnd) PostMessageW(hwnd, WmEverythingResults, 0, 0);
    });

    if (!g_diagnosticsUiMode && !g_catalogBrokerProbe.active && !g_shellImportProbe.active && !textInputProbeActive && !g_spotlightFlowProbe.active && !g_launchpadFlowProbe.active && !g_organizationProbe.active && !g_regionUndoProbe.active && !materialProbeActive)
    {
        RegisterCurrentHotkey();
        RegisterHotKey(g_hwnd, ClipboardHotkeyId, MOD_ALT | MOD_NOREPEAT, 'V');
        RegisterHotKey(g_hwnd, AutoClickerHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'D');
        AppendStartupLog(L"hotkey-registered", g_hotkeyRegistered, g_settings.hotkey);
        AddTrayIcon();
    }
    else if (g_diagnosticsUiMode)
    {
        ShowSettingsWindow();
    }

    const std::wstring captureSettingsDir = CommandLineValue(L"--capture-settings");
    if (!captureSettingsDir.empty())
    {
        CreateDirectoryW(captureSettingsDir.c_str(), nullptr);
        const int savedPage = g_settings.lastSettingsPage;
        const int pages[] = {0, 1, 2, 3, 5};
        for (int p : pages)
        {
            g_settings.lastSettingsPage = p;
            ShowSettingsWindow();
            MSG m{};
            for (int tick = 0; tick < 8; ++tick)
            {
                while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
                Sleep(30);
            }
            if (g_settingsHwnd)
            {
                const std::wstring shotName = L"settings_page_" + std::to_wstring(p) + L".png";
                llp::settings_ui::CaptureSettingsStudioPng(g_settingsHwnd, JoinPath(captureSettingsDir, shotName.c_str()));
            }
        }
        if (g_clipboardStore.Items().empty())
        {
            g_clipboardStore.AddText(L"https://lightlaunchpad.thomasthzh.top", L"Chrome");
            g_clipboardStore.AddText(L"#3B82F6", L"Figma");
            g_clipboardStore.AddText(L"Alt+V 液态玻璃剪贴板历史：支持智能识别色值/链接/截图，Shift+Enter 去格式纯文本粘贴。", L"Code");
            if (!g_clipboardStore.Items().empty()) g_clipboardStore.TogglePin(g_clipboardStore.Items()[0].id);
        }
        llp::clipboard_ui::CaptureClipboardOverlayPng(g_hwnd, BuildClipboardOverlayCallbacks(), JoinPath(captureSettingsDir, L"clipboard_overlay.png"));
        g_settings.lastSettingsPage = savedPage;
        if (g_settingsHwnd) llp::settings_ui::CloseSettingsStudio(g_settingsHwnd);
        DestroyWindow(g_hwnd);
        CloseHandle(mutex);
        if (comInitialized) CoUninitialize();
        return 0;
    }

    g_shellReadyTick = GetTickCount64();
    AppendStartupLog(L"shell-ready", true, std::to_wstring(g_shellReadyTick - g_processStartTick) + L" ms");

    g_startupProbePath = CommandLineValue(L"--startup-probe-file");
    if (CommandLineHasArgument(L"--simulate-taskbar-created") && g_taskbarCreatedMessage != 0)
    {
        SendMessageW(g_hwnd, g_taskbarCreatedMessage, 0, 0);
    }

    bool startupProbeWritten = true;
    if (!g_startupProbePath.empty())
    {
        startupProbeWritten = WriteFileUtf8(g_startupProbePath, BuildStartupProbeJson());
        AppendStartupLog(L"startup-probe", startupProbeWritten, g_startupProbePath);
    }

    if (CommandLineHasArgument(L"--exit-after-startup-probe"))
    {
        DestroyWindow(g_hwnd);
        CloseHandle(mutex);
        if (comInitialized) CoUninitialize();
        return startupProbeWritten ? 0 : 2;
    }

    if (shellBrokerStarted)
    {
        if (g_catalogBrokerProbe.active)
        {
            RequestCatalogRefresh();
        }
        else if (g_shellImportProbe.active)
        {
            g_shellBroker.RequestImportTree(g_shellImportProbe.root, g_shellImportProbe.destination);
        }
        else if (g_organizationProbe.active)
        {
            g_shellBroker.RequestRecycle(
                g_organizationProbe.root,
                { g_organizationProbe.firstPath, g_organizationProbe.secondPath, JoinPath(g_organizationProbe.root, L"Missing.lnk") });
        }
        else if (!g_diagnosticsUiMode)
        {
            RequestCatalogRefresh();
        }
    }
    else if (g_catalogBrokerProbe.active || g_shellImportProbe.active || g_spotlightFlowProbe.active || g_launchpadFlowProbe.active || g_organizationProbe.active || g_regionUndoProbe.active)
    {
        DestroyWindow(g_hwnd);
        CloseHandle(mutex);
        if (comInitialized) CoUninitialize();
        return 2;
    }

    if (materialProbeActive)
    {
        PositionWindow();
        RECT windowRect = {};
        if (!GetWindowRect(g_hwnd, &windowRect))
        {
            DestroyWindow(g_hwnd);
            CloseHandle(mutex);
            if (comInitialized) CoUninitialize();
            return 2;
        }
        materialProbeRenderer = std::make_unique<llp::material::MaterialRenderer>();
        materialProbeState.renderer = materialProbeRenderer.get();
        materialProbeState.outputPath = materialProbePath;
        materialProbeState.readyPath = materialReadyPath;
        if (!SetPropW(g_hwnd, MaterialProbeProperty, &materialProbeState))
        {
            materialProbeRenderer.reset();
            DestroyWindow(g_hwnd);
            CloseHandle(mutex);
            if (comInitialized) CoUninitialize();
            return 2;
        }
        llp::material::ShowRequest request;
        request.window = g_hwnd;
        request.monitor = g_testMonitorDevice.empty()
            ? MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST)
            : SpotlightTargetMonitor();
        request.windowDesktop = { windowRect.left, windowRect.top, windowRect.right, windowRect.bottom };
        request.dpi = static_cast<int>(g_windowDpi);
        request.policy = g_adaptivePolicy;
        request.developmentEvidence = materialEvidenceArgument;
        request.forcedFailure = materialForcedFailure;
        request.developmentRecoverAfterAccessLoss = materialRecoverAfterAccessLoss;
        request.developmentFailAccessLossRebuild = materialFailAccessLossRebuild;
        request.statusMessage = WmMaterialRendererStatus;
        std::shared_ptr<const llp::material::SceneSnapshot> evidenceScene;
        if (materialEvidenceArgument)
        {
            RECT client = {};
            if (GetClientRect(g_hwnd, &client))
            {
                evidenceScene = BuildMaterialSceneSnapshot(client);
                request.requiredSceneGeneration = evidenceScene
                    ? evidenceScene->generation
                    : 0;
            }
        }
        materialProbeState.request = request;
        materialProbeRenderer->Show(std::move(request));
        if (evidenceScene) materialProbeRenderer->Submit(std::move(evidenceScene));
    }

    if (textInputProbeActive)
    {
        ShowNativeUi();
        g_textInputProbeWindowWasVisible = g_hwnd && IsWindowVisible(g_hwnd) != FALSE;
        if (!g_textInputProbeReadyPath.empty())
        {
            WriteFileUtf8(g_textInputProbeReadyPath, BuildTextInputReadyJson());
        }
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        const HWND previousFocus = GetFocus();
        if (g_settingsHwnd && IsDialogMessageW(g_settingsHwnd, &msg))
        {
            const HWND focus = GetFocus();
            const bool keyboardInput = msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN;
            if (g_settingsHwnd && (focus != previousFocus || keyboardInput) && IsChild(g_settingsHwnd, focus))
            {
                RECT bounds = {}, client = {};
                GetWindowRect(focus, &bounds);
                MapWindowPoints(nullptr, g_settingsHwnd, reinterpret_cast<POINT*>(&bounds), 2);
                GetClientRect(g_settingsHwnd, &client);
                const int margin = llp::geometry::ScaleDip(8, static_cast<int>(g_settingsDpi));
                const int delta = bounds.top < margin ? bounds.top - margin
                    : (bounds.bottom > client.bottom - margin ? bounds.bottom - client.bottom + margin : 0);
                if (delta) ScrollSettingsWindow(g_settingsHwnd, g_settingsScrollOffset + delta);
            }
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (materialProbeRenderer)
    {
        materialProbeRenderer->Hide();
        materialProbeRenderer->WaitUntilHiddenForTest(2000);
        WriteMaterialProbeState(materialProbeState);
        RemovePropW(g_hwnd, MaterialProbeProperty);
        materialProbeRenderer.reset();
    }

    CloseHandle(mutex);
    if (comInitialized) CoUninitialize();
    return static_cast<int>(msg.wParam);
}
