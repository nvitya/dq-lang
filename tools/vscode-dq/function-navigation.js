// Preserve UTF-16 offsets so matches point directly into the unsaved editor buffer.
function maskLiterals(text) {
  const ignored = /\/\/[^\r\n]*|\/\*[\s\S]*?(?:\*\/|$)|'''[\s\S]*?(?:'''|$)|"""[\s\S]*?(?:"""|$)|'(?:\\.|[^'\\\r\n])*'|"(?:\\.|[^"\\\r\n])*"/g;
  return text.replace(ignored, match => match.replace(/[^\r\n]/g, " "));
}

function readSignature(code, start) {
  // Only parameter types and modes distinguish overloads. Skip defaults even
  // when they contain nested calls or aggregate literals.
  const tokens = /\.\.|\w+|[^\s]/g;
  tokens.lastIndex = start;
  let depth = 0;
  let inType = false;
  const types = [];
  for (let token; (token = tokens.exec(code));) {
    const value = token[0];
    if (!depth && ["..", ":", "{"].includes(value)) {
      return { marker: value, offset: token.index, types: types.join(" ") };
    }
    if (!depth && ["func", "endfunc", "endobject", "endstruct"].includes(value)) return;
    if (depth === 1 && value === ":") inType = true;
    if (depth === 1 && ["=", ",", ")"].includes(value)) inType = false;
    if (inType) types.push(value);
    if ("([{".includes(value)) ++depth;
    if (")]}".includes(value)) --depth;
  }
}

function bodyEnd(code, signature) {
  if (signature.marker === "..") return signature.offset + 2;
  if (signature.marker === ":") {
    const closer = /\bendfunc\b/g;
    closer.lastIndex = signature.offset;
    return closer.exec(code) ? closer.lastIndex : code.length;
  }
  let depth = 1;
  for (let i = signature.offset + 1; i < code.length; ++i) {
    if (code[i] === "{") ++depth;
    if (code[i] === "}" && --depth === 0) return i + 1;
  }
  return code.length;
}

function functionsIn(text) {
  const code = maskLiterals(text);
  const headers = /^([ \t]*)(?:(?:object|struct|union)\s+(\w+)|end(?:object|struct|union)\b|func\s+(?:(\w+)\s*\.\s*)?(\*?\s*\w+))/gm;
  const functions = [];
  let owner;
  for (let match; (match = headers.exec(code));) {
    const [header, indent, compound, qualifier, name] = match;
    if (!name) {
      owner = compound;
      continue;
    }
    const signature = readSignature(code, headers.lastIndex);
    if (!signature) continue;
    const prefix = qualifier || owner;
    const fullName = (prefix ? prefix + "." : "") + name.replace(/\s/g, "");
    const end = bodyEnd(code, signature);
    const lineEnd = code.indexOf("\n", end);
    const suffix = text.slice(headers.lastIndex, signature.offset).trimEnd();
    functions.push({
      start: match.index,
      nameOffset: match.index + header.length - name.length,
      end: lineEnd < 0 ? code.length : lineEnd,
      fullName,
      types: signature.types,
      forward: signature.marker === "..",
      blocked: /\[\[[^\]]*\b(?:external|abstract)\b/.test(code.slice(headers.lastIndex, signature.offset)),
      declaration: "func " + fullName + suffix.split("\n").map((line, i) =>
        i && line.startsWith(indent) ? line.slice(indent.length) : line).join("\n")
    });
    headers.lastIndex = end;
  }
  return functions;
}

function functionAction(text, cursor, create, indent = "    ", eol = "\n") {
  const functions = functionsIn(text);
  const current = functions.find(fn => fn.start <= cursor && cursor <= fn.end);
  if (!current) return { message: "Place the cursor on a DQ function declaration or inside its body." };
  const opposite = functions.filter(fn => fn.fullName === current.fullName && fn.forward !== current.forward);
  const matches = opposite.filter(fn => fn.types === current.types);
  if (matches.length > 1) return { message: "Multiple matching functions were found in this file." };
  if (create && !current.forward) return { message: "This function already has a body." };
  if (matches.length) return { cursor: matches[0].nameOffset };
  if (!create) return { message: "No matching declaration or implementation in this file." };
  if (current.blocked) return { message: "External and abstract functions have no local body." };

  const separator = text.endsWith(eol + eol) ? "" : text.endsWith(eol) ? eol : eol + eol;
  const before = separator + current.declaration + ":" + eol + indent;
  return { append: before + eol + "endfunc" + eol, cursor: text.length + before.length };
}

module.exports = { functionAction, functionsIn };
