/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    scf_dq.cpp
 * authors: nvitya
 * created: 2026-01-31
 * brief:
 */

// scf_dq.cpp
// principles and some algorithms taken from strparseobj: github....

#include "string.h"
#include "math.h"

#include <cctype>
#include <fstream>
#include <print>
#include <format>
#include <filesystem>
#include <algorithm>

#include "scf_dq.h"
#include "named_scopes.h"
#include "scope_defines.h"
#include "scope_builtins.h"

#include "dqc.h"
#include "dq_utils.h"
#include "module_path.h"
#include "source_overlay.h"

//---------------------------------------------------------

static bool IsValidLinkLibName(const string & aname)
{
  if (aname.empty())
  {
    return false;
  }

  for (char c : aname)
  {
    if (    ((c >= 'A') && (c <= 'Z'))
         || ((c >= 'a') && (c <= 'z'))
         || ((c >= '0') && (c <= '9'))
         || ('_' == c)
         || ('-' == c)
         || ('.' == c)
         || ('+' == c) )
    {
      continue;
    }

    return false;
  }

  return true;
}

OScFeederDq::OScFeederDq()
{
}

OScFeederDq::~OScFeederDq()
{
  // free the conditional chain
  while (curcond)
  {
    OScfCondition * p = curcond->parent;
    delete curcond;
    curcond = p;
  }

  Reset();
}

int OScFeederDq::Init(const string afilename)
{
  super::Init(afilename);

  main_source_path = AbsNormPath(afilename);
  header_source_path = main_source_path;
  header_source_path.replace_extension(".dqh");
  curfile = LoadFile(main_source_path);
  if (!curfile)
  {
    return 1;
  }
  if (!AddSourceDependency(curfile))
  {
    return 1;
  }

  SetCurPos(curfile, curfile->pstart);

  return 0;
}

void OScFeederDq::Reset()
{
  super::Reset();

  while (curcond)
  {
    OScfCondition * p = curcond->parent;
    delete curcond;
    curcond = p;
  }

  for (OScFile * f : scfiles)
  {
    delete f;
  }

  scfiles.clear();
  returnpos.clear();
  source_dependencies.clear();
  inactive_regions.clear();
  main_source_path.clear();
  header_source_path.clear();
  inactive_code = false;
  inactive_region_file = nullptr;
  inactive_region_start = 0;
  preproc_closer_brace = true;
  directive_expr_mode = false;
  implementation_section = false;
  asm_mode = false;
}

OScFile * OScFeederDq::LoadFile(const filesystem::path & filename)
{
  filesystem::path fullpath = AbsNormPath(filename);

  // check if already loaded
  for (OScFile * fs : scfiles)
  {
    if (filesystem::path(fs->fullpath) == fullpath)
    {
      ++fs->usagecount;  // increment usage count for #{include_once}
      return fs;
    }
  }

  OScFile * f = new OScFile();
  if (!f->Load(fullpath.filename().string(), fullpath.string()))
  {
    print("Error loading file: \"{}\"!\n", fullpath.string());

    delete f;
    return nullptr;
  }

  if (g_opt.verblevel >= VERBLEVEL_INFO)
  {
    print("File \"{}\" loaded: {} bytes\n", fullpath.string(), f->length);
  }

  scfiles.push_back(f);
  f->index = scfiles.size() - 1;
  return f;
}

bool OScFeederDq::ResolveSourcePath(const string & source_text, filesystem::path & rpath) const
{
  string package_name;
  filesystem::path package_root;
  filesystem::path candidate;
  if (source_text.starts_with("./") || source_text.starts_with("../") || source_text.starts_with("^/"))
  {
    if (!OModulePath::FindPackage(curfile->fullpath, package_name, package_root)) return false;
    candidate = source_text.starts_with("^/") ? package_root / source_text.substr(2)
                                              : filesystem::path(curfile->fullpath).parent_path() / source_text;
  }
  else
  {
    size_t separator = source_text.find('/');
    if (separator == string::npos || separator == 0) return false;
    package_name = source_text.substr(0, separator);
    if (!OModulePath::ResolvePackageRoot(package_name, g_opt.packages, package_root)) return false;
    filesystem::path relative_path(source_text.substr(separator + 1));
    if (relative_path.empty() || relative_path.is_absolute()) return false;
    for (const auto & component : relative_path)
    {
      if (component == ".." || component == ".") return false;
    }
    candidate = package_root / relative_path;
  }

  string owner;
  filesystem::path root;
  rpath = SourcePathIdentity(candidate);
  return OModulePath::FindPackage(rpath, owner, root) && owner == package_name;
}

