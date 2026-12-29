/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc_parser_expr.cpp
 */

#include <cctype>
#include <format>
#include "dqc_parser_expr.h"
#include "scf_dq.h"
#include "symbols.h"
#include "dq_module.h"
#include "dqc.h"
#include "otype_array.h"
#include "otype_varargs.h"
#include "otype_compound.h"
#include "otype_enum.h"
#include "otype_char.h"
#include "otype_bool.h"
#include "otype_float.h"
#include "otype_string.h"
#include "named_scopes.h"
#include "module_path.h"

static bool DecodeSingleUtf8Scalar(const string & bytes, int64_t & rvalue)
{
  if (bytes.empty())
  {
    return false;
  }

  auto byte_at = [&bytes](size_t index) -> uint32_t
  {
    return uint32_t(uint8_t(bytes[index]));
  };

  uint32_t b0 = byte_at(0);
  uint32_t code = 0;
  size_t len = 0;
  if (b0 <= 0x7F)
  {
    code = b0;
    len = 1;
  }
  else if (b0 >= 0xC2 && b0 <= 0xDF)
  {
    if (bytes.size() < 2) return false;
    uint32_t b1 = byte_at(1);
    if ((b1 & 0xC0) != 0x80) return false;
    code = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
    len = 2;
  }
  else if (b0 >= 0xE0 && b0 <= 0xEF)
  {
    if (bytes.size() < 3) return false;
    uint32_t b1 = byte_at(1);
    uint32_t b2 = byte_at(2);
    if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) return false;
    code = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
    if (code < 0x800) return false;
    len = 3;
  }
  else if (b0 >= 0xF0 && b0 <= 0xF4)
  {
    if (bytes.size() < 4) return false;
    uint32_t b1 = byte_at(1);
    uint32_t b2 = byte_at(2);
    uint32_t b3 = byte_at(3);
    if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) return false;
    code = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
    if (code < 0x10000) return false;
    len = 4;
  }
  else
  {
    return false;
  }

  if (len != bytes.size() || !IsValidWCharValue(code))
  {
    return false;
  }

  rvalue = int64_t(code);
  return true;
}

bool EnsureDynArrayRtlUse()
{
  if (g_namespaces.end() != g_namespaces.find("__dq_dynarray"))
  {
    return true;
  }
  return g_compiler->AddImplicitUse("rtl/dynarrmgr", "__dq_dynarray", nullptr, true, MUM_NONE);
}

bool EnsureEmbStrRtlUse()
{
  return EnsureStrFuncRtlUse();
}

bool EnsureDynStringRtlUse()
{
  return EnsureDynStringRtlUseForStringTypes();
}

bool RequireDynStrings()
{
  if (g_opt.dynstrings)
  {
    return true;
  }
  g_compiler->Error(DQERR_DYNSTRINGS_DISABLED);
  return false;
}

bool EnsureTextFormatRtlUse()
{
  if (g_namespaces.end() != g_namespaces.find("__dq_textformat"))
  {
    return true;
  }
  return g_compiler->AddImplicitUse("rtl/textformat", "__dq_textformat", nullptr, true, MUM_NONE);
}

static string FormatModuleRootValSymAccess(const string & name, OScope * found_scope)
{
  if (g_module)
  {
    for (OModuleUse * use : g_module->used_modules)
    {
      if (use && (use->scope_use == found_scope) && !use->namespace_name.empty())
      {
        return "@" + use->namespace_name + "." + name;
      }
    }
  }
  return "@." + name;
}

static bool ConvertByteWCharLiteralToChar(OExpr ** rexpr)
{
  int64_t value = 0;
  if (!TryGetDirectWCharLiteralValue(*rexpr, value) || value > 255)
  {
    return false;
  }
  *rexpr = new OExprTypeConv(g_builtins->type_char, *rexpr);
  FoldExprTreeAfterTypeRewrite(rexpr);
  return true;
}

bool ODqCompParserExpr::ParseParamModeKeyword(const string & sid, EParamMode & rmode)
{
  if ("ref" == sid)
  {
    rmode = FPM_REF;
    return true;
  }

  if ("refin" == sid)
  {
    rmode = FPM_REFIN;
    return true;
  }

  if ("refout" == sid)
  {
    rmode = FPM_REFOUT;
    return true;
  }

  if ("refnil" == sid)
  {
    rmode = FPM_REFNIL;
    return true;
  }

  return false;
}

bool ODqCompParserExpr::ParseAttrIntArg(const string & attrname, int64_t & rvalue, bool positive_only)
{
  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, attrname);
    return false;
  }

  scf->SkipWhite();
  if (!scf->ReadInt64Value(rvalue))
  {
    Error(DQERR_ATTR_ARG_INT, attrname);
    return false;
  }

  if (positive_only && (rvalue <= 0))
  {
    Error(DQERR_ATTR_ARG_POSITIVE_INT, attrname);
    return false;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_AFTER, attrname);
    return false;
  }

  return true;
}

bool ODqCompParserExpr::ParseAttrStringArg(const string & attrname, string & rvalue,
                                           string * roptional_value)
{
  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, attrname);
    return false;
  }

  scf->SkipWhite();
  if (!scf->ReadQuotedString(rvalue))
  {
    Error(DQERR_ATTR_ARG_STRING, attrname);
    return false;
  }

  scf->SkipWhite();
  if (roptional_value && scf->CheckSymbol(","))
  {
    scf->SkipWhite();
    if (!scf->ReadQuotedString(*roptional_value))
    {
      Error(DQERR_ATTR_ARG_STRING, attrname);
      return false;
    }
    scf->SkipWhite();
  }
  if (!scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_AFTER, attrname);
    return false;
  }

  return true;
}

bool ODqCompParserExpr::ParseSingleAttribute(const string & attrname)
{
  scf->SkipWhite();

  if ("external" == attrname)
  {
    attr->SetFlag(ATTF_EXTERNAL);
    attr->external_linkage_name = "";
    attr->external_module_name = "";
    if (scf->CheckSymbol("(", false))
    {
      if (!ParseAttrStringArg(attrname, attr->external_linkage_name,
                              &attr->external_module_name))
      {
        return false;
      }
    }
    return true;
  }

  if ("export" == attrname)
  {
    attr->SetFlag(ATTF_EXPORT);
    return ParseAttrStringArg(attrname, attr->export_linkage_name);
  }

  if ("cexport" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_CEXPORT);
    attr->export_linkage_name = "";
    return true;
  }

  if ("used" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_USED);
    return true;
  }

  if ("align" == attrname)
  {
    attr->SetFlag(ATTF_ALIGN);
    return ParseAttrIntArg(attrname, attr->align_value, true);
  }

  if ("packed" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_PACKED);
    return true;
  }

  if ("section" == attrname)
  {
    attr->SetFlag(ATTF_SECTION);
    return ParseAttrStringArg(attrname, attr->section_name);
  }

  if ("overload" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_OVERLOAD);
    return true;
  }

  if ("override" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_OVERRIDE);
    return true;
  }

  if ("virtual" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_VIRTUAL);
    return true;
  }

  if ("abstract" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_ABSTRACT);
    return true;
  }

  if ("final" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_FINAL);
    return true;
  }

  if ("nowarn" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_NOWARN);
    return true;
  }

  if ("volatile" == attrname || "noread" == attrname || "nowrite" == attrname
      || "regrw" == attrname || "regro" == attrname || "regwo" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    if ("volatile" == attrname || "regrw" == attrname || "regro" == attrname || "regwo" == attrname)
    {
      attr->SetFlag(ATTF_VOLATILE);
    }
    if ("noread" == attrname || "regwo" == attrname)
    {
      attr->SetFlag(ATTF_NOREAD);
    }
    if ("nowrite" == attrname || "regro" == attrname)
    {
      attr->SetFlag(ATTF_NOWRITE);
    }
    return true;
  }

  if ("optimize" == attrname)
  {
    string value;
    if (!ParseAttrStringArg(attrname, value)) return false;
    auto level = OCompOptions::ParseOptimizationLevel(value);
    if (!level)
    {
      Error(DQERR_ATTR_OPTIMIZE);
      return false;
    }
    if (attr->optlevel && attr->optlevel != level)
    {
      Error(DQERR_ATTR_CONFLICT, "different optimization levels");
      return false;
    }
    attr->SetFlag(ATTF_OPTIMIZE);
    attr->optlevel = level;
    return true;
  }

  if ("inline" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_INLINE);
    return true;
  }

  if ("always_inline" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_ALWAYS_INLINE);
    return true;
  }

  if ("noinline" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_NOINLINE);
    return true;
  }

  if ("asm" == attrname || "irq" == attrname || "isr" == attrname || "interrupt" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag("asm" == attrname ? ATTF_ASM : ATTF_IRQ);
    return true;
  }

  if ("weak" == attrname)
  {
    if (scf->CheckSymbol("(", false))
    {
      Error(DQERR_ATTR_PAREN_NOT_ALLOWED, attrname);
      return false;
    }
    attr->SetFlag(ATTF_WEAK);
    return true;
  }

  Error(DQERR_ATTR_UNKNOWN, attrname);
  return false;
}

bool ODqCompParserExpr::ParseAttributeBlock()
{
  OScPosition attrpos;

  scf->SaveCurPos(attrpos);
  if (!scf->CheckSymbol("[["))
  {
    return true;
  }

  attr->scpos = attrpos;

  while (!scf->Eof())
  {
    string attrname;

    scf->SkipWhite();
    if (!scf->ReadIdentifier(attrname))
    {
      Error(DQERR_ATTR_NAME_EXPECTED);
      SkipToSymbol("]]");
      return false;
    }

    if (!ParseSingleAttribute(attrname))
    {
      SkipToSymbol("]]");
      return false;
    }

    scf->SkipWhite();
    if (scf->CheckSymbol("]]"))
    {
      return true;
    }

    if (!scf->CheckSymbol(","))
    {
      Error(DQERR_ATTR_SEPARATOR);
      SkipToSymbol("]]");
      return false;
    }
  }

  Error(DQERR_MISSING_ATTR_CLOSE_AFTER, "attribute list");
  return false;
}

bool ODqCompParserExpr::ParseAttributes(bool areset)
{
  if (areset && attr)
  {
    attr->Reset();
  }

  while (!scf->Eof())
  {
    OScPosition before_whitespace;
    scf->SaveCurPos(before_whitespace);
    int previous_token_line = scf->last_token_end_line;
    scf->SkipWhite(!areset);
    if (!areset && scf->curline > previous_token_line)
    {
      // Trailing attributes belong to the declaration on their physical line.
      // A prefix attribute on the next line starts the next declaration.
      scf->SetCurPos(before_whitespace);
      scf->last_token_end_line = previous_token_line;
      break;
    }
    if (!scf->CheckSymbol("[[", false))
    {
      break;
    }

    if (!ParseAttributeBlock())
    {
      return false;
    }
  }

  return true;
}

bool ODqCompParserExpr::CheckSpecialReservedRootName(const string & aname)
{
  if (aname == "DQ")
  {
    RootStatementError(DQERR_INTRINSIC_NAME_RESERVED, aname, &scf->prevpos);
    return false;
  }
  if (SFK_NONE == SpecialFuncKindFromName(aname))
  {
    return true;
  }

  OScPosition namepos(scf->curfile, scf->prevp);
  RootStatementError(DQERR_SPECIAL_FUNC_RESERVED, aname, &namepos);
  return false;
}

OType * ODqCompParserExpr::ParseTypeSpec(bool aemit_errors, bool allow_varargs, bool allow_ctor_list)
{
  // Parses type specification after ":"
  // Handles prefix type constructors: ^type, [N]type, []type

  scf->SkipWhite();

  if (scf->CheckSymbol("[[", false))
  {
    if (!ParseAttributes(false))
    {
      return nullptr;
    }
    if (attr && attr->IsSet(ATTF_NOWARN))
    {
      suppress_warnings = true;
    }
  }

  OScPosition autofree_pos;
  scf->SaveCurPos(autofree_pos);
  string type_prefix;
  if (scf->ReadIdentifier(type_prefix) && ("autofree" == type_prefix))
  {
    OType * basetype = ParseTypeSpec(aemit_errors);
    OType * resolved = basetype ? basetype->ResolveAlias() : nullptr;
    if (!resolved || (TK_OBJECT != resolved->kind && TK_POINTER != resolved->kind))
    {
      if (aemit_errors && basetype)
      {
        Error(DQERR_TYPE_EXPECTED, "object or pointer", basetype->name, &autofree_pos);
      }
      return nullptr;
    }
    if (AsAutoFreeType(basetype))
    {
      if (aemit_errors)
      {
        Error(DQERR_NOT_SUPPORTED, "nested autofree type", &autofree_pos);
      }
      return nullptr;
    }
    return basetype->GetAutoFreeType();
  }
  scf->SetCurPos(autofree_pos);

  if (scf->CheckSymbol("^"))
  {
    OType * basetype = ParseTypeSpec(aemit_errors);
    if (!basetype)
    {
      return nullptr;
    }
    return basetype->GetPointerType();
  }

  if (scf->CheckSymbol("["))
  {
    scf->SkipWhite();
    if (scf->CheckSymbol("]"))
    {
      OType * elemtype = ParseTypeSpec(aemit_errors);
      if (!elemtype)
      {
        return nullptr;
      }
      return elemtype->GetSliceType();
    }

    if (scf->CheckSymbol("*"))
    {
      if (!scf->CheckSymbol("]"))
      {
        if (aemit_errors)
        {
          Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "dynamic array type");
        }
        return nullptr;
      }
      OType * elemtype = ParseTypeSpec(aemit_errors);
      if (!elemtype)
      {
        return nullptr;
      }
      elemtype->EnsureLayout();
      if (0 == elemtype->bytesize)
      {
        if (aemit_errors)
        {
          Error(DQERR_NOT_SUPPORTED, "dynamic array with unsized element type");
        }
        return nullptr;
      }
      if (!g_opt.ifgen && !EnsureDynArrayRtlUse())
      {
        return nullptr;
      }
      return elemtype->GetDynArrayType();
    }

    if (scf->CheckSymbol("?"))
    {
      if (!scf->CheckSymbol("]"))
      {
        if (aemit_errors)
        {
          Error(DQERR_MISSING_CLOSE_BRACKET_FOR, "inferred array size");
        }
        return nullptr;
      }
      OType * elemtype = ParseTypeSpec(aemit_errors, false, allow_ctor_list);
      if (!elemtype)
      {
        return nullptr;
      }
      return elemtype->GetArrayType(0);
    }

    bool prev_suppress = suppress_errors;
    if (!aemit_errors) suppress_errors = true;
    OExpr * arrlen_expr = ParseExpression();
    suppress_errors = prev_suppress;
    int64_t arrlen = 0;
    if (!arrlen_expr)
    {
      if (aemit_errors)
      {
        Error(DQERR_ARRAY_SIZESPEC);
      }
      return nullptr;
    }
    if (!TryCalculateIntConstant(arrlen_expr, arrlen))
    {
      OExpr::DeleteTree(arrlen_expr);
      if (aemit_errors)
      {
        Error(DQERR_ARRAY_SIZESPEC);
      }
      return nullptr;
    }
    OExpr::DeleteTree(arrlen_expr);
    if (arrlen <= 0 || arrlen > numeric_limits<uint32_t>::max())
    {
      if (aemit_errors)
      {
        Error(DQERR_SIZE_SPEC, "Array");
      }
      return nullptr;
    }
    scf->SkipWhite();
    if (not scf->CheckSymbol("]"))
    {
      if (aemit_errors)
      {
        Error(DQERR_MISSING_CLOSE_BRACKET_FOR, "array size");
      }
      return nullptr;
    }

    OType * elemtype = ParseTypeSpec(aemit_errors, false, allow_ctor_list);
    if (!elemtype)
    {
      return nullptr;
    }
    return elemtype->GetArrayType(uint32_t(arrlen));
  }

  scf->SkipWhite();
  OType * ptype = nullptr;
  string stype;

  OScPosition type_kw_pos;
  scf->SaveCurPos(type_kw_pos);
  if (scf->ReadIdentifier(stype) && ("type" == stype))
  {
    scf->SkipWhite();
    string of_kw;
    if (scf->ReadIdentifier(of_kw) && ("of" == of_kw))
    {
      OType * base_type = ParseTypeSpec(aemit_errors);
      auto * object_type = dynamic_cast<OTypeObject *>(base_type ? base_type->ResolveAlias() : nullptr);
      if (!object_type)
      {
        if (aemit_errors)
        {
          Error(DQERR_TYPE_EXPECTED, "object", base_type ? base_type->name : "?");
        }
        return nullptr;
      }
      return new OTypeObjectTypeRef(object_type);
    }
    scf->SetCurPos(type_kw_pos);
  }
  else
  {
    scf->SetCurPos(type_kw_pos);
  }

  if (scf->CheckSymbol("func"))
  {
    OTypeFunc * sigtype = ParseFunctionType(aemit_errors, "func");
    if (!sigtype)
    {
      return nullptr;
    }

    scf->SkipWhite();
    if (scf->CheckSymbol("of"))
    {
      scf->SkipWhite();
      if (scf->CheckSymbol("object"))
      {
        ptype = new OTypeFuncRef(sigtype, "", true);
        return ptype;
      }

      if (aemit_errors)
      {
        Error(DQERR_NOT_IMPLEMENTED_YET, "\"func(...) of ...\"");
      }
      delete sigtype;
      return nullptr;
    }

    ptype = new OTypeFuncRef(sigtype);
  }
  else if (not scf->ReadIdentifier(stype))
  {
    if (aemit_errors)
    {
      Error(DQERR_TYPE_ID_EXP);
    }
    return nullptr;
  }
  else
  {
    ptype = cur_mod_scope->FindType(stype);
    if (not ptype)
    {
      if (aemit_errors)
      {
        Error(DQERR_TYPE_UNKNOWN, stype, &scf->prevpos);
      }
      return nullptr;
    }
    g_module->RecordReference(scf->prevpos, ptype);
    ptype = ptype->ResolveAlias();
  }

  if (TK_VARARGS == ptype->kind && !allow_varargs)
  {
    if (aemit_errors)
      ErrorTxt(DQERR_NOT_SUPPORTED, "varargs is a borrowed parameter type; copy the required values for storage");
    return nullptr;
  }

  // embstr(N) handling: N is the total storage size, including the terminator.
  if (TK_EMBSTR == ptype->kind)
  {
    if (!g_opt.ifgen && !EnsureEmbStrRtlUse())
    {
      return nullptr;
    }
    scf->SkipWhite();
    if (scf->CheckSymbol("[[", false))
    {
      return ptype;
    }
    if (scf->CheckSymbol("["))
    {
      if (aemit_errors)
      {
        ErrorTxt(DQERR_EMBSTR_SIZE_EXPECTED, "embstr size expected; use embstr(n), not embstr[n]");
      }
      return nullptr;
    }
    if (scf->CheckSymbol("("))
    {
      bool prev_suppress = suppress_errors;
      if (!aemit_errors) suppress_errors = true;
      OExpr * maxlen_expr = ParseExpression();
      suppress_errors = prev_suppress;
      int64_t maxlen = 0;
      if (!maxlen_expr)
      {
        if (aemit_errors)
        {
          Error(DQERR_EMBSTR_SIZE_EXPECTED);
        }
        return nullptr;
      }
      if (!TryCalculateIntConstant(maxlen_expr, maxlen))
      {
        OExpr::DeleteTree(maxlen_expr);
        if (aemit_errors)
        {
          Error(DQERR_EMBSTR_SIZE_EXPECTED);
        }
        return nullptr;
      }
      OExpr::DeleteTree(maxlen_expr);
      if (maxlen <= 0)
      {
        if (aemit_errors)
        {
          Error(DQERR_EMBSTR_SIZE_EXPECTED);
        }
        return nullptr;
      }
      scf->SkipWhite();
      if (not scf->CheckSymbol(")"))
      {
        if (aemit_errors)
        {
          Error(DQERR_MISSING_CLOSE_PAREN_FOR, "embstr size");
        }
        return nullptr;
      }
      if (aemit_errors && ((maxlen % 4) != 0))
      {
        Warning(DQWARN_EMBSTR_STORAGE_SIZE, to_string(maxlen), to_string(maxlen), &scf->prevpos);
      }
      return g_builtins->type_embstr->GetSizedType(uint32_t(maxlen));
    }
    return ptype;  // unsized embstr (for parameters)
  }

  if (TK_DYNSTR == ptype->kind)
  {
    if (!RequireDynStrings())
    {
      return nullptr;
    }
    if (!g_opt.ifgen && !EnsureDynStringRtlUse())
    {
      return nullptr;
    }
  }
  else if ((TK_STRSLICE == ptype->kind || TK_ROSTR == ptype->kind) && !g_opt.ifgen && !EnsureStrFuncRtlUse())
  {
    return nullptr;
  }

  if (TK_ANYVALUE == ptype->kind)
  {
    if (!g_opt.ifgen && !EnsureAnyValueRtlUse())
    {
      return nullptr;
    }
  }

  // Array suffixes are no longer part of the type grammar. Keep [[...]]
  // available for attributes after the type specifier.
  scf->SkipWhite(true);
  if (scf->CheckSymbol("[[", false))
  {
    return ptype;
  }
  if (!allow_ctor_list && scf->CheckSymbol("[", false))
  {
    if (aemit_errors)
    {
      Error(DQERR_NOT_SUPPORTED, "Postfix array type syntax; use [N]T or []T");
    }
    return nullptr;
  }

  return ptype;
}

