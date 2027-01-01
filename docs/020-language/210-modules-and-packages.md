# Modules and Packages

A **module** is a `.dq` source file. Modules let you split a large program into
smaller units, keep related code together, and reuse it across files.

A **package** groups related modules under a unique name. The modules
usually work together to solve a common problem. For example, the
[`nanonet`](../040-packages/070-nanonet.md) package brings together three
networking modules, `nano_sockets`, `nano_http`, and `nano_jsq`.

The **standard packages** that come with the DQ compiler and the packages
shared by the DQ community can greatly simplify application development.
With `nanonet`, for example, you can build an HTTP server without writing
your own code to manage socket connections or parse HTTP requests.

**Package names** also tell the compiler where to look for files. The
first identifier in a `use` or `#include` path is usually a package name.
For `use nanonet/nano_http`, the compiler locates the `nanonet` package
and looks for `nano_http.dq` in its root directory.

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

use print    // provides PrintLn
use ./steps  // provides DAILY_GOAL and OStepCounter

func *Main():
    PrintLn("Daily goal: {} steps", [DAILY_GOAL])
    var counter <- OStepCounter()
    counter.Add(3200)
    counter.Add(1500)
    PrintLn("Steps today: {}", [counter.total])
endfunc
```

Run `dq-run main.dq` to compile both files, create and execute the `./main` which prints the following output:

```text
Daily goal: 8000 steps
Steps today: 4700
```

`use ./steps` makes the public symbols of `steps.dq` available in `main.dq`.
In this example, those symbols are the constant `DAILY_GOAL` and the object
type `OStepCounter`.

Since both files belong to the same package, you can omit the package
name. The `./` prefix tells the compiler to look for `steps.dq` in the
same directory as `main.dq`.

## `use` with Relative Paths

The prefix of a relative `use` path tells the compiler where to start
looking for the module.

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
Leave off the `.dq` extension. The brackets below mark optional
subdirectories. Omit the brackets when writing a `use` statement.

### Examples

Consider a project with the following directory structure.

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

Each row shows alternative ways to import the same module. Choose one
`use` statement from the last column.

| Importing module | Target module | Equivalent `use` statements |
| --- | --- | --- |
| `main.dq` | `config.dq` | `use ./config`<br>`use ^/config` |
| `main.dq` | `utils/utils.dq` | `use ./utils`<br>`use ./utils/utils`<br>`use ^/utils`<br>`use ^/utils/utils` |
| `main.dq` | `utils/logging.dq` | `use ./utils/logging`<br>`use ^/utils/logging` |
| `services/svr_sell.dq` | `config.dq` | `use ../config`<br>`use ^/config` |
| `services/svr_sell.dq` | `utils/utils.dq` | `use ../utils`<br>`use ../utils/utils`<br>`use ^/utils`<br>`use ^/utils/utils` |
| `services/svr_sell.dq` | `utils/logging.dq` | `use ../utils/logging`<br>`use ^/utils/logging` |
| `services/svr_sell.dq` | `services/svr_buy.dq` | `use ./svr_buy`<br>`use ^/services/svr_buy` |

## `use` with Package Names

To import a module from another package, start the path with the package
name:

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

The DQ compiler ships with `print`, `json`, and `nanonet` as standard
packages. They can be found usually under `/usr/local/lib/dq/stdpkg`.

## Package Search Rules

A **package search path** is a directory that contains package directories.
For example, a typical Linux installation has the following layout.

```text
/usr/local/lib/dq/stdpkg/    // package search path
    print/                   // package root
        print.dq             // module
```

To add a directory containing your own packages, use `--pkg_path=../packages`
on the command line or `pkg_path = '../packages'` in a project file.
For example, `use board/uart` can then import `../packages/board/uart.dq`.

You can also map a **package name directly to a directory**. Use
`--pkg=board:../boards/adcif` on the command line or
`pkg = 'board:../boards/adcif'` in a project file. With this mapping,
`use board/uart` imports `../boards/adcif/uart.dq`.

The compiler selects the first matching package in the following order.

1. Command-line `--pkg` mappings
2. Project file `pkg` mappings
3. Command-line `--pkg_path` directories
4. Project file `pkg_path` directories
5. Built-in package search paths

Within each of the first four groups, the last matching entry wins.
Once the compiler selects a package, it looks for the requested module
only in that package. See [package lookup](../030-compiler/050-project-files.md#package-lookup)
for details on how the compiler resolves and validates paths.

The same search paths and mappings apply to [`#include`](200-compiler-directives.md#include)
directives such as `#include "board/config.dqi"`. The compiler also accepts
the older spellings `--pkg-path` on the command line and `packagepath` in
project files.

