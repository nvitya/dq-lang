/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    symbols.h
 * authors: nvitya
 * created: 2026-02-01
 * brief:   Compiler Symbol Objects
 */

#include <algorithm>
#include "dqc_ast.h"
#include <limits>
#include <stdexcept>
#include "string.h"
#include <format>

#include "symbols.h"
#include "dqc_base.h"

#include "dqm_if.h"
#include "expressions.h"
#include "otype_array.h"
#include "otype_compound.h"
#include "named_scopes.h"
#include "otype_anyvalue.h"
#include "otype_embstr.h"
#include "otype_func.h"
#include "otype_int.h"
#include "dqc.h"
#include "errorcodes.h"
#include <llvm/IR/GlobalVariable.h>
#include <llvm/Transforms/Utils/ModuleUtils.h>
#include <llvm/IR/BasicBlock.h>

using namespace std;

bool OType::WriteDqmIfTypeRef(ODqmIfWriter & writer, uint16_t arecid) const
{
  if (module && !module->name.empty())
  {
    return writer.AddRecStringPair(DQMIF_TYPE_SPEC_QUALIFIED, module->name, name);
  }
  return writer.AddTypeSpecRec(arecid, name);
}

bool WriteDqmIfTypeRef(ODqmIfWriter & writer, uint16_t arecid, OType * atype)
{
  return atype ? atype->WriteDqmIfTypeRef(writer, arecid)
               : writer.Fail("Can not write a null DQM interface type reference");
}



bool OModuleUse::SymbolSelected(const string & aname) const
{
  if (MUM_ALL == merge_mode)
  {
    return true;
  }
  if (MUM_ONLY == merge_mode)
  {
    return symbol_name_set.contains(aname);
  }
  if (MUM_EXCLUDE == merge_mode)
  {
    return !symbol_name_set.contains(aname);
  }
  return false;
}

bool OModuleUse::ValidateSymbolNames() const
{
  if (!module)
  {
    return false;
  }
  if (MUM_ONLY != merge_mode && MUM_EXCLUDE != merge_mode)
  {
    return true;
  }

  for (const string & name : symbol_names)
  {
    if (!module->scope_pub->FindType(name, nullptr, false)
        && !module->scope_pub->FindValSym(name, nullptr, false))
    {
      g_compiler->Error(DQERR_USE_SYMBOL_UNKNOWN, module->name, name);
      return false;
    }
  }
  return true;
}

void OModuleUse::CopySelectedSymbolsTo(OScope * adst) const
{
  if (!adst || !module)
  {
    return;
  }

  OScope * srcscope = module->scope_pub;
  for (auto & it : srcscope->typesyms)
  {
    if (SymbolSelected(it.first))
    {
      adst->typesyms[it.first] = it.second;
    }
  }
  for (auto & it : srcscope->valsyms)
  {
    if (SymbolSelected(it.first))
    {
      adst->valsyms[it.first] = it.second;
    }
  }
}

void OModuleUse::FillScope() const
{
  if (!module || !scope_use)
  {
    return;
  }
  CopySelectedSymbolsTo(scope_use);
}

vector<string> OModuleUse::EffectiveSymbolNames() const
{
  vector<string> result;
  if (!module)
  {
    return result;
  }

  result.reserve(module->scope_pub->typesyms.size() + module->scope_pub->valsyms.size());
  unordered_set<string> added_names;
  added_names.reserve(result.capacity());

  auto add_name = [&result, &added_names](const string & name)
  {
    if (added_names.insert(name).second)
    {
      result.push_back(name);
    }
  };

  for (auto & it : module->scope_pub->typesyms)
  {
    if (SymbolSelected(it.first))
    {
      add_name(it.first);
    }
  }
  for (auto & it : module->scope_pub->valsyms)
  {
    if (SymbolSelected(it.first))
    {
      add_name(it.first);
    }
  }
  return result;
}



OType::~OType()
{
  delete ptr_type;
  delete slice_type;
  delete dyn_array_type;
  delete autofree_type;
  for (auto & [len, arrtype] : array_types)
  {
    delete arrtype;
  }
}

OTypePointer * OType::GetPointerType()
{
  if (!ptr_type)
  {
    ptr_type = new OTypePointer(this);
  }
  return ptr_type;
}

OTypeArray * OType::GetArrayType(uint32_t alength, bool aembedded_objects)
{
  auto key = make_pair(alength, aembedded_objects);
  auto it = array_types.find(key);
  if (it != array_types.end())
  {
    return it->second;
  }
  OTypeArray * result = new OTypeArray(this, alength, aembedded_objects);
  array_types[key] = result;
  return result;
}

OTypeArraySlice * OType::GetSliceType()
{
  if (!slice_type)
  {
    slice_type = new OTypeArraySlice(this);
  }
  return slice_type;
}

OTypeDynArray * OType::GetDynArrayType()
{
  if (!dyn_array_type)
  {
    dyn_array_type = new OTypeDynArray(this);
  }
  return dyn_array_type;
}

OTypeAutoFree * OType::GetAutoFreeType()
{
  if (!autofree_type)
  {
    autofree_type = new OTypeAutoFree(this);
  }
  return autofree_type;
}

void OTypeAutoFree::EnsureLayout()
{
  if (basetype)
  {
    basetype->EnsureLayout();
    if (dynamic_cast<OTypeObject *>(basetype->ResolveAlias()))
    {
      bytesize = TARGET_PTRSIZE;
      alignsize = TARGET_PTRSIZE;
    }
    else
    {
      bytesize = basetype->bytesize;
      alignsize = basetype->alignsize;
    }
  }
}

OType * OTypeAutoFree::ResolveAlias()
{
  return basetype ? basetype->ResolveAlias() : this;
}

OValSym * OTypeAutoFree::CreateValSym(OScPosition & apos, const string aname)
{
  if (dynamic_cast<OTypeObject *>(ResolveAlias()))
  {
    return new OVsObject(apos, aname, this);
  }
  return OType::CreateValSym(apos, aname);
}

OValue * OTypeAutoFree::CreateValue()
{
  return basetype ? basetype->CreateValue() : nullptr;
}

LlValue * OTypeAutoFree::GenerateConversion(OScope * scope, OExpr * src)
{
  return basetype ? basetype->GenerateConversion(scope, src) : nullptr;
}

LlType * OTypeAutoFree::GetLlType()
{
  if (auto * object_type = dynamic_cast<OTypeObject *>(basetype ? basetype->ResolveAlias() : nullptr))
  {
    return object_type->GetPointerType()->GetLlType();
  }
  return basetype ? basetype->GetLlType() : nullptr;
}

LlDiType * OTypeAutoFree::CreateDiType()
{
  return basetype ? basetype->GetDiType() : nullptr;
}

