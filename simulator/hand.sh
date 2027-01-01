#!/usr/bin/env bash
# The simulator without flows, to work on it: hand.sh new | STEP... | gone. With SIM_FAST=1 as root, and the supernodes use the kernel (XDP).
set -euo pipefail
cd "$(dirname "$0")/.."; N=test_mycelium_sim; P=podman; O=target/simulator; F=${SIM_FAST:-0}
[ "$F" = 1 ] && P="sudo -n docker" && O=target/simulator_fast
for s in "$@"; do case $s in
new) $P rm -f $N > /dev/null 2>&1 || true; mkdir -p target/sim_bin $O
    for f in target/hmycelium_edge target/hmycelium_supernode; do cp $f target/sim_bin/new && mv -f target/sim_bin/new target/sim_bin/$(basename $f); done
    gcc -O2 -Wall -Wextra -pthread simulator/load.c -lm -o target/sim_load && mv -f target/sim_load target/sim_bin/load
    $P run -d --name $N --privileged --network none --init --pids-limit 8000 --device /dev/net/tun -e SIM_FAST=$F -v "$PWD/target/sim_bin:/sim/bin:ro" -v "$PWD/$O:/out" localhost/test_mycelium_sim:1 sleep infinity > /dev/null ;;
gone) $P rm -f $N > /dev/null ;;
*) cp simulator/world.py target/sim_bin/w_new && mv -f target/sim_bin/w_new target/sim_bin/world.py; echo "== $s ($(date +%T))"; timeout 280 $P exec $N python3 /sim/bin/world.py "$s" ;;
esac; done
