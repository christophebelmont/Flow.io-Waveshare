"""Drive pageCalib in the native simulator: exact frames, states and navigation.

Covers the common 5/7-inch HMI and the 3.5-inch one, which must emit the same
requests. Run inside the pinned nxwright environment.
"""
from pathlib import Path

from nxwright.mcp_server.headless import HeadlessSimulation

ROOT = Path(__file__).resolve().parents[2]
RELEASE = ROOT / "nextion/releases/7.0.0"
SOURCE = RELEASE / "FlowIO_Nextion_NX8048P050_011-7.0.0/source"
SOURCE_35 = RELEASE / "FlowIO_Nextion_NX4832K035_011-7.0.0/source"


class Screen:
    def __init__(self, source, page):
        self.sim = HeadlessSimulation(source, page=page)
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


def check_large():
    s = Screen(SOURCE, "pageCfgMenu")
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
    finally:
        s.sim.stop()


def check_small():
    s = Screen(SOURCE_35, "pageHomeSwtch")
    try:
        s.frames()
        s.tap(395, 290)
        assert s.page() == "pageCalib" and s.frames() == "23 02 50 14"
        s.sim.wait(1500)
        assert s.frames() == ""  # no request before a probe is chosen
        s.tap(80, 90)
        assert s.frames() == "23 03 60 17 00"
        s.reply(vaState="00001")
        s.tap(388, 294)
        assert s.frames() == ""  # Apply inert
        s.tap(180, 106)
        assert s.frames() == "23 03 60 17 08"
        s.reply(tM1="7,08", vaState="00102")
        s.tap(316, 106)  # the "Réf." label opens the keypad too
        for key in ((197, 74), (276, 281), (276, 281), (197, 281), (197, 281)):
            s.tap(*key)
        assert s.value("tPad.txt") == "7,00"
        s.tap(434, 281)
        assert s.frames() == "23 07 60 17 20 37 2C 30 30"
        s.reply(bR1="7,00", vaState="00303")
        s.tap(260, 106)
        assert s.frames() == "23 03 60 17 08"  # remeasure point 1
        s.tap(180, 154)
        assert s.frames() == "23 03 60 17 10"
        s.tap(400, 106)
        s.tap(355, 281)
        assert s.value("vaView.val") == 1 and s.frames() == ""  # cancel sends nothing
        s.reply(vaState="03110")
        s.tap(388, 294)
        assert s.frames() == "23 03 60 17 18"
        s.reply(vaState="03110")
        s.sim.wait(6000)
        assert s.value("vaCode.val") == 40 and s.value("vaFlags.val") == 15
        s.tap(388, 294)
        assert s.frames() == ""  # link lost
        s.tap(88, 294)
        s.tap(320, 200)
        assert s.frames() == "23 03 60 17 04"  # air temperature
        s.reply(vaState="40005")
        s.tap(180, 154)
        assert s.frames() == ""  # no second point
        s.tap(88, 294)
        s.tap(88, 294)
        assert s.page() == "pageHomeSwtch"
        s.tap(395, 290)
        s.tap(28, 294)
        assert s.page() == "pageHome"
    finally:
        s.sim.stop()


def main():
    check_large()
    check_small()
    print("pageCalib runtime: ok")


if __name__ == "__main__":
    main()