bool OScFeederDq::AddSourceDependency(const filesystem::path & path)
{
  filesystem::path fullpath = AbsNormPath(path);
  string filename = fullpath.string();
  for (const SSourceDependency & dep : source_dependencies)
  {
    if (dep.filename == filename) return true;
  }

  SSourceDependency dep;
  dep.filename = filename;
  if (!g_source_overlay.GetMetadata(fullpath, dep.filesize, dep.filetime)) return false;
  source_dependencies.push_back(dep);
  return true;
}

bool OScFeederDq::AddSourceDependency(const OScFile * file)
{
  if (!file) return false;
  filesystem::path fullpath(file->fullpath);
  string filename = fullpath.lexically_normal().string();
  for (const SSourceDependency & dep : source_dependencies)
  {
    if (dep.filename == filename) return true;
  }

  SSourceDependency dep;
  dep.filename = filename;
  dep.filesize = file->length;
  dep.filetime = file->filetime;
  source_dependencies.push_back(dep);
  return true;
}

void OScFeederDq::SkipWhite(bool alookahead)
{
  // jumps to the next normal token while:
  //  - processes the #{include } directives
  //  - processes the #{if...} directives, skipping inactive branches

  // this is a pretty complex function

repeat_skip:  // jumped here when returning from an include

  while (curp < bufend)
  {
    // Only line-form directive expressions stop at the physical line ending.
    SkipSpaces(!directive_expr_mode || preproc_closer_brace);

    // Comments are whitespace.  Keep the end line of the last real token so
    // statement-boundary checks can still see newlines crossed by a comment.
    int last_code_token_end_line = last_token_end_line;

    if (curp >= bufend)
    {
      break;  // end of current file
    }

    // Optional syntax must not evaluate the next statement's directives before
    // the parser has registered the current declaration in its enclosing scope.
    if (alookahead && curline > last_code_token_end_line && *curp == '#'
        && (curp + 1 >= bufend || curp[1] != '{'))
    {
      return;
    }

    if (CheckSymbol("//")) // single line comment
    {
      ReadTo("\n\r");
      last_token_end_line = last_code_token_end_line;
    }
    else if (CheckSymbol("/*"))  // multi-line comment start
    {
      // search for the end
      if (SearchPattern("*/", true))
      {
        // closing marker found
      }
      else
      {
        // the closing was not found in this file, jump to the end
        curp = curfile->pend;
        RecalcCurLineCol();
      }
      last_token_end_line = last_code_token_end_line;
    }
    else if (directive_expr_mode)
    {
      return;
    }
    else if (CheckSymbol("#"))  // compiler directive
    {
      bool saved_ppc_brace = preproc_closer_brace;
      ParseDirective();
      preproc_closer_brace = saved_ppc_brace;
    }
    else // should be a normal token then
    {
      if (not inactive_code)
      {
        return; // active token found
      }
      else
      {
        if (asm_mode)
        {
          SkipInactiveAsmCode();
        }
        else
        {
          SkipInactiveCode();  // might return early to let the SkipWhite() to process some parts
        }
        RecalcCurCol();
      }
    }
  } // while

  if (!directive_expr_mode && curp >= bufend)
  {
    EndInactiveRegion(curfile, bufend);
  }

  if (!directive_expr_mode && returnpos.size() > 0) // is there any return position recorded ?
  {
    OScPosition rpos = returnpos.back();
    returnpos.pop_back();
    SetCurPos(rpos);
    // The include directive's line break separates the included text from
    // the following statement, even if the included file has no final EOL.
    last_token_end_line = max(0, curline - 1);

    goto repeat_skip;
  }

  return;
}

