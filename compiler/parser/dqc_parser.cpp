/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc_parser.cpp
 * authors: nvitya
 * created: 2026-01-31
 * brief:
 */

#include <print>
#include <format>
#include <filesystem>
#include <ranges>
#include <string_view>
#include <utility>

#include "dq_module.h"
#include "dqc_parser.h"
#include "dqc.h"
#include "otype_func.h"
#include "otype_array.h"
#include "otype_embstr.h"
#include "otype_string.h"
#include "otype_int.h"
#include "otype_enum.h"
#include "otype_compound.h"
#include "named_scopes.h"
#include "scope_defines.h"
#include "expressions.h"
#include "statements.h"
#include "module_path.h"
#include "inline_asm_target.h"

using namespace std;

filesystem::path ODqCompParser::CurrentSourcePath() const
{
  if (scf && scf->curfile && !scf->curfile->fullpath.empty())
  {
    return scf->curfile->fullpath;
  }
  return "";
}

ODqCompParser::ODqCompParser()
{
  attr = new OAttr();
}

ODqCompParser::~ODqCompParser()
{
  delete attr;
}

void ODqCompParser::RecoverFailedFunctionDecl()
{
  scf->SkipWhite();
  if (scf->CheckSymbol(".."))
  {
    return;
  }
  if (scf->CheckSymbol(";"))
  {
    return;
  }

  if (scf->CheckSymbol(":", false))
  {
    scf->CheckSymbol(":");
    scf->SearchPattern("endfunc", true);
    return;
  }

  if (scf->CheckSymbol("{", false))
  {
    scf->CheckSymbol("{");
    scf->SearchPattern("}", true);
    return;
  }

  SkipToModuleStatementStart();
}

bool ODqCompParser::ReadAsmFunctionBody(OValSymFunc * func)
{
  if (!func || !scf->CheckSymbol(":"))
  {
    Error(DQERR_ASM_FUNC_BODY);
    return false;
  }

  bool inline_asm = func->IsInlineAsm();
  auto * tfunc = dynamic_cast<OTypeFunc *>(func->ptype);
  if (inline_asm && !tfunc)
  {
    return false;
  }

  func->has_body = true;
  if (inline_asm)
  {
    func->asm_operand_kinds.assign(tfunc->params.size(), IAOP_REGISTER);
  }
  bool hints_seen = false;
  scf->SetAsmMode(true);

  auto recover_body = [&]()
  {
    while (!scf->Eof())
    {
      scf->SkipWhite();
      OScPosition pos;
      scf->SaveCurPos(pos);
      string name;
      if (scf->ReadIdentifier(name) && ("endfunc" == name))
      {
        func->scpos_endfunc = pos;
        break;
      }
      scf->SetCurPos(pos);
      string ignored;
      if (!scf->ReadAsmText(ignored)) break;
    }
    scf->SetAsmMode(false);
    return false;
  };

  while (!scf->Eof())
  {
    scf->SkipWhite();
    if (scf->Eof()) break;

    OScPosition item_pos;
    scf->SaveCurPos(item_pos);
    string item_name;
    if (scf->ReadIdentifier(item_name) && ("endfunc" == item_name))
    {
      func->scpos_endfunc = item_pos;
      scf->SetAsmMode(false);
      return !inline_asm || FinalizeInlineAsm(func);
    }
    scf->SetCurPos(item_pos);

    if (inline_asm && scf->CheckSymbol("[[", false))
    {
      if (hints_seen)
      {
        Error(DQERR_ASM_HINT_SYNTAX, "only one trailing hint list is allowed");
        return recover_body();
      }
      if (!ParseInlineAsmHints(func))
      {
        return recover_body();
      }
      hints_seen = true;
      continue;
    }

    if (hints_seen)
    {
      Error(DQERR_ASM_HINT_SYNTAX, "assembly text is not allowed after the hint list");
      return recover_body();
    }

    string text;
    if (!scf->ReadAsmText(text)) break;
    func->asm_body += text;
  }

  scf->SetAsmMode(false);
  Error(DQERR_STMTBLK_CLOSE_MISSING, "endfunc", &func->scpos);
  return false;
}

bool ODqCompParser::ParseInlineAsmHints(OValSymFunc * func)
{
  if (!func || !scf->CheckSymbol("[["))
  {
    return false;
  }

  auto * tfunc = dynamic_cast<OTypeFunc *>(func->ptype);
  if (!tfunc)
  {
    return false;
  }
  if (func->asm_operand_kinds.empty())
  {
    func->asm_operand_kinds.resize(tfunc->params.size(), IAOP_REGISTER);
  }
  vector<bool> hinted(tfunc->params.size(), false);
  for (size_t i = 0; i < func->asm_operand_kinds.size(); ++i)
  {
    hinted[i] = (IAOP_REGISTER != func->asm_operand_kinds[i]);
  }

  bool have_clause = false;
  while (!scf->Eof())
  {
    scf->SkipWhite();
    if (scf->CheckSymbol("]]"))
    {
      if (!have_clause)
      {
        Error(DQERR_ASM_HINT_SYNTAX, "empty hint list");
        return false;
      }
      return true;
    }
    if (have_clause)
    {
      if (!scf->CheckSymbol(","))
      {
        Error(DQERR_ASM_HINT_SYNTAX, "expected ',' or ']]'");
        return false;
      }
      scf->SkipWhite();
      if (scf->CheckSymbol("]]", false))
      {
        Error(DQERR_ASM_HINT_SYNTAX, "trailing comma in hint list");
        return false;
      }
    }
    have_clause = true;

    scf->SkipWhite();
    string clause;
    if (!scf->ReadIdentifier(clause))
    {
      Error(DQERR_ASM_HINT_SYNTAX, "hint name expected");
      return false;
    }

    EInlineAsmOperandKind operand_kind = IAOP_REGISTER;
    bool is_clobber = false;
    if      ("immediate" == clause)    operand_kind = IAOP_IMMEDIATE;
    else if ("memread" == clause)      operand_kind = IAOP_MEM_READ;
    else if ("memwrite" == clause)     operand_kind = IAOP_MEM_WRITE;
    else if ("memreadwrite" == clause) operand_kind = IAOP_MEM_READWRITE;
    else if ("clobber" == clause)      is_clobber = true;
    else
    {
      Error(DQERR_ASM_HINT_UNKNOWN, clause);
      return false;
    }

    scf->SkipWhite();
    if (!scf->CheckSymbol("("))
    {
      Error(DQERR_ASM_HINT_SYNTAX, "'(' expected after " + clause);
      return false;
    }

    bool first_arg = true;
    while (!scf->Eof())
    {
      scf->SkipWhite();
      if (scf->CheckSymbol(")"))
      {
        if (first_arg)
        {
          Error(DQERR_ASM_HINT_SYNTAX, clause + " requires at least one argument");
          return false;
        }
        break;
      }
      if (!first_arg && !scf->CheckSymbol(","))
      {
        Error(DQERR_ASM_HINT_SYNTAX, "expected ',' or ')' in " + clause);
        return false;
      }
      first_arg = false;

      scf->SkipWhite();
      string operand_name;
      if (!scf->ReadIdentifier(operand_name))
      {
        Error(DQERR_ASM_HINT_SYNTAX, "identifier expected in " + clause);
        return false;
      }

      if (is_clobber)
      {
        if (find(func->asm_clobbers.begin(), func->asm_clobbers.end(), operand_name)
            != func->asm_clobbers.end())
        {
          Error(DQERR_ASM_OPERAND_CONFLICT, operand_name);
          return false;
        }
        func->asm_clobbers.push_back(operand_name);
        continue;
      }

      size_t param_index = tfunc->params.size();
      for (size_t i = 0; i < tfunc->params.size(); ++i)
      {
        if (tfunc->params[i]->name == operand_name)
        {
          param_index = i;
          break;
        }
      }
      if (param_index >= tfunc->params.size())
      {
        Error(DQERR_ASM_OPERAND_UNKNOWN, operand_name);
        return false;
      }
      if (hinted[param_index])
      {
        Error(DQERR_ASM_OPERAND_CONFLICT, operand_name);
        return false;
      }
      hinted[param_index] = true;
      func->asm_operand_kinds[param_index] = operand_kind;
    }
  }

  Error(DQERR_ASM_HINT_SYNTAX, "']] is missing");
  return false;
}

bool ODqCompParser::FinalizeInlineAsm(OValSymFunc * func)
{
  auto * tfunc = dynamic_cast<OTypeFunc *>(func ? func->ptype : nullptr);
  if (!func || !tfunc || !func->ValidateInlineAsmSignature())
  {
    return false;
  }

  vector<size_t> operand_numbers(tfunc->params.size(), 0);
  size_t operand_number = (tfunc->rettype ? 1 : 0);
  for (size_t i = 0; i < tfunc->params.size(); ++i)
  {
    EInlineAsmOperandKind kind = func->asm_operand_kinds[i];
    if ((IAOP_MEM_WRITE == kind) || (IAOP_MEM_READWRITE == kind))
    {
      operand_numbers[i] = operand_number++;
    }
  }
  for (size_t i = 0; i < tfunc->params.size(); ++i)
  {
    EInlineAsmOperandKind kind = func->asm_operand_kinds[i];
    if ((IAOP_REGISTER == kind) || (IAOP_IMMEDIATE == kind) || (IAOP_MEM_READ == kind))
    {
      operand_numbers[i] = operand_number++;
    }
  }

  string translated;
  translated.reserve(func->asm_body.size());
  for (size_t pos = 0; pos < func->asm_body.size();)
  {
    if ('$' != func->asm_body[pos])
    {
      translated.push_back(func->asm_body[pos++]);
      continue;
    }

    size_t name_start = pos + 1;
    size_t name_end = name_start;
    while (name_end < func->asm_body.size())
    {
      char c = func->asm_body[name_end];
      if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || ('_' == c)
            || (name_end > name_start && c >= '0' && c <= '9')))
      {
        break;
      }
      ++name_end;
    }
    if (name_end == name_start)
    {
      translated.push_back(func->asm_body[pos++]);
      continue;
    }

    string name = func->asm_body.substr(name_start, name_end - name_start);
    if ("result" == name)
    {
      if (!tfunc->rettype)
      {
        Error(DQERR_ASM_SYMBOL_UNKNOWN, name);
        return false;
      }
      translated += "$0";
    }
    else
    {
      size_t param_index = tfunc->params.size();
      for (size_t i = 0; i < tfunc->params.size(); ++i)
      {
        if (tfunc->params[i]->name == name)
        {
          param_index = i;
          break;
        }
      }
      if (param_index >= tfunc->params.size())
      {
        Error(DQERR_ASM_SYMBOL_UNKNOWN, name);
        return false;
      }
      translated += "$" + to_string(operand_numbers[param_index]);
    }
    pos = name_end;
  }

  func->asm_body = std::move(translated);
  return true;
}

