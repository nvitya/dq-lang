/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    errorcodes.h
 * authors: nvitya
 * created: 2026-03-13
 * brief:   DQ Compiler Error/Warning/Hint codes
 */

#pragma once

// Same structure with different names so the call Error() with warning symbol produces an error

struct TDiagDefErr
{
  const char *  strid;
  const char *  text;
};

#define DEF_DQ_ERR(asym, astrid, atxt) \
  inline constexpr TDiagDefErr asym { astrid, atxt }

struct TDiagDefWarn
{
  const char *  strid;
  const char *  text;
};

#define DEF_DQ_WARN(asym, astrid, atxt) \
  inline constexpr TDiagDefWarn asym { astrid, atxt }

struct TDiagDefHint
{
  const char *  strid;
  const char *  text;
};

#define DEF_DQ_HINT(asym, astrid, atxt) \
  inline constexpr TDiagDefHint asym { astrid, atxt }

//-----------------------------------------------------------------------------
// ERRORS
//-----------------------------------------------------------------------------

DEF_DQ_ERR(DQERR_ID_EXP_AFTER,                     "IdExpected",             "Identifier is expected after \"$1\"");
DEF_DQ_ERR(DQERR_VARNAME_EXP_AFTER,                "VarNameExpected",        "Variable name is expected after \"$1\"");
DEF_DQ_ERR(DQERR_KW_OR_ID_MISSING,                 "KeywordOrIdMissing",     "Keyword or identifier is missing");

DEF_DQ_ERR(DQERR_MISSING_SEMICOLON,                "Semicolon",              "\";\" is missing");
DEF_DQ_ERR(DQERR_MISSING_SEMICOLON_TO_CLOSE,       "Semicolon",              "\";\" is missing to close the $1");
DEF_DQ_ERR(DQERR_MISSING_SEMICOLON_AFTER,          "Semicolon",              "\";\" is missing after $1");
DEF_DQ_ERR(DQERR_MISSING_COMMA,                    "MissingComma",           "\",\" is missing");
DEF_DQ_ERR(DQERR_MISSING_COMMA_IN,                 "MissingComma",           "\",\" is missing in $1");
DEF_DQ_ERR(DQERR_MISSING_ASSIGN_FOR,               "MissingAssign",          "Missing assignment \"=\" for \"$1\"");

DEF_DQ_ERR(DQERR_MISSING_OPEN_PAREN,               "OpenParen",              "Open parenthesis \"(\" is missing");
DEF_DQ_ERR(DQERR_MISSING_OPEN_PAREN_FOR,           "OpenParen",              "Open parenthesis \"(\" is missing for $1");
DEF_DQ_ERR(DQERR_MISSING_OPEN_PAREN_AFTER,         "OpenParen",              "Open parenthesis \"(\" is missing after \"$1\"");
DEF_DQ_ERR(DQERR_MISSING_CLOSE_PAREN,              "CloseParen",             "Closing parenthesis \")\" is missing");
DEF_DQ_ERR(DQERR_MISSING_CLOSE_PAREN_FOR,          "CloseParen",             "Closing parenthesis \")\" is missing for $1");
DEF_DQ_ERR(DQERR_MISSING_CLOSE_PAREN_AFTER,        "CloseParen",             "Closing parenthesis \")\" is missing after \"$1\"");

DEF_DQ_ERR(DQERR_MISSING_CLOSE_BRACKET_FOR,        "CloseBracket",           "Closing square bracket \"]\" is missing for $1");
DEF_DQ_ERR(DQERR_MISSING_CLOSE_BRACKET_AFTER,      "CloseBracket",           "Closing square bracket \"]\" is missing after $1");
DEF_DQ_ERR(DQERR_MISSING_ATTR_CLOSE_AFTER,         "AttrClose",              "Attribute closer \"]]\" is missing after \"$1\"");

DEF_DQ_ERR(DQERR_LIT_HEXNUM,                       "HexLiteral",             "Hexadecimal literal error");
DEF_DQ_ERR(DQERR_LIT_STRING,                       "StrLiteral",             "String literal error");
DEF_DQ_ERR(DQERR_LIT_FLOAT,                        "FloatLiteral",           "Floating point literal error");
DEF_DQ_ERR(DQERR_LIT_INT,                          "IntLiteral",             "Integer literal error");

DEF_DQ_ERR(DQERR_SIZE_SPEC,                        "SizeSpec",               "$1 size must be a positive integer");
DEF_DQ_ERR(DQERR_ARRAY_SIZESPEC,                   "ArraySizeSpec",          "Array size (or \"]\" is expected");
DEF_DQ_ERR(DQERR_ARRAY_CONSTEXPR,                  "ArrayConstExpr",         "Array constant expression error");

DEF_DQ_ERR(DQERR_NOT_IMPLEMENTED_YET,              "NotImplementedYet",      "$1 is not implemented yet");
DEF_DQ_ERR(DQERR_NOT_SUPPORTED,                    "NotSupported",           "$1 is not supported");
DEF_DQ_ERR(DQERR_OBJ_CTOR_CALL_OR_DEFERRED,         "ObjCtorCallOrDeferred",  "Embedded object construction requires \"()\" or deferred construction marker \"..\"");
DEF_DQ_ERR(DQERR_EXCEPTIONS_DISABLED,              "ExceptionsDisabled",     "Exception handling is disabled; use --exceptions or exceptions = true");
DEF_DQ_ERR(DQERR_DYNSTRINGS_DISABLED,              "DynStringsDisabled",     "Dynamic strings are disabled; use --dynstrings or dynstrings = true");

DEF_DQ_ERR(DQERR_OP_INVALID_FOR,                   "OpInvalid",              "Operation \"$1\" is invalid for $2");
DEF_DQ_ERR(DQERR_OP_UNHANDLED_FOR,                 "OpUnhandled",            "Unhandled operation \"$1\" for $2");

