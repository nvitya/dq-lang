# Compiler Directives

DQ's **compiler directives** give you powerful control over conditional
compilation. You can select code for a target platform, enable optional
features, and reject unsupported configurations at compile time. Directives
also let you include shared source files and link external libraries.

For example, you can build firmware for a Pro board and a Lite board from
the same source files. Use a separate
[project file](../030-compiler/050-project-files.md#defines) for each build.
All three projects below use `main.dq`. The two Lite projects select the
same board, but only the debug build enables logging.

```text
// pro.dqproj
main = 'main.dq'
define BOARD_PRO
```

```text
// lite.dqproj
main = 'main.dq'
define BOARD_LITE
```

```text
// lite_debug.dqproj
main = 'main.dq'
define BOARD_LITE
define LOGGING
```

Put the settings for both boards in `settings.dqi` at the package root.
The compiler selects the board name and buffer size using `#ifdef` and
`#elifdef`. If neither board is defined, `#error` stops compilation.

```dq
// settings.dqi
#ifdef BOARD_PRO
    #ifndef LOGGING
        #define LOGGING
    #endif
    const BOARD_NAME      : rostr = "Pro Board"
    const LOG_BUFFER_SIZE : uint = 1024
#elifdef BOARD_LITE
    const BOARD_NAME      : rostr = "Lite Board"
    const LOG_BUFFER_SIZE : uint = 256
#else
    #error "Define BOARD_PRO or BOARD_LITE in the project file"
#endif
```

The Pro board enables logging by default. The `#ifndef LOGGING` check
preserves any value supplied by the project file, so you can turn logging
off for Pro with `define LOGGING = false`. The Lite board leaves the choice
entirely to the project file.

In `main.dq`, use `^/` to include the settings from the package root.

```dq
// main.dq
use print

#include "^/settings.dqi"

func InitLogBuffer(size : uint):
    #if FirstBool(LOGGING, false)
        PrintLn("Initializing log buffer, size = {}", [size])
    #endif
    // Initialize the log buffer here.
endfunc

func *Main():
    #if FirstBool(LOGGING, false)
        PrintLn("Board name: {}", [BOARD_NAME])
    #endif
    InitLogBuffer(LOG_BUFFER_SIZE)
endfunc
```

`FirstBool(LOGGING, false)` uses the value of `LOGGING` when defined and
falls back to `false` otherwise. All three builds call `InitLogBuffer`.
Only builds with logging enabled print the board name and buffer size.

| Project file | Board name | Buffer size | Logging |
| --- | --- | ---: | --- |
| `pro.dqproj` | Pro Board | 1024 | Enabled by default in `settings.dqi` |
| `lite.dqproj` | Lite Board | 256 | Disabled because `LOGGING` is undefined |
| `lite_debug.dqproj` | Lite Board | 256 | Enabled by `define LOGGING` in the project file |

## Directive Forms

An ordinary directive starts with `#` and ends at the physical line ending.
Use `#{...}` to embed a directive inside a source line or to span multiple
lines. The closing `}` ends the directive.

```dq
#define FAST
var value : int = #{ifdef FAST} 1 #{else} 2 #{endif}

#{if Defined(MCU_STM32G474) or Defined(MCU_STM32G473)
     or Defined(MCU_STM32G474RE)
}
    const HAS_G4 : bool = true
#endif
```

Directives accept `//` and `/* ... */` comments. A line comment does not extend
a directive onto the next line.

## Checking Visible Names with `#ifdef`

In C++, `#ifdef` can check only symbols defined with `#define`.
In DQ `#ifdef` (and generally `#if...`) can test
**any name visible at that point in the program**, including a local
variable, a parameter, a constant, a function, or a type.

```dq
use print

func *Main():
    var x : int = 0
    #ifdef x
        PrintLn('variable x is defined.')
    #endif
endfunc
```

This prints `variable x is defined.` The declaration of `x` is enough for
`#ifdef x` to succeed. Its value has no effect on the test. Move the
declaration below `#endif` and the compiler leaves out the print statement.

## `#define` and `const`

Both `#define` and `const` give a name to a compile-time constant. You can use
either kind of constant in compiler directives and ordinary DQ expressions.

```dq
#define HAS_SDRAM : bool = true
const   HAS_RTC   : bool = false
```

For example, a startup function can use these constants to select which
hardware to initialize.

```dq
#if HAS_SDRAM
    InitSdram()
#endif
#if HAS_RTC
    InitRtc()
#endif

if HAS_SDRAM:
    TestSdram()
endif
```

The compiler includes the call to `InitSdram()`. Since `HAS_RTC` is
`false`, it skips the call to `InitRtc()` before parsing it. The program
can therefore compile even if `InitRtc` is missing. Using `#ifdef HAS_RTC`
would include the call because the constant exists.

The ordinary `if` around `TestSdram()` works differently. Even if you set
`HAS_SDRAM` to `false`, the compiler still checks the body, so `TestSdram`
must be declared.

Use `const` for ordinary program constants. The name belongs to the scope
where you declare it, such as a module or a function block.

### Main Differences Between `#define` and `const`

* `#define` has a shortened syntax: `#define SYMBOL`,<br> which equals to: `#define SYMBOL : bool = true`
* `#define` places the symbol into the namespace `@def` (`const` puts the symbol into the actual module). This makes all `#define` symbols available in object method scopes without `@def.` (or `@.`) prefix.
* `#define` symbols can be provided externally from project files or compiler command line
* At `#define` the type notation can be omitted so the type will be inferred from the value expression

It is recommended to use `#define` only for configuration settings and
feature flags.

### `#define` Syntax Examples

```dq
#define LOGGING
#define BUFFER_SIZE = 256
#define DOUBLE_BUFFER_SIZE = BUFFER_SIZE * 2
#define BOARD_NAME : rostr = "FluxCap-Lite"
#define MCU_RK3506 : bool = false
#define EXTERNAL_XTAL_HZ : uint = 24000000
```

- `#define NAME` is shorthand for `#define NAME : bool = true`.
- `#define NAME = expression` infers the type from the constant expression.
- `#define NAME : Type = expression` follows the same type and conversion
  rules as a typed `const` declaration.

For example, `#define BUFFER_SIZE = 256` infers the type. The equivalent
`const` declaration for this integer literal needs a type, as in
`const BUFFER_SIZE : int = 256`. Types and names in the initializer follow
the usual scope rules. A definition can use earlier definitions, as
`DOUBLE_BUFFER_SIZE` does above.

### External Defines

Use `define` without the `#` in a
[project file](../030-compiler/050-project-files.md#defines) to supply a
setting to every module in the build.

```text
// board_24MHz.dqproj
main = 'main.dq'
define BOARD_PRO
define XTAL_SPEED_HZ = 24000000
```

Compiler options such as `-DLOGGING` or `-DBUFFER_SIZE=512` also supply
definitions.

The compiler provides additional `#define`-s for the selected target
and enabled features. See [Target and Feature Definitions](#target-and-feature-definitions).

## Definitions and Namespaces

DQ keeps compiler definitions in a namespace called `@def`. You can usually
write the short name, such as `BUFFER_SIZE`, even inside an object method.

### Reading a Setting Inside an Object Method

An object method can read compiler definitions without a method-local
`use`. This works for settings from a project file, names introduced by
`#define`, and target definitions such as `PTRSIZE`.

```dq
use print

#define BUFFER_SIZE = 256
const DEFAULT_BUFFER_SIZE : int = 64

object OLogger:
    func BufferSize() -> int:
        return FirstInt(BUFFER_SIZE, @.DEFAULT_BUFFER_SIZE)
    endfunc
endobject

func *Main():
    var logger <- OLogger()
    PrintLn("{}", [logger.BufferSize()])
endfunc
```

The method can read `BUFFER_SIZE` directly because it comes from `#define`.
`DEFAULT_BUFFER_SIZE` is an ordinary `const` declared outside the object.
Without a method-local `use`, the method needs the `@.` prefix to access
that constant in the current module.

This prints `256`. Remove the `#define` and `FirstInt` returns the default
size of `64`.

### When Two Names Match

DQ checks compiler definitions last. Inside a method, local variables,
parameters, object members, and names made visible by a method-local
[`use`](150-objects-and-properties.md#method-local-use) take precedence.
Write `@def.BUFFER_SIZE` to select the definition explicitly.

The same rule applies when an ordinary function can see a module constant
with the same name.

```dq
use print

const BUFFER_SIZE : int = 64
#define BUFFER_SIZE = 256

func *Main():
    PrintLn("Module buffer size = {}", [BUFFER_SIZE])
    PrintLn("Default buffer size = {}", [@def.BUFFER_SIZE])
endfunc
```

The first line prints `64` because `BUFFER_SIZE` refers to the module
constant. The second prints `256` because `@def.BUFFER_SIZE` explicitly
selects the value from `#define`.

Where you define a setting determines who can use it.

- In the project file, `define` makes the setting available to every module.
- Before `implementation`, `#define` shares the setting with modules that
  import yours.
- After `implementation`, `#define` keeps the setting private to your module.

## Conditional Compilation

`#if` tests a constant boolean expression. `#ifdef` tests whether a name exists.
The compiler selects the first matching branch. Use `#else` as a fallback
and `#endif` to close the group.

```dq
use print

func *Main():
    #ifdef WINDOWS
        PrintLn("Running on Windows")
    #elifdef LINUX
        PrintLn("Running on Linux")
    #else
        PrintLn("Running on another platform")
    #endif
endfunc
```

Only the selected branch becomes part of the program. Other branches are
skipped before normal DQ parsing, although their nested conditional directives
must still balance. This lets a source file contain declarations or assembly
instructions that are valid only for the selected platform.

| Directive | Effect |
| --- | --- |
| `#if expression` | Select the branch if the constant boolean expression is true. |
| `#ifdef name` | Select the branch if the name is visible. |
| `#ifndef name` | Select the branch if the name is absent. |
| `#elif expression` | Test another condition if no earlier branch was selected. |
| `#elifdef name` | If no earlier branch matched, test whether the name is visible. |
| `#elifndef name` | If no earlier branch matched, test whether the name is absent. |
| `#else` | Select the branch if no earlier branch was selected. |
| `#endif` | Close the conditional group. |

Use `#if` to compare values, for example to check an API version.

```dq
const API_LEVEL : uint = 4

#if API_LEVEL >= 3
    const HAS_NEW_API : bool = true
#else
    const HAS_NEW_API : bool = false
#endif
```

The condition must be a compile-time `bool` and can use only names already
visible at that point. A variable whose value is known only at runtime cannot
supply the condition.

## Compile-Time Messages

`#error "message"` emits an error and causes compilation to fail.
`#warning "message"` emits a warning and allows compilation to continue.
Their diagnostic identifiers are `CDirError` and `CDirWarning`, respectively.

Messages support the same escapes, constant interpolations, and format
specifications as ordinary string literals.

```dq
#define API_LEVEL = 2

#if API_LEVEL < 3
    #error "API level \{API_LEVEL} is too old. Level 3 is required."
#endif

#warning "Building with API level \{API_LEVEL:04X}"
```

With `API_LEVEL` set to 2, the compiler reports the error and formats the
level as `0002` in the warning. Set it to 3 and only the warning remains.
The compiler skips messages in inactive branches. You can also write a
message inline, for example `#{warning "message"}`.

## Target and Feature Definitions

The compiler supplies the following names for the selected target and
enabled features.

| Definition | Meaning |
| --- | --- |
| `LINUX`, `WINDOWS`, `WASI`, `BARE` | Selected operating system or runtime environment. |
| `X86_FAMILY`, `X86`, `X64` | All x86 targets, 32-bit x86, and 64-bit x86, respectively. |
| `ARM`, `ARM_M`, `ARM_A`, `ARMHF` | 32-bit Arm, M-profile, A-profile, and the Arm hard-float ABI, respectively. |
| `ARM64`, `AARCH64` | Both names are defined for AArch64 targets. |
| `RISCV`, `RV32`, `RV64` | All RISC-V targets, 32-bit RISC-V, and 64-bit RISC-V, respectively. |
| `WASM` | WebAssembly target. |
| `TARGET_32BIT`, `TARGET_64BIT` | Effective pointer width. |
| `PTRSIZE` | Pointer size in bytes. |
| `EXCEPTIONS` | DQ exception support is enabled. |
| `DYNSTRINGS` | Heap-backed dynamic strings are enabled. |
| `HARDFLOAT` | Hardware floating-point instructions are supported (32-bit or 64-bit). |
| `HARDFLOAT32` | Hardware 32-bit (`float32`) floating-point support is available. |
| `HARDFLOAT64` | Hardware 64-bit (`float64`) floating-point support is available. |

Disabled features are normally absent. For example, use `#ifdef EXCEPTIONS`
to check whether the build supports exceptions.

## Include

`#include` inserts a source fragment at the directive's location.

```dq
#include "./shared.dqi"
```

Single quotes are also accepted. For a module with its own public interface
and namespace, use [`use`](210-modules-and-packages.md).

You can build an include path by interpolating constants already visible
at the directive.

```dq
const PLATFORM_INC : rostr = "./platform/config.dqi"
#include "\{PLATFORM_INC}"
```

Interpolation is evaluated before resolving the path. Runtime values cannot select
an include, and includes in inactive conditional branches are not evaluated.

Keep the filename extension and specify where to look for the file.
The compiler rejects a bare filename such as `"config.dqi"`.

| Include path | Where the compiler looks |
| --- | --- |
| `"./config.dqi"` | In the directory of the file containing the directive. |
| `"../config.dqi"` | In that directory's parent. |
| `"^/config.dqi"` | At the root of the package containing that file. |
| `"platform/config.dqi"` | At the root of the selected `platform` package. |

Paths starting with `./`, `../`, or `^/` must stay inside the current package.
For another package, use a package-qualified path. The compiler selects the
highest-priority package first. If the file is missing there, lookup fails
without searching other versions of the package or the current directory.

Package-qualified includes use the same search paths (`pkg_path` or
`--pkg_path`) and direct mappings (`pkg` or `--pkg`) as `use`. For example,
with `pkg_path = './packages'`, `#include "platform/config.dqi"` selects
`packages/platform/config.dqi` relative to the project directory. Inside
that fragment, `^/` refers to the `platform` package root. After the include,
`^/` again refers to the original package root.

### Include-Once Fragments

Put `#include_once` at the start of an included fragment when it should be
processed only once. Later inclusions skip the rest of that file. This is
separate from `use`, which already imports a module as one shared instance.
For example, save this fragment as `shared.dqi` beside your main file.

```dq
#include_once
const MAX_ITEMS : int = 16
```

The main file can include it more than once, directly or through other
fragments, without declaring `MAX_ITEMS` twice. Included declarations appear
in the scope where the include occurs. The fragment has no separate namespace.

### Separate Header Files

A module can keep its public declarations in a `.dqh` file with the same base
name. In `file.dq`, the following directive includes `file.dqh`.

```dq
#include header
```

Use it before `implementation`. It cannot be used from inside a `.dqh` file.

## Link Libraries

`#linklib` asks the linker to use an external library. This example links
zlib and declares the function that returns its version string.

```dq
#linklib('z')

func zlibVersion() -> ^char [[external]] ..
```

The library must be installed and available to the target's linker. See
[C Interoperability](220-c-interoperability.md#linking-and-native-ownership)
for the full example and setup links.

## Existence Tests and `Defined`

`Defined(NAME)` performs the same existence test as `#ifdef NAME` and
returns a compile-time `bool`. You can store the result in a constant
or combine several tests in one expression.

```dq
#define LOGGING = false

const HAS_SETTING : bool = Defined(LOGGING)          // true
const LOG_ENABLED : bool = FirstBool(LOGGING, false) // false
```

A name exists even when its value is `false` or zero. Remove the definition
above and both constants become `false`. Use `FirstBool` to read an optional
setting safely. In `Defined(LOGGING) and LOGGING`, the compiler still has
to resolve the second `LOGGING` even when the first test is false.

Use a qualified name to restrict the search. For example, `Defined(@def.FEATURE)`
checks the definitions namespace, `Defined(@.MODULE_VALUE)` checks the current
module, and `Defined(@config.PUBLIC_VALUE)` checks the `config` namespace.
Inside a method, existence tests can find accessible object members and
preprocessor definitions even without a method-local `use`.

You may test whether an uninitialized local exists without reading it. This
does not permit you to read the variable before assigning a value.

## Optional Constants

`FirstInt`, `FirstUint`, `FirstFloat`, and `FirstBool` select the first
available constant from a list of optional names. The last argument supplies
a required fallback value.

```dq
const BUFFER_SIZE : int = FirstInt(BOARD_BUFFER_SIZE, DEFAULT_BUFFER_SIZE, 256)
const CLOCK_HZ : uint = FirstUint(BOARD_CLOCK_HZ, DEFAULT_CLOCK_HZ, 8000000)
const SCALE : float = FirstFloat(BOARD_SCALE, 1)
const LOGGING : bool = FirstBool(BOARD_LOGGING, false)
```

For example, `FirstInt` above looks for `BOARD_BUFFER_SIZE` first, then
`DEFAULT_BUFFER_SIZE`. If both are missing, it returns `256`. The first
name found must be a constant convertible to the result type. A variable
or an incompatible constant causes an error. The fallback must be valid
even when another argument supplies the result.

The results are `int`, `uint`, `float`, and `bool`, respectively. The compiler
evaluates these calls at compile time in both ordinary expressions and
conditional directives. Each optional candidate must be a bare name such
as `BOARD_SCALE`. The fallback can be a constant expression.


## Include Dependencies

The compiler automatically tracks files included before `implementation`,
including nested includes and the module's `.dqh` header. Changing one of
these files invalidates the module's cached build. The compiler skips
includes in inactive branches and records no dependency on them.

For files included after `implementation`, declare each dependency with
`#srcdep` before `implementation`.

```dq
#srcdep "./somefunc_impl.dqi"

func Calculate(value : int) -> int ..

implementation

#include "./somefunc_impl.dqi"
```

Here `somefunc_impl.dqi` contains the body of `Calculate`. `#include` inserts
that body where it belongs, while the earlier `#srcdep` tells the build system
that a change to the fragment can require recompiling the module.

`#srcdep` uses the same path lookup as `#include`. It records only the named
file, without parsing its contents. If that file includes other fragments,
add a separate `#srcdep` for each one.

For build-option precedence and library search paths, see
[Compiler Usage and Options](../030-compiler/040-compiler-usage-and-options.md)
and [Project Files](../030-compiler/050-project-files.md).
