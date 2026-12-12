"""按像素区域测量一帧 /snapshot.jpg 里两个电池槽是否有墨迹。

为什么需要它：当前会话的模型不能看图，「状态栏和快捷面板的电池图标都不再出现」
这句话必须是一个像素测量，而不是肉眼判断。区域由布局代码推导：

状态栏（status_bar_ 位于 y 0..26，标签按 RIGHT_MID 对齐）：
  battery_label_     在 -8   -> 墨迹落在 x 288..312
  bar_volume_label_  在 -50  -> 墨迹落在 x 246..270（显示电池时）
  bar_volume_label_  在 -10  -> 墨迹落在 x 286..310（不显示电池时）

所以「有电池」和「无电池」只在第二个槽位上有区别：没有电池时 x 240..282 必须为空，
有电池时那里是音量图标。因此不要把第二个槽位当成电池槽来断言。

快捷面板表头（面板展开时 y 为 0，kHeaderY = 36）：
  wifi_label_    在 x 210 -> 墨迹落在 x 210..234
  battery_label_ 在 x 240 -> 墨迹落在 x 240..264

用法：python scripts/verify-battery-slots.py <frame.jpg> [...]

读数含义：panelWifi 是对照组——面板确实展开了它才会有墨迹；
panelBatt 必须是 0。bar2nd 也必须是 0（音量图标在右侧槽位，没有电池）。
"""
import sys

from PIL import Image

# Windows 控制台默认不是 UTF-8，中文 FAIL 行会变成乱码；显式切过去。
if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

BAR_SECOND_SLOT = (240, 0, 282, 26)   # 显示电池时这里才是音量图标
BAR_RIGHT_SLOT = (286, 0, 320, 26)    # 电池，或无电池时的音量图标
PANEL_WIFI = (206, 32, 236, 62)
PANEL_BATTERY = (238, 32, 268, 62)

THRESHOLD = 40  # 比区域中位亮度高出这么多才算墨迹


def ink(image, box):
    """统计 box 内明显亮于该区域中位背景的像素数。"""
    crop = image.convert("L").crop(box)
    # Pillow 14 起 getdata() 被 get_flattened_data() 取代，两个都兼容。
    flatten = getattr(crop, "get_flattened_data", None)
    pixels = list(flatten() if flatten is not None else crop.getdata())
    if not pixels:
        return 0
    background = sorted(pixels)[len(pixels) // 2]
    return sum(1 for p in pixels if p > background + THRESHOLD)


def main(paths):
    if not paths:
        sys.exit(__doc__)
    print(f"{'frame':38} {'bar2nd':>7} {'barRight':>9} {'panelWifi':>10} {'panelBatt':>10}")
    failed = []
    for path in paths:
        image = Image.open(path)
        name = path.replace("\\", "/").split("/")[-1]
        second = ink(image, BAR_SECOND_SLOT)
        right = ink(image, BAR_RIGHT_SLOT)
        wifi = ink(image, PANEL_WIFI)
        battery = ink(image, PANEL_BATTERY)
        print(f"{name:38} {second:7d} {right:9d} {wifi:10d} {battery:10d}")
        # 只有面板确实展开（Wi-Fi 位有墨迹）时，才能对 panelBatt 下结论。
        if wifi > 0 and battery > 0:
            failed.append(f"{name}: 面板电池槽有墨迹 {battery}px（应为空）")
        if second > 0:
            failed.append(f"{name}: 状态栏第二槽位有墨迹 {second}px（无电池时应为空）")
    for line in failed:
        print(f"FAIL: {line}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
