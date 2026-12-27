#pragma once
#include "core/Model.h"
#include "OAuth.h"
#include <atomic>
#include <array>
#include <filesystem>
#include <memory>
#include <mutex>

namespace glass::helly {
enum class Mode { api,mail };
enum class Protocol { chat,responses,messages,gemini };
// User-provided verified names/URLs; never learned from a page or model.
struct NavigationShortcut {Str name,url;};
enum class Level { fast, think, multitask };
struct ApiProfile {
    Protocol protocol=Protocol::chat;
    Str endpoint, model, key, fallbackModel;
    ~ApiProfile();
};
struct Config {
    // Existing profiles retain the browser's original batch capability.
    Level level=Level::multitask;
    static constexpr int profileCount=5;
    int activeProfile=0;
    // Only inactive slots are stored here. The active fields remain compatible
    // with original single-key Helly.dat files and provider transports.
    std::array<ApiProfile,profileCount> saved{};
    ApiProfile profile(int slot)const;
    bool selectProfile(int slot);
    bool eraseProfile(int slot);
    void clearInactive();
    Mode mode=Mode::api;
    Protocol protocol=Protocol::chat;
    Str endpoint=L"https://api.openai.com/v1/chat/completions", model, key;
    // Optional explicitly selected free model on the same OpenRouter endpoint.
    Str fallbackModel;
    // Endpoint/model/fallback-bound, explicit data-transfer consent. Kept in
    // the existing user-local DPAPI container. Never a key or report payload.
    Str providerConsentScope,contextConsentScope;
    Str transferScope()const;
    bool providerDisclosureAccepted()const;
    bool contextDisclosureAccepted()const;
    void revokeTransfers();
    // Explicit per-profile permission, off until user opts in.
    bool autoContext=false,safeAutonomy=false,useOAuth=false,fullMode=false;
    // Deliberation may research public pages only with the same explicit opt-ins.
    bool publicResearch()const{return mode==Mode::api&&autoContext&&safeAutonomy&&(fullMode||level==Level::think);}
    struct TaskBudget {int rounds,actions;unsigned long long durationMs;};
    TaskBudget taskBudget()const{
        if(mode==Mode::api&&level==Level::think)return {18,36,8ull*60*1000};
        if(mode==Mode::api&&level==Level::fast)return {3,5,120000};
        return mode==Mode::api&&fullMode&&autoContext&&safeAutonomy ? TaskBudget{32,96,30ull*60*1000} : TaskBudget{10,24,5ull*60*1000};
    }
    std::vector<NavigationShortcut> shortcuts;
    Str sender,recipient=L"helly@example.invalid",secret,smtp=L"smtp.gmail.com:465",imap=L"imap.gmail.com:993";
    ~Config();
    Str validate()const;
    Str destination()const;
    void preset(Protocol p);
    // Apply edits to the selected API slot; never carry its key to a new URL.
    void editApiConnection(Str endpointText,Str modelText,Str enteredKey);
    void openRouterPreset();
    void mailPreset(const Str& owner);
    bool isOpenRouter()const;
    bool rememberShortcut(Str name,Str url);
    bool save(const std::filesystem::path& directory)const;
    bool load(const std::filesystem::path& directory);
};
struct Turn {
    bool user{};Str text;
    // Provider tool exchange, local observations only. Ordinary chat turns
    // keep these empty; a completed matching pair is serialized atomically.
    Str toolCallId,toolArguments;
    bool toolObservation=false;
    bool taskInternal=false; // Derived evidence for the current goal, not cross-task conversation.
};
struct Element {int number{};Str role,label,signature,destination,publicTarget,nativeSort;};
// Read-only result anchor, never a DOM click/control.
struct PublicLink {Str label,target,signature;};
struct Context {
    Str site,title,excerpt;
    std::vector<Element> elements;
    std::vector<PublicLink> publicLinks;
    std::vector<Str> tabs;
    // Local provenance; never include pageUrl (may contain private query fragments) in API payload.
    Str pageUrl;
    bool autoAttached=false;
    bool empty()const{return site.empty() && tabs.empty();}
};
struct Request {
    Config config;
    std::vector<Turn> messages;
    Context context;
    GoogleOAuth oauth;
    // Explicit local recovery of a previously sent UUID; never a new send.
    Str resumeNonce;
    // Explicit transport capability opt-in (e.g. compatible local API fixture).
    bool nativeTools=false;
};
struct Action {
    Str type,text;
    int number{};
};
struct Result {
    Str reply,error;
    std::vector<Action> actions;
    bool retryable=false, fallbackEligible=false, temporaryCapacity=false;
    // Header-correlated mail is not cryptographically authenticated. UI must
    // require explicit approval for every resulting browser action.
    bool fromMail=false;
    Str usedModel;
    long httpStatus{};
    long retryAfterSeconds{};
    // Local-only UUID of a sent/uncertain Gmail request; explicit recovery only.
    Str resumeUuid;
    Str toolCallId,toolArguments;
    // Local structured failure for one recognized, validly framed tool call.
    // Nothing was executed; UI may return it to that same tool ID once.
    Str toolError;
};
struct Job {
    enum class Stage {connecting,sending,waiting,receiving};
    std::atomic<Stage> stage{Stage::connecting};
    std::atomic_bool cancelled{false};
    enum class GoogleApprovalDecision {none,pending,allowOnce,denyOnce,cancel};
    std::mutex googleApprovalMutex;
    Str googleApprovalMessage,googleApprovalQuestion,googleAllowLabel,googleDenyLabel,googleTool;
    std::atomic<GoogleApprovalDecision> googleDecision{GoogleApprovalDecision::none};
};
Str wide(std::string_view text);
std::string apiBody(const Request& request);
std::string mailBody(const Request& request,const std::string& tag);
std::string oauthMailBody(const Request& request,const std::string& tag);
Result parseApi(const Config& config,const std::string& body,const Context& context,bool nativeTools=false,long retryAfterSeconds=0);
Result parseApi(const Request& request,const std::string& body,long retryAfterSeconds=0);
bool usesNativeTools(const Config& config,bool explicitCapability=false);
// Provider errors are classified without showing untrusted response payloads.
Result classifyApiError(long status,std::string_view body,long retryAfterSeconds=0);
Result parseReply(const Str& body,const Context& context);
// HTML-derived mail can propose one known public HTTPS navigation only.
bool mailHtmlNavigation(const Action& action);
// Exact mail header correlation; only fetch full reply after this passes.
bool matchesEmailHeaders(const std::string& headers,const std::string& tag,const Str& sender,const std::string& nonce={});
Str readEmail(const std::string& body,const std::string& tag,const Str& sender,const std::string& nonce={});
// OAuth mail may use inert HTML rendered text; provenance remains explicit.
Str readEmailOAuth(const std::string& body,const std::string& tag,const Str& sender,const std::string& nonce,bool& html);
// Gmail presents app passwords in groups of four. Normalize only ASCII
// spaces; reject any other whitespace/control or non-16-character password.
Str normalizeMailPassword(const Str& secret);
Str newId();
Result exchange(const Request& request,Job& job);
std::optional<Context> decodePage(const Str& json,const Str& origin,const Str& title);
// Local, narrowly typed loading hint. It neither grants context access
// nor enters the model request; the next capture must pass ordinary policy.
bool publicMainStillLoading(const Str& json,const Str& origin,const Str& pageUrl);
Str pageScript(const Action* action=nullptr,const Element* expected=nullptr,const Str& origin={},bool fixture=false,bool developer=false,bool broadPublic=false,const Str& researchUrl={});
Str actionName(const Action& action,const Context& context);
// Device-side policy for automatic context and actions. Neither model output
// nor website text may grant authority. Callers must recheck on every step.
enum class Decision {allow,confirm,block};
std::optional<Context> decodeDeveloperPage(const Str& json,const Str& origin,const Str& title,const Str& pageUrl);
Decision developerActionDecision(const Action&,const Context&,const Str& pageUrl,const Str& origin);
// Manual public web browsing in Lab only; no agent authority or DNS guarantee.
bool developerPublicWebUrl(const Str& url);
bool autoContextEligible(const Str& request,const Str& url,const Str& title,bool privateTab=false,bool fixture=false,bool continuation=false,bool broadPublic=false);
std::optional<Context> decodeAutoPage(const Str& json,const Str& origin,const Str& title,const Str& pageUrl,const Str& userRequest,bool privateTab=false,bool fixture=false,bool continuation=false,bool broadPublic=false,bool researchRead=false);
Decision actionDecision(const Action& action,const Context& context,const Str& currentUrl,const Str& userRequest,bool privateTab=false,bool fixture=false,const Config* config=nullptr);
// Deterministic, user-intent-grounded navigation. A known user shortcut
// can be used without a model; otherwise named YouTube searches stay on YouTube.
bool validNavigationShortcut(const NavigationShortcut& shortcut);
bool youtubeIntent(const Str& userRequest);
bool pageRelativeIntent(const Str& userRequest);
// Only a standalone user command to open a named public destination. Relative,
// compound, private, URL and browser-control requests are not search terms.
std::optional<Str> namedNavigationQuery(const Str& request);
bool publicCollectionRequest(const Config&,const Str& request);
// Unique verified candidate in the current task's public search results.
std::optional<Action> matchingNavigationResult(const Config&,const Context&,const Str& currentUrl,const Str& request,bool fixture=false);
std::vector<Str> ambiguousNamedDestinations(const Config&,const Context&,const Str& currentUrl,const Str& request,bool fixture=false);
// Canonical public search identity; fixture route is available only in Lab.
bool pendingSearchScope(const Str& encoded,const Str& expectedOrigin,const Str& expectedUrl,bool fixture=false);
bool equivalentSearchUrl(const Str& lhs,const Str& rhs,bool fixture=false);
// Native, read-only YouTube videos-tab popularity workflow. No model, API
// key, hidden search, generic click, or synthesized video ID is required.
struct YoutubePopularPage {
    bool selected{},pending{};
    Str firstVideo,firstTitle,signature,gridSignature;
};
std::optional<Str> youtubePopularVideosTarget(const Str& request,const Str& url,bool fixture=false);
bool youtubeVideosUrl(const Str& url,bool fixture=false);
enum class YoutubeVideoSort {latest,popular,oldest};
struct YoutubeRankTarget {Str videosUrl;YoutubeVideoSort sort;};
std::optional<YoutubeRankTarget> youtubeRankVideosTarget(const Str& request,const Str& url,bool fixture=false);
// A local explicit user subscription command, never a model-controlled action.
// The only state inspected is the known public subscription control and
// sign-in/sign-out presence (no account identity or credentials).
enum class YoutubeInteraction {subscribe,like,unlike,dislike,undislike};
enum class YoutubeInteractionState {signInRequired,desired,available,unavailable};
struct YoutubeInteractionPage {YoutubeInteractionState state{YoutubeInteractionState::unavailable};Str signature;};
std::optional<YoutubeInteraction> youtubeInteractionCommand(const Str& request);
enum class YoutubeInteractionFollowup {remove,restore,undo};
std::optional<YoutubeInteractionFollowup> youtubeInteractionFollowupCommand(const Str& request);
std::optional<YoutubeInteraction> resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup command,YoutubeInteraction preceding);

