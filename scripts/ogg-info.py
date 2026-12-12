#!/usr/bin/env python3
"""打印 ogg/opus 文件的规格：采样率、声道、包数、每个包 TOC 解出的模式/带宽/帧长。

为什么需要它：设备端 AudioService 的解码器默认按 24 kHz / 60 ms 打开，
音频格式与之不一致时会触发重开解码器和重采样，路径更长也更少被验证。
本仓库曾因「想当然认为现有音效是 48 kHz」而生成了错误规格的问候片段；
用本脚本一眼就能看出现有音效其实是 16 kHz、SILK 宽带、60 ms。

用法：
    python scripts/ogg-info.py main/assets/common/success.ogg main/assets/presence/*.ogg

输入：一个或多个 .ogg 文件。输出：每个文件一行摘要。
前置：只需标准库，不依赖 PyAV。
"""
import struct
import sys
from pathlib import Path


def packets(data):
    pos = 0
    cur = b""
    while True:
        i = data.find(b"OggS", pos)
        if i < 0:
            return
        nseg = data[i + 26]
        table = data[i + 27 : i + 27 + nseg]
        body = i + 27 + nseg
        for seg in table:
            cur += data[body : body + seg]
            body += seg
            if seg != 255:
                yield cur
                cur = b""
        pos = body


def describe_toc(toc):
    config = toc >> 3
    if config < 12:
        mode = "SILK"
        dur = [10, 20, 40, 60][config & 3]
        bw = ["NB", "MB", "WB"][config // 4]
    elif config < 16:
        mode = "HYBRID"
        dur = 20 if config & 1 else 10
        bw = "SWB" if config < 14 else "FB"
    else:
        mode = "CELT"
        dur = [2.5, 5, 10, 20][config & 3]
        bw = ["NB", "WB", "SWB", "FB"][(config - 16) // 4]
    return mode, bw, dur, toc & 3


for arg in sys.argv[1:]:
    data = Path(arg).read_bytes()
    pk = list(packets(data))
    head = pk[0]
    ch = head[9]
    rate = struct.unpack("<I", head[12:16])[0]
    audio = pk[2:]
    modes = {}
    sizes = []
    for p in audio:
        key = describe_toc(p[0])
        modes[key] = modes.get(key, 0) + 1
        sizes.append(len(p))
    print(f"{Path(arg).name}: {len(data)} B ch={ch} input_rate={rate} "
          f"packets={len(audio)} max_pkt={max(sizes)} modes={modes}")

