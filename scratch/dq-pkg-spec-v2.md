# DQ Package Manager (`dq-pkg`)

## Scratchpad

```
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git coroot=/workvc/dqrepos
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git codest=/workvc/dqutils

# Configuration for a package root

dq-pkg config root=packages coroot=.dqrepos   # relative directory should be converted relative to package root or absolute path

dq-pkg config root=packages coroot=           # set back to default = .co, `.co` subdir in the packages

dq-pkg install pkg=i2c   # error, no provider specified

dq-pkg link pkg=i2c local=/workvc/dqutils/i2c
dq-pkg link local=/workvc/dqutils
dq-pkg remove pkg=i2c
dq-pkg remove pkg=configfile,i2c

dq-pkg install git=https://github.com/nvitya/dq-lang.git..branch=experimental
dq-pkg install git=git@github.com:nvitya/dq-lang.git
dq-pkg install svn=svn+ssh://homesvn/svnroot/dqutils2/trunk..revision=3456

dq-pkg install pkg=i2c svn=svn+ssh://homesvn/svnroot/dqutils2/trunk
dq-pkg install pkg=i2c@nvitya svn=svn+ssh://homesvn/svnroot/dqutils2/trunk

dq-pkg update
dq-pkg update root=./packages  # changing to local root

dq-pkg update pkg=i2c  # updates the checkout that provides i2c and its other packages

dq-pkg info  # default root=~/.dq/packages
dq-pkg info root=../packages  # changing to local root
dq-pkg info pkg=i2c
```

Use the same checkout naming function to replace problematic characters with `+`.

```
svn..svn+ssh+++homesvn+svnroot+dqutils2+trunk..revision=3456
git..git@github.com+nvitya+dq-lang.git..branch=b
git..https+++github.com+nvitya+dq-lang.git..branch=experimental
```

### Dependencies

`dq-deps.json`:
```json
{
    "packages": [
        {"pkg":"configfile,i2c", "git":"https://github.com/nvitya/dqutils.git"},
        {"pkg":"coolstuff", "svn":"svn+ssh://homesvn/svnroot/coolstuff/trunk..revision=3"}
    ]
}
```

With version checking.

```json
{
    "packages": [
        {"pkg":"configfile(>=1.2, <1.5),i2c", "git":"https://github.com/nvitya/dqutils.git"}
    ]
}
```

With side-by-side registrations selected through `pkgalias`.

```json
{
    "packages": [
        {"pkg":"configfile@nvitya(>=1.2)", "git":"https://github.com/nvitya/dqutils.git"},
        {"pkg":"configfile@john(<3.5)", "git":"https://github.com/john/dqtools.git"}
    ]
}
```

Project file:
```ini
pkgalias = 'configfile@john'
```

```
dq-pkg instdep
dq-pkg instdep depfile=dq-deps.json
dq-pkg instdep root=packages pkg=i2c depfile=dq-deps.json  # ensure i2c is installed in the local root
```

### Provider and Package Manifests

`dq-catalog.json` lives at the provider root.

```json
{
    "packages": [
        {"name": "configfile", "path":"misc/configfile"},
        {"name": "i2c",        "path":"i2c"}
    ]
}
```

`dq-package.json` lives at the individual package root.

```json
{
    "version": "1.0",
    "dependencies": ["configfile"]
}
```

### Package database

`.pkgdb.json`

```json
{
    "providers": {
        "git..https://github.com/nvitya/dqutils.git": {
            "copath": ".co/git..https+++github.com+nvitya+dqutils.git",
            "owned": true
        }
    },
    "packages": {
        "configfile@nvitya": {
            "provider": "git..https://github.com/nvitya/dqutils.git",
            "provpath": "misc/configfile"
        },
        "i2c": {
            "provider": "git..https://github.com/nvitya/dqutils.git",
            "provpath": "i2c"
        }
    }
}
```



## 1. Purpose

`dq-pkg` is a serverless package management utility for DQ. It installs and
registers packages from Git, SVN, and local directories, and manages the
checkouts that provide them.

- A **package provider** makes one or more DQ packages available. A **provider
  reference** identifies the provider and can include a Git or SVN version selector.
- A **checkout** is the local directory containing the provider's packages. A
  **registration** is its package entry in a package root. Suffixed registrations
  let several variants of one package coexist.
