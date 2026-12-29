/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    lang_server.h
 * authors: nvitya
 * created: 2026-09-02
 * brief:   Language Server implementation
 *
 * The language server deliberately uses a fresh dq-comp worker for each
 * analysis pass.  Compiler globals and module compilation are therefore
 * isolated exactly as they are for command-line builds.
 */


#include "comp_options.h"
#include "lang_server.h"
#include "processrunner.h"

#include "dq_utils.h"

#include <algorithm>
#include <utility>

#if defined(_WIN32)
  #include <fcntl.h>
  #include <io.h>
#else
  #include <poll.h>
  #include <unistd.h>
#endif

using namespace std;

static string UriDecode(string_view text)
{
  string result;
  for (size_t i = 0; i < text.size(); ++i)
  {
    if ((text[i] == '%') && (i + 2 < text.size())
        && isxdigit(static_cast<unsigned char>(text[i + 1]))
        && isxdigit(static_cast<unsigned char>(text[i + 2])))
    {
      auto digit = [](char c) -> int { return isdigit(static_cast<unsigned char>(c)) ? c - '0' : (tolower(static_cast<unsigned char>(c)) - 'a' + 10); };
      result.push_back(char((digit(text[i + 1]) << 4) | digit(text[i + 2])));
      i += 2;
    }
    else result.push_back(text[i]);
  }
  return result;
}

static string FilePathFromUri(const string & uri)
{
  constexpr string_view prefix = "file://";
  if (!uri.starts_with(prefix)) return {};
  string path = UriDecode(string_view(uri).substr(prefix.size()));
#if defined(_WIN32)
  if ((path.size() > 2) && (path[0] == '/') && (path[2] == ':')) path.erase(0, 1);
#endif
  return path;
}

static string FileUri(const filesystem::path & path)
{
  string raw = path.generic_string();
  string encoded = "file://";
#if defined(_WIN32)
  if ((raw.size() >= 2) && (raw[1] == ':'))
  {
    encoded += '/' + raw.substr(0, 2);
    raw.erase(0, 2);
  }
#endif
  static constexpr char hex[] = "0123456789ABCDEF";
  for (unsigned char c : raw)
  {
    if (isalnum(c) || (c == '/') || (c == '-') || (c == '_') || (c == '.') || (c == '~')) encoded.push_back(c);
    else
    {
      encoded.push_back('%');
      encoded.push_back(hex[c >> 4]);
      encoded.push_back(hex[c & 0x0f]);
    }
  }
  return encoded;
}

static bool HasPendingInput()
{
  if (cin.rdbuf()->in_avail() > 0) return true;
#if !defined(_WIN32)
  struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
  return (poll(&pfd, 1, 0) > 0) && ((pfd.revents & POLLIN) != 0);
#else
  return false;
#endif
}

static bool ReadMessage(string & rpayload)
{
  string line;
  size_t content_length = 0;
  bool has_length = false;
  while (getline(cin, line))
  {
    if (!line.empty() && (line.back() == '\r')) line.pop_back();
    if (line.empty()) break;
    size_t colon = line.find(':');
    if (colon == string::npos) continue;
    string name = line.substr(0, colon);
    for (char & c : name) c = char(tolower(static_cast<unsigned char>(c)));
    if (name == "content-length")
    {
      if (has_length) return false;
      try
      {
        content_length = stoull(line.substr(colon + 1));
        if (content_length > 64 * 1024 * 1024) return false;
        has_length = true;
      }
      catch (...) { return false; }
    }
  }
  if (!has_length) return false;
  rpayload.resize(content_length);
  cin.read(rpayload.data(), static_cast<streamsize>(content_length));
  return static_cast<size_t>(cin.gcount()) == content_length;
}

static void WriteMessage(const string & payload)
{
  cout << "Content-Length: " << payload.size() << "\r\n\r\n" << payload;
  cout.flush();
}

static const TJsonNode * JsonChild(const TJsonNode & object, const string & name)
{
  return object.GetKind() == nkObject ? object.Child(name) : nullptr;
}

static bool JsonString(const TJsonNode & object, const string & name, string & rvalue)
{
  const TJsonNode * value = JsonChild(object, name);
  if (!value || value->GetKind() != nkString) return false;
  rvalue = value->GetAsString();
  return true;
}

static bool TryJsonInteger(const TJsonNode * value, long long & rvalue)
{
  if (!value || value->GetKind() != nkNumber) return false;
  try
  {
    string text = value->GetAsString();
    size_t length = 0;
    long long result = stoll(text, &length);
    if (length != text.size()) return false;
    rvalue = result;
    return true;
  }
  catch (...) { return false; }
}

static long long JsonInteger(const TJsonNode * value, long long default_value)
{
  long long result;
  return TryJsonInteger(value, result) ? result : default_value;
}

static bool IsRequest(const TJsonNode & object)
{
  return JsonChild(object, "id") != nullptr;
}

static void AddJsonId(TJsonNode & object, const TJsonNode * request)
{
  const TJsonNode * value = request ? JsonChild(*request, "id") : nullptr;
  if (value && value->GetKind() == nkNumber)
  {
    long long id;
    if (TryJsonInteger(value, id))
    {
      object.Add("id", id);
      return;
    }
  }
  if (value && value->GetKind() == nkString)
  {
    object.Add("id", value->GetAsString());
    return;
  }
  object.Add("id").GetAsNull();
}

static void AddPosition(TJsonNode & object, const char * name, int line, int character)
{
  TJsonNode & position = object.Add(name).GetAsObject();
  position.Add("line", line);
  position.Add("character", character);
}

static void AddRange(TJsonNode & object, int line, int character, int end_line, int end_character)
{
  TJsonNode & range = object.Add("range").GetAsObject();
  AddPosition(range, "start", line, character);
  AddPosition(range, "end", end_line, end_character);
}

static void AddCompletionItem(TJsonNode & items, const string & label, int kind)
{
  TJsonNode & item = items.Add().GetAsObject();
  item.Add("label", label);
  item.Add("kind", kind);
}

static bool ReadDocumentSymbol(const TJsonNode & json_symbol, SDocumentSymbol & rsymbol)
{
  string path;
  if (json_symbol.GetKind() != nkObject || !JsonString(json_symbol, "path", path)
      || !JsonString(json_symbol, "name", rsymbol.name)) return false;
  rsymbol.path = SourcePathIdentity(path).string();
  rsymbol.kind = int(JsonInteger(JsonChild(json_symbol, "kind"), 13));
  rsymbol.line = int(JsonInteger(JsonChild(json_symbol, "line"), 1));
  rsymbol.column = int(JsonInteger(JsonChild(json_symbol, "column"), 1));
  if (const TJsonNode * inherited = JsonChild(json_symbol, "inheritedMembers"); inherited && inherited->GetKind() == nkObject)
  {
    for (int index = 0; index < inherited->GetCount(); ++index)
    {
      const TJsonNode & member = inherited->Child(index);
      rsymbol.inherited_members.emplace_back(member.GetName(), int(JsonInteger(&member, 13)));
    }
  }
  if (const TJsonNode * bodies = JsonChild(json_symbol, "bodies"); bodies && bodies->GetKind() == nkArray)
  {
    for (int index = 0; index < bodies->GetCount(); ++index)
    {
      const TJsonNode & body = bodies->Child(index);
      if (!JsonString(body, "path", path)) continue;
      auto start = JsonInteger(JsonChild(body, "start"), -1);
      auto end = JsonInteger(JsonChild(body, "end"), -1);
      if (start < 0 || end < start) continue;
      SDocumentSymbol::SBody & scope = rsymbol.bodies.emplace_back(
          SourcePathIdentity(path).string(), size_t(start), size_t(end), vector<string>());
      if (const TJsonNode * parameters = JsonChild(body, "parameters"); parameters && parameters->GetKind() == nkArray)
      {
        for (int param_index = 0; param_index < parameters->GetCount(); ++param_index)
        {
          const TJsonNode & parameter = parameters->Child(param_index);
          if (parameter.GetKind() == nkString) scope.parameters.push_back(parameter.GetAsString());
        }
      }
    }
  }
  const TJsonNode * json_children = JsonChild(json_symbol, "children");
  if (!json_children || json_children->GetKind() != nkArray) return true;
  for (int index = 0; index < json_children->GetCount(); ++index)
  {
    SDocumentSymbol child;
    if (ReadDocumentSymbol(json_children->Child(index), child)) rsymbol.children.push_back(std::move(child));
  }
  return true;
}

