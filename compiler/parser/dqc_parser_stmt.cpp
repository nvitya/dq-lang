/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc_parser_stmt.cpp
 */

#include "dqc_parser_stmt.h"
#include "scf_dq.h"
#include "symbols.h"
#include "dq_module.h"
#include "dqc.h"
#include "named_scopes.h"
#include "otype_compound.h"
#include "otype_array.h"
#include <ranges>

static bool EnsureExceptionRtlUse()
{
  if (g_namespaces.end() != g_namespaces.find("__dq_exception"))
  {
    return true;
  }
  return g_compiler->AddImplicitUse("rtl/exception", "__dq_exception", g_module->scope_pub, false, MUM_ALL);
}

static bool IsExceptionType(OTypeObject * type, OScope * scope)
{
  OTypeObject * base = scope ? scope->GetExceptionBaseType() : nullptr;
  return type && base && type->IsSameOrDerivedFrom(base);
}

OType * ODqCompParserStmt::GetInferredDeclType(OExpr * ainitexpr, OType *& rdetectedtype)
{
  rdetectedtype = nullptr;
  if (!ainitexpr)
  {
    return nullptr;
  }

  // Object allocation expressions have an internal pointer result, while DQ
  // object variables hold an object reference named by the allocated type.
  if (auto * newexpr = dynamic_cast<ONewExpr *>(ainitexpr))
  {
    OType * alloc_type = newexpr->alloc_type ? newexpr->alloc_type->ResolveAlias() : nullptr;
    if (alloc_type && (TK_OBJECT == alloc_type->kind) && !AsAutoFreeType(newexpr->ptype))
    {
      rdetectedtype = alloc_type;
      return alloc_type;
    }
  }
  if (auto * newexpr = dynamic_cast<ODynamicNewObjectExpr *>(ainitexpr))
  {
    if (newexpr->base_object_type)
    {
      rdetectedtype = newexpr->base_object_type;
      return rdetectedtype;
    }
  }

  rdetectedtype = ainitexpr->ptype;
  if (auto * autofree = AsAutoFreeType(rdetectedtype))
  {
    rdetectedtype = autofree->basetype;
  }
  OType * resolved_type = rdetectedtype ? rdetectedtype->ResolveAlias() : nullptr;
  if (!resolved_type)
  {
    return nullptr;
  }
  if ((TK_STRUCT == resolved_type->kind) || (TK_OBJECT == resolved_type->kind)
      || (TK_UNION == resolved_type->kind))
  {
    return rdetectedtype;
  }
  auto * ptrtype = dynamic_cast<OTypePointer *>(resolved_type);
  return (ptrtype && ptrtype->IsTypedPointer()) ? rdetectedtype : nullptr;
}

bool ODqCompParserStmt::ParseTypeSpecOrInference(OType *& rtype, bool & rinfer_type, bool & rinfer_autofree)
{
  rinfer_type = false;
  rinfer_autofree = false;

  scf->SkipWhite();
  OScPosition typepos;
  scf->SaveCurPos(typepos);
  string typeprefix;
  if (scf->ReadIdentifier(typeprefix) && ("autofree" == typeprefix))
  {
    scf->SkipWhite();
    if (scf->CheckSymbol("?"))
    {
      rinfer_type = true;
      rinfer_autofree = true;
      return true;
    }
    scf->SetCurPos(typepos);
  }
  else
  {
    scf->SetCurPos(typepos);
  }

  if (scf->CheckSymbol("?"))
  {
    rinfer_type = true;
    return true;
  }

  rtype = ParseTypeSpec();
  return (rtype != nullptr);
}

OType * ODqCompParserStmt::GetAutoFreeInferredType(OType * type)
{
  OType * resolved = type ? type->ResolveAlias() : nullptr;
  if (!resolved || (TK_OBJECT != resolved->kind && TK_POINTER != resolved->kind))
  {
    StatementError(DQERR_TYPE_EXPECTED, "object or pointer", type ? type->name : "?");
    return nullptr;
  }
  return type->GetAutoFreeType();
}

bool ODqCompParserStmt::InferArrayLength(OType *& rtype, OExpr * initexpr)
{
  auto * arrtype = dynamic_cast<OTypeArray *>(rtype ? rtype->ResolveAlias() : nullptr);
  if (!arrtype || arrtype->arraylength != 0)
  {
    return true;
  }
  auto * arrlit = dynamic_cast<OArrayLit *>(initexpr);
  if (!arrlit || arrlit->elements.empty())
  {
    return false;
  }
  rtype = arrtype->elemtype->GetArrayType(arrlit->elements.size());
  return true;
}

OValSym * ODqCompParserStmt::CreateRefLocal(OScPosition & scpos, const string & name, OType * type)
{
  OValSym * result = type->CreateValSym(scpos, name);
  result->param_mode = FPM_REF;
  result->is_ref_alias = true;
  result->initialized = true;
  if (auto * objsym = dynamic_cast<OVsObject *>(result))
  {
    objsym->SetObjectStorage(OSK_PLAIN);
  }
  return result;
}

void ODqCompParserStmt::WarnLocalVarObjectMemberCollision(const string & name, OScPosition & scpos)
{
  if (curvsfunc && curvsfunc->owner_compound_type
      && curvsfunc->owner_compound_type->FindMemberSymbol(name))
  {
    Warning(DQWARN_LOCAL_VAR_OBJECT_MEMBER, name, &scpos);
  }
}


