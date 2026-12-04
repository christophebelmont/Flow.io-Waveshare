#!/usr/bin/env python3
"""Stage an experimental 800x480 Anim Home, derived ONLY from the Origin HMI.

Never edit a versioned HMI, nxwright source, release or OTA manifest.
Input must be an nxwright extraction of Christophe's official 5/7-inch HMI.
Output is a separate disposable candidate. This is NOT a release builder.
"""
from __future__ import annotations

import argparse
import colorsys
import hashlib
import math
from pathlib import Path
from random import Random
import re
import shutil
import tomllib

from PIL import Image, ImageDraw, ImageFont, ImageFilter
from font_compat import load_font
from anim_reference_patches import assert_stationary_artwork_preserved
from anim_water_clean import clean_temperature_water
from anim_header_live import prepare_live_header
from anim_ph_thresholds import correct_ph_arc
from anim_approved_20261204 import (spotlight, alarm_tile, blue_robot_on,
                                    original_control_switch, approved_pill_caption, hoses)

ROOT = Path(__file__).resolve().parents[2]
MASTER = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0.HMI"
ARTWORK = ROOT / "nextion/skins/anim-approved-20261204.png"
FLOWIO_WAVE = ROOT / "nextion/skins/anim-flowio-wave-real-55x24.png"
WIFI_X, WIFI_Y, WIFI_ATLAS_Y = 589, 0, 502
THERMOMETER_DY = 15
NAVY = (4, 18, 37)
WHITE = (245, 251, 255)
OUT = (800, 480)
GAUGES = (("pH", 109, 46), ("ORP", 540, 46))
GAUGE_W = 160
PH_MIN, PH_MAX = 6.5, 8.5
PH_GREEN_MIN, PH_GREEN_MAX = 7.0, 7.6
PH_ARC_CENTER_X, PH_ARC_CENTER_Y = 189, 116
PH_ARC_RADIUS_MIN, PH_ARC_RADIUS_MAX = 51.5, 61.5
PRESSURE_MAX_BAR = 2.5
PRESSURE_ORANGE_THRESHOLD_BAR = 1.2
PRESSURE_RED_THRESHOLD_BAR = 2.0
PRESSURE_CENTER_X, PRESSURE_CENTER_Y = 80, 250
PRESSURE_START_DEG, PRESSURE_SWEEP_DEG = 180, 180
PRESSURE_CARTOUCHE = (34, 277, 126, 308)  # centered at x=80, 4px lower
PUMP_CORE_X, PUMP_CORE_Y, PUMP_CORE_SIZE = 370, 242, 60
# The physical filling-water pipe rises into the water meter below the dial.
# The two atlas pictures are the complete confirmed states: closed / open.
# NO intermediate lever frames and no optimistic touch-triggered redraw.
VALVE_X, VALVE_Y, VALVE_W, VALVE_H = 691, 318, 64, 62
# The valve shares the exact x=723 centreline of the vertical PVC and meter.
# Its larger 64x62 tile ends at y=380, before the untouched footer.
VALVE_ATLAS_Y, VALVE_FRAME_COUNT = 542, 2
FILLING_STATE_DIVISOR = 4096  # HMI_HOME_STATE_FILLING_ON is bit 12
FILTER_ROTOR_RADIUS = 26
FILTER_STEP_DEGREES = 5
FILTER_ANIM_FRAMES = 12  # 12 x 5° gives a seamless 60° six-blade revolution
DOSERS = (("pH", 165, 214), ("ORP", 239, 214))
DOSER_SIZE = (46, 62)
# The approved BLUE circular chambers are centred at (23.5,23) for pH
# and (21,23) for ORP (local coordinates in the 46x62 picture).
# Rotating at y=25 made the vanes orbit the bottom of the chamber rather
# than turn in place. Keep the two measured pivots independent.
# Two banks of 8 frames fit in the 800px atlas; all casings stay still.
DOSER_PIVOTS = ((24, 23), (21, 23))
DOSER_RADIUS = 17
DOSER_PHASES = 8
DOSER_STEP_DEGREES = 15
DOSER_BANK_SIZE = DOSER_PHASES * DOSER_SIZE[0]
DOSER_ATLAS_Y = 80
# The 12-frame six-blade rotor now uses native 50ms ticks on Anim only.
# Keep the original state ownership and restore the resting frame on STOP.
FILTRATION_TIMER_MS = 50
# Measured on the ACTUAL approved fan artwork: 6 blue blades converge at
# source (561,268), NOT at the centre of the old 68x68 crop (559,266).
# The old 25px mask left the outer 8px of every blade stationary, visibly
# tearing the fan. A 76px crop + a 33px rotor fits fully within the picture
# and keeps the stationary metallic rim/casing outside the animated disk.
PAC_FAN_X, PAC_FAN_Y, PAC_FAN_SIZE = 510, 227, 76
PAC_FAN_CX, PAC_FAN_CY, PAC_FAN_RADIUS = 37, 37, 33
PAC_FAN_ATLAS_Y = 152
PAC_FAN_FRAMES = 8
PAC_FAN_STEP_DEGREES = 15
# Every equipment switch uses the SAME sprite dimensions and colors.
POWER_SIZE = 32
# Real state overlays sit on the control surfaces in the owner-approved LEFT art.
POWER_SWITCHES = (("filtration", 338, 318, 1),
                  ("ph", 174, 270, 2),
                  ("orp", 254, 270, 4),
                  ("pac", 589, 272, 2048))
PILL_TEXT_ATLAS_X, PILL_TEXT_ATLAS_Y = 400, 296
PILL_TEXT_SIZE = (64, 32)
PILL_TEXT_BOXES = (("filtration", (365, 345, 64, 32)),
                   ("pac", (534, 345, 64, 32)))
LIGHT_X, LIGHT_Y, LIGHT_W, LIGHT_H = 30, 388, 64, 54
ROBOT_X, ROBOT_Y, ROBOT_W, ROBOT_H = 420, 390, 78, 54
LIGHT_ATLAS_Y, ROBOT_ATLAS_Y, POWER_ATLAS_Y = 362, 416, 470


def font(size: int, bold: bool = True) -> ImageFont.FreeTypeFont:
    return load_font(size, bold=bold)


def put_center(d: ImageDraw.ImageDraw, text: str, x: int, y: int, size: int,
               color=WHITE) -> None:
    d.text((x, y), text, fill=color, font=font(size), anchor="mm")


def make_light_sprite(reference: Image.Image, phase: int) -> Image.Image:
    """Owner-approved metal 3D spotlight; OFF is truly dark, ON emits light.

    The native HMI state bits choose the picture, not a local toggle. Keep
    the existing xpic dimensions and footer blue border unchanged.
    """
    return spotlight(reference,phase,(LIGHT_X,LIGHT_Y,LIGHT_W,LIGHT_H))


def restore_pool_water_without_value_panel(reference: Image.Image) -> Image.Image:
    """Preserve approved water; remove old demo ink WITHOUT square tiling."""
    return clean_temperature_water(reference)

def draw_filling_valve(background: Image.Image, open_state: bool) -> Image.Image:
    """Two deterministic Nextion images: CLOSED and OPEN.

    Owner-selected lever design: a red steel lever similar to the supplied
    example photograph, with a bright red elongated grip and dark shadow.
    The handle lies across the vertical pipe when closed and aligns with it
    when open. Never render an intermediate/multiframe rotation.
    """
    tile=background.crop((VALVE_X, VALVE_Y, VALVE_X+VALVE_W,
                          VALVE_Y+VALVE_H)).convert("RGB")
    art=ImageDraw.Draw(tile)
    cx,cy=VALVE_W//2,VALVE_H//2
    # Keep the actual PVC in the wallpaper: repainting it here would create
    # a visible rectangular seam where the two valve-state pictures meet it.
    # The enlarged body is concentric with the pipe and stays inside the tile.
    art.rounded_rectangle((cx-17,cy-13,cx+17,cy+13),radius=7,
                          fill=(43,94,124),outline=(196,231,247),width=3)
    art.ellipse((cx-11,cy-11,cx+11,cy+11),fill=(22,63,95),
                outline=(161,216,243),width=2)
    # Only two confirmed states: prominent RED horizontal CLOSED lever and
    # vertical OPEN lever. The larger grip is fully contained in the 64x62 tile.
    if open_state:
        art.line((cx,cy-23,cx,cy+21),fill=(86,13,16),width=13)
        art.line((cx,cy-23,cx,cy+21),fill=(211,34,32),width=10)
        art.line((cx-3,cy-21,cx-3,cy+18),fill=(247,91,68),width=3)
        art.rounded_rectangle((cx-8,cy-27,cx+8,cy-13),radius=5,
                              fill=(232,42,38),outline=(89,17,19),width=2)
    else:
        art.line((cx-23,cy,cx+22,cy),fill=(86,13,16),width=13)
        art.line((cx-23,cy,cx+22,cy),fill=(211,34,32),width=10)
        art.line((cx-20,cy-3,cx+20,cy-3),fill=(247,91,68),width=3)
        art.rounded_rectangle((cx+15,cy-8,cx+27,cy+8),radius=5,
                              fill=(232,42,38),outline=(89,17,19),width=2)
    # Stationary bright nickel pivot is centred on the real pipe axis.
    art.ellipse((cx-5,cy-5,cx+5,cy+5),fill=(238,245,251),
                outline=(63,126,160),width=2)
    return tile


