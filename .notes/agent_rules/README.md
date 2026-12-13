# Versioned agent rules
- `CURRENT` names the active version; each brief says `Rules: .notes/agent_rules/<version>.md`.
- Versions are frozen once tagged (`agent-rules-vN`); a change = new file `vN+1.md` + tag, with "Changes vs vN" at the top.
- Roll back: write the old version into `CURRENT` (or `git checkout agent-rules-vN -- .notes/agent_rules`) and brief new agents with it.

| version | from | summary |
|---|---|---|
| v1 | 2026-10-16 | sonnet agents ≤ 5 parallel, worktrees, build/GPU locks, -j4, reports ≤ 15 lines, watchdog |
| v2 | 2026-10-18 | 2–3 parallel, smaller tasks, context cap ~200k with continuation hand-off, ≤ 1 read-only helper sub-agent, no-vsync test runs, compile cache |
| v3 | 2026-10-19 | 1–2 parallel by quota pace, 100-min wall-clock cap (replaces call count), orchestrator gates partial landings, lock/cleanup/worktree rules, real oracle fixtures |
| v4 | 2026-10-21 | gate adds soak (+ daily gameplay_regress); consumer audit for state-layout fixes; agents soak before landing gameplay fixes |
| v5 | 2026-10-24 | never kill by image name; agents gate on touched targets + soak (orchestrator runs the full suite); gate window with <=1 agent; 200k token stop |
| v6 | 2026-10-27 | portable coding rules (PORTABLE_GATE.md table) binding for new code; pre-commit grep; PortableWin64 compile for shared-header changes |
| v7 | 2026-12-12 | no .scmtrace by default (DISK.md), large dumps on request, absolute paths only (two main-checkout incidents) |
| v8 | 2026-12-12 | item 1 fixed: driver recordings need NOTSA_SCMTRACE=NUL (hooks arm only when it names a file); real trace only with WANT_SCMTRACE=1 |
| v9 | 2026-12-13 | every lock carries an owner file written with the lock; hook.prio build priority for TS hook builds; stale locks reported, not removed |
| v10 | 2026-12-13 | one build-lock protocol: mkdir buildslot.2 + owner.txt + trap, then build_locked.sh with the default SCRATCH; never SCRATCH=buildslot.2 |
| v11 | 2026-12-13 | buildslot.2 retired: build.lock via build_locked.sh (default SCRATCH) is the only build mutex; hook.prio wait before it |
| v12 | 2026-12-13 | RD_NO_DOCS_SIG forbidden: the Documents signature check is never skipped; a denied run is reported, never re-routed |
| v13 | 2026-12-13 | kill only pids from your own launch-time pidfile; no orphan kills |
