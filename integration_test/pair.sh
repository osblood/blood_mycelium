#!/usr/bin/env bash
# Nodes of root and of this user on this machine, as real services under the hero_proc of each: links, ways over a third
# node, the network interface, errors, messages, the node of Mycelium that runs here, and how fast it all goes.
#   pair.sh PROGRAM [SECONDS for each speed test]
# Needs sudo. The live nodes go on, and so does their interface: these nodes have names of their own, and each interface is
# put in a network namespace, so that packets do go over the nodes: inside one machine the kernel would keep them for itself.
set -euo pipefail
BIN=$1 SECS=${2:-3} HERE=$(cd "$(dirname "$0")" && pwd)
# root: a; this user: b, and c, which has no interface.
declare -A NAME=([a]=test_blood_mycelium_a [b]=test_blood_mycelium_b [c]=test_blood_mycelium_c) PORT=([a]=19651 [b]=19652 [c]=19653) DEV=([a]=testmyc_a [b]=testmyc_b)
declare -A KEY IP
ME=$(id -un)
home() { if [ "$1" = a ]; then echo /root; else echo "$HOME"; fi; }
as() { local w=$1; shift; if [ "$w" = a ]; then sudo -n env HOME=/root USER=root PATH=/root/hero/bin:/usr/bin:/bin "$@"; else "$@"; fi; }
node() { local w=$1; shift; as "$w" env BLOOD_MYCELIUM_TEST_NAME="${NAME[$w]}" "$BIN" "$@"; }
inside() { local w=$1; shift; sudo -n ip netns exec "${DEV[$w]}" "$@"; }
fail() { echo "WRONG: $*" >&2; for w in a b c; do echo "-- $w"; as $w hero_proc -q service logs "${NAME[$w]}" 2>/dev/null | tail -5; node $w status; node $w peers; node $w routes; done >&2 2>&1 || true; exit 1; }
ok() { echo "ok    $*"; }
# until SECONDS COMMAND...: tries until it works
until_ok() { local n=$(($1 * 5)); shift; for _ in $(seq "$n"); do "$@" > /dev/null 2>&1 && return 0; sleep 0.2; done; return 1; }
clean() {
    for w in a b c; do as $w hero_proc -q service stop "${NAME[$w]}"; as $w hero_proc -q service remove "${NAME[$w]}"; done > /dev/null 2>&1 || true
    for w in a b; do sudo -n ip netns del "${DEV[$w]}"; done 2> /dev/null || true
    sudo -n "$BIN" interface remove "${DEV[b]}" 2> /dev/null || true
    for w in a b c; do as $w rm -rf "$(home $w)/hero/var/${NAME[$w]}"; done
}
trap clean EXIT
clean

settings() { # WHO INTERFACE PEERS
    echo "{\"on\":true,\"port\":${PORT[$1]},\"peers\":[$3],\"discovery\":false,\"interface\":\"$2\",\"net\":\"400::/7\",\"topics\":[]}"
}
# One line of the status, which ends with 1 as long as anything is wrong.
field() { { node "$1" status || true; } | awk -v f="$2" '$1 == f {print $2}'; }
says() { { node "$1" status || true; } | grep -q "$2"; }
to() { echo "\"tcp://127.0.0.1:${PORT[$1]}\""; }
start() { # WHO SETTINGS
    local w=$1 dir; dir=$(home "$w")/hero/var/${NAME[$w]}
    as "$w" mkdir -p "$dir"
    echo "$2" | as "$w" tee "$dir/settings.json" > /dev/null
    as "$w" hero_proc -q service add "${NAME[$w]}" --description "test of blood_mycelium" > /dev/null
    as "$w" hero_proc -q service add-job "${NAME[$w]}" server --exec "exec env BLOOD_MYCELIUM_TEST_NAME=${NAME[$w]} $BIN --server" --restart on-failure --restart-delay 500 > /dev/null
    as "$w" hero_proc -q service start "${NAME[$w]}" > /dev/null
    until_ok 10 node "$w" --health || fail "$w does not start"
    KEY[$w]=$(field "$w" key) IP[$w]=$(field "$w" address)
}
# Puts the interface of a node in a namespace of its own. The address goes when it moves, so it is given again.
apart() {
    sudo -n ip netns add "${DEV[$1]}" 2> /dev/null || true
    sudo -n ip link set "${DEV[$1]}" netns "${DEV[$1]}"
    inside "$1" ip link set lo up; inside "$1" ip link set "${DEV[$1]}" up
    inside "$1" ip -6 addr add "${IP[$1]}/64" dev "${DEV[$1]}"; inside "$1" ip -6 route add 400::/7 dev "${DEV[$1]}"
}
pings() { inside "$1" ping -6 -n -q -c "${3:-3}" -i 0.05 -W 2 "${@:4}" "${IP[$2]}"; }