DEF_DQ_ERR(DQERR_STMTBLK_START_MISSING,            "StmtBlockStartMissing",  "Statement block start ({ or :) is missing");
DEF_DQ_ERR(DQERR_STMTBLK_CLOSE_MISSING,            "StmtBlockCloseMissing",  "Statement block closer \"$1\" is missing");
DEF_DQ_ERR(DQERR_STMTBLK_CLOSE_MISMATCH,           "StmtBlockCloseMismatch", "Statement block closer \"$1\" expected, got \"$2\"");
DEF_DQ_ERR(DQERR_STMT_UNKNOWN,                     "StmtUnknown",            "Unknown statement or function \"$1\"");
DEF_DQ_ERR(DQERR_STMT_INVALID,                     "StmtInvalid",            "Invalid statement \"$1\"");
DEF_DQ_ERR(DQERR_STMT_ASSIGN_OR_FCALL_EXP,         "StmtAssignOrFCallExp",   "Assignment statement or function call expected");

DEF_DQ_ERR(DQERR_EXPR_EXPECTED,                    "Expression",             "Expression expected");
DEF_DQ_ERR(DQERR_EXPR_UNEXPECTED_CHAR,             "ExprUnexpectedChar",     "Unexpected character \"$1\" in expression");
DEF_DQ_ERR(DQERR_EXPR_WRONG_VALUE_FOR,             "ExprWrongValue",         "Wrong value expression for \"$1\"");
DEF_DQ_ERR(DQERR_EXPR_INITVALUE,                   "ExprInitValue",          "Initial value expression error");
DEF_DQ_ERR(DQERR_EXPR_INITVALUE_FOR,               "ExprInitValue",          "Initial value expression error for \"$1\"");

DEF_DQ_ERR(DQERR_INT_CONSTEXPR_ERROR,              "IntConstExpr",           "Integer constant expressions error");
DEF_DQ_ERR(DQERR_BOOL_CONSTEXPR_ERROR,             "BoolConstExpr",          "Boolean constant expressions error");
DEF_DQ_ERR(DQERR_FLOAT_CONSTEXPR_ERROR,            "FloatConstExpr",         "Floating point constant expressions error");
DEF_DQ_ERR(DQERR_CONSTEXPR_ERROR,                  "ConstExpr",              "$1 constant expressions error");
DEF_DQ_ERR(DQERR_CONSTEXPR_INVALID_FOR,            "ConstExprInvalid",       "Invalid constant expression for \"$1\"");
DEF_DQ_ERR(DQERR_CONST_DYNSTR,                      "ConstDynStr",            "Constants cannot have dynamic string type \"str\"; use \"rostr\" instead");
DEF_DQ_ERR(DQERR_CONSTEXPR_NONCONST_SYM,           "ConstExprNonConstVs",    "Non-constant symbol \"$1\" in $2 constant expression");

DEF_DQ_ERR(DQERR_MODULE_STATEMENT_EXPECTED,        "ModStatementExpected",   "Module statement keyword expected");
DEF_DQ_ERR(DQERR_MODULE_STATEMENT_UNKNOWN,         "ModStatementUnknown",    "Unknown module statement \"$1\"");
DEF_DQ_ERR(DQERR_USE_ARTIFACT_MISSING,             "UseArtifactMissing",     "Module \"$1\" requires missing compiled artifact \"$2\"");
DEF_DQ_ERR(DQERR_USE_INTERFACE_LOAD,               "UseInterfaceLoad",       "Can not load module interface from \"$1\": $2");
DEF_DQ_ERR(DQERR_USE_NAMESPACE_CONFLICT,           "UseNamespaceConflict",   "Module namespace \"$1\" is already defined");
DEF_DQ_ERR(DQERR_USE_MODIFIER_CONFLICT,           "UseModifierConflict",    "Conflicting modifiers in use statement: $1");
DEF_DQ_ERR(DQERR_USE_SYMBOL_UNKNOWN,              "UseSymbolUnknown",       "Module \"$1\" has no public symbol \"$2\"");
DEF_DQ_ERR(DQERR_METHOD_USE_INVALID,               "MethodUseInvalid",       "Invalid method-body use: $1");
DEF_DQ_ERR(DQERR_USE_SOURCE_MISSING,               "UseSourceMissing",       "Module \"$1\" requires source file \"$2\" to regenerate \"$3\"");
DEF_DQ_ERR(DQERR_USE_REGEN_FAILED,                 "UseRegenFailed",         "Can not regenerate module \"$1\" from \"$2\": $3");
DEF_DQ_ERR(DQERR_USE_CYCLE,                        "UseCycle",               "Module use cycle: $1");
DEF_DQ_ERR(DQERR_PACKAGE_NOT_FOUND,                "PackageNotFound",        "Package \"$1\" was not found in package search roots");
DEF_DQ_ERR(DQERR_MODULE_NOT_FOUND,                 "ModuleNotFound",         "Module \"$1\" source file \"$2\" was not found");
DEF_DQ_ERR(DQERR_MODULE_ROOT_PACKAGE_REQUIRED,    "ModuleRootPackageRequired", "Root-relative import \"$1\" requires a configured package");
DEF_DQ_ERR(DQERR_USE_PATH_CLOSE,                 "UsePathClose",           "Closing brace missing after use module path expression");
DEF_DQ_ERR(DQERR_MODULE_PATH_INVALID,              "ModulePathInvalid",      "Invalid module path \"$1\"");
DEF_DQ_ERR(DQERR_MODULE_ROOT_INVALID,              "ModuleRootInvalid",      "Invalid module root: $1");

