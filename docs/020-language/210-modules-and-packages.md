# Modules and Packages

A **module** is a `.dq` source file. Modules let you split a large program into
smaller units, keep related code together, and reuse it across files.

A **package** groups related modules under a unique name. These modules
usually work together to solve a common problem. For example, the
[`nanonet`](../040-packages/070-nanonet.md) package bundles `nano_sockets`,
`nano_http`, and `nano_jsq` for network programming.

**Package names** also tell the compiler where to start looking for files. The
first identifier in a `use` or `#include` path is usually a package name.
For example, in `use nanonet/nano_http`, the compiler locates the `nanonet`
package and looks for `nano_http.dq` in its root directory.

The **standard packages** that come with the DQ compiler and packages shared
by the DQ community can greatly simplify application development. For example,
you can use `nanonet` to build an HTTP server without writing your own code
to manage socket connections or parse HTTP requests.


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

A relative `use` path starts with one of these prefixes.

| Prefix | Starting point |
| --- | --- |
| `./` | The importing module's directory. |
| `../` | Its parent directory. Repeat `../` to go up more than one level. |
| `^/` | The root of the importing module's package. |

A relative path must stay inside the current package. If `../` takes you
above the package root, the compiler reports `ModuleRootInvalid`. To import
a module from another package, start with its package name, as in
`use driver/uart`.

Syntax:
```dq
use ./[subdirs/]module_name
use ../[subdirs/]module_name
use ^/[subdirs/]module_name
```

### Examples

Assuming this project structure:

```text
project/
    main.dq
    config.dq
    utils/
        utils.dq
        logging.dq
    services/
        svr_sell.dq
        svr_buy.dq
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
use package_name/[subdirs/]module_name
```

A package name on its own selects the package's root module, which has
the same name as the package. To select another module, append its path
within the package. Omit the `.dq` extension.

```dq
use print              // print/print.dq
use json               // json/json.dq
use nanonet/nano_http  // nanonet/nano_http.dq
```

The `print`, `json` and `nanonet` are part of the DQ standard packages, which
are shipped with the DQ compiler, they can be found usually under `/usr/local/lib/dq/stdpkg`.

## Package Search Rules

A **package search path** is a directory that contains package directories.
For example, if `/usr/local/lib/dq/stdpkg` is on the search path, the compiler
can find the `print` package and its module here.

```text
/usr/local/lib/dq/stdpkg/    // package search path
    print/                   // package root
        print.dq             // module
```

To add a directory containing your own packages, use `--pkg_path=../packages`
on the command line or `pkg_path = '../packages'` in a project file.
For example, `use board/uart` can then import `../packages/board/uart.dq`.
A package can contain multiple modules in an arbitrary directory structure.

It is possible to assign a **directory to a specific package** with the `pkg` option.
From command line: `--pkg=board:../boards/adcif`, or in project file `pkg = 'board:../boards/adcif'`.
With this mapping, `use board/uart` imports `../boards/adcif/uart.dq`.

The compiler checks these sources in order, stopping at the first matching
package.

1. Command-line `--pkg` mappings
2. Project file `pkg` mappings
3. Command-line `--pkg_path` directories
4. Project file `pkg_path` directories
5. Built-in package search paths

