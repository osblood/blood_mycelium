#!/usr/bin/env bash
# Edge a, supernode 1, supernode 2 and edge b, each in a network namespace of its own on this machine, joined by veth cables.
# Measures the relay in the kernel (XDP), the same relay as an ordinary program, and plain routing, and removes it all.
#   lab.sh [SECONDS for each speed test] [all, or only: time, net, xdp]
# Needs sudo, clang, gcc, bpftool, ethtool. Touches no interface, address or rule of the machine itself.
set -euo pipefail
cd "$(dirname "$0")"; OUT=$(realpath ../..)/target/research SECS=${1:-3} PART=${2:-all}; mkdir -p "$OUT"
[ "$(id -u)" = 0 ] || { clang -O2 -g -target bpf -mcpu=v3 -I/usr/include/x86_64-linux-gnu -c lane.bpf.c -o "$OUT/lane.o"; gcc -O2 -march=native -pthread -w lab.c -o "$OUT/lab"; exec sudo -n "$PWD/lab.sh" "$SECS" "$PART"; }
LAB=$OUT/lab P=/sys/fs/bpf/test_sn PINGS=20000
declare -A NS=([a]=test_sn_a [1]=test_sn_1 [2]=test_sn_2 [b]=test_sn_b)
# The ends of the cables: who has it, its address, the processor core that does its work.
ENDS=(sn_a1 sn_1a sn_12 sn_21 sn_2b sn_b2)
declare -A WHO=([sn_a1]=a [sn_1a]=1 [sn_12]=1 [sn_21]=2 [sn_2b]=2 [sn_b2]=b) IP=([sn_a1]=10.97.1.1 [sn_1a]=10.97.1.2 [sn_12]=10.97.2.1 [sn_21]=10.97.2.2 [sn_2b]=10.97.3.1 [sn_b2]=10.97.3.2) CORE=([sn_a1]=8 [sn_1a]=2 [sn_12]=10 [sn_21]=4 [sn_2b]=12 [sn_b2]=6)
# In the network of one of them. sys_ also sees its /sys, but then not the programs pinned in /sys/fs/bpf.
in_() { local w=$1; shift; nsenter --net="/run/netns/${NS[$w]}" "$@"; }
sys_() { local w=$1; shift; ip netns exec "${NS[$w]}" "$@"; }
clean() { pkill -f "^$LAB (echo|relay|send) " || true; wait 2> /dev/null || true; for w in a 1 2 b; do ip netns del "${NS[$w]}" 2> /dev/null || true; done; rm -rf "$P"; }
trap clean EXIT; clean
for w in a 1 2 b; do ip netns add "${NS[$w]}"; done
for c in "sn_a1 sn_1a" "sn_12 sn_21" "sn_2b sn_b2"; do read -r l r <<< "$c"; ip link add name "$l" netns "${NS[${WHO[$l]}]}" type veth peer name "$r" netns "${NS[${WHO[$r]}]}"; done
for e in "${ENDS[@]}"; do w=${WHO[$e]}; in_ $w ip addr add "${IP[$e]}/30" dev $e; in_ $w ethtool -K $e tx off tso off gso off gro on > /dev/null 2>&1 || true; in_ $w ip link set $e up; done
for w in 1 2; do in_ $w sysctl -qw net.ipv4.ip_forward=1; done
in_ a ip route add default via 10.97.1.2; in_ 1 ip route add 10.97.3.0/30 via 10.97.2.2; in_ 2 ip route add 10.97.1.0/30 via 10.97.2.1; in_ b ip route add default via 10.97.3.1
# The relay does not ask who has an address: that is for the program beside it. Here it is set.
for c in "sn_a1 sn_1a" "sn_12 sn_21" "sn_2b sn_b2"; do read -r l r <<< "$c"; for x in "$l $r" "$r $l"; do read -r e o <<< "$x"; in_ "${WHO[$e]}" ip neigh replace "${IP[$o]}" lladdr "$(ip netns exec "${NS[${WHO[$o]}]}" cat "/sys/class/net/$o/address")" dev "$e" nud permanent; done; done
in_ a ping -qc2 -W2 10.97.3.2 > /dev/null || { echo "the cables do not work"; exit 1; }
mac() { sys_ "${WHO[$1]}" cat "/sys/class/net/$1/address"; }
idx() { sys_ "${WHO[$1]}" cat "/sys/class/net/$1/ifindex"; }
for w in a 1 2 b; do mkdir -p $P/$w/p $P/$w/m; bpftool prog loadall "$OUT/lane.o" $P/$w/p pinmaps $P/$w/m; done
hook() { local w=${WHO[$1]}; in_ $w ip link set dev "$1" xdpdrv off; in_ $w ip link set dev "$1" xdpdrv pinned "$P/$w/p/$2"; }
hooks() { hook sn_a1 pass; for e in sn_1a sn_12 sn_21 sn_2b; do hook $e "$1"; done; hook sn_b2 "$2"; }
# Each end works on a core of its own, as separate machines would, or not.
cores() { local e; for e in "${ENDS[@]}"; do sys_ "${WHO[$e]}" sh -c "echo $1 > /sys/class/net/$e/threaded"; done; sleep 0.2; [ "$1" = 0 ] || for e in "${ENDS[@]}"; do for p in $(pgrep "^napi/$e-"); do taskset -cp "${CORE[$e]}" "$p" > /dev/null; done; done; }
tables() { # TAGS RANGES, and to whom the sender sends
    "$LAB" fill $P/1/m 1 0 "$1" "$2" 10.97.2.1 10.97.2.2 10.97.1.1 0.0.0.0 > "$OUT/fill.txt"
    "$LAB" fill $P/2/m 2 1 "$1" "$2" 10.97.2.2 10.97.2.1 10.97.3.2 0.0.0.0 > /dev/null
    SMAC=$(mac sn_a1) DMAC=$(mac sn_1a) "$LAB" fill $P/a/m 0 0 "$1" "$2" 10.97.1.1 10.97.1.2 10.97.1.1 "$3" > /dev/null
}
sunk() { "$LAB" count $P/b/m | awk '{print $6}'; }
# Microseconds of work of all cores together since the start of the machine.
work() { awk -v hz="$(getconf CLK_TCK)" '/^cpu / {printf "%.0f\n", ($2+$3+$4+$7+$8) / hz * 1000000}' /proc/stat; }
speed() { # NAME SIZE: how many arrive, and the work of the whole machine for each, without what it did before
    local a b s w0 w1 rest; w0=$(work); sleep 1; rest=$(($(work) - w0))
    in_ a taskset -c 0 "$LAB" send $P/a/p "$(idx sn_a1)" $((SECS + 2)) "$2" & s=$!; sleep 1
    a=$(sunk) w0=$(work); sleep "$SECS"; b=$(sunk) w1=$(work); wait $s
    echo "$1: packets of $2 bytes that arrive each second: $(((b - a) / SECS)); work for one, all four machines: $(((w1 - w0 - rest * SECS) * 1000 / (b - a + 1))) ns"
}
relayed() { echo "supernode 1: $("$LAB" count $P/1/m), 2: $("$LAB" count $P/2/m) (relayed, not ours, bad tag, no edge, no route)"; }
pings() { echo -n "$1: "; in_ a taskset -c 0 "$LAB" ping 10.97.1.1 "$2" $PINGS 1 || { relayed; exit 1; }; }

