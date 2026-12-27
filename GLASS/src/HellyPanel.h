#pragma once
#include "platform/Floating.h"
#include "platform/HellyMotion.h"
#include "helly/Agent.h"
#include "helly/RichText.h"
#include "helly/BrowserCommands.h"
#include "helly/OAuth.h"
#include <deque>
#include <utility>
namespace glass {
struct Window;
struct HellyPanel {
 struct Bubble{bool user{},notice{};Str text;bool hidden{};helly::RichText rich;bool reportable{};};
 Window* owner{}; HWND h{},endpoint{},model{},fallback{},secret{},composer{},googleOwner{};
 std::map<int,HWND> buttons; HFONT font{};HBRUSH baseBrush{},fieldBrush{},composerBrush{};
 ui::Canvas canvas; ui::Floating launcher,glassHeader,glassFooter,frame;BYTE paneAlpha=255; ui::Editor inputGlass; std::map<int,ui::Spring> glassPress; ui::Spring launcherPress; ui::Motion launcherMotion,controlMotion; ui::Spring opening,composerHeight; int touchId{}; POINT touchStart{}; ULONGLONG touchAt{};std::unique_ptr<ui::HellyMotion> mascot;
 helly::Config config; helly::GoogleOAuth oauth; std::vector<helly::Turn> conversation;std::vector<Bubble> transcript;
 std::deque<helly::Action> proposed;helly::Context context;std::vector<Id> contextTabs,contextTabEpochs;
 // A bounded queue of independently authorized clauses. One window executes
 // navigation-dependent operations in order; each clause owns its context.
 std::deque<Str> batchTasks;Str batchOriginal,batchWaitTarget;size_t batchTotal{},batchDone{};
 bool batchActive{},batchDispatch{},batchNeedsGoal{},batchSearchGoal{},batchGoalVerified{};
 std::vector<Id> batchTabOrder;bool batchStepVerified{};
 Id batchWaitTab{},batchPriorEpoch{},batchNavId{};bool batchWaitNeedsEpoch{};ULONGLONG batchDeadline{},batchWaitUntil{};
 ULONGLONG manualConsentSerial{};
 Id requestTab{},requestEpoch{},requestGeneration{};Str requestURL,setupError,lastUser,attachOrigin,attachURL,pendingResumeNonce;Id attachTab{},attachEpoch{};
 std::shared_ptr<helly::Job> job;ULONGLONG stateSince{},nextFrame{},sequence{},motionAt{};
 std::optional<ui::Palette> nativePalette;
 int mood{};float slide{},scroll{},maxScroll{},pressAmount{};int formWidth{},formHeight{};float fontDpi{},formScale{};
 bool lastRequestFailed{},lastProviderError{},offerContinue{}; std::vector<std::pair<float,float>> bubbleSizes; float bubbleWidth{};
 // A task is bounded to the user's original request, never a free-roaming agent.
 int popularStage{};bool popularSortIssued{},popularSawPending{},sortOnly{};helly::YoutubeVideoSort sortChoice{helly::YoutubeVideoSort::popular};Str popularPage,popularCandidate,popularTitle,popularPriorGrid,popularGridCandidate;ULONGLONG popularDeadline{},popularSelectedAt{};int popularStable{};
  int interactionStage{};bool interactionIssued{},interactionFollowupAuthorized{},developerDirectNavigation{};ULONGLONG interactionDeadline{};helly::YoutubeInteraction interactionOperation{helly::YoutubeInteraction::subscribe};
 struct VerifiedInteraction {helly::YoutubeInteraction operation;Id tab,epoch,generation;Str url;ULONGLONG serial;};
 std::optional<VerifiedInteraction> lastVerifiedInteraction;
 // Explicit local semantic commands never enter the provider/tool transcript.
 // One dispatch, same bound document, and actual desired control state.
 int semanticStage{};bool semanticIssued{};ULONGLONG semanticDeadline{};
 helly::LocalSemanticCommand semanticCommand{};Str semanticIdentity;
 struct VerifiedSemantic {helly::LocalSemanticAction operation;Str identity;Id tab,epoch,generation;Str url;ULONGLONG serial;};
 std::optional<VerifiedSemantic> lastVerifiedSemantic;
 // Only the immediately preceding successfully verified numeric chrome
 // command may resolve a short parameter-less follow-up. Local only.
 struct VerifiedNumericSetting {helly::BrowserCommandKind kind;int value;Id tab,epoch,generation;Str url;ULONGLONG serial;};
 std::optional<VerifiedNumericSetting> lastVerifiedNumeric;
 int taskRounds{},taskActions{},providerRetries{};bool autoQueued{},autoExecuting{},waitNavigation{},continueQueued{},retryQueued{},waitNeedEpoch{},agentSelecting{},localPlan{},browserTurn{};
 Id waitTab{},waitEpoch{},waitSeenEpoch{},waitNavigationId{},cancelledTab{},cancelledNav{};Str waitTarget;bool waitCompletesGoal{},researchRecovering{};ULONGLONG waitUntil{},nextStepAt{},taskDeadline{};
 std::vector<Str> actionKeys;std::vector<helly::Context> researchSources;bool researchReturning{};Str pendingToolCall;bool approvedContinuation{};int captureRetries{},toolRepairs{};
 float waitingVisibility{};ULONGLONG waitingFrameAt{},waitingSince{};size_t waitingAfter{};Str waitingLastLabel;ui::FRect waitingBounds{};
 int draftProfile{},confirmErase=-1,levelPreview=-1;
 bool levelExpanded=false,levelMotionReady=false;
 ui::Spring levelPosition,levelLift;float levelPointer=0.f,levelParticleTime=0.f;ULONGLONG levelCollapseAt{},levelParticleFrame{};
 void chooseProfile(int);void removeProfile();void chooseLevel(int);void dictate();
 int composerLines=1; bool advanced{},keyboardFocus{},mailEnabled{},googleEnabled{},setupMail{},setupOAuth{};int oauthOperation{};bool googleApprovalShowing{},resumingMail{},recoveredPlan{}; bool open{},setup{},configured{},attach{},snapshot{},runningAction{},bottom=true,revealed{};
 bool create(Window&);void destroy();bool owns(HWND)const;void toggle();void close();
 int reserve(const RECT&)const;void place(const RECT&);void drawLauncher();void drawGlass();void positionEditor();void composerChanged();ui::FRect composerBounds()const;bool glassOwns(int)const;void hideGlass();void hideNative();void tick(ULONGLONG);
 bool key(UINT,bool,bool,bool,HWND);void refresh();void paint(HDC);
 bool taskBusy()const{return bool(job)||snapshot||runningAction||autoQueued||waitNavigation||continueQueued||retryQueued||popularStage||interactionStage||semanticStage;}
 bool busy()const{return batchActive||taskBusy();}
 void dispatchBatch();void advanceBatch(ULONGLONG now);void finishBatch(bool success);
 void command(int);void beginSetup(bool change);void chooseMode(bool mail,bool google=false);void importOAuth();void connectOAuth();void cancelOAuth();bool oauthReady()const;bool oauthDraftValid()const;bool googleAvailable()const{return googleEnabled||mailEnabled;}Str oauthOwnerDraft()const;void showGoogleApproval();void applySetup();void send();void start(ULONGLONG,helly::Context);void resumeMail(const Str& nonce);
 void cancel();void append(bool user,Str text,bool notice=false,bool hidden=false,bool reportable=false);void trace(Str text){append(false,std::move(text),true,true);}void setMood(int);Str statusText()const;bool waitingInline()const;Str waitingLabel()const;
 static bool sameSearchDocument(const Str&,const Str&);bool currentDocument()const;void receive(const std::shared_ptr<helly::Job>&,helly::Result);
 void nextAction();void executeAction(bool automatic=false);
 bool fixture()const; Str developerOrigin()const;helly::Decision decisionFor(const helly::Action&)const; bool awaitingApproval()const{return !proposed.empty()&&!autoQueued&&!autoExecuting&&!waitNavigation&&!continueQueued&&!runningAction;}
 void captureContext(ULONGLONG serial,bool manual,bool continuation=false);
 bool startPopular();void pollPopular(ULONGLONG);bool startInteraction(std::optional<helly::YoutubeInteraction> followup={});void pollInteraction(ULONGLONG);void finishInteraction(Str,bool);void bindDocument();void scheduleContinuation();void advanceTask(ULONGLONG now);void haltTask(Str reason,bool error=true);
 bool startSemantic(helly::LocalSemanticCommand,Str identity={});void pollSemantic(ULONGLONG);void finishSemantic(Str,bool);
 void beginNavigationWait(Id id,Id epoch,const Str& target,bool needEpoch);
 bool observeNavigation(Id id,const Str& uri,Id navigationId,bool userInitiated,const Str& issued,bool redirected);
 void observeNavigateRequest(Id id);
 void observeSelection(Id id);void stopOwnedNavigation();
 void finishAction(Str,bool,bool verifiedGoal=false);void finishTool(Str);void scriptAction(const Str&);
 static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
};
}