bool OScFeederDq::LineEndsBeforeNextToken() const
{
  const char * p = curp;
  while (p < bufend)
  {
    if ((*p == ' ') || (*p == '\t'))
    {
      ++p;
      continue;
    }
    if ((*p == '\r') || (*p == '\n'))
    {
      return true;
    }
    if ((p + 1 < bufend) && (p[0] == '/') && (p[1] == '/'))
    {
      return true;
    }
    if ((p + 1 < bufend) && (p[0] == '/') && (p[1] == '*'))
    {
      p += 2;
      while (p < bufend)
      {
        if ((*p == '\r') || (*p == '\n'))
        {
          return true;
        }
        if ((p + 1 < bufend) && (p[0] == '*') && (p[1] == '/'))
        {
          p += 2;
          break;
        }
        ++p;
      }
      continue;
    }
    return false;
  }
  return true;
}

void OScFeederDq::SkipInactiveAsmCode()
{
  // Assembly recognizes directives only at the start of a physical
  // line. Skip the rest of this inactive assembly line without treating an
  // operand such as "#1" as a directive.
  char * p = curp;
  while (p < bufend)
  {
    if ((*p == '\r') || (*p == '\n'))
    {
      curp = p;
      ReadLine();
      return;
    }

    if (((*p == '\'') || (*p == '"')))
    {
      char quote = *p++;
      while (p < bufend && *p != quote && *p != '\r' && *p != '\n')
      {
        if ((*p == '\\') && (p + 1 < bufend)) ++p;
        ++p;
      }
      if ((p < bufend) && (*p == quote)) ++p;
      continue;
    }

    if ((p + 1 < bufend) && (p[0] == '/') && (p[1] == '/'))
    {
      curp = p + 2;
      ReadTo("\r\n");
      return;
    }

    if ((p + 1 < bufend) && (p[0] == '/') && (p[1] == '*'))
    {
      int start_line = curline;
      curp = p + 2;
      if (!SearchPattern("*/", true))
      {
        curp = bufend;
        RecalcCurLineCol();
        return;
      }
      p = curp;
      if (curline != start_line)
      {
        return; // let SkipWhite process the new physical line
      }
      continue;
    }

    ++p;
  }

  curp = p;
  RecalcCurLineCol();
}

bool OScFeederDq::ReadAsmText(string & rtext)
{
  rtext.clear();
  if (curp >= bufend)
  {
    return false;
  }

  char * p = curp;
  while (p < bufend)
  {
    if ((*p == '\r') || (*p == '\n'))
    {
      rtext.push_back('\n');
      curp = p;
      ReadLine();
      return true;
    }

    if ((*p == '\'') || (*p == '"'))
    {
      char quote = *p;
      rtext.push_back(*p++);
      while (p < bufend && *p != quote && *p != '\r' && *p != '\n')
      {
        if ((*p == '\\') && (p + 1 < bufend))
        {
          rtext.push_back(*p++);
        }
        rtext.push_back(*p++);
      }
      if ((p < bufend) && (*p == quote)) rtext.push_back(*p++);
      continue;
    }

    if ((p + 1 < bufend) && (p[0] == '/') && (p[1] == '/'))
    {
      while (p < bufend && *p != '\r' && *p != '\n') ++p;
      continue;
    }

    if ((p + 1 < bufend) && (p[0] == '/') && (p[1] == '*'))
    {
      if (!rtext.empty() && rtext.back() != ' ' && rtext.back() != '\n') rtext.push_back(' ');
      p += 2;
      bool crossed_line = false;
      while (p < bufend)
      {
        if ((p + 1 < bufend) && (p[0] == '*') && (p[1] == '/'))
        {
          p += 2;
          break;
        }
        if ((*p == '\r') || (*p == '\n'))
        {
          rtext.push_back('\n');
          crossed_line = true;
          if ((*p == '\r') && (p + 1 < bufend) && (p[1] == '\n')) ++p;
        }
        ++p;
      }
      curp = p;
      RecalcCurLineCol();
      if (crossed_line)
      {
        return true; // restart classification at the new physical line
      }
      continue;
    }

    rtext.push_back(*p++);
  }

  curp = p;
  RecalcCurLineCol();
  return !rtext.empty();
}

