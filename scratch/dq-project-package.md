# The application as a DQ package

Make the application available to every dependency under the package name
`project`. A package could then import an application-provided tracing module
with `use project/src/trace`. This uses existing DQ import syntax.

The compiler already accepts `pkg = 'project:.'` in a `.dqproj` file, even
when the mapped directory contains the main source. The proposal is to make
application package discovery automatic and enforce unique source ownership.

## Ownership rules

Within one build, including all dependencies, the following rules apply.

1. Every DQ source file belongs to exactly one package, including the main
   source. Sources outside the application tree must belong to other packages.
2. Each package has one source root.
3. Package roots must be disjoint. Two roots cannot be the same directory,
   and neither may contain the other. Compare physical paths after resolving
   symlinks. Reject overlaps even if no file is currently imported twice.

A `pkg_path` is a search directory. The overlap check applies to the actual
package roots selected through it. The compiler should report both conflicting
package names and paths so the developer can adjust the layout.

The owning package and the path within it determine a module's identity.
Every import of that module must resolve to the same identity. Application
sources also gain a well-defined `DQ.PKGNAME` and package root for `^/`.

## Example layout

```text
myapp/
    myapp.dqproj
    src/
        main.dq
        trace.dq
    hwconfig/
        hwconfig.dq
    packages/
        mylib/
            uart.dq
```

```text
main = 'src/main.dq'
pkg = 'project:src'
pkg = 'hwconfig:hwconfig'
pkg_path = 'packages'
```

From `main.dq`, the paths `./trace`, `^/trace` and `project/trace` all identify
the same module. From `mylib/uart.dq`, `use project/trace` reaches that module
while `^/` still refers to `mylib`.

Mapping `project:.` here would overlap both `hwconfig` and `mylib`. To use
`project/src/trace`, move those packages outside `myapp/` and map `project`
to the directory containing the project file.

## Proposed discovery and open questions

- Honor an explicit `project` mapping. Otherwise, default to the directory
  containing the main source for both project and standalone builds. Pass the
  same application root to all dependency compilations.
- If another package already owns the main source, should it keep its name or
  should the build require an explicit choice? Adding a second mapping named
  `project` for the same directory would violate the ownership rules.
- Should relative imports stay within their package? Requiring a qualified
  import across package boundaries would make dependencies visible. DQ
  currently allows `../` to cross those boundaries.

## Dependency and build implications

A package that imports `project/trace` requires each application to supply that
module's public API. If tracing depends on the importing package, the resulting
cycle is subject to DQ's existing interface resolution rules.

With a shared `--package-build-root`, two applications may supply different
implementations of `project/trace`. Verify that switching applications
invalidates affected cached artifacts and that concurrent builds can keep
their outputs separate.