live=$(ip -6 route show 400::/7)
start a "$(settings a "${DEV[a]}" "$(to b)")"
start b "$(settings b "${DEV[b]}" "")"
start c "$(settings c "" "")"
[ "$(as a stat -c %a "/root/hero/var/${NAME[a]}/secret.key")$(stat -c %a "$HOME/hero/var/${NAME[b]}/secret.key")" = 600600 ] || fail "others can read a secret key"
until_ok 10 node a ping "${KEY[b]}" || fail "root does not reach $ME"
until_ok 10 node b ping "${IP[a]}" || fail "$ME does not reach root"
ok "root and $ME are linked, and reach each other by key and by address"

# The node of a user may not make an interface; root makes it one.
says b "only root may" || fail "b does not say why it has no interface"
sudo -n "$BIN" interface make "${DEV[b]}" "$ME" "${IP[b]}" -
until_ok 10 node b status || fail "b does not take the interface that root made"
node a status > /dev/null || fail "the interface of root is not up"
[ -z "$live" ] || says a "already, so only our own net" || fail "a does not say that another interface has 400::/7"
[ "$(ip -6 route show 400::/7)" = "$live" ] || fail "the live route was changed"
ok "interfaces: root makes its own, $ME takes the one made for it, and the live route is as it was"
apart a; apart b
until_ok 10 pings a b 1 || fail "no ping from root to $ME"
pings b a 20 | grep -q ' 0% packet loss' || fail "pings from $ME to root are lost"
pings a b 5 -s 1352 -M do | grep -q ' 0% packet loss' || fail "packets of 1400 bytes do not go"
pings a b 5 -s 8000 | grep -q ' 0% packet loss' || fail "large packets, in parts, do not go"
ok "ping6 both ways, 1400 bytes whole, 8000 in parts"

far=$(inside a ping -6 -n -c 1 -W 2 2001:db8::1 2>&1 || true); grep -qi 'unreachable' <<< "$far" || fail "no error for an address outside: $far"
# A node that nobody knows is looked for during 15 seconds. The rest goes on in the meantime.
inside a ping -6 -n -c 1 -W 25 4aa:1:2:3::4 > "$HERE/../target/nobody" 2>&1 & nobody=$!
ok "the machine is told that an address outside cannot be reached"

# Over c only: a and b do not know each other's port any more.
node b link "tcp://127.0.0.1:${PORT[c]}"; node a unlink "tcp://127.0.0.1:${PORT[b]}"; node a link "tcp://127.0.0.1:${PORT[c]}"
{ node a status || true; } | grep -q "is up" || fail "the interface went with a change of peers"
until_ok 20 pings a b 1 || fail "no way over a third node"
node a routes | grep "${KEY[b]}" | grep -q "^\*.*:${PORT[c]}" || fail "it does not go over c"
passed=$(node c traffic | sed -n 's/.*passed on \([0-9]*\).*/\1/p'); [ "$passed" -gt 0 ] || fail "c passed nothing on"
trace=$(inside a python3 -I "$HERE/hops.py" "${IP[b]}")
[ "$trace" = "${IP[a]} ${IP[c]} ${IP[b]}" ] || fail "traceroute: $trace, and not a c b"
ok "over a third node, that says so in a traceroute"

# Messages, both ways, over c.
node a send "${KEY[b]}" test_topic "a question" 10 > "$HERE/../target/answer" & asked=$!
node b receive test_topic 10 > "$HERE/../target/got"; read -r id from < "$HERE/../target/got"
[ "$from" = "${KEY[a]}" ] && grep -q "a question" "$HERE/../target/got" || fail "another message came: $(cat "$HERE/../target/got")"
node b reply "$id" "$from" "an answer"; wait "$asked" || fail "no answer came"
[ "$(cat "$HERE/../target/answer")" = "an answer" ] || fail "another answer: $(cat "$HERE/../target/answer")"
node a ping "${KEY[b]}" 16777216 > /dev/null || fail "16 MiB do not come back"
ok "messages with answers, and 16 MiB there and back"

# The live node of Mycelium on this machine, in Rust.
if theirs=$(ip -6 -o addr show dev mycelium 2> /dev/null | grep -oE '4[0-9a-f:]+/[0-9]+|5[0-9a-f:]+/[0-9]+' | head -1) && [ -n "$theirs" ]; then
    node a link tcp://127.0.0.1:9651
    until_ok 20 inside a ping -6 -n -c 1 -W 1 "${theirs%/*}" || fail "the node of Mycelium does not answer"
    node a unlink tcp://127.0.0.1:9651
    ok "the node of Mycelium that runs here answers"
