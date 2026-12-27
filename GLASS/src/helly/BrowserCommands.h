#pragma once
#include "core/Model.h"

namespace glass::helly {

// Direct owner requests for browser chrome, never actions proposed by a
// model, webhook or webpage. Only exact native settings/operations exist.
enum class BrowserCommandKind {
    newTab, closeTab, closeOtherTabs, closeAllTabs, switchTab, nextTab,
    previousTab, reopenTab, zoomSet, zoomIn, zoomOut, zoomReset, bookmarkAdd,
    bookmarkRemove, showBookmarks, showHistory, showDownloads, showSettings,
    setTheme, setMaterial, setSearchEngine, setTransparency, setToolbarSize,
    setReducedMotion, setRestore, showTabs, duplicateTab, queryZoom, queryTabCount,
    openBookmark, newTabUrl, switchNamedTab, switchSiteTab, queryTheme,
    queryTransparency, queryToolbarSize
};
struct BrowserCommand {
    BrowserCommandKind kind;
    // 1-based tab index (0=current); zoom/transparency in percent,
    // theme/material/search native enum; toolbar 40/44/48; toggles 0/1.
    int value=0;
    Str text; // Exact bookmark title or owner-supplied HTTPS URL, local only.
    bool operator==(const BrowserCommand&) const = default;
};
// A complete bounded imperative (or unambiguous shorthand), not substring
// matching. Unknown, compound, negated and ambiguous commands return null.
std::optional<BrowserCommand> parseBrowserCommand(const Str& request);
// Exact short numeric follow-up; caller must supply a verified recent setting.
std::optional<int> parseNumericSettingFollowup(const Str& request);
// Identical bounds and numeric subjects at plan preflight and execution.
std::optional<BrowserCommandKind> numericSettingSubject(BrowserCommandKind kind);
bool validNumericSetting(BrowserCommandKind subject,int value);
// Resolves an exact user-specified title or hostname only. Duplicate targets
// remain ambiguous even if one happens to be the active tab.
struct TabMatch {Id id{};bool ambiguous{};};
TabMatch matchNamedTab(const Tabs&,const BrowserCommand& command);
// Only tab-dependent future clauses need the stack to stay stable. If a
// verified navigation itself opened a foreground tab, keep that addition.
bool needsStableTabOrder(const BrowserCommand&);
std::vector<Id> browserTabOrder(const Tabs&);
bool compatibleTabOrder(const std::vector<Id>& before,const std::vector<Id>& after,Id verifiedNewForeground=0);
// Empty vector denotes no fully recognized plan. No partial execution.
std::vector<BrowserCommand> parseBrowserCommandSequence(const Str& request);
// Separate mixed plan recognition from authority and execution. Neither
// this parser nor a later webpage can grant permission for an operation.
struct Config;
enum class BrowserTaskSplitStatus { single,invalid,ready,tooMany };
// Empty for single/invalid. Six clauses serve as the over-limit sentinel;
// caller must reject before executing any. Original payloads are preserved.
// Distinguish device-only actions from ordinary compound research requests.
bool includesLocalBrowserClause(const Str& request);
std::vector<Str> splitBrowserTasks(const Config&,const Str& request,BrowserTaskSplitStatus* status=nullptr);


} // namespace glass::helly