bool ODqCompParserExpr::ParseFunctionSignature(OTypeFunc * tfunc, bool atypespec, const string & aowner_name, bool aemit_errors)
{
  if (!tfunc)
  {
    return false;
  }

  bool berror = false;

  auto fail_or_recover = [&, this]() -> bool
  {
    berror = true;

    if (!scf->ReadTo(",)"))
    {
      return false;
    }

    scf->CheckSymbol(",");
    return true;
  };

  scf->SkipWhite();
  bool has_param_list = scf->CheckSymbol("(");
  if (!has_param_list)
  {
    if (atypespec)
    {
      if (aemit_errors)
      {
        Error(DQERR_MISSING_OPEN_PAREN_AFTER, "func");
      }
      return false;
    }
  }
  else
  {
    bool default_seen = false;

    while (not scf->Eof())
    {
      scf->SkipWhite();
      if (scf->CheckSymbol(")"))
      {
        break;
      }

      if (!tfunc->params.empty())
      {
        if (!scf->CheckSymbol(","))
        {
          if (aemit_errors)
          {
            Error(DQERR_MISSING_COMMA, &scf->prevpos);
          }
          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }
        scf->SkipWhite();
      }

      if (scf->CheckSymbol("..."))
      {
        tfunc->has_varargs = true;
        scf->SkipWhite();
        if (!scf->CheckSymbol(")"))
        {
          if (aemit_errors)
          {
            Error(DQERR_MISSING_CLOSE_PAREN_AFTER, "...");
          }
          if (atypespec)
          {
            return false;
          }
        }
        break;
      }

      string spname;
      if (!scf->ReadIdentifier(spname))
      {
        if (aemit_errors)
        {
          Error(DQERR_FUNCPAR_NAME_EXP, &scf->prevpos);
        }
        if (!fail_or_recover())
        {
          break;
        }
        continue;
      }

      if (!tfunc->ParNameValid(spname))
      {
        if (aemit_errors)
        {
          Error(DQERR_FUNCPAR_NAME_INVALID, spname, &scf->prevpos);
        }
        if (!fail_or_recover())
        {
          break;
        }
        continue;
      }

      scf->SkipWhite();
      if (!scf->CheckSymbol(":"))
      {
        if (aemit_errors)
        {
          Error(DQERR_TYPE_SPECIFIER_EXP_AFTER, spname, &scf->prevpos);
        }
        if (!fail_or_recover())
        {
          break;
        }
        continue;
      }

      EParamMode pmode = FPM_VALUE;
      scf->SkipWhite();
      string mode_keyword;
      if (scf->ReadIdentifier(mode_keyword, false) && ParseParamModeKeyword(mode_keyword, pmode))
      {
        scf->ReadIdentifier(mode_keyword);
      }

      OType * ptype = ParseTypeSpec(aemit_errors, FPM_VALUE == pmode);
      if (!ptype)
      {
        if (atypespec)
        {
          return false;
        }

        if (!fail_or_recover())
        {
          break;
        }
        continue;
      }

      if (AsAutoFreeType(ptype) && (FPM_REFIN == pmode || FPM_REFOUT == pmode))
      {
        if (aemit_errors)
        {
          Error(DQERR_NOT_SUPPORTED, (FPM_REFIN == pmode ? "refin autofree parameter" : "refout autofree parameter"));
        }
        if (atypespec)
        {
          return false;
        }
        if (!fail_or_recover())
        {
          break;
        }
        continue;
      }

      if ((TK_DYN_ARRAY == ptype->ResolveAlias()->kind) && !ParamModeIsRefLike(pmode))
      {
        if (aemit_errors)
        {
          Error(DQERR_NOT_SUPPORTED, "dynamic array value parameter");
        }
        if (atypespec)
        {
          return false;
        }
        if (!fail_or_recover())
        {
          break;
        }
        continue;
      }

      OFuncParam * fparam = tfunc->AddParam(spname, ptype, pmode);

      scf->SkipWhite();
      if (scf->CheckSymbol("="))
      {
        if (ParamModeIsRefLike(pmode))
        {
          if (aemit_errors)
          {
            Error(DQERR_FUNCPAR_DEFAULT_REF, spname);
          }
          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }

        if (!SupportsFuncParamDefaultType(ptype))
        {
          if (aemit_errors)
          {
            Error(DQERR_FUNCPAR_DEFAULT_TYPE, spname, ptype->ResolveAlias()->name);
          }
          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }

        default_seen = true;

        scf->SkipWhite();
        OScPosition defexpr_pos;
        scf->SaveCurPos(defexpr_pos);

        OExpr * defexpr = ParseExpression();
        if (!defexpr)
        {
          if (atypespec)
          {
            return false;
          }

          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }

        if (!CheckAssignType(ptype, &defexpr, "Argument"))
        {
          OExpr::DeleteTree(defexpr);
          if (atypespec)
          {
            return false;
          }

          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }

        OValue * defvalue = ptype->CreateValue();
        if (!defvalue)
        {
          if (aemit_errors)
          {
            Error(DQERR_FUNCPAR_DEFAULT_TYPE, spname, ptype->ResolveAlias()->name, &defexpr_pos);
          }
          OExpr::DeleteTree(defexpr);
          if (atypespec)
          {
            return false;
          }

          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }

        if (!defvalue->CalculateConstant(defexpr, true))
        {
          delete defvalue;
          OExpr::DeleteTree(defexpr);
          if (atypespec)
          {
            return false;
          }

          if (!fail_or_recover())
          {
            break;
          }
          continue;
        }

        fparam->defvalue = new OValSymConst(defexpr_pos, format("__defarg_{}_{}", aowner_name, spname), ptype, defvalue);
        OExpr::DeleteTree(defexpr);
      }
      else if (default_seen)
      {
        if (aemit_errors)
        {
          Error(DQERR_FUNCPAR_DEFAULT_ORDER, spname);
        }

        if (atypespec)
        {
          return false;
        }
      }
    } // while

    if (berror and atypespec)
    {
      return false;
    }

  }

  if (tfunc->has_varargs && tfunc->HasVarArgsParameter())
  {
    if (aemit_errors) ErrorTxt(DQERR_NOT_SUPPORTED, "C variadic signatures cannot contain varargs parameters");
    return false;
  }
  if (tfunc->has_varargs && tfunc->params.empty())
  {
    if (aemit_errors)
    {
      Error(DQERR_VARARGS_ALONE);
    }
    if (atypespec)
    {
      return false;
    }
  }

  scf->SkipWhite();
  if (scf->CheckSymbol("->"))
  {
    tfunc->rettype = ParseTypeSpec(aemit_errors);
    if (!tfunc->rettype)
    {
      return false;
    }
    if (AsAutoFreeType(tfunc->rettype))
    {
      if (aemit_errors)
      {
        Error(DQERR_NOT_SUPPORTED, "autofree function result");
      }
      return false;
    }
  }

  return true;
}

OTypeFunc * ODqCompParserExpr::ParseFunctionType(bool aemit_errors, const string & aowner_name)
{
  OTypeFunc * tfunc = new OTypeFunc(aowner_name);

  if (!ParseFunctionSignature(tfunc, true, aowner_name, aemit_errors))
  {
    delete tfunc;
    return nullptr;
  }

  return tfunc;
}

OExpr * ODqCompParserExpr::ParseExpression()
{
  OExpr * expr = ParseExprOr();
  // This is the parser-side fold for the full expression tree; later AST helpers only
  // need to fold again when they inject new conversion nodes after parsing.
  OExpr::FoldTree(&expr);
  return expr;
}

OExpr * ODqCompParserExpr::ParseExprOr()
{
  OExpr * left = ParseExprAnd();
  if (!left) return nullptr;

  while (not scf->Eof())
  {
    scf->SkipWhite(true);
    if (scf->CheckKeyword("or"))
    {
      OExpr * right = ParseExprAnd();
      if (!right)
      {
        return FreeLeftRight(left, nullptr);
      }
      left = CreateLogicalExpr(LOGIOP_OR, left, right);
      continue;
    }

    break;
  }
  return left;
}

OExpr * ODqCompParserExpr::ParseExprAnd()
{
  OExpr * left = ParseExprNot();
  if (!left) return nullptr;

  while (not scf->Eof())
  {
    scf->SkipWhite(true);
    if (scf->CheckKeyword("and"))
    {
      OExpr * right = ParseExprNot(); // Fixed recursion to ParseExprNot (was ParseExprAnd in original logic, but usually it chains to next priority or self)
      if (!right)
      {
        return FreeLeftRight(left, nullptr);
      }
      left = CreateLogicalExpr(LOGIOP_AND, left, right);
      continue;
    }

    break;
  }
  return left;
}

OExpr * ODqCompParserExpr::ParseExprNot()
{
  scf->SkipWhite();
  if (scf->CheckKeyword("not"))
  {
    OExpr *  val = ParseExprNot();
    if (!val)
    {
      return nullptr;
    }
    OType * valtype = val->ResolvedType();
    if (!valtype || TK_BOOL != valtype->kind)
    {
      Error(DQERR_BOOL_EXPR_EXPECTED, valtype ? valtype->name : "void");
      OExpr::DeleteTree(val);
      return new OBoolLit(false);
    }
    return new ONotExpr(val);
  }

  return ParseComparison();
}

OExpr * ODqCompParserExpr::CreateLogicalExpr(ELogicalOp op, OExpr * left, OExpr * right)
{
  OType * ltype = left->ResolvedType();
  OType * rtype = right->ResolvedType();
  if (!ltype || TK_BOOL != ltype->kind || !rtype || TK_BOOL != rtype->kind)
  {
    Error(DQERR_TYPEMISM_FOR_OP, ltype ? ltype->name : "void", GetLogiOpSymbol(op),
          rtype ? rtype->name : "void");
    OExpr::DeleteTree(left);
    OExpr::DeleteTree(right);
    return new OBoolLit(false);
  }
  return new OLogicalExpr(op, left, right);
}

ECompareOp ODqCompParserExpr::ParseCompareOp(bool consume)
{
  if      (scf->CheckSymbol("==", consume))  return COMPOP_EQ;
  else if (scf->CheckSymbol("<>", consume))  return COMPOP_NE;
  else if (scf->CheckSymbol("<=", consume))  return COMPOP_LE;
  else if (scf->CheckSymbol("<", consume))   return COMPOP_LT;
  else if (scf->CheckSymbol(">=", consume))  return COMPOP_GE;
  else if (scf->CheckSymbol(">", consume))   return COMPOP_GT;
  return COMPOP_NONE;
}

OExpr * ODqCompParserExpr::ParseComparison()
{
  OExpr *  left = ParseExprAdd();
  if (!left)
  {
    return nullptr;
  }

  scf->SkipWhite(true);

  // check first the ambigous expression terminators
  if (scf->CheckSymbol("<<=", false) or scf->CheckSymbol(">>=", false))
  {
    return left;
  }

  ECompareOp op = ParseCompareOp();
  if (COMPOP_NONE == op && scf->CheckKeyword("is"))
  {
    scf->SkipWhite();
    OType * target_type = ParseTypeSpec();
    if (!target_type)
    {
      return FreeLeftRight(left, nullptr);
    }
    return new OIsExpr(left, target_type);
  }
  else if (COMPOP_NONE == op && scf->CheckKeyword("as"))
  {
    scf->SkipWhite();
    OType * target_type = ParseTypeSpec();
    if (!target_type)
    {
      return FreeLeftRight(left, nullptr);
    }
    if (!ConvertExprToType(target_type, &left, EXPCF_GENERATE_ERRORS | EXPCF_EXPLICIT_CAST))
    {
      delete left;
      return nullptr;
    }
    return left;
  }
  else if (COMPOP_NONE == op)
  {
    return left;
  }

  OExpr *  right = ParseExprAdd();
  if (!right)
  {
    return FreeLeftRight(left, nullptr);
  }

  scf->SkipWhite(true);
  ECompareOp next_op = ParseCompareOp(false);
  bool is_range = ((COMPOP_LT == op || COMPOP_LE == op) && (COMPOP_LT == next_op || COMPOP_LE == next_op))
      || ((COMPOP_GT == op || COMPOP_GE == op) && (COMPOP_GT == next_op || COMPOP_GE == next_op));
  if (!is_range)
  {
    return CreateCompareExpr(op, left, right);
  }

  if (dynamic_cast<OEmbStrLit *>(right)
      && !ConvertExprToType(g_builtins->type_strslice, &right, EXPCF_GENERATE_ERRORS))
  {
    return FreeLeftRight(left, right);
  }
  auto * middle = new OCachedValueExpr(right);
  OExpr * first_expr = CreateCompareExpr(op, left, middle);
  auto * first = dynamic_cast<OCompareExpr *>(first_expr);
  if (!first)
  {
    return first_expr;
  }

  ParseCompareOp();
  OExpr * range_right = ParseExprAdd();
  if (!range_right)
  {
    return FreeLeftRight(first, nullptr);
  }
  OExpr * second = CreateCompareExpr(next_op, new OCompareCachedLoadExpr(middle), range_right);
  return new ORangeCompareExpr(first, second, middle);
}

OExpr * ODqCompParserExpr::CreateCompareExpr(ECompareOp op, OExpr * left, OExpr * right)
{
  auto * unresolved_left = dynamic_cast<OUnresolvedEnumItemExpr *>(left);
  auto * unresolved_right = dynamic_cast<OUnresolvedEnumItemExpr *>(right);
  auto * left_enum = dynamic_cast<OTypeEnum *>(left->ResolvedType());
  auto * right_enum = dynamic_cast<OTypeEnum *>(right->ResolvedType());
  if (unresolved_left && right_enum)
  {
    ConvertExprToType(right_enum, &left, EXPCF_GENERATE_ERRORS);
    left_enum = right_enum;
  }
  else if (unresolved_right && left_enum)
  {
    ConvertExprToType(left_enum, &right, EXPCF_GENERATE_ERRORS);
    right_enum = left_enum;
  }
  else if (unresolved_left || unresolved_right)
  {
    string item_name = unresolved_left ? unresolved_left->item_name : unresolved_right->item_name;
    Error(DQERR_ENUM_TYPE_INFER, item_name);
    OExpr::DeleteTree(left);
    OExpr::DeleteTree(right);
    return new OBoolLit(false);
  }
  if (((left_enum || right_enum) && left_enum != right_enum)
      || (left->ptype && TK_VARARGS == left->ptype->kind) || (right->ptype && TK_VARARGS == right->ptype->kind))
  {
    Error(DQERR_TYPEMISM_FOR_OP, left->ptype->name, GetCompareSymbol(op), right->ptype->name);
    OExpr::DeleteTree(left);
    OExpr::DeleteTree(right);
    return new OBoolLit(false);
  }

  auto empty_array_literal = [](OExpr * expr) -> bool
  {
    auto * arrlit = dynamic_cast<OArrayLit *>(expr);
    return arrlit && arrlit->elements.empty();
  };
  auto array_empty_compare = [&](OExpr * a, OExpr * b) -> bool
  {
    OType * atype = a && a->ptype ? a->ptype->ResolveAlias() : nullptr;
    return (COMPOP_EQ == op || COMPOP_NE == op)
           && atype
           && (TK_ARRAY_SLICE == atype->kind || TK_DYN_ARRAY == atype->kind)
           && empty_array_literal(b);
  };
  auto compare_symbol = [](ECompareOp cmp) -> string
  {
    switch (cmp)
    {
      case COMPOP_EQ: return "==";
      case COMPOP_NE: return "<>";
      case COMPOP_LT: return "<";
      case COMPOP_GT: return ">";
      case COMPOP_LE: return "<=";
      case COMPOP_GE: return ">=";
      default:        return "?";
    }
  };
  OType * ltype = left && left->ptype ? left->ptype->ResolveAlias() : nullptr;
  OType * rtype = right && right->ptype ? right->ptype->ResolveAlias() : nullptr;
  if ((ltype && TK_BOOL == ltype->kind) || (rtype && TK_BOOL == rtype->kind))
  {
    if (ltype != rtype || (COMPOP_EQ != op && COMPOP_NE != op))
    {
      Error(DQERR_TYPEMISM_FOR_OP, ltype ? ltype->name : "void", compare_symbol(op),
            rtype ? rtype->name : "void");
      OExpr::DeleteTree(left);
      OExpr::DeleteTree(right);
      return new OBoolLit(false);
    }
    return new OCompareExpr(op, left, right);
  }
  bool ltext = IsStringComparableTextType(ltype);
  bool rtext = IsStringComparableTextType(rtype);
  bool has_string_family = IsStringFamilyTextType(ltype) || IsStringFamilyTextType(rtype);
  // Text literals use ^char internally, but their ordering compares contents.
  if (!has_string_family && COMPOP_EQ != op && COMPOP_NE != op)
  {
    if (dynamic_cast<OEmbStrLit *>(left))
    {
      ConvertExprToType(g_builtins->type_strslice, &left, EXPCF_GENERATE_ERRORS);
      has_string_family = true;
    }
    else if (dynamic_cast<OEmbStrLit *>(right))
    {
      ConvertExprToType(g_builtins->type_strslice, &right, EXPCF_GENERATE_ERRORS);
      has_string_family = true;
    }
  }
  if ((ltext || rtext) && has_string_family)
  {
    if (!ltext || !rtext)
    {
      Error(DQERR_TYPEMISM_FOR_OP, left->ptype->name, compare_symbol(op), right->ptype->name);
      OExpr::DeleteTree(left);
      OExpr::DeleteTree(right);
      return new OBoolLit(false);
    }
    if (!EnsureStrFuncRtlUse())
    {
      OExpr::DeleteTree(left);
      OExpr::DeleteTree(right);
      return nullptr;
    }
    return new OCompareExpr(op, left, right);
  }
  if ((ltype && (TK_DYN_ARRAY == ltype->kind || TK_ARRAY_SLICE == ltype->kind))
      || (rtype && (TK_DYN_ARRAY == rtype->kind || TK_ARRAY_SLICE == rtype->kind)))
  {
    if (!array_empty_compare(left, right) && !array_empty_compare(right, left))
    {
      Error(DQERR_TYPEMISM_FOR_OP, left->ptype->name, compare_symbol(op), right->ptype->name);
      OExpr::DeleteTree(left);
      OExpr::DeleteTree(right);
      return new OBoolLit(false);
    }
  }
  if (IsCharacterType(ltype) || IsCharacterType(rtype))
  {
    if (ltype != rtype)
    {
      int64_t left_literal_value = 0;
      int64_t right_literal_value = 0;
      bool left_is_wchar_literal = TryGetDirectWCharLiteralValue(left, left_literal_value);
      bool right_is_wchar_literal = TryGetDirectWCharLiteralValue(right, right_literal_value);
      if (ltype && IsCharacterType(ltype) && !left_is_wchar_literal && right_is_wchar_literal)
      {
        ConvertExprToType(ltype, &right, EXPCF_GENERATE_ERRORS);
        rtype = ltype;
      }
      if (rtype && IsCharacterType(rtype) && !right_is_wchar_literal && left_is_wchar_literal)
      {
        ConvertExprToType(rtype, &left, EXPCF_GENERATE_ERRORS);
        ltype = rtype;
      }
      if (ltype != rtype)
      {
        Error(DQERR_TYPEMISM_FOR_OP, left->ptype->name, compare_symbol(op), right->ptype->name);
        OExpr::DeleteTree(left);
        OExpr::DeleteTree(right);
        return new OBoolLit(false);
      }
    }
  }

  if (((ltype && TK_POINTER == ltype->kind) || (rtype && TK_POINTER == rtype->kind))
      && !dynamic_cast<OTypeObject *>(ltype) && !dynamic_cast<OTypeObject *>(rtype))
  {
    OType * common_ptr_type = nullptr;
    OType * common_func_type = nullptr;
    auto * left_ptr = dynamic_cast<OTypePointer *>(ltype);
    auto * right_ptr = dynamic_cast<OTypePointer *>(rtype);
    bool opaque_pointer_pair = left_ptr && right_ptr
        && (left_ptr->IsOpaquePointer() || right_ptr->IsOpaquePointer());
    if (!ResolveCommonPointerType(left, right, &common_ptr_type)
        && !ResolveCommonFuncRefType(left, right, &common_func_type)
        && !opaque_pointer_pair)
    {
      Error(DQERR_TYPEMISM_FOR_OP, left->ptype->name, compare_symbol(op), right->ptype->name);
      OExpr::DeleteTree(left);
      OExpr::DeleteTree(right);
      return new OBoolLit(false);
    }
  }

  HarmonizeNumericOperands(&left, &right);

  return new OCompareExpr(op, left, right);
}

OExpr * ODqCompParserExpr::ParseExprAdd()
{
  static const BinOpEntry ops[] = { {"+", BINOP_ADD}, {"-", BINOP_SUB} };
  return ParseBinOpLevel(&ODqCompParserExpr::ParseExprMul, ops, 2);
}

OExpr * ODqCompParserExpr::ParseExprMul()
{
  static const BinOpEntry ops[] = { {"*", BINOP_MUL} };
  return ParseBinOpLevel(&ODqCompParserExpr::ParseExprDiv, ops, 1);
}

OExpr * ODqCompParserExpr::ParseExprDiv()
{
  static const BinOpEntry ops[] = { {"/", BINOP_DIV}, {"div", BINOP_IDIV}, {"rem", BINOP_IREM}, {"mod", BINOP_IMOD} };
  return ParseBinOpLevel(&ODqCompParserExpr::ParseExprBinOr, ops, 4);
}

OExpr * ODqCompParserExpr::ParseExprBinOr()
{
  static const BinOpEntry ops[] = { {"|", BINOP_IOR}, {"xor", BINOP_IXOR} };
  return ParseBinOpLevel(&ODqCompParserExpr::ParseExprBinAnd, ops, 2);
}

OExpr * ODqCompParserExpr::ParseExprBinAnd()
{
  static const BinOpEntry ops[] = { {"&", BINOP_IAND} };
  return ParseBinOpLevel(&ODqCompParserExpr::ParseExprShift, ops, 1);
}

OExpr * ODqCompParserExpr::ParseExprShift()
{
  static const BinOpEntry ops[] = { {"<<", BINOP_ISHL}, {">>", BINOP_ISHR} };
  return ParseBinOpLevel(&ODqCompParserExpr::ParseExprUnary, ops, 2);
}

