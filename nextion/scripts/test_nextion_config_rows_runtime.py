"""Each settings row must use its own value type. Run inside the nxwright environment."""
from pathlib import Path

from nxwright.mcp_server.headless import HeadlessSimulation

RELEASE = Path(__file__).resolve().parents[2] / "nextion/releases/7.0.0"


def main():
    for model in ("NX4832K035_011", "NX8048P050_011"):
        source = RELEASE / f"FlowIO_Nextion_{model}-7.0.0/source"
        sim = HeadlessSimulation(source, page="pageCfgMenu")
        try:
            for row in range(6):
                for other in range(6):  # Every other row holds a text.
                    sim.send(f"vaEditType{other}.val={3 if other == row else 0}")
                last = sim.log()[-1]["number"]
                sim.send(f"click tV{row},1")
                sent = " ".join(e["line"] for e in sim.log(after=last))
                assert f"23 02 52 0{row}" in sent, (model, row, sent)
                assert sim.screen(False)["page"] == "pageCfgMenu", (model, row)
        finally:
            sim.stop()
    print("settings rows runtime: ok")


if __name__ == "__main__":
    main()
