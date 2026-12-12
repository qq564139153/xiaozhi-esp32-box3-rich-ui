#!/usr/bin/env python3
"""为「有人靠近时说的话」预生成语音片段（ogg/opus）。

为什么需要这个脚本
------------------
需求里「探测到有人就说一些有趣的话」需要出**人声**。运行时合成在本板上不可行：
esp-sr 自带的中文音色库（voice_set_xiaole）有 3.49 MB，而 app 分区只剩
1.23 MB 余量，装不下。因此改为**离线合成、预先烧进固件**。

音频从哪来
----------
用 Windows 自带的 SAPI（System.Speech）合成中文，再由 PyAV/libopus 编码成
设备端 OggDemuxer 能解析的 ogg/opus。两者都是宿主机工具，不进固件。

为什么不直接读一份独立的文案表
------------------------------
文案只在一处定义：main/standby/presence_content.cc。本脚本**解析那个文件**提取
文案，而不是另存一份。这样改文案后重新运行本脚本即可，不会出现「屏幕显示的是
新文案、喇叭里念的是旧文案」这种错位。

用法
----
    python scripts/gen-presence-clips.py

产物写入 main/assets/presence/，文件名与分类+序号对应（presence_joke_0.ogg …），
由 main/CMakeLists.txt 的 EMBED_FILES 编进固件。

依赖
----
    * Windows（需要 System.Speech）
    * pip install av
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

# 必须与设备端解码器的默认配置完全一致：24 kHz（codec 输出采样率）、60 ms 帧
# （OPUS_FRAME_DURATION_MS），也就是服务器语音流的格式。
#
# 为什么不是 48 kHz / 20 ms：早先的版本按「现有音效都是 48 kHz」的假设生成，
# 这个假设是错的 —— 实测 main/assets/common/*.ogg 全是 16 kHz、SILK 宽带、
# 60 ms 帧。48 kHz + 20 ms 并混有 HYBRID/CELT 模式的片段，会让 AudioService 在
# 播放时重开解码器和重采样器，实机上第一次播放就触发调度器崩溃
# （LoadProhibited/LoadStoreError，位于 vTaskSwitchContext）。
# 与解码器默认配置一致时，设备端既不用重开解码器，也不用重采样。
SAMPLE_RATE = 24000
CHANNELS = 1
FRAME_MS = 60
# 语音片段的码率。人声用 24 kbps 足够清晰，同时保证 20 条片段总体积远小于
# app 分区余量。
BITRATE = "24k"

REPO_ROOT = Path(__file__).resolve().parent.parent
CONTENT_CC = REPO_ROOT / "main" / "standby" / "presence_content.cc"
OUT_DIR = REPO_ROOT / "main" / "assets" / "presence"
# 片段表头文件：与 ogg 一起由本脚本生成，保证「文案 -> 片段」的映射不会和
# 实际生成的文件脱节（与 scripts/gen_lang.py 生成 lang_config.h 同理）。
CLIPS_HEADER = REPO_ROOT / "main" / "standby" / "presence_clips.h"

# 必须与 presence_content.h 里的 Category 顺序一致。
CATEGORY_ORDER = ["joke", "weather", "knowledge", "travel", "holiday"]
# C++ 枚举名 -> 输出文件名里用的分类名。
CATEGORY_FROM_ENUM = {
    "kJoke": "joke",
    "kWeather": "weather",
    "kKnowledge": "knowledge",
    "kTravel": "travel",
    "kHoliday": "holiday",
}


def parse_lines(path: Path):
    """从 presence_content.cc 里提取 (分类, 文案) 列表。

    只认 `kLines[]` 数组里的条目，避免把注释里的示例文案也当成真文案。
    """
    text = path.read_text(encoding="utf-8")
    # 截到数组结束，注释里的文案在数组之外，不会被匹配。
    start = text.find("kLines[]")
    if start < 0:
        raise SystemExit(f"cannot find kLines[] in {path}")
    body = text[start:]
    end = body.find("\n};")
    if end > 0:
        body = body[:end]

    pattern = re.compile(
        r"\{PresenceLine::Category::(k\w+),\s*\"([^\"]*)\"\}",
        re.S,
    )
    lines = []
    for enum_name, line_text in pattern.findall(body):
        category = CATEGORY_FROM_ENUM.get(enum_name)
        if category is None:
            raise SystemExit(f"unknown category enum: {enum_name}")
        if not line_text.strip():
            raise SystemExit(f"empty text for category {category}")
        lines.append((category, line_text))
    if not lines:
        raise SystemExit("no presence lines found")
    return lines


def synthesize_wav(text: str, wav_path: Path, voice: str, rate: int):
    """用 Windows SAPI 把中文文本合成成 16 kHz 单声道 WAV。

    必须显式指定音频格式：默认格式随系统而变（可能是 8 kHz 或 22.05 kHz），
    下游编码步骤会再重采样，这里固定成 16 kHz 是为了让合成与编码之间的
    质量损失可预期。
    """
    # 单引号转义：PowerShell 单引号字符串里用两个单引号表示一个单引号。
    escaped = text.replace("'", "''")
    script = f"""
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$synth = New-Object System.Speech.Synthesis.SpeechSynthesizer
try {{
    $synth.SelectVoice('{voice}')
}} catch {{
    Write-Error "voice not found: {voice}"
    exit 2
}}
$synth.Rate = {rate}
$format = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(
    16000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen,
    [System.Speech.AudioFormat.AudioChannel]::Mono)