DEF_DQ_ERR(DQERR_ATTR_NAME_EXPECTED,               "AttrNameMissing",        "Attribute name expected after \"[[\"");
DEF_DQ_ERR(DQERR_ATTR_UNKNOWN,                     "AttrUnknown",            "Unknown attribute \"$1\"");
DEF_DQ_ERR(DQERR_ATTR_SEPARATOR,                   "AttrSeparator",          "\",\" or \"]]\" expected in the attribute list");
DEF_DQ_ERR(DQERR_ATTR_PAREN_NOT_ALLOWED,           "AttrNoArgs",             "Attribute \"$1\" does not take arguments");
DEF_DQ_ERR(DQERR_ATTR_ARG_INT,                     "AttrArgInt",             "Attribute \"$1\" expects an integer literal argument");
DEF_DQ_ERR(DQERR_ATTR_ARG_POSITIVE_INT,            "AttrArgPosInt",          "Attribute \"$1\" expects a positive integer argument");
DEF_DQ_ERR(DQERR_ATTR_ARG_STRING,                  "AttrArgString",          "Attribute \"$1\" expects a string literal argument");
DEF_DQ_ERR(DQERR_ATTR_OPTIMIZE,                    "AttrOptimize",           "Expected optimization level '0', '1', '2', '3', 's' or 'z'");
DEF_DQ_ERR(DQERR_ATTR_CONFLICT,                    "AttrConflict",           "Conflicting attributes: $1");
DEF_DQ_ERR(DQERR_ATTR_INVALID_TARGET,              "AttrInvalidTarget",      "Attribute \"$1\" is not valid for $2");
DEF_DQ_ERR(DQERR_ACCESS_NO_READ,                    "AccessNoRead",           "Access to \"$1\" is forbidden by [[noread]]");
DEF_DQ_ERR(DQERR_ACCESS_NO_WRITE,                   "AccessNoWrite",          "Assignment to \"$1\" is forbidden by [[nowrite]]");
DEF_DQ_ERR(DQERR_ASM_FUNC_BODY,                    "AsmFuncBody",            "Attribute [[asm]] requires a colon-delimited function body closed by \"endfunc\"");
DEF_DQ_ERR(DQERR_ASM_INLINE_TARGET,                 "AsmInlineTarget",        "Inline assembly is not supported for target \"$1\"");
DEF_DQ_ERR(DQERR_ASM_INLINE_USAGE,                  "AsmInlineUsage",         "Invalid inline-assembly function: $1");
DEF_DQ_ERR(DQERR_ASM_HINT_SYNTAX,                   "AsmHintSyntax",          "Invalid inline-assembly hint syntax: $1");
DEF_DQ_ERR(DQERR_ASM_HINT_UNKNOWN,                  "AsmHintUnknown",         "Unknown inline-assembly hint \"$1\"");
DEF_DQ_ERR(DQERR_ASM_OPERAND_UNKNOWN,               "AsmOperandUnknown",      "Unknown inline-assembly operand \"$1\"");
DEF_DQ_ERR(DQERR_ASM_OPERAND_CONFLICT,              "AsmOperandConflict",     "Conflicting inline-assembly hints for operand \"$1\"");
DEF_DQ_ERR(DQERR_ASM_OPERAND_TYPE,                  "AsmOperandType",         "Invalid inline-assembly operand type for \"$1\"");
DEF_DQ_ERR(DQERR_ASM_SYMBOL_UNKNOWN,                "AsmSymbolUnknown",       "Unknown inline-assembly symbol \"$1\"");
DEF_DQ_ERR(DQERR_ASM_IMMEDIATE_CONST,               "AsmImmediateConst",      "Inline-assembly argument \"$1\" must be a compile-time integer constant");
DEF_DQ_ERR(DQERR_ASM_FUNC_REF,                      "AsmFuncRef",             "Inline-assembly function \"$1\" cannot be used as a function reference");

DEF_DQ_ERR(DQERR_TYPE_SPECIFIER_EXPECTED,          "TypeSpecExpected",       "Type specifier \":\" is expected");
DEF_DQ_ERR(DQERR_TYPE_SPECIFIER_EXP_AFTER,         "TypeSpecExpected",       "Type specifier \":\" is expected after \"$1\"");
DEF_DQ_ERR(DQERR_TYPE_INFER_INIT_REQUIRED,          "TypeInfer",              "Type inference for \"$1\" requires an initializer");
DEF_DQ_ERR(DQERR_TYPE_INFER_UNSUPPORTED,            "TypeInfer",              "Type \"$2\" cannot be inferred for \"$1\"");
DEF_DQ_ERR(DQERR_TYPE_INFER_AUTOFREE_NEW,            "AutoFreeInference",      "Cannot combine \"?\" type inference with \"new autofree\" for \"$1\": omit \"?\" or use \"autofree ?\"");
DEF_DQ_ERR(DQERR_TYPE_UNKNOWN,                     "TypeUnknown",            "Type \"$1\" is unknown");
DEF_DQ_ERR(DQERR_TYPE_ID_EXP,                      "TypeIdExpected",         "Type identifier is expected");
DEF_DQ_ERR(DQERR_TYPE_ALREADY_DEFINED,             "TypeAlreadyDef",         "Type \"$1\" is already defined");
DEF_DQ_ERR(DQERR_TYPE_ALREADY_DEFINED_IN,          "TypeAlreadyDef",         "Type \"$1\" is already defined in scope \"$2\"");
DEF_DQ_ERR(DQERR_TYPE_ASSIGN_TO_CONST,             "TypeAssignToConst",      "Assignment target \"$1\" is constant");
DEF_DQ_ERR(DQERR_ENUM_EMPTY,                       "EnumEmpty",              "Enum \"$1\" must declare at least one item");
DEF_DQ_ERR(DQERR_ENUM_STORAGE_TYPE,                "EnumStorageType",        "Invalid enum storage type");
DEF_DQ_ERR(DQERR_ENUM_ITEM_DUPLICATE,              "EnumItemDuplicate",      "Duplicate enum item \"$1\"");
DEF_DQ_ERR(DQERR_ENUM_VALUE_DUPLICATE,             "EnumValueDuplicate",     "Duplicate enum value for \"$1\"");
DEF_DQ_ERR(DQERR_ENUM_VALUE_CONST_EXPR,            "EnumValueConstExpr",     "Enum value for \"$1\" must be a compile-time integer constant");
DEF_DQ_ERR(DQERR_ENUM_VALUE_RANGE,                 "EnumValueRange",         "Enum value for \"$1\" does not fit storage type \"$2\"");
DEF_DQ_ERR(DQERR_ENUM_VALUE_ORDER,                 "EnumValueOrder",         "Enum value for \"$1\" is smaller than the previous value");
DEF_DQ_ERR(DQERR_ENUM_TYPE_INFER,                  "EnumTypeInfer",          "Enum type cannot be inferred for \"$1\"");

