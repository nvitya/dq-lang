# DQ Package Manager (`dq-pkg`)

## Scratchpad

```
dq-pkg install root=packages gitrepo=https://github.com/nvitya/dqutils.git coroot=/workvc/dqrepos
dq-pkg install root=packages gitrepo=https://github.com/nvitya/dqutils.git codest=/workvc/dqutils

# configuration variables for a package root:

dq-pkg config root=packages coroot=.dqrepos   # relative directory should be converted relative to package root or absolute path

dq-pkg config root=packages coroot=           # set back to default = .co, `.co` subdir in the packages

dq-pkg install pkg=i2c   # error, no source specified

dq-pkg link pkg=i2c local=/workvc/dqutils/i2c
dq-pkg link local=/workvc/dqutils
dq-pkg remove pkg=i2c
dq-pkg remove pkg=configfile,i2c

dq-pkg install gitrepo=https://github.com/nvitya/dq-lang.git..branch=experimental..option2=xyz
dq-pkg install gitrepo=git@github.com:nvitya/dq-lang.git
dq-pkg install svnrepo=svn+ssh://homesvn/svnroot/dqutils2/trunk..revision=3456

dq-pkg install pkg=i2c svnrepo=svn+ssh://homesvn/svnroot/dqutils2/trunk

dq-pkg update
dq-pkg update root=./packages  # changing to local root

dq-pkg update pkg=i2c  # updates the repository that contains i2c, if the repo contains more installed packages, then those will be updated too

dq-pkg info  # default root=~/.dq/packages
dq-pkg info root=../packages  # changing to local root
dq-pkg info pkg=i2c
```

The repo names should be converted into valid directory names with a re-usable function,
replacing invalid / problematic with `+`:

```
svn..svn+ssh+++homesvn+svnroot+dqutils2+trunk..revision=3456
git..git@github.com+nvitya+dq-lang.git..branch=b
git..https+++github.com+nvitya+dq-lang.git..branch=experimental
```

## 1. Purpose

`dq-pkg` is a serverless package management utility for the DQ programming language. It simplifies installation, registration, updating and reproduction of package environments across development computers and CI systems.

Packages are distributed through existing Git and SVN repositories. No dedicated package server, central registry or publishing infrastructure is required.

Design principles:

- Use Git and SVN for downloading and version management.
- Register packages using symbolic links (or suitable Windows equivalents).
- Allow existing checkouts and newly downloaded checkouts to be managed uniformly.
- Support repositories containing multiple DQ packages, such as `dqutils`.
- Use JSON for descriptors, requirements, databases and optional lock files.
- Keep package management independent of compilation. The compiler does not download or update packages.
- Keep the initial implementation simple; semantic version solving and automatic transitive dependency resolution are not required initially.

## 2. Managed package directory

Every `dq-pkg` operation works within one selected package directory. The default is the user's standard DQ package directory:

```text
~/.dq/packages/
```

The global command-line option `--pkg-dir <directory>` overrides this location for any command:

```sh
dq-pkg list
dq-pkg --pkg-dir /work/packages list
dq-pkg --pkg-dir .packages install
```

There are no separate global and project-local operating modes. The selected directory defines the complete package management environment.

### 2.1 Directory layout

```text
~/.dq/packages/
├── .checkouts/
│   ├── dqutils/
│   │   ├── .git/
│   │   ├── dq-repo.json
│   │   ├── collections/
│   │   └── serial/
│   └── dqgui/
│       ├── .git/
│       └── gui/
├── .pkgdb.json
├── collections -> .checkouts/dqutils/collections
├── serial      -> .checkouts/dqutils/serial
├── gui         -> .checkouts/dqgui/gui
└── mylib       -> /work/development/mylib
```

The package names in the examples are illustrative, not a description of the actual contents of `dqutils`.

| Entry | Purpose |
| --- | --- |
| `.checkouts/` | Default storage location for downloaded repositories |
| `.pkgdb.json` | Local repository and package registration database |
| `.pkgdb.lock` | Optional interprocess lock for database modifications |
| `.tmp/` | Optional temporary working directory for incomplete operations |
| Non-hidden entries | DQ packages, normally links but potentially ordinary files or directories |

