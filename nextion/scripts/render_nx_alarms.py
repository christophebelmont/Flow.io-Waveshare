#!/usr/bin/env python3
"""Preview pageAlarms from the SAME real 3D sprites as pageCfgMenu.

Rows reuse picture-0042 and native footer sprites (Home, Prev, Next).
The alarm-only background picture-0062 hides unused Config controls;
all existing picture IDs and alarm glyph assets stay unchanged. Alarm values and colours below are SAMPLE runtime
states, not data baked into the HMI. In production NextionDriver sets tL/tV
.bco from alarm severity and publishes the actual texts/icons.
"""
from pathlib import Path
import argparse
import tomllib
from PIL import Image, ImageDraw, ImageFont
from render_nx_config import NAVY, sample_text, nav

def rgb565(v):
    return (((v >> 11) & 31) * 255 // 31,
            ((v >> 5) & 63) * 255 // 63,
            (v & 31) * 255 // 31)

def render(source, preview):
    image_dir=source/"pictures"
    page=tomllib.loads((source/"pages/pageAlarms.page.toml").read_text(encoding="utf-8"))
    comp={x["name"]:x for x in page["component"]}
    config_bg=Image.open(image_dir/"picture-0042.png").convert("RGB")
    # Important: the Config bitmap ALREADY contains muted Back, Reboot
    # and Valid controls. Cover its entire footer and re-place ONLY the
    # correct three muted fallbacks; otherwise unwanted buttons remain.
    alarm_bg=config_bg.copy()
    footer=ImageDraw.Draw(alarm_bg)
    footer.rectangle((0,268,479,319),fill=NAVY)
    # The stock pager capsule spans 56 px; its old centre was x=201.
    # Place it at x=240 to match Prev / page count / Next positions.
    alarm_bg.paste(config_bg.crop((173,279,229,310)),(212,279))
    for kind,x,width in (("home",0,56),("prev",159,50),("next",271,50)):
        button=nav(kind,False,width,52)
        muted=Image.blend(button,Image.new("RGB",button.size,NAVY),0.36)
        alarm_bg.paste(muted,(x,268))
    # A true native HMI image, not just a one-off preview mock-up.
    alarm_bg.save(image_dir/"picture-0062.png",optimize=True)
    canvas=alarm_bg.copy()
    draw=ImageDraw.Draw(canvas)
    # Display representative runtime status colours f/o/neutral. The actual
    # dynamic state, severity and text come from the ESP32.
    examples=[
        ("Alarme 1", "f", 53925),
        ("Alarme 2", "o", 64520),
        ("Alarme 3", "", 12710),
        ("Alarme 4", "f", 53925),
        ("Alarme 5", "o", 64520),
        ("Alarme 6", "", 12710),
    ]
    for i,(label,status,bco) in enumerate(examples):
        left=comp[f"tL{i}"]
        value=comp[f"tV{i}"]
        color=rgb565(bco)
        for obj in (left,value) if status else (left,):
            x,y,w,h=[obj[p] for p in ("x","y","w","h")]
            draw.rectangle((x,y,x+w-1,y+h-1),fill=color)
        sample_text(canvas,left,label,size=23)
        if status:
            # Preview glyph is illustrative; the real font is Home_Icons_32.
            # Verify that font identity in test_nextion_alarms_preview.py.
            sample_text(canvas,value,status,size=22)
    for name in ("bHome","bPrev","bNext"):
        c=comp[name]
        sprite=Image.open(image_dir/(c["pic"]+".png")).convert("RGB")
        assert sprite.size==(c["w"],c["h"]),name
        canvas.paste(sprite,(c["x"],c["y"]))
    sample_text(canvas,comp["tPath"],"flow>alarmes",size=23)
    sample_text(canvas,comp["nPage"],"1",size=13)
    sample_text(canvas,comp["t0"],"/",size=13)
    sample_text(canvas,comp["nPages"],"3",size=13)
    preview.parent.mkdir(parents=True,exist_ok=True)
    canvas.save(preview,optimize=True)
    print("[NEXTION] Alarms preview from actual shared Config HMI sprites:",preview)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--source",type=Path,required=True)
    parser.add_argument("--preview",type=Path,required=True)
    args=parser.parse_args()
    render(args.source,args.preview)
