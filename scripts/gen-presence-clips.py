#!/usr/bin/env python3
"""为「有人靠近时说的话」预生成语音片段（ogg/opus）。

为什么需要这个脚本
------------------
需求里「探测到有人就说话」需要出**人声**。运行时合成在本板上不可行：
esp-sr 自带的中文音色库（voice_set_xiaole）有 3.49 MB，而 app 分区只剩
1.23 MB 余量，装不下。因此改为**离线合成、预先烧进固件**。

为什么是「片段」而不是整句
--------------------------
话是按「当前时间、当前天气、当前位置」现场拼出来的（见 presence_content.h），
整句组合数太多无法预生成，所以只预生成**片段**（问候、城市、天气、气温、建议
共约 38 段），设备端按顺序依次播放。屏幕字幕用同一批片段的文字拼成。

音频从哪来
----------
用 Windows 自带的 SAPI（System.Speech）合成中文，再由 PyAV/libopus 编码成
设备端 OggDemuxer 能解析的 ogg/opus。两者都是宿主机工具，不进固件。

为什么不直接读一份独立的文案表
------------------------------
片段文字只在一处定义：main/standby/presence_content.cc 的 kFragments[]。本脚本
**解析那个文件**提取文字，而不是另存一份。改文字后重新运行本脚本即可，不会出现
「屏幕显示的是新文案、喇叭里念的是旧文案」。

城市名的来源
------------
kCity 片段念的是 CONFIG_RICH_UI_WEATHER_CITY。脚本按 sdkconfig →
sdkconfig.defaults* → Kconfig 默认值的顺序取城市名，并把它写进
presence_clips.h 的 kCityText。设备端启动时比较「当前配置的城市」与 kCityText，
不一致就不说城市（避免字幕写北京、喇叭念广州）。换城市后重跑本脚本即可。

用法
----
    python scripts/gen-presence-clips.py                  # 全量重新合成
    python scripts/gen-presence-clips.py --header-only    # 只重写头文件
    python scripts/gen-presence-clips.py --city 深圳      # 手动指定城市

产物写入 main/assets/presence/presence_<片段名>.ogg，由 main/CMakeLists.txt 的
EMBED_FILES 编进固件。脚本会先清掉旧的 presence_*.ogg，避免过期片段被打进固件。

依赖
----
    * Windows（需要 System.Speech）
    * pip install av
"""

import argparse
import array
import re
import subprocess
import sys
import tempfile
import wave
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
# 语音片段的码率。人声用 24 kbps 足够清晰。
BITRATE = "24k"

# 首尾静音裁剪：SAPI 在每段前后都留了几百毫秒空白，片段拼在一起会出现明显的
# 「卡顿」。裁掉后再各留一点余量，保证标点处还有自然的停顿。
TRIM_THRESHOLD = 300  # 16 位采样的幅度阈值，低于它视为静音
TRIM_LEAD_MS = 30
TRIM_TAIL_MS = 130

REPO_ROOT = Path(__file__).resolve().parent.parent
CONTENT_CC = REPO_ROOT / "main" / "standby" / "presence_content.cc"
OUT_DIR = REPO_ROOT / "main" / "assets" / "presence"
# 片段表头文件：与 ogg 一起由本脚本生成，保证「片段 ID -> 语音」的映射不会和
# 实际生成的文件脱节（与 scripts/gen_lang.py 生成 lang_config.h 同理）。
CLIPS_HEADER = REPO_ROOT / "main" / "standby" / "presence_clips.h"

CITY_FRAGMENT = "kCity"


def camel_to_snake(name: str) -> str:
    """GreetMorning -> greet_morning；AdvRainA -> adv_rain_a。"""
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name).lower()


