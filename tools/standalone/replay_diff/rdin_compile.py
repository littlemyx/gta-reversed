#!/usr/bin/env py
"""rdin_compile.py - RD-INPUT: compile a frame script (.tas, tas2input.py syntax, pad part only) into the .rdin file both REPLAY-DIFF legs read.
usage: py -I rdin_compile.py <script.tas> <out.rdin> [--tas2input <path to tas2input.py>]
Steps: tas2input.py (reused as is, C:/gta-scratch/parity/tas93/tas2input.py) compiles <script.tas> + base: rdin/base.input into a parity .input (<out>.input, JSONL);
this tool reduces it to the minimal text format: '#' comments, then "<frame> <24 int16>" (CControllerState order) for every frame where the pad changes (HOLD semantics, frame 0 = lockstep arm frame).
Pad only: kb / ms / cmd records are rejected (the harness has no stand-command layer and no keyboard injection)."""
import sys, json, subprocess, os
PAD = ["LeftStickX","LeftStickY","RightStickX","RightStickY","LeftShoulder1","LeftShoulder2","RightShoulder1","RightShoulder2","DPadUp","DPadDown","DPadLeft","DPadRight","Start","Select","ButtonSquare","ButtonTriangle","ButtonCross","ButtonCircle","ShockButtonL","ShockButtonR","m_bChatIndicated","m_bPedWalk","m_bVehicleMouseLook","m_bRadioTrackSkip"]
HERE = os.path.dirname(os.path.abspath(__file__))
def main():
    a = sys.argv[1:]
    t2i = "C:/gta-scratch/parity/tas93/tas2input.py"
    if "--tas2input" in a:
        i = a.index("--tas2input"); t2i = a[i + 1]; del a[i:i + 2]
    tas, out = a[0], a[1]
    inp = out + ".input"
    r = subprocess.run([sys.executable, "-I", t2i, tas, inp, "--base", os.path.join(HERE, "rdin", "base.input")], capture_output=True, text=True)
    if r.returncode: sys.exit("tas2input failed: " + r.stdout + r.stderr)
    L = [json.loads(l) for l in open(inp, encoding="utf8") if l.strip()][1:]
    n = 0; last = 0
    with open(out, "w", newline="\n") as fo:
        fo.write("# rdin: <frame> <24 int16 pad state, CControllerState order>, hold semantics; source %s\n" % os.path.basename(tas))
        for rec in L:
            if rec.get("kb") or rec.get("ms", {}) and any(rec["ms"].values()) or "cmd" in rec: sys.exit("pad-only: record with kb/ms/cmd at frame %d" % rec["f"])
            if "pad" not in rec: continue
            fo.write("%d %s\n" % (rec["f"], " ".join(str(rec["pad"][k]) for k in PAD))); n += 1; last = rec["f"]
    print("%d records (last frame %d) -> %s" % (n, last, out))
main()