OExpr * ODqCompParserExpr::ParseExprUnary()
{
  scf->SkipWhite();

  // address-of operator: consume a full postfix-capable lvalue operand
  if (scf->CheckSymbol("%"))
  {
    size_t suppressed_start = suppressed_left_expr_diags.size();
    bool saved_suppress = suppress_access_read_check;
    suppress_access_read_check = true;
    OLValueExpr * lval = ParseAddressableExpr();
    suppress_access_read_check = saved_suppress;
    DiscardSuppressedLeftExprDiags(suppressed_start, SLEDK_ACCESS);
    if (!lval) return nullptr;
    return new OAddrOfExpr(lval);
  }

  bool negate = scf->CheckSymbol("-");
  if (negate || scf->CheckSymbol("~"))
  {
    OExpr * val = ParseExprUnary();
    if (!val) return nullptr;
    if (val->ptype && TK_VARARGS == val->ptype->kind)
    {
      ErrorTxt(DQERR_NOT_SUPPORTED, "a varargs parameter can only be inspected or forwarded");
      delete val;
      return nullptr;
    }
    if (negate) return new ONegExpr(val);
    return new OBinNotExpr(val);
  }

  return ParseExprPostfix();
}

OLValueExpr * ODqCompParserExpr::ParseAddressableExpr()
{
  OExpr * expr = ParseExprPostfix();
  if (!expr) return nullptr;

  OLValueExpr * lval = dynamic_cast<OLValueExpr *>(expr);
  if (!lval || TK_VARARGS == lval->ResolvedType()->kind)
  {
    Error(DQERR_EXPR_INVALID_ADDROF);  // Address-of requires an lvalue expression;
    delete expr;
    return nullptr;
  }
  if (auto * property = dynamic_cast<OPropertyExpr *>(lval))
  {
    Error(DQERR_PROPERTY_NOT_ADDRESSABLE, property->property->name);
    delete expr;
    return nullptr;
  }

  OValSym * varref = dynamic_cast<OLValueVar *>(lval) ? static_cast<OLValueVar *>(lval)->pvalsym : nullptr;
  if (auto * func = dynamic_cast<OValSymFunc *>(varref); func && func->parent_function)
  {
    Error(DQERR_SUBFN_ESCAPE, func->name);
    delete expr;
    return nullptr;
  }
  if (auto * func = dynamic_cast<OValSymFunc *>(varref); func && func->IsInlineAsm())
  {
    Error(DQERR_ASM_FUNC_REF, func->name);
    delete expr;
    return nullptr;
  }
  if (varref and VSK_VARIABLE != varref->kind and VSK_PARAMETER != varref->kind)
  {
    Error(DQERR_EXPR_VS_NOT_ADDRESSABLE, varref->name);
    delete expr;
    return nullptr;
  }

  return lval;
}

OExpr * ODqCompParserExpr::ParseExprPostfix()
{
  OExpr * result = ParseExprPrimary();
  if (!result) return nullptr;
  return ParsePostfix(result);
}

OExpr * ODqCompParserExpr::ParseExplicitCastExpr(bool * rattempted)
{
  if (rattempted)
  {
    *rattempted = false;
  }

  OScPosition saved_pos;
  scf->SaveCurPos(saved_pos);

  OType * dsttype = ParseTypeSpec(false);
  if (!dsttype)
  {
    scf->SetCurPos(saved_pos);
    return nullptr;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    scf->SetCurPos(saved_pos);
    return nullptr;
  }

  if (rattempted)
  {
    *rattempted = true;
  }

  OExpr * srcexpr = ParseExpression();
  if (!srcexpr)
  {
    return nullptr;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol(")"))
  {
    delete srcexpr;
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "cast");
    return nullptr;
  }

  if (!ConvertExprToType(dsttype, &srcexpr, EXPCF_GENERATE_ERRORS | EXPCF_EXPLICIT_CAST))
  {
    delete srcexpr;
    return nullptr;
  }

  return srcexpr;
}

void ODqCompParserExpr::CheckInitializingMethod(OLValueExpr * receiver, const vector<TRawCallArg> & args)
{
  if (unevaluated_operand) return;
  for (const auto & arg : args) EmitStoredLeftExprDiags(arg.diags);

  // Only a direct variable has guaranteed empty managed storage. A refout
  // parameter may still contain the caller's data when resized.
  auto * var = dynamic_cast<OLValueVar *>(receiver);
  if (!var || VSK_VARIABLE != var->pvalsym->kind || var->pvalsym->initialized) return;
  erase_if(suppressed_left_expr_diags, [var](const auto & diag) {
    return diag.kind == SLEDK_VAR_INIT && diag.lvalue == var;
  });
  curscope->SetVarInitialized(var->pvalsym);
}

OExpr * ODqCompParserExpr::ParseDynArrayMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername)
{
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, receiver->ptype->name);
    return receiver_expr;
  }

  vector<TRawCallArg> rawargs;
  int64_t prev_context_len = array_index_context_len;
  OLValueExpr * prev_context_lval = array_index_context_lval;
  bool prev_context_wchar = array_index_context_wchar;
  array_index_context_len = -1;
  array_index_context_lval = receiver;
  array_index_context_wchar = false;
  if (!ParseRawCallArguments(membername, rawargs))
  {
    array_index_context_len = prev_context_len;
    array_index_context_lval = prev_context_lval;
    array_index_context_wchar = prev_context_wchar;
    return nullptr;
  }
  array_index_context_len = prev_context_len;
  array_index_context_lval = prev_context_lval;
  array_index_context_wchar = prev_context_wchar;

  auto free_and_fail = [&]() -> OExpr *
  {
    delete receiver_expr;
    return nullptr;
  };

  auto check_count = [&](size_t mincnt, size_t maxcnt) -> bool
  {
    if (rawargs.size() < mincnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_FEW, to_string(rawargs.size()), membername, to_string(mincnt));
      return false;
    }
    if (rawargs.size() > maxcnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_MANY, membername, to_string(maxcnt));
      return false;
    }
    return true;
  };

  OTypeDynArray * dyntype = static_cast<OTypeDynArray *>(receiver->ptype->ResolveAlias());
  EDynArrayMethod dynmethod = DYNM_CLEAR;
  vector<OType *> argtypes;
  auto is_range_arg = [](OExpr * expr) -> bool
  {
    OType * rtype = expr && expr->ptype ? expr->ptype->ResolveAlias() : nullptr;
    return rtype && (TK_ARRAY == rtype->kind || TK_ARRAY_SLICE == rtype->kind || TK_DYN_ARRAY == rtype->kind);
  };

  auto prefer_slice_append = [&](OExpr * expr) -> bool
  {
    if (!is_range_arg(expr)) return false;
    int cost_elem = dyntype->elemtype->GetConversionCostFromExpr(expr, EXPCF_ALLOW_TEMP_ARRAY_SLICE | EXPCF_ALLOW_LAZY_EMBSTR);
    if (cost_elem >= 0)
    {
      int cost_slice = dyntype->elemtype->GetSliceType()->GetConversionCostFromExpr(expr, EXPCF_ALLOW_TEMP_ARRAY_SLICE | EXPCF_ALLOW_LAZY_EMBSTR);
      if (cost_slice < 0 || cost_elem >= cost_slice) return false;
    }
    return true;
  };

  if ("Clear" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    dynmethod = DYNM_CLEAR;
    if (!rawargs.empty())
    {
      argtypes = {g_builtins->type_bool};
    }
  }
  else if ("Reserve" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    dynmethod = DYNM_RESERVE;
    argtypes = {g_builtins->type_uint};
  }
  else if ("Compact" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    dynmethod = DYNM_COMPACT;
  }
  else if ("SetLength" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    dynmethod = DYNM_SET_LENGTH;
    argtypes = {g_builtins->type_uint};
  }
  else if ("SetCapacity" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    dynmethod = DYNM_SET_CAPACITY;
    argtypes = {g_builtins->type_uint};
  }
  else if ("Append" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    if (prefer_slice_append(rawargs[0].expr))
    {
      dynmethod = DYNM_APPEND_SLICE;
      argtypes = {dyntype->elemtype->GetSliceType()};
    }
    else
    {
      dynmethod = DYNM_APPEND;
      argtypes = {dyntype->elemtype};
    }
  }
  else if ("AppendSlice" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    dynmethod = DYNM_APPEND_SLICE;
    argtypes = {dyntype->elemtype->GetSliceType()};
  }
  else if ("Prepend" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    if (prefer_slice_append(rawargs[0].expr))
    {
      dynmethod = DYNM_PREPEND_SLICE;
      argtypes = {dyntype->elemtype->GetSliceType()};
    }
    else
    {
      dynmethod = DYNM_PREPEND;
      argtypes = {dyntype->elemtype};
    }
  }
  else if ("Insert" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    if (prefer_slice_append(rawargs[1].expr))
    {
      dynmethod = DYNM_INSERT_SLICE;
      argtypes = {g_builtins->type_int, dyntype->elemtype->GetSliceType()};
    }
    else
    {
      dynmethod = DYNM_INSERT;
      argtypes = {g_builtins->type_int, dyntype->elemtype};
    }
  }
  else if ("InsertSlice" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    dynmethod = DYNM_INSERT_SLICE;
    argtypes = {g_builtins->type_int, dyntype->elemtype->GetSliceType()};
  }
  else if ("Delete" == membername)
  {
    if (!check_count(1, 2)) return free_and_fail();
    dynmethod = DYNM_DELETE;
    argtypes = {g_builtins->type_int};
    if (rawargs.size() > 1)
    {
      argtypes.push_back(g_builtins->type_int);
    }
  }
  else if ("Clone" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    dynmethod = DYNM_CLONE;
  }
  else if ("Pop" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    dynmethod = DYNM_POP;
  }
  else if ("PopFirst" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    dynmethod = DYNM_POP_FIRST;
  }
  else
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, receiver->ptype->name);
    return free_and_fail();
  }

  if (!EnsureDynArrayRtlUse())
  {
    return free_and_fail();
  }

  if (AsAutoFreeType(dyntype->elemtype)
      && (DYNM_CLONE == dynmethod || DYNM_APPEND_SLICE == dynmethod
          || DYNM_PREPEND_SLICE == dynmethod || DYNM_INSERT_SLICE == dynmethod))
  {
    Error(DQERR_NOT_SUPPORTED, membername + " for dynamic array with autofree elements");
    return free_and_fail();
  }

  OType * rettype = nullptr;
  if (DYNM_CLONE == dynmethod)
  {
    rettype = dyntype;
  }
  else if (DYNM_POP == dynmethod || DYNM_POP_FIRST == dynmethod)
  {
    rettype = dyntype->elemtype;
  }
  auto * callexpr = new ODynArrayMethodCallExpr(dynmethod, receiver, rettype);
  for (size_t i = 0; i < rawargs.size(); ++i)
  {
    OExpr * argexpr = rawargs[i].TakeExpr();
    uint32_t conv_flags = EXPCF_GENERATE_ERRORS | EXPCF_ALLOW_LAZY_EMBSTR;
    if (argtypes[i]->ResolveAlias()->kind == TK_ARRAY_SLICE)
    {
      conv_flags |= EXPCF_ALLOW_TEMP_ARRAY_SLICE;
    }
    if (!ConvertExprToType(argtypes[i], &argexpr, conv_flags))
    {
      delete argexpr;
      delete callexpr;
      return nullptr;
    }
    callexpr->args.push_back(argexpr);
  }
  if (DYNM_CLEAR == dynmethod || DYNM_SET_LENGTH == dynmethod)
  {
    CheckInitializingMethod(receiver, rawargs);
  }
  return callexpr;
}

OExpr * ODqCompParserExpr::ParseArrayIndexOfMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername)
{
  if ("IndexOf" != membername || !scf->CheckSymbol("("))
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, receiver_expr->ptype->name);
    return nullptr;
  }

  if (!OTypeArraySlice::EnsureRuntimeUse())
  {
    delete receiver_expr;
    return nullptr;
  }

  vector<TRawCallArg> rawargs;
  if (!ParseRawCallArguments(membername, rawargs))
  {
    delete receiver_expr;
    return nullptr;
  }
  if (rawargs.size() != 1)
  {
    if (rawargs.empty())
    {
      Error(DQERR_FUNC_ARGS_TOO_FEW, "0", membername, "1");
    }
    else
    {
      Error(DQERR_FUNC_ARGS_TOO_MANY, membername, "1");
    }
    delete receiver_expr;
    return nullptr;
  }

  OType * arraytype = receiver_expr->ptype->ResolveAlias();
  OType * elemtype = nullptr;
  if (TK_ARRAY == arraytype->kind)
  {
    auto * array = static_cast<OTypeArray *>(arraytype);
    if (array->embedded_objects)
    {
      Error(DQERR_NOT_SUPPORTED, "IndexOf on an embedded object array");
      delete receiver_expr;
      return nullptr;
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
    if (!receiver)
    {
      Error(DQERR_MEMBER_UNKNOWN, membername, receiver_expr->ptype->name);
      delete receiver_expr;
      return nullptr;
    }
  }

  OExpr * value = rawargs[0].TakeExpr();
  if (!ConvertExprToType(elemtype, &value, EXPCF_GENERATE_ERRORS | EXPCF_ALLOW_LAZY_EMBSTR))
  {
    OExpr::DeleteTree(value);
    delete receiver_expr;
    return nullptr;
  }
  return new OArrayIndexOfExpr(receiver_expr, value);
}

OExpr * ODqCompParserExpr::ParseEmbStrMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername)
{
  vector<TRawCallArg> rawargs;
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_FUNC_CALL_PARENTH, membername);
    return receiver_expr;
  }
  int64_t prev_context_len = array_index_context_len;
  OLValueExpr * prev_context_lval = array_index_context_lval;
  bool prev_context_wchar = array_index_context_wchar;
  array_index_context_len = -1;
  array_index_context_lval = receiver;
  array_index_context_wchar = false;
  if (!ParseRawCallArguments(membername, rawargs))
  {
    array_index_context_len = prev_context_len;
    array_index_context_lval = prev_context_lval;
    array_index_context_wchar = prev_context_wchar;
    return nullptr;
  }
  array_index_context_len = prev_context_len;
  array_index_context_lval = prev_context_lval;
  array_index_context_wchar = prev_context_wchar;

  auto free_and_fail = [&]() -> OExpr *
  {
    delete receiver_expr;
    return nullptr;
  };

  auto check_count = [&](size_t mincnt, size_t maxcnt) -> bool
  {
    if (rawargs.size() < mincnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_FEW, to_string(rawargs.size()), membername, to_string(mincnt));
      return false;
    }
    if (rawargs.size() > maxcnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_MANY, membername, to_string(maxcnt));
      return false;
    }
    return true;
  };

  EEmbStrMethod method = ESM_CLEAR;
  vector<OType *> argtypes;
  size_t source_arg_index = rawargs.size();
  if ("Clear" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    method = ESM_CLEAR;
  }
  else if ("AppendChar" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = ESM_APPEND;
    argtypes.push_back(g_builtins->type_char);
  }
  else if ("Set" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = ESM_SET;
    source_arg_index = 0;
  }
  else if ("Append" == membername || "Add" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = ESM_APPEND;
    source_arg_index = 0;
  }
  else if ("AddFmt" == membername || "SetFmt" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = ("SetFmt" == membername ? ESM_SETFMT : ESM_ADDFMT);
    argtypes.push_back(g_builtins->type_strslice);
    argtypes.push_back(g_builtins->type_varargs);
    if (!EnsureTextFormatRtlUse()) return free_and_fail();
  }
  else if ("Prepend" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = ESM_PREPEND;
    source_arg_index = 0;
  }
  else if ("Insert" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = ESM_INSERT;
    argtypes.push_back(g_builtins->type_int);
    source_arg_index = 1;
  }
  else if ("Delete" == membername)
  {
    if (!check_count(1, 2)) return free_and_fail();
    method = ESM_DELETE;
    argtypes.push_back(g_builtins->type_int);
    if (rawargs.size() > 1)
    {
      argtypes.push_back(g_builtins->type_int);
    }
  }
  else
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, receiver->ptype->name);
    return free_and_fail();
  }

  if (!EnsureEmbStrRtlUse())
  {
    return free_and_fail();
  }

  auto * callexpr = new OEmbStrMethodCallExpr(receiver, method);
  for (size_t i = 0; i < rawargs.size(); ++i)
  {
    OExpr * argexpr = rawargs[i].TakeExpr();
    if (i < argtypes.size())
    {
      uint32_t flags = EXPCF_GENERATE_ERRORS;
      if (argtypes[i] == g_builtins->type_varargs) flags |= EXPCF_ALLOW_VARARGS;
      if (!ConvertExprToType(argtypes[i], &argexpr, flags))
      {
        delete argexpr;
        delete callexpr;
        return nullptr;
      }
    }
    if ((i == source_arg_index) && !IsTextSourceType(argexpr->ResolvedType())
        && !ConvertByteWCharLiteralToChar(&argexpr))
    {
      ErrorTxt(DQERR_EMBSTR_CONVERSION, "embstr method source must be char, str, rostr, strslice, embstr, or ^char");
      delete argexpr;
      delete callexpr;
      return nullptr;
    }
    callexpr->args.push_back(argexpr);
  }
  return callexpr;
}

OExpr * ODqCompParserExpr::ParseStringMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername)
{
  vector<TRawCallArg> rawargs;
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_FUNC_CALL_PARENTH, membername);
    return receiver_expr;
  }
  int64_t prev_context_len = array_index_context_len;
  OLValueExpr * prev_context_lval = array_index_context_lval;
  bool prev_context_wchar = array_index_context_wchar;
  array_index_context_len = -1;
  array_index_context_lval = receiver;
  array_index_context_wchar = false;
  if (!ParseRawCallArguments(membername, rawargs))
  {
    array_index_context_len = prev_context_len;
    array_index_context_lval = prev_context_lval;
    array_index_context_wchar = prev_context_wchar;
    return nullptr;
  }
  array_index_context_len = prev_context_len;
  array_index_context_lval = prev_context_lval;
  array_index_context_wchar = prev_context_wchar;

  auto free_and_fail = [&]() -> OExpr *
  {
    delete receiver_expr;
    return nullptr;
  };

  auto check_count = [&](size_t mincnt, size_t maxcnt) -> bool
  {
    if (rawargs.size() < mincnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_FEW, to_string(rawargs.size()), membername, to_string(mincnt));
      return false;
    }
    if (rawargs.size() > maxcnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_MANY, membername, to_string(maxcnt));
      return false;
    }
    return true;
  };

  EStringMethod method = STRM_CLEAR;
  vector<OType *> argtypes;
  size_t source_arg_index = rawargs.size();
  OType * rettype = nullptr;

  if ("Clear" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    method = STRM_CLEAR;
    if (!rawargs.empty()) argtypes.push_back(g_builtins->type_bool);
  }
  else if ("Set" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_SET;
    source_arg_index = 0;
  }
  else if ("AppendChar" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_APPEND;
    argtypes.push_back(g_builtins->type_char);
  }
  else if ("Reserve" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_RESERVE;
    argtypes.push_back(g_builtins->type_uint);
  }
  else if ("Compact" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    method = STRM_COMPACT;
  }
  else if ("SetLength" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = STRM_SET_LENGTH;
    argtypes.push_back(g_builtins->type_uint);
    argtypes.push_back(g_builtins->type_char);
  }
  else if ("SetCapacity" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_SET_CAPACITY;
    argtypes.push_back(g_builtins->type_uint);
  }
  else if ("Truncate" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_TRUNCATE;
    argtypes.push_back(g_builtins->type_uint);
  }
  else if ("Append" == membername || "Add" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_APPEND;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
  }
  else if ("AddFmt" == membername || "SetFmt" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = ("SetFmt" == membername ? STRM_SETFMT : STRM_ADDFMT);
    argtypes.push_back(g_builtins->type_strslice);
    argtypes.push_back(g_builtins->type_varargs);
    if (!EnsureTextFormatRtlUse()) return free_and_fail();
  }
  else if ("Prepend" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_PREPEND;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
  }
  else if ("Insert" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = STRM_INSERT;
    argtypes.push_back(g_builtins->type_int);
    source_arg_index = 1;
    argtypes.push_back(g_builtins->type_strslice);
  }
  else if ("Delete" == membername)
  {
    if (!check_count(1, 2)) return free_and_fail();
    method = STRM_DELETE;
    argtypes.push_back(g_builtins->type_int);
    if (rawargs.size() > 1) argtypes.push_back(g_builtins->type_int);
  }
  else if ("Clone" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    method = STRM_CLONE;
    rettype = g_builtins->type_str;
  }
  else if ("Pop" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    if (rawargs.empty())
    {
      method = STRM_POP_CHAR;
      rettype = g_builtins->type_char;
    }
    else
    {
      method = STRM_POP;
      argtypes.push_back(g_builtins->type_int);
      rettype = g_builtins->type_str;
    }
  }
  else if ("PopFirst" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    if (rawargs.empty())
    {
      method = STRM_POP_FIRST_CHAR;
      rettype = g_builtins->type_char;
    }
    else
    {
      method = STRM_POP_FIRST;
      argtypes.push_back(g_builtins->type_int);
      rettype = g_builtins->type_str;
    }
  }
  else if ("ToWchars" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    method = STRM_TO_WCHARS;
    rettype = g_builtins->type_wchar->GetDynArrayType();
  }
  else if ("Upper" == membername || "Lower" == membername)
  {
    if (!check_count(0, 0)) return free_and_fail();
    method = ("Upper" == membername ? STRM_UPPER : STRM_LOWER);
    rettype = g_builtins->type_str;
  }
  else if ("ToInt" == membername || "ToFloat" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    method = ("ToInt" == membername ? STRM_TO_INT : STRM_TO_FLOAT);
    rettype = (STRM_TO_INT == method ? static_cast<OType *>(g_builtins->type_int) : g_builtins->type_float);
    if (!rawargs.empty()) argtypes.push_back(rettype);
  }
  else if ("Trim" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    method = STRM_TRIM;
    if (!rawargs.empty())
    {
      source_arg_index = 0;
      argtypes.push_back(g_builtins->type_strslice);
    }
    rettype = g_builtins->type_str;
  }
  else if ("LTrim" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    method = STRM_LTRIM;
    if (!rawargs.empty())
    {
      source_arg_index = 0;
      argtypes.push_back(g_builtins->type_strslice);
    }
    rettype = g_builtins->type_str;
  }
  else if ("RTrim" == membername)
  {
    if (!check_count(0, 1)) return free_and_fail();
    method = STRM_RTRIM;
    if (!rawargs.empty())
    {
      source_arg_index = 0;
      argtypes.push_back(g_builtins->type_strslice);
    }
    rettype = g_builtins->type_str;
  }
  else if ("LPad" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = STRM_LPAD;
    argtypes.push_back(g_builtins->type_int);
    source_arg_index = 1;
    argtypes.push_back(g_builtins->type_strslice);
    rettype = g_builtins->type_str;
  }
  else if ("RPad" == membername)
  {
    if (!check_count(2, 2)) return free_and_fail();
    method = STRM_RPAD;
    argtypes.push_back(g_builtins->type_int);
    source_arg_index = 1;
    argtypes.push_back(g_builtins->type_strslice);
    rettype = g_builtins->type_str;
  }
  else if ("IndexOf" == membername)
  {
    if (!check_count(1, 2)) return free_and_fail();
    method = STRM_INDEXOF;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
    if (rawargs.size() > 1)
    {
      argtypes.push_back(g_builtins->type_int);
    }
    rettype = g_builtins->type_int;
  }
  else if ("LastIndexOf" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_LASTINDEXOF;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
    rettype = g_builtins->type_int;
  }
  else if ("Contains" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_CONTAINS;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
    rettype = g_builtins->type_bool;
  }
  else if ("StartsWith" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_STARTSWITH;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
    rettype = g_builtins->type_bool;
  }
  else if ("EndsWith" == membername)
  {
    if (!check_count(1, 1)) return free_and_fail();
    method = STRM_ENDSWITH;
    source_arg_index = 0;
    argtypes.push_back(g_builtins->type_strslice);
    rettype = g_builtins->type_bool;
  }
  else
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, receiver_expr->ptype->name);
    return free_and_fail();
  }

  bool needs_dynstrings = !IsStringUtilityMethod(method) && (STRM_TO_WCHARS != method);
  if (STRM_UPPER == method || STRM_LOWER == method
      || STRM_TRIM == method || STRM_LTRIM == method || STRM_RTRIM == method
      || STRM_LPAD == method || STRM_RPAD == method)
  {
    needs_dynstrings = true;
  }

  if (!(needs_dynstrings ? EnsureDynStringRtlUse() : EnsureStrFuncRtlUse()))
  {
    return free_and_fail();
  }

  if (!IsStringUtilityMethod(method) && STRM_TO_WCHARS != method)
  {
    if (!receiver)
    {
      Error(DQERR_MEMBER_UNKNOWN, membername, receiver_expr->ptype->name);
      return free_and_fail();
    }
  }

  auto * callexpr = new OStringMethodCallExpr(receiver_expr, method, rettype);
  for (size_t i = 0; i < rawargs.size(); ++i)
  {
    OExpr * argexpr = rawargs[i].TakeExpr();
    if (i < argtypes.size())
    {
      uint32_t flags = EXPCF_GENERATE_ERRORS | EXPCF_ALLOW_LAZY_EMBSTR;
      if (argtypes[i] == g_builtins->type_varargs) flags |= EXPCF_ALLOW_VARARGS;
      if (!ConvertExprToType(argtypes[i], &argexpr, flags))
      {
        delete argexpr;
        delete callexpr;
        return nullptr;
      }
    }
    if ((i == source_arg_index) && !IsTextSourceType(argexpr->ResolvedType())
        && !ConvertByteWCharLiteralToChar(&argexpr))
    {
      ErrorTxt(DQERR_TYPEMISM, "string method source must be char, str, rostr, strslice, embstr, or ^char");
      delete argexpr;
      delete callexpr;
      return nullptr;
    }
    callexpr->args.push_back(argexpr);
  }
  if (STRM_CLEAR == method || STRM_SET_LENGTH == method)
  {
    CheckInitializingMethod(receiver, rawargs);
  }
  return callexpr;
}