static int Utf8CharBytes(unsigned char c)
{
  if ((c & 0x80) == 0) return 1;
  if ((c & 0xe0) == 0xc0) return 2;
  if ((c & 0xf0) == 0xe0) return 3;
  if ((c & 0xf8) == 0xf0) return 4;
  return 1;
}

static int Utf16TextWidth(string_view text)
{
  int width = 0;
  for (size_t pos = 0; pos < text.size();)
  {
    int bytes = Utf8CharBytes(static_cast<unsigned char>(text[pos]));
    if ((bytes == 1) || (pos + bytes > text.size()))
    {
      ++pos;
      ++width;
    }
    else
    {
      pos += bytes;
      width += (bytes == 4 ? 2 : 1);
    }
  }
  return width;
}

static size_t LineStart(string_view text, int line)
{
  size_t line_start = 0;
  for (int current_line = 0; current_line < line && line_start < text.size(); ++current_line)
  {
    size_t line_end = text.find('\n', line_start);
    line_start = line_end == string_view::npos ? text.size() : line_end + 1;
  }
  return line_start;
}

static int Utf16Column(const string & text, int wanted_line, int wanted_byte_column)
{
  size_t start = LineStart(text, wanted_line - 1);
  size_t end = min(text.size(), start + size_t(max(0, wanted_byte_column)));
  int column = 0;
  for (size_t pos = start; pos < end;)
  {
    unsigned char c = static_cast<unsigned char>(text[pos]);
    int bytes = Utf8CharBytes(c);
    if ((pos + bytes > end) || (bytes == 1))
    {
      ++column;
      ++pos;
    }
    else
    {
      column += (bytes == 4 ? 2 : 1);
      pos += bytes;
    }
  }
  return column;
}

static int DocumentSymbolNameColumn(const SDocument & document, const SDocumentSymbol & symbol)
{
  size_t line_start = LineStart(document.text, symbol.line - 1);
  size_t line_end = min(document.text.find('\n', line_start), document.text.size());
  size_t name_start = document.text.find(symbol.name, line_start);
  if ((name_start == string::npos) || (name_start >= line_end))
  {
    return Utf16Column(document.text, symbol.line, max(0, symbol.column - 1));
  }
  return Utf16Column(document.text, symbol.line, int(name_start - line_start));
}

static bool IsIdentifierChar(char character)
{
  return isalnum(static_cast<unsigned char>(character)) || character == '_';
}

static size_t CursorOffset(string_view text, size_t line_start, int character)
{
  size_t line_end = min(text.find('\n', line_start), text.size());
  size_t cursor = line_start;
  // LSP columns use UTF-16 code units, but source ranges count bytes.
  while (cursor < line_end && character > 0)
  {
    int bytes = Utf8CharBytes(static_cast<unsigned char>(text[cursor]));
    cursor = min(line_end, cursor + bytes);
    character -= (bytes == 4 ? 2 : 1);
  }
  return cursor;
}

static bool IdentifierAt(const SDocument & document, size_t line_start, size_t cursor,
                         string & ridentifier, size_t & rstart)
{
  size_t line_end = min(document.text.find('\n', line_start), document.text.size());
  if (cursor == line_end || !IsIdentifierChar(document.text[cursor]))
  {
    if (cursor == line_start || !IsIdentifierChar(document.text[cursor - 1])) return false;
    --cursor;
  }
  size_t start = cursor;
  while (start > line_start && IsIdentifierChar(document.text[start - 1])) --start;
  size_t end = cursor + 1;
  while (end < line_end && IsIdentifierChar(document.text[end])) ++end;
  ridentifier = document.text.substr(start, end - start);
  rstart = start;
  return true;
}

static const SDocumentSymbol * FindRootSymbol(const vector<SDocumentSymbol> & symbols, const string & name)
{
  for (const SDocumentSymbol & symbol : symbols)
  {
    if (symbol.name == name) return &symbol;
  }
  return nullptr;
}

static const SDocumentSymbol * FindChildSymbol(const SDocumentSymbol & parent, const string & name)
{
  for (const SDocumentSymbol & child : parent.children)
  {
    if (child.name == name) return &child;
  }
  return nullptr;
}

static string InferVariableType(const SDocument & document, const string & name, size_t cursor)
{
  string prefix = document.text.substr(0, cursor);
  regex declaration("\\b" + name + "\\s*(?::=|:|<-)\\s*([A-Za-z0-9_]+)");
  string result;
  for (sregex_iterator match(prefix.begin(), prefix.end(), declaration), end; match != end; ++match)
  {
    result = (*match)[1].str();
  }
  return result;
}

const SDocument * ODqLanguageServer::FindOpenDocument(const string & path) const
{
  const SDocument * latest = nullptr;
  for (const auto & [uri, document] : documents)
  {
    if ((SourcePathIdentity(document.path).string() == path)
        && (!latest || (latest->revision < document.revision))) latest = &document;
  }
  return latest;
}

static void AddDocumentSymbol(TJsonNode & symbols, const SDocument & document, const SDocumentSymbol & document_symbol)
{
  int line = max(0, document_symbol.line - 1);
  int character = DocumentSymbolNameColumn(document, document_symbol);
  int end_character = character + Utf16TextWidth(document_symbol.name);
  TJsonNode & symbol = symbols.Add().GetAsObject();
  symbol.Add("name", document_symbol.name);
  symbol.Add("kind", document_symbol.kind);
  AddRange(symbol, line, character, line, end_character);
  TJsonNode & selection_range = symbol.Add("selectionRange").GetAsObject();
  AddPosition(selection_range, "start", line, character);
  AddPosition(selection_range, "end", line, end_character);
  if (document_symbol.children.empty()) return;

  TJsonNode & children = symbol.Add("children").GetAsArray();
  for (const SDocumentSymbol & child : document_symbol.children)
  {
    AddDocumentSymbol(children, document, child);
  }
}


void ODqLanguageServer::FlushPendingAnalysis()
{
  if (!analysis_dirty) return;
  analysis_dirty = false;
  Reanalyze();
}

