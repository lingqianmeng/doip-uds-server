# m10_4_security_scanning

CodeQL looks for unsafe behavior in the source code we maintain. Trivy looks
for known vulnerabilities in components we ship, unsafe configuration, and
credentials accidentally committed. They answer different questions: a clean
CodeQL run does not mean the Docker image is patched, and a clean Trivy run
does not mean the DoIP parser handles every input safely.

## CodeQL: analyze how the code behaves

[CodeQL](../../.github/workflows/codeql.yml) builds a model of the code and
runs queries over it. Some queries look for unsafe operations; others track
whether data from an untrusted source can reach a sensitive operation without
adequate validation. This is static analysis: it does not send packets to the
server or execute the tester against an ECU.

| Job | What it scans | Examples of possible findings |
|---|---|---|
| `Analyze (c-cpp)` | C++ server and core code compiled by the manual CMake Release build. C++ test targets are disabled in this build. | A length derived from an incoming DoIP message used in an unchecked buffer access or copy; a pointer used after its object has been freed. |
| `Analyze (python)` | Python source in the checkout, including the tester and integration scripts, without a build step. | Untrusted input reaching a shell command or an unsafe deserialization API, if introduced in future tooling. |

Both jobs use the `security-extended` query suite. A report can point to
source lines and, for data-flow findings, the path from input to the unsafe
operation. The examples above are hypothetical. CodeQL does not validate
DoIP/UDS protocol conformance or prove that every buffer access is safe;
protocol and runtime tests still matter.

## Trivy: check files and the packages in the image

[Trivy Security Scan](../../.github/workflows/trivy.yml) runs two jobs against
different inputs:

| Job | What it scans | Examples of possible findings |
|---|---|---|
| `Scan repository files` | The Git checkout. It checks dependencies it can identify from supported files, scans configuration such as the Dockerfile against security rules, and looks for credential patterns in files. | A known CVE in a dependency identified from a supported lockfile; a Dockerfile that defaults to running as root; a committed API token or private key. |
| `Scan Docker image` | The final runtime image freshly built from the Dockerfile. The vulnerability scan checks detected package names and installed versions against advisory data. Packages present only in the build stage are not part of this scan. | A Debian runtime package with a known CVE, the affected installed version, and the fixed version when available. The first M10.4 image scan, for example, flagged `CVE-2025-6020` in PAM packages. Applying available Debian upgrades in the runtime image was followed by a passing scan. |

The workflow reports and gates HIGH and CRITICAL findings. For package CVEs,
it excludes findings without an available fix; this does not mean unfixed or
lower-severity issues are absent. A component that Trivy cannot identify from
the scanned files or image is not covered by the package check. Trivy does not
analyze C++ or Python data flow or test a running server.

## Read the results

Both workflows run on pushes to `main`, PRs targeting `main`, a weekly
schedule, and manual dispatch. In **Actions**, select the workflow and open
the run for the commit you want:

1. For Trivy's table, open the relevant job and expand
   **Scan filesystem (console log)** or **Scan image (console log)**. The
   separate SARIF step enforces the severity gate. For CodeQL's analysis log,
   open the language job and expand **Analyze**.
2. On the run's **Summary** page, download the ZIP under **Artifacts**.
   Reports are retained for 30 days when generated; a build or scan failure
   before report generation can leave no artifact.

| Workflow | SARIF artifacts |
|---|---|
| CodeQL | `codeql-c-cpp-sarif`, `codeql-python-sarif` |
| Trivy Security Scan | `trivy-filesystem-sarif`, `trivy-image-sarif` |

With GitHub CLI, use `gh run download RUN_ID --name ARTIFACT_NAME`. CodeQL
SARIF is compact JSON; `python -m json.tool REPORT.sarif` prints an extracted
report with indentation. Artifact downloads are separate from **Security >
Code scanning**. Trivy skips the Code Scanning upload for fork PRs but still
attaches any generated report to the run.

## Verification and limits

The [CodeQL run](https://github.com/lingqianmeng/doip-uds-server/actions/runs/46476340827)
and [Trivy run](https://github.com/lingqianmeng/doip-uds-server/actions/runs/46476340583)
after PR #50 merged passed and produced both artifacts for each workflow.
This verifies the reporting setup, not the absence of all security issues.
Both scans run on GitHub Actions `ubuntu-24.04` (`amd64`) runners. Native
`amd64` Debian/Ubuntu deployment and final release documentation remain open in
the [M10 plan](m10_container_security_plan.md).