void OScFeederDq::SkipInactiveCode()  // for an inactive #{if...} branch, called only from SkipWhite()
{
  // #{if...} and #{endif} must be handled correctly
  // handle strings like var s : str = "My #{ifdef WINDOWS} value";

  while (curp < bufend)
  {
    if (not ReadTo("\"\'#/"))  // skip to: directive start, string start, comment start
    {
      // file/include end reached
      return; // return to the SkipWhite() to handle this
    }

    // / | " | ' | #  was found, not consumed

    if (('"' == *curp) or ('\'' == *curp))  // string start ?
    {
      string s;
      if (not ReadQuotedString(s)) // try to consume the string
      {
        ++curp;  // if string closing was not found skip the string starter
      }

      continue;
    }

    // Call CheckSymbol with consume=false, to not consume the symbols

    if (CheckSymbol("#", false))  // directive
    {
      return;  // return to the SkipWhite() to handle this
    }

    // ony the '/' remained

    if (CheckSymbol("//", false)) // single line comment
    {
      return;  // return to the SkipWhite() to handle this
    }

    if (CheckSymbol("/*", false)) // multi-line comment
    {
      return;  // return to the SkipWhite() to handle this
    }

    ++curp;  // otherwise: skip this char ('/')
  }
}

void OScFeederDq::ParseDirective()
{
  // "#" is already consumed
  // Examples:
  //   #include "filename.dq"
  //   #{if ... }

  string sid;

  // the prevpos was already set pointint the beginning of the "# " symbol
  scpos_start_directive.Assign(prevpos);  // save the start of the directive. prevpos saved in the CheckSymbol()

  SkipSpaces(false); // do not use SkipWhite() here !

  if (CheckSymbol("{"))
  {
    preproc_closer_brace = true;
    SkipSpaces();
  }
  else
  {
    preproc_closer_brace = false; // line end then
  }

  // some keyword must come here
  if (not ReadIdentifier(sid))
  {
    PreprocError2(DQERR_CDIR_KW_MISSING);
    return;
  }

  // process the directive...

  if (CheckConditionals(sid))  // ifdef, if, else, etc
  {

  }
  else if (inactive_code)
  {
    // ignore the directives in the inactive code
    if (not FindDirectiveEnd(true))
    {
      return;
    }
  }
  else if ("define" == sid)
  {
    ParseDirectiveDefine();
  }
  else if ("error" == sid || "warning" == sid)
  {
    g_compiler->ParseDirectiveMessage(scpos_start_directive, sid);
    FindDirectiveEnd();
  }
  else if ("include" == sid)
  {
    ParseDirectiveInclude(); // already contains end
  }
  else if ("srcdep" == sid)
  {
    ParseDirectiveSourceDependency();
  }
  else if ("linklib" == sid)
  {
    ParseDirectiveLinkLib();
  }
  else if ("include_once" == sid)
  {
    FindDirectiveEnd();
    if (curfile->usagecount > 1)
    {
      // skip to the end
      curp = bufend;

      if (g_opt.verblevel >= VERBLEVEL_DEBUG)
      {
        print("{}: ", scpos_start_directive.Format());
        print("include_once found, returning from the include now\n");
      }
    }
  }
  else  // unknown
  {
    PreprocError2(DQERR_CDIR_UNKNOWN, sid);
    return;
  }
}

void OScFeederDq::ParseDirectiveDefine()
{
  // #define DEFNAME
  // note: include already consumed!

  string sid;

  SkipSpaces();

  // identifier must come here
  if (not ReadIdentifier(sid))
  {
    PreprocError2(DQERR_CDIR_DEF_ID_MISSING);
    return;
  }
  const OScPosition name_pos = prevpos;

  // Override the source code position, to point to the #define ... statement start
  g_compiler->errorpos = &scpos_start_directive;
  OValSymConst * defineval = g_compiler->ParseDefineConst(scpos_start_directive, sid);
  if (defineval)
  {
    g_module->RecordDeclaration(name_pos, defineval);
    g_module->DeclareDefine(!implementation_section, defineval);
  }
  FindDirectiveEnd();
  g_compiler->errorpos = nullptr;  // return to the default error position (statement start)
}