Within each of the first four groups, the last matching entry wins. See
[package lookup](../030-compiler/050-project-files.md#package-lookup) for how
relative paths are resolved and validated.

The same search paths and mappings apply to [`#include`](200-compiler-directives.md#include)
paths such as `#include "board/config.dqi"`. The older spellings `--pkg-path`
and `packagepath` are also supported.

**Two packages cannot share a directory or contain one another**, including through symlinks.
DQ checks the effective roots after applying mapping and search precedence, even for unused packages.

### Built-in Search Roots on Linux

The directories below are listed in **search order, highest priority first**.
If several directories contain a package with the same name, the first one
wins. `<compiler-dir>` is the directory containing the `dq-comp` executable.

```text
$HOME/.dq/packages
<compiler-dir>/../lib/dq/packages (/usr/local/lib/dq/packages)
/usr/lib/dq/packages
<compiler-dir>/../stdpkg
<compiler-dir>/../lib/dq/stdpkg
/usr/lib/dq/stdpkg
```

On Linux, `dq-comp` is usually installed in `/usr/local/bin`. In that case,
`<compiler-dir>/../lib/dq/packages` resolves to `/usr/local/lib/dq/packages`.

For local installations, the compiler looks for standard packages in
`<compiler-dir>/../stdpkg` and `<compiler-dir>/../lib/dq/stdpkg`.
With `dq-comp` in `/usr/local/bin`, these paths resolve to `/usr/local/stdpkg`
and `/usr/local/lib/dq/stdpkg`, respectively.

A package in `$HOME/.dq/packages` takes precedence over an
installed package with the same name.

### Built-in Search Roots on Windows

The compiler searches these directories in **highest priority first** order.
`<compiler-dir>` is the directory containing `dq-comp.exe`.

```text
%USERPROFILE%\.dq\packages
<compiler-dir>\..\lib\dq\packages
<compiler-dir>\..\stdpkg
<compiler-dir>\..\lib\dq\stdpkg
```

If `USERPROFILE` is unset or empty, the compiler uses `%HOME%\.dq\packages`
instead. If both variables are unset or empty, it skips the user package
directory.

For example, if you extract the [Windows archive](../030-compiler/030-windows-development-environment.md#download-and-extract-dq)
to `C:\dq`, the compiler is in `C:\dq\bin` and the bundled standard packages
are in `C:\dq\stdpkg`. The two search paths under `<compiler-dir>\..\lib\dq`
resolve to `C:\dq\lib\dq\packages` and `C:\dq\lib\dq\stdpkg`.

## Installing and Linking Packages with `dq-pkg`

The [DQ package manager](../030-compiler/055-package-manager.md) makes each
package available to the compiler by creating a symlink (or directory link) in one of
the DQ package search paths pointing to the package source directory.

By default `dq-pkg` manages the DQ compiler's user-specific package search directory:

| Platform | Location | Link type |
| --- | --- | --- |
| Linux | `$HOME/.dq/packages` | Symbolic link |
| Windows | `%USERPROFILE%\.dq\packages` | Directory junction for local directories, symbolic link for network shares |

There are three ways to install packages with `dq-pkg`.

- `dq-pkg install git=URL` clones a Git repository and links its packages.
- `dq-pkg install svn=URL` checks out a Subversion repository and links its packages.
- `dq-pkg link local=../hwtools` links packages from an existing local
  repository or source directory. The compiler sees your edits on the next build.

Use `root=directory` to select a different package search root different than
the default user-pecific DQ package search root: `dq-pkg install root=./packages git=URL`


### Package Directory Requirements for `dq-pkg`

To distribute packages with `dq-pkg`, put a **catalog**
in the repository root and a **package file** in each package directory.

A repository or local directory that supplies one or more packages is
called a **provider**. For example, the `hwtools` repository supplies three
reusable packages. `uartcomm` and `spicomm` provide UART and SPI communication,
and `sensors` provides modules for temperature and pressure sensors.

```text
hwtools/
    dq-catalog.json
    comm/
        uartcomm/
            dq-package.json
            uartcomm.dq
        spicomm/
            dq-package.json
            spicomm.dq
    sensors/
        dq-package.json
        sensor_temp.dq
        sensor_pressure.dq
```

### Provider catalog

`dq-pkg install` and `dq-pkg link` read `hwtools/dq-catalog.json` to find
the package directories.

```json
{
  "packages": [
    {"name": "uartcomm", "path": "comm/uartcomm"},
    {"name": "spicomm", "path": "comm/spicomm"},
    {"name": "sensors"}
  ]
}
```

Each `name` is the package identifier used in `use` statements. The two
communication packages specify a `path` relative to the repository root.
For `sensors`, the directory name matches the package name and the directory
is directly under `hwtools/`, so you can omit `path`.

For a single package located at the provider root, set `"path": "."` and
put both JSON files in that directory.

### Package file

`dq-pkg list` reads the version of each package from its own `dq-package.json`.
For example, `hwtools/comm/uartcomm/dq-package.json` could contain the following.

```json
{"version": "1.0"}
```

Set the versions of `spicomm` and `sensors` in their respective package files.
Both sensor modules share the version in `hwtools/sensors/dq-package.json`.

### Using the packages locally

From an application directory alongside `hwtools/`, link all three packages
into a separate search directory and compile `main.dq`.

```sh
dq-pkg link local=../hwtools root=../packages
dq-pkg list root=../packages
dq-comp --pkg_path=../packages main.dq
```

In `main.dq`, use the catalog names. The links for `uartcomm` and `spicomm`
point directly to their package directories, so the import paths omit `comm/`.
Each has a root module with the same name as the package. For `sensors`,
specify the module you need.

```dq
use uartcomm
use spicomm
use sensors/sensor_temp
use sensors/sensor_pressure
```

See [Package Manager](../030-compiler/055-package-manager.md) for installation,
local linking, and project dependencies.

## The `project` package

In DQ every source file must belong to exactly one package. For the application
source code DQ creates the `project` package automatically at the directory containing the
main `.dq` file.

A library can import application-specific code using this `project` package.

For example in this project structure:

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

```text
// app.dproj
main = 'src/main.dq'
pkg_path = 'packages'
```

The `src/main.dq` can import `driver/uart` and `driver/uart.dq` can import `project/trace`.

An explicit `project` package mapping is allowed using `pkg = 'project:src'` (in project file)
or `--pkg=project:src` (in command line), this way the main file can move deeper into the tree.

## Module Name Matching its Containing Directory

When a module has the same name as its containing directory, you can omit
the repeated name at the end of the `use` path. This works for both relative
paths and paths that start with a package name.

Assuming this project structure for `myapp` application:
```text
myapp/
    main.dq
    utils/
        utils.dq
        logging.dq
```

Poossible form to use the `utils/utils.dq` and `utils/logging.dq` modules from `main.dq`:

```dq
// main.dq

// Short forms using the same-name rule:
use ./utils
use ^/utils
use project/utils

use print  // targets "/usr/local/lib/dq/stdpkg/print/print.dq"

// Exact forms
use ./utils/utils
use ^/utils/utils
use project/utils/utils

use ./utils/logging
use ^/utils/logging
use project/utils/logging
```

For `utils/logging.dq`, the file and directory names differ, so no short form possible
in this case.

The compiler checks for a direct file first. For example, `use ./utils`
looks for `./utils.dq` and then `./utils/utils.dq`. If both files exist, write
`use ./utils/utils` to select the nested file. When both forms resolve to
the same file, they refer to the same module.

The same lookup rule applies at any depth. For example,
`use drivers/modules/spiflash` looks for `modules/spiflash.dq` and then
`modules/spiflash/spiflash.dq` inside the `drivers` package.

## Module Public and Private Declarations

The declarations in the modules before the (optional) `implementation` keyword are public: other modules can use them.
Declarations after `implementation` are private (when they don't have forward
declariations in the public section), other modules don't see these.

For example:

```dq
const PUBLIC_CONST : int = 1

func Calculate(a : int) -> int:
    return a - PUBLIC_CONST
endfunc

func PublicFunc() -> int ..

implementation

const PRIVATE_CONST : int = 2

func PublicFunc() -> int:
    return PUBLIC_CONST + PRIVATE_CONST
endfunc

func HelperFunc(x : int) -> int:
    return x * x
endfunc
```

An importing module can use `PUBLIC_CONST`, `Calculate` and `PublicFunc`, but cannot access
`PRIVATE_CONST` or `HelperFunc`.

A public function can also have its body directly in the
public section like the `Calculate` or have just a forward declaration in the public section,
like the `PublicFunc`.

## Module `use` Cycles

Two modules can refer to each other, but their public interfaces cannot
depend on each other. A `use` statement before `implementation` makes the
imported module a dependency of the public interface.

For example let's create two modules, `orders.dq` and `shipping.dq`:

orders.dq:
```dq
use ./shipping

const FREE_SHIPPING_MIN : int = 50

func Total(subtotal : int) -> int:
    return subtotal + ShippingCost(subtotal)
endfunc
```
shipping.dq:
```dq
use ./orders

func ShippingCost(subtotal : int) -> int:
    if subtotal >= FREE_SHIPPING_MIN:
        return 0
    endif
    return 5
endfunc
```

`orders.dq` calls `ShippingCost` to calculate the order total.
In turn, `shipping.dq` reads the free shipping threshold from `orders.dq`.

Running `dq-comp -c orders.dq` produces the following output:
```text
orders.dq(1,1) ERROR(UseCycle): Module use cycle: project/shipping -> project/orders -> project/shipping
orders.dq(6,35) ERROR(VsUnknown): Unknown symbol "ShippingCost"
(omitted more compiler messages)
```

The first error, `UseCycle`, shows the circular dependency. The remaining
errors follow because the compiler could not load the interface of
`shipping.dq`.

**Solution:**

Only the body of `Total` needs `ShippingCost`. Keep the declaration of
`Total` public and move both `use ./shipping` and the function body into
the **private section** after `implementation`. Leave `shipping.dq` unchanged.

```dq
// orders.dq
const FREE_SHIPPING_MIN : int = 50

func Total(subtotal : int) -> int ..

implementation

use ./shipping

func Total(subtotal : int) -> int:
    return subtotal + ShippingCost(subtotal)
endfunc
```

Now the compiler can read the public declarations of `orders.dq` first.
It can then use `FREE_SHIPPING_MIN` in `shipping.dq` and compile the body
of `Total`. Running `dq-comp -c orders.dq` again succeeds.


## Module Namespaces

```dq
// main.dq

use module1_path/module1  // makes "mod1_var" available
use module2_path/module2  // makes "mod2_var" available

use print

func *Main():
    PrintLn('mod1_var={}', mod1_var)
    PrintLn('mod2_var={}', @module2.mod2_var)
endfunc

```

The first two `use` statements make all public symbols in `module1` and `module2` available in the current (`main`) module.

In `main.dq` after these `use` statements the `mod1_var` and `mod2_var` can be used
directly or with the fully qualified namespace paths: `@module1.mod1_var`, `@module2.mod2_var`.

The `use module_path/module_name` also creates a module namespace `@module_name`.
The module namespaces always start with `@` symbol so they do not collide
with normal value or type symbols.

The module namespace identifiers can be changed with the `as` in `use` statements:

```dq
// main.dq

use print
use module1_path/module1 as m1  // makes "mod1_var" available
use module2_path/module2 as m2  // makes "mod2_var" available

var m1 : integer

func *Main():
    PrintLn('m1={}', m1)  // accesses the module local variable
    PrintLn('mod1_var={}', @m1.mod1_var)
    PrintLn('mod2_var={}', @m2.mod2_var)
    PrintLn('sum={}', mod1_var + mod2_var)
endfunc
```


## Module Symbol Merging: `--`, `only` and `exclude`

The `use module_path/module` makes the public symbols of `module` available
without namespace qualification (`@module.`) too:

```dq
// main.dq

use print
use module_path/module   // makes "mod_var" available

func *Main():
    PrintLn('mod_var={}', mod_var)
    PrintLn('@module.mod_var={}', @module.mod_var)
endfunc
```

The `use module_path/module --` turns off the symbol merging. So the symbols of
`module` can be used only with namespace qualification:

```dq
// main.dq

use print
use module_path/module --   // does not merge the symbols of the "module"

func *Main():
    // PrintLn('mod_var={}', mod_var)  // this is invalid now
    PrintLn('@module.mod_var={}', @module.mod_var)  // still works
endfunc
```

At `use` you can control which public symbols are available without qualification.

| Import form | Symbols available directly |
| --- | --- |
| `use ./helpers` | All eligible public symbols. |
| `use ./helpers --` | None; use `@helpers.Name`. |
| `use ./helpers only(Read, Write)` | Only `Read` and `Write`. |
| `use ./helpers exclude(Debug)` | All eligible public symbols except `Debug`. |

`--`, `only`, and `exclude` are alternatives; do not combine them on one import.
Qualification through the module namespace remains available. For example,
`only(Read)` makes `Read` available by its short name, but does not make other
public declarations private: they can be still reached as `@helpers.Name`.

## Namespace and Symbol Conflicts

Suppose `mod1` and `mod2` both declare a public variable called
`samevarname`.

```dq
// mod1.dq
var samevarname : str = 'the good one'
```

```dq
// mod2.dq
var samevarname : str = 'the bad one'
```

```dq
// main.dq
use print
use ./mod1
use ./mod2

func *Main():
    PrintLn("{}", [samevarname])
endfunc
```

Running the `main.dq` with `dq-run main.dq` prints `the bad one`.

**Warning** — When both imports make the same variable name available
directly, the **last `use` wins**. Swapping `use mod1` and `use mod2`
changes the output to `the good one`. (The current compiler gives no warning for
this conflict.)

**Solution 1:**

You can remove the not-wanted from symbol-merging using `exclude`:
```dq
// app/main.dq
use print
use ./mod1
use ./mod2 exclude(samevarname)

func *Main():
    PrintLn("{}", [samevarname])
endfunc
```
This prints now the expected `the good one`.

**Solution 2:**

You can refer the `samevarname` with namespace qualification. You can even set
a custom namespace identifier like `goodmod` here:
```dq
// app/main.dq
use print
use ./mod1
use ./mod2 as goodmod

func *Main():
    PrintLn("{}", [@goodmod.samevarname])
endfunc
```
This prints the expected `the good one`.

**Solution 3:**

You can exclude the conflicting names from the symbol merging, so the
accessing of the `samevarname` will be possible only through namespace
qualification:

```dq
// app/main.dq
use print
use ./mod1 exclude(samevarname)
use ./mod2 exclude(samevarname)

func *Main():
    PrintLn('mod1.samevarname="{}", mod2.samevarname="{}"',
        [@mod1.samevarname, @mod2.samevarname] )
endfunc
```
Output:
```text
mod1.samevarname="the bad one", mod2.samevarname="the good one"
```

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
use ./reader  reexport  // ./reader.dq contains "Read"
use ./writer  reexport  // ./writer.dq contains "Write"
```

A caller can then write `use ./storage` and use `Read` and `Write` without
importing the two implementation modules separately.

Reexporting does not copy their code or run their initialization again. The reexported
public symbols however merged into the module precompiled interface to increase the
compiling speed.

### Reexported Symbols and Namespaces

With `use ./storage`, both `Read` and `Write` are available directly and
through `@storage`. The reexport makes the symbols available in `main.dq`,
but the `@reader` and `@writer` namespaces remain local to `storage.dq`.

```dq
// main.dq
use ./storage

func *Main():
    @storage.Read()  // valid
    // @reader.Read()  // invalid: unknown namespace "@reader"
endfunc
```

### Importing the Same Symbol Twice

If you also import `reader.dq` directly, you can use `@reader` in `main.dq`.
All three calls below refer to the same `Read` function defined in `reader.dq`.

```dq
// main.dq
use ./storage
use ./reader

func *Main():
    Read()
    @storage.Read()
    @reader.Read()
endfunc
```

There is no symbol conflict because both imports refer to the same declaration,
all three call forms to the `Read()` function result the same generated code.

## Implicit `sys` Module

There are some DQ functions that are available without adding any `use` statement.
For example `Format()` or `StrToInt()` are one of these.
These functions are presented by the `sys` module which is automatically imported for every
source code file.

The functions available in `sys` module are described in the [`sys` module](../040-packages/015-sys.md) chapter.

The source code can use the `@sys` namespace to access the symbols from the `sys` module
with full qualification:

```dq
use print

object OStepCounter:
    total : int = 0

    func Summary() -> str:
        return @sys.Format("Steps today: {}", [total])
    endfunc
endobject

func *Main():
    var counter <- OStepCounter()
    counter.total = 4700
    PrintLn(counter.Summary())
endfunc
```

The `--no-use-sys` compiler option disables the implicit import of the `sys` module.

## Method-Local Use

Inside an object method body, a namespace specifier (`@.`, `@..`, or `@module_name.`) is required
to access value symbols outside of the object scope.
To lift this restriction a local `use *`, `use .`, or `use module1, module2` can be used in the
object method bodies.

This is fully documented in the [Objects and Properties](150-objects-and-properties.md#method-local-use)
chapter.

## Module Compilation

When `dq-comp` compiles a module, it normally writes a standard object file
(`.o`) and a precompiled public module interface file (`.dqm_if`) under `.dqbuild`.

When the currently compiling module uses another module only its `.dqm_if` file
will be loaded. Loading the `.dqm_if` file is much faster than parsing the module's public
declarations from source. Reusing these files greatly increase compilation speed.

For the [step counter example](#simple-module-example), running
`dq-comp main.dq` on x86-64 Linux produces the following files for `steps.dq`.

```text
.dqbuild/x86_64-linux/local/
    steps.o
    steps.dqm_if
```

### Compiling a module that uses `steps`

When the compiler first encounters `use ./steps` in `main.dq`, it builds
`steps.dqm_if` if needed. Any module that imports `steps` can then read its
public symbols from this file. The interface contains the value of
`DAILY_GOAL`, the `total` field of `OStepCounter`, and the signature
of its `Add` method. This gives the compiler enough information to check
`counter.Add(3200)` without parsing `steps.dq` again.

The interface also records which source files the module depends on.
If you edit only `main.dq`, the compiler can reuse both cached files for
`steps`. If you change `DAILY_GOAL` in `steps.dq`, the compiler detects the
change and rebuilds the module automatically.

### Linking the executable

The object file `steps.o` contains native machine code, including the code
for `OStepCounter.Add`. By default, the linker combines `main.o`, `steps.o`,
the other modules' object files, and the required libraries into an executable.

With **link-time optimization** (`dq-comp --lto main.dq`), the compiler also
writes LLVM bitcode files such as `main.o.bc` and `steps.o.bc`. It passes
these files to the linker in place of the corresponding `.o` files. This
lets LLVM optimize across module boundaries. For example, it can inline
the body of `Add` into `Main`.

The cache format can change between compiler versions. Keep `.dqbuild`
out of version control. For cache locations and instructions for inspecting a
`.dqm_if` file, see [Build Process and Module Artifacts](../030-compiler/060-build-process-and-module-artifacts.md).

## Module Paths from Constants

A `use` path can come from a compile-time string expression enclosed in braces.

For example, the project specific `hwconfig` package can declare:

```dq
const UART_MODULE : rostr = 'hwimpl/uart_a'
```

Then in another module it is possible to use this constant as the module
import path:

```dq
use hwconfig
use {UART_MODULE} reexport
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

Runtime strings cannot select modules as they cannot be evaluated in compile time.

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


## Module Initialization

DQ calls each module's `*ModuleInit()` once before `*Main()` runs.
If module A imports module B, DQ initializes B first.

For example, `tickets.dq` allocates a single ticket dispenser in
`*ModuleInit()`. All modules that import `tickets.dq` share the same
dispenser and draw from the same sequence of ticket numbers.

```dq
// tickets.dq
object OTicketDispenser:
    last_number : int = 0

    func NextNumber() -> int:
        last_number += 1
        return last_number
    endfunc
endobject

var dispenser : OTicketDispenser

implementation

func *ModuleInit():
    dispenser = new OTicketDispenser()
endfunc
```

```dq
// main.dq
use print
use ./tickets

func *Main():
    PrintLn("Ticket {}", [dispenser.NextNumber()])
    PrintLn("Ticket {}", [dispenser.NextNumber()])
endfunc
```

Run `dq-run main.dq` to see the first two tickets.

```text
Ticket 1
Ticket 2
```

By the time `Main` starts, the global variable `dispenser` already refers
to the new object. DQ has no automatic module finalization phase, if you need
controlled cleanup do it by hand like calling `delete dispenser`. This is not
necessary here, as the OS default cleanups free the allocated memory after the
application exits.

DQ automatically constructs global [embedded objects](150-objects-and-properties.md#embedded-objects-)
before the module's `*ModuleInit()` body runs, unless you explicitly defer
construction.