int ODqLanguageServer::Run()
{
  cin.sync_with_stdio(false);
  string payload;
  while (ReadMessage(payload))
  {
    TJsonNode request;
    if (!request.TryParse(payload))
    {
      RespondError(nullptr, -32700, "Parse error");
      continue;
    }
    if (request.GetKind() != nkObject)
    {
      RespondError(nullptr, -32600, "Invalid Request");
      continue;
    }
    try
    {
      Handle(request);
      if (should_exit) break;
      if (analysis_dirty && !shutdown_requested && !HasPendingInput()) FlushPendingAnalysis();
    }
    catch (const exception & e)
    {
      if (IsRequest(request)) RespondError(&request, -32603, e.what());
    }
    catch (...)
    {
      if (IsRequest(request)) RespondError(&request, -32603, "Internal server error");
    }
  }
  if (analysis_dirty && !should_exit && !shutdown_requested)
  {
    try
    {
      FlushPendingAnalysis();
    }
    catch (...)
    {
    }
  }
  return exit_status;
}

void ODqLanguageServer::Respond(const TJsonNode & request, TJsonNode result)
{
  TJsonNode response(nkObject);
  response.Add("jsonrpc", "2.0");
  AddJsonId(response, &request);
  response.Add("result", std::move(result));
  WriteMessage(response.GetAsJson(true));
}

void ODqLanguageServer::RespondError(const TJsonNode * request, int code, string_view message)
{
  TJsonNode response(nkObject);
  response.Add("jsonrpc", "2.0");
  AddJsonId(response, request);
  TJsonNode & error = response.Add("error").GetAsObject();
  error.Add("code", code);
  error.Add("message", string(message));
  WriteMessage(response.GetAsJson(true));
}

bool ODqLanguageServer::StageDocuments(filesystem::path & rmanifest, filesystem::path & rbuild_root)
{
  error_code ec;
  // Keep interfaces and unchanged overlays for the lifetime of this server.
  // Interface freshness uses overlay sizes and modification times, just as it
  // does for files on disk, so only changed buffers invalidate dependencies.
  rbuild_root = temp_root / "build";
  filesystem::create_directories(rbuild_root, ec);
  if (ec) return false;

  TJsonNode manifest(nkObject);
  TJsonNode & files = manifest.Add("files").GetAsArray();
  // URI aliases share an overlay. LSP document versions are per URI, so use
  // arrival order to select the latest buffer when both aliases are open.
  unordered_map<string, const SDocument *> sources;
  for (const auto & [uri, document] : documents)
  {
    const SDocument * & latest = sources[SourcePathIdentity(document.path).string()];
    if (!latest || (latest->revision < document.revision)) latest = &document;
  }
  for (const auto & [identity, latest] : sources)
  {
    const SDocument & document = *latest;
    SStagedSource & staged = staged_sources[identity];
    if (staged.path.empty() || staged.text != document.text)
    {
      filesystem::path path = temp_root / "sources" / format("{}{}", document.revision, document.path.extension().string());
      ofstream output(path, ios::binary);
      output.write(document.text.data(), static_cast<streamsize>(document.text.size()));
      output.close();
      if (!output) return false;
      filesystem::remove(staged.path, ec);
      staged.path = std::move(path);
      staged.text = document.text;
      staged.revision = document.revision;
    }
    TJsonNode & file = files.Add().GetAsObject();
    file.Add("source", identity);
    file.Add("staged", staged.path.string());
  }
  for (auto it = staged_sources.begin(); it != staged_sources.end(); )
  {
    if (sources.contains(it->first)) ++it;
    else
    {
      filesystem::remove(it->second.path, ec);
      it = staged_sources.erase(it);
    }
  }
  rmanifest = temp_root / "overlay.json";
  ofstream output(rmanifest, ios::binary);
  string text = manifest.GetAsJson(true);
  output.write(text.data(), static_cast<streamsize>(text.size()));
  return bool(output);
}

bool ODqLanguageServer::WriteKnownInterfaces(filesystem::path & rpath)
{
  rpath = temp_root / "known_interfaces.json";
  if (!known_interfaces_dirty) return true;
  TJsonNode entries(nkArray);
  for (const auto & [if_path, cached] : cached_interface_namespaces)
  {
    TJsonNode & entry = entries.Add().GetAsObject();
    entry.Add("path", if_path);
    entry.Add("size", static_cast<long long>(cached.filesize));
    entry.Add("mtime", static_cast<long long>(cached.filetime));
  }
  ofstream output(rpath, ios::binary | ios::trunc);
  if (!output) return false;
  string text = entries.GetAsJson(true);
  output.write(text.data(), static_cast<streamsize>(text.size()));
  if (!output) return false;
  known_interfaces_dirty = false;
  return true;
}