DEF_DQ_ERR(DQERR_TYPEMISM,                         "TypeMismatch",           "Type mismatch: \"$1\" = \"$2\"");
DEF_DQ_ERR(DQERR_TYPEMISM_FOR_OP,                  "TypeMismatchOp",         "Type mismatch for operation: \"$1\" $2 \"$3\"");
DEF_DQ_ERR(DQERR_PTR_TYPEMISM,                     "TypeMismatchPtr",        "Pointer type mismatch: \"$1\" = \"$2\"");
DEF_DQ_ERR(DQERR_TYPEMISM_STMT_ASSIGN,             "TypeMismatchAssign",     "$1 type mismatch: \"$2\" = \"$3\"");
DEF_DQ_ERR(DQERR_LVALUE_NOT_WRITEABLE,             "NotWriteable",           "The left side of the assignment \"=\" must be writable");
DEF_DQ_ERR(DQERR_TYPE_EXPECTED,                    "TypeExpected",           "\"$1\" type expected, got \"$2\"");
DEF_DQ_ERR(DQERR_TYPE_FLOAT_EXPECTED_FOR,          "TypeFloatExpected",      "float type expected for \"$1\", got \"$2\"");
DEF_DQ_ERR(DQERR_CAST_INVALID,                     "CastInvalid",            "Invalid explicit cast: \"$2($1)\"");
DEF_DQ_ERR(DQERR_CAST_FLOAT_TO_INT,                "CastFloatToInt",         "Invalid float-to-int cast: use round(), ceil(), or floor() instead of \"$2($1)\"");
DEF_DQ_ERR(DQERR_CAST_PTR_WIDTH_MISM,              "CastPtrWidth",           "Pointer cast requires an exact pointer-width integer type, got \"$1\"");
DEF_DQ_ERR(DQERR_CAST_PTR_CONST_RANGE,             "CastPtrConstRange",      "Integer constant \"$1\" does not fit the target pointer width");

DEF_DQ_ERR(DQERR_LEN_INVALID_TYPE,                 "InvalidLenType",         "len() requires an array, slice, or embstr, got \"$1\"");

DEF_DQ_ERR(DQERR_TYPE_NO_MEMBERS,                  "TypeNoMembers",          "Member access \".\" requires a compound value or a ^compound pointer");
DEF_DQ_ERR(DQERR_PTR_OPAQUE_USAGE,                 "PointerOpaque",          "Opaque \"pointer\" must be cast to a typed pointer before $1");
DEF_DQ_ERR(DQERR_MEMBER_NAME_EXPECTED,             "MemberNameExpected",     "Member name expected after \".\"");
DEF_DQ_ERR(DQERR_MEMBER_UNKNOWN,                   "MemberUnknown",          "Unknown member \"$1\" in type \"$1\"");
DEF_DQ_ERR(DQERR_STRUCT_MBID_EXPECTED,             "StructMemberId",         "Member id or \"enstruct\" expected");
DEF_DQ_ERR(DQERR_UNION_MBID_EXPECTED,              "UnionMemberId",          "Member id or \"endunion\" expected");
DEF_DQ_ERR(DQERR_UNION_EMPTY,                      "UnionEmpty",             "Union \"$1\" must declare at least one member");
DEF_DQ_ERR(DQERR_UNION_MEMBER_TYPE,                "UnionMemberType",        "Type \"$1\" does not have trivial union storage");

DEF_DQ_ERR(DQERR_PROPERTY_ACCESSOR_REQUIRED,       "PropertyAccessorRequired", "A property requires a read or write accessor");
DEF_DQ_ERR(DQERR_PROPERTY_SPECIFIER_DUPLICATE,     "PropertySpecifierDuplicate", "Duplicate property specifier \"$1\"");
DEF_DQ_ERR(DQERR_PROPERTY_SPECIFIER_ORDER,         "PropertySpecifierOrder", "Property specifier \"$1\" is out of order");
DEF_DQ_ERR(DQERR_PROPERTY_DEFAULT_INDEXED,         "PropertyDefaultIndexed", "Only indexed properties may be default");
DEF_DQ_ERR(DQERR_PROPERTY_ACCESSOR_UNKNOWN,        "PropertyAccessorUnknown", "Unknown property accessor \"$1\"");
DEF_DQ_ERR(DQERR_PROPERTY_ACCESSOR_TYPE,           "PropertyAccessorType",   "Property accessor \"$1\" has an incompatible type");
DEF_DQ_ERR(DQERR_PROPERTY_ACCESSOR_SIGNATURE,      "PropertyAccessorSignature", "Property accessor \"$1\" has an incompatible signature");
DEF_DQ_ERR(DQERR_PROPERTY_ACCESSOR_MODE,           "PropertyAccessorMode",   "Property accessor \"$1\" has an incompatible parameter mode");
DEF_DQ_ERR(DQERR_PROPERTY_INDEXED_ACCESSOR_METHOD, "PropertyIndexedAccessorMethod", "Indexed property accessor \"$1\" must be a method");
DEF_DQ_ERR(DQERR_PROPERTY_WRITE_ONLY,              "PropertyWriteOnly",      "Property \"$1\" is write-only");
DEF_DQ_ERR(DQERR_PROPERTY_READ_ONLY,               "PropertyReadOnly",       "Property \"$1\" is read-only");
DEF_DQ_ERR(DQERR_PROPERTY_NOT_ADDRESSABLE,         "PropertyNotAddressable", "Property \"$1\" is not addressable");

