# `varargs` and `anyvalue`

Sometimes it is useful to write a function that can accept a variable number
of arguments of different types. A typical example for this is the text formatting
functions. The `varargs` type provides a simple and efficient way to implement this.

The `anyvalue` type allows you to store values of different types in the same
variable. The type of the stored value can change at runtime. This feature
is very useful for database handling.

## `varargs`

The text formatting version of `PrintLn` takes two parameters.

```text
PrintLn(fmt : strslice, args : varargs)
```

The first parameter is the format string. The second is the list of values
to insert into the string. Let's print a row number, a customer's name and
their account balance.

```dq
use print

func *Main():
    var rownum   : int = 1
    var name     : str = "Amy"
    var balance  : float = 3.14
    PrintLn('{}. name: "{}", balance: {}', [rownum, name, balance])
endfunc
```

This prints `1. name: "Amy", balance: 3.14`. The brackets group `rownum`, `name` and `balance`
together so you can pass all three values as the second argument to `PrintLn`.

### `varargs` argument rules

- For one value, the brackets are optional.
- For several values, put them all in one pair of brackets.
- Use `[]` for an empty list. With `PrintLn` you can also write `PrintLn("Done")`.
- You can use expressions in the list elements

```dq
use print

func *Main():
    var rownum   : int = 1
    var name     : str = "Amy"
    var balance  : float = 3.14

    PrintLn("Name: {}", name)                        // Name: Amy
    PrintLn("Balance: {}", [balance])                // Balance: 3.14
    PrintLn("{}: {}", [rownum, name])                // 1: Amy
    PrintLn("Next row: {}", rownum + 1)              // Next row: 2
    PrintLn("Balance: {:.2f}", balance + 1)          // Balance: 4.14
    PrintLn("Done", [])                              // Done
endfunc
```

See [Text Formatting](100-text-formatting.md) for more examples, including
how to set the width and precision of a number.

### How the Compiler Prepares a `varargs` List

The `varargs` argument consists of two pointers:

* pointer to the value-list, where every value presented as one or two pointer-sized element
* pointer to the type descriptor list, which is created in compile time. The first byte is the
  value count, the next bytes describe the data types of the elements in the value-list


Imagine printing rows in a loop. The row number, name and balance
change with each row, but the list `[rownum, name, balance]` always contains
three values in the same order.

| | First value | Second value | Third value |
| --- | --- | --- | --- |
| Known at compile time | Integer | Text | Floating-point number |
| First row | `1` | `"Amy"` | `3.14` |
| Second row | `2` | `"Ben"` | `12.50` |

On each pass through the loop it
places the current values in the space reserved on the stack. For `name`,
it passes the address and length of the text, so even a long name requires
no copy of the characters. If all the arguments are constants, the compiler
can store the entire list with the program's constant data.

### Forwarding Arguments

It is possible to pass on the whole `varargs` argument to other functions same way
as other argument types.

For example here is a `Log` function that adds a prefix to a message then leaves all formatting to
`PrintLn`. Pass the parameter directly as `args` not `[args]`.

```dq
use print

func Log(level : rostr, fmt : strslice, args : varargs):
    Print("[{}] ", level)
    PrintLn(fmt, args)
endfunc

func *Main():
    Log("info", "Connected", [])
    Log("info", "User: {}", "Amy")
    Log("warning", "Only {} of {} rows loaded", [8, 10])
endfunc
```

```text
[info] Connected
[info] User: Amy
[warning] Only 8 of 10 rows loaded
```

`Log` passes the original list on to `PrintLn` without copying the values.

### Reading Arguments Manually

Use `OVarArgReader` to read the arguments one at a time. In this example,
each name is followed by a value. The function prints the name, the type
of the value and the value itself.

```dq
use print

func PrintPairs(args : varargs):
    var reader <- OVarArgReader(args)
    var name : strslice
    var number : int
    var flag : bool

    while reader.TryText(name) and reader.Next():
        if reader.TrySint(number):
            PrintLn("{}: int({})", [name, number])
        elif reader.TryBool(flag):
            PrintLn("{}: bool({})", [name, flag])
        else:
            PrintLn("{}: <unsupported>", name)
        endif
        reader.Next()
    endwhile
endfunc

func *Main():
    var count : int = 3
    PrintPairs(["count", count, "active", false])
endfunc
```

```text
count: int(3)
active: bool(false)
```

The reader starts on the first name. `TryText(name)` reads it and the first
`Next()` moves to its value. The `Try...` methods leave the reader in place,
so if `TrySint` fails, `TryBool` can test the same value. The second `Next()`
moves to the next name.

The loop stops if it cannot read a name or if the last name has no value.
Use `TryUint` to handle unsigned integers as well.

**In this example, preparing, reading and formatting the arguments require no heap allocation.**

### Comparison with C's `printf`

These two calls print the same line.