void OTypeAutoFree::GenerateCleanup(OScope * scope, LlValue * addr)
{
  if (!addr || !basetype)
  {
    return;
  }

  OScope * lookup_scope = scope ? scope : (g_module ? g_module->scope_pub : nullptr);
  auto * memfree = dynamic_cast<OValSymFunc *>(lookup_scope ? lookup_scope->FindValSym("MemFree") : nullptr);
  if (!memfree)
  {
    auto nsit = g_namespaces.find("sys");
    if (nsit != g_namespaces.end() && nsit->second)
    {
      memfree = dynamic_cast<OValSymFunc *>(nsit->second->FindValSym("MemFree", nullptr, false));
    }
  }
  if (!memfree || !memfree->ll_func)
  {
    throw runtime_error("autofree cleanup requires MemFree");
  }

  LlValue * value = ll_builder.CreateLoad(GetLlType(), addr, "autofree.value");
  LlValue * null_value = llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
  LlValue * is_null = ll_builder.CreateICmpEQ(value, null_value, "autofree.isnull");
  LlFunction * func = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock * free_bb = LlBasicBlock::Create(ll_ctx, "autofree.free", func);
  LlBasicBlock * done_bb = LlBasicBlock::Create(ll_ctx, "autofree.done", func);
  ll_builder.CreateCondBr(is_null, done_bb, free_bb);

  ll_builder.SetInsertPoint(free_bb);
  ll_builder.CreateStore(null_value, addr);
  if (auto * object_type = dynamic_cast<OTypeObject *>(basetype->ResolveAlias()))
  {
    object_type->GenerateDestructorCall(scope, value, true);
  }
  LlFuncType * memfree_type = static_cast<LlFuncType *>(memfree->ptype->GetLlType());
  if (scope)
  {
    scope->GenerateCallOrInvoke(memfree_type, memfree->ll_func, {value});
  }
  else
  {
    ll_builder.CreateCall(memfree_type, memfree->ll_func, {value});
  }
  ll_builder.CreateBr(done_bb);
  ll_builder.SetInsertPoint(done_bb);
}

bool OTypeAutoFree::GenerateAssignment(OScope * scope, LlValue * targetaddr, OExpr * value, bool volatile_store)
{
  if (!scope || !targetaddr || !value)
  {
    return false;
  }

  auto * source_lvalue = dynamic_cast<OLValueExpr *>(value);
  OTypeAutoFree * source_type = source_lvalue ? AsAutoFreeType(source_lvalue->ptype) : nullptr;
  if (!source_type)
  {
    GenerateCleanup(scope, targetaddr);
    llvm::StoreInst * store = ll_builder.CreateStore(value->Generate(scope), targetaddr);
    store->setVolatile(volatile_store);
    return true;
  }

  LlValue * sourceaddr = source_lvalue->GenerateAddress(scope);
  GenerateMoveAssignment(scope, targetaddr, sourceaddr, volatile_store);
  return true;
}

void OTypeAutoFree::GenerateMoveAssignment(OScope * scope, LlValue * targetaddr, LlValue * sourceaddr, bool volatile_store)
{
  LlValue * sameaddr = ll_builder.CreateICmpEQ(targetaddr, sourceaddr, "autofree.same");
  LlFunction * func = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock * move_bb = LlBasicBlock::Create(ll_ctx, "autofree.move", func);
  LlBasicBlock * done_bb = LlBasicBlock::Create(ll_ctx, "autofree.assign.done", func);
  ll_builder.CreateCondBr(sameaddr, done_bb, move_bb);

  ll_builder.SetInsertPoint(move_bb);
  LlValue * sourceval = ll_builder.CreateLoad(GetLlType(), sourceaddr, "autofree.move.value");
  GenerateCleanup(scope, targetaddr);
  llvm::StoreInst * store = ll_builder.CreateStore(sourceval, targetaddr);
  store->setVolatile(volatile_store);
  ll_builder.CreateStore(llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0)), sourceaddr);
  ll_builder.CreateBr(done_bb);
  ll_builder.SetInsertPoint(done_bb);
}

OValSym * OType::CreateValSym(OScPosition & apos, const string aname)
{
  OValSym * result = new OValSym(apos, aname, this);
  return result;
}

bool OType::WriteDqmIfTypeSpecInner(ODqmIfWriter & writer) const
{
  if (auto * autofree = dynamic_cast<const OTypeAutoFree *>(this))
  {
    if (!writer.AddRecEmpty(DQMIF_TYPE_SPEC_AUTOFREE_BEGIN)) return false;
    if (!autofree->basetype || !autofree->basetype->WriteDqmIfTypeSpecInner(writer)) return false;
    return writer.AddRecEmpty(DQMIF_TYPE_SPEC_AUTOFREE_END);
  }

  if (auto * ptrtype = dynamic_cast<const OTypePointer *>(this))
  {
    if (ptrtype->IsNullPointer())
    {
      return writer.Fail("Can not write nil pointer as a DQM interface type spec");
    }
    if (!ptrtype->IsTypedPointer())
    {
      return ptrtype->WriteDqmIfTypeRef(writer, DQMIF_TYPE_SPEC_NAME);
    }
    if (!writer.AddRecEmpty(DQMIF_TYPE_SPEC_PTR)) return false;
    return ptrtype->basetype ? ptrtype->basetype->WriteDqmIfTypeSpecInner(writer)
                             : writer.Fail("Can not write null type spec");
  }

  if (auto * arrtype = dynamic_cast<const OTypeArray *>(this))
  {
    if (arrtype->arraylength > uint32_t(numeric_limits<int32_t>::max()))
    {
      return writer.Fail(format("Array type {} is too large for DQM interface: {}",
          arrtype->name, arrtype->arraylength));
    }
    TDqmIfRecId recid = arrtype->embedded_objects ? DQMIF_TYPE_SPEC_EMBEDDED_ARRAY_BEGIN : DQMIF_TYPE_SPEC_ARRAY_BEGIN;
    if (!writer.AddRecI32(recid, int32_t(arrtype->arraylength))) return false;
    if (!arrtype->elemtype || !arrtype->elemtype->WriteDqmIfTypeSpecInner(writer)) return false;
    return writer.AddRecEmpty(DQMIF_TYPE_SPEC_ARRAY_END);
  }

  if (auto * slicetype = dynamic_cast<const OTypeArraySlice *>(this))
  {
    if (!writer.AddRecEmpty(DQMIF_TYPE_SPEC_SLICE_BEGIN)) return false;
    if (!slicetype->elemtype || !slicetype->elemtype->WriteDqmIfTypeSpecInner(writer)) return false;
    return writer.AddRecEmpty(DQMIF_TYPE_SPEC_SLICE_END);
  }

  if (auto * dyntype = dynamic_cast<const OTypeDynArray *>(this))
  {
    if (!writer.AddRecEmpty(DQMIF_TYPE_SPEC_DYN_ARRAY_BEGIN)) return false;
    if (!dyntype->elemtype || !dyntype->elemtype->WriteDqmIfTypeSpecInner(writer)) return false;
    return writer.AddRecEmpty(DQMIF_TYPE_SPEC_DYN_ARRAY_END);
  }

  if ((TK_FUNCTION == kind) || (TK_FUNCREF == kind))
  {
    return const_cast<OType *>(this)->WriteDqmIfTypeSpec(writer);
  }

  if (TK_OBJECT_TYPE == kind)
  {
    return const_cast<OType *>(this)->WriteDqmIfTypeSpec(writer);
  }

  return WriteDqmIfTypeRef(writer, DQMIF_TYPE_SPEC_NAME);
}

