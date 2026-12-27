/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    expressions.h
 * authors: nvitya
 * created: 2026-02-28
 * brief:   expressions
 */

#pragma once

#include <format>
#include <vector>
#include "symbols.h"
#include "ll_defs.h"
#include "otype_embstr.h"
#include "otype_string.h"
#include "otype_anyvalue.h"

using namespace std;

LlValue * GenerateFunctionCall(OScope * scope, OValSymFunc * vsfunc,
                               const vector<LlValue *> & ll_args, bool force_direct = false);

enum EBinOp : int;
class OFuncParam;
class OStmtBlock;

class OExprTypeConv : public OExpr
{
public:
  OExpr *    src;

  /* ctor */ OExprTypeConv(OType * dsttype, OExpr * asrc);
  ~OExprTypeConv() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  bool       TryFoldSelf(OExpr ** rreplacement) override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OIntLit : public OExpr
{
public:
  int64_t    value;
  bool       is_plain_literal;

  /* ctor */ OIntLit(int64_t v, OType * atype = nullptr);
  LlValue *  Generate(OScope * scope) override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override { (void)cexpr; return true; }
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OFloatLit : public OExpr
{
public:
  double     value;
  /* ctor */ OFloatLit(double v, OType * atype = nullptr);
  LlValue *  Generate(OScope * scope) override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override { (void)cexpr; return true; }
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OBoolLit : public OExpr
{
public:
  bool       value;
  /* ctor */ OBoolLit(bool v, OType * atype = nullptr);
  LlValue *  Generate(OScope * scope) override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override { (void)cexpr; return true; }
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
};

// --- LValue expression hierarchy ---
// An lvalue represents an assignable location (variable, struct member, array element, deref).
// GenerateAddress() produces the pointer to the storage location.
// Generate() (default) loads the value from that address.

class OLValueExpr : public OExpr
{
public:
  virtual LlValue * GenerateAddress(OScope * scope) = 0;
  virtual bool IsReadOnlyTextElement() const { return false; }
  virtual bool TryCalculateConstantAddress(SConstAddress & raddress) const { return false; }
  LlValue * Generate(OScope * scope) override;  // default: load from GenerateAddress()
  LlValue * GenerateMemoryLoad(LlType * type, LlValue * address, const string & name);
  virtual bool IsObjectReferenceExpr() const { return false; }
  virtual bool IsFixedObjectStorageExpr() const { return false; }
  virtual bool RequiresVolatileMemoryAccess() const { return false; }
  virtual OValSym * NoReadSymbol() const { return nullptr; }
  virtual OValSym * NoWriteSymbol() const { return nullptr; }
  virtual LlValue * GenerateObjectAddress(OScope * scope);
  virtual OLValueExpr * Clone() const { return nullptr; }
  virtual bool HasStableStorage() const { return true; }
  bool IsStableStorageLValue() const override { return HasStableStorage(); }
};

class OLValueVar : public OLValueExpr
{
public:
  OValSym *  pvalsym;
  /* ctor */ OLValueVar(OValSym * avalsym);
  LlValue *  GenerateAddress(OScope * scope) override;
  bool       TryCalculateConstantAddress(SConstAddress & raddress) const override;
  LlValue *  Generate(OScope * scope) override;
  bool       IsObjectReferenceExpr() const override;
  bool       IsFixedObjectStorageExpr() const override;
  bool       RequiresVolatileMemoryAccess() const override;
  OValSym *  NoReadSymbol() const override;
  OValSym *  NoWriteSymbol() const override;
  LlValue *  GenerateObjectAddress(OScope * scope) override;
  OLValueExpr * Clone() const override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OLValueDeref : public OLValueExpr
{
public:
  OExpr *  ptrexpr;
  /* ctor */ OLValueDeref(OExpr * aptr);
  ~OLValueDeref() override;
  LlValue *  GenerateAddress(OScope * scope) override;
  bool       TryCalculateConstantAddress(SConstAddress & raddress) const override;
  LlValue *  Generate(OScope * scope) override;
  bool       IsObjectReferenceExpr() const override;
  bool       RequiresVolatileMemoryAccess() const override { return true; }
  LlValue *  GenerateObjectAddress(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OLValueMember : public OLValueExpr
{
public:
  OLValueExpr *  base;
  OType *        structtype;
  uint32_t       memberindex;
  OValSym *      membersym;
  /* ctor */ OLValueMember(OLValueExpr * abase, OType * astype, uint32_t aidx, OValSym * amember);
  ~OLValueMember() override;
  OValSym *  MemberSymbol() const;
  LlValue *  GenerateAddress(OScope * scope) override;
  bool       TryCalculateConstantAddress(SConstAddress & raddress) const override;
  LlValue *  Generate(OScope * scope) override;
  bool       IsObjectReferenceExpr() const override;
  bool       IsFixedObjectStorageExpr() const override;
  bool       RequiresVolatileMemoryAccess() const override;
  OValSym *  NoReadSymbol() const override;
  OValSym *  NoWriteSymbol() const override;
  LlValue *  GenerateObjectAddress(OScope * scope) override;
  void       FoldChildren() override;
  OLValueExpr * Clone() const override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OLValueIndex : public OLValueExpr
{
public:
  OLValueExpr *  base;
  OType *        containertype;  // array, slice, dynamic array, or embstr type
  OExpr *        indexexpr;
  /* ctor */ OLValueIndex(OLValueExpr * abase, OType * acontainertype, OExpr * aindex);
  ~OLValueIndex() override;
  bool IsReadOnlyTextElement() const override
  {
    OType * type = containertype ? containertype->ResolveAlias() : nullptr;
    return type && (TK_ROSTR == type->kind || TK_STRSLICE == type->kind);
  }
  LlValue *  GenerateAddress(OScope * scope) override;
  bool       TryCalculateConstantAddress(SConstAddress & raddress) const override;
  LlValue *  Generate(OScope * scope) override;
  bool       IsObjectReferenceExpr() const override;
  bool       IsFixedObjectStorageExpr() const override;
  bool       RequiresVolatileMemoryAccess() const override;
  OValSym *  NoReadSymbol() const override;
  OValSym *  NoWriteSymbol() const override;
  LlValue *  GenerateObjectAddress(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OIndexValueExpr : public OExpr
{
public:
  explicit OIndexValueExpr(OLValueIndex * aindex) : index(aindex) { ptype = index->ptype; }
  LlValue * Generate(OScope * scope) override { return index->Generate(scope); }
  void FoldChildren() override { index->FoldChildren(); }

private:
  unique_ptr<OLValueIndex> index;
};

// A property can be an assignment target, but it is never addressable storage.
class OPropertyExpr : public OLValueExpr
{
public:
  OExpr *            receiver;
  OValSymProperty *  property;
  vector<OExpr *>    indices;

  /* ctor */ OPropertyExpr(OExpr * areceiver, OValSymProperty * aproperty);
  ~OPropertyExpr() override;
  LlValue * GenerateAddress(OScope * scope) override;
  LlValue * Generate(OScope * scope) override;
  bool IsObjectReferenceExpr() const override;
  bool HasStableStorage() const override;
  LlValue * GenerateObjectAddress(OScope * scope) override;
  void GenerateWrite(OScope * scope, OExpr * value);
  void GenerateModifyWrite(OScope * scope, EBinOp op, OExpr * value);
  LlValue * GenerateReceiver(OScope * scope);
  LlValue * GenerateExplicitArgument(OScope * scope, OExpr * expr, OFuncParam * param);
  vector<LlValue *> GenerateCallArgs(OScope * scope, OValSymFunc * accessor, OExpr * value = nullptr);
  LlValue * GenerateFieldAddress(OScope * scope, OValSym * accessor, OCompoundType * decl_type,
                                 LlValue * ll_receiver = nullptr);
  void FoldChildren() override;
};

// Storage for applying brackets to the value read from a property.
class OPropertyViewExpr : public OLValueExpr
{
public:
  explicit OPropertyViewExpr(OPropertyExpr * aproperty);
  bool PrepareTemporary(OStmtBlock * owner);
  LlValue * GenerateAddress(OScope * scope) override;
  void FoldChildren() override;

private:
  unique_ptr<OPropertyExpr> property_expr;
  OValSym * temporary = nullptr;
};

class OArraySliceExpr : public OExpr
{
public:
  OLValueExpr *  base;
  OType *        containertype;
  OExpr *        startexpr = nullptr;
  OExpr *        endexpr = nullptr;
  bool           end_inclusive = false;

  /* ctor */ OArraySliceExpr(OLValueExpr * abase, OType * acontainertype, OExpr * astart, OExpr * aend,
                             bool aend_inclusive = false);
  ~OArraySliceExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class OArrayIndexOfExpr : public OExpr
{
public:
  OExpr *  receiver;
  OExpr *  value;

  /* ctor */ OArrayIndexOfExpr(OExpr * areceiver, OExpr * avalue);
  ~OArrayIndexOfExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class OStringSliceExpr : public OExpr
{
public:
  OLValueExpr *  base;
  OExpr *        startexpr = nullptr;
  OExpr *        endexpr = nullptr;
  bool           end_inclusive = false;

  /* ctor */ OStringSliceExpr(OLValueExpr * abase, OExpr * astart, OExpr * aend,
                              bool aend_inclusive = false);
  ~OStringSliceExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class OStringWCharIndexExpr : public OExpr
{
public:
  OLValueExpr *  base;
  OExpr *        indexexpr = nullptr;

  /* ctor */ OStringWCharIndexExpr(OLValueExpr * abase, OExpr * aindex);
  ~OStringWCharIndexExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class OStringWCharSliceExpr : public OExpr
{
public:
  OLValueExpr *  base;
  OExpr *        startexpr = nullptr;
  OExpr *        endexpr = nullptr;
  bool           end_inclusive = false;

  /* ctor */ OStringWCharSliceExpr(OLValueExpr * abase, OExpr * astart, OExpr * aend,
                                   bool aend_inclusive = false);
  ~OStringWCharSliceExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

enum EBinOp : int
{
  BINOP_NONE = 0,
  BINOP_ADD = 1,
  BINOP_SUB,
  BINOP_MUL,
  BINOP_DIV,
  BINOP_IDIV,
  BINOP_IREM,
  BINOP_IMOD,

  BINOP_IAND,
  BINOP_IOR,
  BINOP_IXOR,
  BINOP_ISHL,
  BINOP_ISHR
};

string GetBinopSymbol(EBinOp op);

class OBinExpr : public OExpr
{
public:
  EBinOp       op;
  OExpr *      left;
  OExpr *      right;

  /* ctor */ OBinExpr(EBinOp aop, OExpr * aleft, OExpr * aright);
  ~OBinExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  bool       TryFoldSelf(OExpr ** rreplacement) override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

enum ECompareOp
{
  COMPOP_NONE = 0,
  COMPOP_EQ,
  COMPOP_NE,
  COMPOP_LT,
  COMPOP_LE,
  COMPOP_GT,
  COMPOP_GE
};

string GetCompareSymbol(ECompareOp op);

class OCompareExpr : public OExpr
{
public:
  ECompareOp   op;
  OExpr *      left;
  OExpr *      right;
  /* ctor */   OCompareExpr(ECompareOp aop, OExpr * aleft, OExpr * aright);
  ~OCompareExpr() override;
  LlValue *    Generate(OScope * scope) override;
  void         FoldChildren() override;
  bool         TryFoldSelf(OExpr ** rreplacement) override;
  void         CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *      CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool         CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool         WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void         CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

// Capture one evaluated value in a slot, retaining managed string storage.
class OCachedValueExpr : public OLValueExpr
{
public:
  OExpr *      source;
  LlValue *    ll_storage = nullptr;

  /* ctor */   OCachedValueExpr(OExpr * asource);
  ~OCachedValueExpr() override;
  void         PrepareStorage();
  LlValue *    GenerateAddress(OScope * scope) override;
  bool         NeedsCallCleanup() const override;
  void         GenerateCallCleanup(OScope * scope) override;
  void         FoldChildren() override;
};

class OCompareCachedLoadExpr : public OLValueExpr
{
public:
  OCachedValueExpr * source;

  /* ctor */   OCompareCachedLoadExpr(OCachedValueExpr * asource);
  LlValue *    GenerateAddress(OScope * scope) override;
};

class OIifExpr : public OExpr
{
public:
  OExpr *      condition;
  OExpr *      true_expr;
  OExpr *      false_expr;

  /* ctor */   OIifExpr(OExpr * acond, OExpr * atrue, OExpr * afalse, OType * aresult_type);
               ~OIifExpr() override;
  LlValue *    Generate(OScope * scope) override;
  void         FoldChildren() override;
  bool         TryFoldSelf(OExpr ** rreplacement) override;
  void         CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *      CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool         CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool         WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void         CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

enum ELogicalOp
{
  LOGIOP_NONE = 0,
  LOGIOP_OR,
  LOGIOP_AND,
  LOGIOP_XOR
};
// "not" implemented as an individual expression

string GetLogiOpSymbol(ELogicalOp op);

class OLogicalExpr : public OExpr
{
public:
  ELogicalOp   op;
  OExpr *      left;
  OExpr *      right;
  /* ctor */   OLogicalExpr(ELogicalOp aop, OExpr * aleft, OExpr * aright);
  ~OLogicalExpr() override;
  LlValue *    Generate(OScope * scope) override;
  void         FoldChildren() override;
  bool         TryFoldSelf(OExpr ** rreplacement) override;
  void         CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *      CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool         CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool         WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void         CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class ORangeCompareExpr : public OLogicalExpr
{
public:
  OCachedValueExpr * middle;
  ORangeCompareExpr(OExpr * first, OExpr * second, OCachedValueExpr * amiddle);
  LlValue * Generate(OScope * scope) override;
};

class ONotExpr : public OExpr
{
public:
  OExpr *    operand;
  /* ctor */ ONotExpr(OExpr * expr);
  ~ONotExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  bool       TryFoldSelf(OExpr ** rreplacement) override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OBinNotExpr : public OExpr
{
public:
  OExpr *    operand;
  /* ctor */ OBinNotExpr(OExpr * expr);
  ~OBinNotExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  bool       TryFoldSelf(OExpr ** rreplacement) override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class ONegExpr : public OExpr
{
public:
  OExpr *    operand;
  /* ctor */ ONegExpr(OExpr * expr);
  ~ONegExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  bool       TryFoldSelf(OExpr ** rreplacement) override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OAddrOfExpr : public OExpr
{
public:
  OLValueExpr *  target;
  /* ctor */ OAddrOfExpr(OLValueExpr * atarget);
  ~OAddrOfExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OObjectAddrExpr : public OExpr
{
public:
  OLValueExpr * target;
  /* ctor */ OObjectAddrExpr(OLValueExpr * atarget);
  ~OObjectAddrExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class OObjectUpcastExpr : public OExpr
{
public:
  OExpr * src;
  OType * dst_object_type;
  /* ctor */ OObjectUpcastExpr(OType * adsttype, OExpr * asrc);
  ~OObjectUpcastExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class ONullLit : public OExpr
{
public:
  /* ctor */ ONullLit();
  LlValue *  Generate(OScope * scope) override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override { (void)cexpr; return true; }
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
};

class OObjectTypeLiteralExpr : public OExpr
{
public:
  OTypeObject * object_type = nullptr;

  /* ctor */ OObjectTypeLiteralExpr(OTypeObject * aobject_type);
  LlValue *  Generate(OScope * scope) override;
};

// Pointer subscript: p[i] computes address of element i (no dereference). Use p[i]^ to read.
// Member access is the only implicit dereference: p.field is allowed for ^compound.
class OPointerIndexExpr : public OExpr
{
public:
  OExpr *  ptrexpr;
  OExpr *  indexexpr;
  /* ctor */ OPointerIndexExpr(OExpr * aptr, OExpr * aindex);
  ~OPointerIndexExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OValSymFunc;
class OValSymOverloadSet;
class OArrayLit;

class ONewExpr : public OExpr
{
public:
  OType *        alloc_type;
  OExpr *        initexpr;
  OValSymFunc *  ctor_func = nullptr;
  vector<OExpr *> ctor_args;
  OValSymFunc *  memalloc_func;

  /* ctor */ ONewExpr(OType * aalloc_type, OExpr * ainitexpr, OValSymFunc * amemalloc_func);
  ~ONewExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

class ODynamicNewObjectExpr : public OExpr
{
public:
  OExpr *        type_expr = nullptr;
  OTypeObject *  base_object_type = nullptr;
  OValSymFunc *  ctor_func = nullptr;
  int            ctor_slot = -1;
  vector<OExpr *> ctor_args;
  OValSymFunc *  memalloc_func = nullptr;

  /* ctor */ ODynamicNewObjectExpr(OExpr * atype_expr, OTypeObject * abase_object_type,
                                   OValSymFunc * amemalloc_func);
  ~ODynamicNewObjectExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

// Implicit conversion from fixed array lvalue to slice when passing/storing []int.
class OArrayToSliceExpr : public OExpr
{
public:
  OLValueExpr *  arrayexpr;  // source fixed-size array lvalue
  /* ctor */ OArrayToSliceExpr(OLValueExpr * aarray, OType * slicetype);
  ~OArrayToSliceExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
};

// Borrow a temporary fixed or dynamic array for the lifetime of a call.
class OTempArrayToSliceExpr : public OExpr
{
public:
  OExpr *     arrayexpr;
  LlValue *   temporary_address = nullptr;
  /* ctor */ OTempArrayToSliceExpr(OExpr * aarray, OType * slicetype);
  ~OTempArrayToSliceExpr() override;
  LlValue *  Generate(OScope * scope) override;
  bool       NeedsCallCleanup() const override;
  void       GenerateCallCleanup(OScope * scope) override;
  void       FoldChildren() override;
};

// Convert an array literal to a dynamic array temporary.
class OArrayLitToDynArrayExpr : public OExpr
{
public:
  OArrayLit *  arraylit;
  /* ctor */ OArrayLitToDynArrayExpr(OArrayLit * alit, OType * dyntype);
  ~OArrayLitToDynArrayExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

// Convert a fixed array lvalue to a dynamic array temporary.
class OArrayToDynArrayExpr : public OExpr
{
public:
  OLValueExpr *  arrayexpr;
  /* ctor */ OArrayToDynArrayExpr(OLValueExpr * aarray, OType * dyntype);
  ~OArrayToDynArrayExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

// Convert an array slice to a dynamic array temporary.
class OSliceToDynArrayExpr : public OExpr
{
public:
  OExpr *  sliceexpr;
  /* ctor */ OSliceToDynArrayExpr(OExpr * aslice, OType * dyntype);
  ~OSliceToDynArrayExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

// Implicit conversion from dynamic array manager reference to a full slice.
class ODynArrayToSliceExpr : public OExpr
{
public:
  OLValueExpr *  arrayexpr;
  /* ctor */ ODynArrayToSliceExpr(OLValueExpr * aarray, OType * slicetype);
  ~ODynArrayToSliceExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
};

enum EArrayMetaField
{
  AMF_LENGTH,
  AMF_CAPACITY,
  AMF_REFCOUNT
};

// Extract .length / .capacity from array-like lvalues.
class OArrayMetaFieldExpr : public OExpr
{
public:
  OLValueExpr *    target;
  OType *          containertype;
  EArrayMetaField  field;
  /* ctor */ OArrayMetaFieldExpr(OLValueExpr * atarget, OType * acontainertype, EArrayMetaField afield);
  ~OArrayMetaFieldExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  bool       TryFoldSelf(OExpr ** rreplacement) override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

enum ERoundMode
{
  RNDMODE_ROUND,
  RNDMODE_CEIL,
  RNDMODE_FLOOR,
  RNDMODE_TRUNC
};

string GetRoundModeName(ERoundMode mode);

class OFloatRoundExpr : public OExpr
{
public:
  ERoundMode  mode;
  OExpr *     src;
  /* ctor */  OFloatRoundExpr(ERoundMode amode, OExpr * asrc);
             ~OFloatRoundExpr() override;
  LlValue *   Generate(OScope * scope) override;
  void        FoldChildren() override;
  bool        TryFoldSelf(OExpr ** rreplacement) override;
  void        CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *     CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool        CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool        WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void        CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OTypeFuncRef;
class OTypeFunc;

class OCallExpr : public OExpr
{
public:
  OValSymFunc *     vsfunc;
  vector<OExpr *>   args;
  bool              force_direct = false;
  /* ctor */        OCallExpr(OValSymFunc * avsfunc);
                   ~OCallExpr() override;
  LlValue *         Generate(OScope * scope) override;
  void              FoldChildren() override;

public:
  void AddArgument(OExpr * aarg)
  {
    args.push_back(aarg);
  }
};

enum EDynArrayMethod
{
  DYNM_CLEAR,
  DYNM_RESERVE,
  DYNM_COMPACT,
  DYNM_SET_LENGTH,
  DYNM_SET_CAPACITY,
  DYNM_APPEND,
  DYNM_APPEND_SLICE,
  DYNM_PREPEND,
  DYNM_PREPEND_SLICE,
  DYNM_INSERT,
  DYNM_INSERT_SLICE,
  DYNM_DELETE,
  DYNM_CLONE,
  DYNM_POP,
  DYNM_POP_FIRST
};

class ODynArrayMethodCallExpr : public OExpr
{
public:
  EDynArrayMethod   method;
  OLValueExpr *     receiver;
  vector<OExpr *>   args;

  /* ctor */ ODynArrayMethodCallExpr(EDynArrayMethod amethod, OLValueExpr * areceiver, OType * arettype);
  ~ODynArrayMethodCallExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OFuncRefExpr : public OExpr
{
public:
  OValSymFunc *   vsfunc;
  /* ctor */      OFuncRefExpr(OValSymFunc * avsfunc, OType * atype);
  LlValue *       Generate(OScope * scope) override;
};

class OBoundMethodExpr : public OExpr
{
public:
  OValSymFunc *   vsfunc;
  OLValueExpr *   receiver;

  /* ctor */      OBoundMethodExpr(OValSymFunc * avsfunc, OLValueExpr * areceiver);
                 ~OBoundMethodExpr() override;
  LlValue *       Generate(OScope * scope) override;
  void            FoldChildren() override;
  void            CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *         CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool            CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool            WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void            CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OBoundMethodOverloadExpr : public OExpr
{
public:
  OValSymOverloadSet * ovset;
  OValSymFunc *        matched_func = nullptr;
  OLValueExpr *        receiver;

  /* ctor */      OBoundMethodOverloadExpr(OValSymOverloadSet * aovset, OLValueExpr * areceiver);
                 ~OBoundMethodOverloadExpr() override;
  LlValue *       Generate(OScope * scope) override;
  void            FoldChildren() override;
};

class OIndirectCallExpr : public OExpr
{
public:
  OExpr *         callee;
  OTypeFunc *     sigtype;
  bool            object_ref = false;
  vector<OExpr *> args;

  /* ctor */      OIndirectCallExpr(OExpr * acallee, OTypeFuncRef * acalltype);
                  ~OIndirectCallExpr() override;
  LlValue *       Generate(OScope * scope) override;
  void            FoldChildren() override;

public:
  void AddArgument(OExpr * aarg)
  {
    args.push_back(aarg);
  }
};

class OTypeNameExpr : public OExpr
{
public:
  OExpr *         expr;

  /* ctor */      OTypeNameExpr(OExpr * aexpr);
                  ~OTypeNameExpr() override;
  LlValue *       Generate(OScope * scope) override;
  void            FoldChildren() override;
};

class OArrayLit : public OExpr
{
public:
  vector<OExpr *> elements;

  /* ctor */ OArrayLit(const vector<OExpr *> & aelements);
  ~OArrayLit() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

struct OStructLitEntry
{
  string             name;       // empty for a positional entry
  OExpr *            value = nullptr;
  OValSym *          field = nullptr; // set by contextual type resolution
  vector<unsigned>   ll_path;
  OScPosition        name_pos = {};
};

// A brace literal has no type of its own.  Its target type is supplied by the
// assignment, call, return, or explicit-cast context.
class OStructLit : public OExpr
{
public:
  vector<OStructLitEntry> entries;
  bool fill_missing = false;

  /* ctor */ OStructLit(vector<OStructLitEntry> && aentries, bool afill_missing);
  ~OStructLit() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
  void       CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void       CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

// --- anyvalue expressions ---

class OAnyValueBoxExpr : public OExpr
{
public:
  OExpr * source;

  /* ctor */ OAnyValueBoxExpr(OExpr * asource, OType * atype);
  ~OAnyValueBoxExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OAnyValueMethodCallExpr : public OExpr
{
public:
  OLValueExpr *      receiver;
  EAnyValueMethod    method;
  vector<OExpr *>    args;

  /* ctor */ OAnyValueMethodCallExpr(OLValueExpr * areceiver, EAnyValueMethod amethod, OType * arettype = nullptr);
  ~OAnyValueMethodCallExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

// Parser recovery placeholder for erroneous call-like member expressions.
class OInvalidCallExpr : public OExpr
{
public:
  /* ctor */ OInvalidCallExpr();
  LlValue *  Generate(OScope * scope) override;
};

// --- embstr expressions ---

// String literal: "hello" — type is ^char, creates global constant
class OEmbStrLit : public OExpr
{
public:
  string     value;  // resolved string content (escape-processed)

  /* ctor */ OEmbStrLit(const string & avalue);
  LlValue *  Generate(OScope * scope) override;
  OExpr *    CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool       CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override { (void)cexpr; return true; }
  bool       WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
};

// Convert a char/char literal to a temporary zero-terminated C string pointer.
class OCharLitToEmbStrPtrExpr : public OExpr
{
public:
  uint8_t value;

  /* ctor */ OCharLitToEmbStrPtrExpr(uint8_t avalue);
  LlValue * Generate(OScope * scope) override;
};

class OEmbStrMetaFieldExpr : public OExpr
{
public:
  OExpr *           receiver;
  EEmbStrMetaField field;

  /* ctor */ OEmbStrMetaFieldExpr(OExpr * areceiver, EEmbStrMetaField afield);
  ~OEmbStrMetaFieldExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OEmbStrMethodCallExpr : public OExpr
{
public:
  OLValueExpr *    receiver;
  EEmbStrMethod   method;
  vector<OExpr *>  args;

  /* ctor */ OEmbStrMethodCallExpr(OLValueExpr * areceiver, EEmbStrMethod amethod);
  ~OEmbStrMethodCallExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OEmbStrLValueToDescExpr : public OExpr
{
public:
  OLValueExpr * embstrlval;

  /* ctor */ OEmbStrLValueToDescExpr(OLValueExpr * alval, OType * desctype);
  ~OEmbStrLValueToDescExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

// Convert a ^char expression to an SDqTextInfo-compatible embstr descriptor.
// String literals carry a known length; other pointers scan lazily at runtime.
class OEmbStrLitToDescExpr : public OExpr
{
public:
  OExpr *    litexpr;
  uint32_t   litlen;  // known buffer size: strlen + 1, or zero for unknown ^char
  /* ctor */ OEmbStrLitToDescExpr(OExpr * alit, uint32_t alen, OType * desctype);
  ~OEmbStrLitToDescExpr() override;
  LlValue *  Generate(OScope * scope) override;
  void       FoldChildren() override;
};

// --- str / strslice expressions ---

class OTextBorrowExpr : public OExpr
{
public:
  OExpr * source;
  LlValue * temporary_string_address = nullptr;

  /* ctor */ OTextBorrowExpr(OExpr * asource, OType * atype);
  ~OTextBorrowExpr() override;
  LlValue * Generate(OScope * scope) override;
  bool      NeedsCallCleanup() const override;
  void      GenerateCallCleanup(OScope * scope) override;
  void      FoldChildren() override;
  void      CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const override;
  OExpr *   CloneSubstitute(SConstExprSubstCtx & ctx) const override;
  bool      CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const override;
  bool      WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const override;
  void      CollectDqmIfDeps(const OValSymConstExpr * cexpr, const function<void(OType *)> & on_type, const function<void(OValSym *)> & on_sym) const override;
};

class OTextSourceToStringExpr : public OExpr
{
public:
  OExpr * source;

  /* ctor */ OTextSourceToStringExpr(OExpr * asource, OType * atype);
  ~OTextSourceToStringExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OStringMetaFieldExpr : public OExpr
{
public:
  OLValueExpr *     receiver;
  EStringMetaField  field;
  LlValue *        temporary_string_address = nullptr;

  /* ctor */ OStringMetaFieldExpr(OLValueExpr * areceiver, EStringMetaField afield);
  ~OStringMetaFieldExpr() override;
  LlValue * Generate(OScope * scope) override;
  bool      NeedsCallCleanup() const override;
  void      GenerateCallCleanup(OScope * scope) override;
  void      FoldChildren() override;
};

class OStringMethodCallExpr : public OExpr
{
public:
  OExpr *          receiver;
  EStringMethod    method;
  vector<OExpr *>  args;

  /* ctor */ OStringMethodCallExpr(OExpr * areceiver, EStringMethod amethod, OType * arettype = nullptr);
  ~OStringMethodCallExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

// --- type casting expressions ---

class OTryCastExpr : public OExpr
{
public:
  OType *   target_type;
  OExpr *   source_expr;

  /* ctor */ OTryCastExpr(OType * atarget_type, OExpr * asource_expr);
  ~OTryCastExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OIsExpr : public OExpr
{
public:
  OExpr *   source_expr;
  OType *   target_type;

  /* ctor */ OIsExpr(OExpr * asource_expr, OType * atarget_type);
  ~OIsExpr() override;
  LlValue * Generate(OScope * scope) override;
  void      FoldChildren() override;
};

class OCallLifetimeCleanup
{
private:
  OScope * scope;
  unique_ptr<OCallLifetimeCleanup> argument_cleanup;
  vector<OExpr *> temporaries;
  vector<LlValue *> temporary_dynstrs;
  function<void()> unwind_cleanup;
  LlBasicBlock * saved_lpad_bb = nullptr;
  LlBasicBlock * saved_scope_cleanup_bb = nullptr;
  LlBasicBlock * next_cleanup_bb = nullptr;
  LlBasicBlock * lpad_bb = nullptr;
  LlBasicBlock * cleanup_bb = nullptr;

  void RestoreScope();
  void GenerateExceptionCleanup();

public:
  OCallLifetimeCleanup(OScope * ascope, const vector<OExpr *> & args);
  ~OCallLifetimeCleanup() = default;

  void Prepare(function<void()> aunwind_cleanup = {});
  void Cleanup();

  void CaptureArgument(OExpr * expr, LlValue * val, OFuncParam * param = nullptr);
  void RegisterTemporaryDynStr(LlValue * tmp);
  bool HasCleanups() const { return !temporaries.empty() || !temporary_dynstrs.empty(); }
};