def parse_fragments(path: Path):
    """从 presence_content.cc 里提取 [(枚举名, 文字)]，保持表中顺序。

    只认 `kFragments[]` 数组里的条目，避免把注释里的示例也当成真片段。
    """
    text = path.read_text(encoding="utf-8")
    start = text.find("kFragments[]")
    if start < 0:
        raise SystemExit(f"cannot find kFragments[] in {path}")
    body = text[start:]
    end = body.find("\n};")
    if end > 0:
        body = body[:end]

    pattern = re.compile(r"\{PresenceFragment::(k\w+),\s*\"([^\"]*)\"\}")
    fragments = [(name, frag_text) for name, frag_text in pattern.findall(body)]
    if not fragments:
        raise SystemExit("no presence fragments found")
    names = [name for name, _ in fragments]
    if len(set(names)) != len(names):
        raise SystemExit("duplicate fragment id in kFragments[]")

    # 表顺序必须与枚举一致：设备端按枚举值当下标取语音。cc 里有 static_assert，
    # 这里再在生成阶段提前拦住，错误信息更直接。
    header = (path.parent / "presence_content.h").read_text(encoding="utf-8")
    enum_body = re.search(r"enum class PresenceFragment[^{]*\{(.*?)\n\};", header, re.S)
    if enum_body is None:
        raise SystemExit("cannot find enum PresenceFragment in presence_content.h")
    enum_names = [n for n in re.findall(r"\b(k[A-Z]\w*)\b(?=\s*,)", enum_body.group(1))
                  if n != "kCount"]
    if enum_names != names:
        raise SystemExit(
            "kFragments[] order differs from enum PresenceFragment:\n"
            f"  table: {names}\n  enum:  {enum_names}"
        )
    return fragments


def resolve_city(explicit):
    """取城市名：命令行 > sdkconfig > sdkconfig.defaults* > Kconfig 默认值。"""
    if explicit:
        return explicit
    pattern = re.compile(r'CONFIG_RICH_UI_WEATHER_CITY="([^"]*)"')
    candidates = [REPO_ROOT / "sdkconfig"] + sorted(REPO_ROOT.glob("sdkconfig.defaults*"))
    for candidate in candidates:
        if candidate.exists():
            match = pattern.search(candidate.read_text(encoding="utf-8", errors="replace"))
            if match and match.group(1):
                return match.group(1)
    kconfig = REPO_ROOT / "main" / "Kconfig.projbuild"
    match = re.search(
        r'config RICH_UI_WEATHER_CITY\s+string[^\n]*\n\s+default "([^"]*)"',
        kconfig.read_text(encoding="utf-8"),
    )
    if match:
        return match.group(1)
    raise SystemExit("cannot determine RICH_UI_WEATHER_CITY; pass --city")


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


