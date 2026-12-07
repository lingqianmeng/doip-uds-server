# m10_4_repo_automation

This note records the repository automation, release-notes configuration, and
GitHub settings added for issue #74 ahead of `v1.0.0`. Unlike C++ source changes,
part of this work lives in GitHub repository settings rather than Git history,
so keeping a short record under `docs/m10/` makes it easy to recall later.

## Dependabot: keep workflows and base image up to date

[.github/dependabot.yml](../../.github/dependabot.yml) configures GitHub's
Dependabot to check pinned external tooling on a weekly schedule and open pull
requests when newer versions are published. Each Dependabot PR runs the normal
CI, CodeQL, and Trivy checks before merge.

| Ecosystem | Monitored dependency | Current pin | Used in | Update behavior |
|---|---|---|---|---|
| `github-actions` | `aquasecurity/trivy-action` | `@v0.36.0` | `.github/workflows/trivy.yml` | Checked weekly; updates on minor/patch releases (most frequent because it uses an exact version tag). |
| `github-actions` | `actions/checkout` | `@v4` | `ci.yml`, `codeql.yml`, `trivy.yml` | Checked weekly; updates on new major tags (e.g. `@v5`). |
| `github-actions` | `actions/upload-artifact` | `@v4` | `codeql.yml`, `trivy.yml` | Checked weekly; updates on new major tags. |
| `github-actions` | `github/codeql-action` (`init`, `analyze`, `upload-sarif`) | `@v3` | `codeql.yml`, `trivy.yml` | Checked weekly; updates on new major tags. |
| `docker` | `debian:bookworm-slim` | `bookworm-slim` | `Dockerfile` (`build` and `runtime` stages) | Checked weekly; opens a separate PR when a newer Debian slim release tag is published. |

Key settings in `.github/dependabot.yml`:

- **Grouped Actions PRs:** `groups.github-actions` bundles all GitHub Actions
  updates into a single PR instead of opening one PR per action.
- **Labels and commit prefixes:** Dependabot applies the `dependencies` label
  and uses `ci` (for `github-actions`) and `build` (for `docker`) commit
  prefixes.
- **Tuning frequency:** If weekly PRs ever feel noisy after `v1.0.0`, change
  `interval: weekly` to `interval: monthly`.

### What Dependabot does not monitor

- C++ `FetchContent` dependencies (`googletest`, `nlohmann_json`) in
  [CMakeLists.txt](../../CMakeLists.txt) — Dependabot does not support CMake
  `FetchContent`.
- Debian `apt-get` packages installed inside [Dockerfile](../../Dockerfile) or
  CI (`cmake`, `g++`, `ninja-build`, `libstdc++6`) — those are checked for CVEs
  by Trivy (see [m10_4_security_scanning](m10_4_security_scanning.md)).
- The GitHub Actions runner image (`ubuntu-24.04`).

## Automated release notes

[.github/release.yml](../../.github/release.yml) configures GitHub's
**Generate release notes** feature (used in the GitHub Releases UI or with
`gh release create v1.0.0 --generate-notes`). Instead of listing every merged
PR in one flat list, GitHub groups PRs by label:

| Release notes section | Matching PR labels |
|---|---|
| Breaking Changes | `breaking` |
| Features | `enhancement` |
| Bug Fixes | `bug` |
| Documentation | `documentation` |
| Maintenance | `dependencies`, `maintenance` |
| Other Changes | `*` (any remaining labeled or unlabeled PRs) |

PRs labeled `duplicate`, `invalid`, or `wontfix` are excluded automatically.

## GitHub repository settings and labels

These settings were applied directly on `lingqianmeng/doip-uds-server` (outside
Git commits):

- **Topics:** `automotive`, `cmake`, `cpp17`, `docker`, `doip`, `iso-13400`,
  `iso-14229`, `linux`, `uds`.
- **Wiki:** Disabled (`has_wiki: false`) because all documentation is maintained
  in-tree under `docs/`.
- **Security & analysis:** Dependabot security updates enabled (alongside secret
  scanning and push protection).
- **Custom labels created:** `dependencies`, `breaking`, and `maintenance` so
  Dependabot PRs and `.github/release.yml` categories match existing repository
  labels.