SWorkerResult ODqLanguageServer::RunWorker(const filesystem::path & source,
                                            const filesystem::path & manifest,
                                            const filesystem::path & build_root)
{
  for (int attempt = 0; attempt < 2; ++attempt)
  {
    filesystem::path result_path = build_root / "semantic.json";
    error_code ec;
    filesystem::remove(result_path, ec);
    filesystem::path known_interfaces_path;
    bool have_known_interfaces = WriteKnownInterfaces(known_interfaces_path);
    OProcessRunner runner;
    runner.args = {g_opt.compiler_executable, "--langserver-worker", "--diagnostic-format=jsonl",
                   "--source-overlay", manifest.string(), "--build-root", build_root.string(),
                   "--package-build-root", build_root.string(), "--target=" + g_opt.target.name,
                   "--langserver-result", result_path.string()};
    if (have_known_interfaces)
    {
      runner.args.push_back("--langserver-known-interfaces");
      runner.args.push_back(known_interfaces_path.string());
    }
    if (!g_opt.project_filename.empty()) runner.args.push_back(g_opt.project_filename);
    runner.args.push_back("--langserver-source");
    runner.args.push_back(source.string());
    if (g_opt.no_use_sys) runner.args.push_back("--no-use-sys");
    g_opt.packages.AppendArguments(runner.args);
    for (const OCmdLineDefine & define : g_opt.cmdline_defines)
    {
      string arg = "-D" + define.name;
      if (define.has_bool_value) arg += define.bool_value ? "=true" : "=false";
      else if (define.has_int_value) arg += "=" + to_string(define.int_value);
      runner.args.push_back(arg);
    }
    runner.exec_timeout_ms = 30000;
    runner.Run();
    if (!runner.stderr_text.empty()) cerr << "dq-lsp worker: " << runner.stderr_text;

    SWorkerResult result;
    istringstream lines(runner.stdout_text);
    string line;
    while (getline(lines, line))
    {
      TJsonNode object;
      string kind;
      if (!object.TryParse(line) || object.GetKind() != nkObject || !JsonString(object, "kind", kind)
          || kind != "diagnostic") continue; // worker status output is never protocol data.
      string path;
      string message;
      if (!JsonString(object, "path", path) || !JsonString(object, "message", message)) continue;
      SDiagnostic diagnostic;
      // Package configuration can fail before the worker opens its source.
      diagnostic.path = SourcePathIdentity(path.empty() ? source : filesystem::path(path)).string();
      JsonString(object, "severity", diagnostic.severity);
      if (diagnostic.severity.empty()) diagnostic.severity = "ERROR";
      JsonString(object, "code", diagnostic.code);
      diagnostic.message = message;
      diagnostic.line = int(JsonInteger(JsonChild(object, "line"), 1));
      diagnostic.column = int(JsonInteger(JsonChild(object, "column"), 1));
      result.diagnostics.push_back(std::move(diagnostic));
    }

    ifstream result_file(result_path, ios::binary | ios::ate);
    string result_text;
    if (result_file)
    {
      auto file_size = result_file.tellg();
      if (file_size > 0)
      {
        result_text.resize(static_cast<size_t>(file_size));
        result_file.seekg(0);
        result_file.read(result_text.data(), file_size);
      }
    }
    TJsonNode root;
    if (!root.TryParse(result_text) || root.GetKind() != nkObject) return result;
    const TJsonNode * success_node = JsonChild(root, "success");
    result.success = success_node && (success_node->GetKind() == nkBool) && success_node->GetAsBoolean();
    const TJsonNode * symbols = JsonChild(root, "documentSymbols");
    if (symbols && symbols->GetKind() == nkArray)
    {
      for (int index = 0; index < symbols->GetCount(); ++index)
      {
        SDocumentSymbol symbol;
        if (ReadDocumentSymbol(symbols->Child(index), symbol)) result.document_symbols.push_back(std::move(symbol));
      }
    }
    const TJsonNode * references = JsonChild(root, "moduleReferences");
    if (references && references->GetKind() == nkArray)
    {
      for (int index = 0; index < references->GetCount(); ++index)
      {
        const TJsonNode & entry = references->Child(index);
        string origin;
        string target;
        if (!JsonString(entry, "origin", origin) || !JsonString(entry, "target", target)) continue;
        auto start = JsonInteger(JsonChild(entry, "start"), -1);
        auto end = JsonInteger(JsonChild(entry, "end"), -1);
        if (start < 0 || end <= start) continue;
        if (!target.empty()) target = SourcePathIdentity(target).string();
        result.module_references[SourcePathIdentity(origin).string()].push_back(
            {size_t(start), size_t(end), std::move(target)});
      }
    }
    const TJsonNode * inactive = JsonChild(root, "inactiveRegions");
    if (inactive && inactive->GetKind() == nkArray)
    {
      for (int index = 0; index < inactive->GetCount(); ++index)
      {
        const TJsonNode & entry = inactive->Child(index);
        string path;
        if (!JsonString(entry, "path", path)) continue;
        auto start = JsonInteger(JsonChild(entry, "start"), -1);
        auto end = JsonInteger(JsonChild(entry, "end"), -1);
        if (start < 0 || end <= start) continue;
        result.inactive_regions[SourcePathIdentity(path).string()].push_back(
            {size_t(start), size_t(end)});
      }
    }
    const TJsonNode * tokens = JsonChild(root, "semanticTokens");
    if (tokens && tokens->GetKind() == nkArray)
    {
      for (int index = 0; index < tokens->GetCount(); ++index)
      {
        const TJsonNode & entry = tokens->Child(index);
        string path;
        const TJsonNode * data = JsonChild(entry, "data");
        if (!JsonString(entry, "path", path) || !data || data->GetKind() != nkArray) continue;
        auto & file_tokens = result.semantic_tokens[SourcePathIdentity(path).string()];
        for (int offset = 0; offset + 2 < data->GetCount(); offset += 3)
        {
          auto start = JsonInteger(&data->Child(offset), -1);
          auto length = JsonInteger(&data->Child(offset + 1), -1);
          auto kind = JsonInteger(&data->Child(offset + 2), -1);
          if (start < 0 || length <= 0 || kind < 0 || kind > int(ESemanticTokenKind::Keyword)) continue;
          file_tokens.push_back({size_t(start), size_t(length), ESemanticTokenKind(kind)});
        }
      }
    }
    const TJsonNode * namespaces_obj = JsonChild(root, "namespaces");
    if (namespaces_obj && namespaces_obj->GetKind() == nkObject)
    {
      for (int index = 0; index < namespaces_obj->GetCount(); ++index)
      {
        const TJsonNode & ns_value = namespaces_obj->Child(index);
        if (ns_value.GetKind() != nkArray) continue;
        string name = ns_value.GetName();
        auto dst = make_shared<vector<SDocumentSymbol>>();
        dst->reserve(static_cast<size_t>(ns_value.GetCount()));
        for (int symbol_index = 0; symbol_index < ns_value.GetCount(); ++symbol_index)
        {
          const TJsonNode & object = ns_value.Child(symbol_index);
          string symbol_name;
          if (object.GetKind() != nkObject || !JsonString(object, "name", symbol_name)) continue;
          SDocumentSymbol symbol;
          symbol.name = symbol_name;
          symbol.kind = int(JsonInteger(JsonChild(object, "kind"), 13));
          JsonString(object, "type", symbol.type_name);
          dst->push_back(std::move(symbol));
        }
        result.namespaces[name] = std::move(dst);
      }
    }
    const TJsonNode * ns_interfaces = JsonChild(root, "namespaceInterfaces");
    if (ns_interfaces && ns_interfaces->GetKind() == nkArray)
    {
      for (int index = 0; index < ns_interfaces->GetCount(); ++index)
      {
        const TJsonNode & entry = ns_interfaces->Child(index);
        string ns_name;
        string if_path;
        if (entry.GetKind() != nkObject || !JsonString(entry, "namespace", ns_name)
            || !JsonString(entry, "interface", if_path)) continue;
        auto ns_it = result.namespaces.find(ns_name);
        if (ns_it == result.namespaces.end()) continue;
        SCachedInterfaceSymbols cached;
        cached.filesize = static_cast<int64_t>(JsonInteger(JsonChild(entry, "size"), 0));
        cached.filetime = static_cast<int64_t>(JsonInteger(JsonChild(entry, "mtime"), 0));
        cached.symbols = ns_it->second;
        cached_interface_namespaces[SourcePathIdentity(if_path).string()] = std::move(cached);
        known_interfaces_dirty = true;
      }
    }
    bool cache_miss = false;
    const TJsonNode * cached_namespaces = JsonChild(root, "cachedNamespaces");
    if (cached_namespaces && cached_namespaces->GetKind() == nkArray)
    {
      for (int index = 0; index < cached_namespaces->GetCount(); ++index)
      {
        const TJsonNode & entry = cached_namespaces->Child(index);
        string ns_name;
        string if_path;
        if (entry.GetKind() != nkObject || !JsonString(entry, "namespace", ns_name)
            || !JsonString(entry, "interface", if_path)) continue;
        string normalized_if = SourcePathIdentity(if_path).string();
        int64_t if_size = static_cast<int64_t>(JsonInteger(JsonChild(entry, "size"), -1));
        int64_t if_mtime = static_cast<int64_t>(JsonInteger(JsonChild(entry, "mtime"), -1));
        auto cached_it = cached_interface_namespaces.find(normalized_if);
        if ((cached_it != cached_interface_namespaces.end())
            && (cached_it->second.filesize == if_size)
            && (cached_it->second.filetime == if_mtime)
            && cached_it->second.symbols)
        {
          result.namespaces[ns_name] = cached_it->second.symbols;
        }
        else
        {
          cached_interface_namespaces.erase(normalized_if);
          known_interfaces_dirty = true;
          cache_miss = true;
        }
      }
    }
    if (cache_miss && attempt == 0) continue;

    const TJsonNode * module_namespaces_arr = JsonChild(root, "moduleNamespaces");
    if (module_namespaces_arr && module_namespaces_arr->GetKind() == nkArray)
    {
      for (int index = 0; index < module_namespaces_arr->GetCount(); ++index)
      {
        const TJsonNode & name = module_namespaces_arr->Child(index);
        if (name.GetKind() == nkString) result.module_namespaces.insert(name.GetAsString());
      }
    }
    const TJsonNode * used_module_sources = JsonChild(root, "usedModuleSources");
    if (used_module_sources && used_module_sources->GetKind() == nkArray)
    {
      for (int index = 0; index < used_module_sources->GetCount(); ++index)
      {
        const TJsonNode & path = used_module_sources->Child(index);
        if (path.GetKind() == nkString) result.used_module_sources.emplace_back(path.GetAsString());
      }
    }
    const TJsonNode * source_deps = JsonChild(root, "sourceDependencies");
    if (source_deps && source_deps->GetKind() == nkArray)
    {
      for (int index = 0; index < source_deps->GetCount(); ++index)
      {
        const TJsonNode & entry = source_deps->Child(index);
        string dep_path;
        if (entry.GetKind() != nkObject || !JsonString(entry, "path", dep_path)) continue;
        SWorkerDependency dep;
        dep.path = SourcePathIdentity(dep_path).string();
        dep.filesize = static_cast<int64_t>(JsonInteger(JsonChild(entry, "size"), 0));
        dep.filetime = static_cast<int64_t>(JsonInteger(JsonChild(entry, "mtime"), 0));
        if (auto staged_it = staged_sources.find(dep.path); staged_it != staged_sources.end())
        {
          dep.staged_revision = staged_it->second.revision;
        }
        result.dependencies.push_back(std::move(dep));
      }
    }
    return result;
  }
  return {};
}

