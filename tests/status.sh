#!/bin/sh
# Verify the status file: after a client got its address it has the
# counters of the interface and the server, and the client with the
# address it got.  The counters survive a reload, and the file is
# removed when the relay agent stops.

# shellcheck source=/dev/null
. "$(dirname "$0")/lib.sh"

STATUS="$DIR/status.json"

print "Creating world ..."
topo routed

cat <<EOF > "$DIR/relay.conf"
server 20.0.0.2 {}
interface c1 {}
EOF

server
relay

client c1 || { show_logs; FAIL "No lease"; }
addr=$(lease c1)
sleep 2

check()
{
    cat "$STATUS"
    grep -q '"name": "c1", "vid": 0, "requests": 2, "relayed": 2, "dropped": 0, "replies": 2' "$STATUS" ||
	{ show_logs; FAIL "Wrong counters for c1 $1"; }
    grep -q '"address": "20.0.0.2", "port": 67, "requests": 2, "replies": 2' "$STATUS" ||
	{ show_logs; FAIL "Wrong counters for the server $1"; }
    grep -q "\"address\": \"$addr\", \"server\": \"20.0.0.2\"" "$STATUS" ||
	{ show_logs; FAIL "Client without address $addr $1"; }
}

print "Status after a lease ..."
check

print "Status after a reload ..."
kill -HUP "$(cat "$DIR/relay.pid")"
sleep 2
check "after reload"

print "Status file removed on exit ..."
kill "$(cat "$DIR/relay.pid")"
sleep 1
[ ! -e "$STATUS" ] || FAIL "Status file left behind"

OK
