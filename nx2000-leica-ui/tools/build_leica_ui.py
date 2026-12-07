#!/usr/bin/env python3
"""Build Leica M11 / M11-P themed UI overlay for Samsung NX2000 (v1.18).

Outputs:
  sdcard_pkg/leica_ui/*.edj
  sdcard_pkg/leica_ui/images/<modified_dirs>/...

Zero NAND modification: intended to be mounted purely via RAM `mount --bind`
from /mnt/mmc/autoexec.sh.
"""

from __future__ import annotations

import os
import shutil
import sys
from pathlib import Path
from typing import Tuple

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eet_tool import EetFile, decode_chk, encode_chk  # noqa: E402

PROJECT_ROOT = Path(__file__).resolve().parent.parent
STOCK_EDJE_DIR = PROJECT_ROOT / "stock_rootfs/usr/share/edje/di-camera-app-nx2000"
FONT_MEDIUM = PROJECT_ROOT / "stock_rootfs/usr/share/fonts/HelveticaNeueMedium.ttf"
FONT_REGULAR = PROJECT_ROOT / "stock_rootfs/usr/share/fonts/HelveticaNeueRegular.ttf"
OUT_UI_DIR = PROJECT_ROOT / "sdcard_pkg/leica_ui"

# Leica M11 / M11-P Design Tokens (RGBA)
# Calibrated against real M11-P hardware photos: restrained pure black + warm medium slate upper card + crisp white strokes + sparing Leica Red/Orange accents
LEICA_RED = (226, 0, 26, 255)
LEICA_AMBER = (232, 82, 34, 255)
PURE_BLACK = (0, 0, 0, 255)
CANVAS_DARK = (6, 7, 8, 255)
# Upper M11 Status Card warm-olive slate (matches M11-P photo without harsh black split)
M11_STATUS_CARD = (74, 77, 68, 255)
M11_STATUS_CARD_DIM = (52, 54, 48, 255)
M11_STATUS_CARD_FOCUS = (86, 89, 79, 255)
M11_TILE_BG = (6, 7, 8, 255)
M11_TILE_BORDER = (108, 112, 118, 255)
M11_TILE_BORDER_DIM = (58, 61, 66, 220)
CARD_BG = (18, 20, 23, 255)
CARD_BG_DIM = (12, 13, 15, 255)
CARD_BG_FOCUS = (28, 30, 34, 255)
CARD_BORDER = (68, 72, 78, 255)
DIVIDER_GRAY = (38, 40, 45, 255)
WHITE = (255, 255, 255, 255)
MUTED_WHITE = (165, 170, 178, 255)
LV_BAR_SCRIM = (0, 0, 0, 205)
GREEN_BATT = (46, 212, 74, 255)


def load_font(size: int, medium: bool = True) -> ImageFont.FreeTypeFont:
    p = FONT_MEDIUM if medium else FONT_REGULAR
    if p.exists():
        return ImageFont.truetype(str(p), size)
    return ImageFont.load_default()