void ODqLanguageServer::PublishDiagnostics(const SDocument & document, const vector<SDiagnostic> & diagnostics)
{
  TJsonNode message(nkObject);
  message.Add("jsonrpc", "2.0");
  message.Add("method", "textDocument/publishDiagnostics");
  TJsonNode & params = message.Add("params").GetAsObject();
  params.Add("uri", document.uri);
  params.Add("version", static_cast<long long>(document.version));
  TJsonNode & json_diagnostics = params.Add("diagnostics").GetAsArray();
  for (const SDiagnostic & diagnostic : diagnostics)
  {
    int severity = diagnostic.severity == "ERROR" ? 1 : (diagnostic.severity == "WARNING" ? 2 : 3);
    int line = max(0, diagnostic.line - 1);
    int character = Utf16Column(document.text, diagnostic.line, max(0, diagnostic.column - 1));
    TJsonNode & json_diagnostic = json_diagnostics.Add().GetAsObject();
    AddRange(json_diagnostic, line, character, line, character);
    json_diagnostic.Add("severity", severity);
    json_diagnostic.Add("code", diagnostic.code);
    json_diagnostic.Add("source", "dq-comp");
    json_diagnostic.Add("message", diagnostic.message);
  }
  WriteMessage(message.GetAsJson(true));
}

void ODqLanguageServer::PublishInactiveRegions(const SDocument & document, vector<SInactiveRegion> regions)
{
  sort(regions.begin(), regions.end(), [](const SInactiveRegion & left, const SInactiveRegion & right)
  {
    return (left.start != right.start) ? (left.start < right.start) : (left.end < right.end);
  });
  vector<SInactiveRegion> merged;
  for (const SInactiveRegion & region : regions)
  {
    size_t start = min(region.start, document.text.size());
    size_t end = min(region.end, document.text.size());
    if (start >= end) continue;
    if (!merged.empty() && (start <= merged.back().end))
    {
      merged.back().end = max(merged.back().end, end);
    }
    else
    {
      merged.push_back({start, end});
    }
  }

  TJsonNode message(nkObject);
  message.Add("jsonrpc", "2.0");
  message.Add("method", "dq/inactiveRegions");
  TJsonNode & params = message.Add("params").GetAsObject();
  params.Add("uri", document.uri);
  params.Add("version", static_cast<long long>(document.version));
  TJsonNode & json_ranges = params.Add("ranges").GetAsArray();

  size_t pos = 0;
  size_t line_start = 0;
  int line = 0;
  auto advance_to = [&](size_t target, int & rline, int & rcharacter)
  {
    while (pos < target)
    {
      if (document.text[pos] == '\n')
      {
        ++line;
        line_start = pos + 1;
      }
      ++pos;
    }
    rline = line;
    rcharacter = Utf16TextWidth(string_view(document.text).substr(line_start, target - line_start));
  };

  for (const SInactiveRegion & region : merged)
  {
    int start_line = 0, start_char = 0, end_line = 0, end_char = 0;
    advance_to(region.start, start_line, start_char);
    advance_to(region.end, end_line, end_char);
    TJsonNode & range = json_ranges.Add().GetAsObject();
    AddPosition(range, "start", start_line, start_char);
    AddPosition(range, "end", end_line, end_char);
  }
  WriteMessage(message.GetAsJson(true));
}

TJsonNode ODqLanguageServer::DocumentSymbolsJson(const SDocument & document) const
{
  TJsonNode result(nkArray);
  auto it = document_symbols.find(SourcePathIdentity(document.path).string());
  if (it != document_symbols.end())
  {
    for (const SDocumentSymbol & symbol : it->second)
    {
      AddDocumentSymbol(result, document, symbol);
    }
  }
  return result;
}

TJsonNode ODqLanguageServer::SemanticTokensJson(const SDocument & document) const
{
  TJsonNode result(nkObject);
  TJsonNode & data = result.Add("data").GetAsArray();
  auto found = semantic_tokens.find(SourcePathIdentity(document.path).string());
  if (found == semantic_tokens.end()) return result;

  string_view text = document.text;
  size_t line_start = 0;
  size_t line_end = min(text.find('\n'), text.size());
  size_t previous_start = 0;
  size_t previous_end = 0;
  int line = 0;
  int previous_line = 0;
  for (const SSemanticToken & token : found->second)
  {
    // Included source can be seen by several workers. LSP ranges cannot overlap.
    if (token.start < previous_end || token.start >= text.size()) continue;
    while (token.start > line_end)
    {
      line_start = line_end + 1;
      line_end = min(text.find('\n', line_start), text.size());
      ++line;
    }
    if (token.length > line_end - token.start) continue;
    size_t base = line == previous_line ? previous_start : line_start;
    data.Add().SetAsNumber(line - previous_line);
    data.Add().SetAsNumber(Utf16TextWidth(text.substr(base, token.start - base)));
    data.Add().SetAsNumber(Utf16TextWidth(text.substr(token.start, token.length)));
    data.Add().SetAsNumber(int(token.kind));
    // Modifier bits follow the legend order (readonly, defaultLibrary).
    data.Add().SetAsNumber(token.kind == ESemanticTokenKind::Constant ? 1 :
                           token.kind == ESemanticTokenKind::BuiltinFunction ? 2 : 0);
    previous_start = token.start;
    previous_end = token.start + token.length;
    previous_line = line;
  }
  return result;
}

