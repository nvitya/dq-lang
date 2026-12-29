#!/usr/bin/env python3
"""Check Cortex-M0 machine code for mixed optimization levels without LTO."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default='build/dq-comp')
    args = parser.parse_args()
    nm = shutil.which('llvm-nm') or 'nm'
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / 'mixed.dq'
        source.write_text('''
func Copy(src : ^byte, dst : ^byte, len : uint) [[cexport, optimize('z')]]:
    while len <> 0:
        dst^ = src^
        ++dst
        ++src
        --len
    endwhile
endfunc

func Plain(x : int) -> int [[cexport]]:
    return x + 1
endfunc
''')

        def sizes(level):
            obj = source.with_suffix('.o')
            subprocess.run([args.compiler, '--target=arm_m0-bare', '-c', level,
                            '-o', str(obj), str(source)], check=True)
            symbols = subprocess.check_output([nm, '-S', str(obj)], text=True)
            result = {}
            for line in symbols.splitlines():
                if ' T ' in line:
                    _, size, _, name = line.split()
                    result[name] = int(size, 16)
            return result

        debug = sizes('-O0')
        small = sizes('-Oz')
        assert debug['Copy'] == small['Copy'], (debug, small)
        assert debug['Plain'] > small['Plain'], (debug, small)


if __name__ == '__main__':
    main()
