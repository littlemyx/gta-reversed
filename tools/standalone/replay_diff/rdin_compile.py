#!/usr/bin/env py
"""rdin_compile.py - RD-INPUT: compile a frame script (.tas, tas2input.py syntax, pad part only) into the .rdin file both REPLAY-DIFF legs read.
usage: py -I rdin_compile.py <script.tas> <out.rdin> [--tas2input <path to tas2input.py>]
Steps: tas2input.py (reused as is, C:/gta-scratch/parity/tas93/tas2input.py) compiles <script.tas> + base: rdin/base.input into a parity .input (<out>.input, JSONL);
this tool reduces it to the minimal text format: '#' comments, then "<frame> <24 int16>" (CControllerState order) for every frame where the pad changes (HOLD semantics, frame 0 = lockstep arm frame).
Pad + stand commands (rdin98 RD-MISSION): kb / ms records are rejected (no keyboard injection); `N: cmd:mission:<idx>` records go to the sidecar <out>.cmd ("<frame> <cmd>" per line, read by rd_cmd.h / LockstepInput.cpp CmdApply), no other cmd is supported."""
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
    n = 0; last = 0; cmds = []
    with open(out, "w", newline="\n") as fo:
        fo.write("# rdin: <frame> <24 int16 pad state, CControllerState order>, hold semantics; source %s\n" % os.path.basename(tas))
        for rec in L:
            if rec.get("kb") or rec.get("ms", {}) and any(rec["ms"].values()): sys.exit("no keyboard/mouse injection: record with kb/ms at frame %d" % rec["f"])
            for c in rec.get("cmd", []):
                if not c.startswith("mission:"): sys.exit("unsupported stand command %r at frame %d (only mission:N)" % (c, rec["f"]))
                cmds.append((rec["f"], c))
            if "pad" not in rec: continue
            fo.write("%d %s\n" % (rec["f"], " ".join(str(rec["pad"][k]) for k in PAD))); n += 1; last = rec["f"]
    if cmds:
        with open(out + ".cmd", "w", newline="\n") as fc:
            fc.write("# rdin stand commands: <frame> <cmd>, each executed once at the lockstep tick of that frame; source %s\n" % os.path.basename(tas))
            for f, c in cmds: fc.write("%d %s\n" % (f, c))
    print("%d records (last frame %d), %d commands -> %s" % (n, last, len(cmds), out))
main()