void ODqCompParser::ParseModule()
{
  string sid;

  section_public = true;
  cur_mod_scope = g_module->scope_pub;
  curscope = cur_mod_scope;

  while (not scf->Eof() && !fatal_error)
  {
    scf->SkipWhite(); // jumps to the first normal token
    if (scf->Eof())
    {
      break; // end of module
    }

    scf->SaveCurPos(scpos_statement_start);  // to display the statement start

    if (!ParseAttributes(true))
    {
      SkipToModuleStatementStart();
      continue;
    }

    ODqCompBaseSuppressWarningsScope sws(this, attr->IsSet(ATTF_NOWARN));

    // module root starters
    if (not scf->ReadIdentifier(sid))
    {
      Error(DQERR_MODULE_STATEMENT_EXPECTED, &scpos_statement_start);
      SkipToModuleStatementStart(true);
      continue;
    }

    // The module root statement must start with a keyword like
    //   use, module, var, type, func, implementation

    if ("implementation" == sid)
    {
      scf->EnterImplementationSection();
      if (g_opt.ifgen)
      {
        break;  // do not parse the implementation part in --ifgen mode
      }

      section_public = false;
      cur_mod_scope = g_module->scope_priv;
      curscope = cur_mod_scope;
    }
    else if ("use" == sid)
    {
      ParseUseStatement();
    }
    else if ("var" == sid) // global variable definition
    {
      ParseStmtVar(true);
    }
    else if ("const" == sid) // global constant definition
    {
      ParseStmtConst(true);
    }
    else if ("constexpr" == sid) // global constexpr template definition
    {
      ParseStmtConstExpr(true);
    }
    else if ("type" == sid)
    {
      ParseRootTypeDecl();
    }
    else if ("enum" == sid)
    {
      ParseEnumDecl();
    }
    else if ("subfn" == sid)
    {
      ParseSubFunction();
    }
    else if ("func" == sid)
    {
      ParseFunction();
      curscope = cur_mod_scope;
      curblock = nullptr;
    }
    else if ("struct" == sid)
    {
      ParseStructDecl();
    }
    else if ("union" == sid)
    {
      ParseUnionDecl();
    }
    else if ("object" == sid)
    {
      ParseObjectDecl();
    }
    else  // unknown
    {
      Error(DQERR_MODULE_STATEMENT_UNKNOWN, sid, &scpos_statement_start);
      SkipToModuleStatementStart(true);
    }
  }

  if (!fatal_error)
  {
    g_module->FinalizeModuleInitFunc();
    if (!g_opt.ifgen) ValidateModuleForwardFuncDecls(g_module);
  }

  if (g_opt.verblevel >= VERBLEVEL_DEBUG)
  {
    printf("ParseModule finished.");
  }
}

bool ODqCompParser::ParseUseModulePath(OModulePath & rpath, OScPosition & rend)
{
  string path_text;
  string sid;
  bool path_started = false;

  // Expand expressions while collecting the path; validate only the final text.
  while (true)
  {
    if (scf->CheckSymbol("{"))
    {
      OExpr * expr = ParseExpression();
      if (!expr)
      {
        SkipToModuleStatementStart();
        return false;
      }
      OValueTextLiteral value(g_builtins->type_rostr);
      bool valid = value.CalculateConstant(expr, false);
      if (valid && value.literal.GetStringLiteral())
      {
        path_text += *value.literal.GetStringLiteral();
      }
      delete expr;
      if (!valid)
      {
        RootStatementError(DQERR_CONSTEXPR_INVALID_FOR, "use module path");
        return false;
      }
      scf->SkipWhite();
      if (!scf->CheckSymbol("}"))
      {
        RootStatementError(DQERR_USE_PATH_CLOSE);
        return false;
      }
    }
    else if (scf->ReadIdentifier(sid))
    {
      path_text += sid;
    }
    else if (scf->ReadDecimalNumbers())
    {
      path_text += scf->PrevStr();
    }
    else if (scf->CheckSymbol("/"))
    {
      path_text += "/";
    }
    else if (scf->CheckSymbol("."))
    {
      path_text += ".";
    }
    else if (scf->CheckSymbol("^"))
    {
      path_text += "^";
    }
    else
    {
      break;
    }
    path_started = true;
    scf->SaveCurPos(rend);

    // A directive on the next line may depend on symbols imported by this use.
    // Leave it for ParseModule(), after the module has populated the scope.
    if (scf->LineEndsBeforeNextToken())
    {
      break;
    }
    char * part_end = scf->curp;
    scf->SkipWhite();
    // Whitespace ends the path unless it precedes a separating slash.
    if ((scf->curp != part_end) && !scf->CheckSymbol("/", false))
    {
      break;
    }
  }

  if (!path_started)
  {
    RootStatementError(DQERR_ID_EXP_AFTER, "use");
    return false;
  }

  string path_error;
  if (!rpath.ParseUsePath(path_text, path_error))
  {
    OScPosition errpos;
    errpos.Assign(scpos_statement_start);
    errpos.RecalcLineCol();
    Error(DQERR_MODULE_PATH_INVALID, path_text, &errpos);
    return false;
  }
  return true;
}

void ODqCompParser::ParseUseStatement()
{
  while (true)  // for multiple use_blocks
  {
    scf->SkipWhite();
    OScPosition path_start;
    OScPosition path_end;
    scf->SaveCurPos(path_start);
    OModulePath use_path;
    if (!ParseUseModulePath(use_path, path_end))
    {
      return;
    }

    OModule::SModuleReference * reference = nullptr;
    if (g_opt.langserver_worker && path_start.scfile && path_start.scfile == path_end.scfile)
    {
      const OScFile & file = *path_start.scfile;
      reference = &g_module->module_references.emplace_back(
          file.fullpath, size_t(path_start.pos - file.pstart), size_t(path_end.pos - file.pstart), filesystem::path{});
    }

    string namespace_name;
    string sid;
    EModuleUseMergeMode merge_mode = MUM_ALL;
    vector<string> symbol_names;
    bool reexport = false;
    bool closed_by_line_end = false;
    namespace_name = use_path.namespace_name;

    while (true) // cycle to get multiple use modifiers
    {
      // Do not let SkipWhite process a directive on the next line before this
      // module use has populated the current scope.
      if (scf->LineEndsBeforeNextToken())
      {
        closed_by_line_end = true;
        break;
      }
      int line_before = scf->last_token_end_line;
      scf->SkipWhite();
      if (scf->CheckSymbol(";", false) or scf->CheckSymbol(",", false))  // detect the end of the use block
      {
        break;
      }
      if (scf->curline > line_before)  // line break also ends the use block
      {
        break;
      }

      if (scf->CheckSymbol("--"))
      {
        if ((MUM_ALL != merge_mode) || reexport)
        {
          OScPosition errpos;
          errpos.Assign(scpos_statement_start);
          CheckStatementClose();
          errpos.RecalcLineCol();
          Error(DQERR_USE_MODIFIER_CONFLICT, "-- with only/exclude/reexport", &errpos);
          return;
        }
        merge_mode = MUM_NONE;
        continue;
      }

      if (!scf->ReadIdentifier(sid))
      {
        if (!CheckStatementClose())
        {
          return;
        }
        break;
      }

      if ("as" == sid)
      {
        scf->SkipWhite();
        if (!scf->ReadIdentifier(namespace_name))
        {
          RootStatementError(DQERR_ID_EXP_AFTER, "as");
          return;
        }
      }
      else if ("only" == sid)
      {
        if (MUM_ALL != merge_mode)
        {
          vector<string> dummy_names;
          ParseUseSymbolList("only", dummy_names);
          CheckStatementClose();
          Error(DQERR_USE_MODIFIER_CONFLICT, "only with --/exclude", &scpos_statement_start);
          return;
        }
        merge_mode = MUM_ONLY;
        if (!ParseUseSymbolList("only", symbol_names))
        {
          return;
        }
      }
      else if ("exclude" == sid)
      {
        if (MUM_ALL != merge_mode)
        {
          vector<string> dummy_names;
          ParseUseSymbolList("exclude", dummy_names);
          CheckStatementClose();
          Error(DQERR_USE_MODIFIER_CONFLICT, "exclude with --/only", &scpos_statement_start);
          return;
        }
        merge_mode = MUM_EXCLUDE;
        if (!ParseUseSymbolList("exclude", symbol_names))
        {
          return;
        }
      }
      else if ("reexport" == sid)
      {
        if (!section_public)
        {
          OScPosition errpos;
          errpos.Assign(scpos_statement_start);
          CheckStatementClose();
          errpos.RecalcLineCol();
          Error(DQERR_USE_MODIFIER_CONFLICT, "reexport in implementation section", &errpos);
          return;
        }
        if (MUM_NONE == merge_mode)
        {
          OScPosition errpos;
          errpos.Assign(scpos_statement_start);
          CheckStatementClose();
          errpos.RecalcLineCol();
          Error(DQERR_USE_MODIFIER_CONFLICT, "reexport with --", &errpos);
          return;
        }
        reexport = true;
      }
      else
      {
        StatementError(DQERR_MISSING_SEMICOLON_TO_CLOSE, "previous statement");
        return;
      }
    }

    bool more_use_blocks = false;
    if (scf->CheckSymbol(",", true))
    {
      more_use_blocks = true;
    }
    else if (!closed_by_line_end && !CheckStatementClose())
    {
      return;
    }

    if (namespace_name == "DQ")
    {
      Error(DQERR_INTRINSIC_NAME_RESERVED, namespace_name, &scpos_statement_start);
      return;
    }

    OModulePath current_module;
    string path_error;
    bool valid_current = current_module.InitCurrent(CurrentSourcePath(), path_error);
    if (!valid_current || !use_path.ResolveFrom(current_module, path_error))
    {
      OScPosition errpos;
      errpos.Assign(scpos_statement_start);
      errpos.RecalcLineCol();
      Error(valid_current && use_path.root_dir.empty() ? DQERR_PACKAGE_NOT_FOUND : DQERR_MODULE_ROOT_INVALID,
            path_error, &errpos);
      return;
    }
    if (reference) reference->target = use_path.source_path;
    if (!use_path.missing_direct_source.empty())
    {
      scf->source_dependencies.push_back({use_path.missing_direct_source.string(), -1});
    }

    if (g_namespaces.end() != g_namespaces.find(namespace_name))
    {
      const OModuleUse * existing = g_module->FindModuleUseByNamespace(namespace_name);
      bool repeated_use = existing && existing->module && (existing->module->name == use_path.module_id)
                       && (MUM_ALL == merge_mode) && symbol_names.empty() && !reexport;
      if (!repeated_use)
      {
        Error(DQERR_USE_NAMESPACE_CONFLICT, namespace_name, &scpos_statement_start);
        return;
      }
      if (more_use_blocks) continue;
      break;
    }

    // process the use block

    const string module_path = use_path.module_id;
    filesystem::path source_path = use_path.source_path;
    filesystem::path artifact_path = use_path.artifact_path;

    OModuleIntf artifact_intf(g_builtins, module_path);
    bool in_module_stack = artifact_intf.IsInModuleUseStack(module_path);
    // Only interface generation follows exclusively public imports. During
    // object compilation an ancestor can supply its already built interface.
    if (in_module_stack && section_public && (g_opt.ifgen || module_path == g_module->name))
    {
      Error(DQERR_USE_CYCLE, artifact_intf.FormatModuleCycle(module_path), &scpos_statement_start);
      return;
    }

    auto report_artifact_error = [&](const SModuleArtifactEnsureResult & result) -> void
    {
      if (EModuleArtifactEnsureError::SOURCE_MISSING == result.error)
      {
        OScPosition errpos;
        errpos.Assign(scpos_statement_start);
        errpos.RecalcLineCol();
        Error(DQERR_MODULE_NOT_FOUND, module_path, source_path.string(), &errpos);
      }
      else if (EModuleArtifactEnsureError::ARTIFACT_MISSING == result.error)
      {
        Error(DQERR_USE_ARTIFACT_MISSING, module_path, artifact_path.string(), &scpos_statement_start);
      }
      else
      {
        Error(DQERR_USE_REGEN_FAILED, module_path, source_path.string(), result.reason, &scpos_statement_start);
        fatal_error = true;
      }
    };

    SModuleArtifactEnsureResult artifact_result =
      artifact_intf.EnsureFreshInterfaceArtifact(use_path);
    if (!artifact_result.Ok())
    {
      report_artifact_error(artifact_result);
      return;
    }

    filesystem::path interface_load_path = use_path.interface_artifact_path;

    if (!g_opt.ifgen && !g_opt.langserver_worker && !in_module_stack)
    {
      artifact_result = artifact_intf.EnsureFreshCompiledArtifact(use_path);
      if (!artifact_result.Ok())
      {
        report_artifact_error(artifact_result);
        return;
      }
    }

    int prev_errorcnt = errorcnt;
    if (!g_module->UseCompiledModule(module_path, namespace_name, interface_load_path.string(),
                                    artifact_path.string(), cur_mod_scope, !section_public, merge_mode,
                                    symbol_names, reexport))
    {
      if (prev_errorcnt == errorcnt)
      {
        OScPosition errpos;
        errpos.Assign(scpos_statement_start);
        errpos.RecalcLineCol();
        Error(DQERR_USE_INTERFACE_LOAD, interface_load_path.string(),
              g_module->last_interface_load_error.empty() ? "unknown error" : g_module->last_interface_load_error,
              &errpos);
      }
      return;
    }

    // handling multiple use blocks:

    if (more_use_blocks)
    {
      continue;
    }

    break;
  }  // while repeated use blocks

}

