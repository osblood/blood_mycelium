#!/usr/bin/env python3
"""Draws the figures of the manual: python3 docs/_figures.py. It stops when a text does not fit its box, or two boxes lie over each other."""
import os
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "blood_mycelium_manual", "svg")
RED, GREY, WHITE, SOFT, DARK, LINE = "#ff4258", "#c9c3bc", "#f4f1ee", "#161413", "#0a0a0a", "#3a3431"
wide = lambda t, s: len(t) * s * 0.605
esc = lambda t: t.replace("&", "&amp;").replace("<", "&lt;")
class Fig:
    def __init__(f, name, w, h, says): f.name, f.w, f.h, f.says, f.b, f.boxes = name, w, h, says, [], []
    def text(f, x, y, t, s=13, c=GREY, a="start", b=False):
        n = wide(t, s); l = x if a == "start" else x - n / 2 if a == "middle" else x - n
        if l < 4 or l + n > f.w - 4: raise SystemExit("%s: outside: %s" % (f.name, t))
        f.b.append('<text x="%g" y="%g" font-size="%g" fill="%s"%s%s>%s</text>' % (x, y, s, c, ' text-anchor="%s"' % a if a != "start" else "", ' font-weight="600"' if b else "", esc(t)))
    def tag(f, x, y, t): f.b.append('<rect x="%g" y="%g" width="%g" height="24" fill="%s"/>' % (x, y, wide(t, 14) + 16, RED)); f.text(x + 8, y + 17, t, 14, DARK, b=True)
    def box(f, x, y, w, h, title, lines=(), red=False, mid=False, free=False, size=14):
        for o in f.boxes:
            if not free and x < o[0] + o[2] and o[0] < x + w and y < o[1] + o[3] and o[1] < y + h: raise SystemExit("%s: %s lies over %s" % (f.name, title, o[4]))
        if not free: f.boxes.append((x, y, w, h, title))
        for t, s in [(title, size)] + [(l, 13) for l in lines]:
            if wide(t, s) > w - 16: raise SystemExit("%s: too long for its box, %d of %d: %s" % (f.name, wide(t, s), w - 16, t))
        if 26 + 19 * len(lines) > h - 4: raise SystemExit("%s: too many lines: %s" % (f.name, title))
        f.b.append('<rect x="%g" y="%g" width="%g" height="%g" rx="6" fill="%s" stroke="%s" stroke-width="1.5"/>' % (x, y, w, h, SOFT, RED if red else LINE))
        tall = 14 + 19 * len(lines); top = y + (h - tall) / 2 + 12 if mid or not lines else y + 25
        px, a = (x + w / 2, "middle") if mid else (x + 12, "start")
        if title: f.text(px, top, title, size, WHITE, a, True)
        for i, l in enumerate(lines): f.text(px, top + 20 + 19 * i, l, 13, GREY, a)
    def area(f, x, y, w, h): f.b.append('<rect x="%g" y="%g" width="%g" height="%g" rx="10" fill="#100e0e" stroke="%s" stroke-width="1" stroke-dasharray="4 5"/>' % (x, y, w, h, LINE))
    def go(f, x1, y1, x2, y2, red=True, dash=False, both=False, head=True): f.b.append('<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="%s" stroke-width="2"%s%s%s/>' % (x1, y1, x2, y2, RED if red else GREY, ' stroke-dasharray="6 6"' if dash else "", ' marker-end="url(#%s)"' % ("r" if red else "d") if head else "", ' marker-start="url(#%s)"' % ("r" if red else "d") if both else ""))
    def bar(f, x, y, w, h, t, fill, c): 
        if wide(t, 13) > w - 10: raise SystemExit("%s: bar too short: %s" % (f.name, t))
        f.b.append('<rect x="%g" y="%g" width="%g" height="%g" fill="%s"/>' % (x, y, w, h, fill)); f.text(x + w / 2, y + h / 2 + 5, t, 13, c, "middle", c == DARK)
    def num(f, x, y, n): f.b.append('<circle cx="%g" cy="%g" r="12" fill="%s"/>' % (x, y, RED)); f.text(x, y + 5, str(n), 14, DARK, "middle", True)
    def save(f):
        m = "".join('<marker id="%s" markerWidth="9" markerHeight="8" refX="8" refY="4" orient="auto-start-reverse"><path d="M0 0L9 4L0 8z" fill="%s"/></marker>' % x for x in (("r", RED), ("d", GREY)))
        open(os.path.join(OUT, f.name), "w").write('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" font-family="ui-monospace, Menlo, Consolas, \'DejaVu Sans Mono\', monospace" role="img" aria-label="%s">\n<defs>%s</defs>\n<rect width="%d" height="%d" fill="%s"/>\n%s\n</svg>\n' % (f.w, f.h, f.w, f.h, f.says, m, f.w, f.h, DARK, "\n".join(f.b)))