DEF_DQ_ERR(DQERR_NS_NAME_EXPECTED,                 "NsName",                 "Namespace name expected after \"@\"");
DEF_DQ_ERR(DQERR_NS_UNKNOWN,                       "NsUnknown",              "Unknown namespace \"$1\"");
DEF_DQ_ERR(DQERR_DOT_MISSING_AFTER_NS_NAME,        "NsDot",                  "Dot \".\" is missing after the namespace name");

DEF_DQ_ERR(DQERR_VS_UNKNOWN,                       "VsUnknown",              "Unknown symbol \"$1\"");
DEF_DQ_ERR(DQERR_VS_UNKNOWN_IN_NAMESPACE,          "NsVsUnknown",            "Unknown symbol \"$1\" in namespace \"$2\"");
DEF_DQ_ERR(DQERR_OBJ_VS_IN_MODULE_NS,              "ObjVsInModuleNs",        "Symbol \"$1\" is not available in object method scope but available in module-root. Use \"$2\" to access it.");
DEF_DQ_ERR(DQERR_VAR_UNKNOWN,                      "VarUnknown",             "Unknown variable \"$1\"");
DEF_DQ_ERR(DQERR_VS_ALREADY_DECL_SCOPE,            "VsAlreadyDecl",          "Symbol \"$1\" is already defined in scope \"$2\"");
DEF_DQ_ERR(DQERR_VS_ALREADY_DECL_TYPE,             "VsAlreadyDecl",          "Symbol \"$1\" is already declared with type \"$2\"");
DEF_DQ_ERR(DQERR_OVERLOAD_MIXED_DECL,              "OverloadMixedDecl",      "Function \"$1\" cannot mix overloaded and non-overloaded declarations");
DEF_DQ_ERR(DQERR_OVERLOAD_RETURN_TYPE,             "OverloadReturnType",     "Function \"$1\" overloads must have the same return type");
DEF_DQ_ERR(DQERR_OVERLOAD_DUP_SIGNATURE,           "OverloadDupSignature",   "Function \"$1\" already has an overloaded variant with the same signature");
DEF_DQ_ERR(DQERR_OVERLOAD_NO_MATCH,                "OverloadNoMatch",        "No overload of function \"$1\" matches the use");
DEF_DQ_ERR(DQERR_OVERLOAD_AMBIGUOUS,               "OverloadAmbiguous",      "Overloaded function \"$1\" is ambiguous");
DEF_DQ_ERR(DQERR_GLOBALVAR_INITVALUE,              "GlobVarInitvalue",       "Invalid initialization value for the global variable \"$1\"");
DEF_DQ_ERR(DQERR_VAR_NOT_INITIALIZED,              "VarNotInit",             "Accessing uninitialized variable \"$1\"");
DEF_DQ_ERR(DQERR_MARK_INIT_TARGET,                 "MarkInitTarget",         "MarkInit() requires a single writable variable name");
DEF_DQ_ERR(DQERR_REF_LOCAL_INIT_REQUIRED,          "RefLocalInit",           "Local ref \"$1\" requires an initializer");
DEF_DQ_ERR(DQERR_REF_LOCAL_BIND_TARGET,            "RefLocalBind",           "Local ref \"$1\" must bind to an addressable writable variable");
DEF_DQ_ERR(DQERR_REF_LOCAL_TYPE_INFER,             "RefLocalTypeInfer",      "Local ref \"$1\" type cannot be inferred");
DEF_DQ_ERR(DQERR_REF_LOCAL_TYPE_MISM,              "RefLocalType",           "Local ref \"$1\" type mismatch: \"$2\" = \"$3\"");
DEF_DQ_ERR(DQERR_REF_LOCAL_MODE_UNSUPPORTED,       "RefLocalMode",           "Local \"$1\" declarations are not supported");
DEF_DQ_ERR(DQERR_REF_ASSIGN_READONLY,              "RefReadonly",            "Assignment target \"$1\" is read-only");
DEF_DQ_ERR(DQERR_REFOUT_READ_BEFORE_WRITE,         "RefOutRead",             "Output-only reference \"$1\" is read before assignment");