void ODqCompParserStmt::ParseStmtVar(bool arootstmt)
{
  // syntax form: "var identifier : type [ = expression];"
  // note: "var" is already consumed

  string     sid;
  string     stype;
  OValSym *  pvalsym;
  OType *    ptype = nullptr;

  scf->SkipWhite();
  if (not scf->ReadIdentifier(sid))
  {
    StatementError(DQERR_ID_EXP_AFTER, "var");
    return;
  }
  if (arootstmt && !CheckSpecialReservedRootName(sid))
  {
    return;
  }

  pvalsym = curscope->FindValSym(sid, nullptr, false);  // do not search in the parent scopes this time !
  if (pvalsym)
  {
    StatementError(DQERR_VS_ALREADY_DECL_TYPE, sid, pvalsym->ptype->name, &scf->prevpos);
    return;
  }

  OExpr * initexpr = nullptr;
  bool infer_type = false;
  bool infer_autofree = false;
  bool fixed_object = false;
  SEmbeddedObjectBinding embedded_binding;
  scf->SkipWhite();
  if (scf->CheckSymbol("<-"))
  {
    fixed_object = true;
    if (!ParseEmbeddedObjectBinding(sid, embedded_binding))
    {
      return;
    }
    ptype = embedded_binding.ptype;
    if (dynamic_cast<OTypeArray *>(ptype) && embedded_binding.initializers.empty())
    {
      StatementError(DQERR_NOT_SUPPORTED, "deferred embedded object arrays outside object fields");
      return;
    }
  }
  else if (scf->CheckSymbol(":"))
  {
    if (!ParseTypeSpecOrInference(ptype, infer_type, infer_autofree))
    {
      SkipToModuleStatementStart();
      return;
    }
  }
  else if (!arootstmt && scf->CheckSymbol("="))
  {
    scf->SkipWhite();
    initexpr = ParseExpression();
    if (!initexpr)
    {
      return;
    }

    auto * newexpr = dynamic_cast<ONewExpr *>(initexpr);
    if (dynamic_cast<OTryCastExpr *>(initexpr))
    {
      ptype = initexpr->ptype;
    }
    else if (!newexpr)
    {
      delete initexpr;
      StatementError(DQERR_TYPE_SPECIFIER_EXP_AFTER, sid);
      return;
    }
    else if (AsAutoFreeType(newexpr->ptype))
    {
      ptype = newexpr->ptype;
    }
    else
    {
      OTypeObject * new_object_type = dynamic_cast<OTypeObject *>(newexpr->alloc_type ? newexpr->alloc_type->ResolveAlias() : nullptr);
      ptype = (new_object_type ? newexpr->alloc_type : newexpr->ptype);
    }
  }
  else
  {
    StatementError(DQERR_TYPE_SPECIFIER_EXP_AFTER, sid);
    return;
  }

  scf->SkipWhite(true);
  if (infer_type && !scf->CheckSymbol("=", false))
  {
    StatementError(DQERR_TYPE_INFER_INIT_REQUIRED, sid);
    return;
  }
  if (scf->CheckSymbol("="))  // variable initializer specified
  {
    scf->SkipWhite();
    initexpr = ParseExpression();
    if (!initexpr && infer_type) return;
  }

  if (arootstmt)
  {
    if (!ParseAttributes(false))
    {
      delete initexpr;
      SkipToModuleStatementStart();
      return;
    }
  }

  if (infer_type)
  {
    if (!infer_autofree && dynamic_cast<ONewExpr *>(initexpr) && AsAutoFreeType(initexpr->ptype))
    {
      StatementError(DQERR_TYPE_INFER_AUTOFREE_NEW, sid);
      delete initexpr;
      return;
    }
    OType * detected_type = nullptr;
    ptype = GetInferredDeclType(initexpr, detected_type);
    if (!ptype)
    {
      if (detected_type && TK_VARARGS == detected_type->kind)
        ErrorTxt(DQERR_NOT_SUPPORTED, "varargs is borrowed; copy the required values for storage");
      else if (dynamic_cast<OStructLit *>(initexpr))
      {
        StatementError(DQERR_STRUCT_INIT_CONTEXT);
      }
      else
      {
        StatementError(DQERR_TYPE_INFER_UNSUPPORTED, sid, detected_type ? detected_type->name : "?");
      }
      delete initexpr;
      return;
    }
    if (infer_autofree)
    {
      ptype = GetAutoFreeInferredType(ptype);
      if (!ptype)
      {
        delete initexpr;
        return;
      }
    }
  }

  if (!InferArrayLength(ptype, initexpr))
  {
    StatementError(DQERR_ARRAY_SIZESPEC);
    delete initexpr;
    return;
  }

  CheckStatementClose();

  if (fixed_object && dynamic_cast<OTypeArray *>(ptype) && initexpr)
  {
    StatementError(DQERR_REF_ASSIGN_READONLY, sid);
    delete initexpr;
    return;
  }
  if (fixed_object && !embedded_binding.ValidateConstructor(this))
  {
    return;
  }

  if (initexpr and (not CheckAssignType(ptype, &initexpr, "Assignment")))  // might add implicit conversion
  {
    // error message is already provided.
    delete initexpr;
    return;
  }

  if (auto * embstrtype = dynamic_cast<OTypeEmbStr *>(ptype ? ptype->ResolveAlias() : nullptr);
      embstrtype && (0 == embstrtype->maxlen) && !initexpr)
  {
    StatementError(DQERR_NOT_SUPPORTED, "standalone unsized embstr declaration without target storage");
    return;
  }

  if (arootstmt)
  {
    ODecl * vdecl = AddDeclVar(scpos_statement_start, sid, ptype);
    if (fixed_object)
    {
      embedded_binding.ApplyTo(vdecl->pvalsym);
    }
    else if (auto * objsym = dynamic_cast<OVsObject *>(vdecl->pvalsym))
    {
      objsym->SetObjectStorage(OSK_OBJECT_REF);
    }
    vdecl->pvalsym->ApplyAttributes(attr, ATGT_GLOBAL_VAR);
    if (initexpr)
    {
      if (!vdecl->initvalue)
      {
        if (auto * objsym = dynamic_cast<OVsObject *>(vdecl->pvalsym); objsym && objsym->IsObjectReference())
        {
          vdecl->initvalue = objsym->GetStorageType()->CreateValue();
        }
      }
      if (!vdecl->initvalue)
      {
        StatementError(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
        delete initexpr;
        return;
      }
      if (not vdecl->initvalue->CalculateConstant(initexpr))
      {
        // the error message is already generated
      }
      delete initexpr;
    }

    // global variables are always initialized with 0 / nil
    vdecl->pvalsym->initialized = true;
  }
  else
  {
    WarnLocalVarObjectMemberCollision(sid, scpos_statement_start);
    pvalsym = ptype->CreateValSym(scpos_statement_start, sid);
    if (fixed_object)
    {
      embedded_binding.ApplyTo(pvalsym);
    }
    else if (auto * objsym = dynamic_cast<OVsObject *>(pvalsym))
    {
      objsym->SetObjectStorage(OSK_OBJECT_REF);
    }
    if (pvalsym->ptype && pvalsym->ptype->RequiresCleanup())
    {
      pvalsym->initialized = true;
    }
    if (pvalsym->ptype && (TK_STRSLICE == pvalsym->ptype->ResolveAlias()->kind || TK_ROSTR == pvalsym->ptype->ResolveAlias()->kind))
    {
      pvalsym->initialized = true;
    }
    if (auto * embstrtype = dynamic_cast<OTypeEmbStr *>(pvalsym->ptype ? pvalsym->ptype->ResolveAlias() : nullptr);
        embstrtype && embstrtype->maxlen > 0)
    {
      pvalsym->initialized = true;
    }
    if (pvalsym->ptype && (TK_ARRAY == pvalsym->ptype->ResolveAlias()->kind))
    {
      pvalsym->initialized = true;
    }
    curscope->DefineValSym(pvalsym);
    curblock->AddStatement(new OStmtVarDecl(scpos_statement_start, pvalsym, initexpr));
  }
}

void ODqCompParserStmt::ParseStmtRef()
{
  string     sid;
  OValSym *  pvalsym = nullptr;
  OType *    ptype = nullptr;

  scf->SkipWhite();
  if (not scf->ReadIdentifier(sid))
  {
    StatementError(DQERR_ID_EXP_AFTER, "ref");
    return;
  }

  pvalsym = curscope->FindValSym(sid, nullptr, false);
  if (pvalsym)
  {
    StatementError(DQERR_VS_ALREADY_DECL_TYPE, sid, pvalsym->ptype->name, &scf->prevpos);
    return;
  }

  scf->SkipWhite();
  if (scf->CheckSymbol(":"))
  {
    ptype = ParseTypeSpec();
    if (!ptype)
    {
      return;
    }
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol("="))
  {
    StatementError(DQERR_REF_LOCAL_INIT_REQUIRED, sid);
    return;
  }

  scf->SkipWhite();
  size_t suppressed_start = suppressed_left_expr_diags.size();
  bool saved_access_suppress = suppress_access_read_check;
  suppress_access_read_check = true;
  OExpr * bindexpr = ParseExpression();
  suppress_access_read_check = saved_access_suppress;
  DiscardSuppressedLeftExprDiags(suppressed_start, SLEDK_ACCESS);
  if (!bindexpr)
  {
    return;
  }

  OLValueExpr * bindlval = dynamic_cast<OLValueExpr *>(bindexpr);
  if (auto * property = dynamic_cast<OPropertyExpr *>(bindlval))
  {
    string property_name = property->property->name;
    delete bindexpr;
    StatementError(DQERR_PROPERTY_NOT_ADDRESSABLE, property_name);
    return;
  }
  OValSym * rootvalsym = (bindlval ? GetAssignRootValSym(bindlval) : nullptr);
  if (!bindlval || bindlval->IsReadOnlyTextElement() || (rootvalsym && (VSK_CONST == rootvalsym->kind || !rootvalsym->IsRefWriteable())))
  {
    delete bindexpr;
    StatementError(DQERR_REF_LOCAL_BIND_TARGET, sid);
    return;
  }

  if (!ptype)
  {
    ptype = bindexpr->ptype;
    if (!ptype)
    {
      delete bindexpr;
      StatementError(DQERR_REF_LOCAL_TYPE_INFER, sid);
      return;
    }
  }
  else if (!OTypeFunc::SameRefBindingType(ptype, bindexpr->ptype))
  {
    string srcname = (bindexpr->ptype ? bindexpr->ptype->name : "?");
    delete bindexpr;
    StatementError(DQERR_REF_LOCAL_TYPE_MISM, sid, ptype->name, srcname);
    return;
  }

  CheckStatementClose();

  WarnLocalVarObjectMemberCollision(sid, scpos_statement_start);
  pvalsym = CreateRefLocal(scpos_statement_start, sid, ptype);
  curscope->DefineValSym(pvalsym);
  curblock->AddStatement(new OStmtVarDecl(scpos_statement_start, pvalsym, new OAddrOfExpr(bindlval)));
}

void ODqCompParserStmt::ParseStmtConst(bool arootstmt)
{
  // syntax forms:
  //   const identifier : type = initial_value
  //   const(type): identifier = initial_value ... endconst
  // note: "const" is already consumed

  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    ParseConstDecl(arootstmt, nullptr, false);
    return;
  }

  OType * sharedtype = ParseTypeSpec();
  if (!sharedtype)
  {
    SkipToSymbol("endconst");
    return;
  }
  if (TK_DYN_ARRAY == sharedtype->ResolveAlias()->kind)
  {
    Error(DQERR_NOT_SUPPORTED, "dynamic array constant");
    SkipToSymbol("endconst");
    return;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "const type");
    SkipToSymbol("endconst");
    return;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol(":"))
  {
    OScPosition bodypos;
    scf->SaveCurPos(bodypos);
    Error(DQERR_STMTBLK_START_MISSING, &bodypos);
  }

  const OAttr group_attr = *attr;
  struct TCloserPusher
  {
    vector<string> & stack;
    TCloserPusher(vector<string> & astack) : stack(astack) { stack.push_back("endconst"); }
    ~TCloserPusher() { stack.pop_back(); }
  } closer_pusher(expected_block_closers);

  while (!scf->Eof())
  {
    scf->SkipWhite();
    OScPosition itempos;
    scf->SaveCurPos(itempos);

    string sid;
    if (scf->ReadIdentifier(sid, false) && ("endconst" == sid))
    {
      scf->ReadIdentifier(sid);
      *attr = group_attr;
      return;
    }

    if (scf->Eof())
    {
      break;
    }

    if (scf->ReadIdentifier(sid, false) && IsBlockCloserWord(sid))
    {
      bool expected_by_outer = false;
      for (size_t i = 0; i + 1 < expected_block_closers.size(); ++i)
      {
        auto split_view = expected_block_closers[i] | views::split('|');
        for (auto chunk : split_view)
        {
          if (sid == string_view(chunk)) { expected_by_outer = true; break; }
        }
        if (expected_by_outer) break;
      }

      Error(DQERR_STMTBLK_CLOSE_MISMATCH, "endconst", sid, &itempos);
      if (!expected_by_outer)
      {
        scf->ReadIdentifier(sid);
      }
      *attr = group_attr;
      return;
    }

    const char * before_p = scf->curp;
    scpos_statement_start = itempos;
    *attr = group_attr;
    ParseConstDecl(arootstmt, sharedtype, true);
    if (scf->curp == before_p && !scf->Eof())
    {
      scf->ReadTo("\r\n");
    }
  }

  *attr = group_attr;
  Error(DQERR_STMTBLK_CLOSE_MISSING, "endconst");
}

