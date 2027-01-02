# DQ-lang Project Introduction

DQ is a **human-friendly**, **general-purpose**, staticaly typed programming language that compiles directly to native machine code.

**Human-friendly**, because DQ syntax and library interfaces are designed to make program source code easy to read and write for people.

**General-purpose**, because it is intended to cover many use cases, including scripts and tools, server applications, embedded firmwares for microcontrollers, GUI applications, and games.

The DQ-lang Project is being developed to offer a serious alternative to Python and C++. The DQ language mostly uses established concepts from other programming languages. Its syntax combines elements of Pascal, Python, and C/C++. The name reflects these influences: D is the letter after C, and Q is the letter after P.

DQ source files (.dq files) are translated into directly executable machine code, so DQ applications run very fast, matching the speed of programs written in C++ or Rust. For machine code generation, the DQ compiler uses the well-tested LLVM framework, which also supports different architectures and targets, such as x86, ARM32, ARM64, ARM Cortex-M, RISC-V, and WebAssembly (WASM). The DQ compiler allows you to create applications for Windows, Linux, and bare-metal targets, including through cross-compilation.

## DQ Language Self-Introduction

```dq
use print

func *Main():
    PrintLn('DQ Short Introduction')

    if 3 / 2 == 1.5  and 3 div 2 == 1  and uint32(3) - uint32(5) < 0:
        PrintLn('DQ is human friendly.')
    endif

    var sarr : [5] int = [2, 3, 5, 7, 11]
    Print('Static array:')
    for i : int = 0 count sarr.length:
        Print(' {}', [sarr[i]])
    endfor
    PrintLn()

    var darr : [*] float = [2, 3.14, 7 / 3]
    darr.Append(13 / 2)
    darr.PopFirst()
    Print('Dynamic array:')
    for f :? in darr:
        Print(' {}', [f])
    endfor
    PrintLn()

    var ds : str = 'This is a'
    ds.Add(' dynamic string.')
    var dpos : int = ds.IndexOf('dynamic')
    ds.Insert(dpos, 'heap allocated ')
    PrintLn(ds)

    PrintLn('String slicing: ds[2:6]="{}", ds[$end-5:]="{}"',
        [ds[2:6], ds[$end-5:]] )

    var x : int = 7
    PrintLn('original x = {}', [x])
    var xptr : ^int = %x   // %x = address of x
    ref xref = x
    xref = 42
    if xptr^ == x  and xref == x:
        PrintLn('Supports pointers and references. x = {}', [x])
    endif

    PrintLn('DQ has many more features. See further examples.');
endfunc
```
Source: [https://github.com/nvitya/dq-lang/blob/main/examples/dq_intro_1.dq](https://github.com/nvitya/dq-lang/blob/main/examples/dq_intro_1.dq)

This example covers only a small subset of the capabilities of the DQ language. One very important feature is support for **objects with inheritance and virtual functions**. For a quick example, see [A Short Object Demo](../020-language/150-objects-and-properties.md#a-short-object-demo) in the [Objects and Properties](../020-language/150-objects-and-properties.md) chapter.

For a more complete list of features, read [Features and Goals](../010-project/020-features-and-goals.md).

For a complete description of the DQ language, see the [DQ Language Reference](../020-language/index.md).

## Getting Started

To get the DQ compiler and start experimenting with the language, follow the instructions on the
[Getting Started](030-getting-started.md) page.

## Project State

The DQ compiler reached **v1.0.0** on January 1, 2027. By then, several complex, real-world applications written entirely in DQ were running successfully, and the [DQ Language Reference](../020-language/index.md) was complete.

The compiler uses LLVM to generate machine code. On Windows and Linux, DQ programs use the standard C library for low-level system functions. We run an extensive compiler test suite after every change.

We encourage you to build applications and tools with DQ. **We do not yet recommend DQ for critical applications** because field testing is still limited.

The [standard packages](../040-packages/index.md) provide interfaces for files, JSON, asynchronous sockets, HTTP servers, databases, and threading. Library coverage is still limited. If a package you need is missing, you can [call C library functions from DQ](../020-language/220-c-interoperability.md) and share the bindings as a DQ module. Contributions to the standard packages are welcome.

## AI Assistance

I designed the DQ language and much of the DQ compiler’s initial architecture by hand, with only minor AI assistance.

I couldn't have turned my language design into a working DQ compiler without AI assistance. AI helped me fill gaps in my knowledge of compiler design and implemented the necessary LLVM API calls.

I now develop dq-comp primarily using AI agents. I review all generated code and make adjustments where needed. This approach helps me write more reliable code and fix bugs faster.

The compiler architecture may not be perfect, but I consider it a solid foundation. I have already refactored several parts of the compiler to improve maintainability. Comprehensive testing helps detect bugs and keeps the compiler stable.

## Project Page

The DQ-lang project is available on GitHub at:

[github.com/nvitya/dq-lang](https://github.com/nvitya/dq-lang)

## Discussions

For questions, feedback, language-design discussions, examples, and general conversation about the DQ programming language and compiler, you can use the discussion page on GitHub:

[**https://github.com/nvitya/dq-lang/discussions**](https://github.com/nvitya/dq-lang/discussions)

You can also use the DQ community subreddit:

[**https://www.reddit.com/r/dqlang/**](https://www.reddit.com/r/dqlang/)


For confirmed bugs and concrete feature requests, please use the [GitHub issue tracker](https://github.com/nvitya/dq-lang/issues).


## Supporting the DQ-lang Project

**Please support the DQ-lang project by trying it out, writing and sharing DQ applications, and giving feedback!**

## Further Reading

 * [Language Reference](../020-language/index.md)
 * [Compiler and Tools](../030-compiler/index.md)
 * [Standard Packages](../040-packages/index.md)
 * [DQ Projects on GitHub](../050-github-projects/index.md)
