# Moon Phase Lamp carrier board - generated layout.
#
# Run with KiCad's own Python (it ships the pcbnew module):
#   "C:\Program Files\KiCad\10.0\bin\python.exe" pcb\build_board.py
#
# Writes pcb/moon_lamp.kicad_pcb. All coordinates are millimetres from the
# board's top-left corner, with the XIAO's USB end at the top edge - the same
# orientation as the ElectroCookie perfboard build and its bench sheet.
#
# Circuit (unchanged from the working perfboard, plus "both sources" power):
#   USB -> XIAO 5V pad = VSYS;  Ext 5V -> 1N5817 -> VSYS
#   VSYS -> RL207/FR207 -> VLED (drops ~0.8V so a 3.3V data signal is valid)
#   XIAO D4 -> 330R -> LED DIN
#   ePaper: D10 DAT, D8 SCL, D1 CS, D3 DC, D0 RES, D5 BUSY, 3V3, GND
#   Button: D2 to GND (internal pull-up)

import os
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "moon_lamp.kicad_pcb")
FPLIB = r"C:\Program Files\KiCad\10.0\share\kicad\footprints"

W, H = 44.5, 48.4            # board size
HOLE_IN = 1.75               # mounting hole centre inset from each edge
OX, OY = 100.0, 100.0        # place the board away from the page origin

SIG, PWR, V33 = 0.30, 0.80, 0.50   # track widths


def P(x, y):
    return pcbnew.VECTOR2I(pcbnew.FromMM(OX + x), pcbnew.FromMM(OY + y))


board = pcbnew.BOARD()

# ---------------------------------------------------------------- nets
NETS = {}
for name in ["GND", "VSYS", "VEXT", "VLED", "3V3", "DAT", "SCL", "CS", "DC",
             "RES", "BUSY", "BTN", "LED_RAW", "LED_DIN"]:
    n = pcbnew.NETINFO_ITEM(board, name)
    board.Add(n)
    NETS[name] = n


# ---------------------------------------------------------------- footprints
def place(lib, name, ref, value, x, y, rot=0, pads=None):
    fp = pcbnew.FootprintLoad(os.path.join(FPLIB, lib + ".pretty"), name)
    if fp is None:
        raise SystemExit(f"footprint not found: {lib}:{name}")
    fp.SetReference(ref)
    fp.SetValue(value)
    fp.SetPosition(P(x, y))
    fp.SetOrientationDegrees(rot)
    board.Add(fp)
    for num, net in (pads or {}).items():
        pad = fp.FindPadByNumber(str(num))
        pad.SetNet(NETS[net])
    return fp


def pad_xy(fp, num):
    p = fp.FindPadByNumber(str(num)).GetPosition()
    return round(pcbnew.ToMM(p.x) - OX, 3), round(pcbnew.ToMM(p.y) - OY, 3)


def expect(fp, num, x, y):
    got = pad_xy(fp, num)
    if abs(got[0] - x) > 0.01 or abs(got[1] - y) > 0.01:
        raise SystemExit(f"{fp.GetReference()} pad {num} at {got}, expected {(x, y)}")


# XIAO ESP32-S3 sockets. Left column D0..D6, right column 5V GND 3V3 D10 D9 D8 D7.
XL, XR, X0 = 6.0, 21.24, 3.81      # XL clears the top-left hole
VX, TX = XR - 3.32, XR - 1.72       # VSYS and 3V3 runs under the XIAO
J1 = place("Connector_PinSocket_2.54mm", "PinSocket_1x07_P2.54mm_Vertical",
           "J1", "XIAO left (D0-D6)", XL, X0,
           pads={1: "RES", 2: "CS", 3: "BTN", 4: "DC", 5: "LED_RAW", 6: "BUSY"})
J2 = place("Connector_PinSocket_2.54mm", "PinSocket_1x07_P2.54mm_Vertical",
           "J2", "XIAO right (5V-D7)", XR, X0,
           pads={1: "VSYS", 2: "GND", 3: "3V3", 4: "DAT", 6: "SCL"})
for i in range(7):
    expect(J1, i + 1, XL, X0 + 2.54 * i)
    expect(J2, i + 1, XR, X0 + 2.54 * i)

# ePaper connectors down the right side, in the driver board's own pin order.
JX = 38.0
J3 = place("Connector_JST", "JST_XH_B6B-XH-A_1x06_P2.50mm_Vertical",
           "J3", "ePaper signal", JX, 7.0, rot=-90,
           pads={1: "DAT", 2: "SCL", 3: "CS", 4: "DC", 5: "RES", 6: "BUSY"})
J4 = place("Connector_JST", "JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical",
           "J4", "ePaper power", JX, 25.5, rot=-90, pads={1: "3V3", 2: "GND"})
