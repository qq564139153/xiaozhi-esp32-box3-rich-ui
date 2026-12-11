# Upstream Baseline

This fork tracks upstream [`78/xiaozhi-esp32`](https://github.com/78/xiaozhi-esp32)
manually. Record enough information here to identify the exact source base after
tags move or the upstream project changes its version string.

## Current baseline

| Field | Value |
| --- | --- |
| Upstream repository | `https://github.com/78/xiaozhi-esp32` |
| Upstream commit | `c2b74ab904fb51523f62ff3268f2f90f8482bc72` |
| Upstream commit date | 2026-12-11 |
| `PROJECT_VER` at baseline | `2.6.0` |
| Git describe at baseline | `v2.6.0-55-gc2b74ab` |
| Commits after `v2.6.0` | 55 |
| ESP-IDF branch | `release/v6.1` |
| Minimum ESP-IDF | `v6.0.1` |
| LVGL | 9.5 |
| `esp_lvgl_port` | 2.9 |
| Last reviewed | 2026-12-11 |

`PROJECT_VER` has not changed since tag `v2.6.0`, so `2.6.0` alone is not a
sufficient upstream baseline. Use the full commit and `git describe` value.

## Fork policy

- Keep the official OTA endpoint for configuration, activation, server time,
  MQTT/WebSocket settings, and the official voice service.
- Do not let the official firmware update path silently replace the rich-UI
  build. Upstream code is reviewed and merged manually.
- Do not change the reported `esp-box-3` board identity merely to avoid
  firmware updates; unknown board identities may affect service compatibility.
- Keep `PROJECT_VER` numeric because OTA version comparison accepts only
  dot-separated decimal numbers. Record the upstream version here rather than
  embedding labels such as `rich-ui` in the firmware version.
- Keep fork-owned code concentrated in `main/display/rich_ui/`,
  `main/standby/`, the BOX-3 board, and narrowly scoped Kconfig/CMake hooks.

## Git remotes

```text
origin    https://github.com/qq564139153/xiaozhi-esp32-box3-rich-ui.git
upstream  https://github.com/78/xiaozhi-esp32.git
```

The fork already exists as a public GitHub fork of `78/xiaozhi-esp32`. Use it
directly instead of creating a second standalone repository: keeping the fork
relationship preserves the upstream network and makes periodic manual merges
easier.

## Reviewing upstream changes

```sh
git fetch upstream
git log --oneline --left-right --cherry-pick HEAD...upstream/main
git diff --stat HEAD...upstream/main
git diff HEAD...upstream/main -- \
  main/application.cc \
  main/display \
  main/boards/espressif/esp32-s3-box-3 \
  main/Kconfig.projbuild \
  main/CMakeLists.txt \
  main/idf_component.yml
```

Before merging an upstream change, classify it as one of:

- protocol, audio, wake word, OTA, or MCP fix that should be preserved;
- generic display/LVGL refactor that may alter the rich-UI ownership boundary;
- board/configuration change that may affect the BOX-3 identity or OTA match;
- unrelated board support that should usually be taken without modification.

After each merge, update the baseline table and verify the default UI fallback,
rich UI, WebSocket, MQTT/UDP, OTA configuration/activation, and AEC paths.
