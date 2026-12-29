#!/usr/bin/env python3
"""Regression tests for package roots and package ownership."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile


def run(compiler):
    with tempfile.TemporaryDirectory(prefix='dq-module-paths-') as directory:
        root = Path(directory)

        def write(name, text):
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
            return path

        def compile(source, *options, error=None):
            result = subprocess.run(
                [str(compiler), '--no-use-sys', '--diagnostic-format=jsonl',
                 str(source), *map(str, options)], cwd=root, capture_output=True,
                text=True, timeout=30)
            output = result.stdout + result.stderr
            if error:
                assert result.returncode and error in output, output
            else:
                assert result.returncode == 0, output
            return output

        nested = write('packages/lib/deep/module.dq',
                       'use ^/helper\nconst VALUE : int = ROOT_VALUE\n')
        write('packages/lib/helper.dq', 'const ROOT_VALUE : int = 7\n')
        paths = ['--pkg-path', root / 'packages']
        compile(nested, '-c', *paths)
        def link_directory(link, target):
            if os.name == 'nt':
                subprocess.run(['cmd', '/d', '/c', 'mklink', '/J', link, target], check=True)
            else:
                link.symlink_to(target, target_is_directory=True)

        # Match dq-pkg's local directory links, including Windows junctions.
        link_directory(root / 'search-alias', root / 'packages')
        compile(nested, '-c', '--pkg-path', root / 'search-alias')
        (root / 'links').mkdir()
        link_directory(root / 'links/lib', root / 'packages/lib')
        compile(nested, '-c', '--pkg-path', root / 'links')
        if os.name != 'nt':
            (root / 'source-alias.dq').symlink_to(nested)
            compile(root / 'source-alias.dq', '-c', '--pkg-path', root / 'links')

        # Last search path wins; the shadowed source is not the active package.
        override = write('override/lib/deep/module.dq', nested.read_text())
        write('override/lib/helper.dq', 'const ROOT_VALUE : int = 19\n')
        overrides = [*paths, '--pkg-path', root / 'override']
        compile(override, '-c', *overrides)
        compile(nested, '-c', *overrides, error='ModuleNotFound')
        compile(nested, '-c', '--pkg-path', root / 'override', *paths)

        outside = write('packages/lib_extra/module.dq',
                        'use ^/helper\n')
        # lib_extra is outside the symlinked lib package, despite its prefix.
        compile(outside, '-c', '--pkg-path', root / 'links', error='ModuleNotFound')
        missing = write('standalone/deep/missing.dq',
                        'use ../../../../../../../../../../missing\n')
        compile(missing, '-c', error='ModuleRootInvalid')

        # External modules with identical basenames need distinct artifacts.
        # A transitive import also exercises cached source and link resolution.
        write('left/value/value.dq', 'func Value() -> int:\n    return 11\nendfunc\n')
        write('app/deep/shared.dq', 'func Shared() -> int:\n    return 0\nendfunc\n')
        write('left/deep/api.dq',
              'use ../value\nuse project/shared\n'
              'func Left() -> int:\n    return Value() + Shared()\nendfunc\n')
        write('right/value.dq', 'func Right() -> int:\n    return 23\nendfunc\n')
        main = write('app/deep/main.dq',
                     'use left/deep/api\nuse right/value\nuse ./shared\n'
                     'func printf(fmt : ^char, ...) -> int [[external]] ..\n'
                     'func *Main():\n    printf("%d\\n", Left() + Right() + Shared())\nendfunc\n')
        executable = root / 'app/test'
        compile(main, '-o', executable, '--pkg=left:left', '--pkg=right:right')
        assert subprocess.check_output([str(executable)], text=True).strip() == '34'
        artifacts = list((main.parent / '.dqbuild').rglob('*.dqm_if'))
        dependencies = {p: p.stat().st_mtime_ns for p in artifacts if p.stem != 'main'}
        assert len(dependencies) >= 3, dependencies
        compile(main, '-o', executable, '--pkg=left:left', '--pkg=right:right')
        assert all(p.stat().st_mtime_ns == stamp for p, stamp in dependencies.items()), dependencies
        assert subprocess.check_output([str(executable)], text=True).strip() == '34'
        # Adding a direct file shadows the directory even in a cached transitive import.
        direct = write('left/value.dq', 'func Value() -> int:\n    return 12\nendfunc\n')
        compile(main, '-o', executable, '--pkg=left:left', '--pkg=right:right')
        assert subprocess.check_output([str(executable)], text=True).strip() == '35'

        write('left/value.dq', 'func Value() -> int:\n    return 13\nendfunc\n')
        compile(main, '-o', executable, '--pkg=left:left', '--pkg=right:right')
        assert subprocess.check_output([str(executable)], text=True).strip() == '36'
        direct.unlink()
        compile(main, '-o', executable, '--pkg=left:left', '--pkg=right:right')
        assert subprocess.check_output([str(executable)], text=True).strip() == '34'

        # Duplicate and nested physical roots conflict even without imports.
        plain = write('plain/main.dq', 'const NAME : rostr = DQ.PKGNAME\n')
        compile(plain, '-c', '--pkg=first:packages/lib', '--pkg=second:links/lib',
                error='Package roots overlap')
        compile(plain, '-c', *paths, '--pkg=deep:packages/lib/deep',
                error='Package roots overlap')
        write('plain/vendor/nested/nested.dq', '')
        compile(plain, '-c', '--pkg-path', 'plain/vendor', error='Package roots overlap')
        compile(plain, '-c', '--pkg=project:packages/lib', error='outside all configured packages')
        escape = write('plain/escape.dq', 'use ../packages/lib/helper\n')
        compile(escape, '-c', *paths, error='ModuleRootInvalid')
        link_directory(root / 'plain/linked', root / 'packages/lib')
        escape.write_text('use project/linked/helper\n')
        compile(escape, '-c', *paths, error='ModuleRootInvalid')

        escape.write_text('#include "../packages/lib/helper.dq"\n')
        compile(escape, '-c', *paths, error='CDirIncFileLoad')

        # One shared package can consume different applications' trace modules.
        write('driver/driver.dq', 'use project/trace\n'
              'func Read() -> int:\n    return TRACE_VALUE\nendfunc\n')
        opts = ['--pkg=driver:driver', '--package-build-root', 'cache']
        for name, value in [('one', 7), ('two', 19)]:
            write(name + '/src/trace.dq', f'const TRACE_VALUE : int = {value}\n')
            write(name + '/src/main.dq', 'use driver\nuse ^/trace\n'
                  'func printf(fmt : ^char, ...) -> int [[external]] ..\n'
                  'func *Main():\n    printf("%d\\n", Read() + TRACE_VALUE)\nendfunc\n')
            write(name + '/app.dqproj', "main = 'src/main.dq'\n")
        for name, value in [('one', 14), ('two', 38), ('one', 14)]:
            compile(root / name / 'app.dqproj', *opts, '-o', executable)
            assert subprocess.check_output([str(executable)], text=True).strip() == str(value)

        def build_app(name):
            output = root / name / 'result'
            compile(root / name / 'app.dqproj', *opts, '--build-tag', name, '-o', output)
            return subprocess.check_output([str(output)], text=True).strip()

        with ThreadPoolExecutor(max_workers=2) as workers:
            assert list(workers.map(build_app, ['one', 'two'])) == ['14', '38']

        write('driver/driver.dq', 'use project/src/trace\n'
              'func Read() -> int:\n    return TRACE_VALUE\nendfunc\n')
        write('one/app.dqproj', "main = 'src/main.dq'\npkg = 'project:.'\n")
        write('one/src/main.dq', 'use driver\nuse ./trace\nuse ^/src/trace as t --\n')
        compile(root / 'one/app.dqproj', *opts, '-c')
        print('PASS: package discovery, symlinks, overrides, project imports, disjoint roots and shared caches')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=Path(__file__).resolve().parents[1] / 'build/dq-comp')
    run(parser.parse_args().compiler.resolve())