echo "== tables in the kernel"; tables 1 2 10.97.1.2; cat "$OUT/fill.txt"; bpftool map show pinned $P/1/m/where | grep -o 'memlock [0-9]*B'
echo "== one packet on one core, without the network card"; hooks pass pass
[ "$PART" = net ] || [ "$PART" = xdp ] || for s in "0 0 table of the kernel, no tag" "1 0 table of the kernel, tag" "0 2 own table, no tag" "1 2 own table, tag" "0 1 range, no tag" "1 1 range, tag"; do read -r t r name <<< "$s"; tables $t $r 10.97.1.2
    SMAC=$(mac sn_a1) DMAC=$(mac sn_1a) "$LAB" fill $P/1/m 1 0 $t $r 10.97.1.1 10.97.2.2 10.97.1.1 10.97.1.2 > /dev/null
    m=$(in_ 1 taskset -c 2 "$LAB" time $P/1/p time_make "$(idx sn_1a)"); b=$(in_ 1 taskset -c 2 "$LAB" time $P/1/p time_both "$(idx sn_1a)")
    echo "$name: made in ${m% *} ns, made and relayed in ${b% *} ns (answer ${b#* }, 4 is good): relay $((${b% *} - ${m% *})) ns"; done
[ "$PART" != time ] || exit 0
in_ b taskset -c 6 "$LAB" echo 0.0.0.0 1 & sleep 0.3

echo "== in the kernel (XDP)"; tables 1 2 10.97.1.2; hooks relay pass; pings XDP 10.97.1.2
hooks relay sink; cores 1; speed "XDP, a core for each" 110; speed "XDP, a core for each" 1400; cores 0
speed "XDP, sender, both relays and receiver on one core together" 110
relayed
[ "$PART" != xdp ] || exit 0
echo "== plain routing by the kernel, no table and no tag"; hooks pass pass; tables 1 2 10.97.3.2; pings routing 10.97.3.2
hooks pass sink; cores 1; speed routing 110; speed routing 1400; cores 0
echo "== an ordinary program"; hooks pass pass; tables 1 2 10.97.1.2
in_ 1 taskset -c 3 "$LAB" relay 1 0 1 0.0.0.0 10.97.2.2 10.97.1.1 & in_ 2 taskset -c 5 "$LAB" relay 2 1 1 0.0.0.0 10.97.2.1 10.97.3.2 & sleep 0.5
pings program 10.97.1.2; hooks pass sink; cores 1; speed program 110; speed program 1400
