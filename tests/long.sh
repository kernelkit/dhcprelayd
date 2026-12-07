#!/bin/sh
# Verify a circuit-id and remote-id that together fill option 82, 126
# and 125 bytes.  The server hands out a static address only to
# requests with both.

# shellcheck source=/dev/null
. "$(dirname "$0")/lib.sh"

print "Creating world ..."
topo routed

cid=$(printf '%0126d' 1)
rid=$(printf '%0125d' 2)

cat <<EOF > "$DIR/relay.conf"
server 20.0.0.2 {}
option82 {
    remote-id = $rid
}
interface c1 {
    port c1 {
        circuit-id = $cid
    }
}
EOF

server --dhcp-circuitid=set:port,"$cid" --dhcp-remoteid=set:agent,"$rid"	\
       --dhcp-host=tag:port,tag:agent,*:*:*:*:*:*,10.0.0.42
relay

client c1 || { show_logs; FAIL "No lease"; }

print "Analyzing ..."
addr=$(lease c1)
echo "c1 got $addr, expected 10.0.0.42"
[ "$addr" = "10.0.0.42" ] || { show_logs; FAIL; }

OK