**Two packages cannot share a directory or contain one another.** After
selecting the package directories, DQ checks for overlaps, including those
created by symbolic links. This check also applies to unused packages.

### Built-in Search Roots on Linux

The directories below are listed in **search order, highest priority first**.
If several directories contain a package with the same name, the first one
wins. `<compiler-dir>` is the directory containing the `dq-comp` executable.

```text
$HOME/.dq/packages
<compiler-dir>/../lib/dq/packages
/usr/lib/dq/packages
<compiler-dir>/../stdpkg
<compiler-dir>/../lib/dq/stdpkg
/usr/lib/dq/stdpkg
```

With `dq-comp` installed in the usual location, `/usr/local/bin`, the
compiler looks for packages in `/usr/local/lib/dq/packages`. The two
compiler-relative paths for standard packages resolve to `/usr/local/stdpkg`
and `/usr/local/lib/dq/stdpkg`, respectively.

A package in `$HOME/.dq/packages` takes precedence over an installed
package with the same name.

### Built-in Search Roots on Windows

The usual Windows search paths are listed below, **highest priority first**.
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

The [DQ package manager](../030-compiler/055-package-manager.md) creates links
pointing to package source directories. By default, `dq-pkg` creates these links in the user
package directory, which the compiler searches automatically.

| Platform | Location | Link type |
| --- | --- | --- |
| Linux | `$HOME/.dq/packages` | Symbolic link |
| Windows | `%USERPROFILE%\.dq\packages` | Directory junction for local directories, symbolic link for network shares |

There are three ways to install packages with `dq-pkg`.

- `dq-pkg install git=URL` clones a Git repository and links its packages.
- `dq-pkg install svn=URL` checks out a Subversion repository and links its packages.
- `dq-pkg link local=../hwtools` links packages from an existing local
  repository or source directory. The compiler sees your edits on the next build.

To install packages elsewhere, specify `root=directory`. For example,
`dq-pkg install root=./packages git=URL` creates links in the `packages`
directory under the current working directory.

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

### Provider Catalog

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

The `name` field gives the package identifier used in `use` statements.
The optional `path` field specifies a directory relative to the provider
root. It defaults to the package name, so `sensors` needs no explicit path.
Both communication packages need a `path` because they are under `comm/`.

For a single package located at the provider root, set `"path": "."` and
put both JSON files in that directory.

### Package File

`dq-pkg list` reads the version of each package from its own `dq-package.json`.
For example, `hwtools/comm/uartcomm/dq-package.json` could contain the following.

```json
{"version": "1.0"}
```

Set the versions of `spicomm` and `sensors` in their respective package files.
Both sensor modules share the version in `hwtools/sensors/dq-package.json`.

### Using the Packages Locally

Suppose your application directory and `hwtools/` share a parent directory.
In the application's `main.dq`, import the modules using the package names
from the catalog.

```dq
use uartcomm
use spicomm
use sensors/sensor_temp
use sensors/sensor_pressure
```

The `uartcomm` and `spicomm` packages each have a root module. The `sensors`
package has two modules, so you specify which ones to import.

Run the following commands from the application directory to link all three
packages, list them, and compile `main.dq`.

```sh
dq-pkg link local=../hwtools root=../packages
dq-pkg list root=../packages
dq-comp --pkg_path=../packages main.dq
```

The link `packages/uartcomm` points directly to `hwtools/comm/uartcomm`.
This is why the import path omits `comm/`. The same applies to `spicomm`.

See [Package Manager](../030-compiler/055-package-manager.md) for installation,
local linking, and project dependencies.

## The `project` Package

Every DQ source file belongs to exactly one package. By default, DQ creates
the `project` package in the directory containing the application's main
`.dq` file. A library can use this package to import application-specific
code.

For example, consider an application that supplies a tracing module for
a device driver.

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

The project file `app.dqproj` specifies the main file and the package
search path.

```text
main = 'src/main.dq'
pkg_path = 'packages'
```