def animate_doser_rotor(reference: Image.Image,cx:int,cy:int,phase:int)->Image.Image:
    """Rotate yellow vanes about the REAL hub; metal casing never rotates."""
    source=reference.convert("RGB")
    if source.size!=DOSER_SIZE or not 0<=phase<DOSER_PHASES:
        raise ValueError(f"Bad mini-doser sprite or phase: {source.size} / {phase}")
    # Stop/rest frame is an EXACT crop of approved image, not a reconstruction:
    # even alpha-compositing identical vanes had changed ~130 edge pixels.
    if phase==0:
        return source
    warm=Image.new("L",source.size,0)
    pixels,mask=source.load(),warm.load()
    for y in range(source.height):
        for x in range(source.width):
            if math.hypot(x-cx,y-cy)>16:
                continue
            r,g,b=pixels[x,y]
            yellow=max(0.,min(1.,(r-b-28)/50))
            yellow*=max(0.,min(1.,(g-b-20)/44))
            mask[x,y]=round(255*yellow)
    warm=warm.filter(ImageFilter.MaxFilter(3))
    warm=warm.filter(ImageFilter.GaussianBlur(radius=.4))
    base=source.copy()
    target=base.load()
    for y in range(source.height):
        for x in range(source.width):
            opacity=warm.getpixel((x,y))/255
            if not opacity:
                continue
            shade=(4,43,73) if math.hypot(x-cx,y-cy)<12 else (6,48,75)
            old=target[x,y]
            target[x,y]=tuple(round(old[k]*(1-opacity)+shade[k]*opacity)
                               for k in range(3))
    blades=source.convert("RGBA")
    blades.putalpha(warm)
    if phase:
        blades=blades.rotate(phase*DOSER_STEP_DEGREES,
                             resample=Image.Resampling.BICUBIC,
                             center=(cx,cy),expand=False)
    result=base.convert("RGBA")
    result.alpha_composite(blades)
    return result.convert("RGB")


def restore_approved_duck(background: Image.Image,
                          reference: Image.Image) -> None:
    """Recover the ACTUAL approved duck and its contour, not an imitation.

    The native water-temperature texture patch overlaps the duck's lower left
    edge. Paste only original yellow/orange/eye-outline pixels, never a blue
    rectangular cutout that changes the water or moves the duck.
    """
    left, top, right, bottom = 439, 73, 521, 139
    crop = reference.crop((left,top,right,bottom)).convert("RGB")
    alpha = Image.new("L",crop.size,0)
    pixel,mask = crop.load(),alpha.load()
    for y in range(crop.height):
        for x in range(crop.width):
            r,g,b=pixel[x,y]
            if r>115 and g>68 and (r-b)>65 and (g-b)>24:
                mask[x,y]=255
    alpha=alpha.filter(ImageFilter.MaxFilter(5))
    alpha=alpha.filter(ImageFilter.GaussianBlur(radius=.55))
    background.paste(crop,(left,top),alpha)
    # The source of all solid duck pixels is the approval, not the inpainting.
    result=background.load()
    for y in range(crop.height):
        for x in range(crop.width):
            r,g,b=pixel[x,y]
            if r>135 and g>75 and r-b>80 and g-b>35:
                result[left+x,top+y]=(r,g,b)


def move_approved_thermometer(background: Image.Image,
                              reference: Image.Image,
                              dy: int = 12) -> None:
    """Translate the existing thermometer; do not draw a new thermometer.

    Its bulb's lower silver/white rim must line up with the live temperature
    baseline (~y165). The old footprint is cleared by the water-only patch.
    """
    if dy != 12:
        raise ValueError("Thermometer shift no longer matches approved baseline")
    source_box=(309,94,352,157)
    crop=reference.crop(source_box).convert("RGB")
    mask=Image.new("L",crop.size,0)
    d=ImageDraw.Draw(mask)
    d.rounded_rectangle((9,3,30,45),radius=10,fill=255)
    d.ellipse((3,33,39,61),fill=255)
    for yy in (16,24,32):
        d.rounded_rectangle((28,yy,39,yy+4),radius=1,fill=255)
    mask=mask.filter(ImageFilter.GaussianBlur(radius=.5))
    background.paste(crop,(source_box[0],source_box[1]+dy),mask)


def make_background(reference: Image.Image) -> Image.Image:
    """Preserve the complete OWNER-APPROVED LEFT layout, not the old mock-up.

    No generic RPM/PAC rectangles, rescaled manometer, replacement meter,
    moved thermometer/duck or repainted header. Dynamic sample numerals alone
    are removed from the wallpaper for native live telemetry.
    """
    if reference.size != OUT:
        raise ValueError(f"Approved wallpaper must be exactly {OUT}: {reference.size}")
    # Reuse the artwork unchanged wherever there is no *known* live-data text.
    bg = reference.convert("RGB").copy()
    source = reference.convert("RGB")
    # pH: only recolor the existing 800x480 left arc pigment. The full
    # approved PNG, dial geometry, all chrome, fonts and other background
    # pixels remain intact; no standalone regenerated background asset.
    correct_ph_arc(source, bg)

    def erase_text(rect: tuple[int, int, int, int],
                   donor_left: int, donor_right: int) -> None:
        """Interpolate ONLY within sample glyphs, never the outer control frame."""
        x0,y0,x1,y1=rect
        p=bg.load()
        for yy in range(y0,y1):
            left=source.getpixel((donor_left,yy))
            right=source.getpixel((donor_right,yy))
            for xx in range(x0,x1):
                mix=(xx-x0)/max(1,x1-x0-1)
                p[xx,yy]=tuple(round(left[k]*(1-mix)+right[k]*mix) for k in range(3))

    # Header typography stays inside its ORIGINAL cyan separators (x214/355/
    # 568/635/697). Sample time/date/outside temperature are native fields.
    prepare_live_header(bg,source,FLOWIO_WAVE)

    # Do NOT redraw the basin or duck. Only the baked 23.9°C and the white
    # waves are removed. A clean water-only patch also erases the ORIGINAL
    # thermometer footprint so the IDENTICAL sprite can be moved +12px.
    temp=restore_pool_water_without_value_panel(source)
    for rect in ((313,98,349,152),(347,116,501,169),(362,163,463,189)):
        bg.paste(temp.crop(rect),rect[:2])
    restore_approved_duck(bg,source)
    move_approved_thermometer(bg,source,dy=12)

    # Source dial rings, color scale, lettering and proportions are locked.
    # Remove only baked sample shafts; Nextion draws the real moving needles.
    def erase_needle(x_for_y, y0:int, y1:int, half:int, left:int, right:int):
        p=bg.load()
        for yy in range(y0,y1):
            sample_left=source.getpixel((left,yy))
            sample_right=source.getpixel((right,yy))
            centre=x_for_y(yy)
            for xx in range(centre-half,centre+half+1):
                if not 0<=xx<800: continue
                mix=(xx-left)/max(1,right-left)
                p[xx,yy]=tuple(round(sample_left[k]*(1-mix)+sample_right[k]*mix)
                               for k in range(3))
    erase_needle(lambda yy:190,76,116,3,179,201)
    erase_needle(lambda yy:round(615-(116-yy)*9/41),76,116,3,600,627)
    erase_needle(lambda yy:80,216,248,2,70,89)

    # Only the lettering INSIDE native LCDs can change, never their luminous
    # borders. The original source itself owns all bezel dimensions.
    erase_text((154,154,228,175),152,232)  # entire native pH sample, including stray top-row white pixels
    # Never sample the white 'mV' at x633 as a right-hand donor.
    # Old code made a grey/white horizontal band and left the upper ghosts.
    erase_text((584,153,630,173),582,631)  # value only, mV is static
    # Erase the full FOUR-digit source sample while leaving the "bar" unit,
    # cyan cartouche and all ticks entirely in place. The former 82px cutoff
    # left a bright ghost ")" between the dynamic number and the fixed unit.
    px=bg.load()
    for yy in range(283,303):
        donor=source.getpixel((42,yy))
        for xx in range(44,92):
            feather=min(1.0,(xx-44)/3.0,(92-xx)/3.0,
                        (yy-283)/2.0,(303-yy)/2.0)
            p=px[xx,yy]
            px[xx,yy]=tuple(round(p[k]*(1-feather)+donor[k]*feather)
                            for k in range(3))
    erase_text((673,244,760,261),670,762) # 9-digit water meter, preserve dial

    # pH and ORP are permanent instrument labels: preserve the owner's
    # approved typography pixel-for-pixel. Hide the redundant native titles.
    # A full dial xpic always restores these labels from the HMI backdrop.

    # Bottles, liquid gradients, nozzles, connections and glass are already
    # approved. Clear ONLY baked demonstration percentages. Never redraw jars.
    erase_text((139, 340, 182, 364), 138, 183)
    erase_text((221, 340, 265, 364), 220, 266)

    # The reference footer remains EXACTLY four blue buttons. Filtration and
    # Chauffage remain the original blue capsules, not replacement LCD panels.
    # No example RPM, flow, setpoint or OFF state is painted into the wallpaper.
    # Spotlight is a native OFF frame in the wallpaper; ON comes from telemetry.
    bg.paste(make_light_sprite(reference,0),(LIGHT_X,LIGHT_Y))
    # Mandatory full-wallpaper pixel lock: every static pixel must match the
    # supplied owner-approved image. Do not mask full equipment rectangles.
    assert_stationary_artwork_preserved(source, bg)
    return bg