OExpr * ODqCompParserExpr::ParseAnyValueMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername)
{
  vector<TRawCallArg> rawargs;
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_FUNC_CALL_PARENTH, membername);
    return receiver_expr;
  }
  if (!ParseRawCallArguments(membername, rawargs))
  {
    return nullptr;
  }

  auto free_and_fail = [&]() -> OExpr *
  {
    delete receiver_expr;
    return nullptr;
  };

  auto check_count = [&](size_t mincnt, size_t maxcnt) -> bool
  {
    if (rawargs.size() < mincnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_FEW, to_string(rawargs.size()), membername, to_string(mincnt));
      return false;
    }
    if (rawargs.size() > maxcnt)
    {
      Error(DQERR_FUNC_ARGS_TOO_MANY, membername, to_string(maxcnt));
      return false;
    }
    return true;
  };

  EAnyValueMethod method = AVM_IS_NULL;
  vector<OType *> argtypes;
  size_t text_arg_index = rawargs.size();
  OType * rettype = nullptr;

  if ("IsNull" == membername)          { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_NULL; rettype = g_builtins->type_bool; }
  else if ("SetNull" == membername)    { if (!check_count(0, 0)) return free_and_fail(); method = AVM_SET_NULL; }
  else if ("IsNumber" == membername)   { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_NUMBER; rettype = g_builtins->type_bool; }
  else if ("IsInt" == membername)      { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_INT; rettype = g_builtins->type_bool; }
  else if ("IsSInt" == membername)     { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_SINT; rettype = g_builtins->type_bool; }
  else if ("IsUint" == membername)     { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_UINT; rettype = g_builtins->type_bool; }
  else if ("AsInt" == membername)      { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_INT; argtypes = {g_builtins->type_int}; rettype = g_builtins->type_int; }
  else if ("AsUint" == membername)     { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_UINT; argtypes = {g_builtins->type_uint}; rettype = g_builtins->type_uint; }
  else if ("SetInt" == membername)     { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_INT; argtypes = {g_builtins->type_int}; }
  else if ("SetUInt" == membername)    { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_UINT; argtypes = {g_builtins->type_uint}; }
  else if ("IsChar" == membername)     { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_CHAR; rettype = g_builtins->type_bool; }
  else if ("AsChar" == membername)     { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_CHAR; argtypes = {g_builtins->type_char}; rettype = g_builtins->type_char; }
  else if ("SetChar" == membername)    { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_CHAR; argtypes = {g_builtins->type_char}; }
  else if ("IsWChar" == membername)    { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_WCHAR; rettype = g_builtins->type_bool; }
  else if ("AsWChar" == membername)    { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_WCHAR; argtypes = {g_builtins->type_wchar}; rettype = g_builtins->type_wchar; }
  else if ("SetWChar" == membername)   { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_WCHAR; argtypes = {g_builtins->type_wchar}; }
  else if ("IsBool" == membername)     { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_BOOL; rettype = g_builtins->type_bool; }
  else if ("AsBool" == membername)     { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_BOOL; argtypes = {g_builtins->type_bool}; rettype = g_builtins->type_bool; }
  else if ("SetBool" == membername)    { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_BOOL; argtypes = {g_builtins->type_bool}; }
  else if ("IsPointer" == membername)  { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_POINTER; rettype = g_builtins->type_bool; }
  else if ("AsPointer" == membername)  { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_POINTER; argtypes = {g_builtins->type_pointer}; rettype = g_builtins->type_pointer; }
  else if ("SetPointer" == membername) { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_POINTER; argtypes = {g_builtins->type_pointer}; }
  else if ("IsFloat" == membername)    { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_FLOAT; rettype = g_builtins->type_bool; }
  else if ("IsFloat32" == membername)  { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_FLOAT32; rettype = g_builtins->type_bool; }
  else if ("IsFloat64" == membername)  { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_FLOAT64; rettype = g_builtins->type_bool; }
  else if ("AsFloat" == membername)    { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_FLOAT; argtypes = {g_builtins->type_float}; rettype = g_builtins->type_float; }
  else if ("AsFloat32" == membername)  { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_FLOAT32; argtypes = {g_builtins->type_float32}; rettype = g_builtins->type_float32; }
  else if ("AsFloat64" == membername)  { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_FLOAT64; argtypes = {g_builtins->type_float64}; rettype = g_builtins->type_float64; }
  else if ("SetFloat" == membername)   { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_FLOAT; argtypes = {g_builtins->type_float}; }
  else if ("SetFloat32" == membername) { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_FLOAT32; argtypes = {g_builtins->type_float32}; }
  else if ("SetFloat64" == membername) { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_FLOAT64; argtypes = {g_builtins->type_float64}; }
  else if ("IsText" == membername)     { if (!check_count(0, 0)) return free_and_fail(); method = AVM_IS_TEXT; rettype = g_builtins->type_bool; }
  else if ("AsText" == membername)     { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_TEXT; text_arg_index = 0; rettype = g_builtins->type_strslice; }
  else if ("AsStrSlice" == membername)  { if (!check_count(1, 1)) return free_and_fail(); method = AVM_AS_TEXT; text_arg_index = 0; rettype = g_builtins->type_strslice; }
  else if ("SetText" == membername)    { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_TEXT; text_arg_index = 0; }
  else if ("SetEmbStr" == membername) { if (!check_count(1, 1)) return free_and_fail(); method = AVM_SET_EMBSTR; text_arg_index = 0; }
  else if ("IsStr" == membername)      { if (!check_count(0, 0) || !RequireDynStrings()) return free_and_fail(); method = AVM_IS_STR; rettype = g_builtins->type_bool; }
  else if ("AsStr" == membername)      { if (!check_count(1, 1) || !RequireDynStrings()) return free_and_fail(); method = AVM_AS_STR; text_arg_index = 0; rettype = g_builtins->type_str; }
  else if ("SetStr" == membername)     { if (!check_count(1, 1) || !RequireDynStrings()) return free_and_fail(); method = AVM_SET_STR; text_arg_index = 0; }
  else
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, receiver->ptype->name);
    return free_and_fail();
  }

  if (!EnsureAnyValueRtlUse())
  {
    return free_and_fail();
  }
  if (text_arg_index != rawargs.size() && !EnsureStrFuncRtlUse())
  {
    return free_and_fail();
  }

  auto * callexpr = new OAnyValueMethodCallExpr(receiver, method, rettype);
  for (size_t i = 0; i < rawargs.size(); ++i)
  {
    OExpr * argexpr = rawargs[i].TakeExpr();
    if (i < argtypes.size())
    {
      if (AVM_SET_WCHAR == method && argexpr->ResolvedType() == g_builtins->type_char16)
      {
        argexpr = new OExprTypeConv(g_builtins->type_wchar, argexpr);
      }
      if (!ConvertExprToType(argtypes[i], &argexpr, EXPCF_GENERATE_ERRORS | EXPCF_ALLOW_LAZY_EMBSTR))
      {
        delete argexpr;
        delete callexpr;
        return nullptr;
      }
    }
    if ((i == text_arg_index) && !IsTextSourceType(argexpr->ResolvedType()))
    {
      ErrorTxt(DQERR_TYPEMISM, "anyvalue text method source must be char, str, rostr, strslice, embstr, or ^char");
      delete argexpr;
      delete callexpr;
      return nullptr;
    }
    callexpr->args.push_back(argexpr);
  }
  return callexpr;
}

void ODqCompParserExpr::HandleUnknownMemberError(
    OExpr *& result, const string & membername, const string & typename_str)
{
  Error(DQERR_MEMBER_UNKNOWN, membername, typename_str);
  if (scf->CheckSymbol("("))
  {
    vector<TRawCallArg> rawargs;
    ParseRawCallArguments(membername, rawargs);
    delete result;
    result = new OInvalidCallExpr();
  }
}

ODqCompParserExpr::EPostfixResult ODqCompParserExpr::ParsePostfixIndexOrSlice(
    OExpr *& result, OLValueExpr * lval, ETypeKind tk)
{
  auto * property_expr = dynamic_cast<OPropertyExpr *>(result);
  if (property_expr && property_expr->property->IsIndexed() && property_expr->indices.empty()
      && scf->CheckSymbol("["))
  {
    if (!ParsePropertyIndices(property_expr))
    {
      return EPostfixResult::Stop;
    }
    CheckPropertyReadable(property_expr);
    return EPostfixResult::Continue;
  }

  OType * resolved_result_type = result->ResolvedType();
  auto * result_object_type = dynamic_cast<OTypeObject *>(resolved_result_type);
  if (result_object_type && scf->CheckSymbol("["))
  {
    OCompoundType * decl_type = nullptr;
    OValSymProperty * default_property = result_object_type->FindDefaultProperty(&decl_type);
    if (!default_property || !ObjectMemberAccessAllowed(decl_type, default_property))
    {
      Error(DQERR_MEMBER_UNKNOWN, "default property", result_object_type->name);
      return EPostfixResult::Stop;
    }
    auto * default_expr = new OPropertyExpr(result, default_property);
    result = default_expr;
    if (!ParsePropertyIndices(default_expr))
    {
      return EPostfixResult::Stop;
    }
    CheckPropertyReadable(default_expr);
    return EPostfixResult::Continue;
  }

  // Once read, a property's value uses the same brackets as other containers.
  if (property_expr) tk = resolved_result_type->kind;
  if (lval
      && (TK_ARRAY == tk or TK_ARRAY_SLICE == tk or TK_DYN_ARRAY == tk or TK_EMBSTR == tk
          or TK_DYNSTR == tk or TK_STRSLICE == tk || TK_ROSTR == tk)
      && scf->CheckSymbol("["))
  {
    if (TK_DYN_ARRAY == tk && !EnsureDynArrayRtlUse())
    {
      delete result;
      result = nullptr;
      return EPostfixResult::Stop;
    }
    if (lval->ResolvedType()->IsString() && !EnsureStrFuncRtlUse())
    {
      delete result;
      result = nullptr;
      return EPostfixResult::Stop;
    }
    if (property_expr)
    {
      if (supress_varinit_check && !unevaluated_operand && !property_expr->property->read_accessor)
      {
        Error(DQERR_PROPERTY_WRITE_ONLY, property_expr->property->name);
      }
      auto * view = new OPropertyViewExpr(property_expr);
      if (!unevaluated_operand && !view->PrepareTemporary(curblock && curvsfunc ? curvsfunc->body : nullptr))
      {
        Error(DQERR_NOT_SUPPORTED, "indexing or slicing a managed temporary outside a function");
      }
      result = lval = view;
    }
    OExpr * indexexpr = nullptr;
    OExpr * endexpr = nullptr;
    bool has_first_expr = false;
    bool inclusive_slice = false;
    int64_t prev_context_len = array_index_context_len;
    OLValueExpr * prev_context_lval = array_index_context_lval;
    bool prev_context_wchar = array_index_context_wchar;
    if (TK_ARRAY == tk)
    {
      array_index_context_len = static_cast<OTypeArray *>(lval->ptype->ResolveAlias())->arraylength;
      array_index_context_lval = nullptr;
    }
    else
    {
      array_index_context_len = -1;
      array_index_context_lval = lval;
    }
    array_index_context_wchar = false;
    scf->SkipWhite();
    if (!scf->CheckSymbol(":", false))
    {
      indexexpr = ParseExpression();
      has_first_expr = true;
    }
    scf->SkipWhite();
    if (scf->CheckSymbol(":"))
    {
      if ((TK_ARRAY == tk || TK_ARRAY_SLICE == tk) && !OTypeArraySlice::EnsureRuntimeUse())
      {
        delete result;
        OExpr::DeleteTree(indexexpr);
        result = nullptr;
        return EPostfixResult::Stop;
      }
      inclusive_slice = scf->CheckSymbol(":");
      scf->SkipWhite();
      if (!scf->CheckSymbol("]", false))
      {
        endexpr = ParseExpression();
      }
      scf->SkipWhite();
      if (not scf->CheckSymbol("]"))
      {
        Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "slice");
      }
      array_index_context_len = prev_context_len;
      array_index_context_lval = prev_context_lval;
      array_index_context_wchar = prev_context_wchar;
      if (auto * array = dynamic_cast<OTypeArray *>(lval->ResolvedType()); array && array->embedded_objects)
      {
        Error(DQERR_NOT_SUPPORTED, "slicing an embedded object array");
        OExpr::DeleteTree(indexexpr);
        OExpr::DeleteTree(endexpr);
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }
      if (lval->ResolvedType()->IsString())
      {
        result = new OStringSliceExpr(lval, indexexpr, endexpr, inclusive_slice);
      }
      else
      {
        result = new OArraySliceExpr(lval, lval->ptype, indexexpr, endexpr, inclusive_slice);
      }
      return EPostfixResult::Continue;
    }
    if (!has_first_expr)
    {
      Error(DQERR_EXPR_EXPECTED);
      array_index_context_len = prev_context_len;
      array_index_context_lval = prev_context_lval;
      array_index_context_wchar = prev_context_wchar;
      return EPostfixResult::Stop;
    }
    if (not scf->CheckSymbol("]"))
    {
      Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "index");
    }
    array_index_context_len = prev_context_len;
    array_index_context_lval = prev_context_lval;
    array_index_context_wchar = prev_context_wchar;
    auto * index = new OLValueIndex(lval, lval->ptype, indexexpr);
    if (property_expr && (TK_DYNSTR == tk || TK_EMBSTR == tk))
    {
      result = new OIndexValueExpr(index);
    }
    else
    {
      result = index;
    }
    return EPostfixResult::Continue;
  }

  return EPostfixResult::NotMatched;
}

static bool IsStringUtilityMethodName(const string & name)
{
  return name == "Upper"
      || name == "Lower"
      || name == "ToInt"
      || name == "ToFloat"
      || name == "Trim"
      || name == "LTrim"
      || name == "RTrim"
      || name == "LPad"
      || name == "RPad"
      || name == "IndexOf"
      || name == "LastIndexOf"
      || name == "Contains"
      || name == "StartsWith"
      || name == "EndsWith";
}