OValue * ODqCompParserStmt::ParseConstInitializer(const string & sid, OType *& ptype, bool aallow_untyped)
{
  bool infer_type = false;
  OScPosition expos;

  if (!ptype)
  {
    scf->SkipWhite();
    if (!scf->CheckSymbol(":"))
    {
      if (!aallow_untyped)
      {
        Error(DQERR_TYPE_SPECIFIER_EXP_AFTER, sid);
        return nullptr;
      }
    }
    else
    {
      scf->SkipWhite();
      if (scf->CheckSymbol("?"))
      {
        infer_type = true;
      }
      else
      {
        ptype = ParseTypeSpec();
        if (not ptype)
        {
          return nullptr;
        }
        if (TK_DYN_ARRAY == ptype->ResolveAlias()->kind)
        {
          Error(DQERR_NOT_SUPPORTED, "dynamic array constant");
          return nullptr;
        }
      }
    }
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol("="))
  {
    Error(infer_type ? DQERR_TYPE_INFER_INIT_REQUIRED : DQERR_MISSING_ASSIGN_FOR, sid);
    return nullptr;
  }

  scf->SkipWhite();
  scf->SaveCurPos(expos);
  OExpr * valueexpr = ParseExpression();
  if (not valueexpr)
  {
    delete valueexpr;
    Error(DQERR_EXPR_WRONG_VALUE_FOR, sid, "", &expos);
    return nullptr;
  }

  if (!ptype && !infer_type)
  {
    ptype = valueexpr->ResolvedType();
    if (!ptype)
    {
      ErrorTxt(DQERR_CDIR_EXPR_TYPE, "Unable to determine the type of #define \"$1\"", sid);
      delete valueexpr;
      return nullptr;
    }
  }

  if (infer_type)
  {
    OType * detected_type = nullptr;
    ptype = GetInferredDeclType(valueexpr, detected_type);
    if (!ptype)
    {
      if (dynamic_cast<OStructLit *>(valueexpr))
      {
        Error(DQERR_STRUCT_INIT_CONTEXT, "", "", &expos);
      }
      else
      {
        Error(DQERR_TYPE_INFER_UNSUPPORTED, sid, detected_type ? detected_type->name : "?", &expos);
      }
      delete valueexpr;
      return nullptr;
    }
  }

  if (!InferArrayLength(ptype, valueexpr))
  {
    Error(DQERR_ARRAY_SIZESPEC);
    delete valueexpr;
    return nullptr;
  }

  OValue * pvalue = ptype->CreateValue();
  if (!pvalue)
  {
    Error((TK_DYNSTR == ptype->ResolveAlias()->kind) ? DQERR_CONST_DYNSTR : DQERR_CONSTEXPR_INVALID_FOR,
          sid, "", &expos);
    delete valueexpr;
    return nullptr;
  }
  if (not pvalue->CalculateConstant(valueexpr))
  {
    Error(DQERR_CONSTEXPR_INVALID_FOR, sid, "", &expos);

    delete valueexpr;
    delete pvalue;
    return nullptr;
  }

  delete valueexpr;

  return pvalue;
}

void ODqCompParserStmt::ParseConstDecl(bool arootstmt, OType * asharedtype, bool agroupmember)
{
  // "const" or the grouped declaration header is already consumed.

  string       sid;
  OValSym *    pvalsym;
  OType *      ptype = asharedtype;

  auto emit_error = [&](const TDiagDefErr & adiag, string_view par1 = "", string_view par2 = "",
                        OScPosition * scpos = nullptr, bool atryrecover = true)
  {
    if (arootstmt && !agroupmember)
    {
      RootStatementError(adiag, par1, par2, scpos, atryrecover);
    }
    else
    {
      StatementError(adiag, par1, par2, scpos, atryrecover);
    }
  };

  scf->SkipWhite();
  if (not scf->ReadIdentifier(sid))
  {
    emit_error(DQERR_ID_EXP_AFTER, "const");
    return;
  }
  const OScPosition name_pos = scf->prevpos;
  if (arootstmt && !CheckSpecialReservedRootName(sid))
  {
    return;
  }

  pvalsym = nullptr;
  if (arootstmt)
  {
    g_module->ValSymDeclared(sid, &pvalsym);
  }
  else
  {
    pvalsym = curscope->FindValSym(sid, nullptr, false);  // check only the current scope
  }
  if (pvalsym)
  {
    emit_error(DQERR_VS_ALREADY_DECL_TYPE, sid, pvalsym->ptype->name, &scf->prevpos);
    return;
  }

  OValue * pvalue = ParseConstInitializer(sid, ptype);
  if (!pvalue)
  {
    if (arootstmt && !agroupmember)
    {
      SkipToModuleStatementStart();
    }
    else
    {
      SkipToStatementEnd();
    }
    return;
  }

  if (arootstmt)
  {
    if (!ParseAttributes(false))
    {
      SkipToModuleStatementStart();
      delete pvalue;
      return;
    }
  }

  if (arootstmt)
  {
    ODecl * decl = AddDeclConst(scpos_statement_start, sid, ptype, pvalue);
    pvalsym = decl->pvalsym;
    pvalsym->ApplyAttributes(attr, ATGT_GLOBAL_CONST);
  }
  else
  {
    pvalsym = new OValSymConst(scpos_statement_start, sid, ptype, pvalue);
    curscope->DefineValSym(pvalsym);
  }
  g_module->RecordDeclaration(name_pos, pvalsym);

  if (not CheckStatementClose())
  {
    // error message already generated.
    return;
  }
}

void ODqCompParserStmt::ParseStmtConstExpr(bool arootstmt)
{
  // syntax: constexpr identifier(params) : type = expr
  // note: "constexpr" is already consumed

  string    sid;
  OValSym * pvalsym = nullptr;

  auto emit_error = [&](const TDiagDefErr & adiag, string_view par1 = "", string_view par2 = "",
                        OScPosition * scpos = nullptr, bool atryrecover = true)
  {
    if (arootstmt) RootStatementError(adiag, par1, par2, scpos, atryrecover);
    else           StatementError(adiag, par1, par2, scpos, atryrecover);
  };

  auto skip_tail = [&]()
  {
    if (arootstmt) SkipToModuleStatementStart();
    else           SkipToStatementEnd();
  };

  scf->SkipWhite();
  if (!scf->ReadIdentifier(sid))
  {
    emit_error(DQERR_ID_EXP_AFTER, "constexpr");
    return;
  }
  const OScPosition name_pos = scf->prevpos;
  if (arootstmt && !CheckSpecialReservedRootName(sid))
  {
    return;
  }

  if (arootstmt) g_module->ValSymDeclared(sid, &pvalsym);
  else           pvalsym = curscope->FindValSym(sid, nullptr, false);
  if (pvalsym)
  {
    emit_error(DQERR_VS_ALREADY_DECL_TYPE, sid, pvalsym->ptype->name, &scf->prevpos);
    return;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol("(", false))
  {
    emit_error(DQERR_MISSING_OPEN_PAREN_AFTER, sid);
    return;
  }

  OTypeFunc * sigtype = new OTypeFunc(sid);
  if (!ParseFunctionSignature(sigtype, true, sid, true))
  {
    delete sigtype;
    skip_tail();
    return;
  }

  if (sigtype->has_varargs || sigtype->HasVarArgsParameter())
  {
    emit_error(DQERR_NOT_SUPPORTED, "varargs in constexpr");
    delete sigtype;
    return;
  }
  for (OFuncParam * fp : sigtype->params)
  {
    if (fp && FPM_VALUE != fp->mode)
    {
      emit_error(DQERR_NOT_SUPPORTED, "reference parameter in constexpr");
      delete sigtype;
      return;
    }
  }

  if (!sigtype->rettype)
  {
    scf->SkipWhite();
    if (!scf->CheckSymbol(":"))
    {
      emit_error(DQERR_TYPE_SPECIFIER_EXP_AFTER, sid);
      delete sigtype;
      return;
    }
    sigtype->rettype = ParseTypeSpec();
    if (!sigtype->rettype)
    {
      delete sigtype;
      skip_tail();
      return;
    }
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol("="))
  {
    emit_error(DQERR_MISSING_ASSIGN_FOR, sid);
    delete sigtype;
    return;
  }

  auto * vscexpr = new OValSymConstExpr(scpos_statement_start, sid, sigtype);
  g_module->RecordDeclaration(name_pos, vscexpr);
  vscexpr->BuildParamSyms();

  OScope param_scope(curscope, "constexpr");
  for (OValSym * ps : vscexpr->param_syms)
  {
    param_scope.valsyms[ps->name] = ps;
  }

  scf->SkipWhite();
  OScPosition expos;
  scf->SaveCurPos(expos);

  OScope * saved_scope = curscope;
  curscope = &param_scope;
  vscexpr->body_expr = ParseExpression();
  curscope = saved_scope;

  if (!vscexpr->body_expr)
  {
    delete vscexpr;
    skip_tail();
    return;
  }

  if (!CheckAssignType(sigtype->rettype, &vscexpr->body_expr, "constexpr"))
  {
    delete vscexpr;
    skip_tail();
    return;
  }

  OExpr::FoldTree(&vscexpr->body_expr);
  if (!vscexpr->body_expr || !vscexpr->body_expr->CanSerializeDqmIfExpr(vscexpr))
  {
    delete vscexpr;
    emit_error(DQERR_CONSTEXPR_INVALID_FOR, sid, "", &expos);
    return;
  }

  if (arootstmt)
  {
    if (!ParseAttributes(false))
    {
      SkipToModuleStatementStart();
      delete vscexpr;
      return;
    }
    if (attr->flags)
    {
      attr->CheckInvalidAttributes(ATGT_STATEMENT);
    }
    g_module->DeclareValSym(section_public, vscexpr);
  }
  else
  {
    curscope->DefineValSym(vscexpr);
  }

  if (!CheckStatementClose())
  {
    return;
  }
}

