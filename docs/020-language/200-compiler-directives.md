# Compiler Directives

A **compiler directive** controls how source code is compiled. Use directives
to enable optional logging, choose code for a target platform, include shared
source, or link an external library. Directives are processed during
compilation; they do not run each time the program runs.

DQ has a powerful compiler directive system for conditional compilation.
You can select code for a target platform, enable optional features, and
reject unsupported configurations at compile time.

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

## `#ifdef` can check any visible names

In DQ, `#ifdef` can test **any name visible at that point in the program**, including a local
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

In DQ symbols created with `#define` are almost the same as symbols created with `const`.

```dq
#define HAS_SDRAM : bool = true
const   HAS_RTC   : bool = false
```

In source code they can be used the same way:
```dq
#if HAS_SDRAM:
    InitSdram()
#endif
#if HAS_RTC:
    InitRtc()
#endif

if HAS_SDRAM:  // runtime test (might be optimized out)
    TestSdram()
endif
```

The main differences:

* `#define` has a shortened syntax: `#define SYMBOL`,<br> which equals to: `#define SYMBOL : bool = true`
* `#define` places the symbol into the namespace `@def` (`const` puts the symbol into the actual module)
* `#define` symbols can be provided externally from project files or compiler command line
* At `#define` the type notation can be omitted so the type will be inferred from the value expression

### `#define` Syntax Examples

```dq
#define LOGGING
#define BUFFER_SIZE = 256
#define DOUBLE_BUFFER_SIZE = BUFFER_SIZE * 2
#define BOARD_NAME : rostr = "FluxCap-Lite"
#define MCU_RK3506 : bool = false
#define EXTERNAL_XTAL_HZ : uint = 24000000
```

`#define NAME` defines a name with the value `true`. This bare flag form is equivalent to
`#define NAME : bool = true`.

Add `= expression` to supply a constant value, or add `: Type = expression` to specify its type.
Typed definitions follow the same type, conversion, and constant-initializer
rules as `const`. Types and initializer names resolve in the surrounding scope.
Without a type annotation, the type is inferred from the constant expression.

### External Defines

`#define` symbols can come from compiler options such as `-DLOGGING` or `-DBUFFER_SIZE=512`.

`#define` symbols can also come from project files:
```text
// board_24MHz.dqproj
main = 'main.dq'
define XTAL_SPEED_HZ = 24000000
```

Some target specific `#define` symbols are provided by the compiler itself, See chapter ???.

## Definitions and Namespaces

You can use earlier definitions in later ones.

Symbols created with `#define` belong to the `@def` namespace and are normally available by their
short names. Use `@def.BUFFER_SIZE` if a local declaration has the same name.
A `use` makes the imported module's public definitions available in `@def`.
Imported definitions are visible within the importing module, but reach its
callers only when that import uses `reexport`. For example, if A uses B and MAIN
uses A, MAIN sees B's definitions only if A reexports B. Definitions declared
after `implementation` stay private to their module.

This works with cached modules. Namespace-only and selective imports also make
definitions available within the importing module. Repeated imports keep the
definition already in scope. Command-line, project, and target definitions are
build inputs available to every module; they are not exported by modules.

DQ resolves a definition by name wherever you use it. It does not perform
C-style textual macro substitution.

## Conditional Compilation

`#if` tests a constant boolean expression. `#ifdef` tests whether a name exists.
Use `#else` for an alternative and `#endif` to close the group:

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
| `#if expression` | Start a branch selected by a constant Boolean expression. |
| `#ifdef name` / `#ifndef name` | Start a branch if a visible name exists / does not exist. |
| `#elif expression` | Test another condition if no earlier branch was selected. |
| `#elifdef name` / `#elifndef name` | Test another name-existence condition. |
| `#else` | Select the remaining alternative. |
| `#endif` | Close the conditional group. |

For a value comparison, use `#if` rather than `#ifdef`:

```dq
#define API_LEVEL = 4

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

Messages use the same string syntax, escapes, and constant interpolations as
ordinary string literals, including format specifications:

```dq
#define API_LEVEL = 2