bool OType::WriteDqmIfTypeSpec(ODqmIfWriter & writer)
{
  if (auto * ptrtype = dynamic_cast<OTypePointer *>(this))
  {
    if (ptrtype->IsNullPointer())
    {
      return writer.Fail("Can not write nil pointer as a DQM interface type spec");
    }
    if (!ptrtype->IsTypedPointer())
    {
      return ptrtype->WriteDqmIfTypeRef(writer, DQMIF_TYPE_SPEC_SIMPLE);
    }
  }

  if ((TK_AUTOFREE == kind) || (TK_POINTER == kind) || (TK_ARRAY == kind) || (TK_ARRAY_SLICE == kind) || (TK_DYN_ARRAY == kind)
      || (TK_OBJECT_TYPE == kind))
  {
    if (!writer.AddRecEmpty(DQMIF_TYPE_SPEC_BEGIN)) return false;
    if (!WriteDqmIfTypeSpecInner(writer)) return false;
    return writer.AddRecEmpty(DQMIF_TYPE_SPEC_END);
  }

  return WriteDqmIfTypeRef(writer, DQMIF_TYPE_SPEC_SIMPLE);
}

bool OType::WriteDqmIfDecl(ODqmIfWriter & writer)
{
  if (!writer.AddRecStr(DQMIF_TYPE_BEGIN, name)) return false;
  if (!WriteDqmIfTypeSpec(writer)) return false;
  return writer.AddRecEmpty(DQMIF_TYPE_END);
}

bool OType::ContainsManagedStorage() const
{
  return (TK_OBJECT == kind) || (TK_DYNSTR == kind) || (TK_DYN_ARRAY == kind) || (TK_ANYVALUE == kind);
}

bool OType::SupportsUnionStorage() const
{
  OType * resolved = const_cast<OType *>(this)->ResolveAlias();
  if (resolved != this)
  {
    return resolved->SupportsUnionStorage();
  }

  switch (kind)
  {
    case TK_INT:
    case TK_FLOAT:
    case TK_BOOL:
    case TK_POINTER:
    case TK_ENUM:
    case TK_CHAR:
    case TK_WCHAR:
    case TK_FUNCREF:
    case TK_ROSTR:
      return true;

    case TK_ARRAY:
    {
      auto * array_type = static_cast<const OTypeArray *>(this);
      return array_type->elemtype && array_type->elemtype->SupportsUnionStorage();
    }

    case TK_STRUCT:
    case TK_UNION:
    {
      auto * compound_type = static_cast<const OCompoundType *>(this);
      for (OValSym * member : compound_type->member_order)
      {
        OType * storage_type = member ? member->GetStorageType() : nullptr;
        if (!storage_type || !storage_type->SupportsUnionStorage())
        {
          return false;
        }
      }
      return true;
    }

    default:
      return false;
  }
}

bool OTypeAlias::WriteDqmIfDecl(ODqmIfWriter & writer)
{
  if (!ptype)
  {
    return writer.Fail(format("Type alias {} has no target type", name));
  }
  if (!writer.AddRecStr(DQMIF_TYPE_BEGIN, name)) return false;
  if (!ptype->WriteDqmIfTypeSpec(writer)) return false;
  return writer.AddRecEmpty(DQMIF_TYPE_END);
}

void SConstAddress::MaskAbsoluteAddress()
{
  uint32_t ptrbits = TARGET_PTRSIZE * 8;
  if (ptrbits < 64)
  {
    address &= (uint64_t(1) << ptrbits) - 1;
  }
}

void SConstAddress::AddByteOffset(int64_t abyte_offset)
{
  if (symbol)
  {
    offset += abyte_offset;
  }
  else
  {
    address = uint64_t(int64_t(address) + abyte_offset);
    MaskAbsoluteAddress();
  }
}

LlConst * SConstAddress::CreateLlConst(LlType * ll_ptr_type) const
{
  if (symbol)
  {
    auto * ll_target = llvm::dyn_cast_or_null<LlConst>(symbol->ll_value);
    if (!ll_target)
    {
      throw logic_error("Constant address target symbol is not prepared in LLVM: " + symbol->name);
    }
    LlConst * ll_result = ll_target;
    if (0 != offset)
    {
      LlType * ll_intptr = LlType::getIntNTy(ll_ctx, TARGET_PTRSIZE * 8);
      LlConst * ll_offset = llvm::ConstantInt::get(ll_intptr, uint64_t(offset));
      ll_result = llvm::ConstantExpr::getGetElementPtr(LlType::getInt8Ty(ll_ctx), ll_target, ll_offset);
    }
    if (ll_ptr_type && ll_result->getType() != ll_ptr_type)
    {
      return llvm::ConstantExpr::getBitCast(ll_result, ll_ptr_type);
    }
    return ll_result;
  }

  if (0 == address)
  {
    return llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
  }

  LlType * ll_intptr = LlType::getIntNTy(ll_ctx, TARGET_PTRSIZE * 8);
  LlConst * ll_address = llvm::ConstantInt::get(ll_intptr, address);
  return llvm::ConstantExpr::getIntToPtr(ll_address, ll_ptr_type ? ll_ptr_type : llvm::PointerType::get(ll_ctx, 0));
}

OValue * OTypePointer::CreateValue()
{
  return new OValuePointer(this, 0);
}

LlConst * OValuePointer::CreateLlConst()
{
  if (string_literal_source)
  {
    LlConst * source = string_literal_source->GetLlConst();
    if (source->getType() == ptype->GetLlType())
    {
      return source;
    }
    return llvm::ConstantExpr::getBitCast(source, ptype->GetLlType());
  }

  if (has_string_literal)
  {
    auto * init = llvm::ConstantDataArray::getString(ll_ctx, string_literal);
    auto * global = new llvm::GlobalVariable(
        *ll_module,
        init->getType(),
        true,
        llvm::GlobalValue::PrivateLinkage,
        init,
        ".str.const");
    global->setAlignment(llvm::Align(1));
    return llvm::ConstantExpr::getBitCast(global, ptype->GetLlType());
  }

  return const_addr.CreateLlConst(ptype->GetLlType());
}