def network():
    f = Fig("01_network.svg", 960, 560, "Edges in a home, in an office and in a data centre; supernodes between them")
    f.area(20, 56, 250, 330); f.tag(20, 20, "YOUR HOME")
    f.box(40, 76, 210, 62, "Laptop", ["an edge, 600:a..."]); f.box(40, 300, 210, 62, "Home server", ["an edge, 600:b..."])
    f.go(145, 142, 145, 296, both=True); f.num(145, 219, 1); f.text(167, 224, "straight", 13)
    f.area(340, 56, 290, 330); f.tag(340, 20, "THE SUPERNODES")
    for i in (0, 1, 2): f.box(356, 76 + 112 * i, 214, 62, "Supernode %d" % (i + 1), ["cannot read packets"], True)
    for y in (142, 254): f.go(463, y, 463, y + 42, red=False, both=True)
    f.b.append('<path d="M574 126 H604 V318 H574" fill="none" stroke="%s" stroke-width="2" marker-start="url(#r)" marker-end="url(#r)"/>' % RED); f.num(604, 222, 3)
    f.area(690, 56, 250, 130); f.tag(690, 20, "AN OFFICE"); f.box(710, 76, 210, 62, "Desktop", ["an edge, 600:c..."])
    f.area(690, 256, 250, 130); f.tag(690, 220, "A DATA CENTRE"); f.box(710, 300, 210, 62, "Server", ["an edge, 600:d..."])
    f.go(254, 100, 352, 100, both=True); f.num(291, 100, 2); f.num(317, 100, 3); f.go(574, 100, 706, 100, both=True); f.num(660, 100, 2)
    f.go(254, 126, 352, 208, red=False, dash=True, both=True); f.text(276, 212, "ready", 13); f.go(574, 338, 706, 338, both=True); f.num(660, 338, 3)
    for i, (t, u) in enumerate((("On the same network", "packets go straight, also when the internet is away"), ("Both close to the same supernode", "over that one"), ("Anywhere else", "over the supernode of each: two on the way"))):
        f.num(40, 424 + 42 * i, i + 1); f.text(64, 429 + 42 * i, t, 14, WHITE, b=True); f.text(360, 429 + 42 * i, u, 13)
    f.save()
def packet():
    f = Fig("02_path.svg", 960, 420, "A packet of an app is cut, sealed, covered, passed on, opened and checked")
    f.tag(20, 20, "MACHINE A"); f.tag(375, 20, "ON THE WAY"); f.tag(700, 20, "MACHINE B")
    f.box(20, 60, 240, 62, "Your app", ["ssh, a browser, a database"]); f.box(20, 164, 240, 62, "Interface sn0", ["Linux gives up to 64 KB"]); f.box(20, 268, 240, 124, "Edge A", ["1 cuts it into packets", "2 seals each for B", "3 covers the addresses", "4 sends many at once"], True)
    f.go(140, 126, 140, 160); f.go(140, 230, 140, 264)
    f.box(375, 268, 210, 124, "Supernode", ["takes the cover off", "looks where B is", "puts a new cover on", "cannot open the seal"])
    f.box(700, 60, 240, 62, "The other app", ["sees who sent it: A"]); f.box(700, 164, 240, 62, "Interface sn0", ["as if B was next to A"]); f.box(700, 268, 240, 124, "Edge B", ["1 takes the cover off", "2 opens each", "3 refuses a repeat", "4 checks the sender"], True)
    f.go(820, 264, 820, 230); f.go(820, 160, 820, 126); f.go(264, 330, 371, 330); f.go(589, 330, 696, 330); f.text(317, 320, "sealed", 13, RED, "middle"); f.text(642, 320, "sealed", 13, RED, "middle")
    f.save()
