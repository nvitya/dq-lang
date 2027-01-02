# Linux Development Environment

To build DQ applications on Linux, install the system linker tools and
download the DQ release for your CPU. The commands below use Ubuntu 26.04.
Package names and installation commands may differ on other distributions.

## Install the LLVM Tools

DQ v1.0.0 uses LLVM 21. To link a program, `dq-comp` calls the Clang C++
driver (`clang++`), which runs the LLD linker. Install
[Clang 21](https://packages.ubuntu.com/resolute/clang-21),
[LLD 21](https://packages.ubuntu.com/resolute/lld-21), and the native
development libraries on Ubuntu with these commands.

```bash
sudo apt update
sudo apt install clang-21 lld-21 g++ libc6-dev libbacktrace-dev
```

On **ARM64**, the DQ tools also need libc++ 21 or newer and its runtime
dependencies. On Ubuntu 26.04, install them with the following command.

```bash
sudo apt install libc++1 libc++abi1 libatomic1
```

If your Debian or Ubuntu release lacks the required Clang and LLD versions,
check the [LLVM APT repository](https://apt.llvm.org/) for packages for your
distribution. Match the LLVM major version used to build DQ, especially when
using link-time optimization (LTO).

Check both tools and select the Clang driver for this shell.

```bash
clang++-21 --version
ld.lld-21 --version
export DQ_LINKER_DRIVER=clang++-21
```

Both commands should report version 21. To keep this driver selection in
future Bash sessions, add the `export DQ_LINKER_DRIVER=clang++-21` line to
`~/.bashrc`.

## Download and Extract DQ

Run `uname -m` to identify your CPU, then download the matching archive from
the [DQ releases page](https://github.com/nvitya/dq-lang/releases).

| `uname -m` | Linux archive |
| --- | --- |
| `x86_64` | `dq-VERSION-x86_64-linux.tar.gz` |
| `aarch64` | `dq-VERSION-arm64-linux.tar.gz` |

For example, to extract v1.0.0 on x86_64, run the following commands in your
download directory. Substitute the version and architecture in your filename.

```bash
tar -xzf dq-1.0.0-x86_64-linux.tar.gz
cd dq-1.0.0-x86_64-linux
```

Keep the extracted directories together. The compiler finds the standard
packages relative to its executable.

## Set Up the Shell Environment

Choose one of the following options from the extracted directory.

### Install System-Wide (recommended)

```bash
sudo ./install.sh
```

The installer uses `/usr/local/lib/dq` and creates command symlinks in
`/usr/local/bin`. Both installation options leave the examples and the VS Code
extension in the extracted directory.

### Install for Your User

```bash
./install.sh --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
```

The installer places the tools and supporting files under `~/.local/lib/dq`
and creates command symlinks in `~/.local/bin`. Add the `export PATH` line
to `~/.bashrc` if that directory is missing from your usual search path.


### Run from the Extracted Directory

To try DQ without installing it, add the extracted `bin` directory to the
current shell's search path.

```bash
export PATH="$PWD/bin:$PATH"
```

## Verify the Installation

From the extracted directory, check the compiler version. Then run an
example to verify that compilation and linking work.

```bash
dq-comp --version
dq-run examples/basic/test1.dq
```

The example prints `DQ Test 1` followed by the numbers 1 through 10.

## Set Up Visual Studio Code

Install [Visual Studio Code](https://code.visualstudio.com/download), then
install the DQ extension shipped in the compiler archive:

1. Open the Command Palette with `Ctrl+Shift+P`.
2. Run **Extensions: Install from VSIX...**.
3. Select the `dq-syntax-*.vsix` file in the archive's `VSCode` directory.
4. Reload the VS Code window if prompted.

The extension also installs the **dq-syntax-dark** color theme. To use it,
press `Ctrl+K` followed by `Ctrl+T`, select **dq-syntax-dark**, and press
`Enter`.

Open the extracted package's `examples` directory with **File > Open Folder**,
then open `langdemo.dq`. It should appear with DQ syntax highlighting. Click
the play button in the editor title bar or run **DQ: Run Current File** from
the Command Palette.

The extension runs the current file through `dq-run` with debugging options
`-g -O0`. It also starts `dq-comp` as a language server to provide compiler
diagnostics and document symbols. Both commands must be available to VS Code.

If you set `PATH` or `DQ_LINKER_DRIVER` in a terminal, close all VS Code
windows and run `code .` from that terminal so the editor inherits both
settings.

For a portable installation that is not on `PATH`, you can set explicit tool
paths in VS Code's `settings.json`:

```json
{
    "dq.languageServerPath": "/home/yourname/dq/bin/dq-comp",
    "dq.runPath": "/home/yourname/dq/bin/dq-run"
}
```

Replace these example paths with your actual installation paths. See
[VSCode Setup and Debugging](080-vscode-setup-and-debugging.md) for the chapter
dedicated to editor and debugger configuration.

## Add External Libraries

Some DQ packages call external C libraries. Install the development package
for each library you use so the linker can find it. For example, on Ubuntu:

```bash
sudo apt install libsqlite3-dev
```

For the MySQL client library:

```bash
sudo apt install libmysqlclient-dev
```

These are optional dependencies for applications that use the corresponding
database packages. A database server is a separate installation.

## Troubleshooting

### The Shell Cannot Find `dq-comp`

Check which command the shell finds:

```bash
command -v dq-comp
```

If the command prints nothing, add the directory containing `dq-comp` to
`PATH`. If multiple versions are installed, check that the reported path
is the version you intend to use.

### Linking Fails

Check the [LLVM tools](#install-the-llvm-tools) in the same terminal where
you run DQ. If you have multiple Clang versions installed, try selecting
the driver for a single build.

```bash
DQ_LINKER_DRIVER=clang++-21 dq-run examples/basic/test1.dq
```

An error such as `unable to find library -lsqlite3` means the linker cannot
find the requested library. Install its development package. If the problem
only occurs in VS Code, check that the editor inherited the same environment
as the working terminal.

## Next Steps

Return to [Getting Started](../010-project/030-getting-started.md) to write and
run your first program.

Building the DQ compiler itself requires additional C++ and LLVM development
packages. That workflow belongs in
[Building the Compiler from Source](../090-appendices/020-building-the-compiler-from-source.md).
