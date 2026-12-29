# String Methods

DQ has four main text forms:

| Type | Meaning |
| --- | --- |
| `str` | dynamic heap-managed string |
| `rostr` | read-only borrowed zero-terminated string |
| `strslice` | non-owning string view, including unterminated slices |
| `embstr(n)` | Embedded String: fixed-size zero-terminated storage |

`str` is an owned byte string with an enforced trailing zero. Its `.length`
counts bytes, not Unicode scalar values, and the hidden terminator is not
included in that length. A string may contain arbitrary bytes, including
internal zero bytes, so a `str` is not automatically valid UTF-8.

`str` is copy-on-write. Assigning a string shares storage until one copy is
mutated.

```dq
var a : str = "abc"
var b : str = a
b[0] = 'X'  // a is still "abc"
```

`rostr` provides read-only byte and Unicode access. It borrows storage without
copying, converts directly to C string pointers, and returns `strslice` slices.
Formatting APIs, including `AddFmt`, accept `strslice`, so format strings can
be arbitrary text views. See [Strings and Characters](../reference/strings-and-characters.md)
for conversions and lifetime requirements.

## Comparison

`<`, `<=`, `>`, and `>=` compare text lexicographically by unsigned byte value.
Mixed string types are supported, and a shorter prefix sorts first.
`StrSliceCmp(a : strslice, b : strslice) -> int` in `rtl/strfunc` provides the
same comparison as a negative, zero, or positive integer, like C `strcmp`.
It accepts all text forms, preserves embedded zero bytes in known-length text,
and works when dynamic strings are disabled. See [Comparison](../reference/strings-and-characters.md#comparison).

## Common Operations

### Standalone Helpers

These functions are provided by `rtl/strfunc`, reexported by implicit `sys`.
No `use` declaration is needed.

```dq
func Format(afmt : strslice, aargs : []anyvalue) -> str
func StrToInt(sv : strslice) -> int
func StrToInt(sv : strslice, defvalue : int) -> int
func StrToUint(sv : strslice) -> uint
func StrToUint(sv : strslice, defvalue : uint) -> uint
func StrToInt64(sv : strslice) -> int64
func StrToInt64(sv : strslice, defvalue : int64) -> int64
func StrToUint64(sv : strslice) -> uint64
func StrToUint64(sv : strslice, defvalue : uint64) -> uint64
func StrToFloat(sv : strslice) -> float
func StrToFloat(sv : strslice, defvalue : float) -> float
func StrUpper(astr : strslice) -> str
func StrLower(astr : strslice) -> str
```

`Format` returns a new string using the [text formatting](textfmt.md) syntax.
`StrToInt` and `StrToInt64` parse decimal digits with an optional leading
`+` or `-`. `StrToUint` and `StrToUint64` accept an optional `+` and reject
`-`. Each function rejects values outside its return type's range. The
`int` and `uint` widths depend on the target, while `int64` and `uint64`
always span 64 bits.

`StrToFloat` accepts an optional leading
sign, a dot or comma decimal separator, and an optional `e`/`E` exponent with
an optional sign and required digits. The entire input must match; whitespace
is not skipped.

Without `defvalue`, invalid or empty input raises `EStrError`. With `defvalue`,
conversion errors return that fallback instead. When exceptions are disabled,
the no-fallback overload reports a runtime error (returning zero if the handler
returns), while the fallback overload still returns `defvalue`.

`StrUpper` and `StrLower` convert ASCII letters and copy other bytes unchanged.
They and `Format` require dynamic strings; the parsing functions also work
when dynamic strings are disabled.

The empty `strutils` module remains available for compatibility with existing
`use strutils` declarations.

### Methods

Dynamic strings expose:

| Member | Meaning |
| --- | --- |
| `.length` | current byte length |
| `.capacity` | allocated capacity |
| `Set(text)` | replace contents |
| `Append(value)` / `Add(value)` | append text or a `char` byte |
| `AppendChar(ch)` | append one `char` byte |
| `Prepend(value)` | insert at the beginning |
| `Insert(index, value)` | insert text or a `char` byte |
| `Delete(index, count = 1)` | remove bytes |
| `SetLength(length, fill)` | resize, filling new bytes |
| `Truncate(length)` | shrink only |
| `Pop(count)` / `PopFirst(count)` | remove and return text |
| `Pop()` / `PopFirst()` | remove and return one `char` byte |
| `Reserve(capacity)` | ensure capacity |
| `Compact()` | set capacity to current length |
| `Clear(free_storage = false)` | clear contents, optionally free storage |
| `Clone()` | force an independent copy |
| `AddFmt(fmt, args)` | append formatted text |

When `SetLength(n, fill)` needs more capacity, it allocates exactly `n` bytes
plus the trailing zero; otherwise it keeps the existing capacity. Internal growth
for operations such as `Append` and `Insert` may double capacity.

```dq
var s : str = "abc"
s.Append("def")
s.Insert(0, '>')
s.Delete(0)
s.AddFmt(" {}", [123])
```

String indexing and slicing use byte offsets and return or copy `char` values.
They do not validate UTF-8.

```dq
var b : char = s[0]
var part : str = s[3:10]
```

Indices are normalized by the runtime operations. For example, deleting past
the end is clamped, and inserting with `$end` appends.

## Utility Methods

The following read-only methods are available on `str`, `rostr`, `strslice`,
and `embstr` values. They accept a `char` or a text value where a search,
prefix, suffix, trim set, or fill value is required. Search positions and
lengths are byte-based, just like `.length` and normal indexing.
`Upper()` and `Lower()` leave the receiver unchanged and preserve non-ASCII
bytes. Numeric methods use the same conversion rules as the standalone helpers.

| Member | Result | Meaning |
| --- | --- | --- |
| `Upper()` / `Lower()` | `str` | return a copy with ASCII letters converted to upper/lower case |
| `ToInt()` / `ToInt(defvalue)` | `int` | parse an integer; raise on invalid input or return the supplied fallback |
| `ToFloat()` / `ToFloat(defvalue)` | `float` | parse a floating point value; raise on invalid input or return the supplied fallback |
| `Trim()` / `Trim(set)` | `str` | remove whitespace, or bytes in `set`, from both ends |
| `LTrim()` / `LTrim(set)` | `str` | remove whitespace, or bytes in `set`, from the left end |
| `RTrim()` / `RTrim(set)` | `str` | remove whitespace, or bytes in `set`, from the right end |
| `LPad(length, fill)` | `str` | pad the left side to `length` bytes |
| `RPad(length, fill)` | `str` | pad the right side to `length` bytes |
| `IndexOf(needle, start = 0)` | `int` | first matching byte offset, or `-1` |
| `LastIndexOf(needle)` | `int` | last matching byte offset, or `-1` |
| `Contains(needle)` | `bool` | whether the value contains `needle` |
| `StartsWith(prefix)` | `bool` | whether the value begins with `prefix` |
| `EndsWith(suffix)` | `bool` | whether the value ends with `suffix` |

These methods do not modify the receiver. Assign a returned `str` to retain a
trimmed or padded value.

```dq
var text : str = "  abc  "
text = text.Trim()  // "abc"
```

`Trim`, `LTrim`, and `RTrim` use the ASCII whitespace bytes space, tab,
line feed, carriage return, vertical tab, and form feed by default. With an
argument, that argument is a set of bytes rather than a substring pattern.

```dq
var marked : str = "---abc---"
var name : str = marked.Trim("-")  // "abc"
```

Padding repeats the fill value and truncates the final repetition to produce
exactly the requested length. A target length no greater than the receiver
length returns an unchanged copy. An empty fill value raises a runtime error.

```dq
var code : str = "abc"
code.LPad(8, "01")  // "01010abc"
code.RPad(5, '.')   // "abc.."
```

`IndexOf` clamps `start` to `0 .. text.length`. An empty needle matches at the
normalized start position. `LastIndexOf("")` returns `text.length`; an empty
prefix or suffix matches every text value.

```dq
var text : str = "abcdefabc"
text.IndexOf("abc", 1)  // 6
text.IndexOf("", 100)   // 9
text.LastIndexOf("abc")  // 6
text.StartsWith("abc")   // true
text.EndsWith("abc")     // true
```

The case conversion, trim, and padding methods create a `str`, so they are
unavailable on targets built with dynamic strings disabled. Numeric conversion
and search methods return scalar values and remain available for the supported
text views.

## Unicode Operations

Unicode-oriented operations decode string bytes as UTF-8 and work with `wchar`,
the 32-bit Unicode scalar type. `.wclen`, `.wchar[index]`,
`.wchar[start:end]`, and `.ToWchars()` are available on `str`, `rostr`,
`strslice`, `embstr`, and `embstr(N)`. Within `.wchar[...]`, `$last` and `$end` refer to scalar positions.

| Member | Meaning |
| --- | --- |
| `.wclen` | number of decoded Unicode scalar values |
| `.wchar[index]` | Unicode scalar at a scalar index |
| `.wchar[start:end]` | decoded scalar slice as `[*]wchar` |
| `.wcstr[start:end]` | scalar-indexed slice encoded back to `str` |
| `ToWchars()` | decode UTF-8 to `[*]wchar` |
| `ToUtf16()` | decode UTF-8 to zero-terminated `[*]char16` |

```dq
var text : str = "Aé€"
var n : int = text.wclen
var wc : wchar = text.wchar[1]
var chars : [*]wchar = text.wchar[:]
var utf8_part : str = text.wcstr[1:$end]
```

These operations report a runtime encoding error for malformed UTF-8. For
repeated indexed Unicode processing, convert once with `ToWchars()` and index
the resulting array.

`StrFromWchars(chars)` encodes Unicode scalar values as UTF-8. UTF-16
interoperability uses `ToUtf16()` and `StrFromUtf16(...)`; the UTF-16 array
returned by `ToUtf16()` includes a final zero terminator as an ordinary element.

## C String Access

`str` and `embstr` expose `.pchar`, a borrowed `^char` pointer to their
zero-terminated byte storage.

```dq
var p : ^char = s.pchar
```

The pointer is valid only while the source value remains alive and its storage
is not reallocated. Internal zero bytes are preserved in the `str`, but C APIs
using zero-terminated semantics see only the bytes before the first internal
zero.

## `embstr`

`embstr(n)` owns exactly `n` bytes of fixed storage, including the zero
terminator. Its maximum content length is `n - 1` bytes.
Appending and assigning truncate to fit.
An `embstr(N)` declaration without an initializer starts empty; `.Add()` and
`.AddFmt()` can be called immediately. Only its first byte is guaranteed to be
zero; bytes beyond the terminator are unspecified.

```dq
var cs : embstr(6) = "abc"
cs.Append("def")  // stores "abcde"
```

`embstr` supports many of the same mutation methods as `str`, including `Set`,
`Append`, `Add`, `AppendChar`, `Prepend`, `Insert`, `Delete`, `Clear`, and
`AddFmt`. It does not support dynamic capacity operations such as `Reserve` or
`Compact`.

An unsized `embstr` is an alias/view over existing C string storage, commonly
used for parameters. Aliases share descriptor metadata, including the cached
length, so mutations through one alias are observed by the others.