for i in range(6):
    expect(J3, i + 1, JX, 7.0 + 2.5 * i)
expect(J4, 2, JX, 28.0)

# Bottom edge: button, supply, LEDs.
JY = 43.5
J7 = place("Connector_JST", "JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical",
           "J7", "Button", 8.0, JY, pads={1: "BTN", 2: "GND"})
J5 = place("Connector_JST", "JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical",
           "J5", "5V in", 20.0, JY, pads={1: "VEXT", 2: "GND"})
J6 = place("Connector_JST", "JST_XH_B3B-XH-A_1x03_P2.50mm_Vertical",
           "J6", "LEDs", 31.0, JY, pads={1: "VLED", 2: "GND", 3: "LED_DIN"})
expect(J6, 3, 36.0, JY)

# Passives.
R1 = place("Resistor_THT", "R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal",
           "R1", "330R", 8.2, 24.0, rot=-90, pads={1: "LED_RAW", 2: "LED_DIN"})
expect(R1, 2, 8.2, 34.16)
# DO-15: pad 1 = cathode. Rotated so the anode (VSYS) is on the left.
D1 = place("Diode_THT", "D_DO-15_P10.16mm_Horizontal",
           "D1", "RL207 / FR207", VX + 10.16, 30.0, rot=180, pads={1: "VLED", 2: "VSYS"})
expect(D1, 2, VX, 30.0)
# DO-41: pad 1 = cathode (VSYS, top), anode (VEXT) below.
D2 = place("Diode_THT", "D_DO-41_SOD81_P10.16mm_Horizontal",
           "D2", "1N5817", 13.0, 28.0, rot=-90, pads={1: "VSYS", 2: "VEXT"})
expect(D2, 2, 13.0, 38.16)
C1 = place("Capacitor_THT", "CP_Radial_D8.0mm_P3.50mm",
           "C1", "1000uF 10V", 31.0, 35.2, pads={1: "VLED", 2: "GND"})

# Mounting holes, M2 clearance.
for i, (hx, hy) in enumerate([(HOLE_IN, HOLE_IN), (W - HOLE_IN, HOLE_IN),
                              (HOLE_IN, H - HOLE_IN), (W - HOLE_IN, H - HOLE_IN)]):
    place("MountingHole", "MountingHole_2.2mm_M2", f"H{i+1}", "M2", hx, hy)


# ---------------------------------------------------------------- tracks
def track(net, width, layer, *pts):
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(P(x1, y1))
        t.SetEnd(P(x2, y2))
        t.SetWidth(pcbnew.FromMM(width))
        t.SetLayer(layer)
        t.SetNet(NETS[net])
        board.Add(t)


def via(net, x, y):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(P(x, y))
    v.SetDrill(pcbnew.FromMM(0.4))
    v.SetWidth(pcbnew.FromMM(0.8))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    v.SetNet(NETS[net])
    board.Add(v)


F, B = pcbnew.F_Cu, pcbnew.B_Cu
y = lambda i: X0 + 2.54 * i          # XIAO pin row i (0-based)

# Top layer -------------------------------------------------------------
# RES: over the top of both sockets, down the outside of J3.
track("RES", SIG, F, (XL, y(0)), (XL, 2.4), (40.5, 2.4), (40.5, 17.0), (JX, 17.0))
# DAT / SCL: straight out of the right column.
track("DAT", SIG, F, (XR, y(3)), (30.0, y(3)), (30.0, 7.0), (JX, 7.0))
track("SCL", SIG, F, (XR, y(5)), (32.0, y(5)), (32.0, 9.5), (JX, 9.5))
# 3V3: steps inside the socket, under the XIAO, then out below it.
track("3V3", V33, F, (XR, y(2)), (TX, y(2)), (TX, 21.7), (35.0, 21.7), (JX, 25.5))
# VSYS: XIAO 5V pad -> under the XIAO -> diodes.
track("VSYS", PWR, F, (XR, y(0)), (VX, y(0)), (VX, 30.0))
track("VSYS", PWR, F, (13.0, 28.0), (VX, 28.0))
# VEXT: 1N5817 anode -> supply connector.
track("VEXT", PWR, F, (13.0, 38.16), (13.0, 39.5), (17.0, JY), (20.0, JY))
# VLED: RL207 cathode -> capacitor + -> LED connector.
track("VLED", PWR, F, (VX + 10.16, 30.0), (31.0, 30.0), (31.0, 35.2), (31.0, JY))
# LED data: D4 -> resistor (top), resistor -> LED connector (bottom).
track("LED_RAW", SIG, F, (XL, y(4)), (8.2, y(4)), (8.2, 24.0))
track("LED_DIN", SIG, F, (8.2, 34.16), (8.2, 37.0))
via("LED_DIN", 8.2, 37.0)
track("LED_DIN", SIG, B, (8.2, 37.0), (8.2, 40.0), (36.0, 40.0), (36.0, JY))
# Button: down the left edge.
track("BTN", SIG, F, (XL, y(2)), (2.6, y(2)), (2.6, 41.0), (8.0, JY))

