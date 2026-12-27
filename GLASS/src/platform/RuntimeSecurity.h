#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace glass::runtimeSecurity {
// All version and age decisions are independent of network/UI for offline tests.
constexpr std::uint64_t dayMs=86400000ull;
constexpr std::uint64_t maxReferenceAgeMs=7*dayMs;
struct Reference { int chromiumMajor{};std::uint64_t checkedAtMs{}; };
std::optional<int> stableMajor(std::wstring_view version);
bool sdkBuildCompatible(std::wstring_view runtime,std::wstring_view sdk);
std::optional<int> currentWindowsStableMajor(std::string_view releaseJson,std::uint64_t nowMs);
bool referenceFresh(Reference,std::uint64_t nowMs);
bool withinStoreEngineWindow(std::wstring_view installed,Reference,std::uint64_t nowMs);
// Set after a fresh, public HTTPS metadata check. No browsing data or key sent.
// Public release metadata GET. Only call when the user or test operator
// has explicitly authorized this check.
std::optional<int> fetchCurrentWindowsStableMajor();
void offerOfficialRuntimeInstall(std::wstring_view installed);
bool verifyBeforeBrowsing(const std::filesystem::path& profile,std::wstring_view installed);
// No network calls in the direct-download startup policy. A previously
// verified floor remains a floor, even if its reference has since expired.
bool enforceKnownReference(const std::filesystem::path& profile,std::wstring_view installed);
void checkOnUserRequest(const std::filesystem::path& profile,std::wstring_view runningRuntime);
bool knownRuntimeProblem();
bool verifiedRuntimeAllowed(std::wstring_view installed);
void markRuntimeUpdateAvailable();
bool consumeRuntimeUpdateNotice();
bool consumeReferenceExpiryNotice();
}
