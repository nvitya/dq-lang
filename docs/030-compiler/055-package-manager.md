# Package Manager (`dq-pkg`)

Use `dq-pkg` to install DQ packages from Git or Subversion (SVN), or to link
an existing source directory. A **provider** is a repository or local directory
that supplies one or more packages. A **registration** is a link in a package
root and a record in that root's database. Packages from the same provider
share a checkout.

## Install a package

With `git` on your `PATH`, run these commands from your project directory:

```bash
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git pkg=configfile
dq-pkg list root=packages
```

Add the following line to a [project file](050-project-files.md#package-lookup)
in that directory so the compiler can find `use configfile`:

```ini
pkg_path = 'packages'
```

For a single source file, pass `--pkg_path=packages` to `dq-comp`. The compiler
reads the linked sources directly. Once installed, a package is available
offline. See [Package Search Path](040-compiler-usage-and-options.md#package-search-path)
for lookup order.

Omit `root=packages` to install into the default user root, which the compiler
searches automatically. It is `~/.dq/packages` on Linux and
`%USERPROFILE%\.dq\packages` on Windows. Use the same `root=` for subsequent
commands on a project-local installation.

## Commands

Run `dq-pkg help` for the command summary, `dq-pkg help update` for help with
one command, or `dq-pkg version` for the installed version. Each property is
one `key=value` argument. Quote the whole argument if it contains spaces.
Relative paths on the command line start at the current working directory.

| Command | What it does | `pkg=` selection |
| --- | --- | --- |
| `install git=URL` or `install svn=URL` | Download or reuse a provider and register its packages. | One catalog name, or omit for the entire catalog. |
| `link local=dir` | Register packages from an existing provider directory. | Comma-separated catalog names, or omit for the entire catalog. |
| `instdeps` (also `instdep`) | Install entries from a dependency file. | One package name, or omit for every entry. |
| `list` | Show package names, versions and provider IDs in this root. | Always lists the whole root. |
| `update` | Update each selected checkout once. | Comma-separated registration names, or omit for all providers. |
| `remove` | Unlink packages and clean up unused checkouts. | One or more comma-separated registration names, required. |

### Checkout locations and local development

`dq-pkg` creates the root and missing parent directories as needed. The first
command on a new root can warn that `.pkgdb.json` is missing. The first
successful registration creates it.

By default, downloads go under `.co/` in the selected root. The following
examples show **alternative** ways to install the same provider:

```bash
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git coroot=../repos
dq-pkg install root=packages git=https://github.com/nvitya/dqutils.git codest=../dqutils
```

- `coroot=` supplies a parent directory. The tool appends a directory name
  derived from the provider ID.
- `codest=` supplies the exact checkout directory and takes precedence over
  `coroot=`. Use it for a single provider.
- An existing destination must match the Git origin or SVN URL. Once a provider
  is registered, later installs from it reuse the recorded path.

For SVN, use the URL of the directory containing the catalog, for example
`dq-pkg install root=packages svn=https://svn.example.org/dqutils/trunk`.
Downloads use the installed `git` or `svn` program and its authentication
settings. New checkouts use the default Git branch or SVN HEAD. Version 0.7
rejects branch, tag, commit and revision selectors on installation.

If you already have a provider directory, link it directly:

```bash
dq-pkg link root=packages local=../dqutils pkg=configfile,i2c
```

Edits to those sources are immediately visible through the package links.
Linux uses symbolic links. Windows uses directory junctions for local targets
and symbolic links for network shares. Network links may require Developer
Mode or the symbolic-link privilege.
The compiler resolves imports through these links to the same package as
imports made from the original source directory.

## Install project dependencies

Commit a `dq-deps.json` file alongside the project. Give each package its own
entry with a unique `pkg` name and a `git` or `svn` URL. Repeat a provider URL
to select several packages from one checkout.

```json
{
  "packages": [
    {"pkg": "configfile", "git": "https://github.com/nvitya/dqutils.git"},
    {"pkg": "i2c", "git": "https://github.com/nvitya/dqutils.git"},
    {"pkg": "udo", "git": "https://github.com/nvitya/udo.git"}
  ]
}
```

From the directory containing the file, run:

```bash
dq-pkg instdeps root=packages
dq-pkg list root=packages
```

This example creates three links backed by two checkouts. To install only
`i2c` from a different file, use
`dq-pkg instdeps root=packages depfile=other.json pkg=i2c`.

A package already registered under the requested name is skipped. Use
`update` to refresh its checkout. To switch providers, remove the existing
registration first. Version 0.7 installs only explicit entries. It parses
parenthesized version requirements without enforcing them and does not
resolve transitive dependencies.

## Update providers

```bash
dq-pkg update root=packages pkg=configfile,i2c
dq-pkg update root=packages
```

The first command updates the shared `dqutils` checkout once. Selecting just
`configfile` also updates `i2c` because both links point into that checkout.
The second command considers every provider in the root. Unknown registration
names stop the command before any checkout changes.

Git updates are fast-forward only. Staged or unstaged changes to tracked
files cause the checkout to be skipped. Untracked files are allowed, but Git
refuses an update that would overwrite a non-ignored untracked file.
The current branch must track the
same-named branch on `origin`. Default-branch installs also check
`origin/HEAD`. SVN runs `svn update` with externals excluded. Locally linked
directories can participate if they contain `.git` or `.svn` at their root.

The command reports updated, unchanged, skipped or failed checkouts. It skips
local directories without version control, dirty SVN working copies, detached
Git checkouts and pinned providers. Missing checkouts, mismatched origins
and unexpected branches cause errors. After an update, the tool checks all
registrations for that checkout against its catalog. A moved or missing
package is reported as a conflict. The checkout may already have advanced
when this check fails.

## Remove packages

```bash
dq-pkg remove root=packages pkg=configfile
dq-pkg remove root=packages pkg=i2c,udo
```

With the dependency file above, the first command keeps the `dqutils`
checkout for `i2c`. The second removes the last registration for each
provider. The tool checks all requested names and existing links before
removal. It refuses to remove a directory or a link that points elsewhere.

**Removing the last package can delete its checkout.** The checkout must
have been created by `dq-pkg`, reside inside this package root, match the
recorded provider and have no remaining references in the root. Local
changes, including untracked or ignored files, and Git commits absent from
remote-tracking branches prevent cleanup. External checkouts, pre-existing
directories and locally linked sources are kept.

Cleanup checks the selected root only. If several roots share a development
checkout, keep it outside those roots and use `link` in each one.

## Publish a provider catalog

Place `dq-catalog.json` at the provider root. Each name identifies a DQ
package. The optional `path` is relative to that root, defaults to the package
name and can be `.` for a package at the root itself.

```json
{
  "packages": [
    {"name": "configfile"},
    {"name": "udo", "path": "dq/udo"}
  ]
}
```

Here the package directories are `configfile/` and `dq/udo/`. Put a
`dq-package.json` in each directory with the version displayed by `list`:

```json
{"version": "1.0"}
```

Follow the [module and package layout](../020-language/210-modules-and-packages.md)
for the source files. For example, `use udo` loads `dq/udo/udo.dq` through
the `udo` registration.

The generated `.pkgdb.json` records provider IDs, checkout paths, ownership
and the provider-relative path of each registration. Keep this machine-specific
database and the generated links together. For a project-local root, ignore
the generated `packages/` directory in version control and share `dq-deps.json`.