void OScFeederDq::ParseDirectiveLinkLib()
{
  // #linklib("name") or #linklib('name')
  // note: linklib already consumed

  string libname;

  SkipSpaces(false);
  if (not CheckSymbol("("))
  {
    PreprocError2(DQERR_CDIR_LINKLIB_SYNTAX);
    return;
  }

  SkipSpaces(false);
  if (not ReadQuotedString(libname))
  {
    PreprocError2(DQERR_CDIR_LINKLIB_SYNTAX);
    return;
  }

  SkipSpaces(false);
  if (not CheckSymbol(")"))
  {
    PreprocError2(DQERR_CDIR_LINKLIB_SYNTAX);
    return;
  }

  if (not IsValidLinkLibName(libname))
  {
    PreprocError2(DQERR_CDIR_LINKLIB_INVALID, libname);
    return;
  }

  if (not FindDirectiveEnd())
  {
    return;
  }

  if (g_opt.link_libraries.end() == find(g_opt.link_libraries.begin(), g_opt.link_libraries.end(), libname))
  {
    g_opt.link_libraries.push_back(libname);
  }

  if (g_opt.verblevel >= VERBLEVEL_INFO)
  {
    print("{}: ", scpos_start_directive.Format());
    print("Linking library ({})\n", libname);
  }
}

void OScFeederDq::ParseDirectiveInclude()
{
  // #include "filename.dqi" or #include header
  // note: include already consumed!

  string sfname;
  bool include_header = false;

  SkipSpaces(false);

  string include_kind;
  if (ReadIdentifier(include_kind, false))
  {
    if ("header" != include_kind)
    {
      PreprocError2(DQERR_CDIR_INC_FN_MISSING);
      return;
    }
    ReadIdentifier(include_kind);
    include_header = true;
  }
  else if (!g_compiler->ParseDirectiveString(scpos_start_directive, sfname, DQERR_CDIR_INC_FN_MISSING))
  {
    FindDirectiveEnd();
    return;
  }

  if (not FindDirectiveEnd())
  {
    return;
  }

  filesystem::path include_path;
  if (include_header)
  {
    if (implementation_section || (filesystem::path(curfile->fullpath).extension() == ".dqh"))
    {
      PreprocError2(DQERR_CDIR_INC_HEADER_INVALID, nullptr, false);
      return;
    }
    include_path = header_source_path;
    sfname = include_path.string();
  }
  else if (sfname.find('/') == string::npos)
  {
    PreprocError2(DQERR_CDIR_INC_LOCAL_PREFIX, nullptr, false);
    return;
  }
  else if (!ResolveSourcePath(sfname, include_path))
  {
    PreprocError2(DQERR_CDIR_INC_LOADING, sfname, nullptr, false);
    return;
  }

  if (g_opt.verblevel >= VERBLEVEL_INFO)
  {
    print("{}: ", scpos_start_directive.Format());
    print("Including ({})\n", include_path.string());
  }

  OScFile * incfile = LoadFile(include_path);
  if (!incfile)
  {
    PreprocError2(DQERR_CDIR_INC_LOADING, sfname, nullptr, false);
    return;
  }
  if (!implementation_section && !AddSourceDependency(incfile))
  {
    PreprocError2(DQERR_CDIR_INC_LOADING, sfname, nullptr, false);
    return;
  }

  // push return position

  OScPosition  retpos;
  SaveCurPos(retpos);            // save the current position (pointing after the directive)
  returnpos.push_back(retpos);   // add to the return stack

  // switch to the include
  SetCurPos(incfile, incfile->pstart);
}

void OScFeederDq::ParseDirectiveSourceDependency()
{
  string source_name;
  SkipSpaces(false);
  if (!ReadQuotedString(source_name))
  {
    PreprocError2(DQERR_CDIR_SRCDEP_SYNTAX);
    return;
  }
  if (!FindDirectiveEnd()) return;
  if (implementation_section)
  {
    PreprocError2(DQERR_CDIR_SRCDEP_PLACEMENT, nullptr, false);
    return;
  }

  filesystem::path source_path;
  if (!ResolveSourcePath(source_name, source_path) || !AddSourceDependency(source_path))
  {
    PreprocError2(DQERR_CDIR_SRCDEP_LOADING, source_name, nullptr, false);
    return;
  }

  if (g_opt.verblevel >= VERBLEVEL_INFO)
  {
    print("{}: Source dependency ({})\n", scpos_start_directive.Format(), source_path.string());
  }
}