def animate_circle(base: Image.Image, cx: int, cy: int, radius: int,
                   degrees: float) -> Image.Image:
    """Rotate only the blades; leave equipment casings unchanged."""
    tile = base.convert("RGB")
    if degrees == 0:
        return tile
    rotated = tile.rotate(degrees, resample=Image.Resampling.BICUBIC,
                          center=(cx, cy))
    mask = Image.new("L", tile.size, 0)
    ImageDraw.Draw(mask).ellipse((cx-radius, cy-radius,
                                 cx+radius, cy+radius), fill=255)
    output = tile.copy()
    output.paste(rotated, (0, 0), mask)
    return output


def make_atlas(reference: Image.Image, wallpaper: Image.Image,
               wifi_icons: Image.Image) -> Image.Image:
    """All Anim sprites plus native-header Wi-Fi tiles."""
    atlas = Image.new("RGB", (800, VALVE_ATLAS_Y + VALVE_H), NAVY)
    motor = reference.crop((PUMP_CORE_X, PUMP_CORE_Y,
                            PUMP_CORE_X+60, PUMP_CORE_Y+60))
    # Zero is the static/STOP frame. The twelve active frames are 0..55°
    # in 5° steps, displayed at 50ms. All 13 sprites fit in the first
    # native 800px atlas row: 13*60=780, no new picture resource.
    hub_mask=Image.new("L", motor.size, 0)
    ImageDraw.Draw(hub_mask).ellipse((24,24,36,36),fill=255)
    hub_mask=hub_mask.filter(ImageFilter.GaussianBlur(radius=.35))
    for phase in range(FILTER_ANIM_FRAMES+1):
        angle=0 if phase==0 else (phase-1)*FILTER_STEP_DEGREES
        frame=animate_circle(motor,30,30,FILTER_ROTOR_RADIUS,angle)
        # Original metal spindle is constant in every phase. Repainting an
        # artificial hub had caused an apparent opposite-direction motion.
        if phase:
            frame.paste(motor,(0,0),hub_mask)
        atlas.paste(frame,(phase*60,0))
    for family, (_name, px, py) in enumerate(DOSERS):
        dw, dh = DOSER_SIZE
        idle = reference.crop((px, py, px+dw, py+dh))
        cx,cy = DOSER_PIVOTS[family]
        for phase in range(DOSER_PHASES):
            frame = animate_doser_rotor(idle,cx,cy,phase)
            atlas.paste(frame, (family * DOSER_BANK_SIZE + phase * dw,
                                DOSER_ATLAS_Y))
    fan = reference.crop((PAC_FAN_X, PAC_FAN_Y,
                          PAC_FAN_X+PAC_FAN_SIZE, PAC_FAN_Y+PAC_FAN_SIZE))
    # Rotate the complete blade disk around the true illuminated hub, not
    # the square sprite centre. Preserve the hub and fixed outer grille.
    # Six blades repeat every 60 degrees; 15-degree phases provide smooth,
    # forward-only motion without the old visually choppy 45-degree jumps.
    hub_mask = Image.new("L", fan.size, 0)
    ImageDraw.Draw(hub_mask).ellipse((PAC_FAN_CX-5, PAC_FAN_CY-5,
                                      PAC_FAN_CX+5, PAC_FAN_CY+5), fill=255)
    for phase in range(PAC_FAN_FRAMES):
        frame = animate_circle(fan, PAC_FAN_CX, PAC_FAN_CY,
                               PAC_FAN_RADIUS, phase * PAC_FAN_STEP_DEGREES)
        if phase:
            # Never rotate the illuminated centre, which otherwise wobbles.
            frame.paste(fan, (0, 0), hub_mask)
        atlas.paste(frame, (phase*PAC_FAN_SIZE, PAC_FAN_ATLAS_Y))
    # Use the SAME blue footer button for both alarm states. Only its
    # actual warning triangle changes hue: normal GREEN, alarm RED.
    # No red/green wash of the surrounding button or text.
    for active, xpos in ((False,0),(True,180)):
        atlas.paste(alarm_tile(wallpaper,active),(xpos,230))
    # State-specific footer outlines preserve the ORIGINAL bright labels.
    # An opaque overlay would grey out "Robot"/"Éclairage" and expose
    # square blue patches when a moving robot frame is drawn over green.
    source_robot = reference.crop((ROBOT_X, ROBOT_Y,
                                   ROBOT_X+ROBOT_W, ROBOT_Y+ROBOT_H)).convert("RGBA")
    robot_mask = Image.new("L", (ROBOT_W, ROBOT_H), 0)
    ImageDraw.Draw(robot_mask).polygon(
        [(2,33),(6,25),(11,19),(17,11),(25,6),(37,5),
         (48,7),(56,14),(65,19),(73,24),(76,34),(75,43),
         (68,50),(56,53),(17,53),(5,47)],
        fill=255)
    robot_mask = robot_mask.filter(ImageFilter.GaussianBlur(radius=0.8))
    source_robot.putalpha(robot_mask)
    on_robot_background = None
    for left, width, atlas_left in ((16,197,0),(405,184,197)):
        original=wallpaper.crop((left,382,left+width,448)).convert("RGB")
        if left==16:
            # Eclairage: the bright spot is the ONLY ON indicator in the
            # icon. Preserve the same blue footer outline and French text.
            button=original.copy()
            # Compose ON button from the SAME owner-approved sprite used
            # by the live ON animation atlas. Using the OFF wallpaper as
            # an input produced inconsistent ON tile pixels and flicker.
            button.paste(make_light_sprite(reference,1),
                         (LIGHT_X-left,LIGHT_Y-382))
        else:
            # Robot dances on the ORIGINAL blue footer. The forbidden green
            # frame is not drawn here or into any later timer frame.
            button,on_robot_background=blue_robot_on(
                wallpaper,source_robot,(ROBOT_X,ROBOT_Y,ROBOT_W,ROBOT_H))
        # The approved footer keeps its exact blue outline and label.
        # Only the confirmed device icon changes with the actual state.
        atlas.paste(button, (atlas_left, 296))
    if on_robot_background is None:
        raise RuntimeError("Robot ON background not generated")

    # Each control owns its original approved graphic, with 2 confirmed-state
    # tiles in row 470; no new visible control is superimposed elsewhere.
    for i, (name, x, y, _bit) in enumerate(POWER_SWITCHES):
        for active in (False, True):
            tile=original_control_switch(wallpaper,name,active,x,y,POWER_SIZE)
            atlas.paste(tile, ((2*i+int(active))*POWER_SIZE, POWER_ATLAS_Y))
    # Filtration ON / Chauffage OFF on the source are EXAMPLE labels.
    # Four small overlays make the visible labels reflect real runtime state.
    for i,(name,rect) in enumerate(PILL_TEXT_BOXES):
        for active in (False,True):
            atlas.paste(approved_pill_caption(reference,name,active,rect),
                        (PILL_TEXT_ATLAS_X+(i*2+int(active))*PILL_TEXT_SIZE[0],
                         PILL_TEXT_ATLAS_Y))
    # OFF/ON stages use the exact same icon as the permanent wallpaper.
    for phase in range(5):
        atlas.paste(make_light_sprite(reference, phase),
                    (phase*LIGHT_W, LIGHT_ATLAS_Y))
    # Use the EXACT approved icon, dancing +/-7 degrees with a small bounce.
    # Every phase is composed on the same ON footer background. In particular
    # NO complete blue OFF-state rectangle is copied over the green button.
    dance_angles = (0, -5, 0, 7, 0, -7, 0, 5)
    dance_bounces = (0, 1, 2, 1, 0, 1, 2, 1)
    for frame, (angle, bounce) in enumerate(zip(dance_angles, dance_bounces)):
        tile = on_robot_background.copy()
        # Pillow's rotate(0, center=(39,27)) still resamples pixels due
        # half-pixel pivot semantics. Preserve the *exact* source at rest.
        moving = (source_robot.copy() if angle == 0 else
                  source_robot.rotate(angle, resample=Image.Resampling.BICUBIC,
                                      center=(39,27), expand=False))
        tile.alpha_composite(moving, (0, bounce))
        atlas.paste(tile.convert("RGB"), (frame*ROBOT_W, ROBOT_ATLAS_Y))
    # Xpic is not alpha-composited against Nextion's display. Store all five
    # levels as opaque tiles already composited onto the REAL header wallpaper.
    icons = wifi_icons.convert("RGBA")
    if icons.width < 200 or icons.height < 40:
        raise RuntimeError(f"Expected 5 RSSI sprites of 40px, got {icons.size}")
    clean = wallpaper.crop((WIFI_X,WIFI_Y,WIFI_X+40,WIFI_Y+40)).convert("RGBA")
    for level in range(5):
        tile = clean.copy()
        glyph=icons.crop((level*40,0,level*40+40,40))
        # Erase the stale opaque source Wi-Fi background: keep only pixels
        # of the live RSSI glyph, composited over the CLEAN owner header.
        red=glyph.getchannel("R")
        from PIL import ImageChops
        glyph_mask=red.point(lambda v:min(255,max(0,(v-24)*2)))
        glyph.putalpha(ImageChops.multiply(glyph.getchannel("A"),glyph_mask))
        tile.alpha_composite(glyph)
        atlas.paste(tile.convert("RGB"),(level*40,WIFI_ATLAS_Y))
    # Exactly TWO images in the native picture bank, each composited onto
    # the real wallpaper to avoid any opaque rectangular tile artifact.
    for value in (False, True):
        atlas.paste(draw_filling_valve(wallpaper,value),
                    (int(value)*VALVE_W,VALVE_ATLAS_Y))
    return atlas