TJsonNode ODqLanguageServer::DefinitionJson(const SDocument & document, int line, int character) const
{
  TJsonNode result(nkArray);
  string path = SourcePathIdentity(document.path).string();
  size_t line_start = LineStart(document.text, line);
  size_t cursor = CursorOffset(document.text, line_start, character);
  if (auto references = module_references.find(path); references != module_references.end())
  {
    const SModuleReference * reference = nullptr;
    for (const SModuleReference & candidate : references->second)
    {
      if (cursor < candidate.start || cursor >= candidate.end) continue;
      // An include may be analyzed in multiple modules with different settings.
      if (reference && reference->target != candidate.target) return result;
      reference = &candidate;
    }
    if (reference)
    {
      if (reference->target.empty()) return result;
      const SDocument * target = FindOpenDocument(reference->target);
      error_code ec;
      if (!target && !filesystem::is_regular_file(reference->target, ec)) return result;
      TJsonNode & location = result.Add().GetAsObject();
      location.Add("uri", target ? target->uri : FileUri(reference->target));
      AddRange(location, 0, 0, 0, 0);
      return result;
    }
  }

  auto document_it = document_symbols.find(path);
  if (document_it == document_symbols.end()) return result;

  string name;
  size_t name_start = 0;
  if (!IdentifierAt(document, line_start, cursor, name, name_start)) return result;
  const SDocumentSymbol * target = nullptr;
  string target_owner;
  bool module_scope = (name_start >= 2) && (document.text[name_start - 2] == '@') && (document.text[name_start - 1] == '.');
  bool own_module_scope = (name_start >= 3) && (document.text[name_start - 3] == '@')
                       && (document.text[name_start - 2] == '.') && (document.text[name_start - 1] == '.');
  bool unqualified = (name_start == 0) || (document.text[name_start - 1] != '.');

  if (module_scope || own_module_scope)
  {
    target = FindRootSymbol(document_it->second, name);
  }
  else if (name_start > 0 && document.text[name_start - 1] == '.')
  {
    size_t qualifier_end = name_start - 1;
    size_t qualifier_start = qualifier_end;
    while (qualifier_start > 0 && IsIdentifierChar(document.text[qualifier_start - 1])) --qualifier_start;
    string qualifier = document.text.substr(qualifier_start, qualifier_end - qualifier_start);
    const SDocumentSymbol * compound = FindRootSymbol(document_it->second, qualifier);
    if (!compound || (compound->kind != 5 && compound->kind != 23))
    {
      string type_name = InferVariableType(document, qualifier, name_start);
      compound = FindRootSymbol(document_it->second, type_name);
    }
    if (compound) target = FindChildSymbol(*compound, name);
  }
  else
  {
    target = FindRootSymbol(document_it->second, name);
  }
  if (!target && (module_scope || unqualified))
  {
    // `@.` and unqualified lookup see the current module's merged imports.
    // Their sources are analyzed with the open document, so find a unique
    // matching top-level declaration among them.
    for (const auto & [path, symbols] : document_symbols)
    {
      const SDocumentSymbol * imported_target = FindRootSymbol(symbols, name);
      if (!imported_target) continue;
      if (target) return result;
      target = imported_target;
    }
  }
  if (!target && !own_module_scope)
  {
    // Imported interfaces retain member names but not source locations.  Their
    // direct sources are analyzed with the open document, so find a unique
    // matching member declaration there.
    for (const auto & [path, symbols] : document_symbols)
    {
      for (const SDocumentSymbol & compound : symbols)
      {
        const SDocumentSymbol * member = FindChildSymbol(compound, name);
        if (!member) continue;
        if (target) return result;
        target = member;
        target_owner = compound.name;
      }
    }

    // Overloaded imported methods are represented by their interface as
    // top-level declarations rather than compound members.
    if (!target)
    {
      for (const auto & [path, symbols] : document_symbols)
      {
        const SDocumentSymbol * imported_target = FindRootSymbol(symbols, name);
        if (!imported_target) continue;
        if (target) return result;
        target = imported_target;
      }
    }
  }
  if (!target) return result;

  const SDocument * target_document = FindOpenDocument(target->path);
  SDocument closed_document;
  if (!target_document)
  {
    ifstream input(target->path, ios::binary);
    closed_document.path = target->path;
    closed_document.uri = FileUri(target->path);
    closed_document.text.assign(istreambuf_iterator<char>(input), istreambuf_iterator<char>());
    target_document = &closed_document;
  }
  int target_line = max(0, target->line - 1);
  int target_character = DocumentSymbolNameColumn(*target_document, *target);
  if (!target_owner.empty())
  {
    string implementation_prefix = "func " + target_owner + "." + target->name;
    size_t implementation = target_document->text.find(implementation_prefix);
    if (implementation != string::npos)
    {
      target_line = int(count(target_document->text.begin(), target_document->text.begin() + implementation, '\n'));
      size_t line_start = target_document->text.rfind('\n', implementation);
      line_start = (line_start == string::npos ? 0 : line_start + 1);
      target_character = Utf16Column(target_document->text, target_line + 1,
                                     int(implementation + implementation_prefix.size() - target->name.size() - line_start));
    }
  }
  TJsonNode & location = result.Add().GetAsObject();
  location.Add("uri", target_document->uri);
  AddRange(location, target_line, target_character, target_line, target_character + Utf16TextWidth(target->name));
  return result;
}

bool ODqLanguageServer::IsWorkerCacheFresh(const SWorkerResult & cached) const
{
  if (!cached.success) return false;
  if (cached.dependencies.empty()) return false;
  for (const SWorkerDependency & dep : cached.dependencies)
  {
    auto staged_it = staged_sources.find(dep.path);
    if (staged_it != staged_sources.end())
    {
      if ((dep.staged_revision == 0) || (dep.staged_revision != staged_it->second.revision))
      {
        return false;
      }
      continue;
    }
    if (dep.staged_revision != 0) return false;
    error_code ec;
    filesystem::path disk_path(dep.path);
    if (dep.filesize == -1)
    {
      if (filesystem::exists(disk_path, ec) || ec) return false;
      continue;
    }
    uintmax_t size = filesystem::file_size(disk_path, ec);
    if (ec || int64_t(size) != dep.filesize) return false;
    auto filetime = filesystem::last_write_time(disk_path, ec);
    if (ec || FileTimeTicks(filetime) != dep.filetime) return false;
  }
  return true;
}

