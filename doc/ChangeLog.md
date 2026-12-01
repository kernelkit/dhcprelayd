Change Log
==========

All notable changes to the project are documented in this file.

- Versions >= v3.0, KernelKit, as dhcprelayd
- Versions >= v2.0, Westermo Teleindustri AB, as dhcp-helper
- Versions <= v1.2, Simon Kelley <simon@thekelleys.org.uk>

[v3.0][UNRELEASED]
---------------------
### Changes
- Fork of the archived Westermo dhcp-helper, renamed to dhcprelayd
- New configuration file format, `/etc/dhcprelayd.conf`, parsed with
  libConfuse, replaces the JSON format.  Each interface to relay from is
  an `interface` section, with its bridge ports as `port` sections.
  Binary circuit-id and remote-id values are set as colon separated hex
  with `circuit-id-hex` and `remote-id-hex`.  See the new
  dhcprelayd.conf(5) man page and the `examples/` directory
- Depends only on libev and libConfuse, no longer on libnl and jansson
- New test suite, runs unprivileged in network namespaces, replaces the
  Python 2 tests.  See `tests/README.md` for host requirements
- README: diagrams of the use case and how a request is relayed
- New `option82` setting `policy`: what to do with requests from a
  client that already carry option 82.  The default, `replace`, removes
  the client's option and adds the relay agent's own.  Previously a
  second option 82 was added, and a client could pick its own
  circuit-id
- New `interface` and `port` setting `trusted`, for where another relay
  agent, or a switch that adds option 82, is connected.  Option 82 in
  requests from it is kept, whatever the `policy`.  Requests already
  relayed by another relay agent, with giaddr set, are now dropped from
  all other interfaces and ports.  They were forwarded with the option
  82 they had, so a client could pick its own circuit-id that way
- Log messages name the port, the client and the transaction id of a
  dropped request, and why it was dropped.  They are rate limited, at
  most ten per ten seconds.  Failing to send to a server is logged, it
  was silent
- The interfaces relayed from, with gateway address and servers, are
  logged at start and whenever they change
- New command line option `-l level`, sets the log level.  With `debug`
  every relayed message is logged to syslog, which used to need `-d`
  and the foreground
- New status file, `/run/dhcprelayd/status.json`, with counters for
  each port and server and the last client relayed for on each port,
  with the address it got.  Set another file with `-s`
- An interface or port that does not exist, or an interface without an
  IPv4 address, is no longer an error.  The relay agent starts and
  relays from it when it shows up or gets its address, e.g. from a DHCP
  client.  It also follows address changes and ports added to or removed
  from a bridge
- New `port` setting `tagged`, for a trunk port.  Requests tagged with
  the VLAN of the interface are relayed, so the port can be listed under
  several interfaces, one for each VLAN.  Tagged requests on a port
  without the setting are no longer relayed
- New `interface` setting `option82`, set to false to relay requests
  from an interface without adding option 82
- The DHCP server can run on the same system as the relay agent, e.g.
  for addresses per port set up in dnsmasq.  The relay agent binds UDP
  port 67 only on its gateway addresses, and reaches the server at
  127.0.0.1.  dnsmasq needs `--bind-dynamic` or `--bind-interfaces`

### Fixes
- Replies from a server behind a bridge port that is relayed from were
  dropped, so clients got no address with the server on the same subnet
  behind such a port, e.g. in a chain of relay agents
- A request sent directly to a server through the bridge, a renewal or
  one from another relay agent, was also relayed, so the server got it
  twice
- Requests on a routed interface were relayed twice, so the server got
  every DHCPDISCOVER and DHCPREQUEST two times
- Requests were relayed with 42 bytes of trailing garbage after the DHCP
  options
- Replies to clients were sent with trailing garbage, as many bytes as
  the option 82 that was removed from them
- Requests the relay agent did not add option 82 to, e.g., a DHCP
  request without the magic cookie, were relayed with a length of 0
- dhcprelayd exited with status 0 when the configuration file was
  invalid at startup, now it exits with status 1
- An invalid configuration file on SIGHUP stopped the relay agent, now
  it is rejected and the relay agent keeps running with the old one
- With `remote-id-type giaddr` the remote-id was `0.0.0.0`, unless
  `force-server-identity` was also set
- With option 82 enabled, one malformed request from a client crashed
  the relay agent: a request without the end option, shorter than the
  BOOTP header, or with the end option beyond 548 bytes
- With option 82 enabled, a request with a pad option lost the options
  after it
- With two option 82 in a request only the first was removed, so with
  policy `replace` a client could still pick its own circuit-id
- The FDB entry for a client was added for the hardware address in its
  request, which the client could set to any address, e.g. one that is
  not allowed on its port.  Now a request is dropped unless its client
  hardware address is the Ethernet source address of the frame, or the
  port is `trusted`
- A reply for another relay agent, with the broadcast flag set, crashed
  the relay agent
- Replies were relayed from any host, so a host that could reach a
  gateway address could act as DHCP server and add ARP entries on the
  relay agent.  Now only replies from the servers of the interface are
  relayed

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

[UNRELEASED]: https://github.com/kernelkit/dhcprelayd/compare/v2.1...HEAD
[v2.1]: https://github.com/westermo/dhcp-helper/compare/v2.0...v2.1