def split_components(path: Path) -> tuple[str, list[str]]:
    src = path.read_text(encoding="utf-8")
    chunks = src.split("\n[[component]]")
    return chunks[0], ["[[component]]" + c for c in chunks[1:]]


def set_props(chunk: str, props: dict[str, object]) -> str:
    for key, value in props.items():
        literal = ('"' + value + '"') if isinstance(value, str) else str(value)
        line = f"{key} = {literal}"
        if re.search(rf"(?m)^{re.escape(key)}\s*=", chunk):
            chunk = re.sub(rf"(?m)^{re.escape(key)}\s*=[^\n]*", lambda _: line, chunk, count=1)
        else:
            chunk = re.sub(r'(?m)^name = "[^"]+"\n', lambda m: m.group(0) + line + "\n",
                           chunk, count=1)
    return chunk


def replace_geometry(path: Path, picture: str) -> None:
    header, chunks = split_components(path)
    header = re.sub(r'(?m)^pic = "picture-\d+"$', f'pic = "{picture}"',
                    header, count=1)
    boxes = {
        # Center actual Nextion values between the original neon dividers.
        "tTime": (217, 7, 136, 30),
        "tDate": (357, 7, 208, 30),
        "tWifiState": (WIFI_X, WIFI_Y, 40, 40),
        "tAirTemp": (699, 7, 95, 30),
        "tWaterTemp": (350, 115, 153, 55),
        "t1": (646, 6, 40, 40),
        "tpH": (147, 151, 90, 29),
        "tORP": (582, 151, 48, 26),
        "tMode": (353, 171, 96, 25),
        "tRegulation": (145, 210, 80, 24),
        "tTraitement": (228, 210, 80, 24),
        "tErrorMessage": (261, 54, 285, 26),
    }
    # Derivative Anim typography only; Origin properties stay untouched.
    compact_fonts = {
        "tTime": "Montserrat_20",
        "tDate": "AnimFrench20",
        "tAirTemp": "Montserrat_20",
        "tWaterTemp": "Keyboard_Text_50",
        "tpH": "SegoeB_28",
        "tORP": "Montserrat_20",
        "tMode": "SegoeUI_16",
        "tErrorMessage": "SegoeUI_16",
    }

    by_name = {}
    for chunk in chunks:
        match = re.search(r'(?m)^name = "([^"]+)"$', chunk)
        if not match:
            raise RuntimeError("unrecognized Nextion component")
        name = match.group(1)
        if name in by_name:
            raise RuntimeError(f"duplicate native component: {name}")
        by_name[name] = chunk
    if not set(boxes) <= set(by_name):
        raise RuntimeError(f"Origin Home missing native components {set(boxes)-set(by_name)}")
    modified = []
    for name, chunk in by_name.items():
        if name == "tmPropeller":
            # 50ms stock cadence comes from Origin. Slow it in Anim ONLY.
            chunk = set_props(chunk, {"tim": FILTRATION_TIMER_MS})
        if name in boxes:
            x, y, w, h = boxes[name]
            chunk = set_props(chunk, dict(x=x, y=y, w=w, h=h))
        if name in compact_fonts:
            chunk = set_props(chunk, {"font": compact_fonts[name]})
        if name in ("tTime", "tDate", "tAirTemp", "tWaterTemp", "tORP"):
            chunk = set_props(chunk, {"sta": 3})
            chunk = set_props(chunk, {"xcen": 1, "ycen": 1})
        if name == "tErrorMessage":
            # Real NotReady errors must be readable, and not drawn as bright
            # red floating text over the pool. Hide the opaque strip when idle.
            # Scrolling-text objects do NOT support sta/xcen; nxwright
            # strips those on build. Use its existing dark opaque bco and an
            # exactly RGB565-representable red that survives HMI roundtrip.
            chunk = set_props(chunk, {"pco": "#ff8a94"})
        # Make the existing native input widgets non-rendering; retain their IDs,
        # state variables and handlers, and add independent transparent hotspots.
        modified.append(chunk)
    def text_component(name: str, x: int, y: int, w: int, h: int,
                       f: str = "SegoeUI_16", text: str = "--",
                       centered: bool = False) -> str:
        # Telemetry remains live; fixed dial units are native HMI text, not
        # low-resolution lettering baked into the decorative wallpaper.
        if '"' in text or "\n" in text:
            raise ValueError(f"Invalid native Nextion text: {text!r}")
        alignment = 'xcen = 1\nycen = 1\n' if centered else ''
        return (f'[[component]]\nname = "{name}"\ntype = "text"\n'
                f'x = {x}\ny = {y}\nw = {w}\nh = {h}\nsta = 3\n'
                f'font = "{f}"\npco = "#ffffff"\ntxt = "{text}"\n'
                f'{alignment}txt_maxl = 24\n')

    # Same native 50px live value, with original-style dark offset shadow
    # and one-pixel white weight. Shadow is below the real tWaterTemp in
    # component order; no fixed sample data is baked into the image.
    # Do NOT insert before Origin components: physical Nextion IDs must
    # retain exactly the same order. Initial overlay strings are empty; the
    # explicit bUpdateGauge ref order draws the shadow UNDER the live value.
    water_shadow=text_component("tAnWaterShadow",352,117,153,55,
                                 "Keyboard_Text_50","",centered=True)
    water_shadow=water_shadow.replace('pco = "#ffffff"','pco = "#002042"')
    water_weight=text_component("tAnWaterWeight",351,115,153,55,
                                 "Keyboard_Text_50","",centered=True)
    modified.extend((water_shadow,water_weight))
    for name,x,y,w,h,f in (
        ("tAnIdx", 669, 242, 94, 24, "SegoeUI_16"),
        ("tAnPressure", 39, 282, 53, 22, "Montserrat_20"),
        ("tAnPHLevel", 139, 340, 49, 22, "SegoeUI_16"),
        ("tAnORLevel", 222, 340, 50, 22, "SegoeUI_16"),
        ("tAnRPM", 396, 328, 71, 18, "SegoeUI_16"),
        ("tAnFlow", 396, 351, 71, 18, "SegoeUI_16"),
        ("tAnPACsp", 555, 343, 78, 20, "SegoeUI_16"),
        # Small high-contrast live ON/OFF flags in the corner of each footer
        # action. These do not replace the real button label or touch hotspot.
        ("tAnLight", 161, 386, 49, 19, "SegoeUI_16"),
        ("tAnRobot", 538, 386, 48, 19, "SegoeUI_16"),
    ):
        if name in by_name:
            raise RuntimeError(f"duplicate Anim field: {name}")
        modified.append(text_component(name,x,y,w,h,f,
                                       centered=name in ("tAnPHLevel", "tAnORLevel", "tAnIdx", "tAnPressure")))

    # Crisp native labels; place below the needle hubs, never in the value LCDs.
    for name, value, x, y, w in (
        ("tAnPHUnit", "pH", 176, 127, 34),
        ("tAnORUnit", "ORP", 598, 128, 42),
    ):
        if name in by_name:
            raise RuntimeError(f"duplicate Anim native dial label: {name}")
        modified.append(text_component(name, x, y, w, 20,
                                       text=value, centered=True))

    modified.extend([
        '[[component]]\nname = "tmAnimDose"\ntype = "timer"\ntim = 200\n',
        '[[component]]\nname = "tmAnimFan"\ntype = "timer"\ntim = 120\n',
        '[[component]]\nname = "tmAnimAct"\ntype = "timer"\ntim = 150\n',
        '[[component]]\nname = "vaActFrameAn"\ntype = "variable"\n',
        '[[component]]\nname = "vaFanFrmAn"\ntype = "variable"\n',
        '[[component]]\nname = "vaValvePrev"\ntype = "variable"\nval = -1\n',
        '[[component]]\nname = "vaPrInt"\ntype = "variable"\nsta = 1\ntxt = "0"\ntxt_maxl = 8\n',
        '[[component]]\nname = "vaPrFrac"\ntype = "variable"\nsta = 1\ntxt = "0"\ntxt_maxl = 8\n',
        '[[component]]\nname = "vaDoseFrmAn"\ntype = "variable"\n',
        '[[component]]\nname = "vaAnimPHPrev"\ntype = "variable"\nval = -1\n',
        '[[component]]\nname = "vaAnimORPPrev"\ntype = "variable"\nval = -1\n',
        '[[component]]\nname = "vaAnAlarmPrev"\ntype = "variable"\nval = -1\n',
        # Track each indicator separately. Unrelated equipment transitions
        # must never redraw the lamp or the robot, including a refused stop.
        '[[component]]\nname = "vaAnLightPrev"\ntype = "variable"\nval = -1\n',
        '[[component]]\nname = "vaAnRobotPrev"\ntype = "variable"\nval = -1\n',
    ])
    # Only the four 32x32 power symbols are touchable; the passive LCDs
    # beneath PAC and filtration are never a redundant ON/OFF trigger.
    touch = [
        ("animFiltration", (338, 318, 32, 32)),
        ("animValve", (VALVE_X,VALVE_Y,VALVE_W,VALVE_H)),
        ("animPACpower", (589, 272, 32, 32)),
        ("animPH", (174, 270, 32, 32)),
        ("animTraitement", (254, 270, 32, 32)),
        ("animMode", (347, 168, 104, 29)),
        ("animEclairage", (16, 382, 197, 66)),
        ("animAlertes", (220, 382, 180, 66)),
        ("animRobot", (405, 382, 184, 66)),
        ("animReglages", (594, 382, 195, 66)),
    ]
    for name, (x, y, w, h) in touch:
        if name in by_name:
            raise RuntimeError(f"Anim hotspot name already exists: {name}")
        modified.append(f'[[component]]\nname = "{name}"\ntype = "hotspot"\n'
                        f'x = {x}\ny = {y}\nw = {w}\nh = {h}\n')

    path.write_text(header + "\n" + "\n".join(modified), encoding="utf-8")