void ODqLanguageServer::Reanalyze()
{
  filesystem::path manifest;
  filesystem::path build_root;
  unordered_map<string, vector<SDiagnostic>> all_diagnostics;
  unordered_map<string, vector<SDocumentSymbol>> all_document_symbols;
  unordered_map<string, vector<SModuleReference>> all_module_references;
  unordered_map<string, vector<SInactiveRegion>> all_inactive_regions;
  unordered_map<string, vector<SSemanticToken>> all_semantic_tokens;
  unordered_map<string, SSymbolListPtr> all_namespaces;
  unordered_map<string, unordered_map<string, SSymbolListPtr>> all_document_local_namespaces;
  unordered_set<string> all_module_namespaces;
  if (StageDocuments(manifest, build_root))
  {
    vector<filesystem::path> analysis_sources;
    unordered_set<string> analysis_paths;
    for (const auto & [uri, document] : documents)
    {
      if ((document.path.extension() == ".dq") && analysis_paths.insert(SourcePathIdentity(document.path).string()).second)
      {
        analysis_sources.push_back(document.path);
      }
    }
    size_t open_document_count = analysis_sources.size();
    for (size_t source_index = 0; source_index < analysis_sources.size(); ++source_index)
    {
      string norm_source = SourcePathIdentity(analysis_sources[source_index]).string();
      auto cache_it = worker_cache.find(norm_source);
      if ((cache_it == worker_cache.end()) || !IsWorkerCacheFresh(cache_it->second))
      {
        worker_cache[norm_source] = RunWorker(analysis_sources[source_index], manifest, build_root);
        cache_it = worker_cache.find(norm_source);
      }
      const SWorkerResult & worker_result = cache_it->second;
      for (const SDiagnostic & diagnostic : worker_result.diagnostics)
      {
        all_diagnostics[diagnostic.path].push_back(diagnostic);
      }
      for (const SDocumentSymbol & symbol : worker_result.document_symbols)
      {
        all_document_symbols[symbol.path].push_back(symbol);
      }
      for (const auto & [origin, references] : worker_result.module_references)
      {
        auto & all_references = all_module_references[origin];
        all_references.insert(all_references.end(), references.begin(), references.end());
      }
      for (const auto & [path, regions] : worker_result.inactive_regions)
      {
        auto & combined = all_inactive_regions[path];
        combined.insert(combined.end(), regions.begin(), regions.end());
      }
      for (const auto & [path, tokens] : worker_result.semantic_tokens)
      {
        auto & combined = all_semantic_tokens[path];
        combined.insert(combined.end(), tokens.begin(), tokens.end());
      }
      for (const auto & [ns_name, ns_symbols] : worker_result.namespaces)
      {
        if ((ns_name == ".") || (ns_name == ".."))
        {
          all_document_local_namespaces[norm_source][ns_name] = ns_symbols;
        }
        all_namespaces[ns_name] = ns_symbols;
      }
      all_module_namespaces.insert(worker_result.module_namespaces.begin(), worker_result.module_namespaces.end());
      if (source_index < open_document_count)
      {
        for (const filesystem::path & source : worker_result.used_module_sources)
        {
          filesystem::path normalized_source = SourcePathIdentity(source);
          if ((normalized_source.extension() == ".dq") && analysis_paths.insert(normalized_source.string()).second)
          {
            analysis_sources.push_back(std::move(normalized_source));
          }
        }
      }
    }
  }
  document_symbols = std::move(all_document_symbols);
  module_references = std::move(all_module_references);
  for (auto & [path, tokens] : all_semantic_tokens)
  {
    sort(tokens.begin(), tokens.end(), [](const SSemanticToken & left, const SSemanticToken & right)
    {
      return left.start < right.start;
    });
  }
  semantic_tokens = std::move(all_semantic_tokens);
  namespaces = std::move(all_namespaces);
  document_local_namespaces = std::move(all_document_local_namespaces);
  module_namespaces = std::move(all_module_namespaces);
  for (const auto & [uri, document] : documents)
  {
    string identity = SourcePathIdentity(document.path).string();
    auto it = all_diagnostics.find(identity);
    PublishDiagnostics(document, it == all_diagnostics.end() ? vector<SDiagnostic>() : it->second);
    auto inactive_it = all_inactive_regions.find(identity);
    PublishInactiveRegions(document, inactive_it == all_inactive_regions.end()
                                         ? vector<SInactiveRegion>() : inactive_it->second);
  }
}

static int DocumentSymbolToCompletionKind(int kind)
{
  switch (kind)
  {
    case 12: return 3; // Function
    case 13: return 6; // Variable
    case 14: return 21; // Constant
    case 7:  return 10; // Property
    case 10: return 13; // Enum
    case 5:  return 7; // Class
    case 23: return 22; // Struct
  }
  return 6; // Variable default
}

