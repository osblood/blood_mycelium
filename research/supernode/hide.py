#!/usr/bin/env python3
"""What hiding the addresses costs in the kernel: nanoseconds for one relay, the best and the middle of 15 rounds. Needs sudo, clang and bpftool.
    research/supernode/hide.py"""
import json, os, re, statistics, subprocess, sys
TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); PIN = "/sys/fs/bpf/test_sn_hide"
if os.geteuid(): 
    os.makedirs(TOP + "/target", exist_ok=True)
    subprocess.run(["clang", "-O2", "-target", "bpf", "-mcpu=v3", "-I/usr/include/%s-linux-gnu" % os.uname().machine, "-c", TOP + "/research/supernode/hide.bpf.c", "-o", TOP + "/target/hide.o"], check=True)
    os.execvp("sudo", ["sudo", "-n", sys.executable, os.path.abspath(__file__)])
NAMES = ["nothing", "now", "addresses_64", "addresses_128", "all_128", "all_chacha20"]
open(TOP + "/target/hide.bin", "wb").write(bytes(128))
def run(*a): return subprocess.run(["bpftool"] + list(a), check=True, capture_output=True, text=True).stdout
run("prog", "loadall", TOP + "/target/hide.o", PIN)
try:
    t = {n: [] for n in NAMES}
    for _ in range(15):
        for n in NAMES:
            o = run("prog", "run", "pinned", PIN + "/" + n, "data_in", TOP + "/target/hide.bin", "repeat", "300000")
            t[n].append(int(re.search(r"duration.*?(\d+)", o).group(1)))
    base = min(t["nothing"])
    for n in NAMES: print("%-14s best %4d ns   middle %4d ns   without the empty run %4d ns" % (n, min(t[n]), statistics.median(t[n]), min(t[n]) - base))
finally:
    for n in NAMES: os.path.exists(PIN + "/" + n) and os.unlink(PIN + "/" + n)
    os.rmdir(PIN)