Here, `src/main.dq` can import `driver/uart`. The driver can in turn import
`project/trace`, which refers to `src/trace.dq`.

To keep `src/` as the package root even if you move the main file into a
subdirectory, add `pkg = 'project:src'` to the project file. On the command
line, use `--pkg=project:src` from the `myapp/` directory.

## Module Name Matching Its Containing Directory

When a module has the same name as its containing directory, you can omit
the repeated name at the end of the `use` path. This works for both relative
paths and paths that start with a package name.

Consider the following directory structure.

```text
myapp/
    main.dq
    utils/
        utils.dq
        logging.dq
```

From `main.dq`, choose any one of the following imports for `utils/utils.dq`.

```dq
// Short forms
use ./utils
use ^/utils
use project/utils

// Full forms
use ./utils/utils
use ^/utils/utils
use project/utils/utils
```

The same rule explains why `use print` works for `print/print.dq`.

For `utils/logging.dq`, the module and directory names differ, so you need
to include `logging` in the path. These three imports are equivalent.

```dq
use ./utils/logging
use ^/utils/logging
use project/utils/logging
```

The compiler checks for a direct file first. For example, `use ./utils`
looks for `./utils.dq` and then `./utils/utils.dq`. If both files exist, write
`use ./utils/utils` to select the nested file. When both forms resolve to
the same file, they refer to the same module.

The same lookup rule applies at any depth. For example,
`use drivers/modules/spiflash` looks for `modules/spiflash.dq` and then
`modules/spiflash/spiflash.dq` inside the `drivers` package.

## Public and Private Declarations in a Module

The optional `implementation` keyword divides a module into public and
private sections. Other modules can use symbols declared before
`implementation`. Symbols first declared after it are private to the module,
other modules don't see these.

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

An importing module can use `PUBLIC_CONST`, `Calculate`, and `PublicFunc`.
Only the defining module can use `PRIVATE_CONST` and `HelperFunc`.

You can define a public function entirely in the public section, as with
`Calculate`. Alternatively, declare the function there with `..` and put
its body in the private section, as with `PublicFunc`.

## Module `use` Cycles

Two modules can refer to each other, but their public interfaces cannot
depend on each other. A `use` statement before `implementation` makes the
imported module a dependency of the public interface.

To see how a cycle arises, create `orders.dq` and `shipping.dq` in the
same directory.

**`orders.dq`**

```dq
use ./shipping

const FREE_SHIPPING_MIN : int = 50

func Total(subtotal : int) -> int:
    return subtotal + ShippingCost(subtotal)
endfunc
```

**`shipping.dq`**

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

Both imports are public. Run `dq-comp -c orders.dq` to see the cycle.
The first two diagnostics are shown below.

```text
orders.dq(1,1) ERROR(UseCycle): Module use cycle: project/shipping -> project/orders -> project/shipping
orders.dq(6,35) ERROR(VsUnknown): Unknown symbol "ShippingCost"
```

The first error, `UseCycle`, shows the circular dependency. Since the
compiler cannot load the interface of `shipping.dq`, it also reports
`ShippingCost` as an unknown symbol.

### Breaking the Cycle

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

An import such as `use module1_path/module1` creates the namespace
`@module1`. The `@` prefix distinguishes a module namespace from a variable
or type with the same name.

Suppose `module1` and `module2` declare the public variables `mod1_var` and
`mod2_var`, respectively. By default, you can access either variable directly
or qualify it with its module namespace.

```dq
// main.dq
use print
use module1_path/module1
use module2_path/module2

func *Main():
    PrintLn('mod1_var={}', mod1_var)
    PrintLn('mod2_var={}', @module2.mod2_var)
endfunc
```

Use `as` to give a module a shorter/different alias. In the following example,
`m1` is a variable in `main.dq`, while `@m1` refers to `module1`.

```dq
// main.dq
use print
use module1_path/module1 as m1
use module2_path/module2 as m2

var m1 : int = 0

func *Main():
    PrintLn('m1={}', m1)  // accesses the module local variable
    PrintLn('mod1_var={}', @m1.mod1_var)
    PrintLn('mod2_var={}', @m2.mod2_var)
    PrintLn('sum={}', mod1_var + mod2_var)
endfunc
```

## Module Symbol Merging with `--`, `only`, and `exclude`