- `dq-pkg` reuses compatible checkouts and exposes their packages through
  filesystem links.
- The compiler uses its existing package search paths. Downloading, updating,
  and registering packages are `dq-pkg` operations.

## 2. Package roots and checkout locations

Each command operates on one package root. The default is `~/.dq/packages`.
Use `root=<directory>` to select another root. Resolve a relative `root=`
against the current working directory.

```sh
dq-pkg info
dq-pkg info root=../packages
dq-pkg instdep root=packages
```

### 2.1 Directory layout

```text
packages/
├── .co/
│   └── git..https+++github.com+nvitya+dqutils.git/
│       ├── .git/
│       ├── dq-catalog.json
│       ├── i2c/
│       └── misc/configfile/
├── .pkgdb.json
├── configfile@nvitya → .co/git..https+++github.com+nvitya+dqutils.git/misc/configfile
└── i2c              → .co/git..https+++github.com+nvitya+dqutils.git/i2c
```

| Entry | Purpose |
| --- | --- |
| `.co/` | Default parent directory for downloaded checkouts |
| `.pkgdb.json` | Root configuration, provider records, and package registrations |
| `.pkgdb.lock` | Optional interprocess lock for database modifications |
| `.tmp/` | Optional working directory for incomplete operations |
| Non-hidden entries | DQ packages, commonly registration links |

The management entries beginning with a dot are reserved. Links to checkouts
within the package root should use relative paths. Links to external checkouts
should use absolute paths.

### 2.2 Choosing a checkout location

| Property | Meaning |
| --- | --- |
| `coroot=` | Parent directory for checkouts. `dq-pkg` appends the generated checkout name. |
| `codest=` | Complete checkout path. `dq-pkg` uses this path directly. |

An `install` command accepts at most one of these properties. In their absence,
`dq-pkg` uses the selected root's configured `coroot`, which defaults to `.co`.
Relative `coroot` values are resolved from the package root. A relative `codest`
is resolved from the current working directory.

```sh
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git coroot=/workvc/dqrepos
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git codest=/workvc/dqutils

dq-pkg config root=packages coroot=.dqrepos
dq-pkg config root=packages coroot=
```

The first command generates a checkout name under `/workvc/dqrepos`. The second
uses `/workvc/dqutils` as the entire checkout path. The `config` commands set
the root's default checkout parent to `packages/.dqrepos` and restore it to
`packages/.co`, respectively.

## 3. Provider references and checkout names

Reference a provider with `git=` for Git, `svn=` for SVN, or `local=` for an
existing checkout or package directory. Git accepts both URLs and SSH-style
addresses such as `git@github.com:nvitya/dq-lang.git`.

Git and SVN provider references can include version selectors. Each selector
starts with `..` followed by its property name and `=`. Recognize full markers
such as `..branch=` so ordinary dots in a repository location remain intact.

| Provider type | Selector | Policy |
| --- | --- | --- |
| Git | Omitted | Track the default branch |
| Git | `..branch=<name>` | Track a named branch |
| Git | `..tag=<name>` | Pin to a tag |
| Git | `..commit=<id>` | Pin to a commit |
| SVN | Omitted | Track HEAD |
| SVN | `..revision=<number>` | Pin to a revision |

A Git branch may accompany a commit. The commit pins the checkout, and the
branch records its intended origin.

```sh
dq-pkg install git=https://github.com/nvitya/dq-lang.git..branch=experimental
dq-pkg install git=git@github.com:nvitya/dq-lang.git..branch=b
dq-pkg install svn=svn+ssh://homesvn/svnroot/dqutils2/trunk..revision=3456
```

### 3.1 Generated checkout directory names

Prefix the provider reference value with `git..` or `svn..`. Use the same naming
function on all platforms. Replace each Windows-reserved filename character
(`< > : " / \ | ? *`), ASCII control character, and trailing dot or space with
`+`. Apply the replacement character by character, so `://` becomes `+++`.
Keep `@`, existing `+` characters, and the `..key=value` selector suffixes
where they are valid in a directory name.

```text
svn..svn+ssh+++homesvn+svnroot+dqutils2+trunk..revision=3456
git..git@github.com+nvitya+dq-lang.git..branch=b
git..https+++github.com+nvitya+dq-lang.git..branch=experimental
```

Verify that an existing checkout matches the provider reference before reusing
its path.