bool ODqCompParser::ParseUseSymbolList(const string & amodifier, vector<string> & rsymbol_names)
{
  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, amodifier);
    return false;
  }

  while (true)
  {
    string name;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(name))
    {
      Error(DQERR_ID_EXP_AFTER, amodifier);
      return false;
    }

    scf->SkipWhite();
    string sid;
    if (scf->ReadIdentifier(sid, false) && ("as" == sid))
    {
      Error(DQERR_NOT_IMPLEMENTED_YET, "symbol aliases in use only/exclude", &scf->prevpos);
      return false;
    }

    rsymbol_names.push_back(name);

    scf->SkipWhite();
    if (scf->CheckSymbol(")"))
    {
      return true;
    }
    if (!scf->CheckSymbol(","))
    {
      Error(DQERR_MISSING_COMMA_IN, amodifier);
      return false;
    }
  }
}

void ODqCompParser::ParseRootTypeDecl()
{
  // syntax form: "type identifier = type;"
  // note: "type" is already consumed

  string sid;
  OType * ptype;
  OType * foundtype = nullptr;

  scf->SkipWhite();
  if (not scf->ReadIdentifier(sid))
  {
    RootStatementError(DQERR_ID_EXP_AFTER, "type");
    return;
  }
  OScPosition type_name_pos = scf->prevpos;
  if (!CheckSpecialReservedRootName(sid))
  {
    return;
  }

  if (g_module->TypeDeclared(sid, &foundtype))
  {
    RootStatementError(DQERR_TYPE_ALREADY_DEFINED, sid, &scf->prevpos);
    return;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol("="))
  {
    RootStatementError(DQERR_MISSING_ASSIGN_FOR, sid);
    return;
  }

  ptype = ParseTypeSpec(true, true);
  if (not ptype)
  {
    SkipToModuleStatementStart();
    return;
  }

  if (!ParseAttributes(false))
  {
    SkipToModuleStatementStart();
    return;
  }

  if (attr->flags)
  {
    attr->CheckInvalidAttributes(ATGT_NONE);
  }

  auto * alias_type = new OTypeAlias(sid, ptype);
  alias_type->scpos.Assign(type_name_pos);
  g_module->DeclareType(section_public, alias_type);

  if (not CheckStatementClose())
  {
    return;
  }
}

void ODqCompParser::ParseEnumDecl()
{
  string enum_name;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(enum_name))
  {
    RootStatementError(DQERR_ID_EXP_AFTER, "enum");
    return;
  }
  OScPosition enum_name_pos = scf->prevpos;
  if (!CheckSpecialReservedRootName(enum_name))
  {
    return;
  }
  OType * foundtype;
  if (g_module->TypeDeclared(enum_name, &foundtype))
  {
    RootStatementError(DQERR_TYPE_ALREADY_DEFINED, enum_name, &scf->prevpos);
    return;
  }

  OTypeInt * storage_type = g_builtins->type_uint8;
  scf->SkipWhite();
  if (scf->CheckSymbol(":"))
  {
    OType * parsed_storage = ParseTypeSpec();
    storage_type = dynamic_cast<OTypeInt *>(parsed_storage ? parsed_storage->ResolveAlias() : nullptr);
    if (!storage_type
        || (storage_type != g_builtins->type_int8 && storage_type != g_builtins->type_uint8
            && storage_type != g_builtins->type_int16 && storage_type != g_builtins->type_uint16
            && storage_type != g_builtins->type_int32 && storage_type != g_builtins->type_uint32
            && storage_type != g_builtins->type_int64 && storage_type != g_builtins->type_uint64))
    {
      Error(DQERR_ENUM_STORAGE_TYPE);
      storage_type = g_builtins->type_uint8;
    }
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol("="))
  {
    RootStatementError(DQERR_MISSING_ASSIGN_FOR, enum_name);
    return;
  }
  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    RootStatementError(DQERR_MISSING_OPEN_PAREN_FOR, "enum");
    return;
  }

  auto * enum_type = new OTypeEnum(enum_name, storage_type);
  enum_type->scpos.Assign(enum_name_pos);
  g_module->DeclareType(section_public, enum_type);

  uint64_t next_value = 0;
  bool previous_was_max = false;
  while (!scf->Eof())
  {
    scf->SkipWhite();
    if (scf->CheckSymbol(")"))
    {
      break;
    }
    if (!enum_type->items.empty() && !scf->CheckSymbol(","))
    {
      Error(DQERR_MISSING_COMMA_IN, "enum");
      break;
    }
    scf->SkipWhite();
    if (scf->CheckSymbol(")"))
    {
      break;
    }

    string item_name;
    if (!scf->ReadIdentifier(item_name))
    {
      Error(DQERR_ID_EXP_AFTER, "enum item");
      break;
    }
    const OScPosition item_pos = scf->prevpos;
    if (enum_type->FindItem(item_name))
    {
      Error(DQERR_ENUM_ITEM_DUPLICATE, item_name);
    }

    uint64_t item_value = next_value;
    bool source_negative = false;
    bool explicit_value = false;
    bool value_valid = true;
    bool const_expr_error = false;
    scf->SkipWhite();
    if (scf->CheckSymbol("="))
    {
      explicit_value = true;
      scf->SkipWhite();
      source_negative = (*scf->curp == '-');
      OExpr * value_expr = ParseExpression();
      int64_t signed_value = 0;
      if (!value_expr || !TryCalculateIntConstant(value_expr, signed_value))
      {
        Error(DQERR_ENUM_VALUE_CONST_EXPR, item_name);
        value_valid = false;
        const_expr_error = true;
      }
      else
      {
        item_value = uint64_t(signed_value);
      }
      OExpr::DeleteTree(value_expr);
    }
    else if (previous_was_max)
    {
      value_valid = false;
    }

    if (value_valid && explicit_value && !enum_type->items.empty())
    {
      uint64_t previous_value = enum_type->items.back().value;
      bool smaller = storage_type->issigned
          ? (int64_t(item_value) < int64_t(previous_value))
          : (item_value < previous_value);
      if (smaller)
      {
        Error(DQERR_ENUM_VALUE_ORDER, item_name);
      }
    }

    bool in_range = value_valid;
    if (in_range && storage_type->issigned)
    {
      int64_t signed_value = int64_t(item_value);
      if (storage_type->bitlength < 64)
      {
        int64_t min_value = -(int64_t(1) << (storage_type->bitlength - 1));
        int64_t max_value =  (int64_t(1) << (storage_type->bitlength - 1)) - 1;
        in_range = (signed_value >= min_value && signed_value <= max_value);
      }
      else if (!source_negative && explicit_value && signed_value < 0)
      {
        in_range = false;
      }
    }
    else if (in_range)
    {
      if (source_negative)
      {
        in_range = false;
      }
      else if (storage_type->bitlength < 64)
      {
        uint64_t max_value = (uint64_t(1) << storage_type->bitlength) - 1;
        in_range = item_value <= max_value;
      }
    }
    if (!in_range && !const_expr_error)
    {
      Error(DQERR_ENUM_VALUE_RANGE, item_name, storage_type->name);
    }
    if (in_range && enum_type->HasValue(item_value))
    {
      Error(DQERR_ENUM_VALUE_DUPLICATE, item_name);
    }
    enum_type->items.push_back({item_name, item_value, item_pos});
    previous_was_max = (item_value == (storage_type->issigned
        ? (storage_type->bitlength == 64 ? uint64_t(INT64_MAX)
                                         : uint64_t((int64_t(1) << (storage_type->bitlength - 1)) - 1))
        : (storage_type->bitlength == 64 ? UINT64_MAX
                                         : ((uint64_t(1) << storage_type->bitlength) - 1))));
    next_value = item_value + 1;
  }

  if (enum_type->items.empty())
  {
    Error(DQERR_ENUM_EMPTY, enum_name);
  }
  CheckStatementClose();
}

void ODqCompParser::ParseCompoundBlockStart(const string & end_keyword, string & rblock_closer)
{
  scf->SkipWhite();
  if (scf->CheckSymbol("{"))
  {
    rblock_closer = "}";
    return;
  }

  if (scf->CheckSymbol(":"))
  {
    rblock_closer = end_keyword;
    return;
  }

  Error(DQERR_STMTBLK_START_MISSING);
  rblock_closer = end_keyword;
}

ODqCompParser::ECompoundDeclStart ODqCompParser::ParseCompoundDeclStart(bool is_forward_def,
                                                                          const TDiagDefErr & missing_error)
{
  scf->SkipSpaces(false);
  if (scf->CheckSymbol(".."))
  {
    if (!is_forward_def && !g_module->OModuleBase::declarations.empty())
    {
      g_module->OModuleBase::declarations.back()->is_forward = true;
    }
    return CDS_FORWARD;
  }
  if (scf->CheckSymbol(":", false) || scf->CheckSymbol("{", false))
  {
    return CDS_BLOCK;
  }

  Error(missing_error);
  return CDS_INVALID;
}

bool ODqCompParser::CheckCompoundBlockEnd(const string & block_closer)
{
  if (block_closer == "}")
  {
    return scf->CheckSymbol("}");
  }
  return !block_closer.empty() && scf->CheckKeyword(block_closer.c_str());
}

void ODqCompParser::SCompoundDeclHeader::Discard()
{
  if (compound_type && !is_forward_def)
  {
    g_module->DiscardTypeDeclaration(compound_type);
    delete compound_type;
    compound_type = nullptr;
  }
}

void ODqCompParser::SCompoundDeclHeader::Finish()
{
  if (compound_type)
  {
    compound_type->incomplete = false;
    if (is_forward_def)
    {
      g_module->OModuleBase::declarations.push_back(new OIntfDecl(compound_type, false));
    }
  }
}

