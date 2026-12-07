#!/bin/sh
# Verify the option 82 policy for requests from a client that already
# carry option 82, here circuit-id "old":
#
#  - replace: our option 82 replaces the client's, circuit-id "c1",
#             also when the client sends two option 82
#  - keep:    the client's option 82 is forwarded, circuit-id "old"
#  - drop:    the request is not relayed
#
# The policy also applies on an interface that does not add option 82,
# where replace leaves the request without option 82.
#
# The server has one static address per circuit-id, and a pool.

# shellcheck source=/dev/null
. "$(dirname "$0")/lib.sh"

check_dep python3

# Sub-option 1, circuit-id, length 3, "old"
SUB=01036f6c64
OPT82="0x52:$SUB"
# DISCOVER with that option 82 two times, see send.py
TWICE="3501015205${SUB}5205${SUB}ff"

print "Creating world ..."
topo routed

config()
{
    cat <<-EOF > "$DIR/relay.conf"
	server 20.0.0.2 {}
	option82 {
	    policy = $1
	}
	interface c1 { $2 }
	EOF
}

config replace
server --dhcp-circuitid=set:new,c1 --dhcp-circuitid=set:old,old	\
       --dhcp-host=tag:new,*:*:*:*:*:*,10.0.0.42			\
       --dhcp-host=tag:old,*:*:*:*:*:*,10.0.0.43
relay

print "Policy replace ..."
client c1 -x "$OPT82" || { show_logs; FAIL "No lease with policy replace"; }
echo "c1 got $(lease c1), expected 10.0.0.42"
[ "$(lease c1)" = "10.0.0.42" ] || { show_logs; FAIL; }

print "Policy replace, two option 82 ..."
new=$(server_count "tags: .*new")
old=$(server_count "tags: .*old")
send c1 255.255.255.255 1 opts=$TWICE
new=$(($(server_count "tags: .*new") - new))
old=$(($(server_count "tags: .*old") - old))
echo "Server got $new requests with circuit-id c1 and $old with old, expected 1 and 0"
if [ "$new" -ne 1 ] || [ "$old" -ne 0 ]; then show_logs; FAIL; fi

print "Policy keep ..."
reload config keep
client c1 -x "$OPT82" || { show_logs; FAIL "No lease with policy keep"; }
echo "c1 got $(lease c1), expected 10.0.0.43"
[ "$(lease c1)" = "10.0.0.43" ] || { show_logs; FAIL; }

print "Policy replace, interface without option 82 ..."
reload config replace "option82 = false"
client c1 -x "$OPT82" || { show_logs; FAIL "No lease without option 82"; }
echo "c1 got $(lease c1), expected an address from the pool"
case "$(lease c1)" in
    10.0.0.1[0-5][0-9]) ;;
    *) show_logs; FAIL ;;
esac

print "Policy drop ..."
reload config drop
before=$(server_count "DHCPDISCOVER(")
if client c1 -x "$OPT82"; then
    show_logs
    FAIL "Got lease $(lease c1) with policy drop"
fi
after=$(server_count "DHCPDISCOVER(")
echo "Server got $((after - before)) DISCOVER with policy drop, expected 0"
[ "$after" -eq "$before" ] || { show_logs; FAIL; }
grep -q "Dropping DISCOVER .* on c1: has option 82" "$DIR/relay.log" || { show_logs; FAIL "Drop not logged"; }

print "Policy drop, interface without option 82 ..."
reload config drop "option82 = false"
before=$(server_count "DHCPDISCOVER(")
if client c1 -x "$OPT82"; then
    show_logs
    FAIL "Got lease $(lease c1) with policy drop"
fi
after=$(server_count "DHCPDISCOVER(")
echo "Server got $((after - before)) DISCOVER with policy drop, expected 0"
[ "$after" -eq "$before" ] || { show_logs; FAIL; }

OK