void ODqCompParserStmt::ParseStmtMethodUse()
{
  // "use" is already consumed.
  bool method_scope = curvsfunc && curvsfunc->owner_compound_type && curvsfunc->receiver_arg;
  if (!method_scope)
  {
    StatementError(DQERR_METHOD_USE_INVALID, "only compound method bodies may contain method-body use");
    return;
  }

  OScope * stop_scope = curvsfunc->body ? curvsfunc->body->scope : nullptr;
  bool seen_star = false;
  bool seen_other = false;
  bool injected_star = false;
  int prev_errorcnt = errorcnt;

  auto warn_after_star = [&](const string & item)
  {
    Warning(DQWARN_METHOD_USE_NO_EFFECT, item + " after use *", &scpos_statement_start);
  };

  auto add_dot = [&]()
  {
    if (curscope->MethodUseStarVisible(stop_scope))
    {
      warn_after_star(".");
      return;
    }
    if (curscope->MethodUseDotVisible(stop_scope))
    {
      return;
    }
    curscope->method_use_dot = true;
    curscope->AddMethodUseScope(g_module->scope_priv);
    curscope->AddMethodUseScope(g_module->scope_pub);
  };

  auto add_star = [&]()
  {
    if (curscope->MethodUseStarVisible(stop_scope))
    {
      return;
    }
    curscope->method_use_star = true;
    auto nsit = g_namespaces.find(".");
    OScope * root_scope = (g_namespaces.end() != nsit ? nsit->second : nullptr);
    curscope->AddMethodUseRootScopes(root_scope);
  };

  auto add_alias = [&](const string & alias)
  {
    if (curscope->MethodUseStarVisible(stop_scope))
    {
      warn_after_star(alias);
      return;
    }
    if (curscope->MethodUseAliasVisible(alias, stop_scope))
    {
      return;
    }

    OModuleUse * use = (g_module ? g_module->FindModuleUseByNamespace(alias) : nullptr);
    if (!use)
    {
      StatementError(DQERR_METHOD_USE_INVALID, "unknown namespace alias \"" + alias + "\"");
      return;
    }

    curscope->method_use_aliases.push_back(alias);
    if (MUM_NONE == use->merge_mode)
    {
      Warning(DQWARN_METHOD_USE_NO_EFFECT, alias, &scpos_statement_start);
      return;
    }
    curscope->AddMethodUseScope(use->scope_use);
  };

  while (true)
  {
    scf->SkipWhite();
    if (scf->CheckSymbol("*"))
    {
      seen_star = true;
      if (seen_other)
      {
        StatementError(DQERR_METHOD_USE_INVALID, "use * cannot be combined with other method-use items");
        return;
      }
      add_star();
      injected_star = true;
    }
    else if (scf->CheckSymbol("."))
    {
      seen_other = true;
      if (seen_star)
      {
        StatementError(DQERR_METHOD_USE_INVALID, "use * cannot be combined with other method-use items");
        return;
      }
      add_dot();
    }
    else
    {
      string alias;
      if (!scf->ReadIdentifier(alias))
      {
        StatementError(DQERR_ID_EXP_AFTER, "use");
        return;
      }

      if ("as" == alias || "only" == alias || "exclude" == alias || "reexport" == alias)
      {
        StatementError(DQERR_METHOD_USE_INVALID, "root use modifiers are not valid in method bodies");
        return;
      }

      seen_other = true;
      if (seen_star)
      {
        StatementError(DQERR_METHOD_USE_INVALID, "use * cannot be combined with other method-use items");
        return;
      }
      add_alias(alias);
      if (prev_errorcnt != errorcnt)
      {
        return;
      }
    }

    scf->SkipWhite();
    string trailing_id;
    if (scf->ReadIdentifier(trailing_id, false)
        && ("as" == trailing_id || "only" == trailing_id || "exclude" == trailing_id || "reexport" == trailing_id))
    {
      StatementError(DQERR_METHOD_USE_INVALID, "root use modifiers are not valid in method bodies");
      return;
    }
    if (!scf->CheckSymbol(","))
    {
      break;
    }
    if (injected_star)
    {
      StatementError(DQERR_METHOD_USE_INVALID, "use * cannot be combined with other method-use items");
      return;
    }
  }

  CheckStatementClose();
}

void ODqCompParserStmt::ReadStatementBlock(OStmtBlock * stblock, const string blockend, string * rendstr)
{
  OStmtBlock * prev_block = curblock;
  OScope *     prev_scope = curscope;

  curblock = stblock;
  curscope = stblock->scope;

  string block_closer;

  scf->SkipWhite();
  if (scf->CheckSymbol("{"))
  {
    block_closer = "}";
  }
  else if (scf->CheckSymbol(":"))
  {
    block_closer = blockend;
  }
  else
  {
    StatementError(DQERR_STMTBLK_START_MISSING);
    block_closer = blockend;
  }

  struct TCloserPusher {
    vector<string>& stack;
    TCloserPusher(vector<string>& s, const string& val) : stack(s) { stack.push_back(val); }
    ~TCloserPusher() { stack.pop_back(); }
  } closer_pusher(expected_block_closers, block_closer);

  bool endfound = false;
  while (not scf->Eof() && !fatal_error)
  {
    scf->SkipWhite();

    auto split_view = block_closer | views::split('|');
    for (auto chunk : split_view)
    {
      string chunkstr = string(string_view(chunk));
      // std::string::operator[](0) is always null-terminated when empty
      bool is_word = ((chunkstr[0] >= 'a' && chunkstr[0] <= 'z')
          || (chunkstr[0] >= 'A' && chunkstr[0] <= 'Z') || ('_' == chunkstr[0]));
      bool matched = is_word ? scf->CheckKeyword(chunkstr.c_str()) : scf->CheckSymbol(chunkstr.c_str());
      if (matched)
      {
        endfound = true;
        if (rendstr)  *rendstr = chunkstr;
        break;
      }
    }

    if (endfound)
    {
      break;  // block closer was found
    }

    if (scf->Eof())
    {
      if (rendstr)  *rendstr = "";
      StatementError(DQERR_STMTBLK_CLOSE_MISSING, block_closer);
      break;
    }

    if (!ParseStatement(block_closer))
    {
      break;
    }
  }

  curscope = prev_scope;
  curblock = prev_block;
}

bool ODqCompParserStmt::ParseStatement(const string & block_closer)
{
  scf->SaveCurPos(scpos_statement_start);

  if (scf->CheckSymbol(";"))  // empty ";", just ignore it
  {
    Hint(DQHINT_MEANINGLESS_SEMICOLON);
    return true;
  }

  if (!ParseAttributes(true))
  {
    SkipCurStatement();
    return true;
  }

  ODqCompBaseSuppressWarningsScope sws(this, attr->IsSet(ATTF_NOWARN));
  if (attr->flags)
  {
    attr->CheckInvalidAttributes(ATGT_STATEMENT);
  }

  // Try keywords first, use ReadIdentifier for whole word checking

  scf->SaveCurPos(scpos_statement_start);  // we jump back here if the identifier is unknown
  string sid;
  if (scf->ReadIdentifier(sid))
  {
    if ("subfn" == sid)
    {
      ParseSubFunction();
      return true;
    }
    else if ("var" == sid)  // local variable declaration
    {
      ParseStmtVar(false);
      return true;
    }
    else if ("ref" == sid)
    {
      ParseStmtRef();
      return true;
    }
    else if ("refin" == sid || "refout" == sid || "refnil" == sid)
    {
      StatementError(DQERR_REF_LOCAL_MODE_UNSUPPORTED, sid);
      return true;
    }
    else if ("const" == sid)
    {
      ParseStmtConst(false);
      return true;
    }
    else if ("constexpr" == sid)
    {
      ParseStmtConstExpr(false);
      return true;
    }
    else if ("MarkInit" == sid)
    {
      scf->SkipWhite(true);
      if (scf->CheckSymbol("("))
      {
        g_module->RecordIntrinsicCall(scpos_statement_start, sid);
        ParseStmtMarkInit();
        return true;
      }
      scf->SetCurPos(scpos_statement_start);
    }
    else if ("return" == sid)
    {
      ParseStmtReturn();
      return true;
    }
    else if ("break" == sid)
    {
      ParseStmtBreak();
      return true;
    }
    else if ("continue" == sid)
    {
      ParseStmtContinue();
      return true;
    }
    else if ("while" == sid)
    {
      ParseStmtWhile();
      return true;
    }
    else if ("for" == sid)
    {
      ParseStmtFor();
      return true;
    }
    else if ("if" == sid)
    {
      ParseStmtIf();
      return true;
    }
    else if ("try" == sid)
    {
      ParseStmtTry();
      return true;
    }
    else if ("raise" == sid)
    {
      ParseStmtRaise();
      return true;
    }
    else if ("delete" == sid)
    {
      ParseStmtDelete();
      return true;
    }
    else if ("inherited" == sid)
    {
      ParseStmtInherited();
      return true;
    }
    else if ("use" == sid)
    {
      ParseStmtMethodUse();
      return true;
    }
    else if (IsBlockCloserWord(sid))
    {
      bool expected_by_outer = false;
      for (const auto& closers : expected_block_closers)
      {
        auto split_view = closers | views::split('|');
        for (auto chunk : split_view)
        {
          if (sid == string_view(chunk)) { expected_by_outer = true; break; }
        }
        if (expected_by_outer) break;
      }

      scf->SetCurPos(scpos_statement_start);
      StatementError(DQERR_STMTBLK_CLOSE_MISMATCH, block_closer, sid);
      if (!expected_by_outer)
      {
        scf->ReadIdentifier(sid, true); // consume the unexpected keyword
      }
      return false;
    }
    else if (ReservedWord(sid))
    {
      StatementError(DQERR_STMT_INVALID, sid);
      return true;
    }
    else  // not handled, restore position and go on with expression parsing
    {
      scf->SetCurPos(scpos_statement_start);
    }
  }

  if (scf->CheckSymbol("++"))
  {
    ParseStmtIncDec(BINOP_ADD);
    return true;
  }

  if (scf->CheckSymbol("--"))
  {
    ParseStmtIncDec(BINOP_SUB);
    return true;
  }

  ParseAssignOrCallStmt();
  return true;
}

void ODqCompParserStmt::ParseStmtMarkInit()
{
  // Resolve a whole variable without reading its value or emitting a statement.
  scf->SkipWhite();
  string name;
  bool has_name = scf->ReadIdentifier(name);
  OScPosition position = scf->prevpos;
  scf->SkipWhite(true);
  if (!has_name || !scf->CheckSymbol(")"))
  {
    StatementError(DQERR_MARK_INIT_TARGET, &position);
    return;
  }
  if (!CheckStatementClose()) return;

  OValSym * target = FindVisibleValSym(name);
  g_module->RecordReference(position, target);
  if (!target)
  {
    Error(DQERR_VS_UNKNOWN, name, &position);
    return;
  }
  auto * object = dynamic_cast<OVsObject *>(target);
  if ((VSK_VARIABLE != target->kind && VSK_PARAMETER != target->kind) || target->is_field
      || target->attr_no_write || !target->IsRefWriteable() || (object && object->IsFixedObjectStorage()))
  {
    Error(DQERR_MARK_INIT_TARGET, &position);
    return;
  }
  // A later or conditional mark must not affect earlier uses or other paths.
  if (curvsfunc && target == curvsfunc->vsresult && curblock == curvsfunc->body && curblock->stlist.empty())
  {
    curvsfunc->result_marked_at_entry = true;
  }
  curscope->SetVarInitialized(target);
}

