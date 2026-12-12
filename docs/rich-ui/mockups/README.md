# Docs and evidence layout for the rich-UI program

Notes for keeping the design documents, renders and device evidence consistent.

## Where things live

| Path | Owns |
| --- | --- |
| `docs/rich-ui/02-ui-spec.md` | Target design: coordinates, tokens, scenes, motion, copy |
| `docs/rich-ui/08-progress.md` | Progress ledger — the single source of truth for status |
| `docs/rich-ui/09-ui-interaction-map.md` | Mind map + target/code/device gap table |
| `docs/rich-ui/mockups/render_mockups.py` | Draws the **target** scenes |
| `docs/rich-ui/mockups/render_actual.py` | Draws the **code-accurate** scenes + comparison sheet |
| `docs/rich-ui/mockups/actual/` | Promoted device frames and per-scene renders |
| `tmp/captures/` | Scratch device frames (git-ignored) |

## Regenerating the comparison sheet

`render_actual.py` duplicates the geometry from
`main/display/rich_ui/rich_ui_display.cc` and `avatar.cc`, with a source-line
comment on each block. Any layout change in those files must be mirrored here in
the same commit, otherwise the middle column of `ui-target-vs-actual.png` becomes
a second, wrong description of the UI.

```powershell
python docs\rich-ui\mockups\render_actual.py
```

## Promoting a device frame

A frame earns a place in `mockups/actual/` only when it proves a specific defect.
Name it for the scene (`live-speaking-1.jpg`, `live-ambient.jpg`), and reference it
from `09-ui-interaction-map.md` §5 next to the `file:line` that causes it. Frames
that no longer support a conclusion should be deleted rather than accumulated.

Scratch frames stay in `tmp/captures/` via
[`scripts/capture-snapshot.ps1`](../../scripts/capture-snapshot.ps1); nothing goes
to `%TEMP%`.
