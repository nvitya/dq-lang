/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc_parser.h
 * authors: nvitya
 * created: 2026-01-31
 * brief:
 */

#pragma once

#include "stdint.h"
#include "otype_compound.h"
#include <filesystem>
#include <string>
#include "comp_options.h"
#include "statements.h"
#include "errorcodes.h"
#include "dqc_parser_stmt.h"
#include "module_path.h"

using namespace std;

class OTypeFunc;
class OTypeFuncRef;
class OTypeObject;

class ODqCompParser : public ODqCompParserStmt
{
private:
  using             super = ODqCompParserStmt;

  enum ECompoundDeclStart
  {
    CDS_BLOCK,
    CDS_FORWARD,
    CDS_INVALID
  };

public:
  ODqCompParser();
  virtual ~ODqCompParser();

  void ParseModule();

public: // root level items
  bool ParseUseModulePath(OModulePath & rpath, OScPosition & rend);
  void ParseUseStatement();
  bool ParseUseSymbolList(const string & amodifier, vector<string> & rsymbol_names);
  void ParseRootTypeDecl();
  void ParseEnumDecl();
  void ParseFunction();
  void ParseSubFunction() override;
  void ParseStructDecl();
  void ParseUnionDecl();
  void ParseObjectDecl();

public: // utility
  filesystem::path CurrentSourcePath() const;
  OValSymConst * ParseDefineConst(const OScPosition & scpos, const string & sid);
  bool ParseDefineCondition(const OScPosition & scpos, bool * rok = nullptr);
  bool ParseDirectiveString(const OScPosition & scpos, string & result,
                            const TDiagDefErr & missing_diag, const string & context = "");
  void ParseDirectiveMessage(const OScPosition & scpos, const string & directive);

protected:
  struct SCompoundDeclHeader
  {
    OCompoundType * compound_type = nullptr;
    bool is_forward_def = false;
    ECompoundDeclStart decl_start = CDS_INVALID;

    void Discard();
    void Finish();
  };

  bool BeginCompoundDecl(ETypeKind akind,
                         const char * decl_keyword,
                         const TDiagDefErr & missing_body_err,
                         SCompoundDeclHeader & header);
  ECompoundDeclStart ParseCompoundDeclStart(bool is_forward_def, const TDiagDefErr & missing_error);
  void    ParseCompoundBlockStart(const string & end_keyword, string & rblock_closer);
  bool    CheckCompoundBlockEnd(const string & block_closer);
  bool    ParseUnionMembers(OCompoundType * union_type);
  bool    ParseNestedUnionField(OCompoundType * owner_type, EMemberVisibility avisibility,
                                OAttr field_attr);
  void    RecoverFailedFunctionDecl();
  bool    ReadAsmFunctionBody(OValSymFunc * func);
  bool    ParseInlineAsmHints(OValSymFunc * func);
  bool    FinalizeInlineAsm(OValSymFunc * func);
  bool    ValidateFunctionDecl(OValSymFunc * vsfunc, bool aallow_external, const string & aowner_desc);
  void    ConsumeFunctionDeclarationEnd(bool has_body, const string & what);
  void    ReadFunctionBody(OValSymFunc * bodyfunc);
  void    ReadFunctionStatementBlock(OValSymFunc & function, const char * closer);
  void    DeclareFunctionSymbol(OValSymFunc * fn, OScope * decl_scope, bool ahidden_decl);
  void    DeclareOverloadSet(OValSymOverloadSet * ovset, OScope * decl_scope, bool ahidden_decl);
  bool    ResolveForwardDecl(OValSymFunc * fwdfunc, OValSymFunc *& vsfunc, OScope * body_parent_scope,
                             bool is_declaration_only, bool has_body);
  bool    FinishFunctionDecl(OValSymFunc *& vsfunc, OScope * decl_scope, OScope * body_parent_scope,
                             bool ahidden_decl, bool aallow_external, const string & aowner_desc);
  bool    ParseMethodHeader(const string & after_token, string & rmethod_name,
                            EObjectSpecFuncKind & rspec_kind);
  bool    FinishCompoundMethod(OValSymFunc *& vsfunc, OCompoundType * compound_type);
  void    ParseQualifiedObjectFunction(const string & object_name, const OScPosition & name_pos);
  bool    ReadCompoundMethod(OCompoundType * compound_type, EMemberVisibility avisibility);
  bool    ReadObjectProperty(OTypeObject * object_type, EMemberVisibility avisibility);
};
