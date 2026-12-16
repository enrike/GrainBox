# GrainBox — status

Native (JUCE) port of grainBox (ixi software, 2004, SuperCollider 3).

## Where we are (2026-12-16)

- Branch `first-version` (local only; nothing pushed yet). Local `main` holds the initial commit (README + LICENSE),
  to be pushed with the first "sube" (decision 21).
- Done: analysis of the original (`docs/ORIGINAL.md`), the owner's answers (`docs/DECISIONS.md`), the app structure
  (`docs/DESIGN.md`, **waiting for the owner's approval**).
- Next: v0.1.0 on `first-version` (`docs/DESIGN.md` §8): skeleton, engine + tests, model + field, panel, tests with
  ASan + UBSan, screenshots.

## Open

- Decision 20: original sounds (`amiu`, `hole`, `hurdy`, `ice`) or the 2004 screenshot in the repository only with
  the owner's explicit OK; until then synthetic test sounds.
- Notes for the guide (in `docs/DECISIONS.md`) to be brought to ixi-juce-guide.
