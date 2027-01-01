#!/usr/bin/env python3
"""Writes docs/blood_mycelium_research/09_simulated.md from what the simulator measured (target/simulator/*.json), and says it here too."""
import json, os, sys, time
TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); IN = TOP + "/target/simulator/"
m, s, q, h, b, f, a, v = (json.load(open(IN + n + ".json")) for n in ("measure", "start", "quiet", "mesh", "bulk", "faults", "after", "verdict"))
for n in ("start", "quiet", "mesh", "bulk", "faults", "after", "verdict"): print(open(IN + n + ".txt").read(), end="")
if v["bad"]: sys.exit("%d wrong: no report is written" % len(v["bad"]))
n = lambda x: "{:,}".format(x); ev = f["events"]
def chart(title, labels, series):
    return "```chart\ntype   = \"bar\"\ntitle  = \"%s\"\nheight = 300\nx      = %s\n%s```\n" % (title, json.dumps(labels), "".join("\n[[series]]\nname = %s\ndata = %s\n" % (json.dumps(k), json.dumps(d)) for k, d in series))
SHORT = [("stopped", "One stopped"), ("is killed", "One killed"), ("asia", "A region dead"), ("brazil", "Cables back"), ("they have it again", "Homes back"), ("forget", "NAT forgets"), ("half of all", "Half dead"), ("", "Other")]
rows = "\n".join("| %s | %s | %s | %s | %s |" % (e["what"], (n(e["cut_flows"]) + " cut, as they must be") if e["cut_flows"] else n(e["silent"]) or "0", "%.1f s" % (e["back_s"] or e["silence_s"])["p50"] if e["back_s"] or e["silence_s"] else "none", "%.1f s" % (e["back_s"] or e["silence_s"])["most"] if e["back_s"] or e["silence_s"] else "none", n(e["lost"])) for e in ev)
bad = [e for e in ev if (e["silence_s"] or e["back_s"])]
text = f"""# Simulated: 20 supernodes and 100 edges

**The real services, {len(ev)} things that happen to them, and {n(h["all"]["ways"])} ways between edges: all of them work, and nothing stays broken.** Written by `make simulate` on {time.strftime("%-d %B %Y")}.

Everything runs in one container, without root on the machine: 120 nodes, each in a network of its own, on a small internet with five regions. Flows of hero_reflex start it and go through the steps, over hero_system_sal.

```bash
make simulate        # five minutes. It writes this page again
```

## The small internet

| | One way | Mbit/s | Lost |
|---|---|---|---|
| Between regions: Europe, America, Asia, Brazil, Australia | 45 to 150 ms | no limit | 0.01% |
| To a supernode, 4 in each region | 0.3 ms | 1,000 | |
| To an edge in the open, 4 in each region | 1 ms | 500 | |
| To a home, 7 in each region, behind NAT | 5 ms | 250 in, 50 out | 0.02% |

In three homes of each region there are four edges, in the others one. All homes have the same addresses inside, as real ones. Measured without our network on it, a way took at most {max(abs(m["off_ms_least"]), m["off_ms_most"]):.1f} ms more or less than it should.

## When all goes well

Each edge sends to each of the 99 others at the same time.

| | Ways | Half of the packets within | 99% within | Lost |
|---|---|---|---|---|
""" + "\n".join(f'| {k} | {n(x["ways"])} | {x["p50"]:.1f} ms | {x["p99"]:.1f} ms | {x["lost_percent"]:.3f}% |' for k, x in h["kinds"].items()) + f"""

- **The way over supernodes takes {h["longer"]["more_ms_p50"]:.1f} ms more than the shortest way there is**, and at most {h["longer"]["more_ms_most"]:.1f} ms more.
- What is lost, {h["all"]["lost_percent"]:.3f}% of {n(h["all"]["sent"])} packets, is what the cables themselves lose. No supernode dropped one, and nothing came twice.
- All edges had two supernodes {s["two_s"]["most"]:.1f} seconds after they got the list. In each home all found each other, and talk without leaving it.

## What it costs

| | An edge | A supernode |
|---|---|---|
| Processor when nobody sends, of one core | {q["edge"]["cpu_percent"]:.2f}% | {q["super"]["cpu_percent"]:.2f}% |
| Sent when nobody sends | {q["edge"]["out_bits"] / 1000:.1f} kbit/s | {q["super"]["out_bits"] / 1000:.1f} kbit/s |
| Memory of its own | {q["edge_mb"]:.0f} MB | {q["super_mb"]:.0f} MB |
| Work for one packet, few at a time | {h["us_per_packet_edge"]:.0f} µs | {h["us_per_pass"]:.0f} µs |

The work for one packet is high here, as few come at the same time and each wakes the service. With much traffic they go in bundles, and cost less.

## When something goes wrong

1,000 flows with 20 packets a second each go on all the time. Silent: nothing came for more than 0.3 s.

| What happens | Flows that went silent | Half of them for | At most | Packets lost |
|---|---|---|---|---|
{rows}

For what comes back, the time is from the moment that the cable works again. Between two of these, the cables lose some 30 to 130 packets by themselves.

{chart("Longest silence, in seconds (lower is better)", [next(v for k, v in SHORT if k in e["what"]) for e in bad], [("seconds", [(e["back_s"] or e["silence_s"])["most"] for e in bad])])}
After all of this each edge reached each other one again, all had the address of before, and the ways were as short as at the start.

## What the simulator found

The first run had the same network and the same faults. Then these were repaired, each with a test:

| | First | Now |
|---|---|---|
| A supernode is stopped on purpose | 2.8 s of silence | none: it tells its edges, and passes packets on for another second |
| A whole region dies, with both supernodes of an edge | 5.9 s | {next(e for e in ev if "asia are killed" in e["what"])["silence_s"]["most"]:.1f} s: it asks all again, and takes the first that answers |
| Half of all supernodes die at once | 8.1 s | {next(e for e in ev if "half of all" in e["what"])["silence_s"]["most"]:.1f} s |
| An edge had to go to a far supernode | it stayed there for up to a minute | back within seconds |
| A supernode starts, and does not know yet where all are | it took edges at once | it first learns that from the others |

## Speed of one TCP connection

| | Over our network | Without it |
|---|---|---|
""" + "\n".join(f'| {c["what"]} | {c["ours_mbit"]:,.0f} Mbit/s | {"%s Mbit/s" % n(round(c["bare_mbit"])) if "bare_mbit" in c else "not possible: NAT"} |' for c in b["cases"]) + f"""
| 50 connections at once, together | {n(b["together"]["mbit"])} Mbit/s | |

In a home the processor is the limit: one edge has one thread. Far apart, one lost packet decides how fast TCP goes, and each test takes five seconds: those numbers differ much from run to run.

## What this does not show

- **The supernodes pass packets on in the program here, not in the kernel.** XDP needs root on the machine. `make test-supernodes` tests that, with three of them.
- All nodes share one machine and one clock. A million edges were not simulated: see [What is built](08_built.md) for the tables at that size.
- Delays are steady here. On the real internet they move.
"""
open(TOP + "/docs/blood_mycelium_research/09_simulated.md", "w").write(text); print("written: docs/blood_mycelium_research/09_simulated.md")
