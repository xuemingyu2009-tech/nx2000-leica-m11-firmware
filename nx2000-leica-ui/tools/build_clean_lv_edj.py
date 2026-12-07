#!/usr/bin/env python3
"""Generate a clean Samsung LiveView .edj overlay (sdcard_m11_b/slp_edc_liveview.edj).

Hides Samsung's LiveView HUD clutter (mode badge [P], left 4 circle buttons,
TWL electronic leveler, top icons, bottom bar/EV/shutter/aperture/ISO, histogram,
distance scale) by moving those swallow parts off-screen with visible=0 and
mouse_events=0, while preserving autofocus brackets (FOCUSBOX/TARGET/AFSIZE),
GRID_LINE (toggled via prefman 0x274), and movie recording indicators.
"""

from __future__ import annotations

import os
import struct
import sys
from pathlib import Path
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eet_tool import EetFile, decode_chk, encode_chk, eet_img_to_pil  # noqa: E402

PROJECT_ROOT = Path(__file__).resolve().parent.parent
SRC_EDJ = PROJECT_ROOT / "stock_rootfs/usr/share/edje/di-camera-app-nx2000/slp_edc_liveview.edj"
DST_EDJ = PROJECT_ROOT / "sdcard_m11_b/slp_edc_liveview.edj"
SRC_STYLE_EDJ = PROJECT_ROOT / "stock_rootfs/usr/share/edje/di-camera-app-nx2000/nx_style.edj"
DST_STYLE_EDJ = PROJECT_ROOT / "sdcard_m11_b/nx_style_clean.edj"


EV_BAR_NAMES = [
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_09",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_08",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_07",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_06",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_05",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_04",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_03",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_02",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_M_01",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_ZERO",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_01",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_02",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_03",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_04",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_05",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_06",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_07",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_08",
    "WIDGET_ITEM_LIVEVIEW_EV_BAR_P_09",
]


def probe_pos_for_part(name: str) -> tuple[int, int] | None:
    """Embed Samsung's native 60fps zero-CPU hardware EV meter seamlessly INSIDE the center
    of our Leica LiveView bottom bar (x=323..476, y=436..479, centered at x=400)."""
    if name in EV_BAR_NAMES:
        idx = EV_BAR_NAMES.index(name)
        return (334 + idx * 7, 454)
    if name == "WIDGET_ITEM_LIVEVIEW_EV_STATE":
        return (323, 434)
    return None


