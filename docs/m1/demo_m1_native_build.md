# demo_m1_native_build

Build and test the simulator directly on a development machine. This is
the setup for demos that run `doip_server` outside Docker; it is not the
M10.2 Debian package deployment.

## Prerequisites

- CMake 3.21 or newer, Ninja, a C++17 compiler, and Python 3.7 or newer.
- Run all commands from the repository root.
- CMake uses installed GoogleTest and `nlohmann/json` packages when available.
  Otherwise it downloads them using `FetchContent` at configure time, so
  the initial configure requires internet access. The presets select Ninja
  but do not force a compiler or require vcpkg.

## Build and test

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

For a Release build, use `release` in all three commands. The presets put
outputs under `build/debug` and `build/release` respectively.

To configure Debug without presets:

```sh
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

## Start the server

Make sure TCP and UDP port 13400 are free. The default configuration is
`config/ecu_config.json` relative to the working directory. The native
server normally binds on all IPv4 interfaces; the commands below restrict
it to loopback for local demos. Stop it with Ctrl+C.

```sh
./build/debug/doip_server --bind-address 127.0.0.1
```

On Windows PowerShell:

```powershell
.\build\debug\doip_server.exe --bind-address 127.0.0.1
```

Pass `--config PATH` or a positional path to select another ECU
configuration. See the [ECU identity configuration guide](../m3/m3_2_ecu_identity_configuration.md)
for the file format and startup errors. Continue with the
[UDP discovery demo](../m3/demo_m3_5_udp_discovery.md) or
[Python diagnostic tester demo](../m9/demo_m9_python_tester.md).

## What the build runs

CMake compiles the C++17 implementation in `src/` into `doip_uds_core`,
with public interfaces in `include/doip_uds/`, and links the
`apps/doip_server/main.cpp` entry point into `doip_server`. Ninja executes
the build using the project's strict warning settings.

With `DOIP_BUILD_TESTS=ON` (the default), CTest runs the GoogleTest unit and
integration tests, the Python DoIP tester integration test, and, on
Unix-like systems, a `SIGTERM` shutdown test.