void ODqCompParserStmt::ParseStmtIncDec(EBinOp op)
{
  int prev_errorcnt = errorcnt;
  suppressed_left_expr_diags.clear();
  supress_varinit_check = true;
  suppress_access_read_check = true;
  OExpr * leftexpr = ParseExprPostfix();
  supress_varinit_check = false;
  suppress_access_read_check = false;
  if (!leftexpr)
  {
    EmitSuppressedLeftExprDiags();
    if (prev_errorcnt == errorcnt)
    {
      Error(DQERR_EXPR_EXPECTED, &scpos_statement_start);
    }
    SkipToStatementEnd();
    return;
  }

  if (!CheckStatementClose())
  {
    delete leftexpr;
    return;
  }

  OLValueExpr * lval = dynamic_cast<OLValueExpr *>(leftexpr);
  if (!lval)
  {
    EmitSuppressedLeftExprDiags();
    Error(DQERR_LVALUE_NOT_WRITEABLE);
    delete leftexpr;
    return;
  }

  EmitFilteredAssignLeftExprDiags(lval, op);
  FinalizeStmtAssign(lval, op, new OIntLit(1));
}

void ODqCompParserStmt::ParseStmtBreak()
{
  if (!current_loop)
  {
    StatementError(DQERR_STMT_INVALID, "break");
    return;
  }
  if (!CheckStatementClose())
  {
    return;
  }
  if (current_loop->unconditional)
  {
    // Only assignments common to every break survive a while true loop.
    auto & assigned = current_loop->assigned_at_break;
    if (!current_loop->has_break)
    {
      for (OScope * scope = curscope; scope; scope = scope->parent_scope)
      {
        assigned.insert(assigned.end(), scope->firstassign.begin(), scope->firstassign.end());
        if (scope == current_loop->body) break;
      }
      current_loop->has_break = true;
    }
    else
    {
      erase_if(assigned, [](OValSym * vs) { return !vs->initialized; });
    }
  }
  curblock->AddStatement(new OBreakStmt(scpos_statement_start));
}

void ODqCompParserStmt::ParseStmtContinue()
{
  if (!current_loop)
  {
    StatementError(DQERR_STMT_INVALID, "continue");
    return;
  }
  if (!CheckStatementClose())
  {
    return;
  }
  curblock->AddStatement(new OContinueStmt(scpos_statement_start));
}

void ODqCompParserStmt::ParseAssignOrCallStmt()
{
  // Now, there are two possibilities: function call or  - assignment
  // Both start with an expression

  int prev_errorcnt = errorcnt;
  suppressed_left_expr_diags.clear();
  supress_varinit_check = true;  // do not generate variable not initialized error for the left value
  suppress_access_read_check = true;
  OExpr * leftexpr = ParseExpression();
  supress_varinit_check = false;
  suppress_access_read_check = false;
  if (!leftexpr)
  {
    EmitSuppressedLeftExprDiags();
    if (prev_errorcnt == errorcnt)  // no error was generated yet ?
    {
      Error(DQERR_EXPR_EXPECTED, &scpos_statement_start);
    }
    SkipToStatementEnd();  // try to find the ";"
    return;
  }

  scf->SkipWhite();

  // check for assignment operator

  EBinOp binop = ODqCompParserStmt::ParseAssignOp();
  if (int(binop) >= 0)
  {
    scf->SkipWhite();
    prev_errorcnt = errorcnt;
    OExpr * rightexpr = ParseExpression();
    if (!rightexpr)
    {
      if (prev_errorcnt == errorcnt)  // no error was generated yet ?
      {
        Error(DQERR_EXPR_EXPECTED);
      }
      OLValueExpr * lval = dynamic_cast<OLValueExpr *>(leftexpr);
      if (lval)
      {
        EmitFilteredAssignLeftExprDiags(lval, binop);
      }
      else
      {
        EmitSuppressedLeftExprDiags();
      }
      delete leftexpr;
      SkipToStatementEnd();  // try to find the ";"
      return;
    }

    if (!CheckStatementClose())
    {
      OScPosition scpos;
      scf->SaveCurPos(scpos);
    }

    OLValueExpr * lval = dynamic_cast<OLValueExpr *>(leftexpr);
    if (!lval)
    {
      EmitSuppressedLeftExprDiags();
      if (dynamic_cast<OEnumOrdExpr *>(leftexpr))
      {
        Error(DQERR_TYPE_ASSIGN_TO_CONST, "ord");
      }
      else
      {
        Error(DQERR_LVALUE_NOT_WRITEABLE);
      }
      delete leftexpr;
      delete rightexpr;
      return;
    }

    EmitFilteredAssignLeftExprDiags(lval, binop);
    FinalizeStmtAssign(lval, binop, rightexpr);
    return;
  }

  // the leftexpr should be a callable expression
  bool is_call_stmt = (dynamic_cast<OCallExpr *>(leftexpr) != nullptr)
                   || (dynamic_cast<OIndirectCallExpr *>(leftexpr) != nullptr)
                   || (dynamic_cast<ODynArrayMethodCallExpr *>(leftexpr) != nullptr)
                   || (dynamic_cast<OEmbStrMethodCallExpr *>(leftexpr) != nullptr)
                   || (dynamic_cast<OStringMethodCallExpr *>(leftexpr) != nullptr)
                   || (dynamic_cast<OAnyValueMethodCallExpr *>(leftexpr) != nullptr)
                   || (dynamic_cast<OInvalidCallExpr *>(leftexpr) != nullptr);
  if (!is_call_stmt)
  {
    EmitSuppressedLeftExprDiags();
    StatementError(DQERR_STMT_ASSIGN_OR_FCALL_EXP);
    scf->SkipWhite();
    if (!scf->CheckSymbol(";"))
    {
      SkipToStatementEnd();
    }
    delete leftexpr;
    return;
  }

  EmitSuppressedLeftExprDiags();
  if (!CheckStatementClose())
  {
    OScPosition scpos;
    scf->SaveCurPos(scpos);
  }

  FinalizeStmtVoidCall(leftexpr);
}

void ODqCompParserStmt::ParseStmtReturn()
{
  // "return" is already consumed.
  if (CheckStatementClose(false)) // return without value
  {
    curblock->AddStatement(new OStmtReturn(scpos_statement_start, nullptr, curvsfunc));
    return;
  }

  if (not curvsfunc->vsresult)
  {
    Error(DQERR_FUNC_RESULT_SPECIFIED, curvsfunc->name);
    return;
  }

  OExpr * expr = ParseExpression();
  if (!CheckStatementClose())
  {
    // error is emitted by CheckStatementClose
  }
  
  if (expr)
  {
    if (!CheckAssignType(curvsfunc->vsresult->ptype, &expr, "Return"))
    {
      OExpr::DeleteTree(expr);
      return;
    }
    curblock->scope->SetVarInitialized(curvsfunc->vsresult);
    curblock->AddStatement(new OStmtReturn(scpos_statement_start, expr, curvsfunc));
  }
}

void ODqCompParserStmt::ParseStmtDelete()
{
  OValSymFunc * memfree_func = dynamic_cast<OValSymFunc *>(curscope->FindValSym("MemFree"));
  if (!memfree_func)
  {
    auto nsit = g_namespaces.find("sys");
    if (nsit != g_namespaces.end() && nsit->second)
    {
      memfree_func = dynamic_cast<OValSymFunc *>(nsit->second->FindValSym("MemFree", nullptr, false));
    }
  }
  if (!memfree_func)
  {
    Error(DQERR_VS_UNKNOWN, "MemFree");
    SkipToStatementEnd();
    return;
  }

  scf->SkipWhite();
  OExpr * ptrexpr = ParseExpression();
  if (!ptrexpr)
  {
    return;
  }

  OType * ptrtype = ptrexpr->ResolvedType();
  OTypeObject * delete_object_type = dynamic_cast<OTypeObject *>(ptrtype);
  bool deleting_object = delete_object_type;
  bool deleting_autofree = AsAutoFreeType(ptrexpr->ptype);
  bool clear_after_free = deleting_object || deleting_autofree;
  if (!ptrtype || ((TK_POINTER != ptrtype->kind) && !deleting_object))
  {
    string got = (ptrtype ? ptrtype->name : "?");
    delete ptrexpr;
    Error(DQERR_TYPE_EXPECTED, "pointer", got);
    SkipToStatementEnd();
    return;
  }
  if (deleting_object || deleting_autofree)
  {
    OLValueExpr * lval = dynamic_cast<OLValueExpr *>(ptrexpr);
    OValSym * rootvalsym = (lval ? GetAssignRootValSym(lval) : nullptr);
    if (lval)
    {
      if (lval->IsFixedObjectStorageExpr())
      {
        delete ptrexpr;
        Error(DQERR_REF_ASSIGN_READONLY, "fixed object");
        SkipToStatementEnd();
        return;
      }
      if (rootvalsym && ((VSK_CONST == rootvalsym->kind) || !rootvalsym->IsRefWriteable()))
      {
        delete ptrexpr;
        Error(DQERR_REF_ASSIGN_READONLY, rootvalsym->name);
        SkipToStatementEnd();
        return;
      }
    }
    else
    {
      clear_after_free = false;
    }
  }

  scf->SkipWhite();
  if (scf->CheckSymbol("="))
  {
    clear_after_free = true;
    scf->SkipWhite();
    if (!scf->CheckSymbol("nil"))
    {
      delete ptrexpr;
      Error(DQERR_EXPR_WRONG_VALUE_FOR, "delete");
      SkipToStatementEnd();
      return;
    }

    OLValueExpr * lval = dynamic_cast<OLValueExpr *>(ptrexpr);
    OValSym * rootvalsym = (lval ? GetAssignRootValSym(lval) : nullptr);
    if (!lval)
    {
      delete ptrexpr;
      Error(DQERR_LVALUE_NOT_WRITEABLE);
      SkipToStatementEnd();
      return;
    }
    if (rootvalsym && VSK_CONST == rootvalsym->kind)
    {
      delete ptrexpr;
      Error(DQERR_TYPE_ASSIGN_TO_CONST, rootvalsym->name);
      SkipToStatementEnd();
      return;
    }
    if (rootvalsym && !rootvalsym->IsRefWriteable())
    {
      delete ptrexpr;
      Error(DQERR_REF_ASSIGN_READONLY, rootvalsym->name);
      SkipToStatementEnd();
      return;
    }
  }

  CheckStatementClose();

  curblock->AddStatement(new OStmtDelete(scpos_statement_start, ptrexpr, clear_after_free, memfree_func));
}

