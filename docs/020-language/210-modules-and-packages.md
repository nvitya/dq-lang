# Modules and Packages

A **module** is a `.dq` source file. Modules let you split a large program into
smaller units, keep related code together, and reuse it across files.

A **package** groups modules under a shared unique name. For example, the `nanonet`
package contains `nano_sockets`, `nano_http`, and `nano_jsq`.

**Every module belongs to exactly one package**, so every module can be identified
unambigously by `package_name/module_path`.

Package names also tell the compiler where to start looking for files. The
first identifier in a `use` or `#include` path is usually a package name.
For example, in `use nanonet/nano_http`, the compiler locates the `nanonet`
package and looks for `nano_http.dq` in its root directory.

## Simple Module Example

Here is a two-file program that tracks progress toward a daily step goal.
Put both files in the same directory.

```dq
// steps.dq

const DAILY_GOAL : int = 8000

object OStepCounter:
    total : int = 0

    func Add(steps : int):
        total += steps
    endfunc
endobject
```

```dq
// main.dq

use print    // makes the "PrintLn" function available from the "print" package
use ./steps  // makes the symbols in "steps.dq" available for this module

func *Main():
    PrintLn("Daily goal: {} steps", [DAILY_GOAL])
    var counter <- OStepCounter()
    counter.Add(3200)
    counter.Add(1500)
    PrintLn("Steps today: {}", [counter.total])
endfunc
```

`dq-run main.dq` compiles both files and launches the created executable which prints the following output:

```text
Daily goal: 8000 steps
Steps today: 4700
```

`use ./steps` makes the public symbols of `steps.dq` available in `main.dq`.
In this example, those symbols are the constant `DAILY_GOAL` and the object
type `OStepCounter`.

The `steps.dq` and `main.dq` belong to the same package so the package
name can be omitted, using package relative paths only.

The `./` at the beginning tells the compiler to look
the module source code `steps.dq` in the same directory as the `main.dq`.


## `use` with Relative Paths

The relative `use` paths must start with one of the following:

* `./`: start searching in the current modules directory
* `../`: start searching in the parent directory of the current module<br>(can be repeated multiple times)
* `^/`: start sarching in the root directory of the current package

Syntax:
```dq
use ./module_name
use ./subdirs/module_name
use ../module_name
use ../subdirs/module_name
use ../[../]subdirs/module_name
use ^/module_name
use ^/subdirs/module_name
```

### Examples

Assuming this project structure:
```
main.dq
config.dq
utils/utils.dq
utils/logging.dq
services/svr_sell.dq
services/svr_buy.dq
```

`use` examples:

| From Module | Target Module | Use Statement Alternatives |
|--|--|--|
| `main.dq` | `config.dq`   | `use ./config`<br>`use ^/config` |
| `main.dq` | `utils/utils.dq`   | `use ./utils`<br>`use ./utils/utils`<br>`use ^/utils`<br>`use ^/utils/utils` |
| `main.dq` | `utils/logging.dq` | `use ./utils/logging`<br>`use ^/utils/logging` |
| `services/svr_sell.dq` | `config.dq` | `use ../config`<br>`use ^/config` |
| `services/svr_sell.dq` | `utils/utils.dq` | `use ../utils`<br>`use ../utils/utils`<br>`use ^/utils`<br>`use ^/utils/utils` |
| `services/svr_sell.dq` | `utils/logging.dq` | `use ../utils/logging`<br>`use ^/utils/logging` |
| `services/svr_sell.dq` | `services/svr_buy.dq` | `use ./svr_buy`<br>`use ^/services/svr_buy` |


## `use` with Package Names

Syntax:
```dq
use package_name
use package_name/module_name
use package_name/subdirs/module_name
```

Basic Example:
```dq
// file: /work/main.dq
use print
```

`use print` makes the public symbols (like `PrintLn(...)`) available from `print.dq` which belongs to
the package `print`. The `print` package is part of the DQ standard packages, which is
shipped with the DQ compiler. On Linux the standard packages usually installed under
the `/usr/local/lib/dq/stdpkg/`, which is one of the package search paths.
The dq compiler finds the `/usr/local/lib/dq/stdpkg/print` package directory and in it
the source code file `print.dq` for the `print` module.