bool OValuePointer::CopyFrom(const OValue * src)
{
  auto * srcptr = dynamic_cast<const OValuePointer *>(src);
  if (!srcptr)
  {
    return false;
  }
  const_addr = srcptr->const_addr;
  has_string_literal = srcptr->has_string_literal;
  string_literal = srcptr->string_literal;
  if (srcptr->GetStringLiteral())
  {
    string_literal_source = srcptr->string_literal_source
        ? srcptr->string_literal_source
        : const_cast<OValuePointer *>(srcptr);
  }
  else
  {
    string_literal_source = nullptr;
  }
  ll_const = nullptr;
  return true;
}

bool OValuePointer::CalculateConstant(OExpr * expr, bool emit_errors)
{
  const_addr.Reset();
  has_string_literal = false;
  string_literal.clear();
  string_literal_source = nullptr;
  ll_const = nullptr;

  auto * dst_ptr = dynamic_cast<OTypePointer *>(ResolvedType());
  auto check_ptr_assignable = [&](OType * srctype) -> bool
  {
    auto * src_ptr = dynamic_cast<OTypePointer *>(srctype);
    if (dst_ptr && src_ptr && !g_compiler->CanAssignPointerImplicitly(dst_ptr, src_ptr))
    {
      if (emit_errors) g_compiler->Error(DQERR_PTR_TYPEMISM, dst_ptr->name, src_ptr->name);
      return false;
    }
    return true;
  };

  auto calc_indexed = [&](OExpr * base_expr, OExpr * idx_expr, bool subtract) -> bool
  {
    auto * base_ptr = dynamic_cast<OTypePointer *>(base_expr ? base_expr->ResolvedType() : nullptr);
    if (!base_ptr || !base_ptr->IsTypedPointer() || !base_ptr->basetype)
    {
      if (emit_errors) g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
      return false;
    }
    if (!check_ptr_assignable(base_ptr)) return false;

    OValuePointer base_val(base_ptr, 0);
    if (!base_val.CalculateConstant(base_expr, emit_errors) || base_val.GetStringLiteral())
    {
      if (emit_errors && base_val.GetStringLiteral()) g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
      return false;
    }
    int64_t idx = 0;
    if (!g_compiler->TryCalculateIntConstant(idx_expr, idx))
    {
      if (emit_errors) g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
      return false;
    }
    base_ptr->basetype->EnsureLayout();
    CopyFrom(&base_val);
    const_addr.AddByteOffset((subtract ? -idx : idx) * int64_t(base_ptr->basetype->bytesize));
    return true;
  };

  if (auto * strlit = dynamic_cast<OEmbStrLit *>(expr))
  {
    has_string_literal = true;
    string_literal = strlit->value;
    return true;
  }

  if (dynamic_cast<ONullLit *>(expr))
  {
    return true;
  }

  if (auto * varref = dynamic_cast<OLValueVar *>(expr))
  {
    auto * vsconst = dynamic_cast<OValSymConst *>(varref->pvalsym);
    auto * ptrvalue = (vsconst ? dynamic_cast<OValuePointer *>(vsconst->pvalue) : nullptr);
    if (ptrvalue)
    {
      if (!check_ptr_assignable(varref->ResolvedType())) return false;
      return CopyFrom(ptrvalue);
    }
    if (emit_errors && !vsconst)
    {
      g_compiler->Error(DQERR_CONSTEXPR_NONCONST_SYM, varref->pvalsym->name, "pointer");
    }
    return false;
  }

  if (auto * addrof = dynamic_cast<OAddrOfExpr *>(expr))
  {
    if (!check_ptr_assignable(addrof->ResolvedType())) return false;
    if (!addrof->target->TryCalculateConstantAddress(const_addr))
    {
      if (emit_errors)
      {
        g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
      }
      return false;
    }

    if (!const_addr.symbol)
    {
      const_addr.MaskAbsoluteAddress();
    }
    return true;
  }

  if (auto * ptridx = dynamic_cast<OPointerIndexExpr *>(expr))
  {
    return calc_indexed(ptridx->ptrexpr, ptridx->indexexpr, false);
  }

  if (auto * bin = dynamic_cast<OBinExpr *>(expr);
      bin && ((BINOP_ADD == bin->op) || (BINOP_SUB == bin->op)))
  {
    return calc_indexed(bin->left, bin->right, BINOP_SUB == bin->op);
  }

  if (auto * conv = dynamic_cast<OExprTypeConv *>(expr))
  {
    OType * srctype = conv->src->ResolvedType();
    if (srctype && (TK_INT == srctype->kind))
    {
      OValueInt intvalue(srctype, 0);
      if (!intvalue.CalculateConstant(conv->src, emit_errors))
      {
        return false;
      }

      const_addr.address = uint64_t(intvalue.value);
      const_addr.MaskAbsoluteAddress();
      return true;
    }

    if (srctype && (TK_POINTER == srctype->kind))
    {
      OValuePointer ptrvalue(srctype, 0);
      if (!ptrvalue.CalculateConstant(conv->src, emit_errors))
      {
        return false;
      }
      return CopyFrom(&ptrvalue);
    }

    if (srctype && (TK_OBJECT == srctype->kind))
    {
      auto * lval = dynamic_cast<OLValueExpr *>(conv->src);
      if (lval && lval->IsFixedObjectStorageExpr() && lval->TryCalculateConstantAddress(const_addr))
      {
        if (!const_addr.symbol) const_addr.MaskAbsoluteAddress();
        return true;
      }
    }
  }

  if (emit_errors)
  {
    g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
  }
  return false;
}

bool OValue::WriteDqmIfValue(ODqmIfWriter & writer)
{
  // Plain values are placeholders for constants stored in linked object data.
  return writer.AddRecEmpty(DQMIF_VALUE_LINKED);
}

bool OValuePointer::WriteDqmIfValue(ODqmIfWriter & writer)
{
  if (const_addr.symbol)
  {
    return writer.AddRecEmpty(DQMIF_VALUE_LINKED);
  }
  if (const string * value = GetStringLiteral())
  {
    return writer.AddRecStr(DQMIF_VALUE_EMBSTR_POINTER, *value);
  }
  return writer.AddRecU64(DQMIF_VALUE_INLINE, const_addr.address);
}

const string * OValuePointer::GetStringLiteral() const
{
  if (has_string_literal)
  {
    return &string_literal;
  }
  return (string_literal_source ? string_literal_source->GetStringLiteral() : nullptr);
}