def should_hide_part(name: str) -> bool:
    if probe_pos_for_part(name) is not None:
        return False
    exact = {
        "WIDGET_ITEM_LIVEVIEW_MODE",
        "WIDGET_ITEM_LIVEVIEW_SUB_MODE",
        "WIDGET_ITEM_LIVEVIEW_SHOT_TO_LINK",
        "WIDGET_ITEM_LIVEVIEW_TEXT_DATE_TIME",
        "WIDGET_ITEM_LIVEVIEW_AM_PM",
        "WIDGET_ITEM_LIVEVIEW_COLON",
        "WIDGET_ITEM_LIVEVIEW_TEXT_REMAIN_COUNT",
        "WIDGET_ITEM_LIVEVIEW_REMAIN_COUNT_BOX",
        "WIDGET_ITEM_LIVEVIEW_TEXT_NO_CARD",
        "WIDGET_ITEM_LIVEVIEW_NO_CARD",
        "WIDGET_ITEM_LIVEVIEW_BATTERY",
        "WIDGET_ITEM_LIVEVIEW_LEFT_ONE",
        "WIDGET_ITEM_LIVEVIEW_LEFT_TWO",
        "WIDGET_ITEM_LIVEVIEW_HISTOGRAM_BG",
        "WIDGET_ITEM_LIVEVIEW_HANDSHAKE",
        "WIDGET_ITEM_LIVEVIEW_HANDSHAKE_3_2",
        "WIDGET_ITEM_LIVEVIEW_DOWNINFO_BG",
        "WIDGET_ITEM_LIVEVIEW_MENU_BTN",
        "WIDGET_ITEM_LIVEVIEW_MENU_BTN2",
        "WIDGET_ITEM_LIVEVIEW_HALF_SHUTTER",
        "WIDGET_ITEM_LIVEVIEW_PULL_UP",
        "WIDGET_ITEM_LIVEVIEW_TEXT_SSPEED_BG",
        "WIDGET_ITEM_LIVEVIEW_TEXT_SSPEED",
        "WIDGET_ITEM_LIVEVIEW_S_UNDERLINE",
        "WIDGET_ITEM_LIVEVIEW_TEXT_APERTURE_BG",
        "WIDGET_ITEM_LIVEVIEW_TEXT_APERTURE",
        "WIDGET_ITEM_LIVEVIEW_A_UNDERLINE",
        "WIDGET_ITEM_LIVEVIEW_EV_BG",
        "WIDGET_ITEM_LIVEVIEW_EV_INDICATOR",
        "WIDGET_ITEM_LIVEVIEW_TEXT_BULB_TIME",
        "WIDGET_ITEM_LIVEVIEW_ISO_FOCUS_BG",
        "WIDGET_ITEM_LIVEVIEW_ISO_BG",
        "WIDGET_ITEM_LIVEVIEW_TEXT_ISO",
        "WIDGET_ITEM_LIVEVIEW_AEL_AFL",
        "WIDGET_ITEM_LIVEVIEW_CUSTOM1",
        "WIDGET_ITEM_LIVEVIEW_SCENESELECT",
        "WIDGET_ITEM_LIVEVIEW_CUSTOM2",
        "WIDGET_COMMON_LEFT_BTN_CUSTOM_NOR",
        "WIDGET_ITEM_LIVEVIEW_CAF_BTN",
        "WIDGET_ITEM_LIVEVIEW_SLIDE_MINUS",
        "WIDGET_ITEM_LIVEVIEW_SLIDE_PLUS",
        "WIDGET_ITEM_LIVEVIEW_MF_ASSIT_BG",
        "WIDGET_ITEM_MOVIE_ICON_REC",
        "WIDGET_ITEM_MOVIE_ICON_PAUSE",
        "WIDGET_ITEM_LIVEVIEW_TEXT_SELECTION_AF_GUIDE",
        "WIDGET_ITEM_SELECTION_AF_TITLE_BG",
        "WIDGET_ITEM_LIVEVIEW_AFSIZE_TITLE",
        "WIDGET_ITEM_HELP_DIV_LINE",
        "WIDGET_ITEM_HELP_INFO",
        "WIDGET_ITEM_LIVEVIEW_AFSIZE_BACK",
        "WIDGET_ITEM_LIVEVIEW_AFSIZE_OK",
    }
    if name in exact:
        return True
    prefixes = (
        "WIDGET_ITEM_LIVEVIEW_MONTH_",
        "WIDGET_ITEM_LIVEVIEW_DAY_",
        "WIDGET_ITEM_LIVEVIEW_YEAR_",
        "WIDGET_ITEM_LIVEVIEW_SLASH_",
        "WIDGET_ITEM_LIVEVIEW_HOUR_",
        "WIDGET_ITEM_LIVEVIEW_MIN_",
        "WIDGET_ITEM_LIVEVIEW_REMAIN_COUNT_",
        "WIDGET_ITEM_LIVEVIEW_GPS_",
        "WIDGET_ITEM_LIVEVIEW_MOVIE_GPS_",
        "WIDGET_ITEM_LIVEVIEW_RIGHT_",
        "WIDGET_ITEM_LIVEVIEW_EV_BAR_",
        "WIDGET_ITEM_LIVEVIEW_DISTANCE_SCALE_",
        "WIDGET_ITEM_LIVEVIEW_TEXT_DISTANCE_SCALE_",
        "WIDGET_ITEM_LIVEVIEW_MF_DISTANCE_",
        "WIDGET_ITEM_LIVEVIEW_WIFI_",
        "WIDGET_ITEM_LIVEVIEW_TEXT_WIFI_",
        "WIDGET_ITEM_IMAGE_03_TWL_",
    )
    return name.startswith(prefixes)


def hide_desc(ed, dicts: list[str]) -> None:
    ed.set_uint8("visible", 0)
    ed.set_int("min.w", 0, dicts)
    ed.set_int("min.h", 0, dicts)
    ed.set_int("max.w", 0, dicts)
    ed.set_int("max.h", 0, dicts)
    ed.set_int("rel1.offset_x", 1200, dicts)
    ed.set_int("rel1.offset_y", 1200, dicts)
    ed.set_int("rel2.offset_x", 1200, dicts)
    ed.set_int("rel2.offset_y", 1200, dicts)


