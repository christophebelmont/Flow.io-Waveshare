# Compatibility entry point; all generator logic lives in shared/build.
from pathlib import Path

try:
    Import("env")  # type: ignore[name-defined]
except NameError:
    env = None

_ROOT = Path(env.subst("$PROJECT_DIR")).resolve() if env is not None else Path(__file__).resolve().parents[2]
FLOW_DATAMODEL_SOURCE_ROOT = _ROOT / "NextionRemoteDisplay"
_SHARED = _ROOT / "shared" / "build" / "generate_datamodel.py"
exec(compile(_SHARED.read_text(encoding="utf-8"), str(_SHARED), "exec"), globals())