DEF_DQ_ERR(DQERR_ARR_ELEMCOUNT_MISM,               "ArrElemCount",           "Array element count mismatch: expected $1, got $2");  // for array literal definitions
DEF_DQ_ERR(DQERR_ARR_ELEM_TYPE_MISM,               "ArrElemType",            "Array element type mismatch: expected \"$1\", got \"$2\"");
DEF_DQ_ERR(DQERR_ARR_SIZE_MISM,                    "ArrSize",                "Array size mismatch: expected $1, got $2");
DEF_DQ_ERR(DQERR_STRUCT_INIT_CONTEXT,               "StructInitContext",      "Struct initializer requires a contextual struct type");
DEF_DQ_ERR(DQERR_STRUCT_INIT_COMMA,                 "StructInitComma",        "Comma expected in struct initializer");
DEF_DQ_ERR(DQERR_STRUCT_INIT_TRAILING_COMMA,        "StructInitTrailingComma", "Trailing comma is not allowed in struct initializer");
DEF_DQ_ERR(DQERR_STRUCT_INIT_FILL_FINAL,            "StructInitFillFinal",    "The struct initializer '?' must be the final entry");
DEF_DQ_ERR(DQERR_STRUCT_INIT_FILL_REPEATED,         "StructInitFillRepeated", "The struct initializer '?' may only appear once");
DEF_DQ_ERR(DQERR_STRUCT_INIT_FILL_REDUNDANT,        "StructInitFillRedundant", "The struct initializer '?' is redundant because no fields are missing");
DEF_DQ_ERR(DQERR_STRUCT_INIT_UNKNOWN_FIELD,         "StructInitUnknownField", "Unknown field \"$1\" in struct \"$2\"");
DEF_DQ_ERR(DQERR_STRUCT_INIT_DUP_FIELD,             "StructInitDuplicateField", "Field \"$1\" is initialized more than once");
DEF_DQ_ERR(DQERR_STRUCT_INIT_EXCESS,                "StructInitExcess",       "Too many positional values for struct \"$1\"");
DEF_DQ_ERR(DQERR_STRUCT_INIT_MISSING,               "StructInitMissing",      "Missing initializer for field \"$1\" of struct \"$2\"");
DEF_DQ_ERR(DQERR_ARR_SLICE_CONVERSION,             "ArrSlice",               "Cannot convert non-variable array to slice");
DEF_DQ_ERR(DQERR_EMBSTR_SIZE_EXPECTED,               "EmbStrSizeExpected",       "embstr size expected, example: embstr(n)");
DEF_DQ_ERR(DQERR_EMBSTR_SIZE_INVALID,                "EmbStrSizeInvalid",        "Invalid embstr size, it must be a positive integer");
DEF_DQ_ERR(DQERR_EMBSTR_CONSTEXPR,                   "EmbStrConstExpr",          "EmbStr constant expression error: string literal expected");
DEF_DQ_ERR(DQERR_EMBSTR_CONVERSION,                  "EmbStrConversion",         "Invalid EmbStr conversion");  // used with custom text

DEF_DQ_ERR(DQERR_PTRARITH_TYPE,                    "PtrArithType",           "Pointer arithmetic requires an integer offset, got \"$1\"");

DEF_DQ_ERR(DQERR_VARARGS_NOT_ALLOWED,              "VarargsNotAllowed",      "Variadic \"...\" is only allowed on [[external]] functions");
DEF_DQ_ERR(DQERR_VARARGS_ALONE,                    "VarargsAlone",           "Variadic functions must have at least one named parameter before '...'");