## 4. Provider and package manifests

### 4.1 Package catalog (`dq-catalog.json`)

A provider root used for catalog-based installation or linking must
contain `dq-catalog.json`. The catalog gives each package a name and a path
relative to that root. `.` means the provider root itself.

```json
{
    "packages": [
        {"name": "configfile", "path": "misc/configfile"},
        {"name": "i2c", "path": "i2c"}
    ]
}
```

Catalog names must be unique within the provider and valid DQ package names.
Package paths must stay within the provider root.

### 4.2 Package manifest (`dq-package.json`)

Each package directory must have a `dq-package.json` at its root. It describes
the package version and any declared package dependencies.

```json
{
    "version": "1.0",
    "dependencies": ["configfile"]
}
```

The catalog supplies the package name used by DQ imports. The package manifest
describes the version and dependencies, so `dq-package.json` has no `name` field.
The initial implementation installs the explicitly selected packages. Recursive
installation of package-level dependencies can be added later.

## 5. Installation, linking, and package selection

`install` takes exactly one `git=` or `svn=` provider reference, obtains a
compatible checkout, and registers packages in the selected root. `link` uses
`local=` to register packages from an existing provider. It can detect Git or
SVN working copies so linked checkouts can participate in VCS updates.

With a catalog, omitting `pkg=` selects all catalog entries. With `pkg=`, the
command selects only the named entries. Later installs can add registrations
from the same compatible checkout. A direct `link` can also point to a single
package directory containing `dq-package.json` and supply its package name
and optional registration suffix through `pkg=`.

```sh
dq-pkg install git=https://github.com/nvitya/dqutils.git
dq-pkg install pkg=configfile,i2c git=https://github.com/nvitya/dqutils.git
dq-pkg link local=/workvc/dqutils
dq-pkg link pkg=i2c local=/workvc/dqutils/i2c
```

`dq-pkg install pkg=i2c` is an error because it supplies no provider reference.

### 5.1 Package selectors and aliases

A package selector has the form `name[@suffix][(comparisons)]`. `name` is the
catalog name and must be a valid DQ package name. An optional suffix such as
`john` gives the registration link a distinct name in the package root.

```sh
dq-pkg install pkg=i2c@nvitya svn=svn+ssh://homesvn/svnroot/dqutils2/trunk
dq-pkg install "pkg=configfile(>=1.2, <1.5),i2c" git=https://github.com/nvitya/dqutils.git
```

