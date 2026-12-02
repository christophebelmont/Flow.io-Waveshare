"""Isolate classic ESP32 RemoteDisplay sources from the Waveshare S3 build.

This script executes only in [env:NextionRemoteDisplay]. The upstream
RemoteDisplay generators remain scoped to NextionRemoteDisplay/.
"""
from pathlib import Path
Import("env")

root = Path(env.subst("$PROJECT_DIR"))
remote = root / "NextionRemoteDisplay"
source = remote / "src"
headers = remote / "include"
for directory in (source, headers):
    if not directory.is_dir():
        raise RuntimeError(f"Missing RemoteDisplay directory: {directory}")

env.Replace(PROJECT_SRC_DIR=str(source), PROJECT_INCLUDE_DIR=str(headers))
env.Append(CPPPATH=[str(source), str(headers)])
print(f"[RemoteDisplay] isolated ESP32 source tree: {source}")
