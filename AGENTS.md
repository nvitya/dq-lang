# Project Instructions

## General

In general try to find the most elegant solution (least code), which is not always the easiest.
- Try to re-use existing functions, or with slight modification
- Avoid repeating code patterns
- Make human readable code
- Add comments when necessary to describe non-trivial solutions
- Put helper behavior on the objects that own the responsibility, avoiding new broad file-static helper clusters.
- Do not use number hinting like 1.0, or uint32(0), the compiler converts the numbers properly when needed

## Build Defaults

- Use `make -j"$(nproc)"` for build the compiler

## DQ Compiler Testing

- Run the DQ compiler autotests with `make test`.
- Or run them directly with `build/dq-atrun --clean -c build/dq-comp -r autotest/tests`.
- single tests can be run like `build/dq-atrun --clean -c build/dq-comp autotest/tests/basic/printf.dq` which provides more detailed output
- module recompilation can be tested without the `--clean` flag: `build/dq-atrun -c build/dq-comp -r autotest/tests`

## DQ Language Server Testing

Add and update language-server regression tests in the DQ suite under `tools/test-langserver/`. The Python script `tools/test-langserver.py` is the legacy runner.

Run the DQ suite from the repository root. Pass `-o` so `dq-run` launches the executable at the project's configured output path.

```bash
build/dq-run -o build/test-langserver.exe tools/test-langserver/test-langserver.dqproj
```

## DQ Single File Run and Debugging

- You can compile and run single files with `build/dq-run file.dq`. This way no autotest markers are required in the file.
- `build/dq-run file.dq` compiles with `-g O0` so if the compiled executable crashes you should get a stack backtrace
- You can compile single file with debugging info using `build/dq-comp -g -O0 file.dq`. And then you can try debugging with `gdb`.
