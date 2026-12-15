# `file`

The `file` module provides simple file, directory, and path helpers.

```dq
use file

FileWriteText("hello.txt", "hello\n")
var text : str = FileReadText("hello.txt")
```

The read and write helpers raise `EFileError` if they cannot open the file.

## `OFile`

`OFile` wraps a libc file handle and closes it from its destructor.

```dq
var f <- OFile()
f.Open("data.bin", "rb")
var bytes : [*]byte = f.ReadBytes()
f.Close()
```

| Method / property | Meaning |
| --- | --- |
| `Open(name, mode)` | open with a libc-style mode such as `"r"`, `"rb"`, `"w"` |
| `Close()` | close if open |
| `Opened()` / `.opened` | true when a handle is open |
| `Size()` / `.size` | file size, preserving current position |
| `Seek(pos)` / `.position = pos` | seek from file start |
| `CurPos()` / `.position` | current offset |
| `Read(ptr, size)` | read bytes into memory |
| `ReadText()` | read the whole file as `str` |
| `ReadBytes()` | read the whole file as `[*]byte` |
| `Write(ptr, size)` | write bytes from memory |
| `WriteText(text)` | write text |
| `WriteBytes(bytes)` | write a byte slice |

## Convenience Functions

```dq
FileRead(name, ptr, maxlen)
FileReadText(name)
FileReadBytes(name)

FileWrite(name, ptr, len)
FileWriteText(name, text)
FileWriteBytes(name, bytes)

FileExists(name)
FileSize(name)
FileModifiedTime(name)
FileRemove(name)
```

`FileExists` returns false for directories.

`FileSize` returns the size in bytes as an `int64`. It returns `0` for an empty
file and `-1` for directories, missing files, empty paths, or other lookup errors.

`FileModifiedTime` returns the last modification time as `float64` seconds since
the Unix epoch, including fractional seconds. It uses the same units as
`@time.Time()` and returns `-1` on a lookup error.

`FileRemove` removes an existing file and raises `EFileError` for an empty,
missing, or unremovable file.

## Directories

```dq
DirExists("out")
DirCreate("out/nested", true)
DirRemove("out/nested")
```

`DirCreate(path, true)` creates missing parent directories. Without `true`, an
existing directory is an error.

### Temporary directories and cleanup

```dq
var work : str = DirCreateTemp('dq-lsp-')
try:
    FileWriteText(work + '/source.dq', 'const VALUE : int = 7\n')
finally:
    DirRemoveTree(work)
endtry
```

`DirCreateTemp(prefix = 'dq-')` creates a uniquely named directory and returns its
absolute path. The prefix is a single filename component. On Linux the parent
comes from `TMPDIR`, with `/tmp` as the fallback. On Windows it comes from the
system temporary path. The caller owns cleanup.

`DirRemoveTree(path)` recursively removes a directory and its contents. It
removes symlinks themselves, including dangling links and a symlink passed as
the root. On Windows it treats junctions and other reparse points as leaves too.
An already missing path is accepted. A regular file passed as the root, an
invalid path, or a removal failure raises `EFileError`. If removal fails partway
through, earlier removals still take effect.

### Symbolic links

```dq
SymlinkCreate('src', 'src-link', true)
```

`SymlinkCreate(target, link, target_is_dir = false)` creates the link at `link`.
Relative targets are interpreted relative to the link's parent. On Windows,
an existing directory on a local drive is linked from a local drive using a
junction, which does not require the symbolic-link privilege. A junction stores
an absolute target even when given a relative path. For targets such as files,
network shares, or missing directories, Windows uses symbolic links, which may
require Developer Mode or the symbolic-link privilege. Pass `true` for a
Windows directory symbolic link, including a dangling one. Linux always uses
symbolic links and determines the type when the link is followed. Failures raise
`EFileError`.

### `ODirReader`

```dq
use file
use print

var dir <- ODirReader()
dir.Open('.', dikFile, '*.json')
while dir.onitem:
    PrintLn('{} ({} bytes)', [dir.name, dir.filesize])
    dir.Next()
endwhile
```

`Open(path, kind, pattern)` positions the reader on the first match. Use
`dikAny`, `dikFile`, or `dikDir` for the kind. The pattern matches the whole
name case-sensitively. `*` matches zero or more bytes, `?` matches one byte,
and `''` matches every name.

`dir.name` is valid until the reader advances or closes. `dir.islink` identifies
a symlink or Windows junction, while `dir.isfile`, `dir.isdir`, and the metadata
describe its target. The metadata properties include `filesize`, `created_time`,
`modified_time`, `access_time`, `uid`, `gid`, and `unixmode`. Sizes are in bytes
and timestamps are Unix seconds. On Windows, `uid`, `gid`, and `unixmode`
return zero. Directory sizes and unavailable timestamps are `-1`. A failed
open raises `EFileError`, and a failed metadata lookup raises `EDirRead`.
The reader closes its handle when destroyed.

## Path Helpers

```dq
PathSlashSeparators(path)
PathPlatformSeparators(path)
PathToAbsolute(path)
GetCurrentPath()
SetCurrentPath(path)
PathDirName(path)
PathFileName(path)
PathFileExt(path)
```

`PathSlashSeparators()` normalizes separators to `/`, while
`PathPlatformSeparators()` uses `\\` on Windows and `/` elsewhere.
`PathToAbsolute()` resolves a relative path against the current directory and
normalizes `.` and `..` path segments.
`GetCurrentPath()` returns the absolute current working directory.
`SetCurrentPath(path)` changes the process working directory.
