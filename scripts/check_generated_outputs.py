"""Fail if Git tracks any build output, even when it is freshly committed."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PATHS = ('binary/', 'NextionRemoteDisplay/binary/', 'data/wc/',
         'src/Core/Generated/RuntimeUi*_Generated.h',
         'src/Core/Generated/Module*_Generated.h',
         'src/Core/Generated/DataValueCatalog_Generated.h',
         'src/Core/Generated/EquipmentMetric_Generated.h',
         'NextionRemoteDisplay/src/Core/Generated/*_Generated.h',
         'src/Modules/HMIModule/ConfigMenuPaths_Generated.h')


def main():
    tracked = subprocess.check_output(['git', 'ls-files', '--', *PATHS], cwd=ROOT, text=True)
    if tracked:
        raise SystemExit('Build outputs must not be tracked:\n' + tracked)


if __name__ == '__main__':
    main()
