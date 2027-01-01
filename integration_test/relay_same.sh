#!/usr/bin/env bash
# The relay in the kernel against the one in Blood: 200,000 packets, right and wrong ones, while the tables change; and a million
# homes in the kernel. In a network of its own with one route, as otherwise the kernel has nowhere to send. Needs sudo and target/trial.
set -euo pipefail
cd "$(dirname "$0")/.."
N=test_sn_same; trap 'sudo -n ip netns del $N 2> /dev/null || true' EXIT
sudo -n ip netns del $N 2> /dev/null || true
sudo -n ip netns add $N; in_() { sudo -n ip netns exec $N "$@"; }
in_ ip link add wan index 2 type veth peer name far index 3
in_ ip addr add 192.168.77.1/24 dev wan; in_ ip link set wan up; in_ ip link set far up; in_ sysctl -qw net.ipv4.ip_forward=1
in_ ip neigh replace 192.168.77.2 lladdr 02:00:00:00:00:09 dev wan nud permanent; in_ ip route add 10.0.0.0/8 via 192.168.77.2
in_ target/trial same "${1:-200000}" & in_ target/trial table & wait %1; wait %2
