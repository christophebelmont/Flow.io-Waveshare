import unittest
from hmi_geometry import validate_rect, validate_touch, gauge_angle, needle_tip, validate_frame_geometry

class GeometryTests(unittest.TestCase):
    def test_rectangles(self):
        validate_rect((0, 0, 800, 480), 800, 480)
        for rect in ((-1,0,10,10),(790,0,11,10),(0,0,0,10),(0,470,10,11)):
            with self.subTest(rect=rect), self.assertRaises(ValueError):
                validate_rect(rect,800,480)

    def test_touch(self):
        validate_touch((10,10,40,40),(8,8,44,44),800,480)
        with self.assertRaises(ValueError):
            validate_touch((10,10,40,40),(12,12,40,40),800,480)

    def test_gauge_ranges(self):
        # Synthetic angles: actual artwork calibration must be measured separately.
        for lo,hi in ((6.5,8.5),(600,800),(0,2.5)):
            for fraction in (0,.25,.5,.75,1):
                with self.subTest(lo=lo, fraction=fraction):
                    self.assertAlmostEqual(gauge_angle(lo+(hi-lo)*fraction,lo,hi,135,270),135+270*fraction)
            self.assertEqual(gauge_angle(lo-1,lo,hi,135,270),135)
            self.assertEqual(gauge_angle(hi+1,lo,hi,135,270),405)

    def test_reverse_sweep(self):
        self.assertAlmostEqual(gauge_angle(5,0,10,270,-180),180)

    def test_invalid_gauge(self):
        for args in ((1,2,2,0,180),(1,0,2,0,0),(float("nan"),0,2,0,180)):
            with self.assertRaises(ValueError):
                gauge_angle(*args)

    def test_needle_tip(self):
        x,y = needle_tip((100,100),20,270)
        self.assertAlmostEqual(x,100)
        self.assertAlmostEqual(y,80)

    def test_gauge_marker_from_independent_pixels(self):
        from PIL import Image
        from hmi_geometry import expected_gauge_samples, observed_marker_tip, validate_measured_gauge
        gauge = dict(anchors=[[0, 0], [4, 180]], center=[20, 20], radius=10, thresholds=[2])
        expected = expected_gauge_samples(gauge)
        measured = []
        for sample in expected:
            image = Image.new("RGB", (40, 40), (0, 0, 0))
            if sample["tip"] is not None:
                image.putpixel(tuple(round(v) for v in sample["tip"]), (255, 0, 0))
            measured.append(dict(value=sample["value"], tip=observed_marker_tip(
                image, (0, 0, 40, 40), [255, 0, 0])))
        validate_measured_gauge({**gauge, "samples": measured}, 40, 40)
        measured[0]["tip"] = [10, 20]
        with self.assertRaises(ValueError):
            validate_measured_gauge({**gauge, "samples": measured}, 40, 40)
        image.putpixel((1, 1), (255, 0, 0))
        image.putpixel((2, 2), (255, 0, 0))
        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            observed_marker_tip(image, (0, 0, 40, 40), [255, 0, 0])

    def test_frames(self):
        frame = {"size":(40,40),"pivot":(20,20)}
        validate_frame_geometry([frame,{"size":(40,40),"pivot":(20.3,20)}])
        for bad in ({"size":(41,40),"pivot":(20,20)},{"size":(40,40),"pivot":(21,20)}):
            with self.assertRaises(ValueError):
                validate_frame_geometry([frame,bad])

if __name__ == "__main__":
    unittest.main()
