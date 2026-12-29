#!/usr/bin/env python3
"""Check local struct stores in IR without reading uninitialized memory."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default='build/dq-comp')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / 'probe.dq'
        source.write_text('''
struct SHeader:
    signature : uint32
    payload : [7]uint32
endstruct

func Read(header : ^SHeader) [[external]] ..

func Probe():
    var header : SHeader
    header.signature = 0
    Read(%header)
    var cleared : SHeader = {}
    Read(%cleared)
endfunc
''')
        ir = subprocess.check_output([
            args.compiler, '--target=arm_m0-bare', '-O0', '-c', '-ir',
            '-o', str(source.with_suffix('.o')), str(source),
        ], stderr=subprocess.STDOUT, text=True)
        probe = ir.split('::Probe"()', 1)[1].split('ret void', 1)[0]
        before, after = probe.split('call void @Read(ptr %header)')
        assert 'store i32 0' in before, ir
        assert 'zeroinitializer' not in before and 'llvm.memset' not in before, ir
        assert 'store %SHeader zeroinitializer, ptr %cleared' in after, ir


if __name__ == '__main__':
    main()