DEF_DQ_ERR(DQERR_FUNCPAR_NAME_EXP,                 "FuncParNameExpected",    "Function parameter name expected");
DEF_DQ_ERR(DQERR_FUNCPAR_NAME_INVALID,             "FuncParNameInvalid",     "Invalid function parameter name \"$1\"");
DEF_DQ_ERR(DQERR_FUNCPAR_DEFAULT_ORDER,            "FuncParDefaultOrder",    "Function parameter \"$1\" without default value cannot follow defaulted parameters");
DEF_DQ_ERR(DQERR_FUNCPAR_DEFAULT_TYPE,             "FuncParDefaultType",     "Function parameter \"$1\" default value is not supported for type \"$2\"");
DEF_DQ_ERR(DQERR_FUNCPAR_DEFAULT_REF,              "FuncParDefaultRef",      "Reference parameter \"$1\" cannot have a default value");
DEF_DQ_ERR(DQERR_FUNC_RETTYPE_EXPECTED,            "FuncRettypeExpected",    "Function return type identifier expected after \"->\"");
DEF_DQ_ERR(DQERR_FUNC_NO_BODY_ALLOWED_AFTER,       "FuncNoBodyAllowed",      "Function body is not allowed after $1");
DEF_DQ_ERR(DQERR_FUNC_BODY_OR_FORWARD_EXPECTED,    "FuncBodyOrForward",      "Function body \":\" or forward declaration marker \"..\" is expected");
DEF_DQ_ERR(DQERR_STRUCT_BODY_OR_FORWARD_EXPECTED,  "StructBodyOrForward",    "Struct body \":\" or forward declaration marker \"..\" is expected");
DEF_DQ_ERR(DQERR_OBJECT_BODY_OR_FORWARD_EXPECTED,  "ObjectBodyOrForward",    "Object body \":\" or forward declaration marker \"..\" is expected");
DEF_DQ_ERR(DQERR_UNION_BODY_OR_FORWARD_EXPECTED,   "UnionBodyOrForward",     "Union body \":\" or forward declaration marker \"..\" is expected");
DEF_DQ_ERR(DQERR_FUNC_RESULT_NOT_SET,              "FuncResultNotSet",       "Function \"$1\" result is not set");
DEF_DQ_ERR(DQERR_FUNC_RESULT_SPECIFIED,            "FuncResultSet",          "Function \"$1\" result is set for function returning no value");
DEF_DQ_ERR(DQERR_FUNC_FORWARD_NOT_DEFINED,         "FuncForwardNotDefined",  "Function \"$1\" is declared but not defined");
DEF_DQ_ERR(DQERR_FUNC_CALL_PARENTH,                "FuncCall",               "Function call \"$1\" missing parentheses: \"(\"");
DEF_DQ_ERR(DQERR_FUNC_ARGS_LIST,                   "FuncArgList",            "Function \"$1\" argument list error");  // used with custom text
DEF_DQ_ERR(DQERR_FUNC_ARGS_TOO_MANY,               "FuncArgsTooMany",        "Too many arguments are provided for the function \"$1\" call. Expected $2");
DEF_DQ_ERR(DQERR_FUNC_ARGS_TOO_FEW,                "FuncArgsTooFew",         "Too few arguments ($1) are provided for the function \"$2\" call. Expected $3");
DEF_DQ_ERR(DQERR_FUNC_ARG_REF_BIND,                "FuncArgRefBind",         "Argument $1 for function \"$2\" must be an addressable writable variable");
DEF_DQ_ERR(DQERR_FUNC_ARG_REF_NIL,                 "FuncArgRefNil",          "Argument $1 for function \"$2\" cannot be nil");
DEF_DQ_ERR(DQERR_FUNC_ARG_REF_TYPE,                "FuncArgRefType",         "Reference argument $1 type mismatch for function \"$2\": expected \"$3\"");
DEF_DQ_ERR(DQERR_FUNC_ARG_REF_UNINIT,              "FuncArgRefInit",         "Reference argument \"$1\" is not initialized");
DEF_DQ_ERR(DQERR_INTERPOLATION_CLOSE,             "InterpolationClose",    "String interpolation requires a closing brace and a literal format specification");
DEF_DQ_ERR(DQERR_INTERPOLATION_CONSTANT,          "InterpolationConstant", "String interpolation requires a constant number, boolean, character, or text value");
DEF_DQ_ERR(DQERR_INTERPOLATION_FORMAT,            "InterpolationFormat",   "Invalid string interpolation format: $1");
DEF_DQ_ERR(DQERR_DQ_PROPERTY_EXPECTED,            "DqPropertyExpected",    "DQ must be followed by a property name, such as DQ.PKGNAME");
DEF_DQ_ERR(DQERR_DQ_PROPERTY_UNKNOWN,             "DqPropertyUnknown",     "Unknown compiler property DQ.$1");
DEF_DQ_ERR(DQERR_DQ_FUNCTION_REQUIRED,            "DqFunctionRequired",    "DQ.FUNCNAME requires an enclosing function");
DEF_DQ_ERR(DQERR_PACKAGE_NAME_REQUIRED,           "PackageNameRequired",    "DQ.PKGNAME requires a source file in a configured package");
DEF_DQ_ERR(DQERR_INTRINSIC_NAME_RESERVED,          "IntrinsicNameReserved",  "Name \"$1\" is reserved for a compiler intrinsic");
DEF_DQ_ERR(DQERR_FUNCSIG_TYPEMISM,                 "FuncSigType",            "Function signature mismatch: \"$1\" = \"$2\"");
DEF_DQ_ERR(DQERR_SPECIAL_FUNC_UNKNOWN,             "SpecialFuncUnknown",     "Unknown special function \"$1\"");
DEF_DQ_ERR(DQERR_SPECIAL_FUNC_RESERVED,            "SpecialFuncReserved",    "Name \"$1\" is reserved for special function declarations");
DEF_DQ_ERR(DQERR_SPECIAL_FUNC_DUPLICATE,           "SpecialFuncDuplicate",   "Special function \"$1\" is already declared");
DEF_DQ_ERR(DQERR_SPECIAL_FUNC_INVALID,             "SpecialFuncInvalid",     "Invalid special function declaration: $1");
DEF_DQ_ERR(DQERR_OBJ_SPEC_FUNC_INVALID,            "ObjSpecFuncInvalid",     "Invalid object special function declaration: $1");
DEF_DQ_ERR(DQERR_OBJ_FUNC_OVERRIDE,                "ObjFuncOverride",        "Invalid object function override error");
DEF_DQ_ERR(DQERR_OBJ_FUNC_ABSTRACT,                "ObjFuncAbstract",        "Invalid abstract object function usage");
DEF_DQ_ERR(DQERR_VIRT_FUNC_CALL_INVALID,           "VirtFuncCallInvalid",    "Virtual function \"$1\" call is not allowed in $2");
DEF_DQ_ERR(DQERR_INHERITED_CALL_INVALID,           "InheritedCallInvalid",   "Invalid inherited call");
DEF_DQ_ERR(DQERR_SPECIAL_FUNC_SIGNATURE,           "SpecialFuncSignature",   "Invalid signature for special function \"$1\"");
DEF_DQ_ERR(DQERR_SUBFN_SCOPE,                     "SubfnScope",             "'subfn' is only allowed inside a function");
DEF_DQ_ERR(DQERR_SUBFN_NESTING,                   "SubfnNesting",           "A 'subfn' cannot be declared inside another 'subfn'");
DEF_DQ_ERR(DQERR_SUBFN_ESCAPE,                    "SubfnEscape",            "Subfunction '$1' cannot escape its enclosing function or have its address taken");
DEF_DQ_ERR(DQERR_EXPR_NOT_CALLABLE,                "ExprNotCallable",        "Expression of type \"$1\" is not callable");

DEF_DQ_ERR(DQERR_CONDEXPR_MISSING_FOR,             "CondExprMissing",        "Condition expression is mission for \"$1\"");
DEF_DQ_ERR(DQERR_BOOL_EXPR_EXPECTED,               "BoolExprExpected",       "bool expression expected, got \"$1\"");
DEF_DQ_ERR(DQERR_FOR_VAR_TYPE_CONFLICT,            "TypeMismatchAssign",     "for loop variable \"$1\" is already declared as \"$2\". The loop expects \"$3\"");
DEF_DQ_ERR(DQERR_FOR_STEP_POSITIVE,                "ForStepPositive",        "for loop step must be a positive integer for \"$1\"");
DEF_DQ_ERR(DQERR_MULTIPLE_ELSE,                    "MultipleElse",           "Multiple else branches detected");