## Module Name Matching its Containing Directory

When a module has the same name as its containing directory, you can omit
the repeated name at the end of the `use` path. This works for both relative
paths and paths that start with a package name.

In `main.dq` from the [earlier example](#examples), you can use either form
in each row. The application package here is called `project`.

| Module file | Full form | Short form |
| --- | --- | --- |
| `utils/utils.dq` | `use ./utils/utils` | `use ./utils` |
| `utils/utils.dq` | `use ^/utils/utils` | `use ^/utils` |
| `utils/utils.dq` | `use project/utils/utils` | `use project/utils` |
| `/usr/local/lib/dq/stdpkg/print/print.dq` | `use print/print` | `use print` |

For `utils/logging.dq`, the file and directory names differ, so write
`use ./utils/logging`. The short form `use ./utils` imports only
`utils/utils.dq`.

If you add `utils.dq` alongside `main.dq`, `use ./utils` finds that file
first. Write `use ./utils/utils` to select `utils/utils.dq` explicitly.

## Symbol Merging

By default, public symbols are available directly and through the module's
namespace. For example, after `use print`, both `PrintLn(...)` and
`@print.PrintLn(...)` are available. A namespace keeps symbols from different
modules separate.

The compiler normally supplies the `sys` runtime interface automatically, so
basic runtime functions do not need a separate `use sys`.


---

## Module Paths from Constants

A `use` path can come from a compile-time string expression enclosed in braces.
Any constants in the expression must be visible at that point:

```dq
use hwconfig
use {UART_MODULE} reexport
```

For example, the project-selected `hwconfig` package can declare:

```dq
const UART_MODULE : rostr = 'hwimpl/uart_a'
```

Expressions can appear anywhere in the path, including within a path segment.
Each expression is evaluated as a constant string and inserted into the path
before the complete result is validated:

```dq
const HWIMPL_ROOT : rostr = 'vihal/arma/rk/impl'
const VARIANT : rostr = 'rk'
use {HWIMPL_ROOT}/rk_utils
use vihal/arma/{VARIANT}/impl/rk_utils as utils --
use vihal/arma/rk/impl/hwuart_{VARIANT} as uart --
```

The expanded path must be a valid module path, without a `.dq` extension.
Literal text and expression results are concatenated exactly; no separators
are added or removed. Inserted text is not expanded again.
Normal `use` modifiers, including `as`, `only`, `exclude`, and `reexport`, apply.
Relative paths resolve from the importing module, not the constant's declaration.
Runtime strings cannot select modules.

`DQ.PKGNAME` is a read-only compile-time property containing the configured package
name of the source file containing the expression, without a trailing slash.
Inside an included fragment it uses that fragment's package, just like `^/` in
`use` and `#include`. For an ordinary application source it returns `project`.

Use it to construct a path that retains its meaning when consumed by another
package:

```dq
const HWUART_IMPL : rostr = "\{DQ.PKGNAME}/arma/rk/impl/hwuart_rk"
use {HWUART_IMPL}
```

String concatenation with constant operands (including `"a" + "b"` and named
string constants) is folded at compile time, even with dynamic strings disabled.


The configuration module and selected implementation are ordinary dependencies.
Changing the constant or resolving the configuration package from a different
source invalidates affected cached interfaces. Use different build tags for
concurrent configurations sharing a package build root.

## Public and Private Declarations

Declarations before `implementation` are public: other modules can use them.
Declarations after it are private, except for definitions of functions already
declared in the public section.

Use this split when callers need only the public signature:

```dq
const PUBLIC_VALUE : int = 1
func PublicValue() -> int ..

implementation

const PRIVATE_VALUE : int = 2

func PublicValue() -> int:
    return PUBLIC_VALUE + PRIVATE_VALUE
endfunc
```

An importing module can use `PUBLIC_VALUE` and `PublicValue`, but cannot access
`PRIVATE_VALUE`. A public function can also have its body directly in the
public section; `implementation` is optional.

Public [`constexpr` declarations](030-variables-constants-references-and-scope.md#parameterized-expressions-with-constexpr)
are available in importing modules. The compiler expands their expressions
using the arguments supplied by the importer and the symbols resolved in the
defining module.

## Aliases and Merge Control

`as` gives the module an alias. Add `--` to require the alias when accessing
the module's symbols.

```dq
use ./steps as fitness --
const GOAL : int = @fitness.DAILY_GOAL
```

This helps when two modules have functions with the same name. You can instead
choose which public symbols are available without qualification.

| Import form | Symbols available directly |
| --- | --- |
| `use ./helpers` | All eligible public symbols. |
| `use ./helpers --` | None; use `@helpers.Name`. |
| `use ./helpers only(Read, Write)` | Only `Read` and `Write`. |
| `use ./helpers exclude(Debug)` | All eligible public symbols except `Debug`. |

`--`, `only`, and `exclude` are alternatives; do not combine them on one import.
Qualification through the namespace remains available. For example,
`only(Read)` makes `Read` available by its short name, but does not make other
public declarations private: they can still be reached as `@helpers.Name`.
Use `implementation` in the defining module to hide a declaration from callers.

## The application package

Every source file belongs to exactly one package. By default, DQ creates
`project` at the directory containing the main `.dq` file. This works for
standalone files and for builds started from a `.dqproj`. Dependencies see
the same application root, so a library can import application-specific code.

```text
myapp/
    app.dqproj
    src/
        main.dq
        trace.dq
    packages/
        driver/
            uart.dq
```

With this project file, `src/main.dq` can import `driver/uart` and
`driver/uart.dq` can import `project/trace`.

```text
main = 'src/main.dq'
pkg_path = 'packages'
```

The driver now requires each application to supply the public API of
`project/trace`. The usual module dependency cycle rules still apply.

An explicit mapping such as `pkg = 'project:src'` fixes the application root
even if the main file moves deeper into the tree. If the main file already
belongs to another configured package, it keeps that package's name and DQ
does not create an implicit alias. The name `project` is reserved for the
application during module lookup.

Each selected package root must be separate. Two packages cannot share a
directory or contain one another, including through symlinks. DQ checks the
effective roots after applying mapping and search precedence, even for unused
packages. A `pkg_path` directory supplies candidate packages through its
immediate subdirectories. In this example, `pkg = 'project:.'` would overlap
`driver`. Move the packages outside `myapp/` to use that mapping and import
`project/src/trace`.

## Relative and Root Paths

Use these forms to find files within your project:

| Path | Starting point |
| --- | --- |
| `use ./child` | The importing file's directory. |
| `use ../sibling` | Its parent directory. |
| `use ^/root_child` | The containing package root. |

Relative imports may use `../` within the owning package. To cross a package
boundary, use a package-qualified path such as `driver/uart`. A path leaving
the package produces `ModuleRootInvalid`.

For example, consider this project layout:

```text
project/
    main.dq
    helpers.dq
    tools/
        report.dq
```

From `main.dq`, `use ./helpers` imports `helpers.dq`, and `use ./tools/report`
imports `report.dq`. From `tools/report.dq`, `use ../helpers` reaches the same
helper module. From either file, `^/helpers` and `project/helpers` identify
that same module. To compile `tools/report.dq` directly with the same root,
run `dq-comp --pkg=project:. -c tools/report.dq` from the project directory.

Bare imports such as `use json` search for installed packages. The root module
conventionally has the package name, for example `json/json.dq`.
`use nanonet/nano_http` selects another module inside a package.

For imports within a package, DQ tries the direct file first. For example,
`use ^/modules/spiflash` looks for `modules/spiflash.dq` and then
`modules/spiflash/spiflash.dq`. This also works with `./`, `../` and
package-qualified paths such as `drivers/modules/spiflash`.

If both files exist, use `^/modules/spiflash/spiflash` to select the nested
file explicitly. When both spellings resolve to the same file, they refer to
the same module.

## Package Search

A package is a source directory containing a module tree. Build metadata is
optional; it does not replace the source modules.

The compiler searches standard and installation directories, your user package
directory, and directories supplied with `--pkg_path`. An explicit package
path can override an installed package. If several `--pkg_path` options are
given, the last takes precedence.

An explicit mapping such as `--pkg=board:boards/adcif` binds a logical package
name to a directory directly, without an extra `board/` directory level.
Mappings take priority over every search root. Command-line mappings override
project mappings; within each level the last mapping for a name wins. In a
project file, write `pkg = 'board:../boards/adcif'`. See
[package lookup](../030-compiler/050-project-files.md#package-lookup) for path
anchoring and validation rules.

These same package search paths configure [include discovery](200-compiler-directives.md#include)
for `#include "package/file.dqi"`; projects do not need a separate include-directory
list. The project-file `pkg_path` setting likewise applies to both module
imports and package-qualified includes. Explicit `pkg` mappings apply to both
as well. The old `--pkg-path` and `packagepath` spellings remain supported aliases.

## Namespace and Symbol Conflicts

If two modules export symbols with the same name, use a namespace prefix
or restrict which symbols are available directly. Import order does not
determine which symbol you get. The compiler also checks for conflicts among
local declarations, aliases, selected symbols, and reexports.

`@.` explicitly selects the current module's global scope. Inside an object
method, use it to call a module function rather than an object member.

## Module Initialization

A module can define `*ModuleInit()` for setup that must happen before `*Main`:

```dq
use print

var greeting : str

func *ModuleInit():
    greeting = "Ready"
endfunc

func *Main():
    PrintLn("{}", [greeting])
endfunc
```

This prints `Ready`. A used module initializes before the module that uses it,
and each module initializes once. Global embedded objects are also initialized
before the application starts.

There is no automatic module/global finalization phase. Explicitly release
long-lived resources when the application shuts down.

## Reexports

`reexport` makes an imported module's public symbols available through your
own module's public interface.

```dq
use ./leaf only(Value, Run) reexport
```

Use this to provide one convenient entry point for a group of modules.
Selection and alias rules apply before reexporting. The compiler reports
symbol conflicts as errors. Put a reexport in the public section, before
`implementation`.

For example, a library can keep its work in `reader.dq` and `writer.dq`, and
provide a single `storage.dq` entry point:

```dq
// storage.dq
use ./reader only(Read) reexport
use ./writer only(Write) reexport
```

A caller can then write `use ./storage` and use `Read` and `Write` without
importing the two implementation modules separately. The functions still
belong to their original modules; reexporting does not copy their code or run
their initialization again. This fragment assumes the two companion modules
provide those public functions.

## Method-Local Use

Inside an object method, use a prefix to access module variables, constants,
and functions. To use these symbols directly, start the method with a statement
such as `use socket, sys`, `use .`, or `use *`.
[Compiler definitions](200-compiler-directives.md#reading-a-setting-inside-an-object-method)
are already available without a prefix and have the lowest priority.

Because this feature specifically controls name resolution inside object
methods, its full description, rules, and practical examples are documented in
[Objects and Properties](150-objects-and-properties.md#method-local-use).

## Interface Loading and Cycles

Modules may refer to each other only when the compiler can resolve their public
interfaces. A circular dependency that needs unavailable implementation details
is an error; the diagnostic shows the dependency chain.

The compiler saves public information in `.dqm_if` files and compiled code in
`.o` files. These are generated build artifacts, not files to import in source.

## Package Roots and Module Identity

The compiler identifies each module by its package or module root and relative
path. Importing the same module through another alias or reexport does not
create another runtime instance. Two different source files cannot claim the
same module identity with different contents. Repeated imports must also use
consistent, unambiguous aliases and selections.

`.dqbuild`, `.o`, and `.dqm_if` files are generated caches and may change between
compiler versions. For cache locations and rebuilding, see
[Build Process and Module Artifacts](../030-compiler/060-build-process-and-module-artifacts.md).
The low-level `--no-use-sys` option disables the normally implicit runtime import.

## Built-in Search Roots on Linux

The compiler adds these package search roots automatically. `<compiler-dir>` is
the directory containing the `dq-comp` executable:

```text
/usr/lib/dq/stdpkg
<compiler-dir>/../lib/dq/stdpkg
<compiler-dir>/../stdpkg
/usr/lib/dq/packages
<compiler-dir>/../lib/dq/packages
$HOME/.dq/packages
```

Package roots are checked from last to first. Therefore, a matching package in
`$HOME/.dq/packages` takes precedence over the installation roots, and a root
provided with `--pkg_path` takes precedence over all built-in roots. If several
`--pkg_path` options are given, the last one takes precedence.