bool ODqCompParser::BeginCompoundDecl(ETypeKind akind,
                                      const char * decl_keyword,
                                      const TDiagDefErr & missing_body_err,
                                      SCompoundDeclHeader & header)
{
  string sname;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(sname))
  {
    RootStatementError(DQERR_ID_EXP_AFTER, decl_keyword);
    return false;
  }
  OScPosition name_pos = scf->prevpos;
  if (!CheckSpecialReservedRootName(sname))
  {
    return false;
  }

  if (!ParseAttributes(false))
  {
    SkipToModuleStatementStart();
    return false;
  }

  OType * existing = cur_mod_scope->FindType(sname, nullptr, false);
  if (!existing && !section_public)
  {
    existing = g_module->scope_pub->FindType(sname, nullptr, false);
  }

  if (existing)
  {
    if (existing->incomplete && (akind == existing->kind))
    {
      header.compound_type = static_cast<OCompoundType *>(existing);
      header.is_forward_def = true;
      g_module->RecordReference(name_pos, existing);
    }
    else
    {
      RootStatementError(DQERR_TYPE_ALREADY_DEFINED_IN, sname, existing->module ? existing->module->name : "");
      return false;
    }
  }
  else
  {
    if (TK_OBJECT == akind)
    {
      header.compound_type = new OTypeObject(sname, cur_mod_scope);
    }
    else
    {
      header.compound_type = new OCompoundType(sname, cur_mod_scope, akind);
    }
    header.compound_type->scpos.Assign(name_pos);
    header.compound_type->incomplete = true;
    g_module->DeclareType(section_public, header.compound_type);
  }

  if (attr->flags)
  {
    attr->CheckInvalidAttributes(ATGT_COMPOUND_TYPE);
    if (TK_UNION == akind)
    {
      if (attr->IsSet(ATTF_PACKED))
      {
        ErrorTxt(DQERR_NOT_SUPPORTED, "packed union");
      }
    }
    else
    {
      header.compound_type->is_packed = attr->IsSet(ATTF_PACKED);
    }
  }

  scf->SkipWhite();
  if (TK_UNION != akind && scf->CheckSymbol("("))
  {
    OType * basetype = ParseTypeSpec();
    OCompoundType * base_compound = dynamic_cast<OCompoundType *>(basetype ? basetype->ResolveAlias() : nullptr);
    if (!base_compound || (akind != base_compound->kind))
    {
      Error(DQERR_TYPE_EXPECTED, decl_keyword, basetype ? basetype->name : "?");
      SkipToModuleStatementStart();
      header.Discard();
      return false;
    }
    if (TK_STRUCT == akind && base_compound->ContainsManagedStorage())
    {
      ErrorTxt(DQERR_NOT_SUPPORTED, "managed struct base");
      SkipToModuleStatementStart();
      header.Discard();
      return false;
    }
    header.compound_type->base_type = base_compound;

    scf->SkipWhite();
    if (scf->CheckSymbol(","))
    {
      ErrorTxt(DQERR_NOT_SUPPORTED, format("multiple {} inheritance", decl_keyword));
      SkipToModuleStatementStart();
      header.Discard();
      return false;
    }
    if (!scf->CheckSymbol(")"))
    {
      Error(DQERR_MISSING_CLOSE_PAREN_FOR, format("{} base", decl_keyword));
      SkipToModuleStatementStart();
      header.Discard();
      return false;
    }
  }

  header.decl_start = ParseCompoundDeclStart(header.is_forward_def, missing_body_err);
  if (CDS_FORWARD == header.decl_start)
  {
    return true;
  }
  if (CDS_INVALID == header.decl_start)
  {
    header.Discard();
    return false;
  }

  return true;
}

void ODqCompParser::ParseStructDecl()
{
  // note: "struct" is already consumed
  // syntax form: "struct Name:\n  field : type;\n  ...\nendstruct" or "struct Name { ... }"

  SCompoundDeclHeader header;
  if (!BeginCompoundDecl(TK_STRUCT, "struct", DQERR_STRUCT_BODY_OR_FORWARD_EXPECTED, header))
  {
    return;
  }
  if (CDS_FORWARD == header.decl_start)
  {
    return;
  }

  auto * ctype = header.compound_type;
  string block_closer;
  ParseCompoundBlockStart("endstruct", block_closer);

  OScPosition mempos;
  string membername;

  while (not scf->Eof())
  {
    scf->SkipWhite();

    if (CheckCompoundBlockEnd(block_closer))
    {
      break;
    }

    if (!ParseAttributes(true))
    {
      SkipCurStatement();
      continue;
    }

    scf->SkipWhite();
    if (CheckCompoundBlockEnd(block_closer))
    {
      if (attr->flags)
      {
        attr->CheckInvalidAttributes(ATGT_NONE);
      }
      break;
    }

    scf->SaveCurPos(mempos);
    scpos_statement_start = mempos;

    if (not scf->ReadIdentifier(membername))
    {
      StatementError(DQERR_STRUCT_MBID_EXPECTED);
      break;
    }

    if ("func" == membername)
    {
      ReadCompoundMethod(ctype, MV_PUBLIC);
      continue;
    }

    if ("union" == membername)
    {
      OAttr field_attr = *attr;
      if (!ParseNestedUnionField(ctype, MV_PUBLIC, field_attr))
      {
        break;
      }
      continue;
    }

    scf->SkipWhite();
    if (not scf->CheckSymbol(":"))
    {
      StatementError(DQERR_TYPE_SPECIFIER_EXP_AFTER, membername);
      break;
    }

    OType * mtype = ParseTypeSpec();
    if (not mtype)  break;
    if (mtype->ContainsManagedStorage())
    {
      StatementError(DQERR_NOT_SUPPORTED, "managed struct member");
      break;
    }

    if (!ParseAttributes(false))
    {
      SkipCurStatement();
      continue;
    }

    CheckStatementClose();

    OValSym * mvsym = mtype->CreateValSym(mempos, membername);
    mvsym->initialized = true;  // struct members are always accessible
    mvsym->ApplyAttributes(attr, ATGT_STRUCT_MEMBER);
    ctype->AddMember(mvsym);
  }

  ctype->EnsureLayout();
  ctype->layout_ready = true;
  header.Finish();
}

bool ODqCompParser::ParseUnionMembers(OCompoundType * union_type)
{
  string block_closer;
  ParseCompoundBlockStart("endunion", block_closer);
  bool had_error = false;

  while (!scf->Eof())
  {
    scf->SkipWhite();
    if (CheckCompoundBlockEnd(block_closer))
    {
      break;
    }

    if (!ParseAttributes(true))
    {
      SkipCurStatement();
      continue;
    }
    scf->SkipWhite();
    if (CheckCompoundBlockEnd(block_closer))
    {
      if (attr->flags) attr->CheckInvalidAttributes(ATGT_NONE);
      break;
    }

    OScPosition member_pos;
    scf->SaveCurPos(member_pos);
    scpos_statement_start = member_pos;

    string member_name;
    if (!scf->ReadIdentifier(member_name))
    {
      StatementError(DQERR_UNION_MBID_EXPECTED);
      return false;
    }
    scf->SkipWhite();
    if (!scf->CheckSymbol(":"))
    {
      StatementError(DQERR_TYPE_SPECIFIER_EXP_AFTER, member_name);
      return false;
    }

    OType * member_type = ParseTypeSpec();
    if (!member_type)
    {
      return false;
    }
    if (!member_type->SupportsUnionStorage())
    {
      StatementError(DQERR_UNION_MEMBER_TYPE, member_type->name);
      SkipCurStatement();
      had_error = true;
      continue;
    }

    scf->SkipWhite();
    if (scf->CheckSymbol("="))
    {
      StatementError(DQERR_NOT_SUPPORTED, "union member initializers");
      SkipCurStatement();
      had_error = true;
      continue;
    }
    if (!ParseAttributes(false))
    {
      SkipCurStatement();
      continue;
    }
    CheckStatementClose();

    OValSym * member = member_type->CreateValSym(member_pos, member_name);
    member->initialized = true;
    member->ApplyAttributes(attr, ATGT_STRUCT_MEMBER);
    union_type->AddMember(member);
  }

  if (union_type->member_order.empty() && !had_error)
  {
    Error(DQERR_UNION_EMPTY, union_type->name);
    return false;
  }
  if (had_error)
  {
    return false;
  }
  union_type->EnsureLayout();
  union_type->incomplete = false;
  return true;
}

void ODqCompParser::ParseUnionDecl()
{
  SCompoundDeclHeader header;
  if (!BeginCompoundDecl(TK_UNION, "union", DQERR_UNION_BODY_OR_FORWARD_EXPECTED, header))
  {
    return;
  }
  if (CDS_FORWARD == header.decl_start)
  {
    return;
  }

  auto * union_type = header.compound_type;
  if (!ParseUnionMembers(union_type))
  {
    header.Discard();
    return;
  }
  header.Finish();
}

bool ODqCompParser::ParseNestedUnionField(OCompoundType * owner_type,
                                          EMemberVisibility avisibility,
                                          OAttr field_attr)
{
  OScPosition field_pos;
  scf->SkipWhite();
  scf->SaveCurPos(field_pos);
  string field_name;
  bool anonymous = scf->CheckSymbol(":", false) || scf->CheckSymbol("{", false);
  if (anonymous)
  {
    // '$' cannot occur in a source identifier, so these storage fields cannot
    // collide with named fields or be accessed explicitly.
    field_name = "$union" + to_string(owner_type->member_order.size());
  }
  else if (!scf->ReadIdentifier(field_name))
  {
    StatementError(DQERR_ID_EXP_AFTER, "union");
    return false;
  }

  string nested_name = owner_type->name + "$" + field_name;
  if (cur_mod_scope->FindType(nested_name, nullptr, false))
  {
    StatementError(DQERR_TYPE_ALREADY_DEFINED, nested_name);
    return false;
  }

  auto * union_type = new OCompoundType(nested_name, cur_mod_scope, TK_UNION);
  union_type->incomplete = true;
  g_module->DeclareType(section_public, union_type, owner_type);
  if (!ParseUnionMembers(union_type))
  {
    g_module->DiscardTypeDeclaration(union_type);
    delete union_type;
    return false;
  }

  OValSym * field = union_type->CreateValSym(field_pos, field_name);
  field->is_anonymous_union = anonymous;
  field->initialized = true;
  field->member_visibility = avisibility;
  field->ApplyAttributes(&field_attr, ATGT_STRUCT_MEMBER);
  owner_type->AddMember(field);
  return true;
}