def gauge_code(field: str, prev: str, name: str, x: int, y: int,
               bg: str, native_label: str) -> str:
    cx, cy = x + 80, y + 70
    lines = [
        f"  if({field}.val!={prev}.val)",
        "  {",
        f"    {prev}.val={field}.val",
        f"    xpic {x},{y},{GAUGE_W},{GAUGE_W},{x},{y},@pic({bg})",
        f"    sys2={field}.val",
        "    if(sys2>280)",
        "    {",
        "      sys2=280",
        "    }",
        "    if(sys2<0)",
        "    {",
        "      sys2=0",
        "    }",
        "    sys2+=7",
        "    sys2=sys2/14",
    ]
    for i in range(21):
        theta = math.pi + i * math.pi / 20
        px = round(cx + 38 * math.cos(theta))
        py = round(cy + 38 * math.sin(theta))
        lines += [f"    if(sys2=={i})", "    {",
                  f"      line {cx},{cy},{px},{py},63488",
                  f"      line {cx+1},{cy-1},{px+1},{py-1},65535",
                  "    }"]
    # Gauge xpic redraw erases all native text in the dial. Paint the
    # sharp label AFTER the background and needle to keep it permanently visible.
    lines += [f"    cirs {cx},{cy},5,65535", f"    ref {name}",
              f"    ref {native_label}", "  }"]
    return "\n".join(lines) + "\n"