LlValue * OTypePointer::GenerateConversion(OScope * scope, OExpr * src)
{
  OType * srctype = src->ResolvedType();
  if (!srctype)
  {
    throw logic_error("Pointer conversion requires a source type");
  }

  if (TK_ROSTR == srctype->kind && IsCCharPointerType(this))
  {
    return g_builtins->type_rostr->ExtractPChar(src->Generate(scope));
  }

  if (TK_POINTER == srctype->kind)
  {
    LlValue * ll_value = src->Generate(scope);
    if (ll_value->getType() == GetLlType())
    {
      return ll_value;
    }
    return ll_builder.CreateBitCast(ll_value, GetLlType());
  }

  if (TK_OBJECT == srctype->kind)
  {
    LlValue * ll_value = src->Generate(scope);
    if (ll_value->getType() == GetLlType())
    {
      return ll_value;
    }
    return ll_builder.CreateBitCast(ll_value, GetLlType());
  }

  OTypeInt * srcint = dynamic_cast<OTypeInt *>(srctype);
  if (srcint)
  {
    LlValue * ll_value = src->Generate(scope);
    LlType * ll_ptrint = LlType::getIntNTy(ll_ctx, TARGET_PTRSIZE * 8);

    if (srcint->bitlength < TARGET_PTRSIZE * 8)
    {
      ll_value = srcint->issigned
          ? ll_builder.CreateSExt(ll_value, ll_ptrint)
          : ll_builder.CreateZExt(ll_value, ll_ptrint);
    }
    else if (srcint->bitlength > TARGET_PTRSIZE * 8)
    {
      ll_value = ll_builder.CreateTrunc(ll_value, ll_ptrint);
    }

    return ll_builder.CreateIntToPtr(ll_value, GetLlType());
  }

  throw logic_error(format("Unsupported pointer conversion from \"{}\"", src->ptype->name));
}

bool OType::GenerateAssignment(OScope * scope, LlValue * targetaddr, OExpr * value, bool volatile_store)
{
  llvm::StoreInst * store = ll_builder.CreateStore(value->Generate(scope), targetaddr);
  store->setVolatile(volatile_store);
  return true;
}

uint32_t AlignUpU32(uint32_t avalue, uint32_t aalign)
{
  if (aalign <= 1)
  {
    return avalue;
  }
  uint64_t value = avalue;
  uint64_t align = aalign;
  return uint32_t(((value + align - 1) / align) * align);
}

uint32_t OType::EffectiveAlign(uint32_t aattr_align)
{
  EnsureLayout();
  return max<uint32_t>(max<uint32_t>(1, alignsize), aattr_align);
}

uint32_t EffectiveStorageAlign(OType * atype, uint32_t aattr_align)
{
  return atype ? atype->EffectiveAlign(aattr_align) : max<uint32_t>(1, aattr_align);
}

bool OValSym::WriteDqmIfAttributes(ODqmIfWriter & writer, uint64_t aextra_flags)
{
  uint64_t flags = aextra_flags;
  if (attr_is_overload) flags |= DQMIF_ATTRF_OVERLOAD;
  if (attr_is_override) flags |= DQMIF_ATTRF_OVERRIDE;
  if (attr_is_virtual)  flags |= DQMIF_ATTRF_VIRTUAL;
  if (attr_is_volatile) flags |= DQMIF_ATTRF_VOLATILE;
  if (is_ref_alias)     flags |= DQMIF_ATTRF_REF_ALIAS;
  if (ref_nullable)     flags |= DQMIF_ATTRF_REF_NULLABLE;
  if (attr_is_external) flags |= DQMIF_ATTRF_EXTERNAL;
  if (attr_has_linkage_name) flags |= DQMIF_ATTRF_HAS_LINKAGE_NAME;
  auto * objsym = dynamic_cast<OVsObject *>(this);
  if (objsym && objsym->IsObjectReference())   flags |= DQMIF_ATTRF_OBJECT_REF;
  if (objsym && objsym->IsFixedObjectStorage()) flags |= DQMIF_ATTRF_OBJECT_FIXED;
  if (MV_PRIVATE == member_visibility)   flags |= DQMIF_ATTRF_PRIVATE;
  if (MV_PROTECTED == member_visibility) flags |= DQMIF_ATTRF_PROTECTED;
  if (attr_is_abstract) flags |= DQMIF_ATTRF_ABSTRACT;
  if (attr_is_final)    flags |= DQMIF_ATTRF_FINAL;
  if (attr_is_inline)        flags |= DQMIF_ATTRF_INLINE;
  if (attr_is_always_inline) flags |= DQMIF_ATTRF_ALWAYS_INLINE;
  if (attr_is_noinline)      flags |= DQMIF_ATTRF_NOINLINE;
  if (attr_no_read)          flags |= DQMIF_ATTRF_NOREAD;
  if (attr_no_write)         flags |= DQMIF_ATTRF_NOWRITE;
  if (attr_is_used)          flags |= DQMIF_ATTRF_USED;
  if (is_anonymous_union)    flags |= DQMIF_ATTRF_ANONYMOUS_UNION;

  if (flags && !writer.AddRecU64(DQMIF_ATTR_FLAGS, flags)) return false;
  if (attr_align && !writer.AddRecI32(DQMIF_ATTR_ALIGN_VALUE, int32_t(attr_align))) return false;
  if (!attr_external_linkage_name.empty()
      && !writer.AddRecStr(DQMIF_ATTR_EXT_LINK_NAME, attr_external_linkage_name)) return false;
  if (!attr_section_name.empty()
      && !writer.AddRecStr(DQMIF_ATTR_SECTION_NAME, attr_section_name)) return false;
  if (attr_has_linkage_name
      && !writer.AddRecStr(DQMIF_ATTR_LINK_NAME, attr_linkage_name)) return false;

  return true;
}