bool ODqCompParser::ValidateFunctionDecl(OValSymFunc * vsfunc, bool aallow_external, const string & aowner_desc)
{
  OTypeFunc * tfunc = static_cast<OTypeFunc *>(vsfunc->ptype);

  vsfunc->ApplyAttributes(attr, ATGT_FUNCTION);
  if (vsfunc->is_irq)
  {
    string invalid_target;
    if (vsfunc->owner_compound_type || vsfunc->IsSpecial() || vsfunc->parent_function)
      invalid_target = "methods, nested or special functions";
    else if (tfunc->rettype || !tfunc->params.empty() || tfunc->has_varargs)
      invalid_target = "functions with parameters or a return value";
    else if (!g_opt.target.IsBare() || !(g_opt.target.IsArmM() || g_opt.target.IsRiscV()))
      invalid_target = "target " + g_opt.target.arch;

    string conflict = vsfunc->IrqConflict();
    if (!conflict.empty() || !invalid_target.empty())
    {
      if (!conflict.empty()) Error(DQERR_ATTR_CONFLICT, "[[irq]] and [[" + conflict + "]]");
      else Error(DQERR_ATTR_INVALID_TARGET, "irq", invalid_target);
      RecoverFailedFunctionDecl();
      return false;
    }
  }
  if (vsfunc->attr_is_weak && vsfunc->is_external)
  {
    OScPosition errpos(scf->curfile, scf->curp);
    Error(DQERR_ATTR_CONFLICT, "[[weak]] and [[external]]", &errpos);
    RecoverFailedFunctionDecl();
    return false;
  }
  if (vsfunc->attr_is_weak && vsfunc->owner_compound_type)
  {
    OScPosition errpos(scf->curfile, scf->curp);
    Error(DQERR_ATTR_INVALID_TARGET, "weak", "object/struct method", &errpos);
    RecoverFailedFunctionDecl();
    return false;
  }
  if (vsfunc->attr_is_always_inline && vsfunc->attr_is_noinline)
  {
    OScPosition errpos(scf->curfile, scf->curp);
    Error(DQERR_ATTR_CONFLICT, vsfunc->attr_optlevel == OPTLEVEL_O0
        ? "[[always_inline]] and [[optimize('0')]]" : "[[always_inline]] and [[noinline]]", &errpos);
    RecoverFailedFunctionDecl();
    return false;
  }
  if (vsfunc->is_asm && vsfunc->attr_is_always_inline)
  {
    OScPosition errpos(scf->curfile, scf->curp);
    Error(DQERR_ATTR_CONFLICT, "[[asm]] and [[always_inline]]", &errpos);
    RecoverFailedFunctionDecl();
    return false;
  }
  if (vsfunc->IsInlineAsm())
  {
    string invalid_usage;
    if (!InlineAsmTargetForArch(g_opt.target.arch))
    {
      Error(DQERR_ASM_INLINE_TARGET, g_opt.target.arch);
      RecoverFailedFunctionDecl();
      return false;
    }
    if (vsfunc->owner_compound_type) invalid_usage = "methods are not supported";
    else if (vsfunc->IsSpecial()) invalid_usage = "special functions are not supported";
    else if (vsfunc->attr_is_noinline) invalid_usage = "[[noinline]] is not allowed";
    else if (vsfunc->attr_is_weak) invalid_usage = "[[weak]] is not allowed";
    else if (vsfunc->attr_has_linkage_name) invalid_usage = "native export attributes are not allowed";
    else if (!vsfunc->attr_section_name.empty()) invalid_usage = "[[section]] is not allowed";
    if (!invalid_usage.empty())
    {
      Error(DQERR_ASM_INLINE_USAGE, invalid_usage);
      RecoverFailedFunctionDecl();
      return false;
    }
  }

  if (vsfunc->owner_compound_type)
  {
    auto * owner_object = dynamic_cast<OTypeObject *>(vsfunc->owner_compound_type);
    if (!owner_object
        && (vsfunc->attr_is_virtual || vsfunc->attr_is_override
            || vsfunc->attr_is_abstract || vsfunc->attr_is_final))
    {
      ErrorTxt(DQERR_OBJ_FUNC_OVERRIDE,
               "struct methods cannot be virtual, override, abstract, or final");
      RecoverFailedFunctionDecl();
      return false;
    }

    if (    ((OSF_CREATE == vsfunc->object_specfunc_kind) or (OSF_DESTROY == vsfunc->object_specfunc_kind))
        and (vsfunc->attr_is_virtual || vsfunc->attr_is_override || vsfunc->attr_is_abstract || vsfunc->attr_is_final))
    {
      ErrorTxt(DQERR_OBJ_SPEC_FUNC_INVALID, "object lifecycle functions cannot be virtual, override, abstract, or final");
      RecoverFailedFunctionDecl();
      return false;
    }

    OValSymFunc * base_virtual = (owner_object ? owner_object->FindVirtualBaseMethod(vsfunc) : nullptr);
    if (vsfunc->attr_is_override)
    {
      if (!base_virtual)
      {
        ErrorTxt(DQERR_OBJ_FUNC_OVERRIDE, format("method \"{}\" is marked override but no inherited virtual method matches", vsfunc->name));
        RecoverFailedFunctionDecl();
        return false;
      }
      if (base_virtual->attr_is_final)
      {
        ErrorTxt(DQERR_OBJ_FUNC_OVERRIDE, format("method \"{}\" overrides final inherited method", vsfunc->name));
        RecoverFailedFunctionDecl();
        return false;
      }
      vsfunc->attr_is_virtual = true;
    }
    else if (base_virtual)
    {
      ErrorTxt(DQERR_OBJ_FUNC_OVERRIDE, format("method \"{}\" overrides an inherited virtual method but is missing [[override]]", vsfunc->name));
      RecoverFailedFunctionDecl();
      return false;
    }
    if (vsfunc->attr_is_abstract && !vsfunc->attr_is_virtual)
    {
      ErrorTxt(DQERR_OBJ_FUNC_ABSTRACT, format("abstract method \"{}\" must also be virtual", vsfunc->name));
      RecoverFailedFunctionDecl();
      return false;
    }
  }

  if (vsfunc->IsSpecial())
  {
    if (vsfunc->owner_compound_type)
    {
      ErrorTxt(DQERR_SPECIAL_FUNC_INVALID, "special functions must be module-level declarations");
      RecoverFailedFunctionDecl();
      return false;
    }

    if (((OSF_CREATE != vsfunc->object_specfunc_kind) && vsfunc->attr_is_overload) || vsfunc->is_external)
    {
      ErrorTxt(DQERR_SPECIAL_FUNC_INVALID, "only Create special functions can be overloaded; special functions cannot be external");
      RecoverFailedFunctionDecl();
      return false;
    }

    OValSymFunc * existing_special = g_module->FindSpecialFunction(vsfunc->special_kind);
    if (existing_special && !existing_special->IsForwardDecl())
    {
      Error(DQERR_SPECIAL_FUNC_DUPLICATE, SpecialFuncKindName(vsfunc->special_kind));
      RecoverFailedFunctionDecl();
      return false;
    }

    if (!SpecialFunctionSignatureIsValid(vsfunc))
    {
      Error(DQERR_SPECIAL_FUNC_SIGNATURE, SpecialFuncKindName(vsfunc->special_kind));
      RecoverFailedFunctionDecl();
      return false;
    }

    if (SFK_MAIN == vsfunc->special_kind)
    {
      vsfunc->attr_has_linkage_name = true;
      vsfunc->attr_linkage_name = "dq_main";
    }
  }

  if (vsfunc->is_external && !aallow_external)
  {
    Error(DQERR_FUNC_NO_BODY_ALLOWED_AFTER, aowner_desc);
    RecoverFailedFunctionDecl();
    return false;
  }

  if (vsfunc->is_external && tfunc->HasVarArgsParameter())
    ErrorTxt(DQERR_NOT_SUPPORTED, "varargs parameters require a DQ function");

  if (tfunc->has_varargs && !vsfunc->is_external)
  {
    Error(DQERR_VARARGS_NOT_ALLOWED);
  }

  return true;
}

void ODqCompParser::ConsumeFunctionDeclarationEnd(bool has_body, const string & what)
{
  if (has_body)
  {
    Error(DQERR_FUNC_NO_BODY_ALLOWED_AFTER, what);
  }
  else if (not scf->CheckSymbol(".."))
  {
    Error(DQERR_FUNC_BODY_OR_FORWARD_EXPECTED);
  }
}

void ODqCompParser::ReadFunctionBody(OValSymFunc * bodyfunc)
{
  curvsfunc = bodyfunc;
  if (bodyfunc->is_asm)
  {
    ReadAsmFunctionBody(bodyfunc);
    curvsfunc = nullptr;
    return;
  }

  ReadFunctionStatementBlock(*bodyfunc, "endfunc");
  bodyfunc->scpos_endfunc = scf->prevpos;
  bodyfunc->has_body = true;
  bodyfunc->UpdateTrivialBodyFlags();

  if (bodyfunc->vsresult and not bodyfunc->vsresult->initialized)
  {
    Error(DQERR_FUNC_RESULT_NOT_SET, bodyfunc->name, &bodyfunc->scpos_endfunc);
  }

  ValidateConstructorEmbeddedObjects(bodyfunc);

  curvsfunc = nullptr;
}

void ODqCompParser::ReadFunctionStatementBlock(OValSymFunc & function, const char * closer)
{
  bool track_body = g_opt.langserver_worker;
  if (track_body) scf->SaveCurPos(function.scpos_body_start);
  string block_end;
  ReadStatementBlock(function.body, closer, track_body ? &block_end : nullptr);
  if (track_body)
  {
    if (block_end.empty()) scf->SaveCurPos(function.scpos_body_end);
    else function.scpos_body_end = scf->prevpos;
  }
}

void ODqCompParser::DeclareFunctionSymbol(OValSymFunc * fn, OScope * decl_scope, bool ahidden_decl)
{
  if (ahidden_decl)
  {
    decl_scope->DefineValSym(fn);
    g_module->DeclareHiddenValSym(fn->owner_compound_type != nullptr, fn);
    PrepareFuncDecl(scpos_statement_start, fn);
  }
  else
  {
    AddDeclFunc(scpos_statement_start, fn);
  }
}

void ODqCompParser::DeclareOverloadSet(OValSymOverloadSet * ovset, OScope * decl_scope, bool ahidden_decl)
{
  if (ahidden_decl)
  {
    decl_scope->DefineValSym(ovset);
    g_module->DeclareHiddenValSym(ovset->owner_compound_type != nullptr, ovset);
  }
  else
  {
    AddDeclOverloadSet(scpos_statement_start, ovset);
  }
}

bool ODqCompParser::ResolveForwardDecl(OValSymFunc * fwdfunc, OValSymFunc *& vsfunc, OScope * body_parent_scope,
                                       bool is_declaration_only, bool has_body)
{
  if (!fwdfunc || !vsfunc)
  {
    return false;
  }

  auto cleanup_new_func = [&]()
  {
    if (curvsfunc == vsfunc)
    {
      curvsfunc = nullptr;
    }
    delete vsfunc;
    vsfunc = nullptr;
  };

  if (!fwdfunc->CheckForwardDeclMatch(vsfunc))
  {
    RecoverFailedFunctionDecl();
    cleanup_new_func();
    return true;
  }

  if (string conflict = fwdfunc->IrqConflict(vsfunc); !conflict.empty())
  {
    Error(DQERR_ATTR_CONFLICT, "[[irq]] and [[" + conflict + "]]");
    RecoverFailedFunctionDecl();
    cleanup_new_func();
    return true;
  }

  if (fwdfunc->attr_optlevel && vsfunc->attr_optlevel && fwdfunc->attr_optlevel != vsfunc->attr_optlevel)
  {
    Error(DQERR_ATTR_CONFLICT, "different optimization levels on declaration and definition");
  }

  if ((fwdfunc->attr_is_always_inline || vsfunc->attr_is_always_inline)
      && (fwdfunc->attr_is_noinline || vsfunc->attr_is_noinline))
  {
    OScPosition errpos(scf->curfile, scf->curp);
    Error(DQERR_ATTR_CONFLICT, "[[always_inline]] and [[noinline]]", &errpos);
    RecoverFailedFunctionDecl();
    cleanup_new_func();
    return true;
  }

  if ((fwdfunc->attr_is_weak || vsfunc->attr_is_weak)
      && (fwdfunc->is_external || vsfunc->is_external))
  {
    Error(DQERR_ATTR_CONFLICT, "[[weak]] and [[external]]");
    fwdfunc->MergeForwardDeclFrom(vsfunc, false);
    ConsumeFunctionDeclarationEnd(has_body, "external function declaration");
    cleanup_new_func();
    return true;
  }

  if (vsfunc->is_external)
  {
    fwdfunc->MergeForwardDeclFrom(vsfunc, false);
    ConsumeFunctionDeclarationEnd(has_body, "external function declaration");
    cleanup_new_func();
    return true;
  }

  if (is_declaration_only)
  {
    fwdfunc->MergeForwardDeclFrom(vsfunc, false);
    ConsumeFunctionDeclarationEnd(has_body, "function declaration");
    cleanup_new_func();
    return true;
  }

  fwdfunc->MergeForwardDeclFrom(vsfunc, true);
  fwdfunc->ResetBodyScope(body_parent_scope);
  PrepareFuncDecl(scpos_statement_start, fwdfunc);
  cleanup_new_func();
  ReadFunctionBody(fwdfunc);
  return true;
}