ODqCompParserExpr::EPostfixResult ODqCompParserExpr::ParsePostfixDotMember(
    OExpr *& result, OLValueExpr * lval, ETypeKind tk)
{
  OType * resolved_result_type = result->ResolvedType();
  auto * result_object_type = dynamic_cast<OTypeObject *>(resolved_result_type);

  if (!lval && result_object_type && scf->CheckSymbol("."))
  {
    string membername;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(membername))
    {
      Error(DQERR_MEMBER_NAME_EXPECTED);
      return EPostfixResult::Stop;
    }
    OCompoundType * decl_type = result_object_type;
    OValSym * member = result_object_type->FindMemberSymbol(membername, &decl_type);
    auto * property = dynamic_cast<OValSymProperty *>(member);
    if (!property || !ObjectMemberAccessAllowed(decl_type, property))
    {
      Error(DQERR_MEMBER_UNKNOWN, membername, result_object_type->name);
      return EPostfixResult::Stop;
    }
    g_module->RecordReference(scf->prevpos, property);
    auto * property_expr = new OPropertyExpr(result, property);
    result = property_expr;
    if (!property->IsIndexed())
    {
      CheckPropertyReadable(property_expr);
    }
    return EPostfixResult::Continue;
  }

  if ((TK_ENUM == tk || IsCharacterType(resolved_result_type)) && scf->CheckSymbol("."))
  {
    string membername;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(membername))
    {
      Error(DQERR_MEMBER_NAME_EXPECTED);
      return EPostfixResult::Stop;
    }
    if ("ord" == membername)
    {
      if (IsCharacterType(resolved_result_type))
      {
        result = new OExprTypeConv(g_builtins->type_int, result);
      }
      else
      {
        result = new OEnumOrdExpr(result);
      }
      return EPostfixResult::Continue;
    }
    Error(DQERR_MEMBER_UNKNOWN, membername, result->ptype->name);
    return EPostfixResult::Stop;
  }

  if (!lval && TK_ARRAY_SLICE == tk && scf->CheckSymbol("."))
  {
    string membername;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(membername))
    {
      Error(DQERR_MEMBER_NAME_EXPECTED);
      return EPostfixResult::Stop;
    }
    result = ParseArrayIndexOfMethod(result, nullptr, membername);
    return result ? EPostfixResult::Continue : EPostfixResult::Stop;
  }

  if (!lval && IsStringFamilyTextType(result->ptype) && scf->CheckSymbol("."))
  {
    string membername;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(membername))
    {
      Error(DQERR_MEMBER_NAME_EXPECTED);
      return EPostfixResult::Stop;
    }
    if (IsStringUtilityMethodName(membername) || "ToWchars" == membername)
    {
      result = ParseStringMethod(result, nullptr, membername);
      return result ? EPostfixResult::Continue : EPostfixResult::Stop;
    }
    HandleUnknownMemberError(result, membername, result->ptype->name);
    return EPostfixResult::Stop;
  }

  if (lval && scf->CheckSymbol("."))
  {
    string membername;
    scf->SkipWhite();
    if (not scf->ReadIdentifier(membername))
    {
      Error(DQERR_MEMBER_NAME_EXPECTED);
      return EPostfixResult::Stop;
    }
    const OScPosition member_pos = scf->prevpos;

    if ("IndexOf" == membername && (TK_ARRAY == tk || TK_ARRAY_SLICE == tk || TK_DYN_ARRAY == tk))
    {
      result = ParseArrayIndexOfMethod(result, lval, membername);
      return result ? EPostfixResult::Continue : EPostfixResult::Stop;
    }

    if (TK_ARRAY == tk || TK_ARRAY_SLICE == tk || TK_DYN_ARRAY == tk)
    {
      if ("length" == membername)
      {
        if (TK_DYN_ARRAY == tk && !EnsureDynArrayRtlUse())
        {
          delete result;
          result = nullptr;
          return EPostfixResult::Stop;
        }
        result = new OArrayMetaFieldExpr(lval, lval->ptype, AMF_LENGTH);
        return EPostfixResult::Continue;
      }
      if ((TK_DYN_ARRAY == tk) && ("capacity" == membername))
      {
        if (!EnsureDynArrayRtlUse())
        {
          delete result;
          result = nullptr;
          return EPostfixResult::Stop;
        }
        result = new OArrayMetaFieldExpr(lval, lval->ptype, AMF_CAPACITY);
        return EPostfixResult::Continue;
      }
      if ((TK_DYN_ARRAY == tk) && ("refcount" == membername))
      {
        if (!EnsureDynArrayRtlUse())
        {
          delete result;
          result = nullptr;
          return EPostfixResult::Stop;
        }
        result = new OArrayMetaFieldExpr(lval, lval->ptype, AMF_REFCOUNT);
        return EPostfixResult::Continue;
      }
      if (TK_DYN_ARRAY == tk)
      {
        result = ParseDynArrayMethod(result, lval, membername);
        if (!result) return EPostfixResult::Stop;
        return EPostfixResult::Continue;
      }

      HandleUnknownMemberError(result, membername, lval->ptype->name);
      return EPostfixResult::Stop;
    }

    if (IsStringFamilyTextType(lval->ptype) && ("wclen" == membername || "wchar" == membername))
    {
      if (!EnsureStrFuncRtlUse())
      {
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }

      if ("wclen" == membername)
      {
        result = new OStringMetaFieldExpr(lval, SMF_WCLEN);
        return EPostfixResult::Continue;
      }
      if ("wchar" == membername)
      {
        scf->SkipWhite();
        if (!scf->CheckSymbol("["))
        {
          Error(DQERR_MEMBER_UNKNOWN, membername, lval->ptype->name);
          return EPostfixResult::Stop;
        }

        OExpr * indexexpr = nullptr;
        OExpr * endexpr = nullptr;
        bool has_first_expr = false;
        bool inclusive_slice = false;
        int64_t prev_context_len = array_index_context_len;
        OLValueExpr * prev_context_lval = array_index_context_lval;
        bool prev_context_wchar = array_index_context_wchar;
        array_index_context_len = -1;
        array_index_context_lval = lval;
        array_index_context_wchar = true;

        scf->SkipWhite();
        if (!scf->CheckSymbol(":", false))
        {
          indexexpr = ParseExpression();
          has_first_expr = true;
        }
        scf->SkipWhite();
        if (scf->CheckSymbol(":"))
        {
          inclusive_slice = scf->CheckSymbol(":");
          scf->SkipWhite();
          if (!scf->CheckSymbol("]", false))
          {
            endexpr = ParseExpression();
          }
          scf->SkipWhite();
          if (not scf->CheckSymbol("]"))
          {
            Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "wchar slice");
          }
          array_index_context_len = prev_context_len;
          array_index_context_lval = prev_context_lval;
          array_index_context_wchar = prev_context_wchar;
          result = new OStringWCharSliceExpr(lval, indexexpr, endexpr, inclusive_slice);
          return EPostfixResult::Continue;
        }
        if (!has_first_expr)
        {
          Error(DQERR_EXPR_EXPECTED);
          array_index_context_len = prev_context_len;
          array_index_context_lval = prev_context_lval;
          array_index_context_wchar = prev_context_wchar;
          return EPostfixResult::Stop;
        }
        if (not scf->CheckSymbol("]"))
        {
          Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "wchar index");
        }
        array_index_context_len = prev_context_len;
        array_index_context_lval = prev_context_lval;
        array_index_context_wchar = prev_context_wchar;
        result = new OStringWCharIndexExpr(lval, indexexpr);
        return EPostfixResult::Continue;
      }
    }

    if (TK_EMBSTR == tk)
    {
      if ("length" == membername)
      {
        result = new OEmbStrMetaFieldExpr(lval, ESMF_LENGTH);
        return EPostfixResult::Continue;
      }
      if ("maxlength" == membername)
      {
        result = new OEmbStrMetaFieldExpr(lval, ESMF_MAXLENGTH);
        return EPostfixResult::Continue;
      }
      if ("storage_size" == membername)
      {
        result = new OEmbStrMetaFieldExpr(lval, ESMF_STORAGE_SIZE);
        return EPostfixResult::Continue;
      }
      if ("pchar" == membername)
      {
        result = new OEmbStrMetaFieldExpr(lval, ESMF_PCHAR);
        return EPostfixResult::Continue;
      }
      if (IsStringUtilityMethodName(membername) || "ToWchars" == membername)
      {
        result = ParseStringMethod(result, lval, membername);
        if (!result) return EPostfixResult::Stop;
        return EPostfixResult::Continue;
      }
      result = ParseEmbStrMethod(result, lval, membername);
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }

    if (TK_DYNSTR == tk || TK_STRSLICE == tk || TK_ROSTR == tk)
    {
      if (!EnsureStrFuncRtlUse())
      {
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }

      if ("length" == membername)
      {
        result = new OStringMetaFieldExpr(lval, SMF_LENGTH);
        return EPostfixResult::Continue;
      }
      if ("pchar" == membername)
      {
        result = new OStringMetaFieldExpr(lval, SMF_PCHAR);
        return EPostfixResult::Continue;
      }
      if (TK_DYNSTR == tk && "capacity" == membername)
      {
        result = new OStringMetaFieldExpr(lval, SMF_CAPACITY);
        return EPostfixResult::Continue;
      }
      if (TK_DYNSTR == tk && "refcount" == membername)
      {
        result = new OStringMetaFieldExpr(lval, SMF_REFCOUNT);
        return EPostfixResult::Continue;
      }
      if (TK_DYNSTR == tk || "ToWchars" == membername || IsStringUtilityMethodName(membername))
      {
        result = ParseStringMethod(result, lval, membername);
        if (!result) return EPostfixResult::Stop;
        return EPostfixResult::Continue;
      }

      HandleUnknownMemberError(result, membername, lval->ptype->name);
      return EPostfixResult::Stop;
    }

    if (TK_VARARGS == tk)
    {
      bool readable = membername == "length";
      if (membername == "data" || membername == "desc")
      {
        OModulePath module;
        string error;
        readable = module.InitCurrent(g_opt.input_filename, error)
            && OModulePath::IsRtlPackageSubmodule(module.module_id, module.root_dir);
      }
      if (readable)
      {
        result = new OVarArgsFieldExpr(result, membername);
        return EPostfixResult::Continue;
      }
      HandleUnknownMemberError(result, membername, "varargs");
      delete result;
      result = nullptr;
      return EPostfixResult::Stop;
    }

    if (TK_ANYVALUE == tk)
    {
      result = ParseAnyValueMethod(result, lval, membername);
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }

    OLValueExpr * memberbase = nullptr;
    OCompoundType * ctype = nullptr;
    if (!ResolveCompoundMemberBase(lval, lval->ptype, memberbase, ctype))
    {
      OTypePointer * ptrtype = dynamic_cast<OTypePointer *>(lval->ResolvedType());
      if (ptrtype && ptrtype->IsOpaquePointer())
      {
        Error(DQERR_PTR_OPAQUE_USAGE, "member access");
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }
      else
      {
        Error(DQERR_TYPE_NO_MEMBERS);
      }
      return EPostfixResult::Stop;
    }

    OCompoundType * decl_type = ctype;
    OValSym * objsym = ctype->FindMemberSymbol(membername, &decl_type);
    g_module->RecordReference(member_pos, objsym);
    if (auto * property = dynamic_cast<OValSymProperty *>(objsym))
    {
      if (!ObjectMemberAccessAllowed(decl_type, property))
      {
        Error(DQERR_MEMBER_UNKNOWN, membername, ctype->name);
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }
      auto * property_expr = new OPropertyExpr(memberbase, property);
      result = property_expr;
      if (!property->IsIndexed())
      {
        CheckPropertyReadable(property_expr);
      }
      return EPostfixResult::Continue;
    }
    if (auto * method = dynamic_cast<OValSymFunc *>(objsym))
    {
      if (!ObjectMemberAccessAllowed(decl_type, method))
      {
        Error(DQERR_MEMBER_UNKNOWN, membername, ctype->name);
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }
      if (!scf->CheckSymbol("("))
      {
        result = new OBoundMethodExpr(method, memberbase);
        return EPostfixResult::Continue;
      }

      OExpr * callexpr = ParseExprMethodCall(method, memberbase);
      result = callexpr;
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }
    if (auto * ovset = dynamic_cast<OValSymOverloadSet *>(objsym))
    {
      if (!ObjectMemberAccessAllowed(decl_type, ovset))
      {
        Error(DQERR_MEMBER_UNKNOWN, membername, ctype->name);
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }
      if (!scf->CheckSymbol("("))
      {
        result = new OBoundMethodOverloadExpr(ovset, memberbase);
        return EPostfixResult::Continue;
      }

      OExpr * callexpr = ParseExprMethodOverloadCall(ovset, memberbase);
      result = callexpr;
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }

    int midx = (objsym && decl_type) ? decl_type->FindMemberIndex(membername) : -1;
    if (midx < 0)
    {
      Error(DQERR_MEMBER_UNKNOWN, membername, ctype->name);
      return EPostfixResult::Stop;
    }
    if (!ObjectMemberAccessAllowed(decl_type, objsym))
    {
      Error(DQERR_MEMBER_UNKNOWN, membername, ctype->name);
      delete result;
      result = nullptr;
      return EPostfixResult::Stop;
    }
    auto * member_expr = new OLValueMember(memberbase, decl_type, midx, objsym);
    result = member_expr;
    CheckNoReadAccess(member_expr, objsym, scpos_statement_start);
    return EPostfixResult::Continue;
  }

  return EPostfixResult::NotMatched;
}

ODqCompParserExpr::EPostfixResult ODqCompParserExpr::ParsePostfixCall(
    OExpr *& result, OLValueExpr * lval, ETypeKind tk)
{
  // Function call: f(args)
  OLValueVar * varref = dynamic_cast<OLValueVar *>(lval);
  if (varref)
  {
    if (dynamic_cast<OValSymOverloadSet *>(varref->pvalsym) && scf->CheckSymbol("("))
    {
      OExpr * callexpr = ParseExprOverloadCall(static_cast<OValSymOverloadSet *>(varref->pvalsym));
      delete result;
      result = callexpr;
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }

    OValSymFunc * vsfunc = dynamic_cast<OValSymFunc *>(varref->pvalsym);
    if (vsfunc && scf->CheckSymbol("("))
    {
      OExpr * callexpr = ParseExprFuncCall(vsfunc);
      delete result;
      result = callexpr;
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }
  }

  if (scf->CheckSymbol("(", false))
  {
    if (TK_FUNCREF == tk)
    {
      scf->CheckSymbol("(");
      OTypeFuncRef * calltype = static_cast<OTypeFuncRef *>(result->ResolvedType());
      OExpr * callexpr = ParseExprIndirectCall(result, calltype);
      result = callexpr;
      if (!result) return EPostfixResult::Stop;
      return EPostfixResult::Continue;
    }

    Error(DQERR_EXPR_NOT_CALLABLE, result->ptype->name);
    delete result;
    result = nullptr;
    return EPostfixResult::Stop;
  }

  return EPostfixResult::NotMatched;
}

ODqCompParserExpr::EPostfixResult ODqCompParserExpr::ParsePostfixPointerOps(
    OExpr *& result, ETypeKind tk, bool crossed_line)
{
  // pointer operations — apply to any expression (not just lvalue)
  if (TK_POINTER == tk)
  {
    OTypePointer * ptrtype = static_cast<OTypePointer *>(result->ResolvedType());
    if (scf->CheckSymbol("[")) // p[i]: pointer indexing, no dereference
    {
      if (!ptrtype->IsTypedPointer())
      {
        Error(DQERR_PTR_OPAQUE_USAGE, "pointer indexing");
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }

      OExpr * indexexpr = ParseExpression();
      scf->SkipWhite();
      if (not scf->CheckSymbol("]"))
      {
        Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "pointer index");
      }
      result = new OPointerIndexExpr(result, indexexpr);
      return EPostfixResult::Continue;
    }

    if (!crossed_line && scf->CheckSymbol("^")) // p^: dereference -> lvalue
    {
      if (!ptrtype->IsTypedPointer())
      {
        Error(DQERR_PTR_OPAQUE_USAGE, "dereference");
        delete result;
        result = nullptr;
        return EPostfixResult::Stop;
      }
      result = new OLValueDeref(result);
      return EPostfixResult::Continue;
    }
  }

  return EPostfixResult::NotMatched;
}

OExpr * ODqCompParserExpr::ParsePostfix(OExpr * base)
{
  OExpr * result = base;
  if (!result) return nullptr;

  while (true)
  {
    int previous_token_line = scf->last_token_end_line;
    scf->SkipWhite(true);
    bool crossed_line = scf->curline > previous_token_line;

    if (!result->ptype)
    {
      break;  // void function call: no postfix operations are possible
    }

    ETypeKind      tk   = result->ptype->kind;
    OLValueExpr *  lval = dynamic_cast<OLValueExpr *>(result);

    if (auto * varref = dynamic_cast<OLValueVar *>(lval))
    {
      if (auto * vscexpr = dynamic_cast<OValSymConstExpr *>(varref->pvalsym))
      {
        if (!scf->CheckSymbol("("))
        {
          Error(DQERR_MISSING_OPEN_PAREN_AFTER, vscexpr->name);
          delete result;
          return nullptr;
        }
        OExpr * expanded = ParseExprConstExprCall(vscexpr);
        delete result;
        result = expanded;
        if (!result) return nullptr;
        continue;
      }
    }

    EPostfixResult status = ParsePostfixIndexOrSlice(result, lval, tk);
    if (EPostfixResult::Continue == status) continue;
    if (EPostfixResult::Stop == status) return result;

    status = ParsePostfixDotMember(result, lval, tk);
    if (EPostfixResult::Continue == status) continue;
    if (EPostfixResult::Stop == status) return result;

    status = ParsePostfixCall(result, lval, tk);
    if (EPostfixResult::Continue == status) continue;
    if (EPostfixResult::Stop == status) return result;

    status = ParsePostfixPointerOps(result, tk, crossed_line);
    if (EPostfixResult::Continue == status) continue;
    if (EPostfixResult::Stop == status) return result;

    break;
  }

  return result;
}

bool ODqCompParserExpr::ParsePropertyIndices(OPropertyExpr * property_expr)
{
  OValSymProperty * property = property_expr ? property_expr->property : nullptr;
  if (!property)
  {
    return false;
  }

  size_t index_no = 0;
  while (!scf->Eof())
  {
    OExpr * index_expr = ParseExpression();
    if (!index_expr)
    {
      return false;
    }
    if (index_no >= property->indices.size())
    {
      Error(DQERR_FUNC_ARGS_TOO_MANY, property->name, to_string(property->indices.size()));
      OExpr::DeleteTree(index_expr);
      return false;
    }
    if (!CheckAssignType(property->indices[index_no].ptype, &index_expr, "Property index"))
    {
      OExpr::DeleteTree(index_expr);
      return false;
    }
    property_expr->indices.push_back(index_expr);
    ++index_no;

    scf->SkipWhite();
    if (scf->CheckSymbol("]"))
    {
      break;
    }
    if (!scf->CheckSymbol(","))
    {
      Error(DQERR_MISSING_CLOSE_BRACKET_AFTER, "property index");
      return false;
    }
  }

  if (index_no < property->indices.size())
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, to_string(index_no), property->name,
          to_string(property->indices.size()));
    return false;
  }
  return true;
}

void ODqCompParserExpr::CheckPropertyReadable(OPropertyExpr * property_expr)
{
  if (property_expr && property_expr->property && !property_expr->property->read_accessor
      && !supress_varinit_check && !unevaluated_operand)
  {
    Error(DQERR_PROPERTY_WRITE_ONLY, property_expr->property->name);
  }
}

OExpr * ODqCompParserExpr::ParseExprPrimary()
{
  OExpr * result = nullptr;

  scf->SkipWhite();

  if (*scf->curp == '^'
      || *scf->curp == '['
      || ((*scf->curp >= 'A' && *scf->curp <= 'Z')
          || (*scf->curp >= 'a' && *scf->curp <= 'z')
          || (*scf->curp == '_')))
  {
    bool attempted_cast = false;
    // A value can share a type name. Discard bindings from failed cast lookahead.
    const size_t saved_types = g_module->type_references.size();
    result = ParseExplicitCastExpr(&attempted_cast);
    if (!attempted_cast) g_module->type_references.resize(saved_types);
    if (result)
    {
      return result;
    }
    if (attempted_cast)
    {
      return nullptr;
    }
  }

  if (scf->CheckSymbol("("))
  {
    result = ParseExpression();
    scf->SkipWhite();
    if (!scf->CheckSymbol(")"))
    {
      Error(DQERR_MISSING_CLOSE_PAREN);
    }
    return result;
  }

  if (scf->CheckSymbol("["))
  {
    return ParseArrayLit();
  }

  if (scf->CheckSymbol("{"))
  {
    return ParseStructLit();
  }

  if (scf->CheckSymbol("$"))
  {
    string ctxname;
    if (!scf->ReadIdentifier(ctxname))
    {
      Error(DQERR_ID_EXP_AFTER, "$");
      return nullptr;
    }
    if (array_index_context_len < 0 && !array_index_context_lval)
    {
      Error(DQERR_VS_UNKNOWN, "$" + ctxname);
      return nullptr;
    }
    if (array_index_context_lval)
    {
      OLValueExpr * ctx_lval = array_index_context_lval->Clone();
      if (!ctx_lval)
      {
        Error(DQERR_NOT_SUPPORTED, "$" + ctxname + " for this array expression");
        return nullptr;
      }
      OType * ctx_type = ctx_lval->ptype ? ctx_lval->ptype->ResolveAlias() : nullptr;
      OExpr * lenexpr;
      if (array_index_context_wchar || (ctx_type && dynamic_cast<OTypeString *>(ctx_type)))
      {
        lenexpr = new OStringMetaFieldExpr(ctx_lval, array_index_context_wchar ? SMF_WCLEN : SMF_LENGTH);
      }
      else if (ctx_type && TK_EMBSTR == ctx_type->kind)
      {
        lenexpr = new OEmbStrMetaFieldExpr(ctx_lval, ESMF_LENGTH);
      }
      else
      {
        lenexpr = new OArrayMetaFieldExpr(ctx_lval, ctx_lval->ptype, AMF_LENGTH);
      }
      if ("end" == ctxname)
      {
        return lenexpr;
      }
      if ("last" == ctxname)
      {
        return CreateBinExpr(BINOP_SUB, lenexpr, new OIntLit(1));
      }
      delete lenexpr;
      Error(DQERR_VS_UNKNOWN, "$" + ctxname);
      return nullptr;
    }
    if ("end" == ctxname)
    {
      return new OIntLit(array_index_context_len);
    }
    if ("last" == ctxname)
    {
      return array_index_context_len > 0
          ? new OIntLit(array_index_context_len - 1)
          : new OIntLit(-1, g_builtins->type_int);
    }
    Error(DQERR_VS_UNKNOWN, "$" + ctxname);
    return nullptr;
  }

  if (scf->CheckSymbol("0x"))  // hex number ?
  {
    uint64_t  hexval;
    if (scf->ReadHex64Value(hexval))
    {
      result = new OIntLit(int64_t(hexval));
    }
    else
    {
      ErrorTxt(DQERR_LIT_HEXNUM, "hexadecimal numbers expected after \"0x\"");
    }
    return result;
  }

  if (scf->IsNumChar())  // '0' .. '9' ?
  {
    int64_t  intval;
    if (scf->ReadInt64Value(intval))
    {
      // check for floating point: 0.123, 2.1e-5, 1.234E6, 0.
      char c = *scf->curp;
      if (('.' == c) or ('e' == c) or ('E' == c)) // convert to floating point
      {
        double fpval = double(uint64_t(intval));
        if (not scf->ReadFloatFracExp(fpval))
        {
          Error(DQERR_LIT_FLOAT);
        }
        result = new OFloatLit(fpval);
      }
      else
      {
        result = new OIntLit(intval);
      }
    }
    else  // impossible case
    {
      Error(DQERR_LIT_INT);
    }
    return result;
  }

  // String literal: "..." or '...'
  if (*scf->curp == '"' or *scf->curp == '\'')
  {
    char quotech = *scf->curp;
    string strval;
    if (ParseStringLiteral(strval))
    {
      int64_t char_value = 0;
      if (('\'' == quotech) && DecodeSingleUtf8Scalar(strval, char_value))
      {
        return new OIntLit(char_value, g_builtins->type_wchar);
      }
      return new OEmbStrLit(strval);
    }
    else
    {
      return nullptr;
    }
  }

  if (scf->CheckSymbol("true"))
  {
    result = new OBoolLit(true);
    return result;
  }

  if (scf->CheckSymbol("false"))
  {
    result = new OBoolLit(false);
    return result;
  }

  if (scf->CheckSymbol("nil"))
  {
    result = new ONullLit();
    return result;
  }

  if (scf->CheckSymbol("@"))
  {
    OScPosition scpos_ns = scf->prevpos;
    OValSym * vs = ResolveNamespaceValSym();
    if (!vs)
    {
      return nullptr;
    }

    result = CreateVarExpr(vs);
    CheckNoReadAccess(static_cast<OLValueVar *>(result), vs, scpos_statement_start);
    if (!unevaluated_operand && vs->kind != VSK_FUNCTION && !vs->initialized)
    {
      if (vs->IsRefLike() && (FPM_REFOUT == vs->param_mode))
      {
        if (supress_varinit_check)
        {
          AddSuppressedVarInitDiag(static_cast<OLValueVar *>(result), vs, scpos_ns);
        }
        else
        {
          Error(DQERR_REFOUT_READ_BEFORE_WRITE, vs->name, &scpos_ns);
        }
      }
      else
      {
        VarInitError(static_cast<OLValueVar *>(result), vs, scpos_ns);
      }
    }
    return result;
  }

  // identifier

  OScPosition scpos_sid;
  scf->SaveCurPos(scpos_sid);

  string  sid;
  if (!scf->ReadIdentifier(sid))
  {
    if (!scf->Eof())
    {
      // Report the offending character even after whitespace look-ahead crossed a line.
      Error(DQERR_EXPR_UNEXPECTED_CHAR, string(1, *scf->curp), &scpos_sid);
      ++scf->curp;
    }
    else
    {
      Error(DQERR_EXPR_EXPECTED);
    }
    return result;
  }

  if ("DQ" == sid) return ParseDqProperty(scpos_sid);

  if (ParseBuiltinCall(sid, result))
  {
    g_module->RecordIntrinsicCall(scpos_sid, sid);
    return result;
  }

  if ("new" == sid)
  {
    return ParseNewExpr();
  }

  if ("inherited" == sid)
  {
    return ParseInheritedExpr();
  }

  // Value-Symbol lookup

  OScope *             found_scope = nullptr;
  SScopeLookupOptions  lookup_options;
  bool                 object_method_scope = (curvsfunc && curvsfunc->owner_compound_type && curvsfunc->receiver_arg);

  if (object_method_scope)
  {
    OScope * stop_scope = curvsfunc->parent_function ? curvsfunc->parent_function->body->scope : curvsfunc->body->scope;
    lookup_options.fallback_stop_scope = stop_scope;
    lookup_options.use_method_fallback_scopes = true;
  }

  OValSym * vs = curscope->FindValSymEx(sid, &found_scope, true, lookup_options);
  if (!vs)
  {
    OType * named_type = cur_mod_scope->FindType(sid);
    auto * enum_type = dynamic_cast<OTypeEnum *>(named_type ? named_type->ResolveAlias() : nullptr);
    if (enum_type)
    {
      scf->SkipWhite();
      if (scf->CheckSymbol(".", false))
      {
        g_module->RecordReference(scpos_sid, named_type);
        return ParseEnumTypeExpr(enum_type);
      }
    }

    if (object_method_scope)  // searching for inherited members
    {
      OCompoundType * decl_type = nullptr;
      OCompoundType * owner_type = curvsfunc->owner_compound_type;
      OValSym * member = owner_type->FindMemberSymbol(sid, &decl_type);
      if (member)
      {
        if (!ObjectMemberAccessAllowed(decl_type, member))
        {
          Error(DQERR_MEMBER_UNKNOWN, sid, owner_type->name);
          return result;
        }
        if (VSK_FUNCTION == member->kind)
        {
          return CreateVarExpr(member);
        }

        int midx = decl_type->FindMemberIndex(sid);
        if (midx >= 0)
        {
          g_module->RecordReference(scpos_sid, member);
          auto * member_expr = new OLValueMember(CreateVarExpr(curvsfunc->receiver_arg), decl_type, midx, member);
          CheckNoReadAccess(member_expr, member, scpos_statement_start);
          return member_expr;
        }
      }
    }

    // Handle object type names: "var ot : type of OSomeBase = OSomething", here the last OSomething lands here
    if (auto * object_type = dynamic_cast<OTypeObject *>(named_type ? named_type->ResolveAlias() : nullptr))
    {
      return new OObjectTypeLiteralExpr(object_type);
    }

    if (IsKnownEnumItem(sid))
    {
      auto * unresolved = new OUnresolvedEnumItemExpr(sid);
      unresolved->position = scpos_sid;
      return unresolved;
    }

    if (object_method_scope)  // generate a user-friendly error message when the symbol is present outside the object scope
    {
      auto nsit = g_namespaces.find(".");
      OScope * root_scope = (g_namespaces.end() != nsit ? nsit->second : nullptr);
      OScope * root_found_scope = nullptr;
      if (root_scope && root_scope->FindValSym(sid, &root_found_scope, true))
      {
        Error(DQERR_OBJ_VS_IN_MODULE_NS, sid, FormatModuleRootValSymAccess(sid, root_found_scope));

        //ErrorTxt(DQERR_VS_UNKNOWN,
        //         format("Unknown symbol \"{}\" in object method scope; module-root symbol exists, use \"@.{}\" to access it",
        //                sid, sid));
        return result;
      }
    }
    Error(DQERR_VS_UNKNOWN, sid);
    return result;
  }

  result = CreateImplicitObjectMemberExpr(sid, vs, found_scope);
  g_module->RecordReference(scpos_sid, vs);
  if (!result)
  {
    result = CreateVarExpr(vs);
  }
  if (auto * lvalue = dynamic_cast<OLValueExpr *>(result))
  {
    CheckNoReadAccess(lvalue, vs, scpos_statement_start);
  }
  if (auto * property_expr = dynamic_cast<OPropertyExpr *>(result);
      property_expr && !property_expr->property->IsIndexed())
  {
    CheckPropertyReadable(property_expr);
  }
  if (!unevaluated_operand && vs->kind != VSK_FUNCTION && !vs->initialized)
  {
    if (vs->IsRefLike() && (FPM_REFOUT == vs->param_mode))
    {
      if (supress_varinit_check)
      {
        AddSuppressedVarInitDiag(static_cast<OLValueVar *>(result), vs, scpos_sid);
      }
      else
      {
        Error(DQERR_REFOUT_READ_BEFORE_WRITE, vs->name, &scpos_sid);
      }
    }
    else
    {
      VarInitError(static_cast<OLValueVar *>(result), vs, scpos_sid);
    }
  }

  return result;
}