else echo "left out: no node of Mycelium runs here"; fi

node a link "tcp://127.0.0.1:${PORT[b]}"; node a unlink "tcp://127.0.0.1:${PORT[c]}"; node b unlink "tcp://127.0.0.1:${PORT[c]}"
wait $nobody || true
grep -qi 'unreachable\|No route' "$HERE/../target/nobody" || fail "no error for a node that is not there: $(cat "$HERE/../target/nobody")"
ok "the machine is told that nobody knows a node"

# Over QUIC: the same link, a new start of the other node, and a bad line with strangers on it.
over_quic() { node a routes | grep "${KEY[b]}" | grep -q "^\*.*quic://127.0.0.1:$1"; }
node a link "quic://127.0.0.1:${PORT[b]}"; node a unlink "tcp://127.0.0.1:${PORT[b]}"
until_ok 20 over_quic "${PORT[b]}" || fail "no link over QUIC"
until_ok 5 pings a b 3 || fail "nothing comes over QUIC"
pings b a 3 -s 1352 > /dev/null || fail "large packets do not come over QUIC"
node a ping "${KEY[b]}" 16777216 > /dev/null || fail "16 MiB do not come back over QUIC"
node a link "quic://127.0.0.1:${PORT[c]}"
until_ok 20 node a ping "${KEY[c]}" 64 || fail "no link over QUIC to c"
kill -9 "$(pgrep -f "^$BIN --server" | while read -r p; do grep -qz "TEST_NAME=${NAME[c]}\$" "/proc/$p/environ" 2> /dev/null && echo "$p"; done)"; begun=$(date +%s%N)
until_ok 12 node c --health || fail "c does not come back"
until_ok 12 node a ping "${KEY[c]}" 64 || fail "the link over QUIC does not come back after a new start"
ok "over QUIC, and back $((($(date +%s%N) - begun) / 1000000)) ms after the other node was killed"
node a unlink "quic://127.0.0.1:${PORT[c]}"
python3 -I "$HERE/bad_line.py" 19654 "${PORT[b]}" 20 > "$HERE/../target/bad_line" & line=$!
node a link "quic://127.0.0.1:19654"; node a unlink "quic://127.0.0.1:${PORT[b]}"
until_ok 15 over_quic 19654 || fail "no link over a bad line"
for size in 64 100000 3000000; do node a ping "${KEY[b]}" $size > /dev/null || fail "$size bytes do not come back over a bad line"; done
wait $line
until_ok 5 node b --health || fail "it does not live through a bad line"
ok "over a bad line: $(cat "$HERE/../target/bad_line")"
node a link "tcp://127.0.0.1:${PORT[b]}"; node a unlink "quic://127.0.0.1:19654"
# The bad line is gone without a word, so b finds that out after 15 seconds.
sleep 16; until_ok 20 node b ping "${KEY[a]}" 64 || fail "no way after the bad line"

echo "speed, linked directly:"
ready() { node a routes | grep "${KEY[b]}" | grep -q "^\*.*:${PORT[b]}"; }
until_ok 20 ready || fail "no direct way again"
echo "  message of 64 bytes there and back: $(for _ in $(seq 15); do node a ping "${KEY[b]}" 64; done | awk '{print $(NF-1)}' | sort -n | sed -n 8p) ms (median of 15)"
echo "  message of 16 MiB there and back: $(node a ping "${KEY[b]}" 16777216 | awk '{print $(NF-1)}') ms"
for way in "a b" "b a"; do
    set -- $way
    inside "$1" python3 -I "$HERE/flow.py" take "$SECS" > "$HERE/../target/flow" & taker=$!
    inside "$2" python3 -I "$HERE/flow.py" give "$SECS" "${IP[$1]}"
    wait $taker; echo "  TCP over the interface, $2 to $1: $(cat "$HERE/../target/flow")"
done
echo "  ping6: $(pings a b 100 | tail -1)"
# After a restart. Its interface is in the namespace, where the new program does not see it: this is about links and messages.
as b hero_proc -q service restart "${NAME[b]}" > /dev/null
until_ok 10 node b --health || fail "b does not come back"
[ "$(field b key)" = "${KEY[b]}" ] || fail "b has another key after a restart"
until_ok 20 node a ping "${KEY[b]}" || fail "no way after a restart of b"
ok "after a restart: the same key, and a way again"

echo "all good"