bool ODqCompParser::FinishFunctionDecl(OValSymFunc *& vsfunc, OScope * decl_scope, OScope * body_parent_scope,
                                       bool ahidden_decl, bool aallow_external, const string & aowner_desc)
{
  if (!vsfunc || !decl_scope || !body_parent_scope)
  {
    return false;
  }

  auto cleanup_new_func = [&]()
  {
    if (curvsfunc == vsfunc)
    {
      curvsfunc = nullptr;
    }
    delete vsfunc;
    vsfunc = nullptr;
  };

  OTypeFunc * tfunc = dynamic_cast<OTypeFunc *>(vsfunc->ptype);
  if (!tfunc)
  {
    return false;
  }

  if (!ParseAttributes(false))
  {
    SkipToModuleStatementStart();
    cleanup_new_func();
    return false;
  }

  if (!ValidateFunctionDecl(vsfunc, aallow_external, aowner_desc))
  {
    cleanup_new_func();
    return false;
  }

  scf->SkipWhite();
  bool has_body = scf->CheckSymbol(":", false) || scf->CheckSymbol("{", false);
  bool is_declaration_only = scf->CheckSymbol("..", false);
  if (!has_body && !is_declaration_only)
  {
    Error(DQERR_FUNC_BODY_OR_FORWARD_EXPECTED);
    RecoverFailedFunctionDecl();
    cleanup_new_func();
    return false;
  }

  if (vsfunc->is_asm)
  {
    if (vsfunc->is_external || vsfunc->attr_is_abstract)
    {
      string conflict = vsfunc->is_external ? "[[asm]] and [[external]]" : "[[asm]] and [[abstract]]";
      Error(DQERR_ATTR_CONFLICT, conflict);
      RecoverFailedFunctionDecl();
      cleanup_new_func();
      return false;
    }
    if (!has_body || !scf->CheckSymbol(":", false))
    {
      Error(DQERR_ASM_FUNC_BODY);
      RecoverFailedFunctionDecl();
      cleanup_new_func();
      return false;
    }
  }

  OValSym * existing = decl_scope->FindValSym(vsfunc->name, nullptr, false);
  if (!existing && !section_public)
  {
    OValSym * public_existing = g_module->scope_pub->FindValSym(vsfunc->name, nullptr, false);
    if (vsfunc->attr_is_overload)
    {
      if (auto * ovset = dynamic_cast<OValSymOverloadSet *>(public_existing))
      {
        OValSymFunc * matching_decl = ovset->FindMatchingOverloadDecl(tfunc);
        if (matching_decl && matching_decl->IsForwardDecl())
        {
          existing = ovset;
        }
      }
    }
    else if (auto * public_func = dynamic_cast<OValSymFunc *>(public_existing))
    {
      if (public_func->IsForwardDecl())
      {
        existing = public_func;
      }
    }
  }

  if (vsfunc->attr_is_overload)
  {
    OValSymOverloadSet * ovset = dynamic_cast<OValSymOverloadSet *>(existing);
    if (!existing)
    {
      ovset = new OValSymOverloadSet(scpos_statement_start, vsfunc->name, g_builtins->type_func);
      ovset->owner_compound_type = vsfunc->owner_compound_type;
      ovset->generated_linkage_prefix = vsfunc->generated_linkage_name;
      ovset->member_visibility = vsfunc->member_visibility;
      PrepareFuncDecl(scpos_statement_start, vsfunc);
      ovset->AddFunc(vsfunc);
      DeclareOverloadSet(ovset, decl_scope, ahidden_decl);
    }
    else if (ovset)
    {
      if (!ovset->HasMatchingReturnType(static_cast<OTypeFunc *>(vsfunc->ptype)))
      {
        Error(DQERR_OVERLOAD_RETURN_TYPE, vsfunc->name);
        RecoverFailedFunctionDecl();
        cleanup_new_func();
        return false;
      }

      OValSymFunc * matching_decl = ovset->FindMatchingOverloadDecl(static_cast<OTypeFunc *>(vsfunc->ptype));
      if (matching_decl)
      {
        if (matching_decl->IsForwardDecl())
        {
          return ResolveForwardDecl(matching_decl, vsfunc, body_parent_scope, is_declaration_only, has_body);
        }

        Error(DQERR_OVERLOAD_DUP_SIGNATURE, vsfunc->name);
        RecoverFailedFunctionDecl();
        cleanup_new_func();
        return false;
      }

      PrepareFuncDecl(scpos_statement_start, vsfunc);
      ovset->AddFunc(vsfunc);
    }
    else
    {
      Error(DQERR_OVERLOAD_MIXED_DECL, vsfunc->name);
      RecoverFailedFunctionDecl();
      cleanup_new_func();
      return false;
    }
  }
  else
  {
    if (dynamic_cast<OValSymOverloadSet *>(existing))
    {
      Error(DQERR_OVERLOAD_MIXED_DECL, vsfunc->name);
      RecoverFailedFunctionDecl();
      cleanup_new_func();
      return false;
    }

    if (auto * existing_func = dynamic_cast<OValSymFunc *>(existing))
    {
      if (existing_func->IsForwardDecl())
      {
        return ResolveForwardDecl(existing_func, vsfunc, body_parent_scope, is_declaration_only, has_body);
      }

      Error(DQERR_VS_ALREADY_DECL_SCOPE, vsfunc->name, decl_scope->debugname);
      RecoverFailedFunctionDecl();
      cleanup_new_func();
      return false;
    }

    if (existing)
    {
      Error(DQERR_VS_ALREADY_DECL_SCOPE, vsfunc->name, decl_scope->debugname);
      RecoverFailedFunctionDecl();
      cleanup_new_func();
      return false;
    }

    DeclareFunctionSymbol(vsfunc, decl_scope, ahidden_decl);
  }

  if (vsfunc->is_external)
  {
    ConsumeFunctionDeclarationEnd(has_body, "external function declaration");
    curvsfunc = nullptr;
    return true;
  }

  if (is_declaration_only)
  {
    ConsumeFunctionDeclarationEnd(has_body, "function declaration");
    curvsfunc = nullptr;
    return true;
  }

  ReadFunctionBody(vsfunc);
  return true;
}

bool ODqCompParser::ParseMethodHeader(const string & after_token, string & rmethod_name,
                                      EObjectSpecFuncKind & rspec_kind)
{
  scf->SkipWhite();
  bool specfunc_decl = scf->CheckSymbol("*");

  if (not scf->ReadIdentifier(rmethod_name))
  {
    Error(DQERR_ID_EXP_AFTER, after_token);
    return false;
  }
  if (IsReservedIntrinsicName(rmethod_name))
  {
    Error(DQERR_INTRINSIC_NAME_RESERVED, rmethod_name);
    RecoverFailedFunctionDecl();
    return false;
  }

  rspec_kind = OSF_NONE;
  if (specfunc_decl)
  {
    rspec_kind = ObjectSpecFuncKindFromName(rmethod_name);
    if (OSF_NONE == rspec_kind)
    {
      ErrorTxt(DQERR_OBJ_SPEC_FUNC_INVALID, rmethod_name);
      RecoverFailedFunctionDecl();
      return false;
    }
  }
  return true;
}

bool ODqCompParser::FinishCompoundMethod(OValSymFunc *& vsfunc, OCompoundType * compound_type)
{
  auto * tfunc = static_cast<OTypeFunc *>(vsfunc->ptype);
  EObjectSpecFuncKind objspecfunc_kind = vsfunc->object_specfunc_kind;
  if ((OSF_DESTROY == objspecfunc_kind) && (!tfunc->params.empty() || tfunc->rettype))
  {
    ErrorTxt(DQERR_SPECIAL_FUNC_SIGNATURE, "Destroy must not have parameters or a return value");
  }
  if ((OSF_CREATE == objspecfunc_kind) && tfunc->rettype)
  {
    ErrorTxt(DQERR_SPECIAL_FUNC_SIGNATURE, "Create must not have a return value");
  }
  OTypeObject * object_type = dynamic_cast<OTypeObject *>(compound_type);
  if (!object_type && (OSF_NONE != objspecfunc_kind))
  {
    ErrorTxt(DQERR_OBJ_SPEC_FUNC_INVALID, "struct methods cannot be constructors or destructors");
    RecoverFailedFunctionDecl();
    curvsfunc = nullptr;
    delete vsfunc;
    vsfunc = nullptr;
    return false;
  }

  InjectObjectReceiver(vsfunc, compound_type);

  string owner_desc = object_type ? "object method declaration" : "struct method declaration";
  bool ok = FinishFunctionDecl(vsfunc, compound_type->Members(), compound_type->Members(), true, false, owner_desc);
  if (ok && vsfunc && object_type && (OSF_NONE != objspecfunc_kind))
  {
    if (OSF_CREATE == objspecfunc_kind)
    {
      object_type->constructors.push_back(vsfunc);
    }
    else
    {
      object_type->destructor = vsfunc;
    }
  }
  return ok;
}

bool ODqCompParser::ReadCompoundMethod(OCompoundType * compound_type, EMemberVisibility avisibility)
{
  string method_name;
  EObjectSpecFuncKind objspecfunc_kind = OSF_NONE;
  if (!ParseMethodHeader("func", method_name, objspecfunc_kind))
  {
    return false;
  }

  OTypeFunc   * tfunc  = new OTypeFunc(method_name);
  OValSymFunc * vsfunc = new OValSymFunc(scpos_statement_start, method_name, tfunc, compound_type->Members());
  vsfunc->owner_compound_type = compound_type;
  vsfunc->generated_linkage_name = compound_type->name + "." + method_name;
  vsfunc->object_specfunc_kind = objspecfunc_kind;
  vsfunc->member_visibility = avisibility;
  curvsfunc = vsfunc;

  ParseFunctionSignature(tfunc, false, method_name, true);
  return FinishCompoundMethod(vsfunc, compound_type);
}