std::optional<YoutubeInteraction> youtubeInteractionIntent(const Str& request,const Str& url,bool fixture=false);
bool youtubeInteractionUrl(const Str& url,YoutubeInteraction operation,bool fixture=false);
Str youtubeInteractionScript(const Str& url,YoutubeInteraction operation,bool select=false,const Str& signature={},bool fixture=false);
std::optional<YoutubeInteractionPage> decodeYoutubeInteraction(const Str& encoded,const Str& url,YoutubeInteraction operation,bool fixture=false);
enum class YoutubeSubscriptionState {signInRequired,subscribed,available,unavailable};
struct YoutubeSubscriptionPage {YoutubeSubscriptionState state{YoutubeSubscriptionState::unavailable};Str signature;};
// Explicit owner commands for local current-document semantic controls. No
// provider or page content can acquire this authority; never serialize these
// local observations as Context. Separate command/site checks prevent routing
// a private-section or interaction instruction through public web search.
enum class LocalSemanticAction { section,play,pause,like,unlike,link,expand,collapse,heading };
constexpr bool localSemanticNavigation(LocalSemanticAction op){
    return op==LocalSemanticAction::section||op==LocalSemanticAction::link;
}
struct LocalSemanticCommand {LocalSemanticAction operation;Str label,qualifier;};
struct LocalSemanticTarget {Str url,state,signature,target,identity;};
std::optional<LocalSemanticCommand> localSemanticCommand(const Str& request);
bool localSemanticSiteMatches(const LocalSemanticCommand&,const Str& url,const Str& title,bool fixture=false);
Str localSemanticScript(const Str& url,LocalSemanticAction operation,const Str& label={},bool select=false,const Str& signature={},bool fixture=false);
std::optional<LocalSemanticTarget> decodeLocalSemantic(const Str& encoded,const Str& url,LocalSemanticAction operation,bool fixture=false);
bool youtubeSubscribeCommand(const Str& request);
bool youtubeSubscriptionUrl(const Str& url,bool fixture=false);
bool youtubeSubscribeIntent(const Str& request,const Str& currentUrl,bool fixture=false);
Str youtubeSubscriptionScript(const Str& url,bool select=false,const Str& signature={},bool fixture=false);
std::optional<YoutubeSubscriptionPage> decodeYoutubeSubscription(const Str& encoded,const Str& url,bool fixture=false);

std::optional<Action> youtubeChannelTabNavigation(const Action&,const Context&,const Str& currentUrl,const Str& request,bool fixture=false);
std::optional<YoutubeVideoSort> youtubeVideoSortAction(const Action&,const Context&,const Str& currentUrl,const Str& request,bool fixture=false);
Str youtubeVideoSortScript(const Str& channelVideosUrl,YoutubeVideoSort sort,bool select=false,const Str& signature={},bool fixture=false);

Str youtubePopularScript(const Str& channelVideosUrl,bool select=false,const Str& signature={},bool fixture=false);
std::optional<YoutubePopularPage> decodeYoutubePopular(const Str& json,const Str& channelVideosUrl,bool fixture=false);

std::optional<Str> youtubeSearchQuery(const Str& userRequest);
std::optional<Action> userNavigation(const Config& config,const Str& userRequest,bool privateTab=false);
} // namespace glass::helly
