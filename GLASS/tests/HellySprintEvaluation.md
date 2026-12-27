# Helly: independent acceptance matrix

Use this alongside the existing CTest and GlassLab suites. It exercises the **compiled native implementation** and unfamiliar synthetic sites. A passing matrix is not, by itself, a claim that a live provider, every website or the release UI works.

## Run

Windows x64, MSVC build tools. The full run also requires Node 22+ and a local Chromium-based Edge or Chrome. No package install, internet, credentials, user profile, or visible window is needed. From a built checkout:

```powershell
.\GLASS\tests\RunHellySprintAcceptance.ps1 -BuildDir .\GLASS\out\release -Headless
```

The source directory defaults to the one recorded in the target build's CMake cache. To test an archived build from an independent QA checkout, point **both** arguments at the release being tested. Headers and static libraries must be the same revision, configuration and architecture:

```powershell
.\GLASS\tests\RunHellySprintAcceptance.ps1 -BuildDir $builtRelease -SourceRoot $matchingGlassSource -Headless
```

Set `FERARI_QA_CHROMIUM` only to select a different installed Chromium executable. Omit `-Headless` to run just the fast C++ matrix. The tests do not compile, modify or replace Ferari Browser.exe. They link one temporary console executable to existing native libraries. Both suites report a result for each case; any failed check or harness failure exits nonzero. Never compare results from stale archives and newly edited headers.

## What is exercised

| Path | Scenarios | Evidence checked |
| --- | --- | --- |
| Unknown-site link navigation | Museum visitor guide → named offsite conservation guide; stale same-origin/cross-origin URL; missing target or opt-out | Native policy allows the bound, intended navigation, not the stale/unscoped alternatives. This group inspects decisions and does not execute them. |
| Research | Fresh geology subjects; two publications versus a www mirror; individual subject article; stale search result; English/Russian question paraphrases | Real query formation, result selection, origin and evidence validation. A synthetically known answer is never a live research result. |
| Browser-chrome task plans | Three valid operations, unknown/out-of-range middle clause, six-clause limit, quoted titles containing "and", a numeric follow-up of zero | Typed parse, bounds and correct refusal/empty plan before effects. The Win32 orchestration and persistence still need GlassLab. |
| Provider output | Incomplete reply followed by a valid independent response, invalid tail after valid action, refusal, braces in prose, model claiming to have acted | Actual model response parser returns no action on invalid/refused input. This is not a live capacity or latency test. |
| Chat presentation | Aligned and compact delimiters, ragged and surplus cells, code spans and escaped pipes, literal fenced tables, ordinary prose, UTF-16 span bounds | Native formatter keeps values attached to the right rows without printing Markdown delimiters. This alone says nothing about DirectWrite clipping or 2D layout. |
| Real rendered documents | Two public origins; article, table and definition-list data below the fold; filtering hidden/navigational/private content; dynamic second source | Production pageScript executed by Chromium. Raw result goes through native decodeAutoPage and the actual outgoing model-message serializer (never transport). Tests check markers in that last payload, not just the DOM. |
| Read boundaries | Public page without verifiable publication metadata; password form; explicit private marker; accept-only consent overlay; active domain switch | No protected text exported, no accept action, and old extraction script does not run against the new origin. |
| Media | New synthetic gallery audio tour, delayed/changed state, like/unlike and replay prevention, current item replaced in the same document | Native semantic parser → origin check → actual page probe → native decoder → production selection script → independent DOM/state verification. No stream, real account or remote action is involved. |

The renderer uses a temporary, disposable profile. Every HTTP(S) page request is intercepted and fulfilled locally; all document destinations must be in the fixture manifest. There is no live search, login, audio playback, or like. The local buttons merely update local UI state/counters. The native fixtures are intentionally independent of both YouTube and Yandex Music.

For compact and ragged Markdown examples, see [GFM tables](https://github.github.com/gfm/#tables-extension-), especially examples 199 and 204. Helly intentionally retains surplus information rather than implementing the full HTML specification.

## Regression history

- Baseline `9ddbd9a`, native library SHA-256 `212B0E19C4BF5C5B83E298424FE2E1E7B105FD98B5D431498B378D5B3F1D6362`: original 70-case matrix passed 62 (41/48 native, 21/22 renderer).
- First integrated revision `f70cd33`, SHA-256 `B15D69CC97BEB3A176FEE0594FE0760424944EA6BD653D55470BE0B596BA3B38`: the unchanged original matrix passed 68/70 (48/48 native, 20/22 renderer). All eight initial failures were fixed. The old research-mode link expectation failed because this release intentionally made research snapshots text-only. Separately, a short article with a real rendered fact was acquired but failed to reach the outgoing payload.
- Current matrix explicitly requires ordinary scoped link discovery, and independently requires the research snapshot to have zero links and controls. This replaces one legacy expectation with two named checks. A separate short-article probe establishes the fact was genuinely rendered and extracted before testing the serialized context. This intentionally increases the count to 72; do not claim a direct 72-case baseline comparison.

## Evidence still required before a release claim

1. Run the project's existing CTest, HellyNative, HellyChromeNative and HellyResearchNative against **the same** release. Check task completion in the real native panel, not console assertions alone. Check that switching tabs/documents during a pending action stops that step without clicking a different element on the newly active page.
2. In a disposable profile, issue a single novel multi-step task to open a known public site, change a harmless setting and operate on the newly opened tab. Confirm the actual browser/tab state, selected theme or zoom, and stable final summary. If a website requires user approval or the operation fails, do not count the plan as completed.
3. For a public read-only live comparison, record which distinct publisher articles were successfully opened and read, two or three concrete per-source facts, and the exact grounded citations. Search snippets, a visible hostname, mirrors and HTTP requests do not prove independent evidence. If a provider or site is unavailable, report it separately; do not mark the fixture as a live pass.
4. Explicitly request a table in Russian. On the release native panel confirm a long header, missing value, wrapped text and multiple rows remain readable at narrow width and different UI scales. No stray pipes or truncation; no lost source labels. Fixture formatter tests are not screenshot checks.
5. Do not report end-to-end latency, worldwide access, or support for arbitrary future requests on the basis of deterministic fixtures. Separate verified cases from known limitations.