By default, `use` merges a module's public symbols into the importing
module's scope. This means you can access `mod_var` both with and without
the `@module.` prefix.

```dq
// main.dq
use print
use module_path/module

func *Main():
    PrintLn('mod_var={}', mod_var)
    PrintLn('@module.mod_var={}', @module.mod_var)
endfunc
```

Add `--` to turn off symbol merging for that import. You must then qualify
each symbol with the module namespace.

```dq
// main.dq
use print
use module_path/module --

func *Main():
    // PrintLn('mod_var={}', mod_var)  // this is invalid now
    PrintLn('@module.mod_var={}', @module.mod_var)  // still works
endfunc
```

Use `only` or `exclude` to control which symbols are available directly.

| Import form | Symbols available directly |
| --- | --- |
| `use ./helpers` | All public symbols. |
| `use ./helpers --` | None. |
| `use ./helpers only(Read, Write)` | Only `Read` and `Write`. |
| `use ./helpers exclude(Debug)` | All public symbols except `Debug`. |

Choose at most one of `--`, `only`, and `exclude` per import. All public
symbols remain available through the module namespace. For example, after
`use ./helpers exclude(Debug)`, you can still call `@helpers.Debug()`.

## Namespace and Symbol Conflicts

Suppose `mod1` and `mod2` both declare a public variable called
`samevarname`. Put all three files in the same directory.

```dq
// mod1.dq
var samevarname : rostr = 'the good one'
```

```dq
// mod2.dq
var samevarname : rostr = 'the bad one'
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

Run `dq-run main.dq`. The program prints `the bad one`.

When two imports make variables with the same name available directly,
**the last `use` wins**. The compiler gives no warning for this conflict.
Swapping `use ./mod1` and `use ./mod2` changes the output to `the good one`.
To avoid depending on import order, choose one of the following approaches.

### Exclude One Variable

Exclude `samevarname` from the `mod2` import. The unqualified variable
then comes from `mod1`, so the program prints `the good one`.

```dq
// main.dq
use print
use ./mod1
use ./mod2 exclude(samevarname)

func *Main():
    PrintLn("{}", [samevarname])
endfunc
```

### Qualify the Variable

Use `@mod1.samevarname` to select the variable explicitly. If you give
`mod1` the alias `goodmod`, use `@goodmod.samevarname` instead. This example
also prints `the good one`.

```dq
// main.dq
use print
use ./mod1 as goodmod
use ./mod2

func *Main():
    PrintLn("{}", [@goodmod.samevarname])
endfunc
```

### Require Qualification for Both Variables

Exclude `samevarname` from both imports. You must now specify which
module's variable you want each time you use it.

```dq
// main.dq
use print
use ./mod1 exclude(samevarname)
use ./mod2 exclude(samevarname)

func *Main():
    PrintLn('mod1.samevarname="{}", mod2.samevarname="{}"',
        [@mod1.samevarname, @mod2.samevarname] )
