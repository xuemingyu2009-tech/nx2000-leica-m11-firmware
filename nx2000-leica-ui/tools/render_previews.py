#!/usr/bin/env python3
"""Render 800x480 simulated NX2000 UI previews directly from sdcard_pkg/leica_ui outputs."""

from __future__ import annotations

import os
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eet_tool import EetFile, eet_img_to_pil  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
UI = ROOT / "sdcard_pkg/leica_ui"
IMG = UI / "images"
PREV = ROOT / "preview"
FONT_M = ROOT / "stock_rootfs/usr/share/fonts/HelveticaNeueMedium.ttf"
FONT_R = ROOT / "stock_rootfs/usr/share/fonts/HelveticaNeueRegular.ttf"


def fnt(sz: int, med: bool = True) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(FONT_M if med else FONT_R), sz)


def paste_eet(canvas: Image.Image, ef: EetFile, idx: int, xy: tuple[int, int]) -> None:
    im, _ = eet_img_to_pil(ef.get_bytes(f"edje/images/{idx}"))
    canvas.alpha_composite(im, xy)


def paste_png(canvas: Image.Image, rel: str, xy: tuple[int, int]) -> None:
    p = IMG / rel
    if p.exists():
        im = Image.open(p).convert("RGBA")
        canvas.alpha_composite(im, xy)