All entries whose names begin with a dot are reserved for tooling and must not be interpreted as packages by package discovery or completion mechanisms.

Links to internal checkouts should use relative paths. Links to external checkouts should use absolute paths. This makes internally managed package directories relocatable.

No separate global configuration file or centralized checkout database is required for the initial implementation.

## 3. Repositories and packages

A repository is the distribution and versioning unit. A package is the compilation and import unit.

One repository may provide multiple DQ packages. It is downloaded and updated only once, regardless of the number of registered packages it provides.

A repository can also contain documentation, examples, tests and other files that are not packages.

### 3.1 Repository descriptor: `dq-repo.json`

A repository can declare its packages explicitly using a JSON descriptor in its root directory:

```json
{
    "name": "dqutils",
    "description": "DQ utility packages",
    "packages": {
        "collections": "collections",
        "serial": "serial"
    }
}
```

The keys in `packages` are DQ import names. The values are paths relative to the repository root. They may refer to package directories or single-file packages, including nested paths. A value of `"."` refers to the repository root.

For example, a single-package repository may declare:

```json
{
    "name": "dqgui",
    "packages": {
        "gui": "."
    }
}
```

The descriptor should be optional to preserve support for existing repositories and simple packages. When it is absent, allow explicit package registration rather than guessing which subdirectories are packages. The exact fallback command-line syntax is an implementation decision.

Package names and descriptor paths must be validated. Package names must be valid DQ import names, must not start with a dot and must not contain path separators. Relative package paths must not escape the repository root.

## 4. Checkout and registration operations

Three basic installation scenarios are supported:

| Operation | Source acquisition | Storage location |
| --- | --- | --- |
| `link` | Existing checkout or local source | User-specified |
| `install` | Download from Git or SVN | `<pkg-dir>/.checkouts/<repository>` |
| `install --path` | Download from Git or SVN | User-specified |

Examples (repository URLs are illustrative):

```sh
# Download to the default checkout directory
dq-pkg install https://github.com/nvitya/dqutils.git

# Download to a custom checkout directory
dq-pkg install https://github.com/nvitya/dqutils.git --path /work/dqutils

# Register an existing checkout
dq-pkg link /work/dqutils

# Register only selected packages from a repository
dq-pkg link /work/dqutils --packages collections,serial
```

All operations register packages by creating links in the selected package directory. After registration, the same update, status, version selection and removal operations are available regardless of how the checkout was acquired.

`dq-pkg link` should detect Git or SVN working copies and retrieve available repository information. Local directories or files without version control may also be registered; VCS-specific operations are unavailable for these sources.

A repository may be registered with all its declared packages or with an explicitly selected subset. Store this selection policy so an update can reconcile the registrations with the repository descriptor. Newly declared packages can be registered automatically for an all-packages selection, subject to conflict checks.

Never silently replace an existing package link or ordinary package file/directory belonging to another source.

### 4.1 Ownership and removal

There is no need for separate manual and managed update modes. However, the database should retain source ownership for safe deletion:

- `owned: false`: source existed before registration (`link`).
- `owned: true`: source was created by `dq-pkg` (`install`), including custom checkout locations.

Ordinary removal unregisters packages and removes their links, leaving the checkout intact.

An optional explicit purge operation may delete a package-manager-owned checkout only when it is safe to do so. Never delete an externally linked checkout, a checkout with local modifications or unpushed commits, or a checkout still referenced by another package. References from other managed directories cannot in general be detected; this makes automatic checkout deletion unsafe for externally shared checkouts. Purge can be deferred from the initial implementation.

## 5. Local database: `.pkgdb.json`

The database belongs to the selected package directory and records repositories, their update policies and the package registrations managed by `dq-pkg`.

Example:

