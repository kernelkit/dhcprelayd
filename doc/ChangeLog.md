Change Log
==========

All notable changes to the project are documented in this file.

- Versions >= v3.0, KernelKit, as dhcprelayd
- Versions >= v2.0, Westermo Teleindustri AB, as dhcp-helper
- Versions <= v1.2, Simon Kelley <simon@thekelleys.org.uk>

[v3.1][] - 2026-12-08
---------------------

### Changes
- Raise length of Option 82 fields from 50 to 253 bytes.  A circuit-id
  and/or remote-id can be up to 253 bytes. Checked at startup

### Fixes
- The option 82 `policy` was not applied on an interface with `option82
  = false`, a client there could send its own option 82 to the server.
  The policy now applies on all interfaces, `replace` removes the option

[v3.0][] - 2026-12-01
---------------------

### Changes
- Fork of the archived Westermo dhcp-helper, renamed to dhcprelayd
- New configuration file format, `/etc/dhcprelayd.conf`, replaces the
  JSON format.  Binary circuit-id and remote-id values are set as colon
  separated hex, with `circuit-id-hex` and `remote-id-hex`.  See
  dhcprelayd.conf(5) and the `examples/` directory
- Depends on libev and libConfuse, no longer on libnl and jansson
- New setting `udp-listen-port`, the UDP port to listen on for replies
  from the servers, default 67
- New `option82` setting `policy`, what to do with a request that
  already carries option 82.  The default, `replace`, removes it and
  adds the relay agent's own.  Before, a second option 82 was added, so
  a client could pick its own circuit-id
- New `interface` and `port` setting `trusted`, for a port towards
  another relay agent, or a switch that adds option 82.  Option 82 in
  requests from it is kept, whatever the `policy`
- Requests already relayed by another relay agent, with giaddr set, are
  dropped unless the interface or port is `trusted`
- New `port` setting `tagged`, for trunk ports.  Requests tagged with
  the VLAN of the interface are relayed, so a port can be listed under
  several interfaces, one for each VLAN.  Tagged requests on a port
  without the setting are not relayed
- New `interface` setting `option82`, set to false to relay requests
  from an interface without adding option 82
- The DHCP server can run on the same system as the relay agent, at
  127.0.0.1.  The relay agent binds UDP port 67 only on its gateway
  addresses, and dnsmasq needs `--bind-dynamic` or `--bind-interfaces`
- A missing interface or port, or an interface without an IPv4 address,
  is not an error.  The relay agent starts, and relays from it when it
  shows up or gets its address.  It also follows address changes, and
  ports added to or removed from a bridge
- New status file, `/run/dhcprelayd/status.json`, with counters for
  each port and server, and the last client on each port with the
  address it got.  Set another file with `-s`
- New command line option `-l level`, sets the log level.  With `debug`
  every relayed message is logged to syslog, which used to need `-d`
  and the foreground
- A dropped request is logged with its port, client and transaction id,
  and why it was dropped, at most ten messages per ten seconds
- Failing to send to a server is logged, and so are the interfaces
  relayed from, at start and whenever they change
- New test suite, runs unprivileged in network namespaces, replaces the
  Python 2 tests.  See `tests/README.md` for host requirements
- README: diagrams of the use case and how a request is relayed

### Fixes
- Requests on a routed interface were relayed twice
- A request sent directly to a server through the bridge, a renewal or
  one from another relay agent, was also relayed, so the server got it
  twice
- Replies from a server behind a bridge port that is relayed from were
  dropped, e.g. in a chain of relay agents
- Requests were relayed with 42 bytes of trailing garbage
- Replies to clients were sent with trailing garbage, as many bytes as
  the option 82 removed from them
- Requests the relay agent did not add option 82 to, e.g. one without
  the magic cookie, were relayed with a length of 0
- Options after option 82 in a reply were removed with it
- A circuit-id set for a port was ignored
- With `remote-id-type giaddr` the remote-id was `0.0.0.0`, unless
  `force-server-identity` was also set
- With option 82 enabled, a request with a pad option lost the options
  after it
- With option 82 enabled, one malformed request crashed the relay agent:
  a request without the end option, shorter than the BOOTP header, or
  with the end option beyond 548 bytes
- A reply for another relay agent, with the broadcast flag set, crashed
  the relay agent
- Replies were relayed from any host, so a host that could reach a
  gateway address could act as DHCP server, and add ARP entries on the
  relay agent.  Only replies from the servers of the interface are
  relayed
- The FDB entry for a client was added for the hardware address in its
  request, which the client sets itself.  A request is dropped unless
  that address is the Ethernet source address of the frame, or the port
  is `trusted`
- An invalid configuration file at start gave exit status 0, not 1
- An invalid configuration file on SIGHUP stopped the relay agent.  It
  is rejected, and the relay agent keeps running with the old one

[v2.1][] - 2018-06-11
---------------------
### Changes
- Add unittest
- Add ARP entry to be able to send unicast answer to clients
- Add FDB entry in bridge to fix issue with some switches
- Minor bugfixes

v2.0 - 2018-05-31
---------------------
### Changes
- Add support to run agent to run with bridges
- Add support for configuration via configuration file
- Add DHCP Option 82 support

[UNRELEASED]: https://github.com/kernelkit/dhcprelayd/compare/v3.0...HEAD
[v3.0]: https://github.com/kernelkit/dhcprelayd/compare/v2.1...v3.0
[v2.1]: https://github.com/westermo/dhcp-helper/compare/v2.0...v2.1
