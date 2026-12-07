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

def segmented_gauge_angle(value, anchors):
    """Interpolate between measured (value, unwrapped clockwise angle) pairs.

    The scale may be nonlinear; its direction must remain consistent.
    Return None for unavailable/non-finite telemetry, never an invented zero.
    """
    if len(anchors) < 2 or any(len(pair) != 2 or not all(math.isfinite(v) for v in pair)
                               for pair in anchors):
        raise ValueError("Invalid measured gauge anchors")
    for (lo, a), (hi, b) in zip(anchors, anchors[1:]):
        if hi <= lo or (b-a)*(anchors[-1][1]-anchors[0][1]) <= 0:
            raise ValueError("Non-monotonic measured gauge scale")
    if abs(anchors[-1][1]-anchors[0][1]) > 360:
        raise ValueError("Gauge rotation exceeds one turn")
    if value is None or not math.isfinite(value):
        return None
    value = min(max(value, anchors[0][0]), anchors[-1][0])
    for (lo, a), (hi, b) in zip(anchors, anchors[1:]):
        if value <= hi:
            return a + (value-lo)/(hi-lo)*(b-a)
    raise AssertionError("Clamped value outside measured scale")


def required_gauge_samples(anchors, thresholds):
    """Test inputs derive from measured scale; never predict observed pixels."""
    lo, hi = anchors[0][0], anchors[-1][0]
    values = [lo + (hi-lo)*i/4 for i in range(5)]
    values += [value for value, _ in anchors] + list(thresholds)
    values += [lo-(hi-lo), hi+(hi-lo), None]
    return list(dict.fromkeys(values))


def expected_gauge_samples(gauge):
    """Predict positions from measured anchors, independently of observed pixels."""
    result = []
    for value in required_gauge_samples(gauge["anchors"], gauge["thresholds"]):
        angle = segmented_gauge_angle(value, gauge["anchors"])
        result.append(dict(value=value, tip=None if angle is None else
                           needle_tip(gauge["center"], gauge["radius"], angle)))
    return result


def observed_marker_tip(image, rect, rgb):
    """Find a unique, explicitly declared needle-tip marker in a native capture.

    An ambiguous colour cannot prove the tip; require a different marker or
    retain the manual measurement. Do not search near the expected position.
    """
    validate_rect(rect, *image.size)
    if len(rgb) != 3 or any(type(v) is not int or not 0 <= v <= 255 for v in rgb):
        raise ValueError("Invalid needle marker colour")
    x, y, w, h = rect
    pixels = image.convert("RGB").load()
    matches = [(a, b) for b in range(y, y+h) for a in range(x, x+w)
               if pixels[a, b] == tuple(rgb)]
    if len(matches) > 1:
        raise ValueError("Ambiguous needle tip marker")
    return list(matches[0]) if matches else None


def validate_measured_gauge(gauge, width, height):
    """Validate separately measured anchors and observed needle positions."""
    anchors = gauge["anchors"]
    center, radius = gauge["center"], gauge["radius"]
    lo, hi = anchors[0][0], anchors[-1][0]
    # Validate calibration before inspecting its sample outputs.
    segmented_gauge_angle(lo, anchors)
    if not (math.isfinite(radius) and radius > 0 and
            radius <= center[0] < width-radius and radius <= center[1] < height-radius):
        raise ValueError("Gauge center or radius outside native screen")
    thresholds = gauge["thresholds"]
    if not all(math.isfinite(v) and lo <= v <= hi for v in thresholds):
        raise ValueError("Threshold outside measured scale")
    required = required_gauge_samples(anchors, thresholds)
    samples = gauge["samples"]
    for value in required:
        if not any(s["value"] == value for s in samples):
            raise ValueError(f"Missing needle sample: {value}")
    # An observed tip is an actual design/simulation measurement, not a
    # second use of the same formula by the caller.
    for sample in samples:
        value = sample["value"]
        if value is not None and not math.isfinite(value):
            raise ValueError("Non-finite needle sample")
        angle = segmented_gauge_angle(value, anchors)
        tip = sample["tip"]
        if angle is None:
            if tip is not None:
                raise ValueError("Unavailable telemetry must not show a needle")
        else:
            if (not isinstance(tip, (list, tuple)) or len(tip) != 2 or
                    not all(math.isfinite(v) for v in tip) or
                    math.dist(needle_tip(center, radius, angle), tip) > 1):
                raise ValueError(f"Needle at wrong graduation: {value}")


def needle_tip(center, radius, angle):
    """Angle in degrees, clockwise from positive horizontal axis."""
    if radius <= 0 or not all(math.isfinite(v) for v in (*center, radius, angle)):
        raise ValueError("Invalid needle geometry")
    a = math.radians(angle)
    return center[0]+radius*math.cos(a), center[1]+radius*math.sin(a)

def validate_frame_geometry(frames, tolerance=0.5):
    """Frames contain size and measured pivot in local pixel coordinates."""
    if not frames or not math.isfinite(tolerance) or tolerance < 0:
        raise ValueError("Missing frames or invalid tolerance")
    size, pivot = frames[0]["size"], frames[0]["pivot"]
    for frame in frames:
        w, h = frame["size"]
        x, y = frame["pivot"]
        if (frame["size"] != size or type(w) is not int or type(h) is not int or
                not all(math.isfinite(v) for v in (x, y)) or not (0 <= x < w and 0 <= y < h)):
            raise ValueError("Inconsistent frame geometry")
        if math.dist(pivot, (x, y)) > tolerance:
            raise ValueError("Animation pivot drift")

