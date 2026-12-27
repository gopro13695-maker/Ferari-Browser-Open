# Public-release data controls and Evergreen security reference

This source variant combines two independent reviewed changes: disable the
private development mail bridge in the distributed product, and enable
FERARI_PUBLIC_RELEASE_POLICY (default ON).

## Helly data controls

- The public app no longer infers permission to export page context from a
  new-window default or an older saved profile. Existing keys are kept in the
  local encrypted configuration, but legacy transfer consent is absent.
- The first external provider request requires explicit consent, scoped to the
  exact configured API endpoint, protocol, model and fallback model. The
  dialog identifies the origin and explains request/chat-history transmission,
  authentication and third-party data rules. Changing the scope, key, or
  active saved profile revokes that authorization. No key is part of the
  consent scope itself. Existing config uses Windows DPAPI.
- Automatic page context and Full Mode require an independent user disclosure
  and opt-in. Switching automatic context off clears its grant and prior
  provider conversation observations. Manual attachment requires explicit
  approval for the current tab and task only; the public variant does not
  export other tabs' titles for that attachment. Existing document/DOM and
  data filtering rules remain applicable.
- The native, keyboard-focusable "Данные ИИ" control revokes provider/context
  grants, clears local provider conversation observations, cancels pending jobs
  in other regular windows of the process, and persists the revocation against
  the actual current configuration. Already delivered data cannot be recalled.
  The key is not erased; a subsequent external request needs new consent.
- Only generated assistant-response bubbles qualify for "Жалоба на ответ",
  not internal progress rows. The keyboard-focusable control opens the
  official project feedback form in a separate tab. The user may explicitly
  choose to copy only the latest generated response to the system clipboard,
  or open the form without copying. Nothing from the chat is automatically
  forwarded or submitted.
- This provides a reporting pathway; the publisher must actually monitor
  reports and act on them. No guarantees are made about model behavior or
  provider-side retention. A final reviewed privacy policy and supported
  contact/retention/revocation details must be published and linked.

## Runtime security

Store policy 10.2.1 requires Chromium or Gecko within two major versions of
the upstream release and timely security fixes. Ferari uses the Microsoft
Edge WebView2 Evergreen runtime, stable channel only; it does not bundle an
outdated engine. Version policy has two distinct distribution targets:

- Direct-download default: FERARI_PUBLIC_RELEASE_POLICY=ON,
  FERARI_STRICT_STORE_RUNTIME=OFF. No startup online metadata request and
  no obligation to accept one. Stable runtime must be four-part numeric and
  technically compatible with the pinned release WebView2 SDK, using
  Microsoft's documented build-component rule rather than a fixed old
  Chromium milestone. If a previously verified public upstream floor exists
  locally, it remains a lower bound even if its reference has expired; a
  proven too-old engine cannot be accepted by ignoring the reference.
- Optional "Проверить WebView2" in ordinary browser settings is user initiated.
  It explains the data-free public metadata request and asks before making it.
  Nothing is sent if declined. A failed network check reports that currency
  could not be confirmed; ordinary offline startup still uses the local SDK
  baseline and any known lower bound. A successful check enforces the highest
  known floor, saves only the public reference locally, and shows the result.
  A confirmed too-old running engine prevents new external navigation and
  offers an official update link; existing tabs are not forcibly closed.
- Strict Microsoft Store target: build with -DFERARI_STRICT_STORE_RUNTIME=ON.
  The authenticated local cache of public Windows Stable Chromium release
  metadata is accepted for at most seven days, no future timestamps or clock
  rollback acceptance. A missing/stale reference offers an explicit check
  before startup. Declining/failing that check prevents page loading in this
  Store-only configuration. The strict mode is not a default direct-download
  restriction.
- The check is a fixed HTTPS GET to chromiumdash.appspot.com for public
  Windows Stable release metadata, using WinHTTP and normal certificate
  validation. Cookies, automatic authentication and redirects are disabled.
  It submits no tab, prompt, cookie, configuration, account or device-version
  payload. The server receives the ordinary network request/IP address.
- The JSON parser validates channel/platform, milestone/version consistency,
  published time and recent release data; highest qualifying major is
  used (not simply first item). The minimum accepted major is highest-2;
  the locally cached reference will not silently lower the previously known
  bound. The cache uses Windows DPAPI.
- Too-old/missing runtime gives an actionable user choice to open Microsoft's
  official Evergreen download page. No installer is fetched or run silently.
  A newly installed runtime triggers a native restart notice via
  NewBrowserVersionAvailable; the handler never starts a nested message loop.
  In strict mode, a process left open beyond reference freshness prompts
  restart. The direct mode does not claim a fresh current-version comparison
  if the optional online check has not been completed.
- This verifies the upstream major window when checked and uses Microsoft's
  Evergreen servicing; it cannot attest to every future vulnerability or
  vendor patch. Confirm the actual latest stable Microsoft runtime servicing
  version and managed-device update policy at each Store submission and with
  ongoing release maintenance.
## Validation and remaining work

Hermetic backend tests use synthetic credentials/settings; local test probes
are explicitly loopback-only and bypass ordinary external data-consent and
metadata prompts to avoid interacting with live user accounts. Public
ordinary and temporary launches do not get that bypass. Offline parser tests
verify channel, age, malformed-data and 2-major limits. The live
--check-public-source invocation explicitly requests the same public metadata
and verifies the WinHTTP path; it never runs in routine CTest.

Require a reserved Partner Center Product identity, owner-account verification
and listing review, actual privacy URL and consent/feedback UX inspection,
fresh packaged install/launch/upgrade/uninstall testing on clean Windows
machines, and WACK before Microsoft Store certification. A MakeAppx draft or
native CTest result alone does not prove Store certification.

References:
- https://learn.microsoft.com/en-us/windows/apps/publish/store-policies
- https://learn.microsoft.com/en-us/windows/apps/publish/store-readiness-checklist
- https://www.chromium.org/developers/calendar/
- https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution
- https://learn.microsoft.com/en-us/windows/win32/WinHttp/about-winhttp
