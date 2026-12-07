#!/usr/bin/env python3
"""Exercise filtration timers and native Home return on the published HMI sources."""
from pathlib import Path

from nxwright.mcp_server.headless import HeadlessSimulation

ROOT = Path(__file__).resolve().parents[2] / "nextion/releases/7.0.0"


def check(model, page, frame, timer, native_skin=None):
    source = ROOT / f"FlowIO_Nextion_{model}-7.0.0/source"
    sim = HeadlessSimulation(source, page=page)
    try:
        def value(name):
            return sim.values([name])[name]

        def state(bits):
            sim.send(f"globals.vaStates.val={bits}")
            if model != "NX4832K035_011":
                sim.send("click bUpdateBt,1")
            sim.wait(120)

        if native_skin is not None:
            sim.send(f"globals.vaHomeSkin.val={native_skin}")
        state(0)
        stopped = value(frame)
        sim.wait(120)
        assert value(frame) == stopped, (model, page, "OFF moves")
        state(1)
        assert value(timer + ".en") == 1
        running = value(frame)
        sim.wait(120)
        assert value(frame) != running, (model, page, "ON does not move")
        # Return from a different page while Flow.io has not changed the state.
        sim.send("page pageCfgMenu")
        if native_skin is None:
            sim.send("page pageHome")
        else:
            sim.send("click bHome,0")
        assert sim.screen()["page"] == page, (model, page, "wrong Home")
        sim.wait(120)
        running = value(frame)
        sim.wait(120)
        assert value(frame) != running, (model, page, "return stops motor")
        state(0)
        stopped = value(frame)
        sim.wait(120)
        assert value(frame) == stopped, (model, page, "OFF after return moves")
        state(1)
        running = value(frame)
        sim.wait(120)
        assert value(frame) != running, (model, page, "restart fails")
        print(f"PASS: {model} {page}: OFF, ON, native return, OFF, restart")
    finally:
        sim.stop()


if __name__ == "__main__":
    check("NX4832K035_011", "pageHome", "temp", "tmAnim")
    # 5/7 share this HMI master, with separately verified device-specific TFTs.
    check("NX8048P050_011", "pageHome", "varPROP00", "tmPropeller", 0)
    check("NX8048P050_011", "pageHomeAnim", "varPROP00", "tmPropeller", 1)