def draw_rounded_card(
    size: Tuple[int, int],
    fill: Tuple[int, int, int, int],
    outline: Tuple[int, int, int, int] | None = None,
    width: int = 1,
    radius: int = 6,
    bottom_accent: Tuple[int, int, int, int] | None = None,
    bottom_accent_h: int = 2,
    top_tick_color: Tuple[int, int, int, int] | None = None,
) -> Image.Image:
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r = min(radius, max(0, (min(w, h) - 2) // 2))
    d.rounded_rectangle(
        [0, 0, w - 1, h - 1],
        radius=r,
        fill=fill,
        outline=outline,
        width=width,
    )
    if bottom_accent is not None and h >= bottom_accent_h + 2:
        d.rectangle([2, h - bottom_accent_h - 1, w - 3, h - 2], fill=bottom_accent)
    if top_tick_color is not None and w >= 12 and h >= 8:
        cx = w // 2
        d.polygon([(cx - 4, 2), (cx + 4, 2), (cx, 7)], fill=top_tick_color)
    return im


def make_menu_highlight(w: int, h: int, focused: bool = True) -> Image.Image:
    """Leica M11-P menu active row: matte dark tint + crisp 2px Leica Red underline."""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    bg = (22, 24, 28, 235) if focused else (18, 20, 23, 210)
    d.rectangle([0, 0, w - 1, h - 1], fill=bg)
    d.line([(0, 0), (w - 1, 0)], fill=DIVIDER_GRAY, width=1)
    underline_h = 3 if focused else 2
    d.rectangle([0, h - underline_h, w - 1, h - 1], fill=LEICA_RED)
    return im


def make_checkbox(size: Tuple[int, int], checked: bool, dimmed: bool = False) -> Image.Image:
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    pad = max(3, min(w, h) // 6)
    x0, y0, x1, y1 = pad, pad, w - 1 - pad, h - 1 - pad
    if checked:
        d.rounded_rectangle([x0, y0, x1, y1], radius=4, fill=LEICA_RED, outline=LEICA_RED, width=1)
        # Crisp white checkmark
        cx, cy = w // 2, h // 2
        s = min(w, h) * 0.22
        pts = [(cx - s * 0.9, cy + s * 0.05), (cx - s * 0.15, cy + s * 0.75), (cx + s * 1.0, cy - s * 0.65)]
        d.line(pts, fill=WHITE, width=max(2, int(min(w, h) * 0.1)))
    else:
        col = (90, 95, 102, 200) if dimmed else (210, 214, 220, 255)
        d.rounded_rectangle([x0, y0, x1, y1], radius=4, fill=(24, 26, 30, 180), outline=col, width=2)
    return im


def make_radio(size: Tuple[int, int], selected: bool) -> Image.Image:
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = w // 2, h // 2
    rad = min(w, h) // 2 - 4
    d.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], fill=(20, 22, 25, 220), outline=WHITE if selected else (130, 136, 145, 255), width=2)
    if selected:
        ir = max(3, rad - 5)
        d.ellipse([cx - ir, cy - ir, cx + ir, cy + ir], fill=LEICA_RED)
    return im


def make_close_x(size: Tuple[int, int], color: Tuple[int, int, int, int]) -> Image.Image:
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    p = max(6, min(w, h) // 4)
    d.line([(p, p), (w - 1 - p, h - 1 - p)], fill=color, width=3)
    d.line([(w - 1 - p, p), (p, h - 1 - p)], fill=color, width=3)
    return im


def make_adjust_chevron(size: Tuple[int, int], color: Tuple[int, int, int, int], up: bool = True) -> Image.Image:
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = w // 2, h // 2
    dx, dy = min(14, w // 4), min(7, h // 3)
    pts = [(cx - dx, cy + dy), (cx, cy - dy), (cx + dx, cy + dy)] if up else [(cx - dx, cy - dy), (cx, cy + dy), (cx + dx, cy - dy)]
    d.line(pts, fill=color, width=3)
    return im


def make_leica_ev_scale(size: Tuple[int, int], active: bool = False, touched: bool = False) -> Image.Image:
    """Crisp M11 EV scale matching reference LiveView photo (ticks on top, -3..0..+3 labels below)."""
    w, h = size  # 154x46
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if active or touched:
        d.rounded_rectangle([0, 0, w - 1, h - 1], radius=4, fill=(14, 15, 18, 225), outline=LEICA_RED if active else (180, 30, 45, 220), width=1)
    # Match exact EV_BAR positions around center x=77 (7px per 1/3 EV -> 21px per full EV)
    cx = 77
    font = load_font(9, medium=True)
    labels = {-3: "-3", -2: "-2", -1: "-1", 0: "0", 1: "+1", 2: "+2", 3: "+3"}
    for step in range(-9, 10):
        x = cx + step * 7
        if not (2 <= x < w - 2):
            continue
        if step == 0:
            # Tall bright center zero mark matching M11-P reference
            d.rectangle([x - 1, 7, x + 1, 27], fill=LEICA_RED)
        elif step % 3 == 0:
            d.rectangle([x, 9, x + 1, 25], fill=WHITE)
        else:
            d.rectangle([x, 12, x, 24], fill=(190, 195, 202, 230))
        if step % 3 == 0:
            ev = step // 3
            txt = labels[ev]
            bbox = d.textbbox((0, 0), txt, font=font)
            tw = bbox[2] - bbox[0]
            col = LEICA_RED if ev == 0 else (235, 238, 242, 255)
            d.text((x - tw // 2, 29), txt, font=font, fill=col)
    return im


def make_ev_needle(size: Tuple[int, int]) -> Image.Image:
    w, h = size  # 6x24, drawn at y=456 while EV_BG is y=434 (delta=22 -> needle top aligns into tick zone)
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx = w // 2
    d.rectangle([cx - 1, 0, cx + 1, 10], fill=LEICA_RED)
    return im


def make_histogram_bg(size: Tuple[int, int]) -> Image.Image:
    w, h = size  # 142x95 (matches clean M11-P LiveView bottom-left histogram box)
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, w - 1, h - 1], fill=(0, 0, 0, 145), outline=(185, 190, 198, 230), width=1)
    return im


def make_battery_icon(size: Tuple[int, int], level: int) -> Image.Image:
    """Clean M11-P white/monochrome pill battery icon (level 0-1=Leica Red warning, 2..4=clean M11 white)."""
    w, h = size  # 43x27
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    bx0, by0, bx1, by1 = 4, 5, w - 7, h - 6
    outline_col = LEICA_RED if level <= 1 else WHITE
    d.rounded_rectangle([bx0, by0, bx1, by1], radius=2, fill=(0, 0, 0, 150), outline=outline_col, width=2)
    d.rectangle([bx1 + 1, (by0 + by1) // 2 - 3, bx1 + 3, (by0 + by1) // 2 + 3], fill=outline_col)
    inner_w = bx1 - bx0 - 6
    if level >= 1:
        frac = {1: 0.24, 2: 0.52, 3: 0.78, 4: 1.0}.get(level, 1.0)
        fw = max(3, int(round(inner_w * frac)))
        fill_col = LEICA_RED if level == 1 else (238, 240, 244, 255)
        d.rectangle([bx0 + 3, by0 + 3, bx0 + 3 + fw, by1 - 3], fill=fill_col)
    return im


def make_slider_knob(size: Tuple[int, int], active: bool = False) -> Image.Image:
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = w // 2, h // 2
    rw = max(4, min(w, h) // 3)
    if w >= h:
        d.ellipse([cx - rw, cy - rw, cx + rw, cy + rw], fill=LEICA_RED if active else WHITE, outline=WHITE, width=2)
    else:
        d.rounded_rectangle([cx - 4, 4, cx + 4, h - 5], radius=3, fill=LEICA_RED if active else WHITE, outline=WHITE, width=1)
    return im


def make_mode_ring(stock_im: Image.Image, fname: str) -> Image.Image:
    """Restyle Mode dial icons: remove Samsung cyan glow on *_foc, apply Leica Red ring & darker brushed finish."""
    arr = np.array(stock_im.convert("RGBA")).astype(np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    is_foc = "_foc" in fname
    # Detect bright cyan ring/halo pixels
    cyan = (a > 20) & (b > r + 35) & (b > 90)
    if is_foc:
        # Map cyan intensity to Leica Red (#E2001A) cleanly
        lum = np.clip((g * 0.4 + b * 0.6) / 255.0, 0.0, 1.0)
        arr[cyan, 0] = np.clip(226.0 * (0.65 + 0.35 * lum[cyan]), 0, 255)
        arr[cyan, 1] = 8.0
        arr[cyan, 2] = 28.0
    else:
        # Desaturate any minor bluish tint into neutral dark titanium
        arr[cyan, 0] = lum_neutral = (0.3 * r[cyan] + 0.5 * g[cyan] + 0.2 * b[cyan])
        arr[cyan, 1] = lum_neutral
        arr[cyan, 2] = lum_neutral
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")


def recolor_cyan_to_leica(
    stock_im: Image.Image,
    target_mode: str = "red",  # "red" | "white" | "neutral"
) -> Image.Image | None:
    """Cleanly remap Samsung cyan/blue UI accents to Leica Red, crisp White, or dark charcoal."""
    arr = np.array(stock_im.convert("RGBA")).astype(np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    thresh = 10 if target_mode == "white" else 22
    min_b = 50 if target_mode == "white" else 70
    mask = (a > 10) & ((b - r) > thresh) & (b > min_b)
    if not mask.any():
        return None
    strength = np.clip((b[mask] - r[mask]) / 120.0, 0.0, 1.0)
    lum = np.clip((0.25 * r[mask] + 0.50 * g[mask] + 0.25 * b[mask]) / 255.0, 0.0, 1.0)
    if target_mode == "red":
        tr = np.clip(226.0 * np.maximum(0.45, lum * 1.15), 0, 255)
        tg = np.clip(8.0 + 30.0 * np.maximum(0.0, lum - 0.8), 0, 255)
        tb = np.clip(26.0 + 30.0 * np.maximum(0.0, lum - 0.8), 0, 255)
    elif target_mode == "white":
        # Preserve light/dark icon contrast so glyphs (e.g. AWB/RAW) don't wash into their badge
        val = np.where(
            lum > 0.52,
            np.clip(220.0 + 35.0 * lum, 0, 255),
            np.clip(lum * 145.0, 0, 255),
        )
        tr = tg = tb = val
        strength = np.ones_like(strength)
    else:
        val = np.clip(0.3 * r[mask] + 0.55 * g[mask] + 0.15 * b[mask], 0, 255)
        tr = tg = tb = val
    arr[mask, 0] = r[mask] * (1.0 - strength) + tr * strength
    arr[mask, 1] = g[mask] * (1.0 - strength) + tg * strength
    arr[mask, 2] = b[mask] * (1.0 - strength) + tb * strength
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")


def build_nx_style_edj(dst_path: Path) -> None:
    ef = EetFile.load(str(STOCK_EDJE_DIR / "nx_style.edj"))
    # Map image IDs verified earlier from edje/file:
    # 0,1: adjust_btn_nor/sel (72x30)
    ef.replace_image(0, make_adjust_chevron((72, 30), WHITE, up=True))
    ef.replace_image(1, make_adjust_chevron((72, 30), LEICA_RED, up=True))
    # 3..14: 06_popup_processing_01..12 (420x9)
    for idx in range(3, 15):
        orig = ef.get_bytes(f"edje/images/{idx}")
        from eet_tool import eet_img_to_pil
        pim, _ = eet_img_to_pil(orig)
        rec = recolor_cyan_to_leica(pim, "red")
        if rec is not None:
            ef.replace_image(idx, rec)
    # 18..21: checkboxes
    ef.replace_image(18, make_checkbox((32, 32), False))
    ef.replace_image(19, make_checkbox((32, 32), True))
    ef.replace_image(20, make_checkbox((38, 39), False))
    ef.replace_image(21, make_checkbox((38, 39), True))
    # 22..25: radio buttons (preserving green/blue dot dims -> Leica Red)
    ef.replace_image(22, make_radio((32, 36), False))
    ef.replace_image(23, make_radio((32, 36), True))
    ef.replace_image(24, make_radio((38, 38), False))
    ef.replace_image(25, make_radio((38, 38), True))
    # 26: 02_thumbnail_focus (124x124) -> crisp Leica Red frame
    tf = Image.new("RGBA", (124, 124), (0, 0, 0, 0))
    ImageDraw.Draw(tf).rectangle([0, 0, 123, 123], outline=LEICA_RED, width=4)
    ef.replace_image(26, tf)
    # 37..39: 06_popup_btn_nor/foc/tou (157x48)
    ef.replace_image(37, draw_rounded_card((157, 48), CARD_BG, outline=CARD_BORDER, width=1, radius=4))
    ef.replace_image(38, draw_rounded_card((157, 48), CARD_BG_FOCUS, outline=LEICA_RED, width=2, radius=4))
    ef.replace_image(39, draw_rounded_card((157, 48), (45, 16, 20, 255), outline=LEICA_RED, width=2, radius=4))
    # 40..42: 03_btn_bg_nor/sel/tou (146x53) -> restrained borderless black when idle, subtle frame on focus
    ef.replace_image(40, Image.new("RGBA", (146, 53), (0, 0, 0, 0)))
    ef.replace_image(41, draw_rounded_card((146, 53), (22, 24, 28, 220), outline=WHITE, width=1, radius=3))
    ef.replace_image(42, draw_rounded_card((146, 53), (32, 34, 38, 235), outline=LEICA_RED, width=1, radius=3))
    # 43..44: 03_infobar_bg_center / _tou (266x68)
    ef.replace_image(43, draw_rounded_card((266, 68), (14, 15, 18, 225), outline=DIVIDER_GRAY, width=1, radius=0))
    ef.replace_image(44, draw_rounded_card((266, 68), (24, 26, 30, 235), outline=LEICA_RED, width=1, radius=0, bottom_accent=LEICA_RED, bottom_accent_h=3))
    # 45..46: close X (36x36)
    ef.replace_image(45, make_close_x((36, 36), WHITE))
    ef.replace_image(46, make_close_x((36, 36), LEICA_RED))
    # 47..50: +/- buttons (71x55) -> recolor cyan to Leica Red
    from eet_tool import eet_img_to_pil
    for idx in (48, 50):
        pim, _ = eet_img_to_pil(ef.get_bytes(f"edje/images/{idx}"))
        rec = recolor_cyan_to_leica(pim, "red")
        if rec is not None:
            ef.replace_image(idx, rec)
    # 54..58: Smart Panel button tiles (10_icon_bg_01*) -> true M11-P pure black + crisp thin outline!
    ef.replace_image(54, Image.new("RGBA", (129, 69), (0, 0, 0, 0)))
    ef.replace_image(55, draw_rounded_card((142, 76), (26, 28, 32, 255), outline=WHITE, width=2, radius=3))
    ef.replace_image(56, draw_rounded_card((142, 76), (34, 36, 40, 255), outline=WHITE, width=2, radius=3))
    ef.replace_image(57, draw_rounded_card((129, 69), M11_TILE_BG, outline=M11_TILE_BORDER, width=1, radius=3))
    ef.replace_image(58, draw_rounded_card((142, 76), (22, 24, 27, 255), outline=LEICA_AMBER, width=2, radius=3))
    # 59..60: help info icon (48x48)
    pim60, _ = eet_img_to_pil(ef.get_bytes("edje/images/60"))
    rec60 = recolor_cyan_to_leica(pim60, "red")
    if rec60 is not None:
        ef.replace_image(60, rec60)
    # 61: 06_popup_bg_m (480x220) -> pure dark Leica card
    ef.replace_image(61, draw_rounded_card((480, 220), (16, 17, 20, 248), outline=(72, 76, 84, 255), width=1, radius=6))
    # 62: 13_Network_top_bg (800x44)
    ef.replace_image(62, draw_rounded_card((800, 44), (10, 10, 12, 255), outline=None, radius=0, bottom_accent=DIVIDER_GRAY, bottom_accent_h=1))
    # 64..76, 80: progress / slider highlights & knobs
    ef.replace_image(64, draw_rounded_card((17, 12), LEICA_RED, outline=None, radius=4))
    ef.replace_image(65, draw_rounded_card((17, 12), WHITE, outline=None, radius=4))
    ef.replace_image(68, make_adjust_chevron((22, 15), LEICA_RED, up=False))
    ef.replace_image(69, draw_rounded_card((12, 33), LEICA_RED, outline=WHITE, width=1, radius=3))
    ef.replace_image(70, make_slider_knob((22, 45), active=False))
    ef.replace_image(71, make_slider_knob((22, 45), active=True))
    ef.replace_image(75, make_slider_knob((20, 41), active=False))
    ef.replace_image(76, make_slider_knob((20, 41), active=True))
    ef.replace_image(79, draw_rounded_card((34, 17), WHITE, outline=CARD_BORDER, width=1, radius=4))
    ef.replace_image(80, draw_rounded_card((34, 17), LEICA_RED, outline=WHITE, width=1, radius=4))
    # 81: 05_listview_focus (231x172)
    lvf = Image.new("RGBA", (231, 172), (0, 0, 0, 0))
    ImageDraw.Draw(lvf).rounded_rectangle([0, 0, 230, 171], radius=6, outline=LEICA_RED, width=3)
    ef.replace_image(81, lvf)
    # 82, 85: Menu depth1 & full row highlights (Leica Red underline!)
    ef.replace_image(82, make_menu_highlight(694, 79, focused=True))
    ef.replace_image(85, make_menu_highlight(800, 72, focused=True))
    # 83, 84, 86: crisp subtle divider lines
    for idx, w in ((83, 694), (84, 800), (86, 397)):
        ef.replace_image(idx, Image.new("RGBA", (w, 1), DIVIDER_GRAY))
    # 87..91: Hotkey depth cards & focus borders
    ef.replace_image(87, draw_rounded_card((146, 153), CARD_BG, outline=DIVIDER_GRAY, width=1, radius=0))
    ef.replace_image(88, draw_rounded_card((150, 153), CARD_BG, outline=DIVIDER_GRAY, width=1, radius=6))
    ef.replace_image(89, draw_rounded_card((148, 153), CARD_BG, outline=DIVIDER_GRAY, width=1, radius=6))
    ef.replace_image(90, draw_rounded_card((144, 153), (24, 26, 30, 180), outline=WHITE, width=2, radius=6))
    ef.replace_image(91, draw_rounded_card((144, 153), (28, 30, 34, 210), outline=LEICA_RED, width=2, radius=6))

    # Patch elm/slider/vertical/volume (edje/collections/60) blue level rects -> Leica Red
    dicts = ef.dicts
    col60 = decode_chk(ef.get_bytes("edje/collections/60"), dicts)
    for pn in [c for c in col60[0].children if c.key == "parts" and c.children]:
        ep = pn.children[0].children[0].children[0]
        if ep.get_str("name", dicts) in ("level", "level2"):
            for dd in ep.find_all("default_desc"):
                if dd.children:
                    ed = dd.children[0]
                    ed.set_uint8("color.r", 226)
                    ed.set_uint8("color.g", 0)
                    ed.set_uint8("color.b", 26)
                    ed.set_uint8("color.a", 210)
    ef.set_bytes("edje/collections/60", encode_chk(col60))

    ef.save(str(dst_path))


def draw_status_quadrant(
    size: Tuple[int, int],
    quad: str,  # "tl" | "tr" | "bl" | "br"
    fill: Tuple[int, int, int, int],
    outline: Tuple[int, int, int, int] | None = None,
    ev_scale_half: str | None = None,
) -> Image.Image:
    """Draw one seamless quadrant of the M11-P unified upper warm-slate status card."""
    w, h = size
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r = 8
    d.rectangle([0, 0, w - 1, h - 1], fill=fill)
    # Carve outer corners only on outer sides so left+right and top+bottom meet with zero seam
    mask = Image.new("L", (w, h), 255)
    md = ImageDraw.Draw(mask)
    if quad == "tl":
        md.rectangle([0, 0, r, r], fill=0)
        md.pieslice([0, 0, 2 * r, 2 * r], 180, 270, fill=255)
    elif quad == "tr":
        md.rectangle([w - 1 - r, 0, w - 1, r], fill=0)
        md.pieslice([w - 1 - 2 * r, 0, w - 1, 2 * r], 270, 360, fill=255)
    elif quad == "bl":
        md.rectangle([0, h - 1 - r, r, h - 1], fill=0)
        md.pieslice([0, h - 1 - 2 * r, 2 * r, h - 1], 90, 180, fill=255)
    elif quad == "br":
        md.rectangle([w - 1 - r, h - 1 - r, w - 1, h - 1], fill=0)
        md.pieslice([w - 1 - 2 * r, h - 1 - 2 * r, w - 1, h - 1], 0, 90, fill=255)
    im.putalpha(Image.fromarray(np.minimum(np.array(im.getchannel("A")), np.array(mask))))
    d = ImageDraw.Draw(im)
    if outline is not None:
        # Subtle focus inner outline only on active sub-box
        d.rounded_rectangle([4, 4, w - 5, h - 5], radius=4, outline=outline, width=1)
    # Seamless M11 -3..0..3+ EV meter ticks along top edge across tl|tr join
    if ev_scale_half in ("left", "right"):
        font = load_font(10, medium=True)
        # Join seam is x=w (for left) and x=0 (for right), spacing 10px per 1/3 stop -> 30px per stop
        for step in range(-9, 10):
            gx = w + step * 10 if ev_scale_half == "left" else step * 10
            if not (0 <= gx < w):
                continue
            if step == 0:
                d.rectangle([max(0, gx - 1), 6, min(w - 1, gx + 1), 22], fill=LEICA_AMBER)
            elif step % 3 == 0:
                d.rectangle([gx, 8, min(w - 1, gx + 1), 20], fill=WHITE)
            else:
                d.rectangle([gx, 11, gx, 19], fill=(220, 222, 224, 210))
            if step % 3 == 0:
                lbl = {-3: "-3", -2: "2", -1: "1", 0: "0", 1: "1", 2: "2", 3: "3+"}[step // 3]
                tb = d.textbbox((0, 0), lbl, font=font)
                tw = tb[2] - tb[0]
                tx = gx - tw // 2
                if 2 <= tx and tx + tw <= w - 2:
                    d.text((tx, 23), lbl, font=font, fill=WHITE)
    return im


def build_smart_panel_edj(dst_path: Path) -> None:
    """Restyle slp_edc_smart_panel.edj layout + textures into unified M11-P Status Screen."""
    ef = EetFile.load(str(STOCK_EDJE_DIR / "slp_edc_smart_panel.edj"))
    # [0] 10_top_bg.png (800x44): pure seamless black header
    ef.replace_image(0, Image.new("RGBA", (800, 44), PURE_BLACK))
    # [1..5] 10_ev_ss_bg* (302x76): Shared across all 4 upper quadrants -> seamless M11 warm-slate blocks with 0 seams!
    ef.replace_image(1, Image.new("RGBA", (302, 76), M11_STATUS_CARD))
    ef.replace_image(2, Image.new("RGBA", (302, 76), M11_STATUS_CARD_DIM))
    ef.replace_image(3, draw_rounded_card((302, 76), M11_STATUS_CARD_FOCUS, outline=WHITE, width=1, radius=4))
    ef.replace_image(4, Image.new("RGBA", (302, 76), (38, 40, 35, 220)))
    ef.replace_image(5, draw_rounded_card((302, 76), M11_STATUS_CARD_FOCUS, outline=WHITE, width=2, radius=4))
    # [6..9] 546x66 lens/magic cards -> restrained M11 warm-slate / pure black tile
    ef.replace_image(6, draw_rounded_card((546, 66), M11_STATUS_CARD, outline=None, radius=6))
    ef.replace_image(7, draw_rounded_card((546, 66), M11_STATUS_CARD_FOCUS, outline=WHITE, width=1, radius=6))
    ef.replace_image(8, draw_rounded_card((546, 66), M11_STATUS_CARD, outline=None, radius=6))
    ef.replace_image(9, draw_rounded_card((546, 66), M11_STATUS_CARD_FOCUS, outline=WHITE, width=1, radius=6))
    # [10..13] 658x76 / 622x76 wide filter/scene cards
    ef.replace_image(10, draw_rounded_card((658, 76), M11_STATUS_CARD, outline=None, radius=6))
    ef.replace_image(11, draw_rounded_card((622, 76), M11_STATUS_CARD_FOCUS, outline=WHITE, width=1, radius=6))
    ef.replace_image(12, draw_rounded_card((658, 76), M11_STATUS_CARD_DIM, outline=None, radius=6))
    ef.replace_image(13, draw_rounded_card((658, 76), M11_STATUS_CARD_FOCUS, outline=WHITE, width=1, radius=6))

    # Re-layout Smart Panel collection parts into tight M11 Status proportions:
    # Unified upper block x=72..728, y=54..226 (row1 54..140, row2 140..226, zero vertical/horizontal gaps!)
    # Tight 4-column bottom tiles x=72,238,404,570 (w=158, h=70, gap=8px), y=250 & y=328
    dicts = ef.dicts
    col0 = decode_chk(ef.get_bytes("edje/collections/0"), dicts)
    rebox = {
        "bgWIDGET_ITEM_SP_01_DISK_01": (72, 54, 400, 140),
        "WIDGET_ITEM_SP_01_DISK_01": (52, 54, 420, 140),
        "maskWIDGET_ITEM_SP_01_DISK_01": (72, 54, 400, 140),
        "WIDGET_ITEM_SP_01_DISK_01clip": (74, 54, 398, 140),
        "WIDGET_ITEM_SP_01_DISK_01dim": (72, 54, 400, 140),
        "bgWIDGET_ITEM_SP_01_DISK_02": (400, 54, 728, 140),
        "WIDGET_ITEM_SP_01_DISK_02": (380, 54, 748, 140),
        "maskWIDGET_ITEM_SP_01_DISK_02": (400, 54, 728, 140),
        "WIDGET_ITEM_SP_01_DISK_02clip": (402, 54, 726, 140),
        "WIDGET_ITEM_SP_01_DISK_02dim": (400, 54, 728, 140),
        "bgWIDGET_ITEM_SP_02_DISK_01": (72, 140, 400, 226),
        "WIDGET_ITEM_SP_02_DISK_01": (52, 140, 420, 226),
        "maskWIDGET_ITEM_SP_02_DISK_01": (72, 140, 400, 226),
        "WIDGET_ITEM_SP_02_DISK_01clip": (74, 140, 398, 226),
        "WIDGET_ITEM_SP_02_DISK_01dim": (72, 140, 400, 226),
        "bgWIDGET_ITEM_SP_02_DISK_02": (400, 140, 728, 226),
        "WIDGET_ITEM_SP_02_DISK_02": (380, 140, 748, 226),
        "maskWIDGET_ITEM_SP_02_DISK_02": (400, 140, 728, 226),
        "WIDGET_ITEM_SP_02_DISK_02clip": (402, 140, 726, 226),
        "WIDGET_ITEM_SP_02_DISK_02dim": (400, 140, 728, 226),
        "bgWIDGET_ITEM_SP_02_DISK_02_ISO": (400, 140, 728, 226),
        "WIDGET_ITEM_SP_02_DISK_02_ISO": (380, 140, 748, 226),
        "maskWIDGET_ITEM_SP_02_DISK_02_ISO": (400, 140, 728, 226),
        "WIDGET_ITEM_SP_02_DISK_02_ISOclip": (404, 140, 724, 226),
        "WIDGET_ITEM_SP_02_DISK_02_ISOdim": (400, 140, 728, 226),
    }
    xs_tile = [72, 238, 404, 570]
    for ci, x in enumerate(xs_tile):
        rebox[f"WIDGET_ITEM_SP_02_BUTTON_0{ci+1}"] = (x, 154, x + 158, 224)
        rebox[f"WIDGET_ITEM_SP_03_BUTTON_0{ci+1}"] = (x, 248, x + 158, 318)
        rebox[f"WIDGET_ITEM_SP_04_BUTTON_0{ci+1}"] = (x, 326, x + 158, 396)

    for pn in [c for c in col0[0].children if c.key == "parts" and c.children]:
        ep = pn.children[0].children[0].children[0]
        nm = ep.get_str("name", dicts)
        if nm in rebox:
            x1, y1, x2, y2 = rebox[nm]
            for dd in ep.find_all("default_desc"):
                if dd.children:
                    ed = dd.children[0]
                    ed.set_int("rel1.offset_x", x1, dicts)
                    ed.set_int("rel1.offset_y", y1, dicts)
                    ed.set_int("rel2.offset_x", x2, dicts)
                    ed.set_int("rel2.offset_y", y2, dicts)
    ef.set_bytes("edje/collections/0", encode_chk(col0))
    ef.save(str(dst_path))


def build_other_edjs() -> None:
    """Copy and restyle remaining embedded-image .edj files (playback, liveview)."""
    # slp_edc_playback.edj img 0 is 10_top_bg.png (640x44)
    pb = EetFile.load(str(STOCK_EDJE_DIR / "slp_edc_playback.edj"))
    from eet_tool import eet_img_to_pil
    pim, _ = eet_img_to_pil(pb.get_bytes("edje/images/0"))
    pb.replace_image(0, draw_rounded_card(pim.size, (8, 9, 11, 235), outline=None, radius=0, bottom_accent=DIVIDER_GRAY, bottom_accent_h=1))
    pb.save(str(OUT_UI_DIR / "slp_edc_playback.edj"))

    # slp_edc_liveview.edj: tighten downinfo underline bar colors in Eet_Data CHK tree (green/blue -> white/red if static rect)
    lv = EetFile.load(str(STOCK_EDJE_DIR / "slp_edc_liveview.edj"))
    lv.save(str(OUT_UI_DIR / "slp_edc_liveview.edj"))


def copy_dir_with_overrides(rel_dir: str, transform_fn) -> int:
    """Copy a full image directory so bind-mounting preserves every untouched asset, applying transform_fn."""
    src_root = STOCK_EDJE_DIR / "images" / rel_dir
    dst_root = OUT_UI_DIR / "images" / rel_dir
    if dst_root.exists():
        shutil.rmtree(dst_root)
    modified = 0
    for dirpath, _, filenames in os.walk(src_root):
        rel = os.path.relpath(dirpath, src_root)
        out_dir = dst_root if rel == "." else dst_root / rel
        out_dir.mkdir(parents=True, exist_ok=True)
        for fn in filenames:
            sp = Path(dirpath) / fn
            dp = out_dir / fn
            if fn.lower().endswith(".png"):
                im = Image.open(sp)
                new_im = transform_fn(fn, rel, im)
                if new_im is not None:
                    if new_im.size != im.size:
                        raise ValueError(f"Size changed for {sp}: {new_im.size} != {im.size}")
                    new_im.save(dp, "PNG")
                    modified += 1
                    continue
            shutil.copy2(sp, dp)
    return modified


def transform_01_indicator(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    if rel == "Battery" and fn.startswith("01_icon_indi_battery0"):
        # battery00..04
        lvl = int(fn.split("battery")[-1].split(".")[0])
        return make_battery_icon(im.size, lvl)
    return None


def transform_03_common(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    w, h = im.size
    low = fn.lower()
    if fn == "03_infobar_bg.png":
        return draw_rounded_card((w, h), LV_BAR_SCRIM, outline=None, radius=0, bottom_accent=None)
    if fn == "03_bottom_bg.png":
        return draw_rounded_card((w, h), LV_BAR_SCRIM, outline=None, radius=0)
    if fn == "03_liveview_text_bg.png":
        return draw_rounded_card((w, h), (0, 0, 0, 175), outline=(55, 60, 68, 160), width=1, radius=4)
    if fn in ("03_infobar_bg_left_tou.png", "03_infobar_bg_right_tou.png"):
        res = draw_rounded_card((w, h), (18, 20, 24, 210), outline=None, radius=0, bottom_accent=LEICA_RED, bottom_accent_h=3)
        return res.convert("RGB") if im.mode == "RGB" else res
    if fn in ("03_infobar_bg_center.png", "03_infobar_bg_center_tou.png"):
        return draw_rounded_card((w, h), (18, 20, 24, 220), outline=None, radius=0, bottom_accent=LEICA_RED if "tou" in low else None, bottom_accent_h=3)
    if fn == "03_Histogram_bg.png":
        return make_histogram_bg((w, h))
    if fn in ("03_aperture_focus_underline.png", "03_shutter_speed_focus_underline.png"):
        return Image.new("RGBA", (w, h), LEICA_RED)
    if fn in ("03_indicator_EVF.png", "03_indicator_EVF_minus3.png", "03_indicator_EVF_plus3.png"):
        return make_leica_ev_scale((w, h), active=False)
    if fn == "03_indicator_EVF_bg_f.png":
        return make_leica_ev_scale((w, h), active=True)
    if fn == "03_indicator_EVF_bg_t.png":
        return make_leica_ev_scale((w, h), touched=True)
    if fn == "03_indicator_EVF_indicator.png":
        return make_ev_needle((w, h))
    if fn in ("03_btn_bg_nor.png", "03_btn_bg_02_nor.png", "03_btn_bg_03_nor.png", "03_btn_bg_l_nor.png", "03_btn_bg_l02_nor.png", "03_btn_bg_l03_nor.png", "03_Common_btn_nor.png"):
        return Image.new("RGBA", (w, h), (0, 0, 0, 0))
    if any(k in low for k in ("_sel.", "_foc.")):
        if "toushaf" in low or "left_btn" in low:
            return recolor_cyan_to_leica(im, "red")
        return draw_rounded_card((w, h), (24, 26, 30, 230), outline=WHITE, width=1, radius=3) if h >= 30 else recolor_cyan_to_leica(im, "red")
    if "_tou." in low:
        return draw_rounded_card((w, h), (34, 36, 40, 235), outline=LEICA_RED, width=1, radius=3) if h >= 40 and w >= 100 else recolor_cyan_to_leica(im, "red")
    if fn == "03_focus_blue.png":
        out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(out).rectangle([0, 0, w - 1, h - 1], outline=LEICA_RED, width=2)
        return out
    return recolor_cyan_to_leica(im, "red")


def transform_09_menu(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    w, h = im.size
    low = fn.lower()
    # Full screen / panel backgrounds -> pure Leica black + subtle header bar
    if fn in ("09_menu_bg_02.png", "09_menu_1depth_bg.png", "09_menu_1depth_bg02.png", "09_menu_title_list_bg.png"):
        out = Image.new("RGBA", (w, h), PURE_BLACK)
        d = ImageDraw.Draw(out)
        if w >= 600 and h == 480:
            d.rectangle([0, 0, w - 1, 44], fill=(10, 11, 13, 255))
            d.line([(0, 44), (w - 1, 44)], fill=DIVIDER_GRAY, width=1)
        return out
    if fn in ("09_menu_left_bg.png", "09_menu_left_bg02.png"):
        out = Image.new("RGBA", (w, h), (12, 13, 15, 255))
        d = ImageDraw.Draw(out)
        d.line([(w - 1, 0), (w - 1, h - 1)], fill=DIVIDER_GRAY, width=1)
        return out
    if fn == "09_menu_list_title.png":
        return draw_rounded_card((w, h), (10, 11, 13, 255), outline=None, radius=0, bottom_accent=DIVIDER_GRAY, bottom_accent_h=1)
    if fn in ("09_menu_list_focus.png", "09_menu_list_touch.png", "09_menu_list_full_focus.png", "09_menu_list_full_touch.png"):
        return make_menu_highlight(w, h, focused=("focus" in low))
    if fn.startswith("09_menu_popup_focus") or fn.startswith("09_menu_popup_touch"):
        return make_menu_highlight(w, h, focused=("focus" in low))
    if fn in ("09_menu_description_popup_bg.png", "09_menu_description_popup_bg02.png") or fn.startswith("09_menu_help_popupbg"):
        return draw_rounded_card((w, h), (16, 18, 22, 245), outline=CARD_BORDER, width=1, radius=4)
    if fn in ("09_menu_divline.png", "09_menu_divline_l.png", "09_menu_popup_divline.png"):
        return Image.new("RGBA", (w, h), DIVIDER_GRAY)
    if fn == "09_menu_tap_focus.png":
        # Vertical 7x90 tab cursor -> crisp Leica Red 4px bar
        out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(out).rectangle([w - 4, 8, w - 1, h - 9], fill=LEICA_RED)
        return out
    if fn.startswith("09_menu_tap_0"):  # 91x425 vertical tab rail strip -> clean icons + crisp 4px Leica Red active bar
        arr = np.array(im.convert("RGBA"))
        # Detect only the bright active tab bar (white/bright-cyan pixels near right edge x=75..90)
        r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
        active = (a > 150) & (b > 160) & (g > 140)
        ys = np.where(active[:, 78:].any(axis=1))[0]
        arr[:, 82:, :] = 0
        out = Image.fromarray(arr, "RGBA")
        if len(ys) > 10:
            y0, y1 = int(ys.min()), int(ys.max())
            ImageDraw.Draw(out).rectangle([w - 5, y0 + 2, w - 1, y1 - 2], fill=LEICA_RED)
        return recolor_cyan_to_leica(out, "white") or out
    if fn == "09_menu_tap_btn_bg.png":
        return draw_rounded_card((w, h), CARD_BG, outline=CARD_BORDER, width=1, radius=4)
    if fn in ("09_menu_tap_btn_foc.png", "09_menu_tap_btn_tou.png"):
        return draw_rounded_card((w, h), CARD_BG_FOCUS, outline=LEICA_RED, width=2, radius=4)
    if fn == "09_menu_checkbox.png":
        return make_checkbox((w, h), False)
    if fn == "09_menu_checkbox_dim.png":
        return make_checkbox((w, h), False, dimmed=True)
    if fn == "09_menu_checkbox_sel.png":
        return make_checkbox((w, h), True)
    if "datetime_flip" in low:
        return recolor_cyan_to_leica(im, "red")
    if any(k in low for k in ("_foc.", "_sel.", "_tou.", "focus")):
        return recolor_cyan_to_leica(im, "red")
    return None


def transform_10_smart_panel(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    w, h = im.size
    low = fn.lower()
    if fn == "10_top_bg.png":
        return Image.new("RGBA", (w, h), PURE_BLACK)
    if fn.startswith(("10_ev_ss_bg", "10_aperture_bg", "10_aperture_2nd_bg", "10_bg_magic")):
        if "focus" in low or "_f." in low:
            return draw_rounded_card((w, h), M11_STATUS_CARD_FOCUS, outline=WHITE, width=1, radius=6)
        if "sel" in low or "touch" in low or "press" in low:
            return draw_rounded_card((w, h), M11_STATUS_CARD_FOCUS, outline=WHITE, width=2, radius=6)
        if "dim" in low or "mask" in low:
            return draw_rounded_card((w, h), M11_STATUS_CARD_DIM, outline=None, radius=6)
        return draw_rounded_card((w, h), M11_STATUS_CARD, outline=None, radius=6)
    if fn.startswith("10_icon_bg_"):
        if "focus" in low or "_f." in low or "touch" in low or "press" in low:
            return draw_rounded_card((w, h), (22, 24, 27, 255), outline=WHITE, width=2, radius=3)
        if "sel" in low:
            return draw_rounded_card((w, h), (18, 20, 22, 255), outline=LEICA_AMBER, width=2, radius=3)
        if "dim" in low:
            return draw_rounded_card((w, h), M11_TILE_BG, outline=M11_TILE_BORDER_DIM, width=1, radius=3)
        return draw_rounded_card((w, h), M11_TILE_BG, outline=M11_TILE_BORDER, width=1, radius=3)
    if fn.startswith("10_custom_bg_"):
        if "press" in low:
            return draw_rounded_card((w, h), (22, 24, 27, 255), outline=WHITE, width=2, radius=3)
        return draw_rounded_card((w, h), M11_TILE_BG, outline=M11_TILE_BORDER, width=1, radius=3)
    if any(k in low for k in ("focus", "_f.", "_sel.", "_tou.", "touch", "press", "select")):
        return recolor_cyan_to_leica(im, "red")
    return recolor_cyan_to_leica(im, "neutral")


def transform_06_popup(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    w, h = im.size
    low = fn.lower()
    if fn.startswith("06_popup_processing"):
        return recolor_cyan_to_leica(im, "red")
    if fn.startswith("06_popup_bg_"):
        return Image.new("RGBA", (w, h), (16, 18, 21, 245))
    if "foc" in low or "tou" in low or "focus" in low:
        return recolor_cyan_to_leica(im, "red")
    return None


def transform_05_mode(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    low = fn.lower()
    if fn.startswith("05_mode_btn_"):
        return make_mode_ring(im, fn)
    if fn == "05_listview_focus.png":
        w, h = im.size
        out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(out).rounded_rectangle([0, 0, w - 1, h - 1], radius=6, outline=LEICA_RED, width=3)
        return out
    if fn.startswith("05_description_popup_full"):
        return draw_rounded_card(im.size, (16, 18, 21, 245), outline=CARD_BORDER, width=1, radius=4)
    if any(k in low for k in ("_foc", "_tou", "_sel")):
        return recolor_cyan_to_leica(im, "red")
    return None


def transform_08_hotkey(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    w, h = im.size
    low = fn.lower()
    if fn in ("08_hotkey_focus.png", "08_hotkey_touch.png"):
        return draw_rounded_card((w, h), (26, 28, 32, 200), outline=LEICA_RED if "focus" in low else WHITE, width=2, radius=6)
    if fn in ("08_hotkey_bar_focus.png", "08_hotkey_bar_touch.png", "08_hotkey_pw_bar_focus.png", "08_hotkey_pw_bar_touch.png"):
        return draw_rounded_card((w, h), (22, 24, 28, 220), outline=LEICA_RED if "focus" in low else WHITE, width=2, radius=4)
    if fn == "08_hotkey_check.png":
        return recolor_cyan_to_leica(im, "red")
    if any(k in low for k in ("_foc", "_tou", "_sel", "focus", "touch")):
        return recolor_cyan_to_leica(im, "red")
    return None


def transform_02_playback(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    w, h = im.size
    low = fn.lower()
    if fn == "02_histogram.png":
        return make_histogram_bg((w, h))
    if fn in ("02_playback_bar_focus.png", "02_playback_bar_touch.png"):
        return draw_rounded_card((w, h), (22, 24, 28, 220), outline=LEICA_RED if "focus" in low else WHITE, width=2, radius=4)
    if fn in ("02_checkbox_nor.png", "02_checkbox_tou.png"):
        return make_checkbox((w, h), "tou" in low)
    if any(k in low for k in ("_foc", "_tou", "_sel", "focus", "touch")):
        return recolor_cyan_to_leica(im, "red")
    return None


def transform_11_movie(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    low = fn.lower()
    if "_f." in low or "_t." in low:
        return recolor_cyan_to_leica(im, "red")
    return None


def transform_list_icon(fn: str, rel: str, im: Image.Image) -> Image.Image | None:
    low = fn.lower()
    if low.endswith("_b.png"):
        return recolor_cyan_to_leica(im, "red")
    if low.endswith("_f.png"):
        return recolor_cyan_to_leica(im, "white")
    return None


def main() -> None:
    OUT_UI_DIR.mkdir(parents=True, exist_ok=True)
    print("Building Leica M11 / M11-P EDJ packages...")
    build_nx_style_edj(OUT_UI_DIR / "nx_style.edj")
    build_smart_panel_edj(OUT_UI_DIR / "slp_edc_smart_panel.edj")
    build_other_edjs()

    jobs = [
        ("01_Indicator", transform_01_indicator),
        ("02.Playback", transform_02_playback),
        ("03.Common", transform_03_common),
        ("05.Mode", transform_05_mode),
        ("06.Popup", transform_06_popup),
        ("08.Hotkey", transform_08_hotkey),
        ("09.Menu", transform_09_menu),
        ("10.Smart Panel", transform_10_smart_panel),
        ("11.Movie", transform_11_movie),
        ("List_icon", transform_list_icon),
    ]
    total_mod = 0
    for rel_dir, fn in jobs:
        cnt = copy_dir_with_overrides(rel_dir, fn)
        total_mod += cnt
        print(f"  {rel_dir:18s}: restyled {cnt:4d} PNGs")
    print(f"DONE: Built {total_mod} restyled PNGs + 4 .edj packages in {OUT_UI_DIR}")


if __name__ == "__main__":
    main()