def trim_silence(wav_path: Path):
    """裁掉 WAV 首尾的静音，只留少量余量。就地改写。"""
    with wave.open(str(wav_path), "rb") as src:
        params = src.getparams()
        raw = src.readframes(src.getnframes())
    if params.sampwidth != 2 or params.nchannels != 1:
        raise SystemExit(f"unexpected WAV format for trimming: {params}")

    samples = array.array("h")
    samples.frombytes(raw)
    voiced = [i for i, s in enumerate(samples) if abs(s) > TRIM_THRESHOLD]
    if not voiced:
        raise SystemExit(f"{wav_path.name} is silent after synthesis")

    lead = params.framerate * TRIM_LEAD_MS // 1000
    tail = params.framerate * TRIM_TAIL_MS // 1000
    begin = max(0, voiced[0] - lead)
    finish = min(len(samples), voiced[-1] + 1 + tail)
    trimmed = samples[begin:finish]

    with wave.open(str(wav_path), "wb") as dst:
        dst.setparams(params._replace(nframes=len(trimmed)))
        dst.writeframes(trimmed.tobytes())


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
            try:
                # application=voip 让编码器优先选 SILK，与服务器语音流一致；
                # frame_duration 指定 60 ms 一帧（单位是毫秒）；
                # cutoff=8000 把带宽限制在宽带（WB），否则 24 kbps 会混入 HYBRID
                # 模式的包。设备上实测跑过的现有音效都是纯 SILK 宽带，
                # 人声 8 kHz 带宽也已足够，所以只出 SILK，把未验证的变量压到最少。
                sink.add_stream(
                    "libopus",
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


def write_header(entries, city):
    """生成 main/standby/presence_clips.h。

    entries: [(枚举名, 文字, 文件名)]，顺序与 PresenceFragment 枚举一致。
    设备端按片段 ID 下标取语音，因此这张表的顺序就是枚举顺序。文字改了而片段
    没重新生成时，链接期会因符号缺失而失败，而不是默默播错语音。
    """
    parts = [
        "#pragma once",
        "",
        "// 自动生成：scripts/gen-presence-clips.py -- 请勿手改。",
        "//",
        "// 片段来自 main/assets/presence/*.ogg，由 main/CMakeLists.txt 编进固件。",
        "// 片段文字定义在 main/standby/presence_content.cc 的 kFragments[]，本表由",
        "// 同一脚本解析该文件得到，因此文字与语音不会各走各的。",
        "// kFragmentClips 的下标就是 PresenceFragment 枚举值。",
        "",
        "#include <array>",
        "#include <cstddef>",
        "#include <string_view>",
        "",
        "namespace presence {",
        "",
        "// kCity 片段念的城市名（构建时取自 CONFIG_RICH_UI_WEATHER_CITY）。",
        "// 设备端发现当前配置的城市与它不一致时，不说城市。",
        f'inline constexpr const char* kCityText = "{city}";',
        "",
    ]
    for index, (name, text, file_name) in enumerate(entries):
        base = file_name[: -len(".ogg")]
        parts.append(
            f'extern const char ogg_{base}_start[] asm("_binary_{base}_ogg_start");'
        )
        parts.append(
            f'extern const char ogg_{base}_end[] asm("_binary_{base}_ogg_end");'
        )
        parts.append(f"// {name}: {text}")
        parts.append(f"inline const std::string_view kClip{index} {{")
        parts.append(f"    static_cast<const char*>(ogg_{base}_start),")
        parts.append(f"    static_cast<size_t>(ogg_{base}_end - ogg_{base}_start)")
        parts.append("};")
        parts.append("")

    parts.append(
        f"inline const std::array<std::string_view, {len(entries)}> kFragmentClips = {{{{"
    )
    for index in range(len(entries)):
        parts.append(f"    kClip{index},")
    parts.append("}};")
    parts.append("")
    parts.append("}  // namespace presence")
    parts.append("")
    CLIPS_HEADER.write_text("\n".join(parts), encoding="utf-8")
    print(f"wrote {CLIPS_HEADER.relative_to(REPO_ROOT)} ({len(entries)} clips, city={city})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--voice", default="Microsoft Huihui Desktop",
                        help="SAPI voice name")
    parser.add_argument("--rate", type=int, default=0,
                        help="SAPI speech rate, -10..10")
    parser.add_argument("--city", default=None,
                        help="kCity 片段念的城市名，默认取 CONFIG_RICH_UI_WEATHER_CITY")
    parser.add_argument("--header-only", action="store_true",
                        help="只重写 presence_clips.h，不重新合成音频")
    args = parser.parse_args()

    fragments = parse_fragments(CONTENT_CC)
    city = resolve_city(args.city)
    print(f"parsed {len(fragments)} presence fragments from {CONTENT_CC.name}, city={city}")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    if not args.header_only:
        # 先清旧片段：main/CMakeLists.txt 用 glob 嵌入整个目录，残留的旧文件
        # 会被无声地打进固件，白占 flash。
        for stale in OUT_DIR.glob("presence_*.ogg"):
            stale.unlink()

    entries = []
    total_bytes = 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        for name, frag_text in fragments:
            speak_text = city if name == CITY_FRAGMENT else frag_text
            if not speak_text.strip():
                raise SystemExit(f"empty text for fragment {name}")
            file_name = f"presence_{camel_to_snake(name[1:])}.ogg"
            ogg_path = OUT_DIR / file_name
            entries.append((name, speak_text, file_name))

            if args.header_only:
                if not ogg_path.exists():
                    raise SystemExit(f"missing clip for --header-only: {ogg_path}")
            else:
                wav_path = tmp_dir / f"{file_name}.wav"
                synthesize_wav(speak_text, wav_path, args.voice, args.rate)
                trim_silence(wav_path)
                encode_ogg(wav_path, ogg_path)

            size = ogg_path.stat().st_size
            total_bytes += size
            print(f"  {file_name:34s} {size:7,d} B  {speak_text}")

    write_header(entries, city)

    # app 分区余量只有约 1.23 MB，超了就会烧不进去，这里提前拦住。
    budget = 600 * 1024
    print(f"\ntotal {len(entries)} clip(s), {total_bytes:,d} bytes "
          f"({total_bytes / 1024:.1f} KB)")
    if total_bytes > budget:
        raise SystemExit(
            f"clips exceed the {budget // 1024} KB budget; lower the bitrate "
            f"or shorten the fragments"
        )


if __name__ == "__main__":
    sys.exit(main())