The first command links the catalog's `i2c` directory as `i2c@nvitya`. A
project can select it with `pkgalias = 'i2c@nvitya'` and import it with
`use i2c`. The compiler uses `i2c.dq` as the entry module. See
[Compiler and platform integration](#11-compiler-and-platform-integration).

Commas outside parentheses separate packages. Commas inside parentheses
separate comparisons that must all match the version declared in
`dq-package.json`. The comparison operators are `=`, `<`, `<=`, `>`, and
`>=`. Compare dotted numeric components as integers and treat missing trailing
components as zero, so `1.2` compares equal to `1.2.0`. Version-policy extensions
such as prerelease versions can be specified later.

The second command requires `configfile` to be at least `1.2` and below `1.5`.
It also selects `i2c` without a version constraint. Quote the full `pkg=`
argument when using parentheses or spaces in a shell command.

### 5.2 Ownership and removal

Record whether a checkout existed before registration (`owned: false`) or was
created by `dq-pkg` (`owned: true`), including checkouts installed to an
explicit `codest`.

```sh
dq-pkg remove pkg=i2c
dq-pkg remove pkg=configfile@nvitya,i2c
```

`remove` selects registration names, including any `@suffix`, and removes
their links. Preserve checkouts and unregistered entries and report a
conflict if an existing entry belongs to a different provider.

An explicit checkout purge can be added later. It must protect external
checkouts, local changes, unpushed commits, and checkouts referenced by other
registrations or package roots.

## 6. Package database (`.pkgdb.json`)

The database belongs to the selected package root. It records that root's
configuration, the provider references and checkout locations, and the link
registrations. One possible representation follows.

```json
{
    "format_version": 1,
    "config": {
        "coroot": ".dqrepos"
    },
    "providers": {
        "dqutils": {
            "git": "https://github.com/nvitya/dqutils.git",
            "path": ".dqrepos/git..https+++github.com+nvitya+dqutils.git",
            "owned": true,
            "selection": "selected"
        }
    },
    "packages": {
        "configfile@nvitya": {
            "provider": "dqutils",
            "name": "configfile",
            "path": "misc/configfile"
        },
        "i2c": {
            "provider": "dqutils",
            "name": "i2c",
            "path": "i2c"
        }
    }
}
```

The top-level `packages` keys are registration names, including any `@suffix`.
Keep the catalog name in each record so updates can find the package again and
preserve the registration name. Record whether the registration selects all
packages from the provider or an explicit subset to guide catalog reconciliation
during an update.

Relative checkout paths are interpreted from the package root. Paths in
registration records are relative to the provider root. Live checkout status such
as the current commit, dirty state, or ahead/behind status comes from the VCS.

Write the database atomically where possible and serialize concurrent
modifications to a package root. Report link and database inconsistencies
and support repairing a missing link from its registration record.

## 7. Updating packages

```sh
dq-pkg update
dq-pkg update root=packages
dq-pkg update root=packages pkg=i2c
```

With `pkg=`, select the provider through a registration name such as `i2c@nvitya`.
Update each selected checkout once. Updating a checkout affects every
registered package it provides. Without `pkg=`, consider all providers in the
selected root.

- Update tracking Git branches with fast-forward-only operations and tracking
  SVN checkouts with `svn update`.
- Skip pinned and dirty checkouts during normal updates. Report missing
  checkouts, mismatched provider references, and unexpected branches.
- Reconcile registrations with the updated catalog. Preserve existing
  registration names and report conflicts. A registration that selects the
  full catalog may pick up newly cataloged packages.
- Report which checkouts were updated, unchanged, skipped, or failed.

Use the installed `git` and `svn` command-line utilities and their native
authentication. Pass argument arrays when invoking them. Keep credentials
out of manifests and the database.

## 8. Project dependencies (`dq-depfile.json`)

A project can commit a dependency file containing a `packages` array. Each
entry supplies `pkg` and exactly one of `git` or `svn`, with the same selector
and provider reference syntax used on the command line.

```json
{
    "packages": [
        {"pkg": "configfile(>=1.2, <1.5),i2c", "git": "https://github.com/nvitya/dqutils.git"},
        {"pkg": "configfile@nvitya", "git": "https://github.com/nvitya/dqutils.git"},
        {"pkg": "configfile@john(<3.5)", "git": "https://github.com/john/dqtools.git"},
        {"pkg": "coolstuff", "svn": "svn+ssh://homesvn/svnroot/coolstuff/trunk..revision=3"}
    ]
}
```

Package version comparisons check the selected checkout's package manifest.
A branch, tag, commit, or revision in the provider reference determines the VCS
selection. Keep machine-specific checkout paths in the package root's
configuration.

### 8.1 Installing declared dependencies

```sh
dq-pkg instdep
dq-pkg instdep depfile=another-depfile.json
dq-pkg instdep root=packages pkg=i2c depfile=dq-depfile.json
```

`instdep` reads `dq-depfile.json` from the current working directory by default.
`depfile=` selects a different file. The default destination is the global
package root, as for `install`. `root=packages` explicitly selects the local
root, where `instdep` checks for existing registrations and creates missing ones.

`pkg=` filters the file by registration name, including any `@suffix`. For
example, `pkg=configfile@john` selects John's variant. Selecting `i2c` uses
the first entry's provider and registers only `i2c`. Report a requested name
that is missing from the dependency file.

Process each selected provider in this order.

1. Check the destination root for matching registrations and a compatible
   checkout. Reuse an installation that satisfies the selected dependencies.
2. Reuse a compatible checkout, or download a checkout when needed.
3. If a matching tracking checkout needs a newer package version, try one
   normal update and recheck all selected packages it provides. A provider
   reference mismatch is a conflict. For a pinned checkout or an unsatisfied
   version after updating, report the version mismatch.
4. Validate the selected packages before adding missing registrations. Report
   missing packages, conflicts, and unsupported updates. Preserve existing
   incompatible registrations and local changes.

Repeated installs reuse satisfactory checkouts. `update` can be used to
refresh tracking checkouts explicitly.

## 9. Project-local package roots

A project can keep `dq-depfile.json` alongside its `.dqproj` file and add
this property to the project file.

```text
pkg_path = 'packages'
```

Run `dq-pkg instdep root=packages` from the project directory to install into
that root. The compiler already checks the last matching package root first.
When the project adds `packages/` after the global roots, the local
registrations take precedence. Packages absent locally can still be resolved
from the global roots. The project can commit `dq-depfile.json` and ignore the
generated `/packages/` directory.

Several package roots can link to one external development checkout. Updating
that checkout affects all of its registrations. A centralized checkout cache
and cross-root reference tracking can be deferred.

## 10. Command-line overview

The first argument is the command. Each following argument is a
`property=value` pair. Split the argument at its first `=` so provider
references and version comparisons can contain further equals signs.

| Command | Properties in addition to `root=` |
| --- | --- |
| `install` | One of `git=` or `svn=`. Optional `pkg=` and one of `coroot=` or `codest=`. |
| `link` | `local=` and optional `pkg=`. |
| `instdep` | Optional `depfile=` and `pkg=`. |
| `update` | Optional `pkg=` to select providers by registration names. |
| `remove` | `pkg=` with one or more registration names. |
| `info` | Optional `pkg=` to select registration names. Without it, show information for the selected root. |
| `config` | `coroot=` to set the default checkout parent. An empty value restores `.co`. |

Additional listing, provider status, dependency checking, and export commands
can use the same property syntax. The syntax for switching an existing
registration to a different provider or VCS selection remains open.

## 11. Compiler and platform integration

`dq-pkg` exposes packages through filesystem entries in the selected root.
Ordinary package lookup searches for the unsuffixed catalog name. To select a
suffixed registration, set `pkgalias` in the `.dqproj` file or pass
`--pkgalias=configfile@john` to the compiler.

```sh
dq-pkg instdep root=packages pkg=configfile@john
```

```ini
pkg_path = 'packages'
pkgalias = 'configfile@john'
```

```dq
use configfile
```

The compiler looks for `configfile@john` in the package roots using the usual
root precedence, with the last matching root taking priority. It binds the
package name `configfile` to that directory through the package mapping
mechanism. With the setup above, `use configfile` loads
`packages/configfile@john/configfile.dq`, and `use configfile/parser` loads
`packages/configfile@john/parser.dq`. The selection applies throughout the
build, including imports inside dependencies. `PackagePath('configfile')`
uses the same binding. Report a missing selected directory by its full
registration name, such as `configfile@john`.

Project `pkgalias` entries and command-line `--pkgalias` entries follow the
same precedence rules as `pkg` and `--pkg` mappings, respectively. Within
each level the last binding for a package name wins. An existing `pkg` mapping
can select the same variant if its directory is known.

```ini
pkg = 'configfile:packages/configfile@john'
```

The compiler continues to work offline with the selected package directory.

- On POSIX systems, use symbolic links.
- On Windows, consider directory junctions for local directory targets or
  symbolic links where permitted. Report unsupported linking configurations
  to preserve the live-checkout behavior.
- Keep package documentation such as `docs/` and `mkdocs.yml` accessible
  through the registration link.

## 12. Implementation priorities

The initial implementation covers package roots and checkout placement,
catalog and package manifests, provider references, suffixed registrations,
Git/SVN and local providers, and `instdep` with package version checks. It also
covers safe updates, non-destructive removal, and database consistency.
Selecting suffixed registrations through `pkgalias` requires compiler support.

Possible extensions include recursive package-level dependencies, portable
dependency export, explicit checkout purging, dependency locking, and a shared
package index hosted in an ordinary Git repository.

### 12.1 Optional dependency lock file

A later lock file, provisionally `dq-depfile.lock.json`, can record the exact
Git commits or SVN revisions and the selected package registrations. A locked
install must reproduce the recorded checkout state or report a failure.

Locking must account for Git submodules and SVN mixed revisions, switched
paths, and externals. Reject a dirty or otherwise unrecordable checkout.
The lock-file schema and its command-line properties remain open.

## 13. Open points

- Escaping a literal selector marker in a provider reference.
- Existing checkout detection for nested Git repositories and SVN
  working-copy subdirectories.
- Catalog reconciliation when a package disappears or is renamed, including
  preserving explicit removals from registrations that select the full catalog.
- Windows link behavior and the final registration database format.

The URLs, package names, revisions, and layouts in the examples are illustrative.