bool ODqCompParser::ReadObjectProperty(OTypeObject * object_type, EMemberVisibility avisibility)
{
  string property_name;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(property_name))
  {
    Error(DQERR_ID_EXP_AFTER, "property");
    return false;
  }
  OScPosition property_pos = scf->prevpos;
  scf->SkipWhite();
  if (!scf->CheckSymbol(":"))
  {
    Error(DQERR_TYPE_SPECIFIER_EXP_AFTER, property_name);
    return false;
  }

  auto * property = new OValSymProperty(property_pos, property_name, nullptr);
  property->member_visibility = avisibility;

  scf->SkipWhite();
  OScPosition type_start;
  scf->SaveCurPos(type_start);
  bool indexed = false;
  if (scf->CheckSymbol("["))
  {
    scf->SkipWhite();
    indexed = !scf->CheckSymbol("]", false) && !scf->CheckSymbol("*", false) && !scf->IsIntLiteral();
  }
  scf->SetCurPos(type_start);

  if (indexed)
  {
    scf->CheckSymbol("[");
    while (!scf->Eof())
    {
      OPropertyIndex index;
      scf->SkipWhite();

      OScPosition index_start;
      scf->SaveCurPos(index_start);
      string first_id;
      if (scf->ReadIdentifier(first_id))
      {
        scf->SkipWhite();
        if (scf->CheckSymbol(":"))
        {
          index.name = first_id;
        }
        else
        {
          scf->SetCurPos(index_start);
        }
      }

      scf->SkipWhite();
      OScPosition mode_start;
      scf->SaveCurPos(mode_start);
      string mode_name;
      EParamMode mode = FPM_VALUE;
      if (scf->ReadIdentifier(mode_name) && ParseParamModeKeyword(mode_name, mode))
      {
        index.mode = mode;
        if (FPM_VALUE != mode && FPM_REFIN != mode)
        {
          Error(DQERR_PROPERTY_ACCESSOR_MODE, property_name, &property->scpos);
        }
      }
      else
      {
        scf->SetCurPos(mode_start);
      }

      index.ptype = ParseTypeSpec();
      if (!index.ptype)
      {
        delete property;
        return false;
      }
      if (AsAutoFreeType(index.ptype))
      {
        Error(DQERR_NOT_SUPPORTED, "autofree property index", &property->scpos);
        delete property;
        return false;
      }
      property->indices.push_back(index);

      scf->SkipWhite();
      if (scf->CheckSymbol("]"))
      {
        break;
      }
      if (!scf->CheckSymbol(","))
      {
        Error(DQERR_MISSING_COMMA_IN, "property index list");
        delete property;
        return false;
      }
    }
    property->ptype = ParseTypeSpec();
  }
  else
  {
    property->ptype = ParseTypeSpec();
  }

  if (!property->ptype)
  {
    delete property;
    return false;
  }
  if (AsAutoFreeType(property->ptype))
  {
    Error(DQERR_NOT_SUPPORTED, "autofree property", &property->scpos);
    delete property;
    return false;
  }

  bool seen_default = false;
  bool seen_read = false;
  bool seen_write = false;
  string read_name;
  string write_name;
  OScPosition read_pos;
  OScPosition write_pos;
  int last_stage = -1;

  while (!scf->Eof())
  {
    int previous_line = scf->last_token_end_line;
    scf->SkipWhite();
    if (scf->curline > previous_line)
    {
      break;
    }

    string specifier;
    if (!scf->ReadIdentifier(specifier))
    {
      break;
    }

    int stage = ("default" == specifier ? 0 : ("read" == specifier ? 1 : ("write" == specifier ? 2 : -1)));
    if (stage < 0)
    {
      break;
    }
    bool duplicate = (0 == stage && seen_default) || (1 == stage && seen_read) || (2 == stage && seen_write);
    if (duplicate)
    {
      Error(DQERR_PROPERTY_SPECIFIER_DUPLICATE, specifier);
    }
    else if (stage < last_stage)
    {
      Error(DQERR_PROPERTY_SPECIFIER_ORDER, specifier);
    }
    last_stage = max(last_stage, stage);

    if (0 == stage)
    {
      seen_default = true;
      property->is_default = true;
      continue;
    }

    string accessor_name;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(accessor_name))
    {
      Error(DQERR_ID_EXP_AFTER, specifier);
      continue;
    }
    if (1 == stage)
    {
      seen_read = true;
      if (read_name.empty())
      {
        read_name = accessor_name;
        read_pos = scf->prevpos;
      }
    }
    else
    {
      seen_write = true;
      if (write_name.empty())
      {
        write_name = accessor_name;
        write_pos = scf->prevpos;
      }
    }
  }

  if (!seen_read && !seen_write)
  {
    Error(DQERR_PROPERTY_ACCESSOR_REQUIRED, &property->scpos);
  }
  if (property->is_default && !property->IsIndexed())
  {
    Error(DQERR_PROPERTY_DEFAULT_INDEXED, &property->scpos);
  }

  auto resolve_accessor = [&](const string & accessor_name, const OScPosition & position, bool write,
                              OValSym *& raccessor, OCompoundType *& rdecl_type)
  {
    if (accessor_name.empty())
    {
      return;
    }
    switch (property->ResolveAccessor(object_type, accessor_name, write,
                                      raccessor, rdecl_type, object_type))
    {
      case PAS_OK:
        g_module->RecordReference(position, raccessor);
        break;
      case PAS_NOT_FOUND:
      case PAS_NOT_VISIBLE:
      case PAS_IS_PROPERTY:
        Error(DQERR_PROPERTY_ACCESSOR_UNKNOWN, accessor_name, &property->scpos);
        break;
      case PAS_INDEXED_REQUIRES_METHOD:
        Error(DQERR_PROPERTY_INDEXED_ACCESSOR_METHOD, accessor_name, &property->scpos);
        break;
      case PAS_TYPE_MISMATCH:
        Error(DQERR_PROPERTY_ACCESSOR_TYPE, accessor_name, &property->scpos);
        break;
      case PAS_MODE_MISMATCH:
        Error(DQERR_PROPERTY_ACCESSOR_MODE, accessor_name, &property->scpos);
        break;
      case PAS_SIGNATURE_MISMATCH:
      case PAS_AMBIGUOUS:
        Error(DQERR_PROPERTY_ACCESSOR_SIGNATURE, accessor_name, &property->scpos);
        break;
    }
  };

  resolve_accessor(read_name, read_pos, false, property->read_accessor, property->read_decl_type);
  resolve_accessor(write_name, write_pos, true, property->write_accessor, property->write_decl_type);

  object_type->AddProperty(property);
  return true;
}

void ODqCompParser::ParseObjectDecl()
{
  // note: "object" is already consumed
  // syntax form: "object Name:\n  field : type;  func Method(...): ... endfunc\nendobject" or "object Name { ... }"

  SCompoundDeclHeader header;
  if (!BeginCompoundDecl(TK_OBJECT, "object", DQERR_OBJECT_BODY_OR_FORWARD_EXPECTED, header))
  {
    return;
  }
  if (CDS_FORWARD == header.decl_start)
  {
    return;
  }

  auto * object_type = static_cast<OTypeObject *>(header.compound_type);
  string block_closer;
  ParseCompoundBlockStart("endobject", block_closer);

  OScPosition mempos;
  string membername;
  EMemberVisibility current_visibility = MV_PUBLIC;

  while (not scf->Eof())
  {
    scf->SkipWhite();

    if (CheckCompoundBlockEnd(block_closer))
    {
      break;
    }

    if (!ParseAttributes(true))
    {
      SkipCurStatement();
      continue;
    }

    scf->SkipWhite();
    if (CheckCompoundBlockEnd(block_closer))
    {
      if (attr->flags)
      {
        attr->CheckInvalidAttributes(ATGT_NONE);
      }
      break;
    }

    scf->SaveCurPos(mempos);
    scpos_statement_start = mempos;

    if (not scf->ReadIdentifier(membername))
    {
      StatementError(DQERR_STRUCT_MBID_EXPECTED);
      break;
    }

    if ("func" == membername)
    {
      ReadCompoundMethod(object_type, current_visibility);
      continue;
    }

    if ("union" == membername)
    {
      OAttr field_attr = *attr;
      if (!ParseNestedUnionField(object_type, current_visibility, field_attr))
      {
        break;
      }
      continue;
    }

    if ("private" == membername)
    {
      current_visibility = MV_PRIVATE;
      continue;
    }
    if ("protected" == membername)
    {
      current_visibility = MV_PROTECTED;
      continue;
    }
    if ("public" == membername)
    {
      current_visibility = MV_PUBLIC;
      continue;
    }
    if ("property" == membername)
    {
      g_module->RecordContextualKeyword(mempos, membername);
      ReadObjectProperty(object_type, current_visibility);
      continue;
    }

    scf->SkipWhite();
    OExpr * field_init_expr = nullptr;
    if (scf->CheckSymbol("<-"))
    {
      SEmbeddedObjectBinding embedded_binding;
      if (!ParseEmbeddedObjectBinding(membername, embedded_binding))
      {
        SkipCurStatement();
        continue;
      }

      if (!ParseAttributes(false))
      {
        SkipCurStatement();
        continue;
      }

      if (!embedded_binding.ValidateConstructor(this))
      {
        break;
      }

      CheckStatementClose();

      OValSym * mvsym = embedded_binding.ptype->CreateValSym(mempos, membername);
      embedded_binding.ApplyTo(mvsym);
      mvsym->member_visibility = current_visibility;
      mvsym->ApplyAttributes(attr, ATGT_STRUCT_MEMBER);
      object_type->AddMember(mvsym);
      continue;
    }

    if (not scf->CheckSymbol(":"))
    {
      StatementError(DQERR_TYPE_SPECIFIER_EXP_AFTER, membername);
      break;
    }

    OType * mtype = ParseTypeSpec();
    if (not mtype)  break;

    OTypeObject * member_object = dynamic_cast<OTypeObject *>(mtype->ResolveAlias());
    bool object_ref_member = member_object;

    scf->SkipWhite();
    if (scf->CheckSymbol("="))
    {
      field_init_expr = ParseExpression();
      if (!field_init_expr)
      {
        break;
      }
      if (!CheckAssignType(mtype, &field_init_expr, "field initializer"))
      {
        delete field_init_expr;
        break;
      }
    }

    if (!ParseAttributes(false))
    {
      SkipCurStatement();
      continue;
    }

    CheckStatementClose();

    OValSym * mvsym = mtype->CreateValSym(mempos, membername);
    mvsym->initialized = true;
    if (object_ref_member)
    {
      auto * objsym = dynamic_cast<OVsObject *>(mvsym);
      if (!objsym)
      {
        throw logic_error(format("Object reference member \"{}\" was not created as OVsObject", membername));
      }
      objsym->SetObjectStorage(OSK_OBJECT_REF);
    }
    mvsym->field_init_expr = field_init_expr;
    mvsym->member_visibility = current_visibility;
    mvsym->ApplyAttributes(attr, ATGT_STRUCT_MEMBER);
    object_type->AddMember(mvsym);
  }

  bool need_generated_ctors = object_type->constructors.empty();
  if (need_generated_ctors && object_type->GetBaseObject() && !object_type->GetBaseObject()->constructors.empty())
  {
    size_t ctor_count = object_type->GetBaseObject()->constructors.size();
    for (size_t i = 0; i < ctor_count; ++i)
    {
      AddGeneratedObjectConstructor(object_type, object_type->GetBaseObject()->constructors[i],
                                    scpos_statement_start, ctor_count);
    }
    need_generated_ctors = false;
  }

  if (need_generated_ctors)
  {
    OValSymFunc * inherited_ctor = (object_type->base_type
        ? object_type->GetBaseObject()->FindSpecialMethod(OSF_CREATE, 0)
        : nullptr);
    if (object_type->base_type && !inherited_ctor)
    {
      Error(DQERR_OVERLOAD_NO_MATCH, "Create");
    }
    else
    {
      AddGeneratedObjectConstructor(object_type, inherited_ctor, scpos_statement_start, 1);
    }
  }

  if (!object_type->destructor)
  {
    OValSymFunc * inherited_dtor = (object_type->base_type
        ? object_type->GetBaseObject()->FindSpecialMethod(OSF_DESTROY)
        : nullptr);
    AddGeneratedObjectDestructor(object_type, inherited_dtor, scpos_statement_start);
  }

  object_type->UpdateObjectInheritanceFlags();
  object_type->EnsureLayout();
  header.Finish();
}