```c
printf("%d. name: \"%s\", balance: %.2f\n", 1, "Amy", 3.14);
```

```dq
PrintLn('{}. name: "{}", balance: {:.2f}', [1, "Amy", 3.14])
```

C's `printf` uses `%d`, `%s` and `%.2f` to decide how to read the three
arguments. The caller must supply the matching types in the correct order.

DQ's `PrintLn` already knows the types from the `varargs` list. You can use
`{}` for all three values, as in the first example. Use `{:.2f}` when you
want to show exactly two digits after the decimal point. `PrintLn` also
adds the newline for you.

What happens if you accidentally swap the first two values and leave the
format string unchanged?

```c
printf("%d. name: \"%s\", balance: %.2f\n", "Amy", 1, 3.14); // Incorrect!
```

In C, the argument types no longer match `%d` and `%s`. This causes undefined
behavior. The program can crash because `printf` may try to read a string
from address `1`.

```dq
PrintLn('{}. name: "{}", balance: {:.2f}', ["Amy", 1, 3.14])
```

In DQ, both `{}` placeholders use the type of the value they receive.
Swapping the values simply swaps their positions in the output.

```text
Amy. name: "1", balance: 3.14
```

In C, forwarding "varargs" to a formatter requires to create a `va_list` and call
another function that works with `va_list` such as `vprintf`.

## `anyvalue`

A `str` variable can hold the text `"42"`, but assigning the integer `42` to
it is a compile-time error. An `anyvalue` variable can hold any skalar value,
each assignment can change the type of the stored value at runtime:

```dq
var value : anyvalue = "42"  // initialized as text (embstr)
value = 42                   // changed to unsigned integer (uint)
value = 3.14                 // changed to floating-point number (float64)
value = true                 // changed to boolean (bool)
```

### Reading Database Fields

When you know a field's type, you can read it directly with a method such as
`rows.GetInt("id", -1)`. A database viewer, however, may have to display any
column the user selects. `ODbRows.GetValue` returns an `anyvalue` so the same
function can handle several kinds of fields.

This example builds a row in memory using the `db` package. (It needs no
database connection.)

```dq
use db
use print

func ShowField(rows : ODbRows, field : rostr):
    var value : anyvalue = rows.GetValue(field)
    if value.IsNull():
        PrintLn("{}: <missing>", field)
    elif value.IsInt():
        PrintLn("{}: {}", [field, value.AsInt(0)])
    elif value.IsText():
        PrintLn("{}: {}", [field, value.AsText("")])
    elif value.IsBool():
        PrintLn("{}: {}", [field, value.AsBool(false)])
    else:
        PrintLn("{}: <unsupported>", field)
    endif
endfunc

func *Main():
    var rows <- ODbRows()
    rows.AddField("id", ftInt)
    rows.AddField("name", ftText)
    rows.AddField("active", ftBool)
    rows.AddRow()

    rows.SetValue("id", 42)
    rows.SetValue("name", "Amy")
    rows.SetValue("active", false)
    ShowField(rows, "id")
    ShowField(rows, "name")
    ShowField(rows, "active")

    rows.SetNull("active")
    ShowField(rows, "active")
endfunc
```

```text
id: 42
name: Amy
active: false
active: <missing>
```

`SetValue` takes an `anyvalue` parameter. DQ converts the second argument to an
`anyvalue` automatically. The field still has a declared type. For example,
`rows.SetValue("id", "42")` raises `EDbFieldType` because `"42"` is text.
Use `rows.SetNull("active")` to clear the field.

### Checking and Reading a Value

An `Is...` method tests the stored kind. An `As...` method reads the value
and takes a default to return if the conversion is unavailable. Pass the
result of the accessor to a formatter. A `varargs` list cannot contain an
`anyvalue` directly.

In the example, `value.AsBool(false)` alone would give the same result for a
stored `false` and a missing value. Checking `IsNull()` first preserves the
distinction. Null also differs from zero, empty text, and a nil pointer.

```dq
var value : anyvalue = 42
var number : float = value.AsFloat(0) // 42
value = "42"
var id : int = value.AsInt(-1)        // -1
value.SetNull()
var missing : bool = value.IsNull()   // true
```

Some accessors accept related kinds. For example, `AsFloat` accepts integers,
but `AsInt` does not parse text. Calling `SetNull()` on the local copy returned
by `GetValue` changes only that copy. To update the row, call a method on
`rows`.

### Supported Values

An `anyvalue` can hold integers, floating-point numbers, booleans, characters,
text, pointers and null. To store several values, use an array of `anyvalue`.
Objects, structures, function references and arrays cannot be
stored in an `anyvalue`.

### `anyvalue` Methods

Use this table to choose a check or accessor. `def` means the default value
to return when the requested conversion is unavailable.