#if API_LEVEL < 3
    #error "API level \{API_LEVEL} is too old; level 3 is required"
#endif

#warning "Building with API level \{API_LEVEL:04X}"
```

Interpolation names must already be visible at the directive's location, and
their values must be constant. Both directives are ignored in inactive
conditional branches. Inline forms such as `#{warning "message"}` are also
supported.

## Target and Feature Definitions

The compiler supplies names for the selected target and enabled features:

| Definition | Meaning |
| --- | --- |
| `LINUX`, `WINDOWS`, `WASI`, `BARE` | Effective platform/runtime selection. |
| `X86_FAMILY`, `X86`, `X64` | x86 family and selected 32/64-bit architecture. |
| `ARM`, `ARM_M`, `ARM_A`, `ARMHF` | Applicable Arm profile/ABI markers. |
| `ARM64`, `AARCH64` | AArch64 target markers. |
| `RISCV`, `RV32`, `RV64` | RISC-V family and register width. |
| `WASM` | WebAssembly target. |
| `TARGET_32BIT`, `TARGET_64BIT` | Effective pointer width. |
| `PTRSIZE` | Pointer size in bytes. |
| `EXCEPTIONS` | DQ exception support is enabled. |
| `DYNSTRINGS` | Heap-backed dynamic strings are enabled. |
| `HARDFLOAT` | Hardware floating-point instructions are supported (32-bit or 64-bit). |
| `HARDFLOAT32` | Hardware 32-bit (`float32`) floating-point support is available. |
| `HARDFLOAT64` | Hardware 64-bit (`float64`) floating-point support is available. |

Check the feature you need rather than assuming every target has it. Disabled
features are normally absent, so use `#ifdef EXCEPTIONS`, for example, to test
for exception support.

## Include

`#include` inserts another file's source at that point:

```dq
#include "./shared.dqi"
```

Single quotes are also accepted. Use an include for a source fragment; use
[`use`](210-modules-and-packages.md) when you want a module with its own public
interface and namespace.

Include paths support the same compile-time string interpolation as ordinary
string literals. Expressions can use constants already visible at the directive:

```dq
const PLATFORM_INC : rostr = "./platform/config.dqi"
#include "\{PLATFORM_INC}"
```

Interpolation is evaluated before resolving the path. Runtime values cannot select
an include, and includes in inactive conditional branches are not evaluated.

Local include paths must start with `./` or `../`; bare filenames are rejected.
A path such as `platform/config.dqi` selects the highest-priority `platform`
package directory first, then looks for `config.dqi` inside it. A missing file
is an error; lookup does not fall back to another version of the package or
search the current directory. Include paths retain their filename extensions.
`./` and `../` are relative to the source file; `^/`
is relative to the configured package containing the current source file, just
like `use ^/`. Inside an included fragment from another package, this is the
fragment's package root; returning to the including file restores its context.
Relative and `^/` paths must stay inside the current package. Use a package-qualified
path such as `project/config.dqi` for a fragment from another package.

Package search paths also configure include discovery: `--pkg_path` and the
project-file `pkg_path` setting, as well as direct `--pkg` / `pkg` mappings,
apply to both `use` and package-qualified
`#include` paths. No separate include-directory list is needed. A platform
package can ship configuration fragments, register modules, and drivers together;
the project only needs to make that package discoverable. For example, with
`pkg_path = './packages'`, `#include "platform/config.dqi"` selects the file
`packages/platform/config.dqi` relative to the project directory. Within that
fragment, `./` and `../` resolve from the fragment's directory, while `^/`
resolves from the selected `platform` package root.

### Include-Once Fragments

Put `#include_once` at the start of an included fragment when it should be
processed only once. Later inclusions skip the rest of that file. This is
separate from `use`, which already imports a module as one shared instance.
For example, save this fragment as `shared.dqi` beside your main file:

```dq
#include_once
const MAX_ITEMS : int = 16
```

The main file can include it more than once, directly or through other
fragments, without declaring `MAX_ITEMS` twice. Included declarations appear
in the scope where the include occurs; the fragment has no separate module
namespace.