```json
{
    "format_version": 1,
    "repositories": {
        "dqutils": {
            "vcs": "git",
            "url": "https://github.com/nvitya/dqutils.git",
            "path": ".checkouts/dqutils",
            "branch": "main",
            "owned": true,
            "packages": "*"
        },
        "mylib": {
            "vcs": "git",
            "url": "https://example.com/mylib.git",
            "path": "/work/development/mylib",
            "branch": "main",
            "owned": false,
            "packages": ["mylib"]
        }
    },
    "packages": {
        "collections": {
            "repo": "dqutils",
            "subdir": "collections"
        },
        "serial": {
            "repo": "dqutils",
            "subdir": "serial"
        },
        "mylib": {
            "repo": "mylib",
            "subdir": "."
        }
    }
}
```

Relative database paths are resolved relative to the selected package directory, not the current working directory. Internal checkout paths should be relative; external checkout paths should be absolute.

The repository-level `packages` field expresses the selection policy (`"*"` or an array of names). The top-level `packages` object records actual registrations. A repository update must reconcile the two consistently.

The `subdir` field represents a repository-relative package path and can also refer to a single file.

Do not persist transient VCS status information that can be obtained from the checkout, such as the current commit, dirty state or ahead/behind status. The intended branch, tag, commit or revision policy should be retained.

The database must be written atomically where possible, and concurrent modifying operations on the same package directory should be serialized. Failures must not silently leave invalid registrations; report inconsistencies and support repairing missing links from the database.

Unregistered regular files and directories in a package search directory remain usable by the compiler and must not be modified by `dq-pkg` without explicit registration.

## 6. Version selection and updates

Use native Git and SVN version selectors rather than implementing a semantic version resolver.

| VCS | Selector | Update policy |
| --- | --- | --- |
| Git | Default or named branch | Track branch |
| Git | Tag | Pinned |
| Git | Commit | Pinned |
| SVN | HEAD | Track latest revision |
| SVN | Revision | Pinned |
| Local | None | Not applicable |

Example commands:

```sh
dq-pkg install <git-url> --branch develop
dq-pkg install <git-url> --tag v1.2.0
dq-pkg install <git-url> --commit <commit-id>
dq-pkg install <svn-url> --revision 1705
dq-pkg update dqutils
dq-pkg update --all
```

Update rules:

- Update each selected repository only once, not once per package.
- Existing linked checkouts can be updated just like downloaded checkouts.
- Skip pinned repositories during normal updates.
- Check for local modifications and skip dirty working copies by default.
- Use fast-forward-only Git updates (`git pull --ff-only` or an equivalent explicit fetch and fast-forward operation) against the intended upstream.
- Use `svn update` for tracking SVN working copies.
- Never force-reset, discard modifications, switch branches unexpectedly, or overwrite an incompatible development checkout.
- Detect a missing checkout, mismatched source or unexpected branch and report it rather than silently changing the source.
- Reconcile package registrations with the repository descriptor after a successful update, without overwriting conflicting registrations.
- Report updated, unchanged, skipped and failed repositories separately.

Use the installed `git` and `svn` command-line utilities, rather than introducing additional VCS libraries. Authentication is handled by the native VCS tools. Do not store credentials in package descriptors, the local database or requirements files.

## 7. Project requirements: `dq-requirements.json`

A DQ project can declare its required repositories, versions and packages in a portable JSON file committed to the project's source repository.

```json
{
    "format_version": 1,
    "repositories": {
        "dqutils": {
            "vcs": "git",
            "url": "https://github.com/nvitya/dqutils.git",
            "branch": "main",
            "packages": "*"
        },
        "dqgui": {
            "vcs": "git",
            "url": "https://example.com/dqgui.git",
            "tag": "v1.2.0",
            "packages": ["gui"]
        },
        "machine": {
            "vcs": "svn",
            "url": "https://svn.example.com/machine/trunk",
            "revision": 1705,
            "packages": "*"
        }
    }
}
```

The requirements file does not normally contain machine-specific checkout paths or ownership information.

### 7.1 Installing requirements

```sh
# Read dq-requirements.json from the current directory
dq-pkg install

# Use an explicitly specified requirements file
dq-pkg install -r dq-requirements.json

# Install into an independent package directory
dq-pkg --pkg-dir .packages install
```

For each requirement, `dq-pkg` should:

