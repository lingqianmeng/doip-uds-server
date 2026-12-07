# Security Policy

## Scope and simulator disclaimer

`doip-uds-server` is an educational and development **ECU diagnostic simulator**
for isolated local or lab networks:

- **Do not connect `doip-uds-server` to a real vehicle network.**
- The UDS SecurityAccess (`0x27`) seed/key exchange uses a fixed, deterministic
  XOR mask strictly for local protocol testing. It is **not** cryptographic
  authentication and is intentionally out of scope as a cryptographic
  vulnerability.
- DoIP traffic in this simulator is unencrypted TCP/UDP on port `13400`; bind it
  to loopback (`127.0.0.1`) or an isolated test subnet.

## Supported versions

| Version | Supported |
|---|---|
| `main` / `1.0.x` (upcoming) | Yes |
| Pre-`1.0` snapshots (`0.1.x`) | Best effort on `main` |

## Automated security scanning

This repository runs automated static analysis and container/filesystem
vulnerability checks on pushes, pull requests, and weekly schedules:

- **CodeQL** (`security-extended`) for C++ and Python
- **Trivy** for repository files (`vuln`, `misconfig`, `secret`) and the built
  Docker runtime image (`vuln`), gating on fixable `HIGH` and `CRITICAL`
  findings
- **GitHub Secret Scanning** and **Push Protection**

See [docs/m10/m10_4_security_scanning.md](docs/m10/m10_4_security_scanning.md)
for details on how these scans work and how to inspect their SARIF reports.

## Reporting a vulnerability

If you discover a security issue in the DoIP/UDS parser, transport layer,
packaging, Docker image, or CI workflows (such as memory corruption,
out-of-bounds reads/writes, denial-of-service crashes, or privilege escalation):

1. **Do not open a public GitHub issue.**
2. Report it privately using GitHub Security Advisories:
   [Report a vulnerability](https://github.com/lingqianmeng/doip-uds-server/security/advisories/new).
3. Include a clear description of the issue, affected commit or release version,
   reproduction steps (or crafted packet bytes), and expected vs. observed
   behavior.

You can expect an initial acknowledgement within a few days, followed by a
coordinated fix and disclosure once verified.