def adapt_events(path: Path, background: str, animation: str) -> None:
    s = path.read_text(encoding="utf-8")
    # PAGE=Home first, then capability opt-in, then normal full refresh.
    # This never goes into Origin's HMI.
    page_hello = "  printh 23 02 50 00\n"
    if page_hello not in s:
        raise RuntimeError("Origin PAGE Home announcement missing")
    s = s.replace(page_hello, page_hello + "  printh 23 03 60 12 01\n", 1)
    mandatory = (
        "on pageHome.load:", "on pageHome.loadend:", "on bUpdateGauge.down:",
        "on bUpdateBt.down:", "on tmPropeller.timer:",
    )
    if any(k not in s for k in mandatory):
        raise RuntimeError("Origin Home event layout differs; must reconcile HMI first")
    hide = (
        "tMode", "t13", "p1", "p2", "p0", "p3", "p4", "p5",
        "vapHPercent", "vaOrpPercent", "btPump", "btPHPump", "btCHLPump",
        "btRobot", "btLight", "btFill", "btAlarms", "bMenu", "btWaterTemp",
        "btFiltAuto", "btElectro", "t11", "t12", "t14", "t15", "t16",
        "t0", "t2", "t3", "t4", "t6", "t7", "t8", "t9", "t10", "t17", "t18", "tAlerts",
        "tRegulation", "tTraitement", "tIconWT", "t1",
    )
    # We keep all Original native IDs, event handlers, state and page variables.
    pre = "".join(f"  vis {name},0\n" for name in hide)
    pre += ("  vaAnimPHPrev.val=-1\n  vaAnimORPPrev.val=-1\n"
            "  vaAnAlarmPrev.val=-1\n  vis tErrorMessage,0\n"
            "  vaAnLightPrev.val=-1\n  vaAnRobotPrev.val=-1\n  vis tAnPHUnit,0\n  vis tAnORUnit,0\n"
            "  vis tAnLight,0\n  vis tAnRobot,0\n  vis tAnRPM,0\n  vis tAnFlow,0\n  vis tAnPACsp,0\n"
            "  tmAnimFan.en=0\n  vaFanFrmAn.val=0\n"
            "  tmAnimAct.en=0\n  vaActFrameAn.val=0\n"
            "  vaValvePrev.val=-1\n")
    s = s.replace("\non pageHome.loadend:", pre + "\non pageHome.loadend:", 1)
    # The *actual* HMI picture is permanent page backing. Live sprite frames
    # are painted above it at page entry and on the two native tick pathways.
    intro = (
        f"  xpic {PUMP_CORE_X},{PUMP_CORE_Y},60,60,0,0,@pic({animation})\n"
        f"  xpic 165,214,46,62,0,{DOSER_ATLAS_Y},@pic({animation})\n"
        f"  xpic 239,214,46,62,{DOSER_BANK_SIZE},{DOSER_ATLAS_Y},@pic({animation})\n"
        f"  xpic {PAC_FAN_X},{PAC_FAN_Y},{PAC_FAN_SIZE},{PAC_FAN_SIZE},0,{PAC_FAN_ATLAS_Y},@pic({animation})\n"
        + "".join(f"  xpic {x},{y},32,32,{i*2*POWER_SIZE},{POWER_ATLAS_Y},@pic({animation})\n"
                  for i,(_, x, y, _) in enumerate(POWER_SWITCHES))
        + f"  xpic {LIGHT_X},{LIGHT_Y},{LIGHT_W},{LIGHT_H},0,{LIGHT_ATLAS_Y},@pic({animation})\n"
        + f"  xpic {VALVE_X},{VALVE_Y},{VALVE_W},{VALVE_H},0,{VALVE_ATLAS_Y},@pic({animation})\n"
    )
    s = s.replace("on pageHome.loadend:\n",
                  "on pageHome.loadend:\n" + intro, 1)
    # 'Manuel' remains a real backend value, but must never render over
    # the water. Also clear visibility at each live equipment-state refresh.
    mode_event=r"(?ms)^(on bUpdateBt\.down:\n)(.*?)(?=^on |\Z)"
    if len(re.findall(mode_event,s))!=1:
        raise RuntimeError("Origin mode event missing")
    s=re.sub(mode_event,lambda m:m.group(1)+m.group(2).rstrip("\n")
             +"\n  vis tMode,0\n\n",s,count=1)
    # Existing motor timer changes phase only when Flow.io says filtration ON.
    motor = (
        "  sys0=varPROP00\n"
        "  sys0*=60\n"
        "  sys0+=60\n"
        f"  xpic {PUMP_CORE_X},{PUMP_CORE_Y},60,60,sys0,0,@pic({animation})\n"
    )
    s = s.replace("  varPROP00%=10\n",
                  f"  varPROP00%={FILTER_ANIM_FRAMES}\n" + motor, 1)
    # Filtration STOP is rendered from real state, not from an optimistic toggle.
    needle_off = (
        "    if(sys1==0)\n"
        "    {\n"
        f"      xpic {PUMP_CORE_X},{PUMP_CORE_Y},60,60,0,0,@pic({animation})\n"
        "    }\n"
    )
    marker = "    tmPropeller.en=sys1\n"
    if marker not in s:
        raise RuntimeError("filtration state marker missing in Origin HMI")
    motor_state = (
        "    if(sys1==1)\n"
        "    {\n"
        f"      xpic 338,318,32,32,32,{POWER_ATLAS_Y},@pic({animation})\n"
        f"      xpic 365,345,64,32,464,{PILL_TEXT_ATLAS_Y},@pic({animation})\n"
        "    }else\n"
        "    {\n"
        f"      xpic 338,318,32,32,0,{POWER_ATLAS_Y},@pic({animation})\n"
        f"      xpic 365,345,64,32,400,{PILL_TEXT_ATLAS_Y},@pic({animation})\n"
        "    }\n"
    )
    s = s.replace(marker, marker + needle_off + motor_state, 1)
    # Both mini-doseuses share the exact same 32px OFF/ON button sprites.
    # Their state is authoritative (bits 1 and 2), never the tap result.
    for marker_line, x, y, atlas_base in (
        ("    btPHPump.val=sys1\n", 174, 270, 64),
        ("    btCHLPump.val=sys1\n", 254, 270, 128),
    ):
        icon = (
            "    if(sys1==1)\n"
            "    {\n"
            f"      xpic {x},{y},32,32,{atlas_base+POWER_SIZE},{POWER_ATLAS_Y},@pic({animation})\n"
            "    }else\n"
            "    {\n"
            f"      xpic {x},{y},32,32,{atlas_base},{POWER_ATLAS_Y},@pic({animation})\n"
            "    }\n"
        )
        if s.count(marker_line) != 1:
            raise RuntimeError(f"Origin dosing assignment changed: {marker_line!r}")
        s = s.replace(marker_line, marker_line + icon, 1)
    # Origin alarm blink changes hidden widgets; Anim has its own icon tile.
    # An explicit state tile makes the entire footer action green when no
    # alarms are active and red otherwise, including an independently updated
    # alarm bitfield even when filtration/other state bits did not change.
    alarm_marker = "on bUpdateBt.down:\n"
    alarm_sync = (
        "  sys0=globals.vaAlarms.val\n"
        "  if(sys0>0)\n  {\n    sys0=1\n  }\n"
        "  if(sys0!=vaAnAlarmPrev.val)\n"
        "  {\n    vaAnAlarmPrev.val=sys0\n"
        "    sys0*=180\n"
        f"    xpic 220,382,180,66,sys0,230,@pic({animation})\n"
        "  }\n"
    )
    if s.count(alarm_marker) != 1:
        raise RuntimeError("Origin alarm refresh contract changed")
    s = s.replace(alarm_marker, alarm_marker + alarm_sync, 1)
    # The Origin RSSI xpic slot (x430) overwrites the new date on Anim.
    # Redirect both the restore and live RSSI sprite to the new header slot.
    original_rssi = (
        "    xpic 430,6,40,40,430,6,@pic(picture-0000)\n"
        "    xpic 430,6,40,40,sys1,0,@pic(picture-0014)"
    )
    anim_rssi = (
        f"    xpic {WIFI_X},{WIFI_Y},40,40,sys1,{WIFI_ATLAS_Y},@pic({animation})"
    )
    if original_rssi not in s:
        raise RuntimeError("Origin Wi-Fi refresh commands differ; reconcile HMI")
    s = s.replace(original_rssi, anim_rssi, 1)
    # Heating follows bit 11 from the actual PoolLogic runtime state.
    heater_state = (
        "    sys1=globals.vaStates.val/2048\n"
        "    sys1%=2\n"
        "    tmAnimFan.en=sys1\n"
        "    if(sys1==1)\n"
        "    {\n"
        f"      xpic 589,272,32,32,224,{POWER_ATLAS_Y},@pic({animation})\n"
        f"      xpic 534,345,64,32,592,{PILL_TEXT_ATLAS_Y},@pic({animation})\n"
        "    }else\n"
        "    {\n"
        f"      xpic 589,272,32,32,192,{POWER_ATLAS_Y},@pic({animation})\n"
        f"      xpic 534,345,64,32,528,{PILL_TEXT_ATLAS_Y},@pic({animation})\n"
        f"      xpic {PAC_FAN_X},{PAC_FAN_Y},{PAC_FAN_SIZE},{PAC_FAN_SIZE},0,{PAC_FAN_ATLAS_Y},@pic({animation})\n"
        "      vaFanFrmAn.val=0\n"
        "    }\n"
    )
    heater_marker = "    btFill.val=sys1\n"
    if heater_marker not in s:
        raise RuntimeError("Origin fill state marker changed")
    # Real Flow.io HMI filling state is bit 12 (4096), NOT legacy 8192.
    # Draw precisely ONE of the
    # two images on a CONFIRMED state transition, never after tapping.
    fill_actual = (
        f"    sys1=globals.vaStates.val/{FILLING_STATE_DIVISOR}\n"
        "    sys1%=2\n"
        "    btFill.val=sys1\n"
        "    if(sys1!=vaValvePrev.val)\n"
        "    {\n"
        "      vaValvePrev.val=sys1\n"
        f"      sys0=sys1*{VALVE_W}\n"
        f"      xpic {VALVE_X},{VALVE_Y},{VALVE_W},{VALVE_H},sys0,{VALVE_ATLAS_Y},@pic({animation})\n"
        "    }\n"
    )
    s = s.replace(heater_marker, heater_marker + fill_actual + heater_state, 1)
    # Robot and lighting indicators follow live Flow.io bits 9 and 10 only.
    for origin_line, target, sx, width, atlas_left, state_cache in (
        ("    btRobot.val=sys1\n", "tAnRobot", 405, 184, 197, "vaAnRobotPrev"),
        ("    btLight.val=sys1\n", "tAnLight", 16, 197, 0, "vaAnLightPrev"),
    ):
        # Origin bUpdateBt runs for ANY change to global vaStates. Repainting
        # the lighting icon in that broad handler caused a visible jump every
        # time the user stopped the pump, PAC or robot. Repaint only when THIS
        # device's actual telemetry bit changes, and force one paint on page
        # load by initializing the dedicated previous-value cache to -1.
        extra = (
            f"    if(sys1!={state_cache}.val)\n"
            "    {\n"
            f"      {state_cache}.val=sys1\n"
            "      if(sys1==1)\n"
            "      {\n"
            f"        xpic {sx},382,{width},66,{atlas_left},296,@pic({animation})\n"
            + (f"        xpic {ROBOT_X},{ROBOT_Y},{ROBOT_W},{ROBOT_H},0,{ROBOT_ATLAS_Y},@pic({animation})\n"
               if target == "tAnRobot" else
               f"        xpic {LIGHT_X},{LIGHT_Y},{LIGHT_W},{LIGHT_H},{LIGHT_W},{LIGHT_ATLAS_Y},@pic({animation})\n")
            + f'        {target}.txt="ON"\n'
            f"        {target}.pco=2016\n"
            # The ON/OFF indicator is embedded in the native picture.
            "      }else\n"
            "      {\n"
            f"        xpic {sx},382,{width},66,{sx},382,@pic({background})\n"
            + (f"        xpic {LIGHT_X},{LIGHT_Y},{LIGHT_W},{LIGHT_H},0,{LIGHT_ATLAS_Y},@pic({animation})\n"
               if target == "tAnLight" else "")
            + f'        {target}.txt="OFF"\n'
            f"        {target}.pco=50712\n"
            # The ON/OFF indicator is embedded in the native picture.
            "      }\n"
            "    }\n"
        )
        if s.count(origin_line) != 1:
            raise RuntimeError(f"Origin state assignment changed: {origin_line!r}")
        s = s.replace(origin_line, origin_line + extra, 1)
    # Action timer only runs when robot or lighting are actually active.
    # Neither a tap nor an ACK activates it optimistically.
    phase_marker = "    // bit 12\n"
    if s.count(phase_marker) != 1:
        raise RuntimeError("Origin bit12 marker missing")
    action_enable = (
        "    sys0=globals.vaStates.val/512\n"
        "    sys0%=4\n"
        "    if(sys0>0)\n"
        "    {\n"
        "      tmAnimAct.en=1\n"
        "    }else\n"
        "    {\n"
        "      tmAnimAct.en=0\n"
        "      vaActFrameAn.val=0\n"
        "    }\n"
    )
    s = s.replace(phase_marker, action_enable + phase_marker, 1)
    # Error code NotReady is a real backend response, but its original
    # transparent text over the duck/pool is unreadable. Only show an opaque
    # status strip when an error exists; clear its previous pixels when done.
    msg = "  tErrorMessage.txt=globals.vaErrMsg.txt\n"
    status = (
        '  if(tErrorMessage.txt=="")\n'
        "  {\n"
        "    vis tErrorMessage,0\n"
        f"    xpic 261,54,285,26,261,54,@pic({background})\n"
        "  }else\n"
        "  {\n"
        "    vis tErrorMessage,1\n"
        "  }\n"
    )
    if s.count(msg) != 1:
        raise RuntimeError("Origin error update marker changed")
    s = s.replace(msg, msg + status, 1)
    old_temp="  tWaterTemp.txt=globals.vaWaterTemp.txt\n"
    if s.count(old_temp)!=1:
        raise RuntimeError("Origin native water-temperature refresh missing")
    # Explicitly restore a limited part of the ORIGINAL backdrop before the
    # transparent text, its shadow and bold overlay are redrawn together.
    new_temp=(f"  xpic 347,112,159,61,347,112,@pic({background})\n"
              "  tAnWaterShadow.txt=globals.vaWaterTemp.txt\n"
              "  tWaterTemp.txt=globals.vaWaterTemp.txt\n"
              "  tAnWaterWeight.txt=globals.vaWaterTemp.txt\n"
              "  ref tAnWaterShadow\n  ref tWaterTemp\n  ref tAnWaterWeight\n")
    s=s.replace(old_temp,new_temp,1)
    gauges = (
        gauge_code("vapHPercent", "vaAnimPHPrev", "tpH", *GAUGES[0][1:], background, "tAnPHUnit")
        + gauge_code("vaOrpPercent", "vaAnimORPPrev", "tORP", *GAUGES[1][1:], background, "tAnORUnit")
    )
    # Append to the original real-value event; no independent fake values.
    pattern = r"(?ms)^(on bUpdateGauge\.down:\n)(.*?)(?=^on |\Z)"
    if len(re.findall(pattern, s)) != 1:
        raise RuntimeError("cannot find uniquely matched gauge event")
    # Refresh the water-meter's index and total independently; neither value
    # is painted into the background or guessed locally by the Nextion.
    water_meter = (
        "  tAnIdx.txt=globals.vaAnIdx.txt\n"
        "  tAnPressure.txt=globals.vaAnPrBar.txt\n"
        "  tAnPHLevel.txt=globals.vaAnPHpc.txt\n"
        "  if(tAnPHLevel.txt!=\"--\")\n"
        "  {\n"
        "    tAnPHLevel.txt+=\"%\"\n"
        "  }\n"
        "  tAnORLevel.txt=globals.vaAnORpc.txt\n"
        "  if(tAnORLevel.txt!=\"--\")\n"
        "  {\n"
        "    tAnORLevel.txt+=\"%\"\n"
        "  }\n"
        "  tAnRPM.txt=globals.vaAnRPM.txt\n"
        "  tAnFlow.txt=globals.vaAnFlow.txt\n"
        "  tAnPACsp.txt=globals.vaAnPACsp.txt\n"
    )
    # Repaint the physical pressure needle only after Flow.io publishes
    # a real %.2f bar reading. An unavailable reading never shows a fake angle.
    # Pressure is constrained to 0..2.5 bar and quantized to 21 positions.
    pressure_needle = (
        f"  xpic 20,190,120,120,20,190,@pic({background})\n"
        '  if(tAnPressure.txt!="--")\n'
        '  {\n'
        '    strlen tAnPressure.txt,sys0\n'
        '    if(sys0==4)\n'
        '    {\n'
        '      substr tAnPressure.txt,vaPrInt.txt,0,1\n'
        '      substr tAnPressure.txt,vaPrFrac.txt,2,2\n'
        '      covx vaPrInt.txt,sys2,0,0\n'
        '      sys2*=100\n'
        '      covx vaPrFrac.txt,sys0,0,0\n'
        '      sys2+=sys0\n'
        '      if(sys2>250)\n'
        '      {\n'
        '        sys2=250\n'
        '      }\n'
        '      if(sys2<0)\n'
        '      {\n'
        '        sys2=0\n'
        '      }\n'
        '      sys2*=20\n'
        '      sys2+=125\n'
        '      sys2/=250\n'
    )
    for phase in range(21):
        theta = math.pi + phase * math.pi / 20
        px = round(PRESSURE_CENTER_X + 34 * math.cos(theta))
        py = round(PRESSURE_CENTER_Y + 34 * math.sin(theta))
        pressure_needle += (
            f"      if(sys2=={phase})\n"
            '      {\n'
            f"        line 80,250,{px},{py},63488\n"
            f"        line 81,249,{px+1},{py-1},65535\n"
            '      }\n'
        )
    pressure_needle += (
        '      cirs 80,250,4,65535\n'
        '    }\n'
        '  }\n'
        '  ref tAnPressure\n'
    )
    s = re.sub(pattern, lambda m: m.group(1) + m.group(2).rstrip("\n") +
               "\n" + water_meter + pressure_needle + gauges +
               # ORP number redraws even when gauge-percent quantization
               # keeps its pointer at the same angle; stop text smearing.
               f"  xpic 582,152,48,25,582,152,@pic({background})\n"
               "  ref tORP\n\n", s, count=1)
    # Append live RTC year after the localized month, never a hard-coded year.
    date_end = (
        "  vaTmpDateTime.txt+=globals.vaMonthText.txt\n"
        "  if(vaTmpDateTime.txt!=tDate.txt)\n"
    )
    date_with_year = (
        "  vaTmpDateTime.txt+=globals.vaMonthText.txt\n"
        '  vaTmpDateTime.txt+=" "\n'
        "  covx rtc0,vaBuildDatTime.txt,4,0\n"
        "  vaTmpDateTime.txt+=vaBuildDatTime.txt\n"
        "  if(vaTmpDateTime.txt!=tDate.txt)\n"
    )
    if s.count(date_end) != 1:
        raise RuntimeError("Origin date event changed; cannot add year")
    s = s.replace(date_end, date_with_year, 1)
    # Keep events in nxwright's native COMPONENT order for byte-exact roundtrip.
    dose = (
        "on animFiltration.down:\n"
        "  printh 23 03 60 09 01\n\n"
        "on animValve.down:\n"
        "  printh 23 03 60 13 01\n\n"
        "on animValve.up:\n"
        "  vaPrevStates.val=-1\n"
        "  click bUpdateBt,1\n\n"
        "on animPACpower.down:\n"
        "  printh 23 03 60 11 01\n\n"
        "on animPH.down:\n"
        "  printh 23 03 60 07 01\n\n"
        "on animTraitement.down:\n"
        "  printh 23 03 60 08 01\n\n"
        "on animMode.down:\n"
        "  printh 23 03 60 0A 01\n\n"
        "on animEclairage.down:\n"
        "  printh 23 03 60 0E 01\n\n"
        "on animAlertes.up:\n"
        "  page pageAlarms\n\n"
        "on animRobot.down:\n"
        "  printh 23 03 60 0F 01\n\n"
        "on animReglages.up:\n"
        "  page pageCfgMenu\n"
        "\n"
        "on tmAnimDose.timer:\n"
        "  vaDoseFrmAn.val+=1\n"
        f"  vaDoseFrmAn.val%={DOSER_PHASES}\n"
        "  sys1=globals.vaStates.val/2\n"
        "  sys1%=2\n"
        "  sys0=0\n"
        "  if(sys1==1)\n"
        "  {\n"
        "    sys0=vaDoseFrmAn.val\n"
        "  }\n"
        "  sys0*=46\n"
        f"  xpic 165,214,46,62,sys0,{DOSER_ATLAS_Y},@pic({animation})\n"
        "  sys1=globals.vaStates.val/4\n"
        "  sys1%=2\n"
        "  sys0=0\n"
        "  if(sys1==1)\n"
        "  {\n"
        "    sys0=vaDoseFrmAn.val\n"
        "  }\n"
        "  sys0*=46\n"
        f"  sys0+={DOSER_BANK_SIZE}\n"
        f"  xpic 239,214,46,62,sys0,{DOSER_ATLAS_Y},@pic({animation})\n"
    )
    fan = (
        "on tmAnimFan.timer:\n"
        "  vaFanFrmAn.val+=1\n"
        f"  vaFanFrmAn.val%={PAC_FAN_FRAMES}\n"
        "  sys0=vaFanFrmAn.val\n"
        f"  sys0*={PAC_FAN_SIZE}\n"
        f"  xpic {PAC_FAN_X},{PAC_FAN_Y},{PAC_FAN_SIZE},{PAC_FAN_SIZE},sys0,{PAC_FAN_ATLAS_Y},@pic({animation})\n"
    )
    # When robot is ON, rotate only the robot icon. While lighting is
    # ON, pulse only the bulb and its rays. OFF is static and dim.
    actions = (
        "on tmAnimAct.timer:\n"
        "  vaActFrameAn.val+=1\n"
        "  vaActFrameAn.val%=8\n"
        "  sys1=globals.vaStates.val/512\n"
        "  sys1%=2\n"
        "  if(sys1==1)\n"
        "  {\n"
        "    sys0=vaActFrameAn.val\n"
        f"    sys0*={ROBOT_W}\n"
        f"    xpic {ROBOT_X},{ROBOT_Y},{ROBOT_W},{ROBOT_H},sys0,{ROBOT_ATLAS_Y},@pic({animation})\n"
        "  }\n"
        "  sys1=globals.vaStates.val/1024\n"
        "  sys1%=2\n"
        "  if(sys1==1)\n"
        "  {\n"
        "    sys0=vaActFrameAn.val\n"
        "    sys0%=4\n"
        f"    sys0*={LIGHT_W}\n"
        f"    sys0+={LIGHT_W}\n"
        f"    xpic {LIGHT_X},{LIGHT_Y},{LIGHT_W},{LIGHT_H},sys0,{LIGHT_ATLAS_Y},@pic({animation})\n"
        "  }\n"
    )
    # nxwright serializes handlers in COMPONENT order on HMI roundtrip.
    # Timers come before the appended hotspots in this derived page.
    timer_at = dose.index("on tmAnimDose.timer:")
    touch_events = dose[:timer_at].rstrip()
    dose_timer = dose[timer_at:].rstrip()
    s = (s.rstrip() + "\n\n" + dose_timer + "\n\n" +
         fan.rstrip() + "\n\n" + actions.rstrip() + "\n\n" +
         touch_events + "\n")
    path.write_text(s, encoding="utf-8")


