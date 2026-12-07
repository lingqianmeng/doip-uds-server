# Contributing to `doip-uds-server`

Thank you for your interest in contributing to `doip-uds-server`.

## Scope and safety boundary

- **Simulator only:** `doip-uds-server` is a simulated ECU diagnostic server
  implementing DoIP (ISO 13400-2) and UDS (ISO 14229-1) for isolated development
  networks. Do not connect it to a real vehicle network, and do not introduce
  real OEM keys, proprietary DTC tables, or production vehicle data.
- **Target platform:** This repository targets native Linux/Ubuntu (`amd64`) and
  Docker (`amd64`). ARM cross-compilation, ARM CI, and embedded-board deployment
  are maintained in a separate downstream deployment repository.

## Development setup

### Prerequisites

- C++17 compiler (GCC or Clang on Linux)
- CMake 3.21+ and Ninja
- Python 3 (standard library only; used by `tools/` and `tests/integration/`)
- Docker Engine (optional, for container build and smoke tests)

### Build and test

Use the presets defined in [CMakePresets.json](CMakePresets.json):

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug

cmake --preset release
cmake --build --preset release
ctest --preset release
```

To verify the container build locally on Linux or WSL2:

```bash
docker build -t doip-uds-server:dev .
```

## Coding and review guidelines

- **C++17 with warnings as errors:** `CMakeLists.txt` enables `-Wall -Wextra
  -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror` by default. New
  code and tests must compile cleanly in both Debug and Release builds.
- **Keep tooling dependency-free:** Python scripts under `tools/` and
  `tests/integration/` use only the Python standard library.
- **Tests:** Add or update unit tests (`tests/unit/`) and integration tests
  (`tests/integration/`) for protocol, transport, or CLI changes.
- **Documentation:** Update relevant guides under `docs/` and keep
  [docs/ROADMAP.md](docs/ROADMAP.md) and
  [docs/ROADMAP_DOCUMENTATION_MAP.md](docs/ROADMAP_DOCUMENTATION_MAP.md) in sync
  when milestone behavior changes.

## Pull request workflow

1. Open or pick an issue describing the bug or enhancement.
2. Create a focused branch from `main` (one branch and PR per issue).
3. Run Debug and Release builds and `ctest` locally before opening the PR.
4. Reference the issue in your commit or PR description (for example `Closes #123`).
5. Ensure all GitHub Actions checks (**CI**, **CodeQL**, and **Trivy Security
   Scan**) pass before merging.

## Code of Conduct

Participation in this project is governed by the
[Code of Conduct](CODE_OF_CONDUCT.md).
