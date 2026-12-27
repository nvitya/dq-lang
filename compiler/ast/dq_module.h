/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dq_module.h
 * authors: nvitya
 * created: 2026-02-07
 * brief:   DQ Module Classes
 */

#pragma once

#include <deque>
#include <string>
#include <format>
#include <vector>
#include "symbols.h"
#include "scope_builtins.h"
#include "scope_defines.h"
#include "module_intf.h"

using namespace std;

class OStmtBlock;
class OTypeEnum;
struct SEnumItem;

struct SValueReferences
{
  string name;
  EValSymKind kind;
  bool is_field;
  OScPosition declaration;
  vector<OScPosition> uses;
};

enum EDeclKind
{
  DK_TYPE,
  DK_VALSYM
};

class ODecl  // module top level declaration
{
public:
  EDeclKind   kind;
  bool        ispublic;
  OValue *    initvalue = nullptr;  // valid for the variable declarations only

  union
  {
    OType *      ptype;
    OValSym *    pvalsym;
  };

  ODecl(bool aispublic, OType * t)
  :
    kind(DK_TYPE),
    ispublic(aispublic),
    ptype(t)
  {
  }

  ODecl(bool aispublic, OValSym * v)
  :
    kind(DK_VALSYM),
    ispublic(aispublic),
    pvalsym(v)
  {
    initvalue = (v && v->ptype ? v->ptype->CreateValue() : nullptr);
  }

  virtual ~ODecl()
  {
    delete initvalue;
  }
};

class OModule : public OModuleIntf
{
private:
  typedef OModuleIntf  super;

public:
  struct SModuleReference
  {
    string origin;
    size_t start;
    size_t end;
    filesystem::path target;
  };

  vector<ODecl *>  declarations;
  vector<SModuleReference> module_references;
  // Keep bindings alive even if constant folding or error recovery discards the AST node.
  deque<SValueReferences> value_references;
  struct SSourceName
  {
    string name;
    OScPosition position;
  };
  vector<SSourceName> intrinsic_calls;
  vector<SSourceName> contextual_keywords;
  struct STypeReference
  {
    const OType * type;
    OScPosition position;
  };
  vector<STypeReference> type_references;
  struct SEnumReference
  {
    const OTypeEnum * owner;
    size_t index;
    OScPosition position;
  };
  vector<SEnumReference> enum_references;
  vector<OModuleIntf *>  loaded_modules;
  vector<OValSymFunc *>  imported_module_init_funcs;
  vector<string>   link_module_artifacts;
  string           last_interface_load_error;

  OScope *         scope_priv;
  OScope *         scope_local;

  LlDiScope *      di_scope = nullptr;
  OValSym *        module_init_guard = nullptr;
  OValSymFunc *    app_main_func = nullptr;
  OValSymFunc *    app_init_func = nullptr;
  bool             module_init_prefix_added = false;

  OModule()
  :
    super(g_defines, "module_pub")
  {
    scope_pub->warn_shadowing = true;
    scope_priv = new OScope(scope_pub,  "module_priv");
    scope_priv->warn_shadowing = true;
    scope_local = new OScope(nullptr, "module_local");
    scope_local->vs_lookup_parent = false;
  }

  virtual ~OModule();

  void RecordContextualKeyword(const OScPosition & position, const string & name);
  void RecordIntrinsicCall(const OScPosition & position, const string & name);
  void RecordDeclaration(const OScPosition & position, OValSym * symbol);
  void RecordReference(const OScPosition & position, OValSym * symbol);
  void RecordReference(const OScPosition & position, const OType * type);
  void RecordReference(const OScPosition & position, const OTypeEnum & owner, const SEnumItem & item);
  void DeclareDefine(bool apublic, OValSymConst * avalue);
  ODecl * DeclareType(bool apublic, OType * atype, OType * abefore = nullptr);
  ODecl * DeclareValSym(bool apublic, OValSym * avalsym);
  ODecl * DeclareHiddenValSym(bool apublic, OValSym * avalsym);
  void DiscardTypeDeclaration(OType * atype);
  void RegisterSpecialFunction(OValSymFunc * afunc);
  OValSymFunc * FindSpecialFunction(ESpecialFuncKind akind) const;
  OValSymFunc * EnsureAppInitFunc(OScPosition & scpos);
  void FinalizeModuleInitFunc();
  LlDiScope * GetDiScope();
  vector<OValSymFunc *> ModuleInitCallList(bool include_self);
  bool UseCompiledModule(const string & module_path, const string & namespace_name,
                         const string & interface_artifact_path, const string & link_artifact_path,
                         OScope * amerge_scope, bool ais_private,
                         EModuleUseMergeMode amerge_mode = MUM_ALL,
                         const vector<string> & asymbol_names = {},
                         bool areexport = false);

  bool TypeDeclared(const string & aname, OType ** rtype);
  bool ValSymDeclared(const string & aname, OValSym ** rvalsym);
};

extern OModule *  g_module;

void init_dq_module();
