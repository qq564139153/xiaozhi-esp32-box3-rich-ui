# AGENTS.md

## Experience Distillation Required

Every conversation must end with an explicit experience-distillation pass. Do this
before the final response, using the `session-distill` skill and the Knowledge Hub
location registered in `AI_KNOWLEDGE_HUB`, `~/.ai-knowledge-hub`, or the user's
explicit path.

Classify the turn against all six triggers: user correction, clarified
protocol/configuration semantics, reusable method, temporary diagnostic tooling,
runtime-only hidden bug, or module-structure change.

Choose at least one outcome:

- factual experience: append 3-5 concrete lines with the Hub `jot.ps1`;
- reusable procedure: update or create the owning Skill or project script;
- durable project knowledge: update this repository's relevant document,
  including `docs/rich-ui/07-session-retrospective.md` for this rich-UI program;
- no new knowledge: state why none of the six triggers matched.

### Where progress belongs

Development progress for this repository is **project state**, not reusable
knowledge. Keep it in [`docs/rich-ui/08-progress.md`](docs/rich-ui/08-progress.md),
which is the single source of truth. Do **not** copy a progress or milestone
status table into a cross-project skill: the skill and the code live in different
repositories and drift apart immediately, and the next reader will not see it.

Use one test before writing: does this statement still hold in a different
project? A milestone percentage or a `file:line` defect does not, so it stays in
this repository. A generic technique such as reading an ESP-IDF app descriptor at
offsets `0x30`/`0x70` does, so it belongs in a skill.

Always update `08-progress.md` when work advances, and fix stale checkboxes in
`04-roadmap.md` at the same time so plan and reality do not diverge.

### Capture and retain by default

At the end of every conversation and every task, capture as much as is genuinely
reusable, and keep artifacts as files rather than discarding them:

- Distill project experience (defects, root causes, failed approaches, verification
  methods) and project skills (repeatable procedures, diagnostic trees, scripts)
  whenever any exist. Prefer capturing over skipping; "no new knowledge" is only
  valid after checking all six triggers.
- Keep files that support a conclusion or may be reused: captured logs, screenshots,
  intermediate renders, helper scripts, measurement data. Store them under `tmp/`
  (or promote them to `docs/` / `scripts/` when they have lasting value) instead of
  deleting them.
- Delete only scratch files that are clearly redundant, regenerable in seconds, or
  no longer support any conclusion, and never delete files that belong to the user.
- Project-specific skills go in the repository's `.cursor/skills/`; cross-project
  skills go in the Knowledge Hub. Do not duplicate between them.

### Capture both successes and failures

Distill experience from successful explorations as well as failed ones. A success
records the working method, the exact conditions it depends on (versions, wiring,
configuration, command lines), and how it was verified. A failure records the
approach tried, the exact runtime symptom, the root cause or best current
hypothesis, and why it should not be retried. Do not skip distillation because a
task ended in failure, was abandoned, or only produced a negative result: a
documented dead end is a valid outcome. Mark each entry honestly as verified on
hardware, built only, or unverified.

### Decide whether to keep reusable tools and scripts

When a task produces a tool or script that could be used again (capture helpers,
log parsers, flashing or build wrappers, pixel assertions, protocol probes), decide
explicitly whether to keep it before finishing, instead of leaving it in `tmp/` by
default or deleting it by habit:

- Keep it if it is likely to be rerun, encodes non-obvious knowledge (device
  quirks, protocol details, command-line flags), or would take real effort to
  rewrite.
- Promote it to `scripts/` once it is generic and works from the repository root,
  with a short Chinese header comment stating purpose, inputs, outputs, and
  prerequisites. Mention it in the relevant `docs/` page so it can be found.
- If it is a one-off tied to a single experiment, leave it in `tmp/` next to the
  evidence it produced, or delete it and say why in the final response.
- A script that automates a repeatable procedure across projects belongs in the
  Knowledge Hub as a skill rather than here.

### Where scratch files belong

Keep every temporary artifact inside this repository under `tmp/` (already
git-ignored), never in `%TEMP%` or any other location outside the checkout.
Screenshots, captured logs, and intermediate renders are evidence: they must stay
next to the code they justify so a later reader can promote the useful ones into
`docs/`. Use `scripts/capture-snapshot.ps1` for device frames; it writes to
`tmp/captures/` by default.

Promote only the frames that prove a specific defect into
`docs/rich-ui/mockups/actual/`, and name them for the scene they show. Delete
scratch files that no longer support a conclusion.

Do not equate a successful compile with hardware validation. Record failed
approaches that would otherwise be retried, exact runtime symptoms, root cause,
and the verification method.

End every final response with the required distillation line:

```text
沉淀：触发器 N/6 命中（命中项）→ 已记 journal / 已更新技能并推送
```

or:

```text
沉淀：触发器 0/6 命中，本次无需沉淀
```

## Conversation Titles

Every new conversation in this repository must have a Simplified Chinese title, 6 to
15 Chinese characters, summarizing the task (for example `修复打包脚本`, not
`Fix packaging script`). Set it once on the first turn and do not change it on later
turns. Identifiers, chip names, and API names inside a title may stay in English only
when a purely Chinese title would lose meaning.