| Method | Meaning |
| --- | --- |
| `IsNull()` / `SetNull()` | test or set the null value |
| `IsNumber()` | true for integer or floating point values |
| `IsInt()` / `IsSInt()` / `IsUint()` | test integer kind |
| `AsInt(def)` / `AsUint(def)` | convert integer, float, or character code, otherwise return default |
| `IsChar()` / `AsChar(def)` / `SetChar(value)` | test, read, or set a byte character |
| `IsWChar()` / `AsWChar(def)` / `SetWChar(value)` | test, read, or set a Unicode character; setter also accepts `char16` |
| `IsBool()` / `AsBool(def)` | test/read boolean |
| `IsPointer()` / `AsPointer(def)` | test/read pointer |
| `IsFloat()` / `IsFloat32()` / `IsFloat64()` | test floating point kind |
| `AsFloat(def)` / `AsFloat32(def)` / `AsFloat64(def)` | convert float or integer |
| `IsText()` | true for `str`, `rostr`, `strslice`, or `embstr` values |
| `IsStr()` | true only for dynamic `str` |
| `AsStr(def)` | return a dynamic string |
| `AsText(def)` | return a text view-style value |

`AsStrSlice(default)` is another name for `AsText(default)`.

### Setters and Text Views

In addition to assignment, explicit setters choose what kind of value to store:

| Methods | Stored category |
| --- | --- |
| `SetInt(value)`, `SetUInt(value)` | Signed/unsigned integer. |
| `SetBool(value)`, `SetPointer(value)` | Boolean or raw address. |
| `SetFloat(value)`, `SetFloat32(value)`, `SetFloat64(value)` | Floating-point value. |
| `SetChar(value)`, `SetWChar(value)` | Byte character or Unicode scalar. |
| `SetText(value)`, `SetEmbStr(value)` | Borrowed text representation. |
| `SetStr(value)` | Managed dynamic string. |
| `SetNull()` | Missing value (null). |


### Lifetime

`ODbRows.SetValue` copies text into a managed `str` so the row can outlive
the caller’s buffer. When storing text yourself, choose the storage according
to how long the source will remain valid.

Storing a managed `str` keeps its text alive. Storing borrowed text or a pointer
does not keep the source alive. For example, a slice into a local buffer must
not be used after that buffer has disappeared, even if stored in an `anyvalue`.

To retain text independently of a borrowed source, copy it into managed string
storage before keeping it:

```dq
var buffer : embstr(32) = "ready"
var saved : anyvalue
saved.SetStr(buffer) // stores a managed string copy of the buffer's text
buffer = "changed"
// saved.AsStr("") is still "ready"
```

A view returned by `AsText` or `AsStrSlice` is also borrowed. Keep its source
valid for as long as you use the view.


### Comparing `varargs` with `[]anyvalue` and `[*]anyvalue`

If you know which values to print when you write the call, use `varargs`.
What if the user can choose which columns appear in a report?

You can build the row one column at a time. Keep the column names in one
array and the values in another. Each `names[i]` labels the value in
`values[i]`.

```dq
use print

func PrintRow(names : []rostr, values : []anyvalue):
    if names.length <> values.length:
        raise Exception("Each column needs a name and a value.")
    endif
    for i : uint = 0 count values.length:
        if i > 0 { Print(", "); }
        if values[i].IsText():
            Print("{}: {}", [names[i], values[i].AsText("")])
        elif values[i].IsInt():
            Print("{}: {}", [names[i], values[i].AsInt(0)])
        elif values[i].IsFloat():
            Print("{}: {}", [names[i], values[i].AsFloat(0)])
        else:
            raise Exception('Unsupported value type for column "{}".', names[i])
        endif
    endfor
    PrintLn()
endfunc

func *Main():
    var names : [*]rostr = ["Name"]
    var values : [*]anyvalue = ["Amy"]
    PrintRow(names, values)

    names.Append("balance")
    values.Append(3.14)
    PrintRow(names, values)

    PrintRow(['name', 'score', 'bonus'], ['Tim', 1000, 500])
endfunc
```

```text
Name: Amy
Name: Amy, balance: 3.14
name: Tim, score: 1000, bonus: 500
```

The last call shows how to pass both lists directly constructed by array literals.

Building an array of `anyvalue` takes more instructions than preparing a
`varargs` list. Each element stores its own type information, and DQ must
keep track of any managed strings and release them when they are no longer
needed.

| Type | When to use it | Work at runtime |
| --- | --- | --- |
| `varargs` | Pass a list written at the call site. | Supply the values. The compiler has already prepared the type information. |
| `[*]anyvalue` | Collect or change values while the program runs. | Allocate storage on the heap, grow it as needed and manage each element. |
| `[]anyvalue` | Pass all or part of an existing array to a function. | Pass the address and length. The slice itself needs no heap allocation. |

`varargs` cannot be extended or shrunk at runtime, while this is possible with `[*]anyvalue`.

You cannot pass `[]anyvalue` to `PrintLn` as its `varargs`. However they behave similarly, there is no
conversion possibility between these two.