endfunc
```

The output identifies both variables.

```text
mod1.samevarname="the good one", mod2.samevarname="the bad one"
```

## Reexports

Use `reexport` to make an imported module's public symbols available
through your own module's public interface. Place the `use ... reexport` statement
before `implementation`. You can select which symbols to reexport with `only` and `exclude`.

```dq
use ./leaf only(Value, Run) reexport
```

Reexports also let you provide a single entry point for several modules.
For example, suppose `reader.dq` defines `Read` and `writer.dq` defines
`Write`. You can make both functions available through `storage.dq`.

```dq
// storage.dq
use ./reader  reexport  // ./reader.dq contains "Read"
use ./writer  reexport  // ./writer.dq contains "Write"
```

The compiler includes the reexported symbols in the precompiled interface (.dqm_if file)
of `storage.dq` to speed up compilation. Each function still belongs to
its original module, and each module initializes only once.

### Reexported Symbols and Namespaces

After `use ./storage`, you can call `Read` and `Write` directly or through
`@storage`. Importing `storage` alone does not introduce the `@reader` or
`@writer` namespace in `main.dq`.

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
You now have three ways to call `Read`.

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

All three calls invoke the same function in `reader.dq`. Both imports
refer to the same declaration, so there is no symbol conflict.

## Implicit `sys` Module

The compiler automatically imports the [`sys` module](../040-packages/015-sys.md)
into ordinary DQ modules. This makes functions such as `Format` and
`StrToInt` available without an explicit `use` statement.

The functions and symbols available in `sys` module are described in the [`sys` module](../040-packages/015-sys.md) chapter.

Inside an object method, use the `@sys.` prefix to call one of these
functions. For example, `Summary` uses `@sys.Format` to format the current
step count.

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

This program prints `Steps today: 4700`. The `--no-use-sys` compiler
option disables the implicit import of `sys`.

## Method-Local Use

Inside an object method, you normally need a prefix to access variables,
constants, and functions outside the object.

- `@module_name.` selects an imported module.
- `@..` selects symbols declared in the current module.
- `@.` also includes symbols available directly through imports.

To access these symbols without a prefix, start the method with
`use module1, module2` for specific imports, `use .` for the current
module, or `use *` for all symbols available at module scope. This affects
only the method containing the statement.

See [Method-Local Use](150-objects-and-properties.md#method-local-use)
for examples and lookup rules.

## Module Compilation

When `dq-comp` compiles a module, it normally writes a standard object file
(`.o`) and a precompiled module interface (`.dqm_if`) under `.dqbuild`.

When `dq-comp` encounters a `use` statement, it reads the imported module's
public symbols from the cached `.dqm_if` file. Loading this file is much
faster than parsing the public declarations from source. Reusing the cache
greatly reduces the compilation time.

For the [step counter example](#simple-module-example), running
`dq-comp main.dq` on x86-64 Linux produces the following files for `steps.dq`.

```text
.dqbuild/x86_64-linux/local/
    steps.o
    steps.dqm_if
```

### Compiling a Module That Uses `steps`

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

### Linking the Executable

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

You can build a `use` path from a compile-time string expression by
enclosing the expression in braces. For example, a project-specific
`hwconfig` package can declare a constant that selects a UART module.

```dq
const UART_MODULE : rostr = 'hwimpl/uart_a'
```

Another module can import `hwconfig` and use that constant to select
the module to reexport.

```dq
use hwconfig
use {UART_MODULE} reexport
```

Expressions can appear anywhere in a path, even within a single path
segment. The compiler evaluates each expression and inserts the resulting
string before validating the complete path.

```dq
const HWIMPL_ROOT : rostr = 'vihal/arma/rk/impl'
const VARIANT : rostr = 'rk'
use {HWIMPL_ROOT}/rk_utils
use vihal/arma/{VARIANT}/impl/rk_utils as utils --
use vihal/arma/rk/impl/hwuart_{VARIANT} as uart --
```

The expanded path must be a valid module path without a `.dq` extension.
The compiler joins literal text and expression results exactly as written.
It leaves separators unchanged and expands each expression only once.
All the usual `use` modifiers apply, including `as`, `only`, `exclude`, and
`reexport`. The compiler must know the complete path at compile time.

The compiler resolves relative paths from the importing module, even when
the constant comes from another package. To anchor the path to the package
that declares the constant, include `DQ.PKGNAME` in its value.

`DQ.PKGNAME` is a read-only compile-time property. It gives the package
name of the file containing the expression, without a trailing slash.
For an ordinary application file, it returns `project`. In an included
fragment, it refers to the fragment's package, just as `^/` does in `use`
and `#include`.

For example, a module in the `vihal` package can define the following path.
It will still point to `vihal` when another package uses the constant.

```dq
const HWUART_IMPL : rostr = "\{DQ.PKGNAME}/arma/rk/impl/hwuart_rk"
use {HWUART_IMPL}
```

The compiler concatenates constant strings at compile time, even when
dynamic strings are disabled. This works for both literals such as
`"a" + "b"` and named constants.

The compiler tracks both the configuration module and the selected
implementation as dependencies. Changing the constant or selecting a
different source for the configuration package invalidates the affected
cached interfaces. If you build several configurations concurrently using
the same package build root, give each configuration a different build tag.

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

By the time `Main` starts, `dispenser` already refers to the new object.
DQ has no automatic module finalization phase. In this example no cleanup is provided, 
because the operating system reclaims the memory when the process exits. If you need
the object's destructor to run, call `delete dispenser` after its last use.

DQ automatically constructs global [embedded objects](150-objects-and-properties.md#embedded-objects-)
before the module's `*ModuleInit()` body runs, unless you explicitly defer
construction.
