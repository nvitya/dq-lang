/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    attributes.cpp
 * authors: nvitya
 * created: 2026-04-22
 * brief:   Attributes
 */

#include "attributes.h"
#include "errorcodes.h"
#include "dqc.h"

void OAttr::Reset()
{
  flags = 0;
  optlevel.reset();
  align_value = 0;
  external_linkage_name = "";
  external_module_name = "";
  export_linkage_name = "";
  section_name = "";
}

void OAttr::CheckInvalidAttributes(EAttrTarget atarget)
{
  if (IsSet(ATTF_NOREAD) && IsSet(ATTF_NOWRITE))
  {
    g_compiler->Error(DQERR_ATTR_CONFLICT, "[[noread]] and [[nowrite]]", &scpos);
  }
  if (!external_module_name.empty() && (ATGT_FUNCTION != atarget))
  {
    g_compiler->Error(DQERR_ATTR_INVALID_TARGET, "external module argument",
                      AttrTargetName(atarget), &scpos);
  }

  CheckAttrAllowed(ATTF_EXTERNAL, atarget, ATGT_FUNCTION | ATGT_GLOBAL_VAR);
  CheckAttrAllowed(ATTF_EXPORT,   atarget, ATGT_FUNCTION | ATGT_GLOBAL_VAR | ATGT_GLOBAL_CONST);
  CheckAttrAllowed(ATTF_CEXPORT,  atarget, ATGT_FUNCTION | ATGT_GLOBAL_VAR | ATGT_GLOBAL_CONST);
  CheckAttrAllowed(ATTF_USED,     atarget, ATGT_FUNCTION | ATGT_GLOBAL_VAR | ATGT_GLOBAL_CONST);
  CheckAttrAllowed(ATTF_ALIGN,    atarget, ATGT_GLOBAL_VAR | ATGT_GLOBAL_CONST | ATGT_STRUCT_MEMBER);
  CheckAttrAllowed(ATTF_SECTION,  atarget, ATGT_FUNCTION | ATGT_GLOBAL_VAR | ATGT_GLOBAL_CONST);
  CheckAttrAllowed(ATTF_OVERLOAD, atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_PACKED,   atarget, ATGT_COMPOUND_TYPE);
  CheckAttrAllowed(ATTF_OVERRIDE, atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_VIRTUAL,  atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_ABSTRACT, atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_FINAL,    atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_VOLATILE, atarget, ATGT_GLOBAL_VAR | ATGT_STRUCT_MEMBER);
  CheckAttrAllowed(ATTF_NOREAD,   atarget, ATGT_GLOBAL_VAR | ATGT_STRUCT_MEMBER);
  CheckAttrAllowed(ATTF_NOWRITE,  atarget, ATGT_GLOBAL_VAR | ATGT_STRUCT_MEMBER);
  CheckAttrAllowed(ATTF_NOWARN,   atarget, ATGT_FUNCTION | ATGT_GLOBAL_VAR | ATGT_GLOBAL_CONST | ATGT_STRUCT_MEMBER | ATGT_COMPOUND_TYPE | ATGT_STATEMENT);
  CheckAttrAllowed(ATTF_OPTIMIZE, atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_INLINE,   atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_ALWAYS_INLINE, atarget, ATGT_FUNCTION);
  CheckAttrAllowed(ATTF_NOINLINE, atarget, ATGT_FUNCTION);
  if (IsSet(ATTF_WEAK) && (ATGT_FUNCTION != atarget))
  {
    g_compiler->Error(DQERR_ATTR_INVALID_TARGET, AttrName(ATTF_WEAK), AttrTargetName(atarget), &scpos);
  }
  if (IsSet(ATTF_IRQ) && (ATGT_FUNCTION != atarget))
  {
    g_compiler->Error(DQERR_ATTR_INVALID_TARGET, AttrName(ATTF_IRQ), AttrTargetName(atarget), &scpos);
  }
  if (IsSet(ATTF_ASM) && (ATGT_FUNCTION != atarget))
  {
    g_compiler->Error(DQERR_ATTR_INVALID_TARGET, AttrName(ATTF_ASM), AttrTargetName(atarget), &scpos);
  }
}

void OAttr::CheckAttrAllowed(EAttrFlag aflag, EAttrTarget atarget, uint32_t allowed_target_mask)
{
  if ( (flags & aflag) && (0 == (atarget & allowed_target_mask)) )
  {
    g_compiler->Warning(DQWARN_ATTR_IGNORED_FOR, AttrName(aflag), AttrTargetName(atarget), &scpos);
  }
}

//--------------------------------------

string AttrName(EAttrFlag aflag)
{
  switch (aflag)
  {
    case ATTF_ALIGN:         return "align";
    case ATTF_VOLATILE:      return "volatile";
    case ATTF_OVERLOAD:      return "overload";
    case ATTF_PACKED:        return "packed";
    case ATTF_EXTERNAL:      return "external";
    case ATTF_EXPORT:        return "export";
    case ATTF_CEXPORT:       return "cexport";
    case ATTF_USED:          return "used";
    case ATTF_SECTION:       return "section";
    case ATTF_VIRTUAL:       return "virtual";
    case ATTF_OVERRIDE:      return "override";
    case ATTF_ABSTRACT:      return "abstract";
    case ATTF_FINAL:         return "final";
    case ATTF_NOWARN:        return "nowarn";
    case ATTF_INLINE:        return "inline";
    case ATTF_ALWAYS_INLINE: return "always_inline";
    case ATTF_OPTIMIZE:      return "optimize";
    case ATTF_NOINLINE:      return "noinline";
    case ATTF_IRQ:           return "irq";
    case ATTF_ASM:           return "asm";
    case ATTF_WEAK:          return "weak";
    case ATTF_NOREAD:        return "noread";
    case ATTF_NOWRITE:       return "nowrite";

    default:                 return "ATTR_"+to_string(aflag);
  }
}

string AttrTargetName(EAttrTarget atarget)
{
  switch (atarget)
  {
    case ATGT_FUNCTION:      return "function";
    case ATGT_GLOBAL_VAR:    return "global variable";
    case ATGT_GLOBAL_CONST:  return "global constant";
    case ATGT_STRUCT_MEMBER: return "struct member";
    case ATGT_COMPOUND_TYPE: return "struct/object";
    case ATGT_STATEMENT:     return "statement";

    default:                 return "ATGT_"+to_string(atarget);
  }
}
