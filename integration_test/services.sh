#!/usr/bin/env bash
# The edge and the supernode under the real hero_proc and hero_router, both at the same time: start, a call as JSON, settings that stay, stop, and all away.
# They have their own names here, so it refuses when one of them is in use on this machine. The edge calls nobody: its discovery is off.
set -euo pipefail
cd "$(dirname "$0")/.."
VAR=${PATH_VAR:-$HOME/hero/var}; SOCKETS=${PATH_SOCKETS:-$HOME/hero/var/sockets}/local

one() { # edge|supernode  a setting  its value  the first settings
    what=$1; bin=target/hmycelium_$what; name=mycelium_$what
    fail() { echo "WRONG: $name: $*" >&2; exit 1; }
    code() { local c=0; "$bin" "$@" > /dev/null 2>&1 || c=$?; echo $c; }
    healthy() { for _ in $(seq 50); do [ "$(code --health)" = 0 ] && return; sleep 0.1; done; fail "it does not answer: $("$bin" --logs -n 5)"; }
    [ "$(code --status)" = 3 ] && [ ! -e "$VAR/$name" ] && [ ! -e "$HOME/hero/bin/hmycelium_$what" ] || fail "it is in use here, so this test leaves it alone"
    trap '"$bin" --delete > /dev/null 2>&1 || true; rm -rf "${VAR:?}/$name" "${SOCKETS:?}/$name"' EXIT
    mkdir -p "$VAR/$name"; echo "$4" > "$VAR/$name/settings.json"
    [ "$(code --nonsense)" = 2 ] || fail "a wrong command is not 2"
    # `status` gives 1 here: it has no supernodes, and says so.
    "$bin" --start > /dev/null || fail "no start"
    healthy; [ "$(code --status)" = 0 ] || fail "--status of a running service is not 0"
    [ "$(code nonsense)" = 2 ] || fail "a wrong command to a running service is not 2"
    key=$( ("$bin" status || true) | sed -n 's/^key  *//p'); [ ${#key} = 128 ] || fail "no key"
    answer=$(curl -s -m 10 --unix-socket "$SOCKETS/hero_router/rpc.sock" "http://x/local/$name/api/$what/rpc" -H 'content-type: application/json' \
        -d '{"jsonrpc":"2.0","id":1,"method":"status_get","params":{}}')
    [[ $answer == *"$key"* ]] || fail "through hero_router: $answer"
    "$bin" set "$2" "$3" > /dev/null || true
    "$bin" --restart > /dev/null; healthy
    "$bin" settings | grep "^$2  *$3$" > /dev/null || fail "the setting is gone after a restart"
    ("$bin" status || true) | grep "$key" > /dev/null || fail "it has another key after a restart"
    "$bin" --stop > /dev/null; [ ! -e "$SOCKETS/$name/rpc_bin.sock" ] || fail "a stopped server left its socket"
    [ "$(code --status)" = 3 ] || fail "--status of a stopped service is not 3"
    echo "good: $name"
}
(one edge port 9668 '{"on":true,"discovery":false,"allow_all":true}') & a=$!
(one supernode port 9669 '{"on":true,"port":9667}') & b=$!
bad=0; wait $a || bad=1; wait $b || bad=1; exit $bad