bool ODqCompParserExpr::IsKnownEnumItem(const string & item_name)
{
  for (OScope * scope = curscope; scope; scope = scope->parent_scope)
  {
    for (const auto & [name, type] : scope->typesyms)
    {
      (void)name;
      auto * enum_type = dynamic_cast<OTypeEnum *>(type ? type->ResolveAlias() : nullptr);
      if (enum_type && enum_type->FindItem(item_name))
      {
        return true;
      }
    }
  }
  return false;
}

OExpr * ODqCompParserExpr::ParseEnumTypeExpr(OTypeEnum * enum_type)
{
  scf->CheckSymbol(".");
  string member_name;
  if (!scf->ReadIdentifier(member_name))
  {
    Error(DQERR_MEMBER_NAME_EXPECTED);
    return nullptr;
  }
  if (const SEnumItem * item = enum_type->FindItem(member_name))
  {
    g_module->RecordReference(scf->prevpos, *enum_type, *item);
    return new OEnumValueExpr(enum_type, item->value);
  }

  EEnumFromOrdKind kind;
  if ("FromOrd" == member_name) kind = EFOK_THROW;
  else if ("TryFromOrd" == member_name) kind = EFOK_TRY;
  else
  {
    Error(DQERR_MEMBER_UNKNOWN, member_name, enum_type->name);
    return nullptr;
  }

  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_FUNC_CALL_PARENTH, member_name);
    return nullptr;
  }
  vector<TRawCallArg> rawargs;
  if (!ParseRawCallArguments(member_name, rawargs))
  {
    return nullptr;
  }

  size_t expected_min = (EFOK_TRY == kind ? 2 : 1);
  size_t expected_max = (EFOK_TRY == kind ? 2 : 2);
  if (rawargs.size() < expected_min)
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, to_string(rawargs.size()), member_name, to_string(expected_min));
    return nullptr;
  }
  if (rawargs.size() > expected_max)
  {
    Error(DQERR_FUNC_ARGS_TOO_MANY, member_name, to_string(expected_max));
    return nullptr;
  }

  OExpr * value_expr = rawargs[0].TakeExpr();
  if (!value_expr->ResolvedType() || TK_INT != value_expr->ResolvedType()->kind)
  {
    Error(DQERR_TYPEMISM_STMT_ASSIGN, "Assignment", "int", value_expr->ptype ? value_expr->ptype->name : "?");
    OExpr::DeleteTree(value_expr);
    return nullptr;
  }

  if (EFOK_THROW == kind && rawargs.size() == 2)
  {
    kind = EFOK_DEFAULT;
  }
  auto * result = new OEnumFromOrdExpr(kind, enum_type, value_expr);

  if (EFOK_DEFAULT == kind)
  {
    OExpr * default_expr = rawargs[1].TakeExpr();
    if (!ConvertExprToType(enum_type, &default_expr, EXPCF_GENERATE_ERRORS))
    {
      OExpr::DeleteTree(default_expr);
      delete result;
      return nullptr;
    }
    result->default_expr = default_expr;
  }
  else if (EFOK_TRY == kind)
  {
    if (rawargs[1].FindDiag(SLEDK_VAR_INIT))
    {
      EmitStoredLeftExprDiags(rawargs[1].diags, SLEDK_VAR_INIT);
      delete result;
      return nullptr;
    }
    OExpr * output = rawargs[1].TakeExpr();
    auto * output_lval = dynamic_cast<OLValueExpr *>(output);
    if (!output_lval || output->ResolvedType() != enum_type)
    {
      ErrorTxt(DQERR_FUNC_ARG_REF_TYPE,
          format("Reference argument 2 type mismatch for function \"TryFromOrd\": expected \"{}\"", enum_type->name));
      OExpr::DeleteTree(output);
      delete result;
      return nullptr;
    }
    result->output_expr = output_lval;
  }
  else if (!EnsureEnumRtlUse())
  {
    delete result;
    return nullptr;
  }

  return result;
}

OValSym * ODqCompParserExpr::ResolveNamespaceValSym()
{
  string nsname;
  string symname;

  if (scf->CheckSymbol(".."))
  {
    nsname = "..";
  }
  else if (scf->CheckSymbol("."))
  {
    nsname = ".";
  }
  else if (!scf->ReadIdentifier(nsname))
  {
    Error(DQERR_NS_NAME_EXPECTED);
    return nullptr;
  }

  if (("." != nsname) && (".." != nsname) && !scf->CheckSymbol("."))
  {
    Error(DQERR_DOT_MISSING_AFTER_NS_NAME);
    return nullptr;
  }

  if (!scf->ReadIdentifier(symname))
  {
    Error(DQERR_ID_EXP_AFTER, "@"+nsname);
    return nullptr;
  }

  auto it = g_namespaces.find(nsname);
  if (it == g_namespaces.end())
  {
    Error(DQERR_NS_UNKNOWN, "@"+nsname);
    return nullptr;
  }

  OValSym * vs = it->second->FindValSym(symname, nullptr, true);
  if (!vs)
  {
    Error(DQERR_VS_UNKNOWN_IN_NAMESPACE, symname, "@"+nsname);
    return nullptr;
  }

  g_module->RecordReference(scf->prevpos, vs);
  return vs;
}

OExpr * ODqCompParserExpr::ParseArrayLit()
{
  // "[" is already consumed
  vector<OExpr *> elems;

  while (not scf->Eof())
  {
    scf->SkipWhite();
    if (scf->CheckSymbol("]"))
    {
      break;
    }

    if (elems.size() > 0)
    {
      if (not scf->CheckSymbol(","))
      {
        Error(DQERR_MISSING_COMMA_IN, "array literal");
      }
    }

    OExpr * val = ParseExpression();
    if (val)
    {
      elems.push_back(val);
    }
    else
    {
      for (OExpr * e : elems) delete e;
      return nullptr;
    }
  }

  for (OExpr * elem : elems)
  {
    if (elem->ptype && TK_VARARGS == elem->ptype->kind)
    {
      ErrorTxt(DQERR_TYPEMISM, "unsupported array or varargs element of type varargs; forward the parameter directly");
      for (OExpr * e : elems) delete e;
      return nullptr;
    }
  }
  return new OArrayLit(elems);
}

OExpr * ODqCompParserExpr::ParseStructLit()
{
  // "{" is already consumed.
  vector<OStructLitEntry> entries;
  bool fill_missing = false;

  while (!scf->Eof())
  {
    scf->SkipWhite();
    if (scf->CheckSymbol("}"))
    {
      return new OStructLit(std::move(entries), fill_missing);
    }
    if (!entries.empty() || fill_missing)
    {
      if (!scf->CheckSymbol(","))
      {
        Error(DQERR_STRUCT_INIT_COMMA);
        break;
      }
      scf->SkipWhite();
      if (scf->CheckSymbol("}"))
      {
        Error(DQERR_STRUCT_INIT_TRAILING_COMMA);
        break;
      }
    }

    if (scf->CheckSymbol("?"))
    {
      if (fill_missing)
      {
        Error(DQERR_STRUCT_INIT_FILL_REPEATED);
        break;
      }
      fill_missing = true;
      scf->SkipWhite();
      if (!scf->CheckSymbol("}"))
      {
        if (scf->CheckSymbol(","))
        {
          scf->SkipWhite();
          if (scf->CheckSymbol("?"))
          {
            Error(DQERR_STRUCT_INIT_FILL_REPEATED);
          }
          else
          {
            Error(DQERR_STRUCT_INIT_FILL_FINAL);
          }
        }
        else
        {
          Error(DQERR_STRUCT_INIT_FILL_FINAL);
        }
        break;
      }
      return new OStructLit(std::move(entries), true);
    }

    OStructLitEntry entry;
    vector<pair<string, OScPosition>> member_path;
    OScPosition entry_start;
    scf->SaveCurPos(entry_start);
    string possible_name;
    if (scf->ReadIdentifier(possible_name))
    {
      member_path.emplace_back(possible_name, scf->prevpos);
      scf->SkipWhite();
      while (scf->CheckSymbol("."))
      {
        scf->SkipWhite();
        if (!scf->ReadIdentifier(possible_name))
        {
          member_path.clear();
          break;
        }
        member_path.emplace_back(possible_name, scf->prevpos);
        scf->SkipWhite();
      }
      if (!member_path.empty() && scf->CheckSymbol(":"))
      {
        entry.name = member_path.front().first;
        entry.name_pos = entry_start;
      }
      else
      {
        member_path.clear();
        scf->SetCurPos(entry_start);
      }
    }

    entry.value = ParseExpression();
    if (!entry.value)
    {
      break;
    }
    // A dotted selection is a nested contextual literal: value.member: x
    // becomes value: {member: x}, sharing type checking and duplicate rules.
    for (size_t i = member_path.size(); i > 1; --i)
    {
      OStructLitEntry member;
      member.name = std::move(member_path[i - 1].first);
      member.name_pos = member_path[i - 1].second;
      member.value = entry.value;
      vector<OStructLitEntry> nested_entries;
      nested_entries.push_back(std::move(member));
      entry.value = new OStructLit(std::move(nested_entries), false);
    }
    entries.push_back(std::move(entry));
  }

  SkipToSymbol("}");
  for (OStructLitEntry & entry : entries)
  {
    OExpr::DeleteTree(entry.value);
  }
  return nullptr;
}

bool ODqCompParserExpr::ParseCallArguments(const string & callname, OTypeFunc * tfunc, vector<OExpr *> & rargs)
{
  vector<TRawCallArg> rawargs;
  if (!ParseRawCallArguments(callname, rawargs))
  {
    return false;
  }

  return BindCallArguments(callname, tfunc, rawargs, rargs);
}

bool ODqCompParserExpr::ParseRawCallArguments(const string & callname, vector<TRawCallArg> & rargs)
{
  // "(" was already consumed

  int pcnt = 0;
  while (true)
  {
    scf->SkipWhite();
    if (scf->CheckSymbol(")"))
    {
      break;
    }

    if ((pcnt > 0) and not scf->CheckSymbol(","))
    {
      Error(DQERR_FUNC_ARGS_LIST, "\",\" or \")\" is missing at function \"$1\"call arguments", callname);
      rargs.clear();
      return false;
    }

    TRawCallArg rawarg;
    scf->SaveCurPos(rawarg.scpos_start);

    size_t suppressed_start = suppressed_left_expr_diags.size();
    bool saved_suppress = supress_varinit_check;
    bool saved_access_suppress = suppress_access_read_check;
    supress_varinit_check = true;
    suppress_access_read_check = true;
    rawarg.expr = ParseExpression();
    supress_varinit_check = saved_suppress;
    suppress_access_read_check = saved_access_suppress;

    rawarg.diags.assign(suppressed_left_expr_diags.begin() + suppressed_start, suppressed_left_expr_diags.end());
    suppressed_left_expr_diags.resize(suppressed_start);

    if (!rawarg.expr)
    {
      rargs.clear();
      return false;
    }

    rargs.push_back(std::move(rawarg));
    ++pcnt;
  }

  return true;
}

void SEmbeddedObjectBinding::ApplyTo(OValSym * sym)
{
  auto * objsym = dynamic_cast<OVsObject *>(sym);
  if (!objsym)
  {
    throw logic_error(format("Embedded object \"{}\" was not created as OVsObject", sym ? sym->name : ""));
  }
  objsym->SetObjectStorage(OSK_OBJECT_FIXED);
  objsym->initializers = std::move(initializers);
  objsym->initialized = true;
}

bool SEmbeddedObjectBinding::ValidateConstructor(ODqCompAst * ast)
{
  for (auto & init : initializers)
  {
    if (!ast->CheckObjectCtorArgs(object_type, init.args, init.ctor)) return false;
  }
  return true;
}

bool ODqCompParserExpr::ParseEmbeddedObjectBinding(const string & name, SEmbeddedObjectBinding & binding)
{
  binding.ptype = ParseTypeSpec(true, false, true);
  if (!binding.ptype)
  {
    return false;
  }
  if (AsAutoFreeType(binding.ptype))
  {
    StatementError(DQERR_NOT_SUPPORTED, "autofree embedded object");
    return false;
  }

  auto * array_type = dynamic_cast<OTypeArray *>(binding.ptype->ResolveAlias());
  OType * element_type = array_type ? array_type->elemtype : binding.ptype;
  binding.object_type = dynamic_cast<OTypeObject *>(element_type->ResolveAlias());
  if (!binding.object_type)
  {
    StatementError(DQERR_TYPE_EXPECTED, "object", binding.ptype->name);
    return false;
  }
  if (binding.object_type->is_abstract)
  {
    StatementError(DQERR_NOT_SUPPORTED, format("constructing abstract object \"{}\"", binding.object_type->name));
    return false;
  }

  scf->SkipWhite(true);
  auto parse_entry = [&]()
  {
    vector<TRawCallArg> rawargs;
    if (!ParseRawCallArguments(name, rawargs)) return false;
    auto & init = binding.initializers.emplace_back();
    for (auto & arg : rawargs) init.args.push_back(arg.TakeExpr());
    return true;
  };

  size_t length = array_type ? array_type->arraylength : 0;
  if (array_type && scf->CheckSymbol("["))
  {
    scf->SkipWhite();
    while (!scf->CheckSymbol("]"))
    {
      if (!scf->CheckSymbol("("))
      {
        StatementError(DQERR_MISSING_OPEN_PAREN_FOR, "array element constructor");
        return false;
      }
      if (!parse_entry()) return false;
      scf->SkipWhite();
      if (scf->CheckSymbol("]")) break;
      if (!scf->CheckSymbol(","))
      {
        StatementError(DQERR_MISSING_COMMA_IN, "constructor list");
        return false;
      }
      scf->SkipWhite();
    }
    size_t entries = binding.initializers.size();
    if (!length) length = entries;
    if (entries > length)
    {
      StatementError(DQERR_ARR_SIZE_MISM, to_string(length), to_string(entries));
      return false;
    }
    if (entries < length) binding.initializers.emplace_back();
  }
  else if (scf->CheckSymbol("("))
  {
    if (!parse_entry()) return false;
  }
  else if (!scf->CheckSymbol(".."))
  {
    StatementError(DQERR_OBJ_CTOR_CALL_OR_DEFERRED);
    SkipToStatementEnd();
    return false;
  }

  if (array_type)
  {
    if (!length || length > numeric_limits<int32_t>::max())
    {
      StatementError(DQERR_ARRAY_SIZESPEC);
      return false;
    }
    binding.ptype = binding.object_type->GetArrayType(length, true);
  }
  return true;
}

OExpr * ODqCompParserExpr::ParseExprFuncCall(OValSymFunc * vsfunc)
{
  if (vsfunc && vsfunc->owner_compound_type && !vsfunc->parent_function)
  {
    return ParseExprMethodCall(vsfunc, nullptr);
  }

  OCallExpr * result = new OCallExpr(vsfunc);
  if (!ParseCallArguments(vsfunc->name, static_cast<OTypeFunc *>(vsfunc->ptype), result->args))
  {
    delete result;
    return nullptr;
  }
  if (vsfunc->IsInlineAsm() && !vsfunc->ValidateInlineAsmCall(result->args))
  {
    delete result;
    return nullptr;
  }

  return result;
}

OExpr * ODqCompParserExpr::ParseExprConstExprCall(OValSymConstExpr * vscexpr)
{
  OScPosition callpos;
  scf->SaveCurPos(callpos);

  vector<OExpr *> args;
  if (!ParseCallArguments(vscexpr->name, vscexpr->GetTypeFunc(), args))
  {
    for (OExpr * a : args) OExpr::DeleteTree(a);
    return nullptr;
  }

  for (OExpr *& a : args)
  {
    OExpr::FoldTree(&a);
  }

  OExpr * expanded = vscexpr->Expand(args, callpos);
  for (OExpr * a : args) OExpr::DeleteTree(a);
  if (!expanded)
  {
    Error(DQERR_CONSTEXPR_INVALID_FOR, vscexpr->name, "", &callpos);
    return nullptr;
  }

  return expanded;
}

OLValueExpr * ODqCompParserExpr::CreateImplicitMethodReceiver(OCompoundType * method_owner_type)
{
  if (!curvsfunc || !curvsfunc->owner_compound_type || !method_owner_type || !curvsfunc->receiver_arg)
  {
    return nullptr;
  }

  if (!curvsfunc->owner_compound_type->IsSameOrDerivedFrom(method_owner_type))
  {
    return nullptr;
  }

  return CreateVarExpr(curvsfunc->receiver_arg);
}

