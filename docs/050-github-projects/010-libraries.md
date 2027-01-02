# Libraries

Each repository below includes a package catalog for the
[DQ package manager](../030-compiler/055-package-manager.md). The package
name in a DQ program can differ from the repository name.

## dqutils

[dqutils](https://github.com/nvitya/dqutils) contains four packages you can
install individually.

| Package | Use it to |
| --- | --- |
| `configfile` | Read configuration files with `name = value` entries and `#` comments. |
| `i2c` | Read and write I²C devices through Linux's `/dev/i2c-*` interface. |
| `socketcan` | Send and receive CAN frames through Linux SocketCAN. |
| `vscope_data` | Load and save waveform files for [VScope](https://github.com/nvitya/vscope), an oscilloscope data viewer. |

You can install all these packages for your user account using the following command:
```bash
dq-pkg install git=https://github.com/nvitya/dqutils.git
```

`git` command must be available in your `PATH`.


To just install only the `configfile` pakcage supplying the `pkg=configfile` parameter:
```bash
dq-pkg install git=https://github.com/nvitya/dqutils.git pkg=configfile
```

You can then import the package with `use configfile`. The repository's
`configfile/examples/conftest.dq` shows how to load settings from a file.

## udo

[udo](https://github.com/nvitya/udo) implements Universal Device Objects (UDO),
a protocol for reading and writing device data. For example, an application
can read a parameter by its numeric index or write a new value to it.

The `udo` package is in `dq/udo` alongside implementations in other languages.
It includes code for sending and handling requests over UDP, a parameter
table, and a simple oscilloscope for sampling signals.

Install the DQ library with:
```bash
dq-pkg install git=https://github.com/nvitya/udo.git
```

## vihal-dq

[vihal-dq](https://github.com/nvitya/vihal-dq) provides the `vihal` hardware
abstraction library for DQ. It includes startup code and linker scripts for
ARM and RISC-V targets, along with modules for GPIO, clocks, UART, SPI,
I²C, and DMA.

For example, `use vihal/hwpins` imports the pin interface. See
[vihal-dq-tests](020-tools-and-applications.md#vihal-dq-tests) for examples
that pair these modules with board-specific pin assignments.

Install with
```bash
dq-pkg install git=https://github.com/nvitya/vihal-dq.git
```