def render_smart_panel() -> None:
    ef = EetFile.load(str(UI / "slp_edc_smart_panel.edj"))
    nx = EetFile.load(str(UI / "nx_style.edj"))
    c = Image.new("RGBA", (800, 480), (0, 0, 0, 255))
    d = ImageDraw.Draw(c)
    paste_eet(c, ef, 0, (0, 0))
    d.text((76, 12), "M  ·  1.2k free / 64 GB", font=fnt(18, False), fill=(232, 234, 236, 255))
    d.text((692, 12), "84%", font=fnt(18, False), fill=(232, 234, 236, 255))
    paste_png(c, "01_Indicator/Battery/01_icon_indi_battery04.png", (742, 9))

    # Seamless 4-quadrant unified M11 warm-slate upper panel rendered with actual EDJ coordinates (72..728, 54..226)
    img_q1 = eet_img_to_pil(ef.get_bytes("edje/images/1"))[0].resize((328, 86), Image.NEAREST)
    img_q_foc = eet_img_to_pil(ef.get_bytes("edje/images/3"))[0].resize((328, 86), Image.NEAREST)
    c.alpha_composite(img_q1, (72, 54))
    c.alpha_composite(img_q1, (400, 54))
    c.alpha_composite(img_q1, (72, 140))
    c.alpha_composite(img_q_foc, (400, 140))

    # Real centered parameter layout inside upper M11 card (SHUTTER, APERTURE, EV, ISO)
    upper = [
        ("SHUTTER", "1/250", 236, 82),
        ("APERTURE", "f/2.0", 564, 82),
        ("EV", "0.0", 236, 166),
        ("ISO", "200", 564, 166),
    ]
    for lbl, val, cx, cy in upper:
        vb = d.textbbox((0, 0), val, font=fnt(30))
        lb = d.textbbox((0, 0), lbl, font=fnt(13, False))
        d.text((cx - (vb[2] - vb[0]) // 2, cy - 16), val, font=fnt(30), fill=(255, 255, 255, 255))
        d.text((cx - (lb[2] - lb[0]) // 2, cy + 24), lbl, font=fnt(13, False), fill=(224, 226, 222, 230))

    # Tight 4x2 grid matching actual modified EDJ rects (x=72,238,404,570, w=158, h=70, gap=8px)
    tiles = [
        ("List_icon/Drive/icon_drive_single.png", False),
        ("List_icon/Metering/icon_metering_multi.png", False),
        ("List_icon/WB/icon_wb_auto_f.png", True),
        ("List_icon/AF Mode/icon_afmode_single.png", False),
        ("List_icon/Quality/icon_quality_raw.png", False),
        ("List_icon/Photosize/icon_photo_20m.png", False),
        ("List_icon/Picture_wizard/icon_pw_standard.png", False),
        ("List_icon/Flash/icon_flash_off.png", False),
    ]
    xs = [72, 238, 404, 570]
    ys = [248, 326]
    tile_nor = eet_img_to_pil(nx.get_bytes("edje/images/57"))[0].resize((158, 70), Image.BILINEAR)
    tile_foc = eet_img_to_pil(nx.get_bytes("edje/images/55"))[0].resize((158, 70), Image.BILINEAR)
    for idx, (icon_rel, foc) in enumerate(tiles):
        r, col = divmod(idx, 4)
        x, y = xs[col], ys[r]
        c.alpha_composite(tile_foc if foc else tile_nor, (x, y))
        ip = IMG / icon_rel
        if ip.exists():
            ic = Image.open(ip).convert("RGBA")
            c.alpha_composite(ic, (x + (158 - ic.width) // 2, y + (70 - ic.height) // 2))

    # Restrained borderless bottom Back/Custom bar
    paste_png(c, "03.Common/03_btn_bg_l02_nor.png", (0, 427))
    paste_png(c, "03.Common/03_btn_bg_l02_nor.png", (618, 427))
    paste_png(c, "03.Common/03_btn_back_nor.png", (38, 438))
    d.text((668, 444), "CUSTOM", font=fnt(18, False), fill=(195, 200, 206, 255))
    c.convert("RGB").save(PREV / "preview_nonlv_smartpanel.png")


def render_menu() -> None:
    nx = EetFile.load(str(UI / "nx_style.edj"))
    c = Image.new("RGBA", (800, 480), (0, 0, 0, 255))
    d = ImageDraw.Draw(c)
    paste_png(c, "09.Menu/09_menu_bg_02.png", (0, 0))
    paste_png(c, "09.Menu/09_menu_left_bg.png", (0, 0))
    paste_png(c, "09.Menu/09_menu_tap_01f_camera.png", (13, 15))
    paste_png(c, "09.Menu/09_menu_tap_focus.png", (97, 15))
    d.text((130, 10), "MAIN MENU  ·  PHOTO", font=fnt(22), fill=(255, 255, 255, 255))

    rows = [
        ("Photo Size", "20.0M (3:2)", False),
        ("Quality", "Super Fine + RAW", True),
        ("ISO", "Auto (Max 3200)", False),
        ("White Balance", "Auto WB", False),
        ("Metering", "Multi", False),
    ]
    for i, (k, v, active) in enumerate(rows):
        y = 56 + i * 74
        if active:
            paste_eet(c, nx, 82, (106, y))
        else:
            d.line([(106, y + 73), (799, y + 73)], fill=(42, 45, 52, 255), width=1)
        paste_png(c, "List_icon/Quality/icon_quality_raw_f.png" if active else "List_icon/Quality/icon_quality_raw.png", (122, y + 12))
        d.text((200, y + 22), k, font=fnt(24), fill=(255, 255, 255, 255) if active else (195, 200, 208, 255))
        d.text((545, y + 23), v, font=fnt(20, False), fill=(255, 255, 255, 255) if active else (150, 156, 165, 255))
        paste_eet(c, nx, 21 if active else 20, (746, y + 18))

    paste_png(c, "09.Menu/09_menu_tap_btn_bg.png", (0, 427))
    paste_png(c, "09.Menu/09_menu_tap_back_nor.png", (27, 438))
    c.convert("RGB").save(PREV / "preview_nonlv_menu.png")


def render_liveview() -> None:
    # Simulated 3:2 street/architecture scene gradient + Leica M11 HUD overlay
    c = Image.new("RGBA", (800, 480), (48, 54, 62, 255))
    d = ImageDraw.Draw(c)
    # Subtle simulated photo background gradient so translucent bars show contrast
    for y in range(480):
        v = int(60 + 85 * (y / 480.0))
        d.line([(0, y), (799, y)], fill=(v - 8, v, v + 6, 255))
    d.rectangle([280, 140, 520, 340], fill=(95, 102, 112, 255), outline=(145, 152, 162, 255))

    # Top dark translucent bar (same height 46px as M11 HUD)
    top = Image.new("RGBA", (800, 44), (0, 0, 0, 178))
    c.alpha_composite(top, (0, 0))
    paste_png(c, "01_Indicator/AF Mode/01_icon_indi_af_auto.png", (12, 1))
    paste_png(c, "01_Indicator/WB/01_icon_indi_wbl_auto.png", (74, 1))
    paste_png(c, "01_Indicator/Quality/01_icon_indi_quality_f.png", (136, 1))
    paste_png(c, "01_Indicator/Metering/01_icon_indi_metering_center.png", (198, 1))
    d.text((642, 10), "576", font=fnt(22), fill=(255, 255, 255, 255))
    paste_png(c, "01_Indicator/Battery/01_icon_indi_battery04.png", (747, 8))

    # Histogram bottom-left (y=324, exact stock NX2000 coordinate) + Focus brackets center
    paste_png(c, "03.Common/03_Histogram_bg.png", (24, 318))
    hx = 32
    for i in range(60):
        hh = int(42 * abs(__import__("math").sin(i * 0.14)) + 8)
        d.rectangle([hx + i * 2, 405 - hh, hx + i * 2 + 1, 405], fill=(235, 238, 242, 210))
    paste_png(c, "03.Common/03_focus_red_frame.png", (364, 204))

    # Bottom LiveView translucent strip matching slp_edc_liveview.edc coordinates
    paste_png(c, "03.Common/03_infobar_bg.png", (0, 421))
    d.text((28, 441), "A", font=fnt(24), fill=(255, 255, 255, 255))
    d.text((187, 441), "1/1000s", font=fnt(22), fill=(255, 255, 255, 255))
    paste_png(c, "03.Common/03_shutter_speed_focus_underline.png", (188, 470))
    d.text((276, 441), "F1.4", font=fnt(22), fill=(255, 255, 255, 255))
    paste_png(c, "03.Common/03_indicator_EVF.png", (331, 430))
    paste_png(c, "03.Common/03_indicator_EVF_indicator.png", (405, 448))
    d.text((545, 441), "ISO 64", font=fnt(22), fill=(255, 255, 255, 255))
    c.convert("RGB").save(PREV / "preview_lv_hud.png")


def main() -> None:
    PREV.mkdir(parents=True, exist_ok=True)
    render_smart_panel()
    render_menu()
    render_liveview()
    print("Rendered all 3 simulated 800x480 Leica UI previews in", PREV)


if __name__ == "__main__":
    main()