### Separate Header Files

A module can keep its public declarations in a `.dqh` file with the same base
name. For `file.dq`, this directive includes `file.dqh`:

```dq
#include header
```

Use it before `implementation`. It cannot be used from inside a `.dqh` file.

## Link Libraries

`#linklib` asks the linker to use an external library. For example, the
following declaration gets zlib's version string:

```dq
#linklib('z')

func zlibVersion() -> ^char [[external]] ..
```

The library must be installed and available to the target's linker. See
[C Interoperability](220-c-interoperability.md#linking-and-native-ownership)
for the full example and setup links.

## Existence Tests and Defined

Existence tests find visible names, including local variables, parameters,
object members, types, module declarations, merged imports, and definitions.
`Defined(NAME)` provides the same test as a constant boolean expression:

```dq
#define LOGGING = false

#if Defined(LOGGING) and @def.LOGGING
    // included only if LOGGING exists and its value is true
#endif
```

A name can exist even when its value is `false` or zero. `#ifdef LOGGING`
therefore succeeds for the definition above; it does not read that value.

Qualified names restrict lookup: `@def.FEATURE` checks definitions,
`@.MODULE_VALUE` checks the current module, and `@module.PUBLIC_VALUE` checks
that namespace. Names from inner or completed sibling scopes are not visible.
Preprocessor definitions remain available to existence tests in methods even
without a method-local `use`.

You may test whether an uninitialized local exists without reading it. This
does not permit you to read the variable before assigning a value.

## Optional Constants

`FirstInt`, `FirstUint`, `FirstFloat`, and `FirstBool` select the first available
constant from optional names, with a required fallback at the end. This is useful
for settings that a board or build configuration may supply:

```dq
const BUFFER_SIZE : int = FirstInt(BOARD_BUFFER_SIZE, DEFAULT_BUFFER_SIZE, 256)
const CLOCK_HZ : uint = FirstUint(BOARD_CLOCK_HZ, DEFAULT_CLOCK_HZ, 8000000)
const SCALE : float = FirstFloat(BOARD_SCALE, 1)
const LOGGING : bool = FirstBool(BOARD_LOGGING, false)
```

Missing names are skipped from left to right. The first name that exists must
be a constant convertible to the required type. A variable or an incompatible
constant is an error, rather than a reason to try the next name. The fallback
must be valid even when it is not selected.

The results are `int`, `uint`, `float`, and `bool`, respectively. These
expressions always run during compilation and can be used in ordinary expressions or
conditional directives. Optional candidates must be bare names, such as
`BOARD_SCALE`, rather than qualified names or arbitrary expressions.

## Directive Forms

An ordinary directive starts with `#` and ends at the physical line ending.
Use `#{...}` to embed a directive inside a source line or to span multiple
lines. The closing `}` ends the directive:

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
a directive onto the next line. Only supported directive names have meaning;
there is no general `#pragma` or implied syntax from other languages.

## Include Dependencies

If an implementation include affects the compiled module, declare it before
`implementation` with `#srcdep`:

```dq
#srcdep "./somefunc_impl.dqi"

func Calculate(value : int) -> int ..

implementation

#include "./somefunc_impl.dqi"
```

Here `somefunc_impl.dqi` contains the body of `Calculate`. `#include` inserts
that body where it belongs, while the earlier `#srcdep` tells the build system
that a change to the fragment can require recompiling the module.

`#srcdep` uses the same explicit local and package path rules as `#include`.
It records the dependency without inserting its contents there. It
uses the same path lookup as `#include` and records only the named file; it does
not parse that file or discover its dependencies.

Automatic include tracking covers all files included before `implementation`,
including nested includes from `.dqi` fragments and the same-basename `.dqh`.
Changing any of these files invalidates the module's cached artifacts. Includes
in inactive conditional branches are not processed or recorded. For files
included after `implementation`, declare each dependency with `#srcdep` before
`implementation`.

For build-option precedence and library search paths, see
[Compiler Usage and Options](../030-compiler/040-compiler-usage-and-options.md)
and [Project Files](../030-compiler/050-project-files.md).
