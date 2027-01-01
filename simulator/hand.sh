#!/usr/bin/env bash
# The simulator without flows, to work on it: hand.sh new | STEP... | gone
set -euo pipefail
cd "$(dirname "$0")/.."; N=test_mycelium_sim
for s in "$@"; do case $s in
new) podman rm -f -i -t 0 $N > /dev/null; mkdir -p target/sim_bin target/simulator; cp target/hmycelium_edge target/hmycelium_supernode target/sim_bin/
    gcc -O2 -Wall -Wextra -pthread simulator/load.c -lm -o target/sim_bin/load
    podman run -d --name $N --privileged --network none --init --pids-limit 8000 --device /dev/net/tun -v "$PWD/target/sim_bin:/sim/bin:ro" -v "$PWD/target/simulator:/out" localhost/test_mycelium_sim:1 sleep infinity > /dev/null ;;
gone) podman rm -f -i -t 0 $N > /dev/null ;;
*) cp simulator/world.py target/sim_bin/; echo "== $s ($(date +%T))"; timeout 200 podman exec $N python3 /sim/bin/world.py "$s" ;;
esac; done