bool ODqCompParserExpr::CheckEmbeddedElementLifecycle(OValSymFunc * method, OExpr * receiver)
{
  auto * index = dynamic_cast<OLValueIndex *>(receiver);
  if (!index || !index->IsFixedObjectStorageExpr() || OSF_NONE == method->object_specfunc_kind)
  {
    return true;
  }

  auto * field = dynamic_cast<OLValueMember *>(index->base);
  auto * owner = dynamic_cast<OLValueVar *>(field ? field->base : nullptr);
  if (OSF_CREATE == method->object_specfunc_kind && curvsfunc && owner
      && owner->pvalsym == curvsfunc->receiver_arg && field->structtype == curvsfunc->owner_compound_type
      && OSF_CREATE == curvsfunc->object_specfunc_kind && curblock == curvsfunc->body)
  {
    // Constructor validation checks that each element is initialized exactly once.
    return true;
  }

  ErrorTxt(DQERR_SPECIAL_FUNC_INVALID, OSF_DESTROY == method->object_specfunc_kind
           ? "embedded object array elements are destroyed with the array"
           : "embedded object array elements can only be constructed directly in their owner's constructor");
  return false;
}

OExpr * ODqCompParserExpr::ParseExprMethodCall(OValSymFunc * vsfunc, OLValueExpr * receiver)
{
  if (!vsfunc || !vsfunc->owner_compound_type)
  {
    Error(DQERR_EXPR_NOT_CALLABLE, "method");
    OExpr::DeleteTree(receiver);
    return nullptr;
  }
  if ( vsfunc->attr_is_virtual && curvsfunc &&
       ((OSF_CREATE == curvsfunc->object_specfunc_kind) or (OSF_DESTROY == curvsfunc->object_specfunc_kind)) )
  {
    ErrorTxt(DQERR_VIRT_FUNC_CALL_INVALID, vsfunc->name, "constructors or destructors");
    OExpr::DeleteTree(receiver);
    return nullptr;
  }

  vector<TRawCallArg> rawargs;

  TRawCallArg thisarg;
  scf->SaveCurPos(thisarg.scpos_start);
  if (receiver)
  {
    thisarg.expr = receiver;
  }
  else if (auto * implicit_receiver = CreateImplicitMethodReceiver(vsfunc->owner_compound_type))
  {
    thisarg.expr = implicit_receiver;
  }
  else
  {
    Error(DQERR_EXPR_NOT_CALLABLE, vsfunc->name);
    return nullptr;
  }
  rawargs.push_back(std::move(thisarg));

  if (!ParseRawCallArguments(vsfunc->name, rawargs))
  {
    return nullptr;
  }

  if (!CheckEmbeddedElementLifecycle(vsfunc, rawargs.front().expr))
  {
    return nullptr;
  }

  OCallExpr * result = new OCallExpr(vsfunc);
  if (!BindCallArguments(vsfunc->name, static_cast<OTypeFunc *>(vsfunc->ptype), rawargs, result->args))
  {
    delete result;
    return nullptr;
  }

  return result;
}

OExpr * ODqCompParserExpr::ParseExprOverloadCall(OValSymOverloadSet * ovset)
{
  if (ovset && ovset->owner_compound_type)
  {
    return ParseExprMethodOverloadCall(ovset, nullptr);
  }

  vector<TRawCallArg> rawargs;
  return ParseExprOverloadCallWithRawArgs(ovset, rawargs);
}

OExpr * ODqCompParserExpr::ParseExprMethodOverloadCall(OValSymOverloadSet * ovset, OLValueExpr * receiver)
{
  if (!ovset || !ovset->owner_compound_type)
  {
    Error(DQERR_EXPR_NOT_CALLABLE, "method");
    OExpr::DeleteTree(receiver);
    return nullptr;
  }

  vector<TRawCallArg> rawargs;

  TRawCallArg thisarg;
  scf->SaveCurPos(thisarg.scpos_start);
  if (receiver)
  {
    thisarg.expr = receiver;
  }
  else if (auto * implicit_receiver = CreateImplicitMethodReceiver(ovset->owner_compound_type))
  {
    thisarg.expr = implicit_receiver;
  }
  else
  {
    Error(DQERR_EXPR_NOT_CALLABLE, ovset->name);
    return nullptr;
  }
  rawargs.push_back(std::move(thisarg));

  return ParseExprOverloadCallWithRawArgs(ovset, rawargs);
}

OExpr * ODqCompParserExpr::ParseExprOverloadCallWithRawArgs(OValSymOverloadSet * ovset, vector<TRawCallArg> & rawargs)
{
  if (!ovset)
  {
    Error(DQERR_EXPR_NOT_CALLABLE, "function");
    return nullptr;
  }

  if (!ParseRawCallArguments(ovset->name, rawargs))
  {
    return nullptr;
  }

  vector<OExpr *> callargs;
  callargs.reserve(rawargs.size());
  for (const TRawCallArg & rawarg : rawargs)
  {
    // A deferred initialization error would reject every overload.
    if (rawarg.FindDiag(SLEDK_VAR_INIT))
    {
      EmitStoredLeftExprDiags(rawarg.diags, SLEDK_VAR_INIT);
      return nullptr;
    }
    callargs.push_back(rawarg.expr);
  }

  OValSymFunc * best_func = nullptr;
  TFuncCallMatchScore best_score;
  OExpr * rejected_pack = nullptr;
  bool ambiguous = false;

  for (OValSymFunc * fn : ovset->funcs)
  {
    OTypeFunc * tfunc = dynamic_cast<OTypeFunc *>(fn ? fn->ptype : nullptr);
    TFuncCallMatchScore score;
    if (!tfunc || !tfunc->AnalyzeCallCandidate(callargs, score, &rejected_pack))
    {
      continue;
    }

    if (!best_func)
    {
      best_func = fn;
      best_score = score;
      ambiguous = false;
      continue;
    }

    int cmp = OTypeFunc::CompareCallCandidateScore(score, best_score);
    if (cmp < 0)
    {
      best_func = fn;
      best_score = score;
      ambiguous = false;
    }
    else if (0 == cmp)
    {
      ambiguous = true;
    }
  }

  if (!best_func || ambiguous)
  {
    if (ambiguous)
    {
      Error(DQERR_OVERLOAD_AMBIGUOUS, ovset->name);
    }
    else if (rejected_pack)
    {
      g_builtins->type_varargs->AnalyzeConversion(&rejected_pack, EXPCF_CALL_ARGUMENT | EXPCF_GENERATE_ERRORS, false);
    }
    else
    {
      Error(DQERR_OVERLOAD_NO_MATCH, ovset->name);
    }
    return nullptr;
  }

  if (best_func->owner_compound_type && !rawargs.empty()
      && !CheckEmbeddedElementLifecycle(best_func, rawargs.front().expr))
  {
    return nullptr;
  }

  OCallExpr * result = new OCallExpr(best_func);
  if (best_func->attr_is_virtual && curvsfunc &&
      ((OSF_CREATE == curvsfunc->object_specfunc_kind) or (OSF_DESTROY == curvsfunc->object_specfunc_kind)) )
  {
    delete result;
    ErrorTxt(DQERR_VIRT_FUNC_CALL_INVALID, best_func->name, "constructors or destructors");
    return nullptr;
  }
  if (!BindCallArguments(ovset->name, static_cast<OTypeFunc *>(best_func->ptype), rawargs, result->args))
  {
    delete result;
    return nullptr;
  }
  if (best_func->IsInlineAsm() && !best_func->ValidateInlineAsmCall(result->args))
  {
    delete result;
    return nullptr;
  }

  return result;
}

OExpr * ODqCompParserExpr::ParseExprIndirectCall(OExpr * callee, OTypeFuncRef * calltype)
{
  OIndirectCallExpr * result = new OIndirectCallExpr(callee, calltype);
  string callname = (calltype ? calltype->name : string("funcref"));
  if (!ParseCallArguments(callname, (calltype ? calltype->functype : nullptr), result->args))
  {
    delete result;
    return nullptr;
  }

  return result;
}

OExpr * ODqCompParserExpr::ParseNewExpr()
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
  if (!memalloc_func)
  {
    Error(DQERR_VS_UNKNOWN, "MemAlloc");
    return nullptr;
  }

  OScPosition new_arg_pos;
  scf->SaveCurPos(new_arg_pos);
  OType * alloc_type = ParseTypeSpec(false);
  if (!alloc_type)
  {
    scf->SetCurPos(new_arg_pos);

    string typevar_name;
    scf->SkipWhite();
    if (!scf->ReadIdentifier(typevar_name))
    {
      Error(DQERR_TYPE_ID_EXP);
      return nullptr;
    }
    const OScPosition typevar_pos = scf->prevpos;

    OScope * found_scope = nullptr;
    OValSym * vs = curscope->FindValSym(typevar_name, &found_scope);
    if (!vs)
    {
      Error(DQERR_VS_UNKNOWN, typevar_name);
      return nullptr;
    }

    OExpr * type_expr = CreateImplicitObjectMemberExpr(typevar_name, vs, found_scope);
    g_module->RecordReference(typevar_pos, vs);
    if (!type_expr)
    {
      type_expr = CreateVarExpr(vs);
    }

    auto * typeref = dynamic_cast<OTypeObjectTypeRef *>(type_expr->ResolvedType());
    if (!typeref || !typeref->object_type)
    {
      scf->SkipWhite();
      if (scf->CheckSymbol("("))
      {
        scf->ReadTo(")");
        scf->CheckSymbol(")");
      }
      OExpr::DeleteTree(type_expr);
      Error(DQERR_TYPE_EXPECTED, "object type variable", vs->ptype ? vs->ptype->name : "?");
      return nullptr;
    }

    vector<OExpr *> ctor_args;
    scf->SkipWhite();
    if (scf->CheckSymbol("("))
    {
      vector<TRawCallArg> rawargs;
      if (!ParseRawCallArguments(typevar_name, rawargs))
      {
        OExpr::DeleteTree(type_expr);
        return nullptr;
      }
      for (TRawCallArg & rawarg : rawargs)
      {
        ctor_args.push_back(rawarg.TakeExpr());
      }
    }

    OValSymFunc * ctor = nullptr;
    if (!CheckObjectCtorArgs(typeref->object_type, ctor_args, ctor))
    {
      OExpr::DeleteTree(type_expr);
      for (OExpr * arg : ctor_args) OExpr::DeleteTree(arg);
      return nullptr;
    }

    int ctor_slot = typeref->object_type->FindConstructorContractSlot(ctor);
    if (ctor_slot < 0)
    {
      OExpr::DeleteTree(type_expr);
      for (OExpr * arg : ctor_args) OExpr::DeleteTree(arg);
      Error(DQERR_OVERLOAD_NO_MATCH, "Create");
      return nullptr;
    }

    auto * result = new ODynamicNewObjectExpr(type_expr, typeref->object_type, memalloc_func);
    result->ctor_func = ctor;
    result->ctor_slot = ctor_slot;
    result->ctor_args = ctor_args;
    return result;
  }
  OTypeAutoFree * autofree_type = AsAutoFreeType(alloc_type);
  if (autofree_type)
  {
    alloc_type = autofree_type->basetype;
  }
  alloc_type = alloc_type->ResolveAlias();
  alloc_type->EnsureLayout();

  if (TK_VOID == alloc_type->kind)
  {
    Error(DQERR_TYPE_EXPECTED, "non-void", alloc_type->name);
    return nullptr;
  }
  if (auto * object_type = dynamic_cast<OTypeObject *>(alloc_type))
  {
    if (object_type->is_abstract)
    {
      ErrorTxt(DQERR_NOT_SUPPORTED, format("constructing abstract object \"{}\"", object_type->name));
      return nullptr;
    }
    vector<OExpr *> ctor_args;
    scf->SkipWhite();
    bool has_parens = scf->CheckSymbol("(");
    if (has_parens)
    {
      vector<TRawCallArg> rawargs;
      if (!ParseRawCallArguments(alloc_type->name, rawargs))
      {
        return nullptr;
      }
      for (TRawCallArg & rawarg : rawargs)
      {
        ctor_args.push_back(rawarg.TakeExpr());
      }
    }

    OValSymFunc * ctor = nullptr;
    if (has_parens && !CheckObjectCtorArgs(object_type, ctor_args, ctor))
    {
      for (OExpr * arg : ctor_args) OExpr::DeleteTree(arg);
      return nullptr;
    }

    ONewExpr * result = new ONewExpr(alloc_type, nullptr, memalloc_func);
    if (autofree_type)
    {
      result->ptype = autofree_type;
    }
    result->ctor_func = ctor;
    result->ctor_args = ctor_args;
    return result;
  }
  if (0 == alloc_type->bytesize)
  {
    Error(DQERR_NOT_SUPPORTED, "new for dynamically sized type");
    return nullptr;
  }

  OExpr * initexpr = nullptr;
  scf->SkipWhite();
  if (scf->CheckSymbol("("))
  {
    scf->SkipWhite();
    if (!scf->CheckSymbol(")"))
    {
      initexpr = ParseExpression();
      if (!initexpr)
      {
        return nullptr;
      }

      scf->SkipWhite();
      if (scf->CheckSymbol(","))
      {
        delete initexpr;
        Error(DQERR_FUNC_ARGS_TOO_MANY, "new", "1");
        scf->ReadTo(")");
        scf->CheckSymbol(")");
        return nullptr;
      }

      if (!scf->CheckSymbol(")"))
      {
        delete initexpr;
        Error(DQERR_MISSING_CLOSE_PAREN_FOR, "new");
        return nullptr;
      }

      if (!CheckAssignType(alloc_type, &initexpr, "new initializer"))
      {
        delete initexpr;
        return nullptr;
      }
    }
  }

  ONewExpr * result = new ONewExpr(alloc_type, initexpr, memalloc_func);
  if (autofree_type)
  {
    result->ptype = autofree_type;
  }
  return result;
}

OExpr * ODqCompParserExpr::ParseInheritedExpr()
{
  auto * owner_object = dynamic_cast<OTypeObject *>(curvsfunc ? curvsfunc->owner_compound_type : nullptr);
  if (!owner_object || !owner_object->base_type)
  {
    ErrorTxt(DQERR_INHERITED_CALL_INVALID, "inherited is only valid inside a derived object method");
    return nullptr;
  }
  if ((OSF_CREATE == curvsfunc->object_specfunc_kind) or (OSF_DESTROY == curvsfunc->object_specfunc_kind))
  {
    ErrorTxt(DQERR_INHERITED_CALL_INVALID, "inherited expressions are not valid in lifecycle methods");
    return nullptr;
  }

  string method_name;
  scf->SkipWhite();
  if (!scf->ReadIdentifier(method_name))
  {
    method_name = curvsfunc->name;
  }

  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_FUNC_CALL_PARENTH, method_name);
    return nullptr;
  }

  vector<TRawCallArg> rawargs;
  TRawCallArg thisarg;
  scf->SaveCurPos(thisarg.scpos_start);
  thisarg.expr = CreateVarExpr(curvsfunc->receiver_arg);
  rawargs.push_back(std::move(thisarg));
  if (!ParseRawCallArguments(method_name, rawargs))
  {
    return nullptr;
  }

  vector<OExpr *> user_args;
  for (size_t i = 1; i < rawargs.size(); ++i)
  {
    user_args.push_back(rawargs[i].expr);
  }
  OValSymFunc * method = FindInheritedMethod(method_name, user_args);
  user_args.clear();
  if (!method)
  {
    Error(DQERR_OVERLOAD_NO_MATCH, method_name);
    return nullptr;
  }

  OCallExpr * result = new OCallExpr(method);
  result->force_direct = true;
  if (!BindCallArguments(method_name, static_cast<OTypeFunc *>(method->ptype), rawargs, result->args))
  {
    delete result;
    return nullptr;
  }

  return result;
}

// A recognized intrinsic can still yield a null expression on a syntax error.
bool ODqCompParserExpr::ParseBuiltinCall(const string & name, OExpr *& result)
{
  if ("Len" == name) result = ParseBuiltinLen();
  else if ("iif" == name || "Iif" == name) result = ParseBuiltinIif();
  else if ("Defined" == name) result = ParseBuiltinDefined();
  else if (OType * type = FirstConstResultType(name)) result = ParseBuiltinFirstConst(name, type);
  else if ("SizeOf" == name) result = ParseBuiltinSizeof();
  else if ("OffsetOf" == name) result = ParseBuiltinOffsetof();
  else if ("Round" == name) result = ParseBuiltinFloatRound(RNDMODE_ROUND);
  else if ("Ceil" == name) result = ParseBuiltinFloatRound(RNDMODE_CEIL);
  else if ("Floor" == name) result = ParseBuiltinFloatRound(RNDMODE_FLOOR);
  else if ("Trunc" == name) result = ParseBuiltinFloatRound(RNDMODE_TRUNC);
  else if ("TryCast" == name) result = ParseBuiltinTryCast();
  else if ("TypeName" == name) result = ParseBuiltinTypeName();
  else if ("Ord" == name) result = ParseBuiltinOrd();
  else return false;
  return true;
}

OExpr * ODqCompParserExpr::ParseBuiltinIif()
{
  auto recover_iif_tail = [this]()
  {
    scf->ReadTo(");");
    scf->CheckSymbol(")");
  };

  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "iif");
    return nullptr;
  }

  OExpr * condexpr = ParseExpression();
  if (!condexpr)
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "0", "iif", "3");
    return nullptr;
  }

  OType * condtype = condexpr->ResolvedType();
  if (!condtype || (TK_BOOL != condtype->kind))
  {
    Error(DQERR_BOOL_EXPR_EXPECTED, condtype ? condtype->name : "void");
    recover_iif_tail();
    delete condexpr;
    return nullptr;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(","))
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "1", "iif", "3");
    recover_iif_tail();
    delete condexpr;
    return nullptr;
  }

  OExpr * trueexpr = ParseExpression();
  if (!trueexpr)
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "iif", "1", "3");
    delete condexpr;
    return nullptr;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(","))
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "2", "iif", "3");
    recover_iif_tail();
    delete condexpr;
    delete trueexpr;
    return nullptr;
  }

  OExpr * falseexpr = ParseExpression();
  if (!falseexpr)
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "2", "iif", "3");
    recover_iif_tail();
    delete condexpr;
    delete trueexpr;
    return nullptr;
  }

  scf->SkipWhite();
  if (scf->CheckSymbol(","))
  {
    Error(DQERR_FUNC_ARGS_TOO_MANY, "iif", "3");
    recover_iif_tail();
    delete condexpr;
    delete trueexpr;
    delete falseexpr;
    return nullptr;
  }

  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "iif");
    recover_iif_tail();
    delete condexpr;
    delete trueexpr;
    delete falseexpr;
    return nullptr;
  }

  OType * resulttype = nullptr;
  if (not ResolveIifType(&trueexpr, &falseexpr, &resulttype))
  {
    delete condexpr;
    delete trueexpr;
    delete falseexpr;
    return nullptr;
  }

  return new OIifExpr(condexpr, trueexpr, falseexpr, resulttype);
}

OExpr * ODqCompParserExpr::ParseBuiltinFirstConst(const string & intrinsic_name, OType * result_type)
{
  auto recover_tail = [this]()
  {
    scf->ReadTo(")");
    scf->CheckSymbol(")");
  };

  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, intrinsic_name);
    return nullptr;
  }

  scf->SkipWhite();
  if (scf->CheckSymbol(")"))
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "0", intrinsic_name, "at least 2");
    return nullptr;
  }

  struct SOptionalConstName
  {
    string       name;
    OScPosition  position;
  };
  vector<SOptionalConstName> candidates;

  // Every comma-terminated leading argument must be a raw identifier. The
  // final argument is rewound and parsed as an ordinary constant expression.
  while (true)
  {
    scf->SkipWhite();
    OScPosition arg_start;
    scf->SaveCurPos(arg_start);

    string candidate_name;
    if (scf->ReadIdentifier(candidate_name))
    {
      scf->SkipWhite();
      if (scf->CheckSymbol(","))
      {
        candidates.push_back({candidate_name, arg_start});
        continue;
      }
    }

    scf->SetCurPos(arg_start);
    break;
  }

  OExpr * fallback_expr = ParseExpression();
  if (!fallback_expr)
  {
    recover_tail();
    return nullptr;
  }

  scf->SkipWhite();
  if (scf->CheckSymbol(","))
  {
    ErrorTxt(DQERR_FUNC_ARGS_LIST,
             format("Optional arguments of {} must be identifiers", intrinsic_name));
    OExpr::DeleteTree(fallback_expr);
    recover_tail();
    return nullptr;
  }
  if (!scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, intrinsic_name);
    OExpr::DeleteTree(fallback_expr);
    recover_tail();
    return nullptr;
  }
  if (candidates.empty())
  {
    Error(DQERR_FUNC_ARGS_TOO_FEW, "1", intrinsic_name, "at least 2");
    OExpr::DeleteTree(fallback_expr);
    return nullptr;
  }

  auto evaluate_constant = [this, &intrinsic_name, result_type](OExpr * expr) -> OExpr *
  {
    if (!ConvertExprToType(result_type, &expr, EXPCF_GENERATE_ERRORS))
    {
      OExpr::DeleteTree(expr);
      return nullptr;
    }

    OType * resolved_type = result_type->ResolveAlias();
    OValue * value = resolved_type->CreateValue();
    if (!value || !value->CalculateConstant(expr))
    {
      delete value;
      OExpr::DeleteTree(expr);
      return nullptr;
    }

    OExpr * result = nullptr;
    if (auto * int_value = dynamic_cast<OValueInt *>(value))
    {
      result = new OIntLit(int_value->value, result_type);
    }
    else if (auto * float_value = dynamic_cast<OValueFloat *>(value))
    {
      result = new OFloatLit(float_value->value);
    }
    else if (auto * bool_value = dynamic_cast<OValueBool *>(value))
    {
      result = new OBoolLit(bool_value->value);
    }
    else
    {
      ErrorTxt(DQERR_NOT_SUPPORTED, format("{} result type", intrinsic_name));
    }

    delete value;
    OExpr::DeleteTree(expr);
    return result;
  };

  // Always validate the fallback so the intrinsic remains well typed even
  // when an optional declaration happens to be available in this build.
  OExpr * fallback_result = evaluate_constant(fallback_expr);
  if (!fallback_result)
  {
    return nullptr;
  }

  OValSym * selected = nullptr;
  OScPosition selected_position;
  for (const SOptionalConstName & candidate : candidates)
  {
    selected = FindVisibleValSym(candidate.name);
    if (selected)
    {
      selected_position = candidate.position;
      break;
    }
  }

  if (!selected)
  {
    return fallback_result;
  }

  if (!dynamic_cast<OValSymConst *>(selected))
  {
    Error(DQERR_CONSTEXPR_NONCONST_SYM, selected->name, result_type->name, &selected_position);
    OExpr::DeleteTree(fallback_result);
    return nullptr;
  }

  g_module->RecordReference(selected_position, selected);
  OExpr::DeleteTree(fallback_result);
  return evaluate_constant(new OLValueVar(selected));
}

