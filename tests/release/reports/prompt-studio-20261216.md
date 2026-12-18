# AI Prompt Studio: implementation and QA report

2026-12-16, Release x64, Windows 11. Nothing is committed or published. The 2.1 packages in `dist/` do not contain it.

## What was made

| Deliverable | Where |
|---|---|
| Engine (no MFC), exporters, storage | `src/PromptStudio/{Core,Export,Storage}` |
| Tab, forms, library, designer | `src/PromptStudio/UI` |
| 240 templates, 24 categories, with their compiler | `tools/prompts` -> `Packages/prompt-templates` |
| User guide, formats, architecture | `doc/dev/prompt_studio.md`, `doc/dev/application_manual.txt` |
| Tests | `tests/promptstudio`, part of `tests/release/run_all.py` |

## Automated results

On the final build, with the freeze fix:

| Test | Result |
|---|---|
| Prompt Studio engine | 11,567 checks, 0 failed |
| Prompt Studio in the app, all 240 templates | 106 passed |
| Prompt Studio, random use (3 seeds, about 2,000 steps) | 7 passed |
| Crash reporting (core, probes, app) | passed; app: 48 passed |
| Smoke / functional / regression / integration | 27 / 54 / 16 / 21 passed |
| Compatibility | 34 passed, 3 skipped (2 known limits, Windows 10 not available here) |
| Security / stress / leaks / performance | 38 / 12 / 8 / 20 passed |

Passed on an earlier build of the same day, not repeated on the final one (the run was stopped: the PC was low on memory):
GUI automation (230 passed, 40 skipped), session (25), search (36), Text Compare in the app, Office viewer (137), archive
viewer (305), settings schema (11,539 checks).

## Corrected while testing

- **Freeze**, found after the user reported one: undoing "Add Section" (or an added context file) while the new item was
  selected read memory outside the list and could loop without end. It is probably the freeze of the user, but that session
  left no dump to prove it. `monkey_test.py` found it and now belongs to the suite.
- The crash report called a freeze closed by Windows (0xCFFFFFFF) a "fail-fast or heap corruption".
- Five GDI objects were lost with every prompt tab (the check box pictures of the section list). Now none in 40 tabs.
- A box with one line of text could open at its largest height.
- Long check box texts, labels and problems were cut off or covered by a scroll bar.

## Not tested, or open

- Acceptance by a person: `tests/release/UAT_checklist.md`, UAT-PROMPT-001 to 009. Not done.
- Copy to the clipboard, drag and drop with a mouse, screen reader, other display scales: only by a person (same list).
- The answers of AI models to the prompts were not tested.
- The medical, legal, finance and engineering templates were not reviewed by professionals.
- The full `run_all.py` with the package test was not run for this feature.