def main() -> None:
    ef = EetFile.load(str(SRC_EDJ))
    dicts = ef.dicts
    col1 = decode_chk(ef.get_bytes("edje/collections/1"), dicts)
    parts = [c for c in col1[0].children if c.key == "parts" and c.children]

    hidden = []
    probed = []
    ghosted = []
    for pn in parts:
        ep = pn.children[0].children[0].children[0]
        nm = ep.get_str("name", dicts)
        if nm == "WIDGET_ITEM_LIVEVIEW_TOUCH_AF_BTN":
            # Keep visible=1 & mouse_events=1 so physical REC -> (193,36) clicks it,
            # while Edje color RGBA=(0,0,0,0) makes the white [MF+] icon 100% invisible!
            ep.set_uint8("mouse_events", 1)
            for dd in ep.find_all("default_desc") + ep.find_all("other"):
                if dd.children:
                    d = dd.children[0]
                    if d.find_child("color.a") is not None:
                        d.set_uint8("color.r", 0)
                        d.set_uint8("color.g", 0)
                        d.set_uint8("color.b", 0)
                        d.set_uint8("color.a", 0)
            ghosted.append(nm)
            continue
        ppos = probe_pos_for_part(nm)
        if ppos is not None:
            ep.set_uint8("mouse_events", 0)
            for dd in ep.find_all("default_desc") + ep.find_all("other"):
                if dd.children:
                    d = dd.children[0]
                    d.set_uint8("visible", 1)
                    d.set_int("rel1.offset_x", ppos[0], dicts)
                    d.set_int("rel1.offset_y", ppos[1], dicts)
            probed.append(nm)
            continue
        if not should_hide_part(nm):
            continue
        ep.set_uint8("mouse_events", 0)
        for dd in ep.find_all("default_desc") + ep.find_all("other"):
            if dd.children:
                hide_desc(dd.children[0], dicts)
        hidden.append(nm)

    ef.set_bytes("edje/collections/1", encode_chk(col1))
    ef.save(str(DST_EDJ))

    # Verify round-trip load and modified parts
    v_ef = EetFile.load(str(DST_EDJ))
    v_col1 = decode_chk(v_ef.get_bytes("edje/collections/1"), v_ef.dicts)
    v_parts = [c for c in v_col1[0].children if c.key == "parts" and c.children]
    assert len(v_parts) == len(parts), f"part count mismatch {len(v_parts)} != {len(parts)}"
    for pn in v_parts:
        ep = pn.children[0].children[0].children[0]
        nm = ep.get_str("name", v_ef.dicts)
        ppos = probe_pos_for_part(nm)
        if ppos is not None:
            dd = ep.find_all("default_desc")[1].children[0]
            assert dd.find_child("visible").raw == b"\x01", f"{nm} probe visible not 1"
            assert dd.get_int("rel1.offset_x") == ppos[0], f"{nm} probe x mismatch"
            assert dd.get_int("rel1.offset_y") == ppos[1], f"{nm} probe y mismatch"
        elif should_hide_part(nm):
            dd = ep.find_all("default_desc")[1].children[0]
            assert dd.find_child("visible").raw == b"\x00", f"{nm} visible not 0"
            assert dd.get_int("rel1.offset_x") == 1200, f"{nm} rel1.offset_x not 1200"
    print(f"OK: {DST_EDJ} ({DST_EDJ.stat().st_size} bytes), hid {len(hidden)}/{len(parts)}, probed {len(probed)} EV parts")

    # Also build clean nx_style_clean.edj: identical to stock nx_style.edj EXCEPT
    # elm/button/base/button_circle background images (id=51 03_left_btn_nor.png,
    # id=52 03_left_btn_tou.png) are 78x78 transparent so the LiveView [MF+] button
    # leaves ZERO blank circle while keeping its 78x78 hitbox intact for REC -> 5x MF+!
    st_ef = EetFile.load(str(SRC_STYLE_EDJ))
    trans78 = Image.new("RGBA", (78, 78), (0, 0, 0, 0))
    st_ef.replace_image(51, trans78)
    st_ef.replace_image(52, trans78)
    st_ef.save(str(DST_STYLE_EDJ))

    v_st = EetFile.load(str(DST_STYLE_EDJ))
    for idx in (51, 52):
        im, _ = eet_img_to_pil(v_st.get_bytes(f"edje/images/{idx}"))
        assert im.size == (78, 78), f"nx_style img {idx} bad size {im.size}"
        assert im.getextrema()[3][1] == 0, f"nx_style img {idx} not transparent"
    print(f"OK: {DST_STYLE_EDJ} ({DST_STYLE_EDJ.stat().st_size} bytes), cleared button_circle imgs 51 & 52")


if __name__ == "__main__":
    main()