void OValSym::GenGlobalDecl(bool apublic, OValue * ainitval)
{
  if (attr_is_external)
  {
    GenGlobalImportDecl();
    return;
  }

  if (VSK_VARIABLE == kind)
  {
    LlLinkType  linktype =
      ((apublic || attr_has_linkage_name) ? LlLinkType::ExternalLinkage
                                          : LlLinkType::InternalLinkage);

    OType *           storage_type = GetStorageType();
    LlType *          ll_type  = storage_type->GetLlType();
    LlConst *         ll_init_val = (ainitval ? ainitval->GetLlConst()
                                              : llvm::Constant::getNullValue(ll_type));
    string            ll_name = GetLinkageName(apublic);

    llvm::GlobalVariable * gv = new llvm::GlobalVariable(*ll_module, ll_type, false, linktype, ll_init_val, ll_name);
    ll_value = gv;
    gv->setAlignment(llvm::Align(EffectiveStorageAlign(storage_type, attr_align)));
    if (!attr_section_name.empty())
    {
      gv->setSection(attr_section_name);
    }

    if (g_opt.dbg_info)
    {
      llvm::DIGlobalVariableExpression * debug_expr = di_builder->createGlobalVariableExpression(
          g_module->GetDiScope(), // The canonical module path as nested scopes
          name,                   // The name in the source code
          "",                     // Let GDB use the structured module-qualified name
          scpos.scfile->di_file, // The file where it is declared
          scpos.line,         // The line number in the source code (example: line 10)
          // Globals are described at their actual storage address.  Object
          // reference variables (and ref aliases) therefore need the pointer
          // storage type here, rather than their source-level referent type.
          // Otherwise GDB interprets the pointer slot as an inline object.
          storage_type->GetDiType(), // The debug type
          not apublic         // Is it local to the compile unit? (false for true globals)
      );
      gv->addDebugInfo(debug_expr);
    }

  }
  else if (VSK_CONST == kind)
  {
    OValSymConst * vsconst = static_cast<OValSymConst *>(this);
    OType * resolved_type = ResolvedType();
    bool needs_global = resolved_type
        && (TK_ARRAY == resolved_type->kind || TK_STRUCT == resolved_type->kind
            || (vsconst->pvalue && !vsconst->pvalue->CanWriteDqmIfInline()));
    if (needs_global)
    {
      LlLinkType  linktype =
        ((apublic || attr_has_linkage_name) ? LlLinkType::ExternalLinkage
                                            : LlLinkType::InternalLinkage);

      LlType * ll_type = ptype->GetLlType();
      LlConst * ll_init_val = vsconst->pvalue->GetLlConst();
      string ll_name = GetLinkageName(apublic);

      llvm::GlobalVariable * gv =
          new llvm::GlobalVariable(*ll_module, ll_type, true, linktype, ll_init_val, ll_name);
      ll_value = gv;
      gv->setAlignment(llvm::Align(EffectiveStorageAlign(ptype, attr_align)));
      if (!attr_section_name.empty())
      {
        gv->setSection(attr_section_name);
      }
    }
    else
    {
      ll_value = vsconst->pvalue->GetLlConst();
    }
  }

  PreserveUsedDefinition(ll_value);
}

void OValSym::PreserveUsedDefinition(LlValue * avalue)
{
  if (!attr_is_used)
  {
    return;
  }
  if (auto * global_value = llvm::dyn_cast_or_null<llvm::GlobalValue>(avalue))
  {
    llvm::appendToUsed(*ll_module, {global_value});
  }
}

void OValSym::GenGlobalImportDecl()
{
  if (ll_value)
  {
    return;
  }

  if (VSK_VARIABLE == kind)
  {
    OType *  storage_type = GetStorageType();
    LlType * ll_type = storage_type->GetLlType();
    string   ll_name = (attr_is_external
                        ? (attr_external_linkage_name.empty() ? name : attr_external_linkage_name)
                        : GetLinkageName(true));
    if (llvm::GlobalValue * existing = ll_module->getNamedValue(ll_name))
    {
      ll_value = existing;
      return;
    }

    llvm::GlobalVariable * gv =
        new llvm::GlobalVariable(*ll_module, ll_type, false, LlLinkType::ExternalLinkage, nullptr, ll_name);
    ll_value = gv;
    gv->setAlignment(llvm::Align(EffectiveStorageAlign(storage_type, attr_align)));
    if (!attr_section_name.empty())
    {
      gv->setSection(attr_section_name);
    }
  }
  else if (VSK_CONST == kind)
  {
    auto * vsconst = static_cast<OValSymConst *>(this);
    OType * resolved_type = ResolvedType();
    bool linked_const = vsconst->pvalue && (typeid(*vsconst->pvalue) == typeid(OValue));
    if (!resolved_type || (!linked_const && TK_ARRAY != resolved_type->kind && TK_STRUCT != resolved_type->kind))
    {
      return;
    }
    LlType * ll_type = ptype->GetLlType();
    string   ll_name = GetLinkageName(true);
    if (llvm::GlobalValue * existing = ll_module->getNamedValue(ll_name))
    {
      ll_value = existing;
      return;
    }

    llvm::GlobalVariable * gv =
        new llvm::GlobalVariable(*ll_module, ll_type, true, LlLinkType::ExternalLinkage, nullptr, ll_name);
    ll_value = gv;
    gv->setAlignment(llvm::Align(EffectiveStorageAlign(ptype, attr_align)));
    if (!attr_section_name.empty())
    {
      gv->setSection(attr_section_name);
    }
  }
}

string OValSym::GetLinkageName(bool apublic, const string & asymbol_name) const
{
  string symbol_name = (asymbol_name.empty() ? name : asymbol_name);
  if (attr_has_linkage_name)
  {
    return attr_linkage_name;
  }

  if (!apublic)
  {
    return symbol_name;
  }

  string module_name = owner_module_name.empty() ? (module ? module->name : (g_module ? g_module->name : "")) : owner_module_name;
  return OModuleIntf::LinkerSymbolNameForModule(module_name, symbol_name);
}

OValSym::~OValSym()
{
  OExpr::DeleteTree(field_init_expr);
  field_init_expr = nullptr;
}

bool OValSym::IsObjectType() const
{
  return dynamic_cast<OTypeObject *>(ptype ? ptype->ResolveAlias() : nullptr);
}

bool OValSym::HasGlobalStorage() const
{
  if (owner_function || IsRefLike())
  {
    return false;
  }
  if (VSK_VARIABLE == kind)
  {
    return true;
  }
  if (VSK_CONST == kind)
  {
    OType * resolved = ResolvedType();
    return resolved && (TK_ARRAY == resolved->kind || TK_STRUCT == resolved->kind);
  }
  return false;
}

bool OValSym::GenerateFieldInitStore(OScope * scope, LlValue * ll_field_addr)
{
  return field_init_expr && ptype
      && ptype->GenerateAssignment(scope, ll_field_addr, field_init_expr, attr_is_volatile);
}

OType * OValSym::GetStorageType() const
{
  return (IsRefLike() ? ptype->GetPointerType() : ptype);
}

bool OValSym::RequiresCleanup() const
{
  return (VSK_VARIABLE == kind || VSK_PARAMETER == kind)
      && ptype && ptype->RequiresCleanup()
      && !IsRefLike() && ("result" != name);
}

void OValSym::GenerateCleanup(OScope * scope, LlValue * addr)
{
  if (!addr)
  {
    addr = ll_value;
  }
  if (addr && ptype && ptype->RequiresCleanup())
  {
    ptype->GenerateCleanup(scope, addr);
  }
}

