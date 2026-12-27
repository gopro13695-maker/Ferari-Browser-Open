# Code signing policy

**Current status: not approved for SignPath and not signing public releases yet.** This policy describes Ferari's proposed verifiable, source-based signing process. No signing provider or certificate authority has accepted or endorsed the project.

The repository owner is responsible for maintainer/reviewer and signing approver roles. Actual accounts and roles must be documented before signing activation. Maintainers must use MFA; untrusted contributions must be reviewed before merge. Signing is permitted only for an approved release from an immutable reviewed source revision, using GitHub-hosted build agents and hash-verified dependencies. Each release requires explicit maintainer approval at the signing service. No unsigned artifact or locally modified pre-existing binary may be represented as signed. The signing API token, if applicable, is a scoped protected CI secret and is never checked in.

CI produces a tested unsigned package and records the source SHA and exact tool versions. The signing job requires an explicit manual dispatch on a reviewed immutable release tag, a protected GitHub environment and enabled signing configuration. It submits the CI-created executable, waits for SignPath's explicit approval and verifies Authenticode before producing the signed artifact. Production signing is disabled until acceptance/configuration. Nothing in this workflow automatically publishes a GitHub release or replaces the live website download; after approval a maintainer publishes the verified exact signed artifact to the intended destination.

[Privacy policy](PRIVACY.md) · [Third-party notices](THIRD-PARTY.md) · [Source license](LICENSE) · [Project website](https://ferari-browser.pages.dev/). If accepted, SignPath attribution and actual team roles will be added to public pages; no attribution implying acceptance appears in advance.

Service requirements: https://signpath.org/terms and https://docs.signpath.io/trusted-build-systems/github. SmartScreen reputation may still take time even after an Authenticode signature is present.
Setup and verification: [RELEASE-SIGNING.md](RELEASE-SIGNING.md).
