# m3_2_ecu_identity_configuration

M3.2 loads the ECU's vehicle-identification values from
`config/ecu_config.json` and validates them before the server starts. The
resulting `doip_uds::EcuIdentity` contains a fixed-size VIN, a 16-bit logical
address, and fixed-size EID and GID byte arrays.

## Configuration fields

```json
{
  "logical_address": "0x1001",
  "vin": "WVWZZZ00000000001",
  "eid": "00:00:00:00:00:01",
  "gid": "00:00:00:00:00:02",
  "dids": [],
  "dtcs": []
}
```

`logical_address`, `vin`, `eid`, and `gid` are required JSON strings.
M3.2 originally ignored additional fields such as `dids` and `dtcs` because
they belonged to later diagnostic-service milestones. M6 now loads the `dids`
array to initialize the simulated DataIdentifier services; see the
[M6 DID services guide](../m6/m6_did_services.md) for its entry schema. M7 loads
the `dtcs` array as symbolic simulator DTCs; see the
[M7 DTC services guide](../m7/m7_dtc_services.md) for supported names, placeholder
values, and status-byte format.

- **VIN:** exactly 17 uppercase VIN characters (`0-9`, `A-H`, `J-N`, `P`,
  `R-Z`); the all-zero and all-`0xFF` invalidity values are not accepted.
- **Logical address:** exactly four hexadecimal digits with a `0x` prefix.
  Accepted vehicle-manufacturer ranges are `0x0001`-`0x0DFF` and
  `0x1000`-`0x7FFF`; external test-equipment and reserved ranges are rejected.
- **EID and GID:** six hexadecimal byte pairs separated by colons. The all-zero
  and all-`0xFF` invalidity values are rejected.

These identity checks follow the project's supplied ISO 13400-2:2012(E)
reference, in particular Table 39 (logical-address ranges) and Table 40
(invalidity values). The validation is specific to that edition and is not a
claim of complete ISO conformance.

`bind_address` and `broadcast_address` are optional strings. When they are
omitted, the server binds `0.0.0.0` and sends startup announcements to
`255.255.255.255`. `bind_address` is `0.0.0.0` or a unicast IPv4 address;
TCP listens on it. When it is unicast, UDP still listens on `0.0.0.0` so
broadcasts arrive, and the kernel chooses the UDP source from the interface.
`broadcast_address` is the announcement destination, such as
`255.255.255.255` or a subnet broadcast. The announcement payload still has
no IP field. The [M10.3 Docker demo](../m10/demo_m10_3_docker.md) uses these
fields for the two-container subnet.

## Loading and errors

The public API is declared in `include/doip_uds/ecu_identity.hpp`:

```cpp
const auto identity = doip_uds::load_ecu_identity("config/ecu_config.json");
```

The loader throws `std::runtime_error` when the file cannot be opened, JSON is
malformed, required fields are missing or have the wrong type, or values fail
validation. The server executable loads `config/ecu_config.json`, relative to
its working directory, by default. An alternate path can be supplied either as
a positional argument or with `--config PATH`, but only once:

```text
doip_server [config-path | --config PATH] [--bind-address ADDRESS] [--tcp-port PORT] [--udp-port PORT]
```

A failure is reported to standard error and causes a nonzero exit status.

The parser uses `nlohmann/json`; CMake first searches for an installed package
and otherwise fetches the pinned 3.11.3 release, which requires network access
on the first configure when the package is not installed.
