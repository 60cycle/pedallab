"""Netlist of a LiveSPICE schematic (.schx): each part's values, then the nets and the pins on them.

For cross-checking our netlists against reference/collected/livespice/ by hand:

    python3 plugins/wahlab/reference/livespice_net.py \
        "plugins/wahlab/reference/collected/livespice/Dunlop Cry Baby GCB-95.schx"

LiveSPICE stores symbol positions and wires, not nets. The pin offsets below were read off
that file's wiring (every pin meets a wire there); a part type not listed is skipped.
"""
import re, sys, xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
PINS = {  # pin offsets at rotation 0
    "Resistor": [("a", 0, -20), ("b", 0, 20)], "Capacitor": [("a", 0, -20), ("b", 0, 20)],
    "Inductor": [("a", 0, -20), ("b", 0, 20)], "Input": [("+", 0, -20), ("-", 0, 20)],
    "Speaker": [("+", 0, -20), ("-", 0, 20)], "Ground": [("g", 0, 0)], "Rail": [("v", 0, 0)],
    "BipolarJunctionTransistor": [("B", -20, 0), ("C", 10, -20), ("E", 10, 20)],
    "Potentiometer": [("end_a", -10, -20), ("end_b", -10, 20), ("wiper", 10, 0)],
}
def rot(x, y, r):
    for _ in range(r % 4): x, y = -y, x
    return x, y
wires, pins, vals = [], {}, {}
for el in root:
    t = el.get("Type", "")
    if t.startswith("Circuit.Wire"):
        wires.append((tuple(map(int, el.get("A").split(","))), tuple(map(int, el.get("B").split(",")))))
    elif t.startswith("Circuit.Symbol"):
        c = el[0]; kind = re.match(r"Circuit\.(\w+)", c.get("_Type")).group(1)
        if kind not in PINS: continue
        px, py = map(int, el.get("Position").split(",")); r = int(el.get("Rotation"))
        flip = el.get("Flip") == "true"
        name = c.get("Name")
        vals[name] = (kind, {k: v for k, v in c.attrib.items() if k in ("Resistance", "Capacitance", "Inductance", "Voltage", "IS", "BF", "BR", "Sweep", "PartNumber")})
        for pin, dx, dy in PINS[kind]:
            if flip: dx = -dx
            dx, dy = rot(dx, dy, r)
            pins[(name, pin)] = (px + dx, py + dy)
# union-find over points: wire ends, and T-junctions (an end lying on another wire)
parent = {}
def find(p):
    parent.setdefault(p, p)
    while parent[p] != p: parent[p] = parent[parent[p]]; p = parent[p]
    return p
def union(a, b): parent[find(a)] = find(b)
def on(p, w):
    (x1, y1), (x2, y2) = w
    return (x1 == x2 == p[0] and min(y1, y2) <= p[1] <= max(y1, y2)) or (y1 == y2 == p[1] and min(x1, x2) <= p[0] <= max(x1, x2))
pts = {p for w in wires for p in w} | set(pins.values())
for w in wires:
    union(*w)
    for p in pts:
        if on(p, w): union(p, w[0])
nets = {}
for (name, pin), p in pins.items():
    nets.setdefault(find(p), []).append(f"{name}.{pin}")
for name, (kind, a) in sorted(vals.items()):
    print(f"# {name:7} {kind:26} {a}")
for i, members in enumerate(sorted(nets.values(), key=len, reverse=True)):
    print(f"net{i}: {' '.join(sorted(members))}")
