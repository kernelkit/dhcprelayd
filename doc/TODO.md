TODO
====

Layer 2 relay mode
------------------

Insert option 82 without acting as a gateway, for switches that have no
IP address in the client VLAN.  Today every interface needs a `giaddr`.

- Leave `giaddr` at zero, add option 82 with circuit-id/remote-id, and
  send the request on out the uplink port(s) instead of unicasting it to
  a server.
- Trap server replies (UDP port 68) as well, strip option 82 and send
  the reply out the port in the circuit-id only.
- Needs a way to tell uplink ports from client ports, e.g., per-port
  trusted flag.
- See RFC 3046, sec. 2.1, on relay agents that do not set `giaddr`.

Remote-id
---------

Add a `mac` type, base MAC address of the system.  Today there is
`hostname`, `giaddr`, and a fixed `remote-id` or `remote-id-hex`.

nftables
--------

Rules are applied by running `nft` with `system()`.  Use libnftables, or
document the rules so the system integrator can install them.

D-Bus
-----

Optional D-Bus support, similar to dnsmasq, as a build time option.
Deliver what today has to be read from the status file, as signals:
counter updates for ports and servers, and events, e.g., when a client
gets an address on a port, or a request is dropped.

Tests
-----

- Renewals through the relay with `force-server-identity`.
- Several servers, global and per interface.
- Memory leaks with valgrind, including SIGHUP reload.
