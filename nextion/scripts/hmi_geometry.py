"""Pure geometry helpers. Coordinates use the native screen pixel space."""
import math

def validate_rect(rect, width, height):
    x, y, w, h = rect
    if not all(type(v) is int for v in rect):
        raise ValueError("Rectangle coordinates must be integers")
    if w <= 0 or h <= 0 or x < 0 or y < 0 or x+w > width or y+h > height:
        raise ValueError(f"Rectangle outside screen: {rect}")

def contains(outer, inner):
    x, y, w, h = outer
    a, b, c, d = inner
    return x <= a and y <= b and a+c <= x+w and b+d <= y+h

def validate_touch(button, touch, width, height):
    validate_rect(button, width, height)
    validate_rect(touch, width, height)
    if not contains(touch, button):
        raise ValueError("Touch zone does not cover button")

def gauge_angle(value, minimum, maximum, start_angle, sweep):
    if not all(math.isfinite(v) for v in (value, minimum, maximum, start_angle, sweep)):
        raise ValueError("Non-finite gauge input")
    if maximum <= minimum or not 0 < abs(sweep) <= 360:
        raise ValueError("Invalid gauge calibration")
    ratio = (min(max(value, minimum), maximum)-minimum)/(maximum-minimum)
    return start_angle + ratio*sweep

def needle_tip(center, radius, angle):
    """Angle in degrees, clockwise from positive horizontal axis."""
    if radius <= 0 or not all(math.isfinite(v) for v in (*center, radius, angle)):
        raise ValueError("Invalid needle geometry")
    a = math.radians(angle)
    return center[0]+radius*math.cos(a), center[1]+radius*math.sin(a)

def validate_frame_geometry(frames, tolerance=0.5):
    """Frames contain size and measured pivot in local pixel coordinates."""
    if not frames or tolerance < 0:
        raise ValueError("Missing frames or invalid tolerance")
    size, pivot = frames[0]["size"], frames[0]["pivot"]
    for frame in frames:
        w, h = frame["size"]
        x, y = frame["pivot"]
        if frame["size"] != size or not (0 <= x < w and 0 <= y < h):
            raise ValueError("Inconsistent frame geometry")
        if math.dist(pivot, (x, y)) > tolerance:
            raise ValueError("Animation pivot drift")