1. Read and validate the requirements.
2. Look for an existing compatible repository registration in the selected package directory.
3. Reuse its checkout if the source and version requirements are satisfied, regardless of ownership or storage location.
4. Download missing repositories into `.checkouts/` by default.
5. Read the repository descriptor and register the requested packages.
6. Report incompatible versions, source mismatches, missing packages and package name conflicts without silently modifying incompatible existing checkouts.

Repeated installations should be idempotent. Installing requirements should not update already satisfactory tracking checkouts just because a newer revision is available; updating is an explicit operation.

The initial implementation needs only explicitly declared requirements. Automatic discovery or recursive installation of transitive dependencies can be added later.

## 8. Independent project environments

The `--pkg-dir` option allows different projects to have independent package versions without additional environment-management machinery.

```text
project-a/
├── dq-requirements.json
├── .packages/
│   ├── .pkgdb.json
│   ├── .checkouts/dqutils/     # version A
│   └── serial -> .checkouts/dqutils/serial
└── ...

project-b/
├── dq-requirements.json
├── .packages/
│   ├── .pkgdb.json
│   ├── .checkouts/dqutils/     # version B
│   └── serial -> .checkouts/dqutils/serial
└── ...
```

Typical setup and compilation:

```sh
git clone <project-url>
cd project-a
dq-pkg --pkg-dir .packages install
dq-comp --pkg-path .packages ...
```

Add the generated environment to `.gitignore`:

```gitignore
/.packages/
```

Commit the requirements file and, if used, the requirements lock file.

The compiler's existing `--pkg-path` option can select the project package directory. To avoid selecting a conflicting global package, the explicit project package path must take precedence over user-global packages. Strict isolation from undeclared global packages is a separate compiler search-path concern; it may require a compiler option if the existing mechanism always searches global directories.

### 8.1 Shared external checkouts

Multiple independent package directories may link to the same external development checkout:

```text
/work/project-a/.packages/serial -> /work/dqutils/serial
/work/project-b/.packages/serial -> /work/dqutils/serial
~/.dq/packages/serial            -> /work/dqutils/serial
```

Updating a shared checkout affects every environment referencing it. No centralized checkout cache, cross-environment reference counting or cross-environment locking is required initially. Users must account for shared checkout changes and avoid concurrent modifying operations on the same shared checkout.

## 9. Optional requirements lock file

For reproducible installations, introduce `dq-requirements.lock.json` as a later extension. The requirements file describes the desired version policy; the lock file records the exact resolved source state and package selection.

```json
{
    "format_version": 1,
    "repositories": {
        "dqutils": {
            "vcs": "git",
            "url": "https://github.com/nvitya/dqutils.git",
            "commit": "a13bf92705c1428dd614e234fac673a58c0a217e",
            "packages": ["collections", "serial"]
        }
    }
}
```

For SVN use the exact revision. If mixed-revision working copies, switched paths or externals are present, reject locking unless their exact state is also recorded and reproducible. Similarly, Git submodules must be restored to the recorded commits, and dirty checkouts or other non-reproducible local source changes must not be accepted for locking.

Proposed operations:

```sh
dq-pkg lock
dq-pkg install --locked
dq-pkg update
```

A locked installation must require a valid lock file consistent with the requirements and reproduce its exact revisions, or fail explicitly. Normal installation should honor a valid lock file if one exists. Updating project requirements may regenerate the lock after a successful update.

Locking provides source-version reproducibility; it does not by itself guarantee bit-identical builds or remote availability of recorded revisions.

## 10. Command-line overview

The following is a proposed initial CLI. Exact option parsing and unambiguous selection of repositories versus individual packages can be finalized during implementation.