void OScFeederDq::PreprocError2(const TDiagDefErr & adiag, string_view par1, string_view par2, string_view par3, OScPosition *ascpos, bool atryrecover)
{
  OScPosition * epos = ascpos;
  if (!epos)  epos = &scpos_start_directive;

  g_compiler->Error(adiag, par1, par2, par3, epos);

  // try to recover
  if (atryrecover)
  {
    if (preproc_closer_brace)
    {
      if (ReadToChar('}')) // find the closing
      {
        CheckSymbol("}"); // consume
      }
    }
    else // line end
    {
      if (ReadTo("\r\n"))
      {
        SkipSpaces(true);
      }
    }
  }
}

void OScFeederDq::PreprocError2(const TDiagDefErr & adiag, string_view par1, string_view par2, OScPosition * ascpos, bool atryrecover)
{
  PreprocError2(adiag, par1, par2, "", ascpos, atryrecover);
}

void OScFeederDq::PreprocError2(const TDiagDefErr & adiag, string_view par1, OScPosition * ascpos, bool atryrecover)
{
  PreprocError2(adiag, par1, "", "", ascpos, atryrecover);
}

void OScFeederDq::PreprocError2(const TDiagDefErr & adiag, OScPosition * ascpos, bool atryrecover)
{
  PreprocError2(adiag, "", "", "", ascpos, atryrecover);
}

void OScFeederDq::BeginInactiveRegion()
{
  if (!g_opt.langserver_worker || g_opt.ifgen || !curfile || !curfile->pstart || curp < curfile->pstart)
  {
    return;
  }
  inactive_region_file = curfile;
  inactive_region_start = size_t(curp - curfile->pstart);
}

void OScFeederDq::EndInactiveRegion(const OScFile * file, const char * end_pos)
{
  if (!inactive_region_file)
  {
    return;
  }
  OScFile * region_file = inactive_region_file;
  size_t start = inactive_region_start;
  inactive_region_file = nullptr;
  inactive_region_start = 0;
  if (!file || (file != region_file) || !end_pos || !region_file->pstart
      || (region_file->length <= 0) || (end_pos < region_file->pstart))
  {
    return;
  }
  size_t end = min(size_t(end_pos - region_file->pstart), size_t(region_file->length));
  while ((start < end) && isspace(static_cast<unsigned char>(region_file->pstart[start]))) ++start;
  while ((end > start) && isspace(static_cast<unsigned char>(region_file->pstart[end - 1]))) --end;
  if (start < end)
  {
    inactive_regions.push_back({region_file->fullpath, start, end});
  }
}

void OScFeederDq::StartConditionalBranch()
{
  curcond = new OScfCondition(curcond, scpos_start_directive, inactive_code);
}

void OScFeederDq::ApplyConditionalResult(bool acondition_true)
{
  if (not inactive_code)
  {
    if (acondition_true)
    {
      curcond->branch_taken = true;
    }
    else
    {
      inactive_code = true;
    }
  }
}

bool OScFeederDq::ContinueConditionalBranch(const string & adirective)
{
  if (!curcond)
  {
    PreprocError2(DQERR_CDIR_ELCOND_WITHOUT_IF, adirective);
    inactive_code = true;
    return false;
  }

  if (FCOND_ELSE == curcond->state)
  {
    PreprocError2(DQERR_CDIR_ELCOND_AFTER_ELSE_PREVPOS, adirective, curcond->elsepos.Format()); // this message is not perfect
    inactive_code = true;
    return false;
  }

  // restore the inactive code state
  inactive_code = (curcond->parent_inactive or curcond->branch_taken);

  if (curcond->startpos.scfile != curfile)  // same include ?
  {
    PreprocError2(DQERR_CDIR_COND_WRONG_INC, adirective, "#if");
    curcond = new OScfCondition(curcond, scpos_start_directive, inactive_code);
    inactive_code = true;
  }

  curcond->state = FCOND_ELIF;
  return (not inactive_code);
}

