"""Drive pageCalib in the native simulator: exact frames, states and navigation.

Run inside the pinned nxwright environment: python test_nextion_calibration_runtime.py [SOURCE]
"""
from pathlib import Path
import sys

from nxwright.mcp_server.headless import HeadlessSimulation

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source"


class Screen:
    def __init__(self, source):
        self.sim = HeadlessSimulation(source, page="pageCfgMenu")
        self.seen = 0

    def tap(self, x, y):
        self.sim.press(x, y)
        self.sim.release()
        self.sim.wait(60)

    def frames(self):
        """Bytes sent since the last call, status polls removed."""
        entries = [e for e in self.sim.log() if e["number"] > self.seen]
        self.seen = entries[-1]["number"] if entries else self.seen
        sent = " ".join(e["line"].split("SIM SEND: ")[1] for e in entries if "SIM SEND: " in e["line"])
        for sensor in range(5):
            sent = sent.replace(f"23 03 60 16 {sensor:02X}", "")
        return " ".join(sent.upper().split())

    def reply(self, **texts):
        for name, text in texts.items():
            self.sim.send(f'pageCalib.{name}.txt="{text}"')
        self.sim.wait(1500)

    def page(self):
        return self.sim.screen(False)["page"]

    def value(self, name):
        return self.sim.values([name])[name]


def main():
    s = Screen(Path(sys.argv[1]) if len(sys.argv) > 1 else SOURCE)
    try:
        s.frames()
        s.tap(600, 45)
        assert s.page() == "pageCalib"
        assert s.frames() == "23 02 51 06 23 02 50 14 23 03 60 17 00"  # leave menu, page 20, select pH
        s.reply(vaState="00001")
        s.tap(660, 437)
        assert s.frames() == ""  # Apply stays inert without a valid result
        s.tap(450, 220)
        assert s.frames() == "23 03 60 17 08"  # measure point 1
        s.reply(tM1="7,08", vaState="00102")
        s.tap(680, 220)  # keypad: 7 , , 0 0 (the second comma is ignored)
        for key in ((475, 133), (560, 343), (560, 343), (475, 343), (475, 343)):
            s.tap(*key)
        assert s.value("tPad.txt") == "7,00"
        s.tap(733, 343)
        assert s.frames() == "23 07 60 17 20 37 2C 30 30"  # reference 1 as text
        s.reply(bR1="7,00", vaState="00303")
        s.tap(525, 220)
        assert s.frames() == "23 03 60 17 08"  # remeasure point 1
        s.tap(450, 278)
        assert s.frames() == "23 03 60 17 10"  # measure point 2
        s.reply(vaState="31910")
        assert s.value("vaFlags.val") == 3  # late state of another probe is ignored
        s.reply(vaState="03110")
        s.tap(660, 437)
        assert s.frames() == "23 03 60 17 18"  # apply
        s.reply(vaState="03110")
        s.sim.wait(6000)
        assert s.value("vaCode.val") == 40 and s.value("vaFlags.val") == 15
        s.tap(660, 437)
        assert s.frames() == ""  # link lost: nothing can be applied
        s.tap(117, 360)
        assert s.frames() == "23 03 60 17 04"  # air temperature, single point
        s.reply(vaState="40005")
        s.tap(450, 278)
        assert s.frames() == ""  # no second point
        s.tap(680, 220)
        for key in ((475, 273), (733, 273), (733, 343)):
            s.tap(*key)
        assert s.frames() == "23 05 60 17 24 2D 31"  # "-1"
        s.tap(117, 437)
        assert s.page() == "pageCfgMenu" and s.frames() == "23 02 50 0A"
        s.tap(600, 45)
        s.tap(40, 30)
        assert s.page() in ("pageHome", "pageHomeAnim")
        print("pageCalib runtime: ok")
    finally:
        s.sim.stop()


if __name__ == "__main__":
    main()
