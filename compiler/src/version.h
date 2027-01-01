/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    version.h
 * authors: nvitya
 * created: 2026-01-31
 * brief:   DQ Compiler Version Description
 */

#define DQ_COMPILER_VERSION  "1.0.0"

/* CHANGE LOG
------------------------------------------------------------------------------------
v1.0.0: 2027-01-01 nvitya
  - First released compiler version, functionally same as v0.107.7

v0.107.7:
  - Added name shadowing warning for `#define` overriding a `const`
v0.107.6:
  - The @def scope made available in object method scope
v0.107.5:
  - A warning issued when [[align(n)]] attribute is used in a [[packed]] struct
v0.107.4:
  - New conversion functions: StrToUint(), StrToInt64(), StrToUint64()
v0.107.3:
  - .SetLength() and .Clear() marks the dynamic strings/arrays initialized
v0.107.2:
  - MarkInit() intrinsic function introduced to manually set a variable as initialized
    (to avoid variable / result is not initialized errors)
v0.107.1:
  - Compiler fix handling mixed -O0 and higher optimizations
v0.107.0:
  - [[optimize('n')]] attribute added to functions
v0.106.1:
  - Removed implicit zero-initializing of the on-stack structures
v0.106.0:
  - "Directory default module" rule imlemented for package subdirectories
v0.105.0:
  - [[isr/irq/interrupt]] attribute for interrupt handler functions
v0.104.5:
  - Color settings packaged with the VSCode extensions as "dq-syntax-dark"
v0.104.4:
  - Language server and syntax highlighting fixes
v0.104.3:
  - Language server fix for false module use cycle detection
v0.104.2:
  - Lots of semantic syntax coloring improvements in VSCode
v0.104.1:
  - Language server: semantic highlighting of constants and member variables
v0.104.0:
  - `project` package created automatically based on the main file
  - packages, and package search paths cannot overlap, not even with `project` source code
v0.103.7:
  - dq-pkg v0.8: update runs when untracked files are present
v0.103.6:
  - Not-initialized variable tracking improved
  - Compiler error message fix for passing a non-initialized variable to varargs
v0.103.5:
  - Compiler fix for fixed size array of objects (references)
v0.103.4:
  - Fixed structure alignment bug causing bus errors on ARMHF
v0.103.3:
  - Language server fix for offering completition for inherited members
v0.103.2:
  - Windows package discovery fix for directory junktions
v0.103.1:
  - .SetFmt() method added to str and embstr(n) types
  - collections/spscfifo module created
v0.103.0:
  - Compiler crash fix for struct literals with embstr(n)
v0.102.7:
  - VSCode Plugin: function body completition with ctrl+shift+c
  - VSCode Plugin: function body and declaration jump with ctrl+shift+up/down
  - Language server fix: completition list includes function arguments
v0.102.6:
  - Language server and VSCode plugin improvement: highlighting inactive #if... #endif regions
v0.102.5:
  - VSCode plugin and langserver improvements (goto for `use` statements)
v0.102.4:
  - dq-pkg v0.7: remove command implemented
  - DirRemove() handles symlink removal
v0.102.3:
  - dq-pkg v0.6: update command implemented
v0.102.2:
  - Windows cross-compiling fixes
  - dq-pkg v0.5: windows symlink creation fixes
v0.102.1:
  - dq-pkg v0.4: creating package root directory when not exists
v0.102.0:
  - dq-pkg v0.3: listing, linking, installing works, some help text also provided
v0.101.1:
  - Compiler fix for early cleanup of uninitialized variables
  - `dq-pkg` `link` and `list` commands implemented
v0.101.0:
  - `dq-pkg instdep` implementation
  - PathSameFile() added to @file
  - OStrStrMap uses `strslice` for call arguments in many places instead of `str`
v0.100.4:
  - The dq-pkg compilation and release added to the existing build and distribute processes
v0.100.3:
  - VerStrCmp() function added for version string comparisons
v0.100.2:
  - Allow deferred construction of global (.bss) embbedded objects from *ModuleInit()
v0.100.1:
  - Supporting constructor list for the array of embedded objects: `var objarr <- [3] OSome [ (0), (1), () ] `
v0.100.0:
  - Supporting array of embedded objects: `var objarr <- [3] OSome()`
v0.99.18:
  - Language server fix for object member completitions
v0.99.17:
  - Fixing indexing and slicing for non-indexed properties
v0.99.16:
  - Interactive mode for OShellRunner
v0.99.15:
  - Added temporary directory creation and symlink creation functions to the `file` module
v0.99.14:
  - ODirReader object added to the `file` module supporting pattern matching and file attributes
v0.99.13:
  - @file extended with FileSize() and FileModifiedTime() returns float64 @time.Time() compatible timestamp
v0.99.12:
  - Added .as_int, .GetAsInt(), .SetAsInt() helpers to the OJson
v0.99.11:
  - AbsMilliTime(), AbsMicroTime() added to the `time` module
v0.99.10:
  - dqm_if handling fix
v0.99.9:
  - HexToInt() added to the @sys
v0.99.8:
  - nanonet/nano_http fix
v0.99.7:
  - ThreadSetPriority() and ThreadSetCpuAffinity() added to the "threads" module
v0.99.6:
  - Error diagnostic fix when the loop variable already declared
v0.99.5:
  - Introduced PcharLen(pc : ^char), PcharLen(pc : ^char, maxlen : uint) global functions
v0.99.4:
  - Compiler error when function [[virtual] attributes mismatch between function forward declarations and implementations
v0.99.3:
  - Missing type check fix at while loop conditionals
v0.99.2:
  - Parsing object members read full identifier first to handle variables like 'func_i32_1'
v0.99.1:
  - compiler refactoring: otype_constexpr.h/cpp created for constexpr handling
v0.99.0:
  - added `constexpr` support
v0.98.8:
  - Supporting constant tables with linker-time resolved address references
v0.98.7:
  - SizeOf() argument handling fix
v0.98.6:
  - Empty body + constant result functions detection and call elimination
v0.98.5:
  - Empty function body checking, eliminating the function calls and argument preparations
v0.98.4:
  - .dqm_if dependency check / re-building fix
v0.98.3:
  - Textformat optimizations for small embedded targets
v0.98.2:
  - HARDFLOAT32/64 defines
  - Textformat optimizations for BARE targets
v0.98.1:
  - Text formatting changed using varargs instead of []anyvalue
v0.98.0:
  - Implemented `varargs` support
v0.97.2:
  - Corrected the LLVM ARM Platform "triplets" for linking agains the gcc libs
v0.97.1:
  - Integer promotion handling fixes, uint first rule
v0.97.0:
  - Integer expressions now calculate at least at native width (32 or 64 bits)
v0.96.19:
  - Module import paths expand constant expressions anywhere: `use {HWIMPL_ROOT}/rk_utils`, `use hwimpl/uart_{VARIANT}`
v0.96.18:
  - FirstUint() selects the first available constant as uint, with a required fallback
v0.96.17:
  - Directives with braces: `#{directive ... }` support multi-line expressions
  - VSCode extension: language server follows the configured default build task
v0.96.16:
  - Project file strings use `\{NAME}` for variable interpolation instead of `${NAME}`
v0.96.15:
  - `--build-tag` is a command-line alias for `--build`
  - Project files support `build_tag` and `build_suffix` with command-line overrides
v0.96.14:
  - Reject directory include paths without crashing language server workers
v0.96.13:
  - `#include` paths support compile-time string interpolation
  - Constant module imports use `{expression}` instead of `${expression}`
v0.96.12:
  - Nested include dependencies are handled for module recompilation
v0.96.11:
  - #error and #warning directives
v0.96.10:
  - `#define` symbols are exported like normal `const` symbols, but they merged into the `@def.` scope
v0.96.9:
  - Module-qualify object vtable and typeinfo linker symbols
  - Fix boolean constant folding for unsigned/64-bit comparisons and short-circuiting
  - Fix exception unwinding for object lifecycle/embstr calls and 32-bit native throw
  - Share value-taking CLI option handling with dq-run and unify method validation
v0.96.8:
  - Compiler code refactor: reverted previously added unnecessary checks
v0.96.7:
  - Several compiler code correctness and safety fixes
v0.96.6:
  - Language server performance improvements: caching introduced
v0.96.5:
  - Compiler performance regression fix: reduced symlink resolution calls
v0.96.4:
  - Language server improvements: cacheing and lock handling fix
v0.96.3:
  - `#define` supports the fully typed `const` syntax: `#define MYDEF : int = 200`
v0.96.2:
  - added `--pkg=pkgname:path` options, and `pkg = 'pkgname:path'`
v0.96.1:
  - language server diagnostics improved at the `use ...` errors
v0.96.0:
  - Compiler intrinsic constants: DQ.FILENAME, DQ.PKGNAME, DQ.LINE
  - Constant strings support embedding constant expressions: `const CONSTSTR : rostr = "\{DQ.PKGNAME:>10} is my package"`
v0.95.23:
  - `#include` path handling matches the `use` statement. Local includes must use "./" prefix.
v0.95.22:
  - `#include "^/..."` matches the `use ^/...` behaviour searching package roots relative to the current file
v0.95.21:
  - `#opt module_root_depth` option removed
v0.95.20:
  - the `use ^/...` can be used within the package only. The relative `use ../../../` depth is not limited/checked
  - Package discovery for `use ^/...` implemented by traversing through the configured search path
v0.95.19:
  - Compiler code refactoring: unnamed union handling improvement (handled as normal fields)
v0.95.18:
  - Supporting `use ${MODULE_NAME} ...` syntax and proper dependency checking
v0.95.17:
  - Supporting unnamed unions
v0.95.16:
  - Fixed array count inference with [?] for constant arrays
v0.95.15:
  - Improved error diagnostic position reporting
v0.95.14:
  - Language server and VSCode plugin handles symlinks and project files better
v0.95.13:
  - Callback function variant added to regexp .Replace()
v0.95.12:
  - StrReplace() added to @sys
v0.95.11:
  - String property handling fix
v0.95.10:
  - support default values for strslice
  - creating temporary variables for returning array slices
  - regexp interface rework
v0.95.9:
  - StrSplit() and StrJoin() functions
v0.95.8:
  - removed tryfrom, TryCast() without :? added to variable declarations
  - documentation updates
v0.95.7:
  - Code refactoring: joined member handling at OTypeObject and OCompoundType
v0.95.6:
  - Code refactoring: joining ConvertFromExpr and GetConversionCostFromExpr
v0.95.5:
  - Code refactoring: Managed/Owned Type Cleanup & Initialization simplification
v0.95.4:
  - Code refactoring: fixed incosistent OExpr and OStmt destruction
v0.95.3:
  - Code refactoring: removed unused functions (left over after exception rework)
v0.95.2:
  - Code refactoring: OValSymFunc::GenerateFuncBody, Checking for reserved words
v0.95.1:
  - Code refactoring: dqm_if file use constants for attribute flags
v0.95.0:
  - refnull renamed to refnil
v0.94.13:
  - .IndexOf() works on array of dynamic strings ([*]str, [n]str and []str)
v0.94.12:
  - Direct called .SetLength(n) on `str` or dynamic arrays allocate only the requested length
v0.94.11:
  - Fixed array and array slice indexing and slicing synchronised to string behaviour
v0.94.10:
  - Added slicing support to embstr
v0.94.9:
  - embstr(n) declarations are initialized to empty, no extra initialization is required,
    .Add(), .AddFmt() can be used directly after the declaration without initialization
v0.94.8:
  - Textformatting fmt argument changed from rostr to strslice
v0.94.7:
  - Textformatting use unicode aware padding
v0.94.6:
  - Text formatting made more C++/Python compatible
v0.94.5:
  - Added new string methods: .Upper(), .Lower(), .ToInt(), .ToFloat()
v0.94.4:
  - .wclen, .wchars and .ToWchars() added to embstr, embstr(n)
v0.94.3:
  - added .ord property for the char, char16 and wchar types
v0.94.2:
  - strslice uses the compact SDqRoStrInfo layout with an always-known byte length
v0.94.1:
  - SDqTextInfo.charlen changed to int32, where negative means unknown length
v0.94.0:
  - Previous `struitls` contents moved to `sys` (Format(), IntToStr(), StrUpper() etc.)
v0.93.18:
  - String comparisons (bytewise)
v0.93.17:
  - Fixed compiler crashes and missing bool type checks
v0.93.16:
  - Corrected signedness handling
v0.93.15:
  - embstr cached metadata capture fix for subfn
v0.93.14:
  - Allowing comments after #... directives
v0.93.13:
  - Defined() and #if... now see all symbols according the actual scope, including local variables
v0.93.12:
  - anyvalue, textformat supports char, wchar
v0.93.11:
  - a < b <= c case handling was missing from the range comparison expressions
v0.93.10:
  - No shadowing warning for symbols with [[external]] attribute
v0.93.9:
  - Fixed dq-comp compiling problems with different LLVM versions
v0.93.8:
  - Enabling SIGSEGV catching on Windows
v0.93.7:
  - Enabling SIGSEGV catching on arm64, armhf and riscv64 too
v0.93.6:
  - Catching SIGSEGV with try ... except on Linux (optimized code might not work due LLVM-21 unwind problem)
v0.93.5:
  - --static linking fix for linux
v0.93.4:
  - --static dq-comp option for static linking
v0.93.3:
  - Toolchain directory added to the PATH variable on Windows before linking
v0.93.2:
  - Fixed unsigned - unsigned to signed conversion with different operand widths
  - improved examples/langdemo.dq
v0.93.1:
  - Linux deployment: all the compiler parts, including the main binaries, are installed
    under /usr/local/lib/dq, symlinks for the executables are made in /usr/local/bin
  - Autotest fixes for non-x64 architectures
  - install.sh for the package releases
v0.93.0:
  - New Feature: sub-functions with `subfn SubFunc(): ... endsubfn`
v0.92.4:
  - Destructor call lowering fix
v0.92.3:
  - Language server: project file support
v0.92.2:
  - threads: atomic handling does not require ordering mode
v0.92.1:
  - threads improvement: ProcessorCount(), atomics
v0.92.0:
  - Full threads functionality works on windows
v0.91.2:
  - OMsgChannel construcor change
  - threads documentation
v0.91.1:
  - Extenal symbol multiple alias fix
  - windows cross compilation setup script: tools/dqcrosswinsetup.sh
v0.91.0:
  - Cross-compiling to windows
v0.90.1:
  - threads package restructured to single-module containing atomic, msgchannel, spinlock etc.
v0.90.0:
  - Struct literal union field support
v0.89.1:
  - Improved msgchannel with waiting (using futexes)
v0.89.0:
  - msgchannel packaga with some multi-threaded messaging test
v0.88.3:
  - More userfriendly function shadowing warning
v0.88.2:
  - Duplicated string functions in strutils removed
v0.88.1:
  - Errno() global function gives the libc errno value
v0.88.0:
  - Warning at value symbol shadowing
v0.87.2:
  - time module: added SleepToTime(), SleepToMilliTime(), SleepToMicroTime(), SleepToNanoTime()
v0.87.1:
  - Object debug info generation fix
v0.87.0:
  - armhf-linux target (32-bit) fixes
v0.86.1:
  - Some stdpkg improvements: strparse, strutils
v0.86.0:
  - Added lot of string utility methods, like .Trim(), IndexOf(), LPad() etc.
v0.85.2:
  - String RTL loading fix and string helper improvements
v0.85.1:
  - Added functions to turn off buffered stdout (PrintSetUnbuffered(), libc/stdio.SetStdOutUnbuffered())
v0.85.0:
  - Anyvalue cleanup fix
  - print initialization uses embedded objects
v0.84.1:
  - Heapcheck added to some autotests, dbrows are failing for now
v0.84.0:
  - Integrated heap leak checking with -DHEAPCHECK and heap_allocated_size (int64)
v0.83.4:
  - Documentation update for windows debugging
v0.83.3:
  - More windows compatibility fixes (nano_http, time)
v0.83.2:
  - Windows adjustments for time, sockets and nanonet
  - ModuleInit calling fix for transitive dependencies
v0.83.1:
  - Language Server fixes for Windows
v0.83.0:
  - Big dynamic string handling updates finally fixing memory leaks
v0.82.0:
  - internally allocated temporary dynamic string cleanup fixes
v0.81.5:
  - embstr(n) = strslice assignment fix
v0.81.4:
  - StrSlice() function added to create strslice from pointer+len
v0.81.3:
  - dynamic string implicit module use fix
  - SizeOf()
v0.81.2:
  - returned dynamic string cleanup fix
v0.81.1:
  - anyvalue management fix for []anyvalue
v0.81.0:
  - Dynamic array handling optimizations for simple elements
v0.80.2:
  - LTO bitcode mismatch fix for cross-compilations
v0.80.1:
  - More target specific defines: X86, X64, ARM64, ARMHF, ARM_A, ARM_M, RV32, RV64
  - Epoll struct correction for ARM64 in sockets
v0.80.0:
  - new cross targets: arm64-linux, rv64g-linux, armhf-linux
v0.79.0:
  - autofree dropped at type inference: in "var item :? = autofree_array[i]" does not takes over ownership
  - "ref" added to "for ... in" loop: "for item : ref in autofree_array"
v0.78.2:
  - Cross module autofree handling fix
v0.78.1:
  - Module interface dependency collection fix for autofree field types
v0.78.0:
  - Deferred embedded constructor (`embobj <- OSome`) now requires `..` to avoid unexpected runtime errors later
v0.77.2:
  - Implicit dynamic string module use fix for inherited str properties
v0.77.1:
  - Module interface freshness check relative path handling fix
v0.77.0:
  - Supporting hexadecimal values in text literals, like "\xEF\xBB\xBF"
v0.76.5:
  - VSCode plugin improvement: adding endwords automatically
v0.76.4:
  - Module regeneration when module/package path is different
v0.76.3:
  - Const string lowering fix
v0.76.2:
  - project file handling fix: the default executable and build directory follows the project file, not the main source
v0.76.1:
  - autofree fix for object implicit self parameters
  - new, unified db interface, implemented for sqlite3
v0.76.0:
  - Implemented ++i, and --i statements
v0.75.0:
  - Implemented autofree type attribute
v0.74.1:
  - Bugfix: .dqm_if ordering fix to put enums to front
v0.74.0:
  - BREAKING CHANGE: object, struct and union forward declaration must end with ".."
v0.73.1:
  - Loop variables can override existing object members
  - Warning on defining local variable with the name of existing object member
v0.73.0:
  - Range compare expressions: x <= y < z
v0.72.1:
  - String helper functions made available: StrFromWchars() etc StrFromUtf16()
v0.72.0:
  - .IndexOf() member function added to arrays and array slices
  - pointer - number type checking fixes
v0.71.0:
  - `for ... in` statement: `for x in array` and `for x :? in somarr`
v0.70.0:
  - BREAKING CHANGE: Forward declaration must end with ".."
v0.69.7:
  - Compile fix for windows
v0.69.6:
  - Language server improvements: autocompletition includes non-public symbols
v0.69.5:
  - Language server improvements: outline includes non-public symbols
v0.69.4:
  - Language server improvements: cross module goto with overload
v0.69.3:
  - Language server improvements: cross module goto / 2
v0.69.2:
  - Language server improvements: @. handling
v0.69.1:
  - Language server improvements: cross-module go to
v0.69.0:
  - Language server improvements: provide completition for used modules
v0.68.3:
  - Removed unnecessary number hintings
v0.68.2:
  - Compiler code refactoring: cstring -> embstr internal renames
v0.68.1:
  - embstr length cacheing fix
v0.68.0:
  - BREAKING CHANGE: cstring -> embstr (Embedded String) rename
  - embstr(n) occupies n bytes, capable to store maximum n-1 8-bit character units + zero terminator
  - unsized embstr aliases share descriptor metadata and length cache
v0.67.0:
  - BREAKING CHANGE: strview -> strslice rename (to better express the real nature)
v0.66.0:
  - BREAKING CHANGE: *Main() does not have a return value, a global exit_code introduced with zero default value
v0.65.0:
  - Logical expression evaluation shortcut for expessions like this: if m_db <> nil and m_db.Opened(): ...
v0.64.3:
  - Providing more user friendly message for `const x : str = "..."` cases
v0.64.2:
  - SDqTextInfo (str, strview) length indication uses the same method as at rostr
v0.64.1:
  - Some rostr optimizations
v0.64.0:
  - Introduced rostr for better string arguments instead of strview.
    rostr can be used directly as libc ^char arguments
v0.63.3:
  - embstr type can be passed directly to ^char without internal conversions
v0.63.2:
  - Added support for ^char consts:  const TXT : ^char = '...'
v0.63.1:
  - Added FileRemove() to the file module
v0.63.0:
  - Compiler fix calculating length for embstr constants
v0.62.7:
  - Compiler code refactoring - decomposed long functions: ODqCompParserExpr::ParsePostfix,
    ODqCompParserStmt::ReadStatementBlock, ODqCompParser::FinishFunctionDecl
v0.62.6:
  - Compiler code refactoring: Array LLVM IR Loop Generation, Compound Type Conversion,
    Function Signature Matching, Character Subtype Forwarding
v0.62.5:
  - Compiler code refactoring: more free functions converted to object member functions
v0.62.4:
  - Compiler code refactoring: Centralized Polymorphic RTTI Emission, Signature Matching Deduplication,
    Adopt RAII for TRawCallArg
v0.62.3:
  - Compiler code refactoring: lot of free functions converted to object member functions
v0.62.2:
  - Compiler code refactoring: removed duplicated functions: CloneContextLValue, TextFormatFunc
v0.62.1:
  - Compiler error reporting line number fix
v0.62.0:
  - Multi-line literals using """ ... """ with auto-deindentation
v0.61.2:
  - Only functions marked with [[inline]] will be inlined at -O1
v0.61.1:
  - -O1 optimization level does the inlining (so far it happened from -O2 and above)
v0.61.0:
  - @def namespace merged into the normal module namespace
v0.60.1:
  - Module reexport .dqm_if serialization fix
v0.60.0:
  - Libraries included for rv32imac_zicsr
  - Some targets renamed for consintent naming like '-bare'
v0.59.0:
  - Added Trunc() function for float -> int conversion (the fastest way)
  - Added `rem` operator for integer remainder, replacing the previous `mod`
  - Changed the `mod` operator for non-negative Euclidean modulo
v0.58.0:
  - BREAKING CHANGE: function -> func, endobj -> endobject
v0.57.0:
  - BREAKING CHANGE: null -> nil, nil expresses better the special kind of zero value
v0.56.0:
  - iif() type conversion fix
v0.55.11:
  - Language server: Go-to defintions for function jumping
  - Language server: Code folding works
v0.55.10:
  - Language Server: compound member listing fix
v0.55.9:
  - Language Server outline fix
v0.55.8:
  - Language Server refactoring using jsontools
v0.55.7:
  - Some language server improvements
v0.55.6:
  - Language server: Suggestions, outline
v0.55.5:
  - VSCode plugin semantic analisis works
v0.55.4:
  - Language server json parsing fix
v0.55.3:
  - Updated VSCode plugin
v0.55.2:
  - Langugage server semantic analysis implemented
v0.55.1:
  - Code refactorings
v0.55.0:
  - DQ language server mode preparation for the dq-comp with --langeserver
v0.54.1:
  - Added --package-build-root for sharing package artifacts independently of local build artifacts
    (Huge autotest speed boost)
v0.54.0:
  - Autotest speed degradation fixed with separate build tags for the special tests
v0.53.7:
  - Linking error fix for mixing local and global modules (stdpkg)
v0.53.6:
  - shell module provided in the stdpkg with different kind of shell execution
v0.53.5:
  - Autotest improvements: improved driver utility and driver tests (shell-like tests written in DQ)
v0.53.4:
  - Windows RTL backtrace module fix
v0.53.3:
  - added optlevel = 's', optlevel = 'z' for .dqproj files
  - added --cpu-features / cpu_features (.dqproj) options, like '+no-movt'
v0.53.2:
  - Optional WebAssembly module name for [[external('symbol', 'module')]]
v0.53.1:
  - Wasm linking fix
v0.53.0:
  - Wasm and RV32IMAC target support added
  - Supported target listing with --targets argument
v0.52.5:
  - Added -Os and -Oz size optimization modes
v0.52.4:
  - working dynstrings option
v0.52.3:
  - "dynstrings" option preparation
v0.52.2:
  - Option processing rework
v0.52.1:
  - NoUnwind attributes for call generation when Exceptions are disabled
v0.52.0:
  - Option for enabling and disabling exceptions. Exceptions are disabled by default for bare-metal
    targets
v0.51.1:
  - Loop un-rolling disabled for -O1
v0.51.0:
  - Optimization without -lto restored
v0.50.5:
  - added the arm_m7fd-bare double-precision FPU target
  - plain float defaults to float32 on single-precision FPU targets
v0.50.4:
  - function-sections and data-sections are activated by default for smaller non-lto executables
v0.50.3:
  - [[used]] attribute for retaining externally referenced definitions through LTO
  - suppressed linker --lto target override warning
v0.50.2:
  - Exception handling preparation for bare-metal
v0.50.1:
  - Empty backtrace for bare-metal
v0.50.0:
  - Compiler fixed to handle 32-bit/64-bit platforms better
v0.49.1:
  - Unnamed [[external]] global variables use their unmangled declaration name
v0.49.0:
  - ARM libs now included (gcc 14.3.rel1) to the compiler
v0.48.1:
  - Address-of supports constant expressions: const APB1ENR_REGISTER :? = %(RCC.APB1ENR)
v0.48.0:
  - Operators V2 syntax and source migration tool
  - Added expression `as` casts while retaining type-call casts
v0.47.0:
  - const struct and struct initializers
v0.46.0:
  - union support
v0.45.7:
  - use -> #ifdef whitespace problem fix
v0.45.6:
  - Added the Defined() compile-time intrinsic for combining definition tests in
    preprocessor conditions and normal code
v0.45.5:
  - Added more targets: arm_m0-bare, arm_m3-bare, arm_m4-bare, arm_m4f-bare, arm_m33f-bare
v0.45.4:
  - DQ symbols are emitted as "pkg::submod::variable"
v0.45.3:
  - #ifdef supports all scopes, `@def.` is the default unqualified scope, like before,
    `@.` can be used for the current module scope
v0.45.2:
  - Debugging improvements:
    - debug symbols emitted as "pkg::submod::variable"
    - gdb pretty printer installed
v0.45.1:
  - -O0 debuginfo fix for proper debugger stepping
  - *ModuleInit() calling fix for bare-metal targets
v0.45.0:
  - dq_module_init() is generated for bare-metal targets too
  - the objects now aligned properly to ptrsize (even using through modules)
v0.44.0:
  - use ... reexport merges all symbols from the used modules so
    no child .dqm_if loading is required upon parent use
v0.43.2:
  - Use statement parsing fix for newline termination
v0.43.1:
  - FirstInt(), FirstBool(), FirstFloat() compiler internal functions implemented
v0.43.0:
  - The #if condition expressions handle normal scoped constant expressions,
    @def. prefix is required to access the defines. The #ifdef, #ifndef works like before.
v0.42.0:
  - Compiler fixes to handle all statements properly without semicolons
  - Removed semicolons from the autotest files
v0.41.1:
  - Using hash tables for module use symbols
v0.41.0:
  - Type inference implemented for concrete typed pointers, structures, or object-references: `var x : ? = sometype`
v0.40.9:
  - Supporting const pointers with non-null initialization (embedded soc peripheral definitions)
v0.40.8:
  - Refactoring of suppressed "VarInit" and "Access" for left expressions to using common "LeftExprDiags"
v0.40.7:
  - const blocks: const(uint32): ... endconst
v0.40.6:
  - MMIO access attributes: [[regrw]], [[regro]], [[regwo]], [[noread]], and [[nowrite]]
v0.40.5:
  - PROJECT_NAME variable is available in the project files
v0.40.4:
  - non-inline [[asm]] functions use intel syntax
v0.40.3:
  - Project file parsing refactoring / 3
v0.40.2:
  - Project file parsing refactoring / 2
v0.40.1:
  - Project file parsing refactoring / 1
v0.40.0:
  - Project file support (.dqproj)
v0.39.2:
  - Inline ASM support for ARM M/A, ARM64, RV32I and RV64G architectures
v0.39.1:
  - Common text parsing for inline and non-inline [[asm]] functions
v0.39.0:
  - Inline ASM with [[inline, asm]] attributes
v0.38.2:
  - [[weak]] attributes
  - Casting pointers to simple function references
v0.38.1:
  - Automatic, compile-only (-c), and forced (--link) link modes
  - --linker-arg support for forwarding exact linker arguments
  - refactoring of ELtoMode to normal enum with LTOMODE_ prefix
v0.38.0:
  - Support for [[asm]] functions, functions with Assembly body
v0.37.2:
  - Removing .lock files from the .dqbuild directory
v0.37.1:
  - Code refactoring: merging g_target into the g_opt.target
v0.37.0:
  - arm_m7f-bare target object generation
v0.36.2:
  - rtl/embstr.dq merged into the rtl/strfunc.dq (as includes)
v0.36.1:
  - Module lock handling fixes:
    - shared locks on both object and interface artifacts during validation,
    - avoiding recursively locking artifacts already exclusively owned by the regeneration process
  - strfunc split up using includes
v0.36.0:
  - Standalone .dqm_if interfaces paired with pure .o module objects
  - Separate .dqh headers with #include header
  - Multiple source dependencies and #srcdep support
v0.35.0:
  - Two phase compilation for internal modules too
  - rtl/dynstrmgr.dq -> rtl/strfunc.dq
  - wchar handling implememented
v0.34.3:
  - replacing ^char(&x[0]) casts with x.pchar
v0.34.2:
  - str.pchar, strview.pchar + str zero terminator guarantee
v0.34.1:
  - Dropping multi-byte handling from str
v0.34.0:
  - Strict char type, requiring conversion functions: Ord(c) or char(n), wchar(n)
v0.33.2:
  - More strfunc preparation
v0.33.1:
  - str-v2 migration / 2: new strfunc adjusted using wchar
v0.33.0:
  - str-v2 migration / 1: char width changed 32-bit to 8-bit, 32-bit wchar introduced
v0.32.8:
  - Mixed with code emission fix
  - Dll search path fixed on Windows
v0.32.7:
  - Windows fixes
v0.32.6:
  - Support full Linux bundle without any os dependencies
v0.32.5:
  - use the linker driver that used for compilation
v0.32.4:
  - ParamStr(), ParamCount() renamed to ArgStr(), ArgCount()
v0.32.3:
  - `delete` accepts non-LValue argument when non-nulling
v0.32.2:
  - User-friendly wrong block closer error messages
v0.32.1:
  - implicit sys use supression fix
v0.32.0:
  - No reexports requied anymore in module interfaces
v0.31.6:
  - Working ODbRows object for database result presentation or in-memory db
v0.31.5:
  - Compiler fix for inherited method search
  - nanonet/nano_http module added, simple http server is working
v0.31.4:
  - `@..` namespace qualifier for the module own declarations only
v0.31.3:
  - Method body symbol access errors to module root scope display the module alias
    instead of just "@."
v0.31.2:
  - Compiler crash fixed on using incomplete types
v0.31.1:
  - Value symbol searching refactoring
v0.31.0:
  - Method body `use` statement for value symbol merging
v0.30.2:
  - DQ code formatting changed using 4 spaces for indentation
v0.30.1:
  - Refactoring: call handling moved to OScope
v0.30.0:
  - Exception refactoring to zero-cost implemenation
v0.29.1:
  - Fixed virtual function delegation into function reference variables
  - Added nanonet package, so far it is working only on Linux
v0.29.0:
  - Support variables carrying the type of an object (required for object factories)
v0.28.9:
  - "Object" type for accepting any object as argument or storage
v0.28.8:
  - Handling forward declarations in the modules properly
v0.28.7:
  - json module implementation completed
v0.28.6:
  - Integer conversion logic: uint - int -> int, int - uint -> int
v0.28.5:
  - Exception propagation fix
v0.28.4:
  - Working `const STR_CONST : embstr = 'constant'`
v0.28.3:
  - Human-friendly default floating point formatting, not displaying trailing zeroes
v0.28.2:
  - Dynamic array of objects handling fixes
v0.28.1:
  - Debug info gen fixes
v0.28.0:
  - Dynamic string (str) concatenation with the '+' operator
v0.27.7:
  - Compiler fixes for object and dynamic array self-referencing
v0.27.6:
  - Exception handling fix for object methods
  - file module
v0.27.5:
  - Array literals support []byte and other smaller types too
v0.27.4:
  - Allowing returning dynamic arrays
v0.27.3:
  - Implicit use rtl/... fixes
v0.27.2:
  - RTL reorganization
v0.27.1:
  - User friendly error message for missing reexport at the module interfaces
v0.27.0:
  - DQ RTL reorganization
  - Repeated reexports re-use existing modules
v0.26.0:
  - Support for [[inline]] attributes and --lto optimization
v0.25.6:
  - Segfault handling on windows
v0.25.5:
  - Windows and linux backtrace handling refactored using separate rtl/backtrace_lin and rtl/backtrace_win modules
v0.25.4:
  - Windows backtrace printing / 1
v0.25.3:
  - Build finally working on windows
v0.25.2:
  - Windows compilation fixes / 2
v0.25.1:
  - Windows compilation fixes
v0.25.0:
  - Cross-compilation to Windows
v0.24.2:
  - DQ RTL cleanup: removed unnecessary `@.` prefixes
v0.24.1:
  - modify-assign allowed for properties
v0.24.0:
  - properties implemented
v0.23.0:
  - enums implemented
v0.22.4:
  - sys module moved to rtl/sys
v0.22.3:
  - Exception handling changed using the new TypeInfo
v0.22.2:
  - TypeName() function added
v0.22.1:
  - TypeInfo shared between the modules
v0.22.0:
  - Object TypeInfo added
  - Type Testing with `instance is OType`
  - dynamic_cast equivalent: `var o2 : OSecond tryfrom o;
  - TryCast(T, variable)
v0.21.2:
  - Exception formatting changes
v0.21.1:
  - OScope refactoring
v0.20.18:
  - Backtrace formatting changes
v0.20.17:
  - Using libbacktrace instead of addr2line
v0.20.16:
  - Round(), Floor(), Ceil() implemented in-line, they do not use libm calls anymore
  - removed implicit libm dependency
  - linklib generation fixed for .dqm_if
v0.20.15:
  - Pointers are initialized to null by default
  - Top-level signal handler refactoring
v0.20.14:
  - embstr size parsing fix
v0.20.13:
  - Exception refactorings
v0.20.12:
  - new compiler switch: --build-suffix to append a suffix to the default build-tags in the .dqbuild subdir
  - the .dqm artifact file names do not contain compiler switches or defines
v0.20.11:
  - dq-run uses "-g -O0" compiler mode by default
v0.20.10:
  - Debug info generation fix for compound types
v0.20.9:
  - Backtrace printing fix: skipping the first two internal positions
v0.20.8:
  - Exceptions use embedded embstr(127) instead str (dynamic string) for message
v0.20.7:
  - Exception handling fix for not using invalid return values
v0.20.6:
  - Print backtrace with function names and source code lineinfo
v0.20.5:
  - Code generation fix for returning objects
  - Exception handling fixes
v0.20.4:
  - Exceptions / 5: SIGSEGV catching
v0.20.3:
  - Exceptions / 4: locals cleanup, dynamic manager fixes
v0.20.2:
  - Exceptions / 3: backtrace capturing
v0.20.1:
  - Exceptions / 2
v0.20.0:
  - Exceptions / 1
v0.19.13:
  - Duplicated object initialization and destruction code merged
v0.19.12:
  - Managing dynamic strings and dynamic array object members
v0.19.11:
  - All internal functions are converted to PascalCase (Uppercase first letter),
    the only exception is `iif` where both `Iif` and `iif` is accepted
v0.19.10:
  - Format() function added to the strutils module
v0.19.9:
  - Allow the [[nowarn]] attribute after the type specifier:  var cs : [[nowarn]] embstr(4)
v0.19.8:
  - Warning, when the embstr storage size is not divisible with 4
v0.19.7:
  - New methods added to embstr and str: .Add(), .AddFmt()
v0.19.6:
  - No object forward declaration is required for struct/object to linking to own
  - Added strutils module with the StrToInt() function
v0.19.5:
  - Parser error recovery fix for invalid variables in the array literals
v0.19.4:
  - Fixing calling delete from object context
v0.19.3:
  - Allowing object forward declaration with [[forward]]
v0.19.2:
  - Supporting dynamic array of dynamic strings: [*]str
v0.19.1:
  - Removed all ';' semicolons from the DQ RTL
v0.19.0:
  - Supporting multi-dimensional dynamic arrays: [*][*]T, Dynamic Arrays with managed members.
v0.18.3:
  - Forcing using '*' for special object functions everywhere
v0.18.2:
  - Handling missing / empty constuctors/destructors
v0.18.1:
  - No semicolon handling fix for forward declarations
v0.18.0:
  - Semicolons are optional, required only for separating multiple statements in a single line
v0.17.7:
  - Compiler code refactoring / 7: moved type conversion functions into otype_xxx
v0.17.6:
  - Compiler code refactoring / 6: Object + Struct handling merged into otype_compound module
v0.17.5:
  - Compiler code refactoring / 5: Splitting ConvertExprToType and GetAssignTypeConversionCost
v0.17.4:
  - Compiler code refactoring / 4: Splitting ConvertExprToType and GetAssignTypeConversionCost using type virtual functions
v0.17.3:
  - Compiler code refactoring / 3: duplicated helper functions joined around otype_xxx modules
v0.17.2:
  - Compiler code refactoring / 2: dqc_parser splitted into dqc_parser, dqc_parser_stmt, dqc_parser_expr
v0.17.1:
  - Compiler code refactoring / 1: moving functions from parser to AST
v0.17.0:
  - Compiler cross-compilation
v0.16.10:
  - Local for variable allocation fix
v0.16.9:
  - Default optimization level changed to 1!
  - Function exports fixed for -O1
v0.16.8:
  - "print" module added with Print(), PrintLn()
v0.16.7:
  - Array literal overload matching fix
v0.16.6:
  - Struct methods, struct inheritance, implicit self, and managed member restrictions
v0.16.5:
  - RTL: textformat changed using DQ code only
v0.16.4:
  - Single-char ^char conversion for printf('\n')
v0.16.3:
  - Getting address for strview characters
v0.16.2:
  - Set() and AppendChar() methods to the strings
v0.16.1:
  - String handling fixes
  - Allow global external variable binding (like 'stdout')
v0.16.0:
  - Implemented compiler anyvalue handling
v0.15.2:
  - Proper expression support at array size declarations (like _pad : [@def.PTRSIZE - 1]byte;)
  - Pointer difference calculation fixes
  - "make test" makes full cleanup first
v0.15.1:
  - Pointer to object casting
v0.15.0:
  - Dynamic strings (str) and strview implementation phase 1
v0.14.4:
  - Compiler fix for returning small integers
v0.14.3:
  - ETypeKind split to future expansions
v0.14.2:
  - allow string literal to embstr conversion
v0.14.1:
  - Slightly optimized embstr handling RTL
v0.14.0:
  - New embstr implementation
v0.13.1:
  - Dynamic arrays implemented according the new specification
v0.13.0:
  - Static arrays of the new array specification implemented:
    - Slice types
    - .length property
    - $end, $last local symbols
    - [?] for inferred length
v0.12.4:
  - ^char is now assignable to embstr(n)
v0.12.3:
  - Another object reference handling fix
v0.12.2:
  - Object Reference handling fixes
  - Array slice calculation uses an RTL function now
v0.12.1:
  - .dqm_if function reference writing fix
v0.12.0:
  - First implementation of the dynamic arrays
v0.11.27:
  - Allow braces block mode for object and struct
v0.11.26:
  - embstr initialization fix
v0.11.25:
  - Object comparison fix, constructorless object handling fix
v0.11.24:
  - Fixed calling destructors of parent object when the inherited does not have destructor code
v0.11.23:
  - Object method pointers (Function references with 'of object')
v0.11.22:
  - Compiler fix for global ojbect initializations with 'null'
v0.11.21:
  - Implicit constructor created for the child objects without explicit constructor
v0.11.20:
  - User friendly error message forgetting "@." from object scope
v0.11.19:
  - Extended object checks
v0.11.18:
  - Code refactorings, object specfic type handling moved to OTypeObject
v0.11.17:
  - Object inheritance, inherited calls, virtual/override/final/abstract methods, polymorphic delete
  - DQM interface persistence for object base types and virtual method attributes
v0.11.16:
  - Code refactor: some of the object handling moved to otype_compound.cpp/h
v0.11.15:
  - Bugfix of using objects from modules
v0.11.14:
  - Object storage and lifetime first pass: object references, fixed storage, object constructors/destructors
v0.11.13:
  - Special function declarations: function *Main and function *ModuleInit
v0.11.12:
  - Numeric for loop support, with all the variants (to, downto, count, downcount and while)
v0.11.11:
  - Added new, delete
v0.11.10:
  - Code refactorings preferring object member functions instead of standalone static helper functions
v0.11.9:
  - Using sys module implicitly (--no-use-sys turns this behaviour off)
v0.11.8:
  - Missing colon fix after object and struct definitions
v0.11.7:
  - Module initializations with 'initialization:' ... 'endinitialization'
v0.11.6:
  - Refactored .dqm regeneration
v0.11.5:
  - Implicit entry point main -> "dq_main"
  - Implicit use of module rtl_linux
v0.11.4:
  - installed compiler package search path fix
v0.11.3:
  - dq-comp standard package search paths
  - using .dqbuild for build temporary files
v0.11.2:
  - 'use' 'nomerge' changed to '--', 'nomerge' is not accepted
v0.11.1:
  - Funcition argument mode syntax changed:
     from function myfunc(ref x : int)
     to   function myfunc(x : ref int)
v0.11.0:
  - Array type definition changed to prefix form: "var ia3 : [3]int;"
v0.10.26:
  - Locking changed not generating .lock files anymore
v0.10.25:
  - removing .dqm_if files after creating .dqm
  - lock files for multi-process generation of .dqm files
v0.10.24:
  - 'use' statements:
    - handling forward declarations properly
    - handling circular references trough the implementation block
v0.10.23:
  - Handling multiple, comma separated blocks in the use statements
v0.10.22:
  - Small code refactor using OModulePath for module path handling
v0.10.21:
  - use extensions: ^/pkg/mod, and ./mod_local
  - package search paths
v0.10.20:
  - 'use ... reexport' implemented
v0.10.19:
  - implmmented advanced 'use' cases: only, exclude
v0.10.18:
  - [WIP] Symbols now can be linked to modules
v0.10.17:
  - Mangled linker symbol names
  - [[export('name')]] and [[cexport]] implementation
v0.10.16:
  - Code refactoring
v0.10.15:
  - Automatic compiling / recompiling of the used modules
v0.10.14:
  - use fixes for global variables
v0.10.13:
  - Simple use statement implementation (no chained compiling yet)
v0.10.12:
  - Handle --ifdump with .dqm files (extract from object files)
v0.10.11:
  - Embed .dqm_if section into compiled .dqm objects
v0.10.10:
  - Full compilation emits .dqm object artifacts by default
v0.10.9:
  - --ifdump format adjustments
v0.10.8:
  - .dqm_if loading and --ifdump implementation
v0.10.7:
  - Structural type specs in binary module interfaces
v0.10.6:
  - added offsetof() internal function
v0.10.5:
  - Struct / object field alignment + [[packed]]
v0.10.4:
  - Small interface wrinting refactoring
v0.10.3:
  - Interface writing (--ifgen) in binary format
v0.10.2:
  - Interface writing preparation (text format so far)
v0.10.1:
  - Work in progress: Module interface generation with --ifgen
v0.9.2:
  - Constant array generation fix
v0.9.1:
  - Object methods share the capabilities like normal root functions
v0.9.0:
  - Simple object type introduced
v0.8.15:
  - #linklib directive
v0.8.14:
  - Function return type parsing fix
v0.8.13:
  - Function forward declarations
v0.8.12:
  - Some code for function overloading was moved to otype_func
v0.8.11:
  - Function overload resolution for direct calls and callbacks
v0.8.10:
  - Ignore argument mode for overload duplicate checks
v0.8.9:
  - Restrict same return type for the overloaded functions
v0.8.8:
  - Function overload v1: collection, no call resolution yet
v0.8.7:
  - ParseFunctionSignature simplification
v0.8.6:
  - Default parameters for FuncRef types
v0.8.5:
  - Code cleanup at function signature parsing
v0.8.4:
  - Function reference (callback) variables
v0.8.3:
  - ref local variables
  - ref/refin/refout/refnil function parameters
v0.8.2:
  - Function default arguments
v0.8.1:
  - Attribute simplification using flags
v0.8.0:
  - Generalized [[attribute]] parsing
v0.7.15:
  - iif() type conversion cleanup
v0.7.14:
  - Expression folding improvements, better tree re-writing
v0.7.13:
  - Removed unnecessary constant folding calls
v0.7.12:
  - Internal changes for Type conversion calls and Expression folding
v0.7.11:
  - Removed duplicate code from preprocessor #if... branches
v0.7.10:
  - const declaration is allowed in statement blocks too
v0.7.9:
  - eliminated more duplicate code with AST helpers
v0.7.8:
  - eliminated some duplicated code parts
  - functions moved from dqc_parser to dqc_ast
v0.7.7:
  - improved variable not initialized checks
v0.7.6:
  - partially re-activated variable not initialized checks
v0.7.5:
  - statement parser reworked phase 2: expression parsion termination rework for +=, -= etc
v0.7.4:
  - statement parser reworked phase 1: migrated to re-using the expression parsing
v0.7.3:
  - pointer type
  - type casting
v0.7.2:
  - Unified type conversion function
v0.7.1:
  - Added iif(cond, a, b) intrinsic with lazy evaluation
v0.7.0:
  - scalar constant folding
v0.6.12:
  - Better compiler error recovery to find the next root statements
v0.6.11:
  - Fixed float32 handling
v0.6.10:
  - improved error messages, and error recovery
v0.6.9:
  - bool not parsing fix
v0.6.8:
  - fixed code generation error at floating point negation
  - fixed linking adding -lm option for the possible math functions
v0.6.7:
  - New dq-run utility: compile and run a DQ file in one step
v0.6.6:
  - verbosity switches
  - Default compiler verbosity changed to NONE (gcc like behaviour)
v0.6.5:
  - Printing compiler version with --version switch
v0.6.4:
  - Adding defines (-D<name>) from the command line
v0.6.3:
  - Improved statement error recovery
  - quoted string escape sequences parsing fix
v0.6.2:
  - Error system migration finished, all errors/warnings/hints produce short text identifiers
v0.6.1:
  - The new error handling applied for some parts (work in progress)
v0.6.0:
  - New error handling with central error symbols
v0.5.9:
  - Error handling rework (work in progress)
v0.5.8:
  - Namespaces with @ symbol:  @def for defines, @. for current module root, @dq for builtins
v0.5.7:
  - Preprocessor improvements
    - #define symbols with values
    - #if, #elif conditions
v0.5.6:
  - constant arrays
v0.5.5:
  - Working type aliases, type definitions with the syntax "type PByte = ^byte;"
  - loading global variables fix
v0.5.4:
  - Double pointer parsing fix
  - printf() varargs unsigned fix
  - command line arguments demo added to the dq_hello.dq
v0.5.3:
  - Duplicated postfix parsing removed from the parser
v0.5.2:
  - "." makes auto pointer de-reference when the pointed type is a compound type (struct or object):
    var ep : ^StructElem = &arr_elems[0];
    ep^.id = 1;  // explicit dereferencing
    ep.id  = 1;  // implicit dereferencing
v0.5.1:
  - "dq-comp file_with_main.dq" calls the linker and produces executable.
v0.5.0:
  - First standalone DQ example: dq_hello.dq (without C testbed)
v0.4.4:
  - Support for calling printf() from the libc
  - varargs support for external functions
v0.4.3:
  - Parser improvement with Addressable Expressions
v0.4.2:
  - Unitialized variable fix for function symbols
v0.4.1:
  - Refactored Left-value handling
v0.4.0:
  - struct support added, preliminary version
v0.3.3:
  - Expression parsing cleanup, more advanced postfix parsing
v0.3.2:
  - Improved pointer syntax: (p + 1)^ and p[1]^
v0.3.1:
  - Calling strnlen from libc instead of the internal implementation
v0.3.0:
  - Some simple C string support
v0.2.4:
  - Float to int conversion with round(), ceil(), floor()
  - const definition fix
v0.2.3:
  - Expression evaluation and code generation fixes for float and unsigned handling
  - nicer expression parsing functions
v0.2.2:
  - Array literals ([1,2,3])
  - Array type checking
  - Pointer improvements:
     - pointer arithmetic
     - getting address of array element
v0.2.1:
  - Expression parsing possible memory leak fixes (at errors)
  - Global variable initialisation set
v0.2.0:
  - Fixed size array handling added
  - Expression parsing loops fixed
v0.1.5:
  - Pointer handling added
v0.1.4:
  - Compiler directives can be written also without braces: #define ..., #ifdef ...
    (The directives without braces are terminated by the end of line)
v0.1.3:
  - Integer type fixes
  - debug info for global variables
v0.1.2:
  - Generating error messages
    - when accessing unitialized variables
    - when not setting the function result value
v0.1.1:
  - Binary integer operations (AND, OR, XOR, SHL, SHR)
v0.1.0:
  - working expression evaluations
  - working code generation
  - working debug info
  - command line arguments
v0.0.4:
  - compiler symbol, type, scope objects
v0.0.3:
  - feeder SetPosition functions
v0.0.2: version added
v0.0.1: initial version
------------------------------------------------------------------------------------
*/