def who_sees():
    f = Fig("03_who_sees.svg", 960, 400, "What one and the same packet shows to who listens on the line, to a supernode, and to the other edge")
    X = [(250, 180), (434, 230), (668, 272)]
    for (x, w), t in zip(X, ("from supernode to", "from edge, to edge", "what you send")): f.text(x + w / 2, 40, t if t != "from supernode to" else "sent by, steps left", 13, GREY, "middle")
    for y, who, sub, c in ((60, "Who listens", "on the line", (1, 0, 0)), (160, "A supernode", "on the way", (1, 1, 0)), (260, "The other edge", "", (1, 1, 1))):
        f.text(20, y + 30, who, 15, WHITE, b=True); f.text(20, y + 52, sub or "the one it is for", 13)
        for (x, w), ok, t in zip(X, c, ("reads it", "reads it", "reads it")): f.bar(x, y, w, 70, t if ok else "sees only noise", "#2a2624" if ok else RED, WHITE if ok else DARK)
    f.text(20, 370, "Red: closed for them. The IP addresses of the machines, and how much is sent, everybody on the line sees.", 13); f.save()
def contact():
    f = Fig("04_first_contact.svg", 960, 560, "Edge A asks for the keys of B, checks that they give the address of B, makes fresh keys with B, and sends")
    for x, t in ((130, "Edge A"), (480, "Supernodes"), (830, "Edge B")): f.box(x - 90, 20, 180, 40, t, red=t != "Supernodes", mid=True); f.b.append('<line x1="%g" y1="60" x2="%g" y2="540" stroke="%s" stroke-width="1.5" stroke-dasharray="3 5"/>' % (x, x, LINE))
    def step(y, n, right, t, red=True): f.go(130 if right else 830, y, 826 if right else 134, y, red=red); f.b.append('<rect x="%g" y="%g" width="%g" height="20" fill="%s"/>' % (480 - wide(t, 13) / 2 - 8, y - 26, wide(t, 13) + 16, DARK)); f.text(480, y - 11, t, 13, WHITE, "middle"); f.num(130 if right else 830, y, n)
    step(106, 1, True, "Who has the keys of this address?", False); step(156, 2, False, "I do. These are my two public keys", False)
    f.box(20, 182, 420, 62, "A makes the address out of these keys", ["Is it not the address of B? Then A stops"], True, free=True)
    step(290, 3, True, "A new key for today, sealed for B"); step(340, 4, False, "And mine, sealed for A")
    f.box(260, 366, 440, 62, "Both now have the same secret", ["Nobody between them can make it"], True, free=True, mid=True)
    step(474, 5, True, "Packets, each with a number"); step(520, 5, False, "New keys every two minutes"); f.save()
def place():
    f = Fig("05_place.svg", 960, 470, "An edge measures how far supernodes are, takes the closest two, and signs where it is; that supernode tells all others")
    f.tag(20, 20, "1. IT MEASURES"); f.box(20, 120, 200, 82, "Edge", ["asks each one:", "how far are you?"], True)
    for y, t, ms, c in ((64, "Supernode 1", "9 ms", 0), (140, "Supernode 2", "3 ms", 1), (216, "Supernode 3", "80 ms", 0)): f.box(300, y, 170, 50, t, red=c, mid=True); f.go(224, 161, 296, y + 25, red=bool(c), both=True); f.text(484, y + 30, ms + (", first" if c else ", second" if "9" in ms else ""), 13, RED if c else GREY)
    f.tag(620, 20, "2. IT SIGNS"); f.box(620, 64, 320, 82, "I am at supernode 2", ["address and keys of the edge,", "the time, and its signature"], True)
    f.text(620, 180, "Nobody else can say this for it."); f.text(620, 202, "The newest one counts."); f.text(620, 224, "It is signed again every six hours.")
    f.tag(20, 300, "3. SUPERNODE 2 TELLS ALL OTHERS"); f.box(20, 352, 170, 50, "Supernode 2", red=True, mid=True)
    for i, t in enumerate(("Supernode 1", "Supernode 3", "Supernode 4")): f.box(330 + 210 * i, 352, 170, 50, t, mid=True)
    f.go(194, 377, 326, 377); f.b.append('<path d="M105 406 V432 H625 V410" fill="none" stroke="%s" stroke-width="2" marker-end="url(#r)"/><path d="M85 406 V446 H835 V410" fill="none" stroke="%s" stroke-width="2" marker-end="url(#r)"/>' % (RED, RED)); f.save()