| Command | Operation |
| --- | --- |
| `dq-pkg install <url>` | Download a repository and register packages |
| `dq-pkg install <url> --path <path>` | Download to a custom checkout location |
| `dq-pkg link <path>` | Register an existing checkout or local source |
| `dq-pkg install` | Install project requirements |
| `dq-pkg install -r <file>` | Install requirements from a specified JSON file |
| `dq-pkg update <repo>` | Update a registered repository |
| `dq-pkg update --all` | Update all registered repositories in the selected directory |
| `dq-pkg update` | Update the current project's requirements |
| `dq-pkg list` | List registered packages |
| `dq-pkg repos` | List registered repositories |
| `dq-pkg info <name>` | Display detailed registration information |
| `dq-pkg status` | Check checkout and registration status |
| `dq-pkg check` | Verify project requirements without modifying sources |
| `dq-pkg remove <name>` | Remove registration and associated links, not source files |
| `dq-pkg export` | Generate a portable requirements file from registrations |
| `dq-pkg lock` | Generate an exact source-version lock file (later) |

Global option:

```text
--pkg-dir <directory>     Default: ~/.dq/packages
```

Repository installation and linking options:

```text
--path <directory>        Custom checkout destination (install)
--packages <a,b,...>      Select a subset of declared packages
--branch <name>           Git tracking branch
--tag <name>              Pinned Git tag
--commit <id>             Pinned Git commit
--revision <number>       Pinned SVN revision
```

A repository installed with a subset can later have other packages registered without another checkout. The command syntax for modifying package selections and for explicitly changing version policy remains open.

## 11. Compiler and platform integration

The DQ compiler continues to resolve packages through its existing package search paths. It does not need to understand `.pkgdb.json`, `dq-repo.json`, requirements or VCS metadata.

The compiler and related discovery tooling must ignore reserved hidden entries in package directories. Project-specific package search precedence should be verified before relying on independent environments.

- Linux and other POSIX systems: use symbolic links.
- Windows: consider directory junctions for local directory targets or symbolic links where permitted. Single-file packages and paths not supported by junctions need separate handling. Report unsupported linking configurations rather than silently copying sources, which would break live-checkout semantics.
- The compiler should remain usable with ordinary, unmanaged package directories and work offline.
- Invoke VCS commands with argument arrays and validate paths; do not interpolate repository URLs or paths into shell commands.

## 12. Documentation

Preserve the existing DQ package documentation convention where applicable: a package may contain a `docs/` directory and a `mkdocs.yml` file at its root. Package registration should expose these files unchanged alongside package sources. Aggregation of package documentation into the main DQ documentation is independent of the package manager and is not specified here.

## 13. Implementation priorities

### Initial implementation

- Managed package directory selection and `.checkouts/` storage.
- JSON database and repository descriptor.
- Git and SVN installation, linking of existing checkouts, and local sources.
- Multiple packages per repository, including selected package subsets.
- Safe updates, version selectors, status, listing and non-destructive removal.
- JSON project requirements installation and checkout reuse.
- Conflict detection, database consistency and basic recovery.
- Project-local environments through `--pkg-dir` and existing compiler package paths.

### Subsequent extensions

- Requirements locking and reproducible installation.
- Exporting portable requirements and richer diagnostics.
- Explicit checkout purging with safe ownership and reference checks.
- Optional package-level dependency declarations and transitive resolution.
- Optional repository catalogue hosted in an ordinary Git repository; no dedicated server required.

## 14. Decisions and open points

The agreed architecture is a serverless tool using JSON, Git/SVN checkouts and package links, with one selectable managed directory and `.checkouts/` as the proposed default checkout location. Existing and newly downloaded checkouts are handled uniformly, and `dqutils` motivates first-class multi-package repositories.

The precise JSON field names, descriptor fallback rules, CLI command syntax, ownership flag, locking and purge behavior in this document are design proposals rather than a finalized compatibility contract. The following points should be finalized before implementation or before declaring the formats stable:

- Actual `dqutils` descriptor contents and the registration syntax for descriptor-less repositories.
- Repository identifier collisions, explicit version switching and package versus repository removal syntax.
- Reliable Git/SVN detection for existing checkouts, particularly nested repositories and SVN working-copy subdirectories.
- Reconciliation rules when packages disappear or are renamed in a repository descriptor.
- Windows directory and single-file linking behavior.
- Compiler search-path precedence and optional strict isolation from global packages.
- Exact lock-file schema and validation, if implemented.

The example repository URLs, package names, revisions and directory layouts are illustrative and have not been verified against the actual repositories or current compiler implementation.
