"""Measure LVGL static RAM before attempting a firmware port. Run in the IDF environment."""
import argparse
import json
import os
import shlex
from pathlib import Path
import subprocess
import tempfile


def probe(build, lvgl):
    root = Path(__file__).resolve().parent
    db = json.loads((build / 'compile_commands.json').read_text())
    flags = next(c for c in db if Path(c['file']).name == 'eg_shell.c')
    compiler = flags['command'].split(' -o ')[0]
    size = compiler.split('gcc')[0] + 'size'
    total = 0
    with tempfile.TemporaryDirectory(dir=build) as temp:
        for source in (lvgl / 'src/stdlib/builtin/lv_mem_core_builtin.c', root / 'candidate.c',
                       Path(flags['file'])):
            obj = Path(temp) / (source.stem + '.o')
            cmd = (f'{compiler} -I"{root}" -I"{lvgl}" -DLV_CONF_INCLUDE_SIMPLE=1 '
                   f'-DLV_KCONFIG_IGNORE=1 -fstack-usage -c "{source}" -o "{obj}"')
            # Use the trusted local IDF compilation database, preserving native quoting.
            subprocess.run(cmd if os.name == 'nt' else shlex.split(cmd), cwd=flags['directory'], check=True)
            result = subprocess.check_output([size.strip('"'), str(obj)], text=True)
            text, data, bss = map(int, result.splitlines()[-1].split()[:3])
            if source.name != 'eg_shell.c':
                total += bss
            stack = max(int(line.split('\t')[1]) for line in obj.with_suffix('.su').read_text().splitlines())
            print(source.name, 'text', text, 'data', data, 'bss', bss, 'max single frame', stack)
    print('LVGL object BSS subtotal', total)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('lvgl', type=Path)
    args = parser.parse_args()
    probe(args.build.resolve(), args.lvgl.resolve())