void ODqCompParser::ParseQualifiedObjectFunction(const string & object_name, const OScPosition & name_pos)
{
  string method_name;
  EObjectSpecFuncKind objspecfunc_kind = OSF_NONE;
  if (!ParseMethodHeader(object_name + ".", method_name, objspecfunc_kind))
  {
    return;
  }

  OTypeFunc * tfunc = new OTypeFunc(method_name);
  ParseFunctionSignature(tfunc, false, method_name, true);

  OType * foundtype = cur_mod_scope->FindType(object_name);
  g_module->RecordReference(name_pos, foundtype);
  if (!foundtype)
  {
    Error(DQERR_TYPE_UNKNOWN, object_name);
    delete tfunc;
    RecoverFailedFunctionDecl();
    return;
  }

  OCompoundType * compound_type = dynamic_cast<OCompoundType *>(foundtype->ResolveAlias());
  if (!compound_type)
  {
    Error(DQERR_TYPE_EXPECTED, "compound", foundtype->name);
    delete tfunc;
    RecoverFailedFunctionDecl();
    return;
  }

  OValSymFunc * vsfunc = new OValSymFunc(scpos_statement_start, method_name, tfunc, compound_type->Members());
  vsfunc->owner_compound_type = compound_type;
  vsfunc->generated_linkage_name = compound_type->name + "." + method_name;
  vsfunc->object_specfunc_kind = objspecfunc_kind;
  curvsfunc = vsfunc;

  FinishCompoundMethod(vsfunc, compound_type);
}

void ODqCompParser::ParseSubFunction()
{
  OValSymFunc * parent = curvsfunc;
  bool allowed = parent && !parent->parent_function;
  if (!parent) Error(DQERR_SUBFN_SCOPE);
  else if (parent->parent_function) Error(DQERR_SUBFN_NESTING);

  string name;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(name))
  {
    StatementError(DQERR_ID_EXP_AFTER, "subfn");
    return;
  }
  auto * fn = new OValSymFunc(scpos_statement_start, name, new OTypeFunc(name), curscope);
  fn->parent_function = parent;
  // Retain the enclosing method's lexical member and access-control context;
  // subfunctions do not introduce a source-level receiver parameter.
  fn->owner_compound_type = parent ? parent->owner_compound_type : nullptr;
  fn->receiver_arg = parent ? parent->receiver_arg : nullptr;
  ParseFunctionSignature(fn->GetTypeFunc(), false, name, true);
  if (IsReservedIntrinsicName(name)) Error(DQERR_INTRINSIC_NAME_RESERVED, name);
  if (fn->GetTypeFunc()->has_varargs) Error(DQERR_VARARGS_NOT_ALLOWED);

  if (allowed)
  {
    curscope->DefineValSym(fn);
    parent->subfunctions.push_back(fn);
  }
  PrepareFuncDecl(fn->scpos, fn);

  vector<OValSym *> uninitialized;
  for (OScope * scope = curscope; parent && scope && scope->GetFunction() == parent; scope = scope->parent_scope)
  {
    for (const auto & [name, symbol] : scope->valsyms)
    {
      if (!symbol->initialized) uninitialized.push_back(symbol);
    }
  }
  auto * saved_loop = current_loop;
  int saved_except_depth = except_depth;
  OScPosition saved_stmtpos = scpos_statement_start;
  current_loop = nullptr;
  except_depth = 0;
  curvsfunc = fn;
  ReadFunctionStatementBlock(*fn, "endsubfn");
  fn->scpos_endfunc = scf->prevpos;
  fn->has_body = true;
  fn->UpdateTrivialBodyFlags();
  if (fn->vsresult && !fn->vsresult->initialized)
  {
    Error(DQERR_FUNC_RESULT_NOT_SET, name, &fn->scpos_endfunc);
  }
  // Defining a helper does not execute its writes to enclosing variables.
  for (OValSym * symbol : uninitialized) symbol->initialized = false;
  current_loop = saved_loop;
  except_depth = saved_except_depth;
  scpos_statement_start = saved_stmtpos;
  curvsfunc = parent;
  if (!allowed) delete fn;
}

void ODqCompParser::ParseFunction()
{
  // note: "func" is already consumed
  // syntax form: "func identifier[(arglist)] [-> return_type] <: statement_block | { statement_block } | ..>"

  string   sid;

  scf->SkipWhite();
  bool special_decl = scf->CheckSymbol("*");
  if (not scf->ReadIdentifier(sid))
  {
    Error(DQERR_ID_EXP_AFTER, "func");
    return;
  }
  if (IsReservedIntrinsicName(sid))
  {
    Error(DQERR_INTRINSIC_NAME_RESERVED, sid);
    RecoverFailedFunctionDecl();
    return;
  }

  const OScPosition name_pos = scf->prevpos;
  ESpecialFuncKind special_kind = SFK_NONE;
  if (special_decl)
  {
    special_kind = SpecialFuncKindFromName(sid);
    if (SFK_NONE == special_kind)
    {
      Error(DQERR_SPECIAL_FUNC_UNKNOWN, sid);
      RecoverFailedFunctionDecl();
      return;
    }
  }
  else if (SFK_NONE != SpecialFuncKindFromName(sid))
  {
    Error(DQERR_SPECIAL_FUNC_RESERVED, sid);
    RecoverFailedFunctionDecl();
    return;
  }

  scf->SkipWhite();
  if (scf->CheckSymbol("."))
  {
    if (special_decl)
    {
      ErrorTxt(DQERR_SPECIAL_FUNC_INVALID, "special functions are not valid as object methods");
      RecoverFailedFunctionDecl();
      return;
    }
    ParseQualifiedObjectFunction(sid, name_pos);
    return;
  }

  OTypeFunc    * tfunc  = new OTypeFunc(sid);
  OValSymFunc  * vsfunc = new OValSymFunc(scpos_statement_start, sid, tfunc, cur_mod_scope);
  vsfunc->special_kind = special_kind;
  curvsfunc = vsfunc;

  ParseFunctionSignature(tfunc, false, sid, true);
  FinishFunctionDecl(vsfunc, cur_mod_scope, cur_mod_scope, false, true, "function declaration");
}

// Table-driven binary operator parser: shared logic for all precedence levels


bool ODqCompParser::ParseDirectiveString(const OScPosition & scpos, string & result,
                                       const TDiagDefErr & missing_diag, const string & context)
{
  OScPosition * saved_errorpos = errorpos;
  OStmtBlock * saved_block = curblock;
  OScPosition position = scpos;

  errorpos = &position;
  // Interpolations resolve in the current scope without emitting runtime code.
  curblock = nullptr;
  scf->SetDirectiveExprMode(true);

  scf->SkipWhite();
  bool valid = false;
  if (scf->curp >= scf->bufend || (*scf->curp != '"' && *scf->curp != '\''))
  {
    Error(missing_diag, context);
  }
  else
  {
    OScPosition literalpos;
    scf->SaveCurPos(literalpos);
    valid = ParseStringLiteral(result);
    if (!valid)
    {
      // Recover past the literal so its interpolation braces cannot close #{...}.
      scf->SetCurPos(literalpos);
      scf->ReadQuotedString(result);
    }
  }
  scf->SkipWhite();

  errorpos = saved_errorpos;
  curblock = saved_block;
  scf->SetDirectiveExprMode(false);
  return valid;
}

void ODqCompParser::ParseDirectiveMessage(const OScPosition & scpos, const string & directive)
{
  string message;
  if (!ParseDirectiveString(scpos, message, DQERR_CDIR_MESSAGE, directive)) return;
  OScPosition position = scpos;
  if (directive == "warning") WarningTxt(DQWARN_CDIR_WARNING, message, &position);
  else ErrorTxt(DQERR_CDIR_ERROR, message, &position);
}

OValSymConst * ODqCompParser::ParseDefineConst(const OScPosition & scpos, const string & sid)
{
  OScPosition    saved_stmtpos = scpos_statement_start;
  OScPosition *  saved_errorpos = errorpos;
  OStmtBlock *   saved_block = curblock;

  scpos_statement_start = scpos;
  errorpos = &scpos_statement_start;
  // Resolve types and initializers in the surrounding scope, as for const.
  // The feeder registers only the resulting declaration in @def.
  curblock = nullptr;
  scf->SetDirectiveExprMode(true);

  scf->SkipWhite();
  OType * ptype = nullptr;
  OValue * value = nullptr;
  if (scf->CheckSymbol(":", false) || scf->CheckSymbol("=", false))
  {
    value = ParseConstInitializer(sid, ptype, true);
  }
  else
  {
    ptype = g_builtins->type_bool;
    value = new OValueBool(ptype, true);
  }
  OValSymConst * result = value ? new OValSymConst(scpos_statement_start, sid, ptype, value) : nullptr;

  scpos_statement_start = saved_stmtpos;
  errorpos = saved_errorpos;
  curblock = saved_block;
  scf->SetDirectiveExprMode(false);

  return result;
}

bool ODqCompParser::ParseDefineCondition(const OScPosition & scpos, bool * rok)
{
  OScPosition    saved_stmtpos = scpos_statement_start;
  OScPosition *  saved_errorpos = errorpos;
  OScope *       saved_scope = curscope;
  OStmtBlock *   saved_block = curblock;

  scpos_statement_start = scpos;
  errorpos = &scpos_statement_start;
  // Keep the scope active at the directive location.  Preprocessor values are
  // still available explicitly through the @def namespace.
  curblock = nullptr;
  scf->SetDirectiveExprMode(true);

  bool     result = false;
  bool     ok = false;
  OExpr *  valueexpr = nullptr;

  scf->SkipWhite();
  valueexpr = ParseExpression();
  if (!valueexpr)
  {
    goto cleanup;
  }

  if (!valueexpr->ResolvedType() || (TK_BOOL != valueexpr->ResolvedType()->kind))
  {
    ErrorTxt(DQERR_CDIR_EXPR, "Preprocessor condition must be a boolean expression");
    goto cleanup;
  }

  {
    OValueBool cond(g_builtins->type_bool, false);
    if (!cond.CalculateConstant(valueexpr))
    {
      goto cleanup;
    }
    result = cond.value;
    ok = true;
  }

cleanup:
  delete valueexpr;

  scpos_statement_start = saved_stmtpos;
  errorpos = saved_errorpos;
  curscope = saved_scope;
  curblock = saved_block;
  scf->SetDirectiveExprMode(false);

  if (rok)
  {
    *rok = ok;
  }

  return result;
}