DEF_DQ_ERR(DQERR_EXPR_INVALID_ADDROF,              "ExprAddrofInvalid",      "Invalid expression for the address-of \"%\" operator");
DEF_DQ_ERR(DQERR_EXPR_VS_NOT_ADDRESSABLE,          "ExprVsNotAddressable",   "\"$1\" is not a variable, cannot take its address");

DEF_DQ_ERR(DQERR_CDIR_KW_MISSING,                  "CDirKwMissing",          "Compiler directive keyword is missing");
DEF_DQ_ERR(DQERR_CDIR_CLOSER_MISSING,              "CDirClose",              "Compiler directive closer \"}\" is missing");
DEF_DQ_ERR(DQERR_CDIR_UNKNOWN,                     "CDirUnknown",            "Unknown compiler directive \"$1\"");
DEF_DQ_ERR(DQERR_CDIR_ERROR,                       "CDirError",              "$1");
DEF_DQ_ERR(DQERR_CDIR_MESSAGE,                     "CDirMessage",            "#$1 requires a quoted message string");
DEF_DQ_ERR(DQERR_CDIR_DEF_ID_MISSING,              "CDirDefIdMissing",       "#define error: identifier is missing");
DEF_DQ_ERR(DQERR_CDIR_COND_ID_MISSING,             "CDirCondIdMissing",      "$1 error: identifier is missing");
DEF_DQ_ERR(DQERR_CDIR_ELCOND_WITHOUT_IF,           "CDirElCondWithoutIf",    "$1 without previous #if...!");
DEF_DQ_ERR(DQERR_CDIR_ELCOND_AFTER_ELSE_PREVPOS,   "CDirElCondAfterElse",    "$1 after previous #else at position $2");
DEF_DQ_ERR(DQERR_CDIR_ENDIF_WITHOUT_IF,            "CDirEndifWithoutIf",     "#endif without previous #if...!");
DEF_DQ_ERR(DQERR_CDIR_ELSE_WITHOUT_IF,             "CDirElseWithoutIf",      "#else without previous #if...!");
DEF_DQ_ERR(DQERR_CDIR_MULTIPLE_ELSE_PREVPOS,       "CDirMultipleElse",       "Multiple #else branches detected, previous position: $1");
DEF_DQ_ERR(DQERR_CDIR_COND_WRONG_INC,              "CDirCondWrongInc",       "$1 for $2 in a different include file!");
DEF_DQ_ERR(DQERR_CDIR_INC_FN_MISSING,              "CDirIncFileNameMissing", "#include error: file name is missing");
DEF_DQ_ERR(DQERR_CDIR_INC_LOCAL_PREFIX,            "CDirIncLocalPrefix",     "Local include paths must start with './'");
DEF_DQ_ERR(DQERR_CDIR_INC_LOADING,                 "CDirIncFileLoad",        "Error loading #include file \"$1\"");
DEF_DQ_ERR(DQERR_CDIR_INC_HEADER_INVALID,          "CDirIncHeaderInvalid",   "#include header is invalid after implementation or inside a .dqh file");
DEF_DQ_ERR(DQERR_CDIR_SRCDEP_SYNTAX,               "CDirSrcDepSyntax",       "#srcdep syntax: expected #srcdep \"filename\"");
DEF_DQ_ERR(DQERR_CDIR_SRCDEP_PLACEMENT,            "CDirSrcDepPlacement",    "#srcdep is invalid after implementation");
DEF_DQ_ERR(DQERR_CDIR_SRCDEP_LOADING,              "CDirSrcDepFileLoad",     "Error loading #srcdep file \"$1\"");
DEF_DQ_ERR(DQERR_CDIR_LINKLIB_SYNTAX,              "CDirLinkLibSyntax",      "#linklib syntax: expected #linklib(\"name\")");
DEF_DQ_ERR(DQERR_CDIR_LINKLIB_INVALID,             "CDirLinkLibInvalid",     "#linklib error: invalid library name \"$1\"");
DEF_DQ_ERR(DQERR_CDIR_EXPR,                        "CDirExpr",               "Compiler directive expression error");
DEF_DQ_ERR(DQERR_CDIR_EXPR_TYPE,                   "CDirExprType",           "Compiler directive expression type error");


//-----------------------------------------------------------------------------
// WARNINGS
//-----------------------------------------------------------------------------

DEF_DQ_WARN(DQWARN_CDIR_WARNING,                  "CDirWarning",            "$1");
DEF_DQ_WARN(DQWARN_ATTR_IGNORED_FOR,               "AttrIgnored",            "Attribute \"$1\" is not applicable to $2 and will be ignored");
DEF_DQ_WARN(DQWARN_EMBSTR_STORAGE_SIZE,              "EmbStrStorageSize",        "embstr($1) storage size ($2) is not divisible by 4");
DEF_DQ_WARN(DQWARN_METHOD_USE_NO_EFFECT,           "MethodUseNoEffect",      "Method-body use \"$1\" has no effect");
DEF_DQ_WARN(DQWARN_LOCAL_VAR_OBJECT_MEMBER,        "LocalVarObjectMember",  "Local variable \"$1\" hides an object member with the same name");
DEF_DQ_WARN(DQWARN_SHADOW_VALSYM,                  "ShadowValSym",          "Value symbol \"$1\" with type \"$2\" shadows a value with type $3");
DEF_DQ_WARN(DQWARN_SHADOW_FUNCTION,                "ShadowFunction",       "Function \"$1\" (type: $2) shadows the function declared at $3");

//-----------------------------------------------------------------------------
// HINTS
//-----------------------------------------------------------------------------

DEF_DQ_HINT(DQHINT_MEANINGLESS_SEMICOLON,          "Semicolon",              "Meaningless \";\" was found.");