bool OValSym::WriteDqmIfDecl(ODqmIfWriter & writer)
{
  if (VSK_VARIABLE != kind)
  {
    return writer.Fail(format("Unsupported value symbol in DQM interface: {}", name));
  }
  if (!ptype)
  {
    return writer.Fail(format("Variable {} has no type", name));
  }

  if (!writer.AddRecStr(DQMIF_VAR_BEGIN, name)) return false;
  string declaration_pos = scpos.Format();
  if (declaration_pos.empty()) declaration_pos = declaration_position;
  if (!declaration_pos.empty() && !writer.AddRecStr(DQMIF_DECL_SOURCE_POS, declaration_pos)) return false;
  if (!WriteDqmIfAttributes(writer)) return false;
  if (!ptype->WriteDqmIfTypeSpec(writer)) return false;
  return writer.AddRecEmpty(DQMIF_VAR_END);
}

bool OValSymConst::WriteDqmIfDecl(ODqmIfWriter & writer)
{
  if (!ptype)
  {
    return writer.Fail(format("Constant {} has no type", name));
  }
  if (!pvalue)
  {
    return writer.Fail(format("Constant {} has no value", name));
  }

  if (!writer.AddRecStr(DQMIF_CONST_BEGIN, name)) return false;
  string declaration_pos = scpos.Format();
  if (declaration_pos.empty()) declaration_pos = declaration_position;
  if (!declaration_pos.empty() && !writer.AddRecStr(DQMIF_DECL_SOURCE_POS, declaration_pos)) return false;
  if (!WriteDqmIfAttributes(writer)) return false;
  if (!ptype->WriteDqmIfTypeSpec(writer)) return false;
  if (!pvalue->WriteDqmIfValue(writer)) return false;
  return writer.AddRecEmpty(DQMIF_CONST_END);
}

void OValSym::ApplyAttributes(OAttr * attr, EAttrTarget atarget)
{
  if (!attr || !attr->flags)
  {
    return;
  }

  attr->CheckInvalidAttributes(atarget);

  if ((ATGT_FUNCTION == atarget) || (ATGT_GLOBAL_VAR == atarget) || (ATGT_GLOBAL_CONST == atarget)
      || (ATGT_STRUCT_MEMBER == atarget))
  {
    if (attr->IsSet(ATTF_ALIGN))
    {
      attr_align = attr->align_value;
    }
  }

  if (ATGT_GLOBAL_VAR == atarget)
  {
    if (attr->IsSet(ATTF_EXTERNAL))
    {
      attr_is_external = true;
      attr_external_linkage_name = attr->external_linkage_name;
    }
  }

  if ((ATGT_FUNCTION == atarget) || (ATGT_GLOBAL_VAR == atarget) || (ATGT_GLOBAL_CONST == atarget))
  {
    attr_is_used = attr->IsSet(ATTF_USED);
    if (attr->IsSet(ATTF_SECTION))
    {
      attr_section_name = attr->section_name;
    }
    if (attr->IsSet(ATTF_EXPORT))
    {
      attr_has_linkage_name = true;
      attr_linkage_name = attr->export_linkage_name;
    }
    else if (attr->IsSet(ATTF_CEXPORT))
    {
      attr_has_linkage_name = true;
      attr_linkage_name = name;
    }
  }

  if (ATGT_FUNCTION == atarget)
  {
    attr_is_overload = attr->IsSet(ATTF_OVERLOAD);
    attr_is_override = attr->IsSet(ATTF_OVERRIDE);
    attr_is_virtual  = attr->IsSet(ATTF_VIRTUAL);
    attr_is_abstract = attr->IsSet(ATTF_ABSTRACT);
    attr_is_final    = attr->IsSet(ATTF_FINAL);
    attr_is_inline   = attr->IsSet(ATTF_INLINE);
    attr_is_always_inline = attr->IsSet(ATTF_ALWAYS_INLINE);
    attr_is_noinline = attr->IsSet(ATTF_NOINLINE);
  }

  if ((ATGT_GLOBAL_VAR == atarget) || (ATGT_STRUCT_MEMBER == atarget))
  {
    attr_is_volatile = attr->IsSet(ATTF_VOLATILE);
    attr_no_read = attr->IsSet(ATTF_NOREAD);
    attr_no_write = attr->IsSet(ATTF_NOWRITE);
  }
}

OExpr::OExpr()
{
  ptype = g_builtins->type_int;
}

OTypeObject * OExpr::GetExceptionObjectType() const
{
  OType * type = ResolvedType();
  if (auto * object_type = dynamic_cast<OTypeObject *>(type))
  {
    return object_type;
  }
  if (auto * ptrtype = dynamic_cast<OTypePointer *>(type))
  {
    return dynamic_cast<OTypeObject *>(ptrtype->basetype ? ptrtype->basetype->ResolveAlias() : nullptr);
  }
  return nullptr;
}


int OTypePointer::AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert)
{
  OExpr * src = *rexpr;
  OType * resolved_src = src->ResolvedType();
  ETypeKind tks = resolved_src->kind;
  bool is_explicit_cast = (aflags & EXPCF_EXPLICIT_CAST);
  bool is_cchar_ptr = IsCCharPointerType(this);

  if (is_cchar_ptr && TK_ROSTR == tks)
  {
    return WrapTypeConv(rexpr, convert);
  }

  if (is_cchar_ptr && (TK_EMBSTR == tks))
  {
    if (convert) *rexpr = new OEmbStrMetaFieldExpr(src, ESMF_PCHAR);
    return 1;
  }

  if (TK_POINTER != tks)
  {
    if (is_explicit_cast && (TK_INT == tks))
    {
      if (!g_compiler->IsPointerWidthIntegerType(resolved_src))
      {
        int64_t const_value = 0;
        if (!g_compiler->TryCalculateIntConstant(src, const_value))
        {
          if (aflags & EXPCF_GENERATE_ERRORS) g_compiler->Error(DQERR_CAST_PTR_WIDTH_MISM, resolved_src->name);
          return -1;
        }
        if (!g_compiler->FitsPointerWidthConstant(static_cast<OTypeInt *>(resolved_src), const_value))
        {
          if (aflags & EXPCF_GENERATE_ERRORS) g_compiler->ErrorTxt(DQERR_CAST_PTR_CONST_RANGE, to_string(const_value));
          return -1;
        }
      }
      return WrapTypeConv(rexpr, convert);
    }

    uint8_t charlit = 0;
    if ((TK_INT == tks) && is_cchar_ptr && IsCharLiteralExpr(src, charlit))
    {
      if (convert) *rexpr = new OCharLitToEmbStrPtrExpr(charlit);
      return 1;
    }

    if (is_explicit_cast && (TK_OBJECT == tks))
    {
      return WrapTypeConv(rexpr, convert);
    }

    return OType::AnalyzeConversion(rexpr, aflags, convert);
  }

  if (is_explicit_cast)
  {
    return WrapTypeConv(rexpr, convert);
  }

  if (!g_compiler->CanAssignPointerImplicitly(this, static_cast<OTypePointer *>(resolved_src)))
  {
    if (aflags & EXPCF_GENERATE_ERRORS) g_compiler->Error(DQERR_PTR_TYPEMISM, this->name, resolved_src->name);
    return -1;
  }

  return 0;
}

