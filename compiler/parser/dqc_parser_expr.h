/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc_parser_expr.h
 * authors: nvitya
 * created: 2026-06-13
 * brief:   Expression parsing layer
 */

#pragma once

#include "dqc_ast.h"
#include "otype_constexpr.h"
#include "otype_enum.h"

struct SEmbeddedObjectBinding
{
  OType * ptype = nullptr;
  OTypeObject * object_type = nullptr;
  vector<SObjectInitializer> initializers;

  void ApplyTo(OValSym * sym);
  bool ValidateConstructor(ODqCompAst * ast);
};

class ODqCompParserExpr : public ODqCompAst
{
public: // expressions
  OExpr * ParseExpression(); // calls ParseExprOr()

  // Expression parsing in increasing operator priority:
  OExpr * ParseExprOr();
  OExpr * ParseExprAnd();
  OExpr * ParseExprNot();
  OExpr * ParseComparison();
  OExpr * ParseExprAdd();
  OExpr * ParseExprMul();
  OExpr * ParseExprDiv();
  OExpr * ParseExprBinOr();
  OExpr * ParseExprBinAnd();
  OExpr * ParseExprShift();
  OExpr * ParseExprUnary();
  OLValueExpr * ParseAddressableExpr();
  OExpr * ParsePostfix(OExpr * base);
  OExpr * ParseArrayIndexOfMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername);
  OExpr * ParseDynArrayMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername);
  OExpr * ParseEmbStrMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername);
  OExpr * ParseStringMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername);
  OExpr * ParseAnyValueMethod(OExpr * receiver_expr, OLValueExpr * receiver, const string & membername);
  OExpr * ParseExprPostfix();
  OExpr * ParseExprPrimary();
  bool ParseStringLiteral(string & result);
  bool ParseStringInterpolation(string & result);
  OExpr * ParseExplicitCastExpr(bool * rattempted = nullptr);

  bool ParseCallArguments(const string & callname, OTypeFunc * tfunc, vector<OExpr *> & rargs);
  bool ParseRawCallArguments(const string & callname, vector<TRawCallArg> & rargs);
  bool ParseEmbeddedObjectBinding(const string & name, SEmbeddedObjectBinding & binding);
  bool CheckEmbeddedElementLifecycle(OValSymFunc * method, OExpr * receiver);
  OExpr * ParseExprFuncCall(OValSymFunc * vsfunc);
  OExpr * ParseExprConstExprCall(OValSymConstExpr * vscexpr);
  OExpr * ParseExprMethodCall(OValSymFunc * vsfunc, OLValueExpr * receiver);
  OExpr * ParseExprOverloadCall(OValSymOverloadSet * ovset);
  OExpr * ParseExprMethodOverloadCall(OValSymOverloadSet * ovset, OLValueExpr * receiver);
  OExpr * ParseExprIndirectCall(OExpr * callee, OTypeFuncRef * calltype);
  OExpr * ParseNewExpr();
  OExpr * ParseInheritedExpr();
  bool    ParseBuiltinCall(const string & name, OExpr *& result);
  OExpr * ParseBuiltinIif();
  OExpr * ParseBuiltinDefined();
  OExpr * ParseDqProperty(OScPosition position);
  OExpr * ParseBuiltinFirstConst(const string & intrinsic_name, OType * result_type);
  OExpr * ParseBuiltinLen();
  OExpr * ParseBuiltinSizeof();
  OExpr * ParseBuiltinOffsetof();
  OExpr * ParseBuiltinFloatRound(ERoundMode amode);
  OExpr * ParseBuiltinTryCast();
  OExpr * ParseBuiltinTypeName();
  OExpr * ParseBuiltinOrd();
  OExpr * ParseArrayLit();
  OExpr * ParseStructLit();

public: // type parsing
  OType * ParseTypeSpec(bool aemit_errors = true, bool allow_varargs = false, bool allow_ctor_list = false);  // parses type after ":" — handles ^T, [N]T, []T
  OTypeFunc * ParseFunctionType(bool aemit_errors = true, const string & aowner_name = "func");

public: // utility from parser that are needed early
  bool ParseParamModeKeyword(const string & sid, EParamMode & rmode);
  bool ParseAttributes(bool areset);
  bool IsSymbolDefined(const string & namespace_name, const string & symbol_name,
                       bool & rok, const OScPosition & name_pos, OScPosition * position = nullptr);

protected:
  void CheckInitializingMethod(OLValueExpr * receiver, const vector<TRawCallArg> & args);
  struct BinOpEntry { const char * sym; EBinOp op; };
  OExpr * ParseBinOpLevel(OExpr * (ODqCompParserExpr::*parse_next)(),
                          const BinOpEntry ops[], int nops);
  ECompareOp ParseCompareOp(bool consume = true);
  OExpr * CreateLogicalExpr(ELogicalOp op, OExpr * left, OExpr * right);
  OExpr * CreateCompareExpr(ECompareOp op, OExpr * left, OExpr * right);
  bool    ParseFunctionSignature(OTypeFunc * tfunc, bool atypespec, const string & aowner_name, bool aemit_errors = true);

  bool    ParseAttributeBlock();
  bool    ParseSingleAttribute(const string & attrname);
  bool    ParseAttrIntArg(const string & attrname, int64_t & rvalue, bool positive_only = false);
  bool    ParseAttrStringArg(const string & attrname, string & rvalue, string * roptional_value = nullptr);

  OValSym * ResolveNamespaceValSym();
  OValSym * FindVisibleValSym(const string & name, OScope ** rscope = nullptr);
  OExpr *   ParseEnumTypeExpr(OTypeEnum * enum_type);
  bool      ParsePropertyIndices(OPropertyExpr * property_expr);
  void      CheckPropertyReadable(OPropertyExpr * property_expr);

  enum class EPostfixResult
  {
    NotMatched,
    Continue,
    Stop
  };

  EPostfixResult ParsePostfixIndexOrSlice(OExpr *& result, OLValueExpr * lval, ETypeKind tk);
  EPostfixResult ParsePostfixDotMember(OExpr *& result, OLValueExpr * lval, ETypeKind tk);
  EPostfixResult ParsePostfixCall(OExpr *& result, OLValueExpr * lval, ETypeKind tk);
  EPostfixResult ParsePostfixPointerOps(OExpr *& result, ETypeKind tk, bool crossed_line);
  void HandleUnknownMemberError(OExpr *& result, const string & membername, const string & typename_str);
  bool      IsKnownEnumItem(const string & item_name);
  OLValueExpr * CreateImplicitMethodReceiver(OCompoundType * method_owner_type);
  OExpr *   ParseExprOverloadCallWithRawArgs(OValSymOverloadSet * ovset, vector<TRawCallArg> & rawargs);
  OType *   FirstConstResultType(const string & intrinsic_name) const;
  bool      IsReservedIntrinsicName(const string & name) const;
  bool      CheckSpecialReservedRootName(const string & aname);
  bool      CheckStatementClose(bool emit_error = true);

public:
  OAttr * attr = nullptr;
};


bool EnsureDynArrayRtlUse();
bool EnsureStrFuncRtlUse();
bool EnsureEmbStrRtlUse();
bool EnsureDynStringRtlUse();
bool RequireDynStrings();
bool EnsureTextFormatRtlUse();
