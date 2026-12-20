"""Cross-compile isolated PC client units. No runtime linkage yet."""
from pathlib import Path
import shutil
import subprocess


def main():
    root = Path(__file__).resolve().parents[1]
    src = root / 'upstream/nolf/src'
    out = root / 'build/client-units'
    sdk = out / 'sdk'
    shutil.copytree(src / 'LT2/sdk/inc', sdk, dirs_exist_ok=True)
    header = sdk / 'ltbasedefs.h'
    data = header.read_bytes()
    for before, after in [(b'} ##name##_t', b'} name##_t'),
                          (b'm_pArray = m_Array;', b'this->m_pArray = m_Array;'),
                          (b'm_MaxListSize = size;', b'this->m_MaxListSize = size;')]:
        if data.count(before) != 1:
            raise ValueError(f'Unexpected SDK header near {before!r}')
        data = data.replace(before, after)
    header.write_bytes(data)
    paths = ['engine/server', 'engine/lithtech', 'game/Shared',
             'game/ObjectDLL', 'modern/render']
    flags = ['-std=gnu++17', '-DNOLFSRC_MODERN', '-D__int64=long long',
             '-D_MAX_PATH=260', '-D_stricmp=strcasecmp', '-include', 'strings.h',
             '-ffunction-sections', '-fdata-sections', '-O2', f'-I{sdk}']
    flags.extend(f'-I{src / path}' for path in paths)
    objects = []
    for unit in ('clientmgr2', 'clientmgr3'):
        source = src / 'engine/lithtech' / (unit + '.cpp')
        adapted = out / source.name
        adapted.write_bytes(b''.join(
            line.replace(b'\\', b'/') if line.startswith(b'#include') else line
            for line in source.read_bytes().splitlines(keepends=True)))
        obj = out / (unit + '.o')
        subprocess.run(['arm-vita-eabi-g++', *flags, '-c', adapted, '-o', obj], check=True)
        objects.append(obj)
    subprocess.run(['arm-vita-eabi-ar', 'rcs', out / 'libltclient.a', *objects], check=True)


if __name__ == '__main__':
    main()