bool OScFeederDq::ReadConditionalSymbol(const string & adirective, string & rnamespace, string & rsymbol)
{
  rnamespace.clear();
  rsymbol.clear();

  SkipSpaces();
  if (!CheckSymbol("@"))
  {
    if (ReadIdentifier(rsymbol))
    {
      return true;
    }
    PreprocError2(DQERR_CDIR_COND_ID_MISSING, adirective);
    return false;
  }

  if (CheckSymbol(".."))
  {
    rnamespace = "..";
  }
  else if (CheckSymbol("."))
  {
    rnamespace = ".";
  }
  else if (!ReadIdentifier(rnamespace))
  {
    PreprocError2(DQERR_NS_NAME_EXPECTED);
    return false;
  }
  else if (!CheckSymbol("."))
  {
    PreprocError2(DQERR_DOT_MISSING_AFTER_NS_NAME);
    return false;
  }

  if (!ReadIdentifier(rsymbol))
  {
    PreprocError2(DQERR_ID_EXP_AFTER, "@" + rnamespace);
    return false;
  }
  return true;
}

bool OScFeederDq::CheckConditionals(const string aid)  // returns true if a conditional processed
{
  string sid;
  string nsname;
  bool condok = false;
  bool condval = false;
  bool skip_body = false;

  // Close a top-level inactive branch right before its sibling/closing directive so
  // #elif/#else/#endif remain active, while nested directives inside an inactive
  // outer #if stay part of the outer dimmed region.
  bool closes_branch = ("endif" == aid) || ("else" == aid)
                       || ("elif" == aid) || ("elifdef" == aid) || ("elifndef" == aid);
  if (closes_branch && curcond && !curcond->parent_inactive)
  {
    EndInactiveRegion(scpos_start_directive.scfile, scpos_start_directive.pos);
  }

  // starters

  if (("ifdef" == aid) || ("ifndef" == aid))
  {
    StartConditionalBranch();

    if (!ReadConditionalSymbol("#" + aid, nsname, sid))
    {
      inactive_code = true;
    }
    else if (not inactive_code)
    {
      bool isdefined = g_compiler->IsSymbolDefined(nsname, sid, condok, prevpos, &scpos_start_directive);
      if (condok)
      {
        ApplyConditionalResult((("ifdef" == aid) and isdefined) or (("ifndef" == aid) and not isdefined));
      }
      else
      {
        inactive_code = true;
      }
    }

    if (g_opt.verblevel >= VERBLEVEL_DEBUG)
    {
      string qualified_name = (nsname.empty() ? sid
                               : "@" + nsname + (("." == nsname || ".." == nsname) ? "" : ".") + sid);
      print("{}: #{} \"{}\" {}\n", scpos_start_directive.Format(), aid,
            qualified_name, (inactive_code ? "(inactive)" : ""));
    }
  }
  else if ("if" == aid)
  {
    StartConditionalBranch();

    if (not inactive_code)
    {
      condval = g_compiler->ParseDefineCondition(scpos_start_directive, &condok);
      ApplyConditionalResult(condok and condval);
    }
    else
    {
      skip_body = true;
    }

    if (g_opt.verblevel >= VERBLEVEL_DEBUG)
    {
      print("{}: #if = {} {}\n", scpos_start_directive.Format(), (condval ? "true" : "false"), (inactive_code ? "(inactive)" : ""));
    }
  }

  // closer

  else if ("endif" == aid)
  {
    if (!curcond)
    {
      PreprocError2(DQERR_CDIR_ENDIF_WITHOUT_IF);
    }
    else
    {
      if (curcond->startpos.scfile != curfile)
      {
        PreprocError2(DQERR_CDIR_COND_WRONG_INC, "#endif", "#if");
      }
      inactive_code = curcond->parent_inactive;
      OScfCondition * finished = curcond;
      curcond = curcond->parent;
      delete finished;
      if (g_opt.verblevel >= VERBLEVEL_DEBUG)
      {
        print("{}: #endif {}\n", scpos_start_directive.Format(), (inactive_code ? "(inactive)" : ""));
      }
    }
  }

  // continuing

  else if ("else" == aid)
  {
    if (!curcond)
    {
      PreprocError2(DQERR_CDIR_ELSE_WITHOUT_IF);
    }
    else if (FCOND_ELSE == curcond->state)
    {
      PreprocError2(DQERR_CDIR_MULTIPLE_ELSE_PREVPOS, curcond->elsepos.Format());
    }
    else
    {
      inactive_code = curcond->parent_inactive;

      if (curcond->startpos.scfile != curfile)  // same include ?
      {
        PreprocError2(DQERR_CDIR_COND_WRONG_INC, "#else", "#if");
        curcond = new OScfCondition(curcond, scpos_start_directive, inactive_code);
        inactive_code = true;
      }

      curcond->state = FCOND_ELSE;
      curcond->elsepos.Assign(scpos_start_directive);

      if (not inactive_code and curcond->branch_taken)
      {
        inactive_code = true;
      }

      if (g_opt.verblevel >= VERBLEVEL_DEBUG)
      {
        print("{}: #else {}\n", scpos_start_directive.Format(), (inactive_code ? "(inactive)" : ""));
      }
    }
  }
  else if (("elifdef" == aid) || ("elifndef" == aid))
  {
    string directive = "#" + aid;

    bool symbol_ok = ReadConditionalSymbol(directive, nsname, sid);
    bool branch_active = ContinueConditionalBranch(directive);

    if (!symbol_ok)
    {
      inactive_code = true;
    }
    else if (branch_active)
    {
      bool isdefined = g_compiler->IsSymbolDefined(nsname, sid, condok, prevpos, &scpos_start_directive);
      if (condok)
      {
        ApplyConditionalResult((("elifdef" == aid) and isdefined) or (("elifndef" == aid) and not isdefined));
      }
      else
      {
        inactive_code = true;
      }
    }

    if (g_opt.verblevel >= VERBLEVEL_DEBUG)
    {
      string qualified_name = (nsname.empty() ? sid
                               : "@" + nsname + (("." == nsname || ".." == nsname) ? "" : ".") + sid);
      print("{}: #{} \"{}\" {}\n", scpos_start_directive.Format(), aid,
            qualified_name, (inactive_code ? "(inactive)" : ""));
    }
  }
  else if ("elif" == aid)
  {
    if (ContinueConditionalBranch("#elif"))
    {
      condval = g_compiler->ParseDefineCondition(scpos_start_directive, &condok);
      ApplyConditionalResult(condok and condval);
    }
    else
    {
      skip_body = true;
    }

    if (g_opt.verblevel >= VERBLEVEL_DEBUG)
    {
      print("{}: #elif = {} {}\n", scpos_start_directive.Format(), (condval ? "true" : "false"), (inactive_code ? "(inactive)" : ""));
    }
  }
  else
  {
    return false;
  }

  FindDirectiveEnd(skip_body);
  if (inactive_code && !inactive_region_file)
  {
    BeginInactiveRegion();
  }
  return true;
}

bool OScFeederDq::FindDirectiveEnd(bool askipbody)
{
  // the #[{]id is already consumed, find the end

  if (preproc_closer_brace || askipbody)
  {
    SetDirectiveExprMode(true);
    SkipWhite();
    // Inactive expressions must not resolve names. Ignore closers inside
    // strings and comments while finding the directive's actual end.
    string ignored;
    while (askipbody && curp < bufend)
    {
      if (preproc_closer_brace ? *curp == '}' : (*curp == '\r' || *curp == '\n'))
      {
        break;
      }
      if (!ReadQuotedString(ignored))
      {
        ++curp;
        RecalcCurCol();
      }
      SkipWhite();
    }
    SetDirectiveExprMode(false);
  }

  if (preproc_closer_brace)
  {
    if (not CheckSymbol("}"))
    {
      PreprocError2(DQERR_CDIR_CLOSER_MISSING);
      return false;
    }
  }
  else // line end
  {
    if (ReadTo("\r\n"))
    {
      SkipSpaces(true);
    }
  }
  return true;
}