int OType::AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert)
{
  OType * resolved_src = (*rexpr)->ResolvedType();
  return (kind == resolved_src->kind) ? 0 : ConversionError(resolved_src, aflags);
}

bool OType::ConvertFromExpr(OExpr ** rexpr, uint32_t aflags)
{
  return AnalyzeConversion(rexpr, aflags, true) >= 0;
}

int OType::GetConversionCostFromExpr(OExpr * expr, uint32_t aflags)
{
  // Cost queries only probe the rules: they never rewrite the expression or report errors.
  return AnalyzeConversion(&expr, aflags & ~EXPCF_GENERATE_ERRORS, false);
}

// Reports the generic "invalid cast" / "assignment type mismatch" error and returns the -1 failure cost.
int OType::ConversionError(OType * srctype, uint32_t aflags)
{
  if (aflags & EXPCF_GENERATE_ERRORS)
  {
    string srcname = (srctype ? srctype->name : "?");
    if (aflags & EXPCF_EXPLICIT_CAST)
    {
      g_compiler->Error(DQERR_CAST_INVALID, srcname, name);
    }
    else
    {
      g_compiler->Error(DQERR_TYPEMISM_STMT_ASSIGN, "Assignment", name, srcname);
    }
  }
  return -1;
}

// Wraps *rexpr into a type conversion node to this type (only when converting) and returns the given cost.
int OType::WrapTypeConv(OExpr ** rexpr, bool convert, int cost)
{
  if (convert)
  {
    *rexpr = new OExprTypeConv(this, *rexpr);
    FoldExprTreeAfterTypeRewrite(rexpr);
  }
  return cost;
}

bool OType::IsStringFamily()
{
  OType * resolved = ResolveAlias();
  return resolved && resolved->IsString();
}

bool OType::IsStringComparable()
{
  OType * resolved = ResolveAlias();
  return resolved && (resolved->IsString() || IsCCharPointerType(resolved));
}

bool OType::IsTextSource()
{
  OType * resolved = ResolveAlias();
  return resolved
      && (resolved->IsString()
          || resolved == g_builtins->type_char
          || IsCCharPointerType(resolved));
}

EPropertyAccessorMismatch OValSymProperty::MatchMethod(OValSymFunc * method, bool write) const
{
  auto * sig = dynamic_cast<OTypeFunc *>(method ? method->ptype : nullptr);
  if (!sig || sig->params.empty())
  {
    return PAM_SIGNATURE;
  }

  size_t expected_explicit = indices.size() + (write ? 1 : 0);
  if (sig->params.size() != expected_explicit + 1)
  {
    return PAM_SIGNATURE;
  }
  if (write ? (sig->rettype != nullptr) : !SameType(sig->rettype))
  {
    return write ? PAM_SIGNATURE : PAM_TYPE;
  }

  for (size_t i = 0; i < indices.size(); ++i)
  {
    OFuncParam * param = sig->params[i + 1];
    const OPropertyIndex & index = indices[i];
    if (param->mode != index.mode)
    {
      return PAM_MODE;
    }
    if (!param->ptype || !index.ptype || (param->ptype->ResolveAlias() != index.ptype->ResolveAlias()))
    {
      return write ? PAM_SIGNATURE : PAM_TYPE;
    }
  }

  if (write)
  {
    OFuncParam * value_param = sig->params.back();
    if (FPM_REF == value_param->mode || FPM_REFOUT == value_param->mode || FPM_REFNIL == value_param->mode)
    {
      return PAM_MODE;
    }
    if (!SameType(value_param->ptype))
    {
      return IsIndexed() ? PAM_SIGNATURE : PAM_TYPE;
    }
  }
  return PAM_NONE;
}

EPropertyAccessorStatus OValSymProperty::ResolveAccessor(OCompoundType * owner_type,
                                                         const string & accessor_name,
                                                         bool write,
                                                         OValSym *& raccessor,
                                                         OCompoundType *& rdecl_type,
                                                         OTypeObject * context_owner) const
{
  if (accessor_name.empty())
  {
    return PAS_OK;
  }
  if (!owner_type)
  {
    return PAS_NOT_FOUND;
  }

  OCompoundType * decl_type = nullptr;
  OValSym * symbol = owner_type->FindMemberSymbol(accessor_name, &decl_type);
  if (!symbol || !decl_type)
  {
    return PAS_NOT_FOUND;
  }
  if (context_owner && !decl_type->IsAccessorVisible(symbol, context_owner))
  {
    return PAS_NOT_VISIBLE;
  }
  if (dynamic_cast<OValSymProperty *>(symbol))
  {
    return PAS_IS_PROPERTY;
  }

  if (VSK_FUNCTION != symbol->kind)
  {
    if (IsIndexed())
    {
      return PAS_INDEXED_REQUIRES_METHOD;
    }
    if (!SameType(symbol->ptype))
    {
      return PAS_TYPE_MISMATCH;
    }
    raccessor = symbol;
    rdecl_type = decl_type;
    return PAS_OK;
  }

  vector<OValSymFunc *> candidates;
  if (auto * method = dynamic_cast<OValSymFunc *>(symbol))
  {
    candidates.push_back(method);
  }
  else if (auto * overloads = dynamic_cast<OValSymOverloadSet *>(symbol))
  {
    candidates = overloads->funcs;
  }

  OValSymFunc * match = nullptr;
  EPropertyAccessorMismatch best_mismatch = PAM_SIGNATURE;
  for (OValSymFunc * candidate : candidates)
  {
    if (!candidate)
    {
      continue;
    }
    EPropertyAccessorMismatch mismatch = MatchMethod(candidate, write);
    if (PAM_NONE == mismatch)
    {
      if (match)
      {
        return PAS_AMBIGUOUS;
      }
      match = candidate;
    }
    else if (PAM_MODE == mismatch || (PAM_TYPE == mismatch && PAM_MODE != best_mismatch))
    {
      best_mismatch = mismatch;
    }
  }

  if (!match)
  {
    if (PAM_MODE == best_mismatch)
    {
      return PAS_MODE_MISMATCH;
    }
    if (PAM_TYPE == best_mismatch)
    {
      return PAS_TYPE_MISMATCH;
    }
    return PAS_SIGNATURE_MISMATCH;
  }

  raccessor = match;
  rdecl_type = decl_type;
  return PAS_OK;
}