def append_anim_globals(globals_path: Path) -> None:
    """Append optional Anim-only text variables; Origin globals stay unchanged."""
    globals_text = globals_path.read_text(encoding="utf-8")
    fields = (
        "vaAnPrBar", "vaAnM3", "vaAnPHpc", "vaAnORpc",
        "vaAnWX", "vaAnFlow", "vaAnRPM", "vaAnPACsp",
        "vaAnIdx",
    )
    for name in fields:
        if len(name) > 14 or f'name = "{name}"' in globals_text:
            raise RuntimeError(f"Anim global name invalid or already used: {name}")
        globals_text += (
            f'\n[[component]]\nname = "{name}"\ntype = "variable"\n'
            'vscope = 1\nsta = 1\ntxt = "--"\ntxt_maxl = 24\n'
        )
    globals_path.write_text(globals_text, encoding="utf-8")


def append_picture(app_path: Path) -> tuple[str, str]:
    text = app_path.read_text(encoding="utf-8")
    manifest = tomllib.loads(text)
    pictures = manifest["pictures"]
    indices = [int(p.split("-")[-1]) for p in pictures]
    number = max(indices) + 1
    # Protect against leftover files not registered in app.toml.
    picdir = app_path.parent / "pictures"
    while (picdir / f"picture-{number:04}.png").exists():
        number += 1
    names = (f"picture-{number:04}", f"picture-{number+1:04}")
    pattern = r"(?ms)^pictures = \[(.*?)^\]"
    match = re.search(pattern, text)
    if not match:
        raise RuntimeError("nxwright app pictures list missing")
    current = match.group(1).rstrip()
    newlist = current + "\n" + "".join(f'    "{name}",\n' for name in names)
    updated = text[:match.start()] + "pictures = [" + newlist + "]" + text[match.end():]
    app_path.write_text(updated, encoding="utf-8")
    return names