void ODqCompParserStmt::ParseStmtInherited()
{
  auto * owner_object = dynamic_cast<OTypeObject *>(curvsfunc ? curvsfunc->owner_compound_type : nullptr);
  if (!owner_object || !owner_object->base_type)
  {
    StatementError(DQERR_INHERITED_CALL_INVALID, "inherited is only valid inside a derived object method");
    SkipToStatementEnd();
    return;
  }

  string method_name;
  vector<OExpr *> args;
  if (CheckStatementClose(false))
  {
    if ((OSF_CREATE == curvsfunc->object_specfunc_kind) or (OSF_DESTROY == curvsfunc->object_specfunc_kind))
    {
      ErrorTxt(DQERR_INHERITED_CALL_INVALID, "short form of inherited is not valid in lifecycle methods");
      return;
    }
    method_name = curvsfunc->name;
    for (size_t i = 1; i < curvsfunc->args.size(); ++i)
    {
      args.push_back(new OLValueVar(curvsfunc->args[i]));
    }
  }
  else
  {
    if (!scf->ReadIdentifier(method_name))
    {
      StatementError(DQERR_ID_EXP_AFTER, "inherited");
      SkipToStatementEnd();
      return;
    }
    scf->SkipWhite();
    if (!scf->CheckSymbol("("))
    {
      Error(DQERR_FUNC_CALL_PARENTH, method_name);
      SkipToStatementEnd();
      return;
    }
    vector<TRawCallArg> rawargs;
    if (!ParseRawCallArguments(method_name, rawargs))
    {
      return;
    }
    for (TRawCallArg & rawarg : rawargs)
    {
      args.push_back(rawarg.TakeExpr());
    }

    CheckStatementClose();
  }

  OValSymFunc * method = FindInheritedMethod(method_name, args);
  OTypeFunc * sig = dynamic_cast<OTypeFunc *>(method ? method->ptype : nullptr);
  if (!method || !sig || sig->params.size() != args.size() + 1)
  {
    for (OExpr * arg : args) OExpr::DeleteTree(arg);
    Error(DQERR_OVERLOAD_NO_MATCH, method_name);
    return;
  }
  for (size_t i = 0; i < args.size(); ++i)
  {
    if (!ConvertExprToType(sig->params[i + 1]->ptype, &args[i], EXPCF_GENERATE_ERRORS | EXPCF_CALL_ARGUMENT))
    {
      for (OExpr * arg : args) OExpr::DeleteTree(arg);
      return;
    }
  }

  auto * stmt = new OStmtInheritedCall(scpos_statement_start, curvsfunc, method, args);
  EObjectSpecFuncKind osf = ObjectSpecFuncKindFromName(method_name);
  stmt->emit_derived_field_init = (OSF_CREATE == curvsfunc->object_specfunc_kind && OSF_CREATE == osf);
  stmt->emit_derived_field_destroy = (OSF_DESTROY == curvsfunc->object_specfunc_kind && OSF_DESTROY == osf);
  curblock->AddStatement(stmt);
}

OExpr * ODqCompParserStmt::ParseCondition(const char * statement)
{
  OExpr * cond = ParseExpression();
  if (!cond)
  {
    StatementError(DQERR_CONDEXPR_MISSING_FOR, statement);
    return nullptr;
  }

  const OType * cond_type = cond->ResolvedType();
  if (!cond_type || TK_BOOL != cond_type->kind)
  {
    Error(DQERR_BOOL_EXPR_EXPECTED, cond_type ? cond_type->name : "void");
    // Keep parsing the body so errors in later statements can be reported.
  }
  return cond;
}

void ODqCompParserStmt::ReadLoopBody(OStmtBlock * body, const string & closer, bool unconditional)
{
  TLoopState loop{body->scope, unconditional, false, {}};
  auto * outer = current_loop;
  current_loop = &loop;
  ReadStatementBlock(body, closer);
  current_loop = outer;

  body->scope->RevertFirstAssignments();
  for (OValSym * vs : loop.assigned_at_break)
  {
    curscope->SetVarInitialized(vs);
  }
}

void ODqCompParserStmt::ParseStmtWhile()
{
  // note: "while" is already consumed
  // syntax form: "while <condition>: <statement_block> endwhile"

  scf->SkipWhite();

  OExpr * cond = ParseCondition("while");
  if (!cond)
  {
    return;
  }

  OStmtWhile * st = new OStmtWhile(scpos_statement_start, cond, curscope);
  curblock->AddStatement(st);

  auto * literal = dynamic_cast<OBoolLit *>(cond);
  ReadLoopBody(st->body, "endwhile", literal && literal->value);
}

