# m4_1_tcp_transport

M4.1 adds a cross-platform IPv4 TCP listener on the standard DoIP port
(`13400`) alongside the existing UDP discovery listener. TCP and UDP have
separate port namespaces, so the server can bind both transports to port 13400
at the same time.

## Connection lifecycle

`doip_uds::TcpListener` binds and listens for TCP clients. Its bounded
`accept_for()` call returns a move-only `TcpConnection` that owns the accepted
socket and records the peer IPv4 address and source port. An accepted
connection remains open until the peer disconnects or the connection object
is destroyed. `is_connected()` checks for peer closure without consuming any
additional bytes from the socket. M4.2's `receive_message_for()` reads and
buffers incoming DoIP frames; see the [m4_2_tcp_message_framing](m4_2_tcp_message_framing.md).

The listener waits with `poll()` (`WSAPoll()` on Windows) in intervals of at most
100 ms. Calling `shutdown()` causes a waiting `accept_for()` to return within
approximately one poll interval. `wait_for_activity()` waits on the listener and
a set of connections together, so the server handles a request as soon as it
arrives instead of waiting for the next accept poll. Accepted sockets get a
bounded send timeout (3 seconds), and `send_message()` fails with
`std::system_error` if a stalled peer does not drain the data in time. Socket
setup, accept, and connection-state errors are reported as
`std::system_error`; invalid bind addresses and negative timeouts are rejected
with `std::invalid_argument`.

## Client/session policy

The server accepts and tracks up to 32 concurrent TCP clients. Further
connections are accepted and closed immediately, with a log line. Each accepted
socket has an independent `TcpConnection` lifetime; when a disconnect is
observable, the server logs and releases that connection without dropping the
others. M4.2 adds framing, M4.3 handles routing activation and tracks the
tester address per connection, and M4.4 gates diagnostic messages on that
activation state.

The executable keeps UDP discovery processing on its main thread and accepts
TCP clients on a separate thread. Ctrl+C (`SIGINT`) or `SIGTERM` stops the UDP
loop and TCP accept loop, joins the worker, and releases active TCP
connections.

To observe both UDP discovery and the TCP handshake without changing the
original UDP-only walkthrough, use the separate
[demo_m4_1_tcp_connections](demo_m4_1_tcp_connections.md).

## Tests

`tests/unit/test_tcp_transport.cpp` uses loopback sockets to verify ephemeral
binding and accept, timeout behavior, cooperative shutdown, invalid arguments,
and two simultaneous clients with independent disconnect lifetimes. Run the
focused tests from the repository root:

```powershell
cmake --build --preset debug
.\build\debug\tests\unit_tests.exe --gtest_filter="TcpListener.*"
```

The full suite can be run with `ctest --preset debug`.
