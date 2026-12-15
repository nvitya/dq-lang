#!/usr/bin/env python3
"""Opt-in Windows cross-compilation tests; requires llvm-mingw and Wine."""

import argparse
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys


class WindowsTests:
    def __init__(self, args):
        self.root = Path(__file__).resolve().parent.parent
        self.compiler = Path(args.compiler).resolve()
        self.mingw = Path(args.mingw_root).resolve()
        self.wine = str(Path(args.wine).resolve()) if os.sep in args.wine else args.wine
        self.windows_release = Path(args.windows_release).resolve() if args.windows_release else None
        self.build = self.root / "build" / "test-windows"
        self.cases = self.build / "cases"
        self.logs = self.build / "logs"
        self.env = dict(os.environ, DQ_MINGW_ROOT=str(self.mingw),
                        WINEPREFIX=str(self.build / "wine"), WINEDEBUG="-all",
                        WINEARCH="win64")
        self.command_count = 0

    def prepare(self):
        if not sys.platform.startswith("linux"):
            raise RuntimeError("The Windows cross-compilation suite requires a Linux host")
        driver = self.mingw / "bin" / "x86_64-w64-mingw32-clang++"
        for tool in (self.compiler, driver, self.mingw / "bin" / "ld.lld", self.wine):
            if not shutil.which(str(tool)):
                raise RuntimeError(f"Required executable is missing: {tool}")
        target = self.mingw / "x86_64-w64-mingw32"
        for name in ("lib/crt2.o", "lib/libucrt.a", "lib/libkernel32.a",
                     "bin/libc++.dll", "bin/libunwind.dll"):
            if not (target / name).is_file():
                raise RuntimeError(f"Required Windows runtime file is missing: {target / name}")
        self.logs.mkdir(parents=True, exist_ok=True)
        # Reset only this suite's cases; retain the dedicated Wine prefix.
        if self.cases.exists():
            shutil.rmtree(self.cases)
        shutil.copytree(self.root / "autotest" / "cross-windows", self.cases)
        for source in ("autotest/tests/exceptions/sigsegv_catch.dq",
                       "autotest/tests/exceptions/sigsegv_top_level.dq",
                       "autotest/tests/stdpkg/threads.dq", "autotest/tests/stdpkg/msgchannel.dq",
                       "autotest/tests/shell/process.dq",
                       "stdpkg/file/autotest/temp_tree.dq",
                       "stdpkg/threads/examples/wait_test.dq", "stdpkg/threads/examples/stress_test.dq",
                       "stdpkg/threads/examples/work_distribution.dq"):
            shutil.copy2(self.root / source, self.cases)
        for dll in (target / "bin").glob("*.dll"):
            shutil.copy2(dll, self.cases / dll.name)
        self.run([self.wine, "--version"])

    def run(self, args, *, env=None, expected=0, contains=()):
        args = [str(arg) for arg in args]
        self.command_count += 1
        log = self.logs / f"{self.command_count:03}.log"
        try:
            result = subprocess.run(args, cwd=self.cases, env=env or self.env,
                                    capture_output=True, text=True, errors="replace", timeout=120)
        except subprocess.TimeoutExpired as error:
            log.write_text(shlex.join(args) + "\nTIMEOUT\n" +
                           (error.stdout or b"").decode(errors="replace") +
                           (error.stderr or b"").decode(errors="replace"))
            raise RuntimeError(f"Command timed out; see {log}") from error
        output = result.stdout + result.stderr
        log.write_text(shlex.join(args) + "\n" + output)
        if result.returncode != expected:
            raise RuntimeError(f"Exit code {result.returncode}, expected {expected}; see {log}\n{output}")
        for text in contains:
            if text not in output.replace("\r\n", "\n"):
                raise RuntimeError(f"Missing output {text!r}; see {log}\n{output}")
        return output

    def compile(self, source, *options, target="x64-windows", env=None, expected=0, contains=()):
        return self.run([self.compiler, self.cases / source, "--target=" + target,
                         "--build-root", self.cases, "--package-build-root", self.cases,
                         *options], env=env, expected=expected, contains=contains)

    def check_image(self, name, executable=False):
        data = (self.cases / name).read_bytes()
        offset = 0
        if executable:
            if data[:2] != b"MZ":
                raise RuntimeError(f"{name} is not a PE executable")
            offset = struct.unpack_from("<I", data, 60)[0]
            if data[offset:offset + 4] != b"PE\0\0":
                raise RuntimeError(f"{name} has no PE signature")
            offset += 4
            if struct.unpack_from("<H", data, offset + 20)[0] != 0x20B:
                raise RuntimeError(f"{name} is not PE32+")
        if struct.unpack_from("<H", data, offset)[0] != 0x8664:
            raise RuntimeError(f"{name} is not AMD64 COFF")

    def execute(self, name, *args, expected=0, contains=()):
        self.check_image(name, executable=True)
        return self.run([self.wine, self.cases / name, *args], expected=expected, contains=contains)

    def test_windows_release(self):
        release_bin = self.windows_release / "bin"
        windows_bin = self.run([self.wine, "winepath", "-w", release_bin]).strip()
        env = dict(self.env, WINEPATH=windows_bin)
        env.pop("DQ_LINKER_DRIVER", None)
        for name in ("arm_m0_soft_float.dq", "arm_m0_soft_float.dqproj"):
            shutil.copy2(self.root / "autotest" / "tests" / "target" / name, self.cases)
        self.run([self.wine, release_bin / "dq-comp.exe", "--no-use-sys", "-o",
                  "release-arm.elf", "arm_m0_soft_float.dqproj"], env=env)
        elf = (self.cases / "release-arm.elf").read_bytes()
        if elf[:4] != b"\x7fELF" or struct.unpack_from("<H", elf, 18)[0] != 40:
            raise RuntimeError("The Windows release did not produce an ARM ELF")
        print("PASS Windows release ARM linking with only its bin directory on PATH", flush=True)

    def test(self):
        self.prepare()
        if self.windows_release:
            self.test_windows_release()
        targets = self.run([self.compiler, "--targets"])
        if targets.count("x86_64-win") != 1:
            raise RuntimeError("Expected exactly one canonical x86_64-win target")
        invalid = dict(self.env, DQ_MINGW_ROOT=str(self.build / "missing-toolchain"))
        invalid.pop("DQ_LINKER_DRIVER", None)
        for alias in ("x64-windows", "x64-win", "x86_64-windows", "x86_64-win"):
            # Object generation must also work without Windows libraries.
            self.compile("defines.dq", "--no-use-sys", "-c", "-o", "defines.obj",
                         target=alias, env=invalid)
            self.check_image("defines.obj")
        print("PASS aliases, definitions and library-free COFF generation", flush=True)

        smoke = ("abi = 42 4.00 mixed 2.50", "errno = 123", "object = 17", "strings = ok")
        for options in (("-g", "-O0"), ()):
            self.compile("smoke.dq", *options)
            self.execute("smoke.exe", contains=(*smoke, "exception = caught"))
        self.compile("smoke.dq", "--no-exceptions", "-o", "explicit-output")
        self.execute("explicit-output", contains=(*smoke, "exceptions = disabled"))
        if (self.cases / "explicit-output.exe").exists():
            raise RuntimeError("The linker appended .exe to an explicit output filename")
        self.compile("uncaught.dq", "-g", "-O0")
        self.execute("uncaught.exe", expected=255,
                     contains=("UNCAUGHT EXCEPTION:", "windows-uncaught", "Backtrace ="))
        print("PASS O0/O1 execution, C ABI, strings, objects and exceptions", flush=True)

        # Fault recovery is checked at O0; optimization limitations and tested
        # platforms are documented in exceptions-and-backtraces.md.
        self.compile("sigsegv_catch.dq", "-g", "-O0")
        self.execute("sigsegv_catch.exe", contains=(
            "sigsegv.memory = 1", "sigsegv.write = ESegFault 7", "sigsegv.finally = ran",
            "sigsegv.after = 1", "sigsegv.float = ESegFault", "sigsegv.read = ESegFault",
            "sigsegv.cleanup = 2", "sigsegv.callee = ESegFault", "sigsegv.nested.finally = ran",
            "sigsegv.nested = ESegFault", "sigsegv.protected = ESegFault",
            "sigsegv.return.finally = ran", "sigsegv.return = 42", "sigsegv.after.return = caught"))
        self.compile("sigsegv_top_level.dq", "-g", "-O0")
        output = self.execute("sigsegv_top_level.exe", expected=255, contains=(
            "sigsegv.before = 1", "UNCAUGHT EXCEPTION: ESegFault: Segmentation fault",
            "Backtrace =", "CauseSegv"))
        if "sigsegv.after" in output:
            raise RuntimeError("Execution continued after an uncaught access violation")
        print("PASS local access-violation catches, cleanup, repeated faults and top-level reporting", flush=True)

        self.compile("smoke.dq", env=invalid, expected=1, contains=("DQ_MINGW_ROOT",))
        override = dict(invalid, DQ_LINKER_DRIVER=str(
            self.mingw / "bin" / "x86_64-w64-mingw32-clang++"))
        self.compile("smoke.dq", env=override)
        discovery = dict(self.env, PATH=str(self.mingw / "bin") + os.pathsep + self.env["PATH"])
        discovery.pop("DQ_MINGW_ROOT", None)
        discovery.pop("DQ_LINKER_DRIVER", None)
        self.compile("smoke.dq", env=discovery)
        self.execute("smoke.exe", contains=smoke)
        # Relocate the compiler to exercise PATH without compiler-relative SDKs.
        original_compiler = self.compiler
        self.compiler = self.cases / "isolated" / "bin" / "dq-comp"
        self.compiler.parent.mkdir(parents=True)
        shutil.copy2(original_compiler, self.compiler)
        try:
            self.compile("smoke.dq", "--pkg-path", self.root / "stdpkg", "-vv",
                         env=discovery, contains=("Link cmd: x86_64-w64-mingw32-clang++",))
        finally:
            self.compiler = original_compiler
        self.execute("smoke.exe", contains=smoke)
        print("PASS linker discovery, invalid root and driver override", flush=True)

        modules = ("module = initialized\nmodules = 1 42",)
        self.compile("project.dqproj")
        self.execute("project.exe", contains=modules)
        # Find the local module object independently of its generated filename.
        module_files = list((self.cases / ".dqbuild" / "x86_64-win" / "local").rglob("*"))
        module_times = {path: path.stat().st_mtime_ns for path in module_files
                        if path.is_file() and path.suffix in (".o", ".dqm_if")
                        and path.stem == "common"}
        if not module_times:
            raise RuntimeError("No compiled common module found")
        self.compile("project.dqproj")
        if any(path.stat().st_mtime_ns != stamp for path, stamp in module_times.items()):
            raise RuntimeError("Unchanged module was unnecessarily recompiled")
        self.execute("project.exe", contains=modules)
        self.compile("modules.dq", "--lto=full", "--build-suffix", "lto", "-o", "lto.exe")
        self.execute("lto.exe", contains=modules)

        native = dict(self.env)
        native.pop("DQ_LINKER_DRIVER", None)
        native.pop("DQ_MINGW_ROOT", None)
        host_target = targets.splitlines()[1].split()[0]
        self.compile("modules.dq", "-o", "native-modules", target=host_target, env=native)
        self.run([self.cases / "native-modules"], env=native, contains=modules)
        if any(path.stat().st_mtime_ns != stamp for path, stamp in module_times.items()):
            raise RuntimeError("Native compilation changed Windows module artifacts")
        if not (self.cases / ".dqbuild" / host_target / "local").is_dir():
            raise RuntimeError("Missing separate native module artifacts")
        self.execute("project.exe", contains=modules)
        print("PASS projects, module initialization/reuse, full LTO and artifact isolation", flush=True)
        for options in (("-g", "-O0"), ("-O3", "--lto=full")):
            self.compile("process.dq", *options)
            self.execute("process.exe", contains=("portable shell tests passed",))
            # Exercise an executable path containing spaces and non-ASCII text.
            shutil.copy2(self.cases / "process.exe", self.cases / "shell árvíz test.exe")
            self.execute("shell árvíz test.exe", contains=("portable shell tests passed",))
            self.compile("threads.dq", *options)
            self.execute("threads.exe", contains=("threads = passed", "atomics = passed", "events = passed"))
            self.compile("msgchannel.dq", *options)
            self.execute("msgchannel.exe", contains=("capacity.256 = passed", "capacity.overflow ="))
            self.compile("wait_test.dq", *options)
            self.execute("wait_test.exe", contains=("All channel wait tests passed.",))
            self.compile("stress_test.dq", *options)
            for arguments in ((4, 5000, 1, 15), (4, 5000, 7, 15), (4, 5000, 1, 15, 100)):
                self.execute("stress_test.exe", *arguments,
                             contains=("missing=0, duplicates=0, corrupt=0, FIFO errors=0",))
            self.compile("work_distribution.dq", *options)
            self.execute("work_distribution.exe", 4, 16, 1000,
                         contains=("PASS: every job was processed once, with identical results at every worker count.",))
        print("PASS shell, threads, atomics, events, channel waits and stress at O0/O3+LTO", flush=True)

        self.compile("temp_tree.dq")
        self.execute("temp_tree.exe")
        self.compile(self.root / "pkgtool" / "dq-pkg-windows.dqproj", "-o", "dq-pkg.exe")
        (self.cases / "profile").mkdir()
        provider = self.cases / "provider"
        provider.mkdir()
        (provider / "dq-catalog.json").write_text('{"packages":[{"name":"freshpkg","path":"."}]}')
        (provider / "dq-package.json").write_text('{"version":"1.0"}')
        profile = r"set USERPROFILE=%CD%\profile&& "
        self.run([self.wine, "cmd", "/c", profile + r"cd provider&& ..\dq-pkg.exe link local=."],
                 contains=("Package linked: freshpkg",))
        self.run([self.wine, "cmd", "/c", profile + r"dq-pkg.exe list"],
                 contains=("freshpkg", "1.0"))
        (self.cases / "blocked" / "freshpkg").mkdir(parents=True)
        output = self.run([self.wine, "cmd", "/c",
                           r"cd provider&& ..\dq-pkg.exe link local=. root=..\blocked"],
                          expected=1, contains=("dq-pkg error: SymlinkCreate: Windows error",))
        if "UNCAUGHT EXCEPTION" in output or "Developer Mode" in output:
            raise RuntimeError(f"Unexpected diagnostic for an existing link path:\n{output}")
        print("PASS package linking with a fresh Windows profile and link error reporting", flush=True)
        print(f"Windows cross-compilation tests passed ({self.command_count} commands). Logs: {self.logs}")


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=str(root / "build" / "dq-comp"))
    parser.add_argument("--mingw-root", default=os.environ.get(
        "DQ_MINGW_ROOT", str(root / "sysroots" / "llvm-mingw-x86_64")))
    parser.add_argument("--wine", default="wine")
    parser.add_argument("--windows-release", help="Also test an extracted Windows release")
    try:
        WindowsTests(parser.parse_args()).test()
    except (RuntimeError, OSError, struct.error) as error:
        print(f"Windows tests failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