void ODqCompParserStmt::ParseStmtFor()
{
  // note: "for" is already consumed
  // syntax forms:
  //   for i = start to|downto end [step step_expr]: ... endfor
  //   for i = start count|downcount count_expr [step step_expr]: ... endfor
  //   for i = start while condition [step step_expr]: ... endfor
  //   for i : T = start ...
  //   for item [: T|?] in array: ... endfor

  enum class EForKind
  {
    TO,
    DOWNTO,
    COUNT,
    DOWNCOUNT,
    WHILE
  };

  OScope * saved_scope = curscope;

  auto restore_scope = [&]()
  {
    curscope = saved_scope;
  };

  auto is_integer_type = [](OType * ptype)
  {
    OType * resolved = (ptype ? ptype->ResolveAlias() : nullptr);
    return resolved && (TK_INT == resolved->kind);
  };

  auto is_positive_const_step = [&](OExpr * expr, const string & form)
  {
    OType * exprtype = (expr ? expr->ResolvedType() : nullptr);
    if (!exprtype || (TK_INT != exprtype->kind))
    {
      return true;
    }

    OValueInt value(exprtype, 0);
    if (value.CalculateConstant(expr, false) && (value.value <= 0))
    {
      Error(DQERR_FOR_STEP_POSITIVE, form);
      return false;
    }

    return true;
  };

  auto parse_optional_step = [&]() -> OExpr *
  {
    string sid;
    scf->SkipWhite();
    if (scf->ReadIdentifier(sid, false) && ("step" == sid))
    {
      scf->ReadIdentifier(sid);
      g_module->RecordContextualKeyword(scf->prevpos, sid);
      scf->SkipWhite();
      OExpr * stepexpr = ParseExpression();
      if (!stepexpr)
      {
        Error(DQERR_EXPR_EXPECTED);
      }
      return stepexpr;
    }

    return new OIntLit(1);
  };

  auto make_compare = [this](OValSym * var, ECompareOp op, OExpr * right) -> OExpr *
  {
    return new OCompareExpr(op, CreateVarExpr(var), right);
  };

  auto find_loopvar = [&](const string & name) -> OValSym *
  {
    OScope * found_scope = nullptr;
    OValSym * result = saved_scope->FindValSym(name, &found_scope);

    // Object members are available as implicit expressions in method bodies,
    // but cannot provide storage for a loop-local declaration.
    if (curvsfunc && curvsfunc->owner_compound_type
        && (found_scope == curvsfunc->owner_compound_type->Members()))
    {
      return nullptr;
    }
    return result;
  };

  string loopvar_name;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(loopvar_name))
  {
    StatementError(DQERR_ID_EXP_AFTER, "for");
    return;
  }
  OScPosition loopvar_pos = scf->prevpos;

  OStmtFor * st = new OStmtFor(scpos_statement_start, saved_scope);
  curblock->AddStatement(st);

  auto abort_for = [&]()
  {
    restore_scope();
    SkipToSymbol("endfor");
  };

  OType * specified_type = nullptr;
  bool infer_type = false;
  bool infer_autofree = false;
  bool ref_loopvar = false;
  scf->SkipWhite();
  if (scf->CheckSymbol(":"))
  {
    scf->SkipWhite();
    string typeprefix;
    if (scf->ReadIdentifier(typeprefix, false) && ("ref" == typeprefix))
    {
      scf->ReadIdentifier(typeprefix);
      ref_loopvar = true;
    }
    else if (!ParseTypeSpecOrInference(specified_type, infer_type, infer_autofree))
    {
      abort_for();
      return;
    }
    if (infer_autofree)
    {
      Error(DQERR_NOT_SUPPORTED, "autofree inferred for loop variable");
      abort_for();
      return;
    }
  }

  scf->SkipWhite();
  string for_keyword;
  if (scf->ReadIdentifier(for_keyword, false) && ("in" == for_keyword))
  {
    scf->ReadIdentifier(for_keyword);
    g_module->RecordContextualKeyword(scf->prevpos, for_keyword);
    scf->SkipWhite();
    OExpr * arrayexpr = ParseExpression();
    auto * arraylval = dynamic_cast<OLValueExpr *>(arrayexpr);
    OType * arraytype = (arraylval && arraylval->ptype ? arraylval->ptype->ResolveAlias() : nullptr);
    if (!arraylval || !arraytype
        || (TK_ARRAY != arraytype->kind && TK_ARRAY_SLICE != arraytype->kind && TK_DYN_ARRAY != arraytype->kind))
    {
      Error(DQERR_TYPE_EXPECTED, "array", arrayexpr && arrayexpr->ResolvedType() ? arrayexpr->ResolvedType()->name : "?");
      OExpr::DeleteTree(arrayexpr);
      abort_for();
      return;
    }
    if ((TK_DYN_ARRAY == arraytype->kind) && !g_opt.ifgen && !EnsureDynArrayRtlUse())
    {
      OExpr::DeleteTree(arrayexpr);
      abort_for();
      return;
    }

    OType * elemtype = nullptr;
    if (TK_ARRAY == arraytype->kind)
    {
      auto * array = static_cast<OTypeArray *>(arraytype);
      if (ref_loopvar && array->embedded_objects)
      {
        Error(DQERR_NOT_SUPPORTED, "writable reference iteration over an embedded object array");
        OExpr::DeleteTree(arrayexpr);
        abort_for();
        return;
      }
      elemtype = array->elemtype;
    }
    else if (TK_ARRAY_SLICE == arraytype->kind)
    {
      elemtype = static_cast<OTypeArraySlice *>(arraytype)->elemtype;
    }
    else
    {
      elemtype = static_cast<OTypeDynArray *>(arraytype)->elemtype;
    }

    OValSym * loopvar = (ref_loopvar ? nullptr : find_loopvar(loopvar_name));
    bool declare_loopvar = false;
    if (infer_type)
    {
      OType * inferred_type = elemtype;
      if (auto * autofree = AsAutoFreeType(inferred_type))
      {
        inferred_type = autofree->basetype;
      }
      specified_type = inferred_type;
    }
    if (ref_loopvar)
    {
      loopvar = CreateRefLocal(scpos_statement_start, loopvar_name, elemtype);
      declare_loopvar = true;
    }
    else if (specified_type)
    {
      if (loopvar)
      {
        if (loopvar->ptype != specified_type)
        {
          Error(DQERR_FOR_VAR_TYPE_CONFLICT, loopvar_name, loopvar->ptype->name, specified_type->name, &loopvar_pos);
          OExpr::DeleteTree(arrayexpr);
          abort_for();
          return;
        }
      }
      else
      {
        loopvar = specified_type->CreateValSym(scpos_statement_start, loopvar_name);
        declare_loopvar = true;
      }
    }
    else if (!loopvar)
    {
      Error(DQERR_VAR_UNKNOWN, loopvar_name);
      OExpr::DeleteTree(arrayexpr);
      abort_for();
      return;
    }

    if (loopvar->kind == VSK_CONST)
    {
      Error(DQERR_TYPE_ASSIGN_TO_CONST, loopvar->name);
      OExpr::DeleteTree(arrayexpr);
      abort_for();
      return;
    }
    if (!loopvar->IsRefWriteable())
    {
      Error(DQERR_REF_ASSIGN_READONLY, loopvar->name);
      OExpr::DeleteTree(arrayexpr);
      abort_for();
      return;
    }

    OValSym * indexvar = g_builtins->type_int->CreateValSym(scpos_statement_start,
        format("__for_index_{}_{}", scpos_statement_start.line, scpos_statement_start.col));
    st->init->scope->DefineValSym(indexvar);
    st->init->AddStatement(new OStmtVarDecl(scpos_statement_start, indexvar, new OIntLit(0)));
    if (declare_loopvar)
    {
      WarnLocalVarObjectMemberCollision(loopvar_name, scpos_statement_start);
      if (ref_loopvar)
      {
        st->body->scope->DefineValSym(loopvar);
      }
      else
      {
        st->init->scope->DefineValSym(loopvar);
        st->init->AddStatement(new OStmtVarDecl(scpos_statement_start, loopvar, nullptr));
      }
    }

    OLValueExpr * length_array = arraylval->Clone();
    if (!length_array)
    {
      Error(DQERR_NOT_SUPPORTED, "non-addressable array iteration");
      OExpr::DeleteTree(arrayexpr);
      abort_for();
      return;
    }
    OExpr * length_expr = new OArrayMetaFieldExpr(length_array, arraylval->ptype, AMF_LENGTH);
    st->condition = make_compare(indexvar, COMPOP_LT, length_expr);
    OExpr * element = new OLValueIndex(arraylval, arraytype, new OLValueVar(indexvar));
    if (ref_loopvar)
    {
      st->body->AddStatement(new OStmtVarDecl(scpos_statement_start, loopvar,
          new OAddrOfExpr(static_cast<OLValueExpr *>(element))));
    }
    else
    {
      st->body->AddStatement(new OStmtAssign(scpos_statement_start, new OLValueVar(loopvar), element));
    }
    st->body->scope->SetVarInitialized(loopvar);
    st->step->AddStatement(new OStmtModifyAssign(scpos_statement_start, new OLValueVar(indexvar), BINOP_ADD, new OIntLit(1)));

    curscope = st->init->scope;
    ReadLoopBody(st->body, "endfor");
    restore_scope();
    return;
  }

  if (ref_loopvar)
  {
    Error(DQERR_NOT_SUPPORTED, "reference range loop");
    abort_for();
    return;
  }

  if (!scf->CheckSymbol("="))
  {
    StatementError(DQERR_MISSING_ASSIGN_FOR, loopvar_name);
    abort_for();
    return;
  }

  scf->SkipWhite();
  OExpr * start_expr = ParseExpression();
  if (!start_expr)
  {
    abort_for();
    return;
  }

  OValSym * loopvar = find_loopvar(loopvar_name);
  bool declare_loopvar = false;

  if (specified_type)
  {
    if (loopvar)
    {
      if (loopvar->ptype != specified_type)
      {
        Error(DQERR_FOR_VAR_TYPE_CONFLICT, loopvar_name, loopvar->ptype->name, specified_type->name, &loopvar_pos);
        OExpr::DeleteTree(start_expr);
        abort_for();
        return;
      }
    }
    else
    {
      loopvar = specified_type->CreateValSym(scpos_statement_start, loopvar_name);
      declare_loopvar = true;
    }
  }
  else if (!loopvar)
  {
    Error(DQERR_VAR_UNKNOWN, loopvar_name);
    OExpr::DeleteTree(start_expr);
    abort_for();
    return;
  }

  if (!is_integer_type(loopvar->ptype))
  {
    Error(DQERR_TYPE_EXPECTED, "integer", loopvar->ptype->name);
    OExpr::DeleteTree(start_expr);
    abort_for();
    return;
  }

  if (loopvar && (VSK_CONST == loopvar->kind))
  {
    Error(DQERR_TYPE_ASSIGN_TO_CONST, loopvar->name);
    OExpr::DeleteTree(start_expr);
    abort_for();
    return;
  }

  if (loopvar && !loopvar->IsRefWriteable())
  {
    Error(DQERR_REF_ASSIGN_READONLY, loopvar->name);
    OExpr::DeleteTree(start_expr);
    abort_for();
    return;
  }

  if (!CheckAssignType(loopvar->ptype, &start_expr, "for initializer"))
  {
    OExpr::DeleteTree(start_expr);
    abort_for();
    return;
  }

  if (declare_loopvar)
  {
    WarnLocalVarObjectMemberCollision(loopvar_name, scpos_statement_start);
    st->init->scope->DefineValSym(loopvar);
    st->init->AddStatement(new OStmtVarDecl(scpos_statement_start, loopvar, start_expr));
  }
  else
  {
    st->init->AddStatement(new OStmtAssign(scpos_statement_start, new OLValueVar(loopvar), start_expr));
    st->init->scope->SetVarInitialized(loopvar);
  }

  curscope = st->init->scope;

  string kindstr;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(kindstr))
  {
    Error(DQERR_KW_OR_ID_MISSING);
    abort_for();
    return;
  }

  EForKind kind;
  if      ("to"        == kindstr)  kind = EForKind::TO;
  else if ("downto"    == kindstr)  kind = EForKind::DOWNTO;
  else if ("count"     == kindstr)  kind = EForKind::COUNT;
  else if ("downcount" == kindstr)  kind = EForKind::DOWNCOUNT;
  else if ("while"     == kindstr)  kind = EForKind::WHILE;
  else if ("in"        == kindstr)
  {
    Error(DQERR_NOT_SUPPORTED, "for ... in");
    abort_for();
    return;
  }
  else
  {
    Error(DQERR_KW_OR_ID_MISSING);
    abort_for();
    return;
  }

  g_module->RecordContextualKeyword(scf->prevpos, kindstr);
  OExpr * limit_expr = nullptr;
  OExpr * step_expr = nullptr;

  if (EForKind::WHILE == kind)
  {
    limit_expr = ParseCondition("for");
    if (!limit_expr)
    {
      abort_for();
      return;
    }

    st->condition = limit_expr;
    step_expr = parse_optional_step();
    if (!step_expr)
    {
      abort_for();
      return;
    }
  }
  else
  {
    limit_expr = ParseExpression();
    if (!limit_expr)
    {
      Error(DQERR_EXPR_EXPECTED);
      abort_for();
      return;
    }

    if (!CheckAssignType(loopvar->ptype, &limit_expr, "for limit"))
    {
      OExpr::DeleteTree(limit_expr);
      abort_for();
      return;
    }

    step_expr = parse_optional_step();
    if (!step_expr)
    {
      abort_for();
      return;
    }
    if (!is_positive_const_step(step_expr, kindstr))
    {
      OExpr::DeleteTree(step_expr);
      abort_for();
      return;
    }

    if (EForKind::TO == kind)
    {
      st->condition = make_compare(loopvar, COMPOP_LE, limit_expr);
    }
    else if (EForKind::DOWNTO == kind)
    {
      st->condition = make_compare(loopvar, COMPOP_GE, limit_expr);
    }
    else
    {
      OValSym * countvar = loopvar->ptype->CreateValSym(scpos_statement_start,
          format("__for_count_{}_{}", scpos_statement_start.line, scpos_statement_start.col));
      st->init->scope->DefineValSym(countvar);
      st->init->AddStatement(new OStmtVarDecl(scpos_statement_start, countvar, limit_expr));
      st->condition = make_compare(countvar, COMPOP_GT, new OIntLit(0, loopvar->ptype));
      st->step->AddStatement(new OStmtModifyAssign(scpos_statement_start, new OLValueVar(countvar),
          BINOP_SUB, new OIntLit(1, loopvar->ptype)));
    }
  }

  if (!CheckAssignType(loopvar->ptype, &step_expr, "for step"))
  {
    OExpr::DeleteTree(step_expr);
    abort_for();
    return;
  }

  EBinOp step_op = (EForKind::DOWNTO == kind || EForKind::DOWNCOUNT == kind) ? BINOP_SUB : BINOP_ADD;
  st->step->AddStatement(new OStmtModifyAssign(scpos_statement_start, new OLValueVar(loopvar), step_op, step_expr));

  ReadLoopBody(st->body, "endfor");

  restore_scope();
}