$synth.SetOutputToWaveFile('{wav_path.as_posix()}', $format)
$synth.Speak('{escaped}')
$synth.SetOutputToNull()
"""
    result = subprocess.run(
        ["pwsh", "-NoProfile", "-Command", script],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        raise SystemExit(
            f"SAPI synthesis failed (exit {result.returncode}):\n"
            f"{result.stdout}\n{result.stderr}"
        )
    if not wav_path.exists() or wav_path.stat().st_size == 0:
        raise SystemExit(f"SAPI produced no audio for: {text}")


def encode_ogg(wav_path: Path, ogg_path: Path):
    """把 WAV 重采样到 24 kHz 并编码成 60 ms 帧的 ogg/opus。"""
    import av

    samples_per_frame = SAMPLE_RATE * FRAME_MS // 1000
    with av.open(str(wav_path)) as source:
        source_stream = source.streams.audio[0]
        # libopus 要求输入帧长恰好等于一个 opus 帧，所以让重采样器直接切成
        # 60 ms（1440 个采样）一帧，最后一帧由编码器补零。
        resampler = av.AudioResampler(
            format="s16",
            layout="mono",
            rate=SAMPLE_RATE,
            frame_size=samples_per_frame,
        )
        with av.open(str(ogg_path), "w", format="ogg") as sink:
            codec = "libopus"
            try:
                # application=voip 让编码器优先选 SILK，与服务器语音流一致；
                # frame_duration 指定 60 ms 一帧（单位是毫秒）；
                # cutoff=8000 把带宽限制在宽带（WB），否则 24 kbps 会混入 HYBRID
                # 模式的包。设备上实测跑过的现有音效都是纯 SILK 宽带，
                # 人声 8 kHz 带宽也已足够，所以只出 SILK，把未验证的变量压到最少。
                sink.add_stream(
                    codec,
                    rate=SAMPLE_RATE,
                    layout="mono",
                    options={
                        "application": "voip",
                        "frame_duration": str(FRAME_MS),
                        "cutoff": "8000",
                    },
                )
            except Exception as exc:  # noqa: BLE001
                raise SystemExit(f"cannot create opus encoder: {exc}") from exc
            out_stream = sink.streams.audio[0]
            # 码率写在 codec context 上；stream.bit_rate 已废弃。
            out_stream.codec_context.bit_rate = int(BITRATE.rstrip("k")) * 1000

            for frame in source.decode(source_stream):
                for resampled in resampler.resample(frame):
                    for packet in out_stream.encode(resampled):
                        sink.mux(packet)
            # 冲刷编码器缓冲区，否则尾音会被截掉。
            for packet in out_stream.encode(None):
                sink.mux(packet)


def write_header(entries):
    """生成 main/standby/presence_clips.h。

    表里同时给出文案和对应的 ogg 片段。设备端按文案查片段，因此**同一份
    文案必须只对应一个片段**：文案改了而片段没重新生成时，链接期就会因为
    符号缺失而失败，而不是默默播错语音。
    """
    parts = [
        "#pragma once",
        "",
        "// 自动生成：scripts/gen-presence-clips.py -- 请勿手改。",
        "//",
        "// 片段来自 main/assets/presence/*.ogg，由 main/CMakeLists.txt 编进固件。",
        "// 文案定义在 main/standby/presence_content.cc，本表由同一脚本解析该文件",
        "// 得到，因此文案与片段不会各走各的。",
        "",
        "#include <string_view>",
        "",
        "namespace presence {",
        "",
    ]
    for index, (category, text, name) in enumerate(entries):
        base = name[:-len(".ogg")]
        parts.append(
            f'extern const char ogg_{base}_start[] asm("_binary_{base}_ogg_start");'
        )
        parts.append(
            f'extern const char ogg_{base}_end[] asm("_binary_{base}_ogg_end");'
        )
        parts.append(f"// {category}: {text}")
        parts.append(f"inline const std::string_view kClip{index} {{")
        parts.append(f"    static_cast<const char*>(ogg_{base}_start),")
        parts.append(
            f"    static_cast<size_t>(ogg_{base}_end - ogg_{base}_start)"
        )
        parts.append("};")
        parts.append("")

    parts.append("}  // namespace presence")
    parts.append("")
    CLIPS_HEADER.write_text("\n".join(parts), encoding="utf-8")
    print(f"wrote {CLIPS_HEADER.relative_to(REPO_ROOT)} ({len(entries)} clips)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--voice", default="Microsoft Huihui Desktop",
                        help="SAPI voice name")
    parser.add_argument("--rate", type=int, default=0,
                        help="SAPI speech rate, -10..10")
    parser.add_argument("--only", default=None,
                        help="只生成某个分类（joke/weather/knowledge/travel/holiday）")
    parser.add_argument("--header-only", action="store_true",
                        help="只重写 presence_clips.h，不重新合成音频")
    args = parser.parse_args()

    lines = parse_lines(CONTENT_CC)
    print(f"parsed {len(lines)} presence lines from {CONTENT_CC.name}")

    OUT_DIR.mkdir(parents=True, exist_ok=True)

    # 序号按分类分别计数，与 CMake 里按文件名引用的顺序一致。
    counters = {}
    entries = []
    total_bytes = 0
    generated = 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        for category, text in lines:
            if args.only and category != args.only:
                continue
            index = counters.get(category, 0)
            counters[category] = index + 1
            name = f"presence_{category}_{index}.ogg"
            ogg_path = OUT_DIR / name
            entries.append((category, text, name))

            if args.header_only:
                if not ogg_path.exists():
                    raise SystemExit(f"missing clip for --header-only: {ogg_path}")
                size = ogg_path.stat().st_size
            else:
                wav_path = tmp_dir / f"{name}.wav"
                synthesize_wav(text, wav_path, args.voice, args.rate)
                encode_ogg(wav_path, ogg_path)
                size = ogg_path.stat().st_size

            total_bytes += size
            generated += 1
            print(f"  {name:28s} {size:7,d} B  {text}")

    if generated == 0:
        raise SystemExit("nothing generated")

    write_header(entries)

    # app 分区余量只有约 1.23 MB，超了就会烧不进去，这里提前拦住。
    budget = 600 * 1024
    print(f"\ntotal {generated} clip(s), {total_bytes:,d} bytes "
          f"({total_bytes / 1024:.1f} KB)")
    if total_bytes > budget:
        raise SystemExit(
            f"clips exceed the {budget // 1024} KB budget; lower the bitrate "
            f"or shorten the lines"
        )


if __name__ == "__main__":
    sys.exit(main())