## Project

XiaoZhi is an ESP-IDF C/C++ voice-assistant firmware supporting many chips, boards, displays, audio devices, and network transports. A build selects exactly one board implementation.

Use the ESP-IDF `release/v6.1` branch when possible. The minimum supported SDK is ESP-IDF v6.0.1. IDF 5.x is not supported.

## Architecture

- `main/application.*`: main event loop, protocol lifecycle, and high-level behavior.
- `main/device_state_machine.*`: legal runtime state transitions.
- `main/boards/common/`: board interfaces and reusable hardware/network helpers.
- `main/boards/**/`: board-specific pins, initialization, and build variants.
- `main/audio/`: codecs, audio tasks, engines, wake words, and queues.
- `main/protocols/`: transport-neutral API plus WebSocket and MQTT/UDP.
- `main/display/` and `main/led/`: reusable UI implementations.
- `main/mcp_server.*`: common device-side MCP tools and dispatch.
- `main/Kconfig.projbuild`: board and feature configuration.
- `main/CMakeLists.txt`: source, board, locale, font, and asset selection.
- `scripts/build.py`: canonical board/variant build entry point.

Read the closest existing implementation before adding a new one. Prefer the narrowest owning layer; do not put board-specific behavior into core modules.

## Required Rules

- Preserve unrelated worktree changes and keep patches focused.
- A build must export exactly one board factory through `DECLARE_BOARD(...)`.
- Never alter an existing board's pins to support different hardware. Add a uniquely named board or release variant; board identity affects OTA compatibility.
- Core code depends on `Board` interfaces, never a concrete board class or board `config.h`.
- Treat camera, backlight, display, LED, battery, and similar capabilities as optional.
- Change runtime state through `Application::SetDeviceState()` and the state machine.
- Callbacks may run outside the main task. Schedule application mutations with `Application::Schedule()` or event bits.
- Do not block the main event loop or audio tasks. Avoid unbounded queues and repeated large allocations in audio paths.
- Keep shared message semantics in `Protocol`; verify both transports when changing its contract.
- Validate network input and preserve `cJSON` ownership. NVS keys are persistent API and require migration when changed.
- Guard target-specific features with Kconfig/component rules. Do not assume every target has PSRAM or S3/P4 resources.
- Do not manually edit generated/vendor output: `build/`, `releases/`, `managed_components/`, `components/`, `sdkconfig*`, `main/assets/lang_config.h`, or generated mmap headers.
- Format only touched C/C++ files with the repository `.clang-format`; avoid unrelated mass formatting.
- Comments in new or modified code must be written in Chinese. This repository is a fork: every line added or changed here is local work, so its comments (line, block, Doxygen, and log-adjacent explanations) are Chinese. Do not translate existing upstream comments that you are not otherwise changing, so diffs against upstream stay small and merges stay reviewable. Keep identifiers, API names, and protocol keywords in their original English form; explain them in Chinese rather than renaming them.

## Boards and Configuration

Board selection is a coupled chain:

`config.json` -> `scripts/build.py` -> `main/Kconfig.projbuild` -> `main/CMakeLists.txt` -> board source and `config.h`.

When adding a board or variant, update every relevant link in that chain. Include a unique board identity, correct chip target, flash/partition settings, exactly one `DECLARE_BOARD`, and board documentation. Follow `docs/custom-board.md`.

## Commands

Source the intended ESP-IDF environment first:

```sh
source /path/to/esp-idf/export.sh
idf.py --version
```

```sh
# Discover exact board and variant names
python3 scripts/build.py --list-boards

# Canonical variant build
python3 scripts/build.py <board-directory> --name <variant-name>

# Host-side build tests
python3 -m unittest discover -s scripts/tests -v

# Format/check touched files
clang-format -i <files>
clang-format --dry-run -Werror <files>
```

The build script changes local `sdkconfig` and build state. Do not assume the build directory still represents a previous target.

## Validation

- Board-only change: build affected variants and smoke-test changed hardware.
- Core, common-board, audio, protocol, display, dependency, Kconfig, or CMake change: run host tests and build representative affected chip/network paths.
- Protocol changes: verify WebSocket and MQTT/UDP when shared behavior changes.
- Audio changes: verify capture, playback, wake/VAD, interruption, reconnect, and applicable AEC modes.
- UI/assets changes: verify applicable no-display/OLED/LVGL paths and partition size.
- Always report what was tested and what still needs physical hardware. A successful build is not hardware validation.

## Authoritative Documentation

- Overview and SDK policy: `README.md`
- Board guide: `docs/custom-board.md`
- Audio design: `main/audio/README.md`
- Code style: `docs/code_style.md`
- Protocols: `docs/websocket.md`, `docs/mqtt-udp.md`, `docs/mcp-protocol.md`
- CI matrix: `.github/workflows/build.yml`

Keep detailed or fast-changing information in those files, not here. Add a nested `AGENTS.md` only when a subsystem needs specialized instructions.
