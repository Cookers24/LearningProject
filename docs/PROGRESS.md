# PROGRESS.md

Session-by-session record of what was covered, what stuck, what didn't.
Updated at the end of each session.

---

## Internalized (can articulate without prompting)

- (none yet -- Phase 0 in progress)

## Partially understood (nodded at, not articulated)

- UDP vs TCP transport choice (Phase 0.1, pending answer)
- Three-process architecture rationale (Phase 0.1, pending answer)
- Why loopback hides real-network problems (Phase 0.1, pending answer)

## Open questions awaiting learner answer

Phase 0.1:
  1. Cockpit sends the same state to two destinations. Why isn't that
     wasteful? Why not have threat_sim forward to sim_validator?
  2. If UDP drops one packet, what does the validator do (per
     sim_validator/src/main.cpp:184), and is that the right behavior?
  3. Three processes on three separate machines instead of localhost --
     name two things in the current code that would break or behave
     differently.

## Concept Cards earned

- UDP vs TCP (transport choice)

## Up next

- Finish Phase 0.1 review of the three answers above.
- Phase 0.2: wire format (types.hpp) -- packing, magic, version,
  sequence, endianness; the foundational interop topic of the project.

## Topics to re-quiz cold in a few sessions

- UDP semantics (drop / reorder / duplicate)
- Why steady_clock vs system_clock
- What "loopback hides" means in practice