OValSym * ODqCompParserExpr::FindVisibleValSym(const string & name)
{
  SScopeLookupOptions lookup_options;
  bool object_method_scope = (curvsfunc && curvsfunc->owner_compound_type && curvsfunc->receiver_arg);
  if (object_method_scope)
  {
    lookup_options.fallback_stop_scope = curvsfunc->parent_function ? curvsfunc->parent_function->body->scope : curvsfunc->body->scope;
    lookup_options.use_method_fallback_scopes = true;
  }

  OValSym * symbol = curscope->FindValSymEx(name, nullptr, true, lookup_options);
  if (!symbol && object_method_scope)
  {
    OCompoundType * declaration_type = nullptr;
    OValSym * member = curvsfunc->owner_compound_type->FindMemberSymbol(name, &declaration_type);
    if (member && ObjectMemberAccessAllowed(declaration_type, member))
    {
      symbol = member;
    }
  }
  return symbol;
}

bool ODqCompParserExpr::IsSymbolDefined(const string & namespace_name, const string & symbol_name,
                                       bool & rok, const OScPosition & name_pos, OScPosition * position)
{
  rok = true;
  if (namespace_name.empty())
  {
    // Preprocessor definitions remain available even in isolated object scopes.
    OValSym * value = FindVisibleValSym(symbol_name);
    if (!value)
    {
      if (auto * type = curscope->FindType(symbol_name))
      {
        g_module->RecordReference(name_pos, type);
        return true;
      }
    }
    if (!value) value = g_defines->FindValSym(symbol_name);
    g_module->RecordReference(name_pos, value);
    return value != nullptr;
  }

  auto namespace_it = g_namespaces.find(namespace_name);
  if (namespace_it == g_namespaces.end())
  {
    Error(DQERR_NS_UNKNOWN, "@" + namespace_name, position);
    rok = false;
    return false;
  }

  OScope * scope = namespace_it->second;
  OValSym * value = scope->FindValSym(symbol_name);
  g_module->RecordReference(name_pos, value);
  if (value) return true;
  auto * type = scope->FindType(symbol_name);
  g_module->RecordReference(name_pos, type);
  return type != nullptr;
}

OExpr * ODqCompParserExpr::ParseBuiltinDefined()
{
  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "Defined");
    return nullptr;
  }

  scf->SkipWhite();
  string namespace_name;
  string symbol_name;
  if (scf->CheckSymbol("@"))
  {
    if (scf->CheckSymbol(".."))
    {
      namespace_name = "..";
    }
    else if (scf->CheckSymbol("."))
    {
      namespace_name = ".";
    }
    else if (!scf->ReadIdentifier(namespace_name))
    {
      Error(DQERR_NS_NAME_EXPECTED);
      return nullptr;
    }
    else if (!scf->CheckSymbol("."))
    {
      Error(DQERR_DOT_MISSING_AFTER_NS_NAME);
      return nullptr;
    }
  }

  if (!scf->ReadIdentifier(symbol_name))
  {
    Error(DQERR_ID_EXP_AFTER, "Defined(");
    return nullptr;
  }

  const OScPosition name_pos = scf->prevpos;
  scf->SkipWhite();
  if (!scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "Defined");
    return nullptr;
  }

  bool ok;
  bool defined = IsSymbolDefined(namespace_name, symbol_name, ok, name_pos);
  return ok ? new OBoolLit(defined) : nullptr;
}

bool ODqCompParserExpr::ParseStringLiteral(string & result)
{
  bool interpolation_failed = false;
  if (scf->ReadQuotedString(result, [this, &interpolation_failed](string & value)
      {
        interpolation_failed = !ParseStringInterpolation(value);
        return !interpolation_failed;
      })) return true;

  if (!interpolation_failed) ErrorTxt(DQERR_LIT_STRING, "Unterminated string literal");
  return false;
}

bool ODqCompParserExpr::ParseStringInterpolation(string & result)
{
  OScPosition position(scf->curfile, scf->curp - 2);
  unique_ptr<OExpr> expr(ParseExpression());
  if (!expr) return false;
  scf->SkipWhite();
  string spec;
  if (scf->CheckSymbol(":"))
  {
    char * start = scf->curp;
    while (scf->curp < scf->bufend && *scf->curp != '}'
           && *scf->curp != '\n' && *scf->curp != '\r'
           && *scf->curp != '"' && *scf->curp != '\'' && *scf->curp != '{') ++scf->curp;
    spec.assign(start, scf->curp);
    scf->RecalcCurLineCol();
  }
  if (!scf->CheckSymbol("}"))
  {
    Error(DQERR_INTERPOLATION_CLOSE, &position);
    return false;
  }

  // std::vformat consumes a runtime specification, but all DQ values here
  // must already be known to the compiler. No formatting code is emitted.
  auto format_value = [&spec, &result](auto value)
  {
    result = vformat("{:" + spec + "}", make_format_args(value));
    return true;
  };
  OType * type = expr->ResolvedType();
  try
  {
    if (TK_INT == type->kind || IsCharacterType(type))
    {
      OValueInt value(type, 0);
      if (value.CalculateConstant(expr.get(), false))
      {
        bool unsigned_format = spec.ends_with("u");
        if (unsigned_format) spec.back() = 'd'; // DQ's unsigned decimal spelling.
        if (IsCharacterType(type) && (spec.empty() || !isalpha(static_cast<unsigned char>(spec.back()))
                                      || spec.ends_with("s") || spec.ends_with("c")))
        {
          if (spec.ends_with("c")) spec.back() = 's';
          string text;
          uint32_t ch = value.value;
          if (type == g_builtins->type_char || ch < 128) text += char(ch);
          else
          {
            // Encode a constant Unicode character as UTF-8 before text formatting.
            int shift = ch < 0x800 ? 6 : ch < 0x10000 ? 12 : 18;
            text += char((shift == 6 ? 0xC0 : shift == 12 ? 0xE0 : 0xF0) | (ch >> shift));
            for (shift -= 6; shift >= 0; shift -= 6) text += char(0x80 | ((ch >> shift) & 0x3F));
          }
          return format_value(text);
        }
        if (unsigned_format || !static_cast<OTypeInt *>(type)->issigned)
          return format_value(uint64_t(value.value));
        return format_value(value.value);
      }
    }
    else if (TK_FLOAT == type->kind)
    {
      OValueFloat value(type, 0);
      if (value.CalculateConstant(expr.get(), false)) return format_value(value.value);
    }
    else if (TK_BOOL == type->kind)
    {
      OValueBool value(type, false);
      if (value.CalculateConstant(expr.get(), false)) return format_value(value.value);
    }
    else if (TK_ENUM == type->kind)
    {
      OValueEnum value(type);
      if (value.CalculateConstant(expr.get(), false))
      {
        if (spec.ends_with("u")) spec.back() = 'd';
        if (static_cast<OTypeEnum *>(type)->storage_type->issigned)
          return format_value(int64_t(value.value));
        return format_value(value.value);
      }
    }
    else if (type->IsTextSource())
    {
      OValueTextLiteral value(g_builtins->type_rostr);
      if (value.CalculateConstant(expr.get(), false)) return format_value(*value.literal.GetStringLiteral());
    }
  }
  catch (const format_error & error)
  {
    Error(DQERR_INTERPOLATION_FORMAT, error.what(), &position);
    return false;
  }
  Error(DQERR_INTERPOLATION_CONSTANT, &position);
  return false;
}

OExpr * ODqCompParserExpr::ParseDqProperty(OScPosition position)
{
  // All properties use the DQ token's location, including inside source fragments.
  scf->SkipWhite();
  string name;
  if (!scf->CheckSymbol("."))
  {
    Error(DQERR_DQ_PROPERTY_EXPECTED, &position);
    return nullptr;
  }
  scf->SkipWhite();
  if (!scf->ReadIdentifier(name))
  {
    Error(DQERR_DQ_PROPERTY_EXPECTED, &position);
    return nullptr;
  }

  if (name == "LINE") return new OIntLit(position.line);
  // Columns follow the compiler's diagnostics: one-based UTF-8 byte positions.
  if (name == "COLUMN") return new OIntLit(position.col);
  if (name == "FUNCNAME")
  {
    if (curvsfunc) return new OEmbStrLit(curvsfunc->name);
    Error(DQERR_DQ_FUNCTION_REQUIRED, &position);
    return nullptr;
  }

  filesystem::path source = filesystem::absolute(position.scfile->fullpath).lexically_normal();
  if (name == "FILENAME") return new OEmbStrLit(source.filename().string());
  if (name == "FILEPATH") return new OEmbStrLit(source.string());
  if (name == "FILEDIR") return new OEmbStrLit(source.parent_path().string());
  if (name == "PKGNAME")
  {
    string package_name;
    filesystem::path package_root;
    if (!OModulePath::FindPackage(source, package_name, package_root))
    {
      Error(DQERR_PACKAGE_NAME_REQUIRED, &position);
      return nullptr;
    }
    return new OEmbStrLit(package_name);
  }
  Error(DQERR_DQ_PROPERTY_UNKNOWN, name, &position);
  return nullptr;
}

OType * ODqCompParserExpr::FirstConstResultType(const string & intrinsic_name) const
{
  if ("FirstInt" == intrinsic_name)    return g_builtins->type_int;
  if ("FirstUint" == intrinsic_name)   return g_builtins->type_uint;
  if ("FirstFloat" == intrinsic_name)  return g_builtins->type_float;
  if ("FirstBool" == intrinsic_name)   return g_builtins->type_bool;
  return nullptr;
}

bool ODqCompParserExpr::IsReservedIntrinsicName(const string & name) const
{
  return ("Defined" == name) || ("DQ" == name) || ("MarkInit" == name) || FirstConstResultType(name);
}

OExpr * ODqCompParserExpr::ParseBuiltinFloatRound(ERoundMode amode)
{
  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, GetRoundModeName(amode));
    return nullptr;
  }
  OExpr * argexpr = ParseExpression();
  if (!argexpr)  return nullptr;

  if (TK_FLOAT != argexpr->ptype->kind)
  {
    Error(DQERR_TYPE_FLOAT_EXPECTED_FOR, GetRoundModeName(amode), argexpr->ptype->name);
    delete argexpr;
    return nullptr;
  }
  scf->SkipWhite();
  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, GetRoundModeName(amode));
    delete argexpr;
    return nullptr;
  }
  return new OFloatRoundExpr(amode, argexpr);
}

OExpr * ODqCompParserExpr::ParseBuiltinLen()
{
  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "Len");
    return nullptr;
  }
  scf->SkipWhite();
  string lenarg;
  if (not scf->ReadIdentifier(lenarg))
  {
    Error(DQERR_VARNAME_EXP_AFTER, "Len");
    return nullptr;
  }
  OValSym * lenvs = curscope->FindValSym(lenarg);
  g_module->RecordReference(scf->prevpos, lenvs);
  if (!lenvs)
  {
    Error(DQERR_VAR_UNKNOWN, lenarg);
    return nullptr;
  }
  scf->SkipWhite();
  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "Len");
    return nullptr;
  }
  if (TK_ARRAY == lenvs->ptype->kind)
  {
    OTypeArray * arrtype = static_cast<OTypeArray *>(lenvs->ptype);
    return new OIntLit(arrtype->arraylength);
  }
  else if (TK_ARRAY_SLICE == lenvs->ptype->kind || TK_DYN_ARRAY == lenvs->ptype->kind)
  {
    return new OArrayMetaFieldExpr(CreateVarExpr(lenvs), lenvs->ptype, AMF_LENGTH);
  }
  else if (TK_EMBSTR == lenvs->ptype->kind)
  {
    return new OEmbStrMetaFieldExpr(CreateVarExpr(lenvs), ESMF_LENGTH);
  }
  else if (TK_DYNSTR == lenvs->ptype->ResolveAlias()->kind || TK_STRSLICE == lenvs->ptype->ResolveAlias()->kind || TK_ROSTR == lenvs->ptype->ResolveAlias()->kind)
  {
    return new OStringMetaFieldExpr(CreateVarExpr(lenvs), SMF_LENGTH);
  }
  else
  {
    Error(DQERR_LEN_INVALID_TYPE, lenvs->ptype->name);
    return nullptr;
  }
}

OExpr * ODqCompParserExpr::ParseBuiltinTryCast()
{
  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "TryCast");
    return nullptr;
  }
  scf->SkipWhite();

  OType * casttype = ParseTypeSpec();
  if (!casttype)
  {
    return nullptr;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(","))
  {
    Error(DQERR_MISSING_COMMA, &scf->prevpos);
    return nullptr;
  }

  OExpr * source_expr = ParseExpression();
  if (!source_expr)
  {
    return nullptr;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "TryCast");
    OExpr::DeleteTree(source_expr);
    return nullptr;
  }

  return new OTryCastExpr(casttype, source_expr);
}

OExpr * ODqCompParserExpr::ParseBuiltinTypeName()
{
  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "TypeName");
    return nullptr;
  }
  scf->SkipWhite();

  OType * argtype = nullptr;
  OScPosition argpos;
  scf->SaveCurPos(argpos);

  if (scf->CheckSymbol("^", false) || scf->CheckSymbol("[", false))
  {
    argtype = ParseTypeSpec();
  }
  else
  {
    string sarg;
    if (scf->ReadIdentifier(sarg))
    {
      OValSym * vs = curscope->FindValSym(sarg);
      if (vs)
      {
        scf->SetCurPos(argpos); // Variable found, parse as expression
      }
      else
      {
        OType * foundtype = cur_mod_scope->FindType(sarg);
        if (foundtype)
        {
          scf->SetCurPos(argpos);
          argtype = ParseTypeSpec(); // It's a type name, parse it!
        }
        else
        {
          scf->SetCurPos(argpos); // Rewind and parse as expression
        }
      }
    }
    else
    {
      scf->SetCurPos(argpos); // Rewind and parse as expression
    }
  }

  OExpr * result_expr = nullptr;
  if (argtype)
  {
    result_expr = new OEmbStrLit(argtype->name);
  }
  else
  {
    OExpr * argexpr = ParseExpression();
    if (!argexpr) return nullptr;
    result_expr = new OTypeNameExpr(argexpr);
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "TypeName");
    OExpr::DeleteTree(result_expr);
    return nullptr;
  }
  return result_expr;
}

OExpr * ODqCompParserExpr::ParseBuiltinOrd()
{
  scf->SkipWhite();
  if (!scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "Ord");
    return nullptr;
  }
  OExpr * arg = ParseExpression();
  if (!arg)
  {
    return nullptr;
  }
  scf->SkipWhite();
  if (!scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "Ord");
    OExpr::DeleteTree(arg);
    return nullptr;
  }
  OType * argtype = arg->ResolvedType();
  if (IsCharacterType(argtype))
  {
    return new OExprTypeConv(g_builtins->type_int, arg);
  }
  if (!argtype || TK_ENUM != argtype->kind)
  {
    Error(DQERR_TYPE_EXPECTED, "enum or character", arg->ptype ? arg->ptype->name : "?");
    OExpr::DeleteTree(arg);
    return nullptr;
  }
  return new OEnumOrdExpr(arg);
}


OExpr * ODqCompParserExpr::ParseBuiltinSizeof()
{
  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "SizeOf");
    return nullptr;
  }
  scf->SkipWhite();

  OType * sizetype = nullptr;
  OScPosition argpos;
  scf->SaveCurPos(argpos);

  // A type must fill the whole operand. Casts and array literals can start like types.
  string name;
  bool type_prefix = scf->CheckSymbol("^", false) || scf->CheckSymbol("[", false);
  bool named_type = !type_prefix && scf->ReadIdentifier(name)
      && cur_mod_scope->FindType(name) && !FindVisibleValSym(name);
  scf->SkipWhite();
  bool is_type = named_type && scf->CheckSymbol(")", false);
  scf->SetCurPos(argpos);

  bool saved_unevaluated = unevaluated_operand;
  unevaluated_operand = true;
  if (!is_type && (type_prefix || named_type))
  {
    const size_t saved_types = g_module->type_references.size();
    if (ParseTypeSpec(false))
    {
      scf->SkipWhite();
      is_type = scf->CheckSymbol(")", false);
    }
    g_module->type_references.resize(saved_types);
    scf->SetCurPos(argpos);
  }

  unique_ptr<OExpr> operand;
  if (is_type)
  {
    sizetype = ParseTypeSpec();
  }
  else
  {
    operand.reset(ParseExpression());
    sizetype = operand ? operand->ResolvedType() : nullptr;
  }
  unevaluated_operand = saved_unevaluated;
  if (is_type ? !sizetype : !operand)
  {
    return nullptr;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "SizeOf");
    return nullptr;
  }

  if (sizetype)
  {
    sizetype->EnsureLayout();
  }
  if (!sizetype || 0 == sizetype->bytesize)
  {
    ErrorTxt(DQERR_NOT_SUPPORTED, "SizeOf() requires a statically sized type or value");
    return nullptr;
  }

  return new OIntLit(sizetype->bytesize);
}

OExpr * ODqCompParserExpr::ParseBuiltinOffsetof()
{
  scf->SkipWhite();
  if (not scf->CheckSymbol("("))
  {
    Error(DQERR_MISSING_OPEN_PAREN_AFTER, "OffsetOf");
    return nullptr;
  }

  OType * ptype = ParseTypeSpec();
  if (!ptype)
  {
    return nullptr;
  }
  ptype = ptype->ResolveAlias();

  OCompoundType * ctype = dynamic_cast<OCompoundType *>(ptype);
  if (!ctype)
  {
    Error(DQERR_TYPE_EXPECTED, "compound", ptype->name);
    return nullptr;
  }

  scf->SkipWhite();
  if (not scf->CheckSymbol(","))
  {
    Error(DQERR_MISSING_COMMA);
    return nullptr;
  }

  scf->SkipWhite();
  string membername;
  if (not scf->ReadIdentifier(membername))
  {
    Error(DQERR_MEMBER_NAME_EXPECTED);
    return nullptr;
  }

  ctype->EnsureLayout();
  OCompoundType * declaring_type = nullptr;
  int midx = ctype->FindFieldIndex(membername, &declaring_type);
  if (midx < 0)
  {
    Error(DQERR_MEMBER_UNKNOWN, membername, ctype->name);
    return nullptr;
  }
  g_module->RecordReference(scf->prevpos, ctype->FindMemberSymbol(membername));

  scf->SkipWhite();
  if (not scf->CheckSymbol(")"))
  {
    Error(DQERR_MISSING_CLOSE_PAREN_FOR, "OffsetOf");
    return nullptr;
  }

  return new OIntLit(declaring_type->member_order[midx]->field_offset);
}

bool ODqCompParserExpr::CheckStatementClose(bool emit_error)
{
  int line_before = scf->last_token_end_line;
  scf->SkipWhite(true);

  if (scf->CheckSymbol(";"))
  {
    return true;
  }

  if (scf->curline > line_before)
  {
    return true;
  }

  if (scf->Eof() || scf->CheckSymbol("}", false))
  {
    return true;
  }

  if (emit_error)
  {
    StatementError(DQERR_MISSING_SEMICOLON_TO_CLOSE, "previous statement");
  }
  return false;
}

OExpr * ODqCompParserExpr::ParseBinOpLevel(OExpr * (ODqCompParserExpr::*parse_next)(), const BinOpEntry ops[], int nops)
{
  scf->SkipWhite();
  OExpr * left = (this->*parse_next)();
  if (!left) return nullptr;

  while (not scf->Eof())
  {
    scf->SkipWhite(true);

    // check first the ambigous expression terminators
    if (    scf->CheckSymbol("+=", false)
         or scf->CheckSymbol("-=", false)
         or scf->CheckSymbol("++", false)
         or scf->CheckSymbol("--", false)
         or scf->CheckSymbol("*=", false)
         or scf->CheckSymbol("/=", false)
         or scf->CheckSymbol("<<=", false)
         or scf->CheckSymbol(">>=", false)
         or scf->CheckSymbol("&=", false)
         or scf->CheckSymbol("|=", false)  )
    {
      break;
    }

    EBinOp op = BINOP_NONE;
    for (int i = 0; i < nops; ++i)
    {
      bool is_word = ((*ops[i].sym >= 'A') && (*ops[i].sym <= 'Z'))
                  || ((*ops[i].sym >= 'a') && (*ops[i].sym <= 'z'));
      if (is_word ? scf->CheckKeyword(ops[i].sym) : scf->CheckSymbol(ops[i].sym))
      {
        op = ops[i].op;
        break;
      }
    }
    if (op == BINOP_NONE)  break;

    OExpr * right = (this->*parse_next)();
    OExpr * res = CreateBinExpr(op, left, right);
    if (!res) return FreeLeftRight(left, right);
    left = res;
  }
  return left;
}