void ODqCompParserStmt::ParseStmtIf()
{
  // note: "if" is already consumed
  // syntax form: "if <condition>: <stblock> elif <condition>: <stblock> else: <stblock> endif"
  scf->SkipWhite();

  OExpr * cond = ParseCondition("if");
  if (!cond)
  {
    return;
  }

  OStmtIf * st = new OStmtIf(scpos_statement_start, curscope);
  OIfBranch * branch = st->AddBranch(cond);
  curblock->AddStatement(st);

  while (not scf->Eof())
  {
    string endstr = "";
    ReadStatementBlock(branch->body, "endif|elif|else", &endstr);
    branch->body->scope->RevertFirstAssignments();

    if ("}" == endstr) // for braces mode
    {
      scf->SkipWhite();
      if (scf->CheckKeyword("elif"))
      {
        endstr = "elif";
      }
      else if (scf->CheckKeyword("else"))
      {
        endstr = "else";
      }
      else
      {
        scf->CheckKeyword("endif");  // optional endif after closing brace
        endstr = "endif";
      }
    }

    if ("endif" == endstr)
    {
      break;  // if closed
    }

    if ("elif" == endstr)
    {
      cond = ParseCondition("elif");
      if (!cond)
      {
        break;
      }

      branch = st->AddBranch(cond);
      continue;
    }

    if ("else" == endstr)
    {
      if (st->else_present)
      {
        StatementError(DQERR_MULTIPLE_ELSE);
        break;
      }
      st->else_present = true;
      branch = st->AddBranch(nullptr);
      continue;
    }

    break;
  }

  // re-set variable initializations when else was present and first-assigns present in all branches
  if (st->else_present)
  {
    OScope * sfirst = st->branches[0]->body->scope;
    for (OValSym * vs : sfirst->firstassign)
    {
      // check if this vs presents in all the other scopes
      bool initok = true;
      for (size_t bi = 1; bi < st->branches.size(); ++bi)
      {
        OScope * scp = st->branches[bi]->body->scope;
        if (not scp->FirstAssigned(vs))
        {
          initok = false;
          break;
        }
      }
      if (initok)
      {
        curscope->SetVarInitialized(vs);
      }
    }
  }
}

void ODqCompParserStmt::ParseStmtTry()
{
  if (!g_opt.exceptions)
  {
    StatementError(DQERR_EXCEPTIONS_DISABLED);
    SkipToSymbol("endtry");
    return;
  }
  if (!EnsureExceptionRtlUse())
  {
    ++errorcnt;
    SkipToSymbol("endtry");
    return;
  }

  OStmtTry * st = new OStmtTry(scpos_statement_start, curscope);
  curblock->AddStatement(st);

  string endstr;
  ReadStatementBlock(st->body, "except|finally|endtry", &endstr);
  st->body->scope->RevertFirstAssignments();

  bool seen_catch_all = false;
  bool seen_finally = false;

  while (!scf->Eof())
  {
    if ("except" == endstr)
    {
      if (seen_finally)
      {
        StatementError(DQERR_STMT_INVALID, "except after finally");
        SkipToSymbol("endtry");
        return;
      }
      if (seen_catch_all)
      {
        StatementError(DQERR_STMT_INVALID, "except after catch-all");
        SkipToSymbol("endtry");
        return;
      }

      OTypeObject * exception_type = nullptr;
      OValSym * bound_variable = nullptr;

      scf->SkipWhite();
      if (!scf->CheckSymbol(":", false) && !scf->CheckSymbol("{", false))
      {
        OType * type = ParseTypeSpec();
        exception_type = dynamic_cast<OTypeObject *>(type ? type->ResolveAlias() : nullptr);
        if (!IsExceptionType(exception_type, curscope))
        {
          Error(DQERR_TYPE_EXPECTED, "Exception", type ? type->name : string("?"));
          SkipToSymbol("endtry");
          return;
        }

        scf->SkipWhite();
        string as_keyword;
        if (scf->ReadIdentifier(as_keyword, false) && "as" == as_keyword)
        {
          scf->ReadIdentifier(as_keyword);
          scf->SkipWhite();
          string varname;
          if (!scf->ReadIdentifier(varname))
          {
            StatementError(DQERR_ID_EXP_AFTER, "as");
            SkipToSymbol("endtry");
            return;
          }
          bound_variable = exception_type->CreateValSym(scpos_statement_start, varname);
        }
      }
      else
      {
        seen_catch_all = true;
      }

      OExceptBranch * branch = st->AddExceptBranch(exception_type, bound_variable, curscope);
      ++except_depth;
      ReadStatementBlock(branch->body, "except|finally|endtry", &endstr);
      --except_depth;
      branch->body->scope->RevertFirstAssignments();
      continue;
    }

    if ("finally" == endstr)
    {
      if (seen_finally)
      {
        StatementError(DQERR_STMT_INVALID, "multiple finally branches");
        SkipToSymbol("endtry");
        return;
      }
      seen_finally = true;
      OStmtBlock * finally_body = st->EnsureFinally(curscope);
      ReadStatementBlock(finally_body, "endtry", &endstr);
      finally_body->scope->RevertFirstAssignments();
      break;
    }

    break;
  }

  if (st->except_branches.empty() && !st->finally_body)
  {
    StatementError(DQERR_STMT_INVALID, "try without except or finally");
  }
}

void ODqCompParserStmt::ParseStmtRaise()
{
  if (!g_opt.exceptions)
  {
    StatementError(DQERR_EXCEPTIONS_DISABLED);
    SkipToStatementEnd();
    return;
  }
  if (!EnsureExceptionRtlUse())
  {
    ++errorcnt;
    SkipToStatementEnd();
    return;
  }

  if (CheckStatementClose(false))
  {
    if (except_depth < 1)
    {
      StatementError(DQERR_STMT_INVALID, "standalone raise outside except");
      return;
    }
    curblock->AddStatement(new OStmtRaise(scpos_statement_start, nullptr));
    return;
  }

  auto find_memalloc = [&]() -> OValSymFunc *
  {
    OValSymFunc * memalloc_func = dynamic_cast<OValSymFunc *>(curscope->FindValSym("MemAlloc"));
    if (!memalloc_func)
    {
      auto nsit = g_namespaces.find("sys");
      if (nsit != g_namespaces.end() && nsit->second)
      {
        memalloc_func = dynamic_cast<OValSymFunc *>(nsit->second->FindValSym("MemAlloc", nullptr, false));
      }
    }
    return memalloc_func;
  };

  auto parse_raise_shorthand = [&]() -> OExpr *
  {
    OScPosition saved;
    scf->SaveCurPos(saved);

    const size_t saved_types = g_module->type_references.size();
    OType * type = ParseTypeSpec(false);
    OTypeObject * object_type = dynamic_cast<OTypeObject *>(type ? type->ResolveAlias() : nullptr);
    scf->SkipWhite();
    if (!object_type || !scf->CheckSymbol("(", false))
    {
      g_module->type_references.resize(saved_types);
      scf->SetCurPos(saved);
      return nullptr;
    }
    if (!IsExceptionType(object_type, curscope))
    {
      Error(DQERR_TYPE_EXPECTED, "Exception", object_type->name);
      return nullptr;
    }
    if (object_type->is_abstract)
    {
      ErrorTxt(DQERR_NOT_SUPPORTED, format("constructing abstract object \"{}\"", object_type->name));
      return nullptr;
    }

    vector<TRawCallArg> rawargs;
    scf->CheckSymbol("(");
    if (!ParseRawCallArguments(object_type->name, rawargs))
    {
      return nullptr;
    }

    vector<OExpr *> ctor_args;
    for (TRawCallArg & rawarg : rawargs)
    {
      ctor_args.push_back(rawarg.TakeExpr());
    }

    OValSymFunc * ctor = nullptr;
    if (!CheckObjectCtorArgs(object_type, ctor_args, ctor))
    {
      for (OExpr * arg : ctor_args) OExpr::DeleteTree(arg);
      return nullptr;
    }

    OValSymFunc * memalloc_func = find_memalloc();
    if (!memalloc_func)
    {
      Error(DQERR_VS_UNKNOWN, "MemAlloc");
      for (OExpr * arg : ctor_args) OExpr::DeleteTree(arg);
      return nullptr;
    }

    ONewExpr * result = new ONewExpr(object_type, nullptr, memalloc_func);
    result->ctor_func = ctor;
    result->ctor_args = ctor_args;
    return result;
  };

  OExpr * expr = nullptr;
  scf->SkipWhite();
  OScPosition newpos;
  scf->SaveCurPos(newpos);
  string sid;
  if (scf->ReadIdentifier(sid, false) && "new" == sid)
  {
    scf->ReadIdentifier(sid);
    expr = ParseNewExpr();
  }
  else
  {
    expr = parse_raise_shorthand();
    if (!expr)
    {
      expr = ParseExpression();
    }
  }

  if (!expr)
  {
    SkipToStatementEnd();
    return;
  }

  OTypeObject * expr_object_type = expr->GetExceptionObjectType();
  if (!IsExceptionType(expr_object_type, curscope))
  {
    Error(DQERR_TYPE_EXPECTED, "Exception", expr->ResolvedType() ? expr->ResolvedType()->name : string("?"));
    OExpr::DeleteTree(expr);
    SkipToStatementEnd();
    return;
  }

  if (!CheckStatementClose())
  {
    OExpr::DeleteTree(expr);
    return;
  }

  curblock->AddStatement(new OStmtRaise(scpos_statement_start, expr));
}

EBinOp ODqCompParserStmt::ParseAssignOp()
{
  scf->SkipWhite();

  if      (scf->CheckSymbol("+="))      return BINOP_ADD;
  else if (scf->CheckSymbol("-="))      return BINOP_SUB;
  else if (scf->CheckSymbol("*="))      return BINOP_MUL;
  else if (scf->CheckSymbol("/="))      return BINOP_DIV;
  else if (scf->CheckSymbol("<<="))     return BINOP_ISHL;
  else if (scf->CheckSymbol(">>="))     return BINOP_ISHR;
  else if (scf->CheckSymbol("&="))      return BINOP_IAND;
  else if (scf->CheckSymbol("|="))      return BINOP_IOR;
  else if (scf->CheckSymbol("=div="))   return BINOP_IDIV;
  else if (scf->CheckSymbol("=rem="))   return BINOP_IREM;
  else if (scf->CheckSymbol("=mod="))   return BINOP_IMOD;
  else if (scf->CheckSymbol("=xor="))   return BINOP_IXOR;
  else if (scf->CheckSymbol("="))       return BINOP_NONE;  // must come after =XXX=!, simple assign (ab)uses BINOP_NONE
  return EBinOp(-1);  // not an assignment operator
}

void ODqCompParserStmt::FinalizeStmtVoidCall(OExpr * callexpr)
{
  curblock->AddStatement(new OStmtVoidCall(scpos_statement_start, callexpr));
}