# Bottom layer: left-column ePaper signals cross under the XIAO and slip
# between the right socket's pads.
track("CS",   SIG, B, (XL, y(1)), (XR - 2.32, y(1)), (XR - 1.05, 7.62), (30.0, 7.62), (34.38, 12.0), (JX, 12.0))
track("DC",   SIG, B, (XL, y(3)), (XR - 2.32, y(3)), (XR - 1.05, 12.7), (31.0, 12.7), (32.8, 14.5), (JX, 14.5))
track("BUSY", SIG, B, (XL, y(5)), (XR - 2.32, y(5)), (XR - 1.05, 17.78), (33.0, 17.78), (34.72, 19.5), (JX, 19.5))

# ---------------------------------------------------------------- outline
edge = pcbnew.PCB_SHAPE(board)
edge.SetShape(pcbnew.SHAPE_T_RECT)
edge.SetStart(P(0, 0))
edge.SetEnd(P(W, H))
edge.SetLayer(pcbnew.Edge_Cuts)
edge.SetWidth(pcbnew.FromMM(0.1))
board.Add(edge)

# ---------------------------------------------------------------- GND fills
for layer in (F, B):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(NETS["GND"])
    z.SetLocalClearance(pcbnew.FromMM(0.3))
    z.SetMinThickness(pcbnew.FromMM(0.25))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(pcbnew.FromMM(0.4))
    z.SetThermalReliefSpokeWidth(pcbnew.FromMM(0.5))
    ol = z.Outline()
    ol.NewOutline()
    for cx, cy in [(0.3, 0.3), (W - 0.3, 0.3), (W - 0.3, H - 0.3), (0.3, H - 0.3)]:
        ol.Append(pcbnew.FromMM(OX + cx), pcbnew.FromMM(OY + cy))
    board.Add(z)

# ---------------------------------------------------------------- silkscreen
def silk(text, x, y, size=1.0, rot=0, layer=pcbnew.F_SilkS):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(P(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
    t.SetTextThickness(pcbnew.FromMM(0.15 if size <= 1.0 else 0.2))
    t.SetTextAngleDegrees(rot)
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)


def silk_line(x1, y1, x2, y2):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(P(x1, y1))
    s.SetEnd(P(x2, y2))
    s.SetLayer(pcbnew.F_SilkS)
    s.SetWidth(pcbnew.FromMM(0.15))
    board.Add(s)


# Footprint reference designators are hidden; the board is labelled by
# function instead, which is what matters when plugging cables in.
for fp in board.GetFootprints():
    fp.Reference().SetVisible(False)

XC = (XL + XR) / 2
silk("USB ^", XC, 2.1, 0.8)
silk("XIAO ESP32-S3", XC, 12.0, 0.9, rot=90)
for i, lab in enumerate(["D0", "D1", "D2", "D3", "D4", "D5", "D6"]):
    silk(lab, XL + 2.6, y(i), 0.8)
for i, lab in enumerate(["5V", "GND", "3V3", "D10", "D9", "D8", "D7"]):
    silk(lab, XR - 2.9, y(i), 0.8)

silk("ePAPER", 43.2, 13.25, 0.9, rot=90)
silk("ePWR", 43.2, 26.75, 0.9, rot=90)
for i, lab in enumerate(["DAT", "SCL", "CS", "DC", "RES", "BSY"]):
    silk(lab, 32.6, 7.0 + 2.5 * i, 0.8)
silk("3V3", 32.6, 25.5, 0.8)
silk("GND", 32.6, 28.0, 0.8)
silk("BUTTON", 9.25, 40.0, 0.8)
silk("5V IN", 21.25, 40.0, 0.8)
silk("LED", 26.6, JY, 0.8, rot=90)
for x, lab in [(31.0, "5V"), (33.5, "GND"), (36.0, "DIN")]:
    silk(lab, x, 40.15, 0.8)
silk("330R", 10.2, 29.1, 0.8, rot=90)
silk("1N5817", 15.7, 33.1, 0.8, rot=90)
silk("RL207", VX + 5.08, 32.6, 0.8)
silk("MOON LAMP v1", 22.25, 24.0, 1.2, layer=pcbnew.B_SilkS)

# ---------------------------------------------------------------- fill, save
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
board.Save(OUT)
print("wrote", OUT)
