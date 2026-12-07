"""Pillow-only cleaning of water-temperature DEMO glyphs; no water tiles.

The original 800x480 approved PNG stays untouched. Only old example
characters, the old wave pictogram and the moved thermometer footprint are
inpainted; all surrounding caustics, chrome and the rubber duck stay exact.
"""
from PIL import Image, ImageFilter, ImageDraw

def clean_temperature_water(source: Image.Image) -> Image.Image:
    source=source.convert("RGB")
    if source.size!=(800,480):
        raise ValueError("Expected the exact approved 800x480 image")
    result=source.copy()
    mask=Image.new("L",source.size,0)
    # Local, tightly bounded WHITE ink masks, including each dark shadow halo.
    # No replacement scenery, no 8x8 squares and NO new texture synthesis.
    for rect in ((347,116,501,169),(362,163,463,189)):
        x0,y0,x1,y1=rect
        local=Image.new("L",(x1-x0,y1-y0),0)
        mm=local.load()
        for y in range(y0,y1):
            for x in range(x0,x1):
                r,g,b=source.getpixel((x,y))
                if r>145 and g>145 and b>135:
                    mm[x-x0,y-y0]=255
        mask.paste(local.filter(ImageFilter.MaxFilter(15)),(x0,y0))
    ImageDraw.Draw(mask).rectangle((313,98,347,151),fill=255)
    original=source.load()
    editable=mask.load()
    # Do NOT smooth, relocate or repaint the approved duck.
    for y in range(73,139):
        for x in range(439,521):
            r,g,b=original[x,y]
            if r>135 and g>75 and r-b>80 and g-b>35:
                editable[x,y]=0
    out=result.load()
    left=[None]*800
    right=[None]*800
    # Row-wise continuous interpolation between ORIGINAL intact water pixels,
    # followed by a soft blending limited to the exact ink mask.
    for y in range(90,194):
        nearest=None
        for x in range(300,525):
            r,g,b=original[x,y]
            if editable[x,y]==0 and b>r*1.25 and g>75 and b>100:
                nearest=x
            left[x]=nearest
        nearest=None
        for x in range(524,299,-1):
            r,g,b=original[x,y]
            if editable[x,y]==0 and b>r*1.25 and g>75 and b>100:
                nearest=x
            right[x]=nearest
        for x in range(300,525):
            if editable[x,y]==0:
                continue
            l,r=left[x],right[x]
            if l is not None and r is not None and l!=r:
                t=(x-l)/(r-l)
                out[x,y]=tuple(round(original[l,y][k]*(1-t)+original[r,y][k]*t)
                                for k in range(3))
            elif l is not None:
                out[x,y]=original[l,y]
            elif r is not None:
                out[x,y]=original[r,y]
            else:
                raise RuntimeError(f"No original water samples near {(x,y)}")
    smoothed=result.filter(ImageFilter.GaussianBlur(radius=1.7))
    result.paste(smoothed,(0,0),mask)
    return result