def append_anim_date_font(source: Path) -> None:
    """Append a *one-byte* French date font, without changing Origin font IDs.

    Origin's Montserrat_20 is a UTF-8 ZI resource, although the HMI app itself
    uses iso-8859-15. The native date builder concatenates a month sent by
    Flow.io in the app encoding, so accented months lose their glyph.
    Convert glyphs losslessly from the pinned nxwright-decoded font; never
    modify the 10 original fonts, their indices or the Origin page.
    """
    from nxwright.project.zi_font import (converted_font, decode_font,
                                          encode_font, Glyph)

    app_path = source / "app.toml"
    original = app_path.read_text(encoding="utf-8")
    app = tomllib.loads(original)
    if app.get("encoding") != "iso-8859-15":
        raise RuntimeError("Origin project text encoding changed; reconcile first")
    if "AnimFrench20" in app["fonts"]:
        raise RuntimeError("duplicate appended Anim French font")
    original_font = source / "fonts" / "Montserrat_20.zi"
    if not original_font.is_file():
        raise FileNotFoundError("Origin's Montserrat_20 time font missing")
    replacement, excluded = converted_font(
        original_font.read_bytes(), "iso-8859-15", 0)
    native = decode_font(replacement)
    required = "Décembre Février Août".encode("iso-8859-15")
    missing = native.lacking(required)
    if missing:
        raise RuntimeError(
            f"Converted Nextion font lacks required French glyphs: {missing}")
    new_name = "AnimFrench20"
    # NXWright extracts font resources by their *internal* ZI name.
    # Conversion alone retains "Montserrat_20", so the additional font collides
    # with Origin on HMI roundtrip. Re-encode with its own native resource
    # name, preserving every converted glyph pixel and Origin's font bank.
    glyphs = [Glyph(code, ch.advance, ch.left, ch.right, tuple(ch.coverages()))
              for code, ch in sorted(native.characters.items())]
    replacement = encode_font(new_name, native.encoding, native.height,
                              native.rotation, glyphs, native.smoothed)
    renamed = decode_font(replacement)
    if renamed.name != new_name or renamed.encoding != "iso-8859-15":
        raise RuntimeError("New native font name/encoding was not retained")
    destination = source / "fonts" / (new_name + ".zi")
    if destination.exists():
        raise FileExistsError(destination)
    destination.write_bytes(replacement)
    pattern = r"(?ms)^fonts = \[(.*?)^\]"
    match = re.search(pattern, original)
    if not match:
        raise RuntimeError("nxwright fonts array missing")
    fonts = match.group(1).rstrip()
    updated = (original[:match.start()] + "fonts = [" + fonts
               + f'\n    "{new_name}",\n]' + original[match.end():])
    app_path.write_text(updated, encoding="utf-8")
    print("[NEXTION ANIM] Appended ISO-8859-15 month font; "
          f"all Origin font IDs preserved; {len(excluded)} unused glyphs omitted")


def stage(origin_source: Path, dest: Path) -> None:
    if dest.exists():
        raise FileExistsError(f"candidate already exists (never overwrite): {dest}")
    if not origin_source.is_dir() or not (origin_source / "app.toml").is_file():
        raise FileNotFoundError("Pass a freshly extracted Origin .HMI nxwright source")
    app = tomllib.loads((origin_source / "app.toml").read_text(encoding="utf-8"))
    if app.get("screen") != "NX8048P050" or "pageHome" not in app.get("pages", []):
        raise RuntimeError("This Anim candidate requires the actual Origin 5/7-inch HMI")
    if not ARTWORK.is_file():
        raise FileNotFoundError(f"approved 800x480 artwork missing: {ARTWORK}")
    atlas = Image.open(ARTWORK).convert("RGB")
    if atlas.size != OUT:
        raise RuntimeError(f"Anim artwork size must be 800x480: {atlas.size}")
    # No tracked release file is written; this folder is disposable.
    shutil.copytree(origin_source, dest)
    append_anim_date_font(dest)
    bg_id, anim_id = append_picture(dest / "app.toml")
    wallpaper = make_background(atlas)
    wallpaper.save(dest / "pictures" / (bg_id + ".png"))
    with Image.open(dest / "pictures/picture-0014.png") as original_wifi:
        make_atlas(atlas, wallpaper, original_wifi).save(
            dest / "pictures" / (anim_id + ".png"))
    append_anim_globals(dest / "pages/globals.page.toml")
    replace_geometry(dest / "pages/pageHome.page.toml", bg_id)
    adapt_events(dest / "pages/pageHome.nx", bg_id, anim_id)
    # Backstop: original HMI & artist-approved 3.5 sprites never mutated.
    print(f"[NEXTION ANIM] Candidate ONLY: {dest}")
    print(f"[NEXTION ANIM] Origin remains master: {MASTER}")
    print(f"[NEXTION ANIM] new picture ids: {bg_id}, {anim_id}")
    print("[NEXTION ANIM] Not yet compiled or approved; never put in OTA manifest.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin-extracted", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    digest_before = hashlib.sha256(MASTER.read_bytes()).hexdigest()
    stage(args.origin_extracted.resolve(), args.out.resolve())
    if hashlib.sha256(MASTER.read_bytes()).hexdigest() != digest_before:
        raise AssertionError("BUG: Origin HMI was modified")
    print("[NEXTION ANIM] PASS: master HMI SHA256 unchanged")


if __name__ == "__main__":
    main()
