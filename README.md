# Ferari Browser

A Windows x64 browser with native Win32 controls, Microsoft Edge WebView2, visual tab previews, configurable glass-inspired materials, and an optional Helly AI assistant. Ferari is an independent early-beta project; it is not affiliated with Apple, Microsoft or the AI providers it supports.

- [Project website and downloads](https://ferari-browser.pages.dev/)
- [Beta 1 first look](https://youtu.be/J2sY5uI6ZsU) and [extended demonstration](https://youtu.be/10A9P3ZkP8w)
- [Project news and Beta 1 changelog](https://t.me/feraribrowser/7)
- [Privacy policy](PRIVACY.md) · [Code signing policy](CODE-SIGNING.md) · [Third-party notices](THIRD-PARTY.md)

## Build from source

Windows 10/11 x64; Visual Studio 2022 x64 C++ tools, Windows SDK, CMake >= 3.25, Ninja and Microsoft Edge WebView2 Evergreen Runtime. Open an x64 MSVC developer prompt. In PowerShell or Command Prompt:

```text
cd GLASS
build.cmd
```

`build.cmd` builds the Release configuration and runs CTest. The executable is `GLASS/out/release/Ferari Browser.exe`. CMake downloads pinned WebView2 SDK, libcurl and nlohmann/json code and verifies explicit SHA-256 hashes; the pinned upstream JSON license notice is retained locally and hash-verified. The build uses the current installed Windows SDK; GitHub-hosted runner images are maintained rolling images, and exact build tool versions and source commit are recorded in the CI artifact rather than promising bit-for-bit equivalence between distinct toolchains.

The public-source variant disables the previous experimental mail bridge, gates external AI data transfer on consent, supports revocation and applies a verified upstream-stable runtime age check. Before starting, ensure the Evergreen WebView2 runtime is supported. The direct-download configuration does not require an online startup metadata check; Settings offers a disclosed user-initiated update check. The stricter Store runtime policy is a separate build option. No Ferari account is needed. Helly requires a configured external API provider (and may involve that provider's limits/cost). Native integration and AI answers are not guaranteed on every website. Do not disable Windows protections for an unsigned build.

## Public release & signing status

The project is in beta. The current website may provide a build that differs from this exact source revision. The code signing process is not yet approved or activated. When releases are signed, the declared GitHub-hosted workflow will build, test and submit the resulting artifact for policy-controlled approval; no old or independently modified binary will be presented as this source's output. A signed release may still require SmartScreen reputation. See [the code signing policy](CODE-SIGNING.md).

## License and notices

The original project-owned source, associated documentation and the included project-owned Ferari/Helly runtime artwork are distributed under the MIT license. Third-party components keep their own licenses; see THIRD-PARTY.md. The MIT license grants copyright permission to covered source; it does not imply sponsorship, affiliation, or a grant of third-party trademark rights. The project logo, mascot artwork and other non-code assets are described in [ASSET-PROVENANCE.md](ASSET-PROVENANCE.md) and [LICENSE-SCOPE.md](LICENSE-SCOPE.md). Only the necessary included runtime artwork is covered; the license does not grant rights to separate original project files, marketing media or third-party materials.

## Feedback & security

Use the project's [official website feedback form](https://ferari-browser.pages.dev/#feedback) or the new public repository issue tracker for non-sensitive build and UX suggestions. Do not submit API keys, credentials, personal user profiles or private page content. For security concerns use a private contact mechanism once announced instead of posting exploit details publicly.