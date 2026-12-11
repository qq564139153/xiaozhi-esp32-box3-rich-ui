# Rich UI font notice

`main/display/rich_ui/rich_ui_font_16.c` is generated from Noto Sans CJK SC
Regular at 16 px, 4 bpp. It contains only ASCII plus the static glyphs used by
the BOX-3 rich UI and the zh-CN language strings.

Upstream font source:

- https://github.com/notofonts/noto-cjk
- `Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf`

Noto Sans CJK is distributed under the SIL Open Font License 1.1:

- https://openfontlicense.org/open-font-license-official-text/

The generated source is checked in so the UI does not depend on the assets
partition for static Chinese labels. Runtime chat and service text continue to
use the theme font from `78/xiaozhi-fonts`.
