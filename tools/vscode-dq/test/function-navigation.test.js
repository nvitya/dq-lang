const test = require("node:test");
const assert = require("node:assert/strict");
const { functionAction } = require("../function-navigation");

test("creates a qualified constructor once and switches from its body", () => {
  const source = "object OQueue:\n    func *Create(size : uint) .. // constructor\nendobject\n";
  const cursor = source.indexOf("*Create");
  const action = functionAction(source, cursor, true);
  assert.equal(action.append, "\nfunc OQueue.*Create(size : uint):\n    \nendfunc\n");
  const edited = source + action.append;
  assert.equal(edited.slice(action.cursor), "\nendfunc\n");
  for (const create of [true, false]) {
    assert.deepEqual(functionAction(edited, cursor, create), { cursor: edited.lastIndexOf("*Create") });
  }
  assert.deepEqual(functionAction(edited, action.cursor, false), { cursor });
});

test("matches overloads by type and mode across renamed parameters and defaults", () => {
  const source = `func Run(value : int = 0) -> int [[overload]] ..
func Run(value : ref int) -> int [[overload]] ..
implementation
func Run(n : ref int) -> int [[overload]] { return n }
func Run(n : int) -> int [[overload]]:
    return n
endfunc`;
  assert.equal(functionAction(source, 0, false).cursor, source.lastIndexOf("Run"));
  assert.equal(functionAction(source, source.indexOf("return"), false).cursor, source.indexOf("Run(value : ref"));
});

test("keeps multiline signatures, attributes, CRLF and editor indentation", () => {
  const source = "struct S:\r\n\tfunc Read(\r\n\t\tvalue : int) -> bool [[overload]] ..\r\nendstruct\r\n\r\nimplementation";
  const action = functionAction(source, source.indexOf("value"), true, "\t", "\r\n");
  assert.equal(action.append, "\r\n\r\nfunc S.Read(\r\n\tvalue : int) -> bool [[overload]]:\r\n\t\r\nendfunc\r\n");
});

test("ignores comments and quoted fake declarations and body closers", () => {
  const source = `/*
func Show() ..
*/
func Show() ..
func Show():
    var text = '''
func Show() ..
endfunc
'''
    // endfunc
    PrintLn(text)
endfunc`;
  assert.equal(functionAction(source, source.indexOf("PrintLn"), false).cursor, source.indexOf("Show", source.indexOf("*/")));
});

test("refuses ambiguous targets and declarations without local bodies", () => {
  for (const source of ["func F() [[external('f')]] ..", "func F() [[virtual, abstract]] ..",
    "func F() ..\nfunc F() {}\nfunc F() {}", "// func F() .."]) {
    assert.ok(functionAction(source, 0, true).message);
  }
  assert.ok(functionAction("func F() ..", 0, false).message);
});
