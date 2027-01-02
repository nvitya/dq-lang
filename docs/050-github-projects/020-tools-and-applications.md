# Tools and Applications

## dq-tools

[dq-tools](https://github.com/nvitya/dq-tools) contains two command-line
programs written in DQ for translating existing C and C++ code.

### Build dq-fromc and cmsis2dq

Install [DQ](../010-project/030-getting-started.md#install-dq) and Git.
With `dq-comp` and `git` on your `PATH`, clone the repository and compile
each tool from its [project file](../030-compiler/050-project-files.md).

```bash
git clone https://github.com/nvitya/dq-tools.git
cd dq-tools
dq-comp dq-fromc/dq-fromc.dqproj
dq-comp cmsis2dq/cmsis2dq.dqproj
```

Each command builds an executable in the corresponding tool's directory.
If you prefer Make, run `make -C dq-fromc` and `make -C cmsis2dq` in place
of the two `dq-comp` commands. Run the examples below from the `dq-tools`
repository root.

### Translate C or C++ with dq-fromc

`dq-fromc` translates C and C++ source or header files into DQ source.
To try it, save this function as `area.c`.

```c
int area(int width, int height) {
    return width * height;
}
```

Translate the file with the following command.

```bash
./dq-fromc/dq-fromc area.c -o area.dq
```

The generated `area.dq` contains the following function.

```dq
func area(width : int, height : int) -> int:
    return width * height
endfunc
```

Omit `-o area.dq` to print the translation to the terminal.

### Convert a device header with cmsis2dq

`cmsis2dq` converts microcontroller register definitions, constants, and
peripheral pointers from CMSIS device headers into DQ declarations.
Try it with the sample header included in the repository.

```bash
./cmsis2dq/cmsis2dq cmsis2dq/tests/registers.h -o registers.dq
```

Review the generated declarations before using them. The converter skips
some C constructs and does not evaluate conditional compilation directives.

## rk3506-pinmux

[rk3506-pinmux](https://github.com/nvitya/rk3506-pinmux) is a Linux
command-line utility for configuring which peripheral signal connects to a
pin on the Rockchip RK3506. You can select a signal by name, such as
`UART1_TX`, or specify an alternate function number. You can also configure
pull-up, pull-down, and drive strength.

The utility uses the [VIHAL pin interface](010-libraries.md#vihal-dq).
Its `dq-deps.json` shows how an application declares a dependency on a
library in another repository.

## vihal-dq-tests

[vihal-dq-tests](https://github.com/nvitya/vihal-dq-tests) contains test
programs for [vihal-dq](010-libraries.md#vihal-dq). Start with `blinkled`
to see how several boards share one program. Each board's
[project file](../030-compiler/050-project-files.md) selects the target
and board configuration, while `blinkled/src/blinkled.dq` initializes the
clock and pins and blinks the LEDs.

Other examples cover timer interrupts, UART communication with and without
DMA, and SPI flash memory.