def gone():
    f = Fig("06_gone.svg", 960, 430, "When a supernode dies the second one takes over after 2.6 seconds; when it stops on purpose nothing is silent")
    at = lambda s: 150 + s * 220
    f.tag(20, 20, "A SUPERNODE DIES")
    f.go(at(0) - 110, 120, 930, 120, red=False)
    for s in (0, 1, 2, 3): f.b.append('<line x1="%g" y1="114" x2="%g" y2="126" stroke="%s" stroke-width="2"/>' % (at(s), at(s), GREY)); f.text(at(s), 146, "%d s" % s, 13, GREY, "middle")
    f.bar(at(0) - 110, 72, 110, 30, "packets", RED, DARK); f.bar(at(0), 72, 572, 30, "nothing comes: each second it is asked, and does not answer", "#2a2624", WHITE); f.bar(at(2.6), 72, 208, 30, "packets again", RED, DARK)
    f.box(at(2.6) - 262, 166, 470, 82, "After 2.6 s", ["the second supernode, ready all the time, is", "now the first. The edge signs: I am here now"], True)
    f.tag(20, 280, "IT STOPS ON PURPOSE"); f.bar(40, 322, 290, 30, "packets over the first", RED, DARK); f.bar(334, 322, 596, 30, "packets over the second", RED, DARK)
    f.go(332, 392, 332, 356); f.text(40, 410, "It says \"I leave\", again and again until it stops, and passes packets on for one more second.", 13); f.save()
def address():
    f = Fig("07_address.svg", 960, 250, "One secret gives two key pairs, and their public halves give the address")
    f.box(20, 80, 200, 82, "One secret", ["32 random bytes,", "never leaves here"], True); f.box(300, 24, 240, 82, "A key to sign", ["proves what the edge", "says to everybody"]); f.box(300, 136, 240, 82, "A key to agree", ["makes a secret with", "one other edge"])
    f.go(224, 110, 296, 70); f.go(224, 132, 296, 172); f.box(630, 80, 310, 82, "The address, in 600::/7", ["a hash of both public keys:", "other keys, other address"], True); f.go(544, 65, 626, 108); f.go(544, 177, 626, 134); f.save()
def relay():
    f = Fig("08_supernode.svg", 960, 330, "What a supernode does with one packet, in the kernel or in the app")
    f.tag(20, 20, "ONE PACKET IN A SUPERNODE"); w, g = 168, 20
    for i, (t, l) in enumerate((("1 Comes in", ["of an edge, or of", "another supernode"]), ("2 Cover off", ["with the key of", "that line. Wrong?", "Thrown away"]), ("3 Where is B?", ["in its own table", "of all edges"]), ("4 One step less", ["at zero it is", "thrown away"]), ("5 New cover", ["with the key of", "the next line,", "and out"]))):
        x = 20 + i * (w + g); f.box(x, 64, w, 102, t, l, i in (1, 4)); i < 4 and f.go(x + w + 2, 115, x + w + g - 2, 115)
    f.box(20, 200, 450, 102, "In the app", ["works everywhere, needs no rights", "one thread", "takes many packets at once"]); f.box(490, 200, 450, 102, "In the kernel of Linux (XDP)", ["packets never reach the app", "needs root, and a card that can do it", "the same rules, tested side by side"]); f.save()
if __name__ == "__main__":
    for x in (network, packet, who_sees, contact, place, gone, address, relay): x()
    print("8 figures")