void ODqLanguageServer::Handle(const TJsonNode & request)
{
  string method;
  if (!JsonString(request, "method", method))
  {
    if (IsRequest(request)) RespondError(&request, -32600, "Invalid Request");
    return;
  }
  const TJsonNode * params = JsonChild(request, "params");
  if (params && params->GetKind() != nkObject) params = nullptr;
  if (method == "initialize")
  {
    if (!IsRequest(request)) return;
    if (initialize_received)
    {
      if (IsRequest(request)) RespondError(&request, -32600, "Initialize request already received");
      return;
    }
    initialize_received = true;
    TJsonNode result(nkObject);
    TJsonNode & capabilities = result.Add("capabilities").GetAsObject();
    capabilities.Add("positionEncoding", "utf-16");
    TJsonNode & text_document_sync = capabilities.Add("textDocumentSync").GetAsObject();
    text_document_sync.Add("openClose", true);
    text_document_sync.Add("change", 1);
    text_document_sync.Add("save").GetAsObject().Add("includeText", false);
    capabilities.Add("documentSymbolProvider", true);
    capabilities.Add("definitionProvider", true);
    TJsonNode & semantic_provider = capabilities.Add("semanticTokensProvider").GetAsObject();
    semantic_provider.Add("full", true);
    TJsonNode & legend = semantic_provider.Add("legend").GetAsObject();
    TJsonNode & token_types = legend.Add("tokenTypes").GetAsArray();
    for (const char * name : {"variable", "property", "enumMember", "type", "function", "keyword"}) token_types.Add().SetAsString(name);
    TJsonNode & modifiers = legend.Add("tokenModifiers").GetAsArray();
    for (const char * name : {"readonly", "defaultLibrary"}) modifiers.Add().SetAsString(name);
    TJsonNode & completion_provider = capabilities.Add("completionProvider").GetAsObject();
    completion_provider.Add("resolveProvider", false);
    TJsonNode & trigger_characters = completion_provider.Add("triggerCharacters").GetAsArray();
    trigger_characters.Add().SetAsString(".");
    trigger_characters.Add().SetAsString("@");
    result.Add("serverInfo").GetAsObject().Add("name", "dq-comp");
    Respond(request, std::move(result));
    return;
  }
  if (method == "initialized")
  {
    if (initialize_received && !shutdown_requested)
    {
      initialized = true;
      analysis_dirty = true;
    }
    return;
  }
  if (method == "shutdown")
  {
    if (!IsRequest(request)) return;
    if (!initialize_received)
    {
      if (IsRequest(request)) RespondError(&request, -32002, "Server not initialized");
      return;
    }
    FlushPendingAnalysis();
    shutdown_requested = true;
    TJsonNode result(nkNull);
    Respond(request, std::move(result));
    return;
  }
  if (method == "exit")
  {
    exit_status = shutdown_requested ? 0 : 1;
    should_exit = true;
    return;
  }
  if ((method == "$/setTrace") || (method == "$/cancelRequest")) return;
  if (!initialize_received || !initialized)
  {
    if (IsRequest(request)) RespondError(&request, -32002, "Server not initialized");
    return;
  }
  if (shutdown_requested)
  {
    if (IsRequest(request)) RespondError(&request, -32600, "Server is shut down");
    return;
  }
  if (!params || ((method != "textDocument/didOpen") && (method != "textDocument/didChange")
                  && (method != "textDocument/didClose") && (method != "textDocument/didSave")
                  && (method != "textDocument/documentSymbol") && (method != "textDocument/completion")
                  && (method != "textDocument/definition") && (method != "textDocument/semanticTokens/full")))
  {
    if (IsRequest(request)) RespondError(&request, -32601, "Method not found");
    return;
  }

  if (IsRequest(request)) FlushPendingAnalysis();

  const TJsonNode * text_document = JsonChild(*params, "textDocument");
  if (!text_document || text_document->GetKind() != nkObject) return;
  string uri;
  if (!JsonString(*text_document, "uri", uri)) return;
  if (method == "textDocument/semanticTokens/full")
  {
    auto it = documents.find(uri);
    if (it == documents.end()) Respond(request, TJsonNode(nkNull));
    else Respond(request, SemanticTokensJson(it->second));
    return;
  }
  if (method == "textDocument/documentSymbol")
  {
    auto it = documents.find(uri);
    TJsonNode result = it == documents.end() ? TJsonNode(nkArray) : DocumentSymbolsJson(it->second);
    Respond(request, std::move(result));
    return;
  }
  if (method == "textDocument/definition")
  {
    const TJsonNode * position = JsonChild(*params, "position");
    if (!position || position->GetKind() != nkObject)
    {
      TJsonNode result(nkArray);
      Respond(request, std::move(result));
      return;
    }
    int line = int(JsonInteger(JsonChild(*position, "line"), 0));
    int character = int(JsonInteger(JsonChild(*position, "character"), 0));
    auto it = documents.find(uri);
    TJsonNode result = it == documents.end() ? TJsonNode(nkArray) : DefinitionJson(it->second, line, character);
    Respond(request, std::move(result));
    return;
  }
  if (method == "textDocument/completion")
  {
    auto it = documents.find(uri);
    if (it == documents.end())
    {
      TJsonNode result(nkArray);
      Respond(request, std::move(result));
      return;
    }
    const SDocument & document = it->second;
    const TJsonNode * position = JsonChild(*params, "position");
    if (position && position->GetKind() != nkObject) position = nullptr;
    int line = position ? int(JsonInteger(JsonChild(*position, "line"), 0)) : 0;
    int character = position ? int(JsonInteger(JsonChild(*position, "character"), 0)) : 0;
    
    size_t line_start = LineStart(document.text, line);
    size_t cursor = CursorOffset(document.text, line_start, character);
    size_t prefix_start = cursor;
    while (prefix_start > line_start && IsIdentifierChar(document.text[prefix_start - 1]))
    {
      prefix_start--;
    }
    
    string scope_name = "..";
    if (prefix_start > line_start && document.text[prefix_start - 1] == '.')
    {
      size_t dot_pos = prefix_start - 1;
      if (dot_pos > line_start && document.text[dot_pos - 1] == '@')
      {
        scope_name = ".";
      }
      else
      {
        size_t ns_start = dot_pos;
        while (ns_start > line_start && IsIdentifierChar(document.text[ns_start - 1]))
        {
          ns_start--;
        }
        if (ns_start < dot_pos) scope_name = document.text.substr(ns_start, dot_pos - ns_start);
      }
    }
    else if (prefix_start > line_start && document.text[prefix_start - 1] == '@')
    {
       // complete namespace names if they type '@'
       TJsonNode result(nkArray);
       for (const auto & [ns_name, _] : namespaces)
       {
         if (ns_name == "." || ns_name == "..") continue;
         AddCompletionItem(result, ns_name, 9); // 9 = Module/Namespace
       }
       Respond(request, std::move(result));
       return;
    }
    
    TJsonNode result(nkArray);
    string path = SourcePathIdentity(document.path).string();
    const auto local_namespaces = document_local_namespaces.find(path);
    auto find_namespace = [&](const string & ns_name) -> const vector<SDocumentSymbol> *
    {
      if ((ns_name == ".") || (ns_name == ".."))
      {
        if (local_namespaces != document_local_namespaces.end())
        {
          auto local_it = local_namespaces->second.find(ns_name);
          if (local_it != local_namespaces->second.end()) return local_it->second.get();
        }
      }
      auto it = namespaces.find(ns_name);
      return it == namespaces.end() ? nullptr : it->second.get();
    };
    if (scope_name == "..")
    {
      // Unqualified lookup contains the merged core scopes and every module imported with `use`.
      // Keep type member scopes out: they are recorded in `namespaces` too for member completion.
      unordered_set<string> completed_names;
      auto add_symbol = [&](const string & name, int kind)
      {
        if (completed_names.insert(name).second) AddCompletionItem(result, name, DocumentSymbolToCompletionKind(kind));
      };
      auto add_symbols = [&](const vector<SDocumentSymbol> * symbols)
      {
        if (!symbols) return;
        for (const auto & symbol : *symbols)
        {
          add_symbol(symbol.name, symbol.kind);
        }
      };
      auto add_parameters = [&](const SDocumentSymbol & symbol)
      {
        bool in_body = false;
        for (const auto & body : symbol.bodies)
        {
          if (body.path == path && body.start <= cursor && cursor <= body.end)
          {
            in_body = true;
            for (const string & name : body.parameters) add_symbol(name, 13); // Variable
          }
        }
        return in_body;
      };

      if (auto worker = worker_cache.find(path); worker != worker_cache.end())
      {
        for (const SDocumentSymbol & symbol : worker->second.document_symbols)
        {
          add_parameters(symbol);
          for (const SDocumentSymbol & member : symbol.children)
          {
            if (add_parameters(member))
            {
              add_symbols(&symbol.children);
              for (const auto & [name, kind] : symbol.inherited_members) add_symbol(name, kind);
            }
          }
        }
      }
      const char* merged_scopes[] = { "..", ".", "dq", "def" };
      for (const char* ns : merged_scopes)
      {
        add_symbols(find_namespace(ns));
      }
      vector<string> used_module_scopes(module_namespaces.begin(), module_namespaces.end());
      std::sort(used_module_scopes.begin(), used_module_scopes.end());
      for (const string & ns : used_module_scopes)
      {
        add_symbols(find_namespace(ns));
      }
    }
    else
    {
      const vector<SDocumentSymbol> * symbols = nullptr;
      string inferred_type = InferVariableType(document, scope_name, cursor);
      if (!inferred_type.empty()) symbols = find_namespace(inferred_type);
      if (!symbols)
      {
        const vector<SDocumentSymbol> * scope_symbols = find_namespace(scope_name);
        if (scope_symbols)
        {
          for (const SDocumentSymbol & symbol : *scope_symbols)
          {
            if ((symbol.name == scope_name) && !symbol.type_name.empty())
            {
              symbols = find_namespace(symbol.type_name);
              break;
            }
          }
          if (!symbols) symbols = scope_symbols;
        }
      }
      
      if (symbols)
      {
        for (const auto & symbol : *symbols)
        {
          AddCompletionItem(result, symbol.name, DocumentSymbolToCompletionKind(symbol.kind));
        }
      }
    }
    Respond(request, std::move(result));
    return;
  }
  if (method == "textDocument/didSave")
  {
    if (documents.contains(uri))
    {
      analysis_dirty = true;
    }
    return;
  }
  if (method == "textDocument/didClose")
  {
    auto it = documents.find(uri);
    if (it != documents.end()) PublishDiagnostics(it->second, vector<SDiagnostic>());
    documents.erase(uri);
    analysis_dirty = true;
    return;
  }
  string path = FilePathFromUri(uri);
  if (path.empty()) return;
  const TJsonNode * text_value = nullptr;
  if (method == "textDocument/didOpen") text_value = JsonChild(*text_document, "text");
  else
  {
    const TJsonNode * changes = JsonChild(*params, "contentChanges");
    if (changes && changes->GetKind() == nkArray && changes->GetCount() > 0)
    {
      const TJsonNode & change = changes->Child(0);
      if (change.GetKind() == nkObject) text_value = JsonChild(change, "text");
    }
  }
  if (!text_value || text_value->GetKind() != nkString) return;
  SDocument & document = documents[uri];
  document.uri = uri;
  document.path = filesystem::path(path);
  document.text = text_value->GetAsString();
  document.revision = ++document_revision;
  document.version = JsonInteger(JsonChild(*text_document, "version"), document.version + 1);
  analysis_dirty = true;
}

int RunDqLanguageServer()
{
#if defined(_WIN32)
  // LSP framing and payloads are byte-oriented.  In text mode the Windows CRT
  // expands the explicit CRLF framing written by WriteMessage().
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
#endif

  ODqLanguageServer server;
  return server.Run();
}
