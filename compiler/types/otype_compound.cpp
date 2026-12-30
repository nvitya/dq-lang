/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    otype_compound.cpp
 * authors: nvitya
 * created: 2026-05-22
 * brief:   object type and value symbol helpers
 */

#include "otype_compound.h"
#include "dqc_ast.h"

#include <limits>
#include <utility>

#include "dqm_if.h"
#include "dq_module.h"
#include "dqc.h"
#include "expressions.h"
#include "otype_func.h"
#include "otype_array.h"
#include "otype_string.h"
#include "otype_anyvalue.h"
#include "scope_builtins.h"
#include <llvm/IR/GlobalVariable.h>
#include <llvm/IR/ConstantFold.h>

OValSym * OTypeObject::CreateValSym(OScPosition & apos, const string aname)
{
  return new OVsObject(apos, aname, this);
}

OValSym * OTypeAlias::CreateValSym(OScPosition & apos, const string aname)
{
  if (dynamic_cast<OTypeObject *>(ResolveAlias()))
  {
    return new OVsObject(apos, aname, this);
  }
  return OType::CreateValSym(apos, aname);
}

bool OTypeObject::IsSameOrDerivedFrom(OCompoundType * abase) const
{
  if (!abase)
  {
    return false;
  }

  if (g_builtins && abase == g_builtins->type_object)
  {
    return true;
  }

  for (const OTypeObject * cur = this; cur; cur = cur->GetBaseObject())
  {
    if (cur == abase)
    {
      return true;
    }
  }
  return false;
}

bool OTypeObject::HasTrivialDefaultConstructor() const
{
  return constructors.empty();
}

OValSymFunc * OTypeObject::FindSpecialMethod(EObjectSpecFuncKind akind, size_t auser_arg_count) const
{
  if (OSF_CREATE == akind)
  {
    for (OValSymFunc * ctor : constructors)
    {
      OTypeFunc * sig = dynamic_cast<OTypeFunc *>(ctor ? ctor->ptype : nullptr);
      if (!sig || sig->params.empty())
      {
        continue;
      }
      size_t user_params = sig->params.size() - 1; // hidden __this
      if ((size_t(-1) == auser_arg_count) || (user_params == auser_arg_count))
      {
        return ctor;
      }
    }
    return nullptr;
  }

  if (OSF_DESTROY == akind)
  {
    return destructor;
  }

  return nullptr;
}

OValSymFunc * OTypeObject::FindConstructorForArgs(const vector<OExpr *> & aargs, bool * rambiguous, OExpr ** rejected_pack) const
{
  if (rambiguous)
  {
    *rambiguous = false;
  }

  OValSymFunc * best_func = nullptr;
  TFuncCallMatchScore best_score;
  bool ambiguous = false;

  for (OValSymFunc * ctor : constructors)
  {
    OTypeFunc * sig = dynamic_cast<OTypeFunc *>(ctor ? ctor->ptype : nullptr);
    if (!sig || sig->params.empty())
    {
      continue;
    }

    size_t hidden_this_count = 1;
    size_t required_user_count = sig->RequiredParamCount();
    if (required_user_count > 0)
    {
      required_user_count -= hidden_this_count;
    }

    if (aargs.size() < required_user_count)
    {
      continue;
    }
    if (!sig->has_varargs && (aargs.size() + hidden_this_count > sig->params.size()))
    {
      continue;
    }

    TFuncCallMatchScore score;
    bool match = true;
    for (size_t i = 0; i < aargs.size(); ++i)
    {
      OExpr * arg = aargs[i];
      if (!arg)
      {
        match = false;
        break;
      }

      size_t param_index = i + hidden_this_count;
      if (param_index >= sig->params.size())
      {
        score.uses_varargs = true;
        continue;
      }

      OFuncParam * fparam = sig->params[param_index];
      if (!fparam)
      {
        match = false;
        break;
      }

      if (!fparam->IsRefLike())
      {
        match = score.MatchValue(fparam->ptype, arg, rejected_pack);
        if (!match) break;
        continue;
      }

      if (dynamic_cast<ONullLit *>(arg))
      {
        if (FPM_REFNIL != fparam->mode)
        {
          match = false;
          break;
        }
        continue;
      }

      OLValueExpr * arglval = dynamic_cast<OLValueExpr *>(arg);
      OValSym * rootvalsym = (arglval ? g_compiler->GetAssignRootValSym(arglval) : nullptr);
      bool bind_ok = (arglval != nullptr)
          && (FPM_REFIN == fparam->mode || !arglval->IsReadOnlyTextElement());
      if (bind_ok && rootvalsym)
      {
        bind_ok = ((VSK_CONST != rootvalsym->kind) && rootvalsym->IsRefWriteable());
      }
      if (!bind_ok || !OTypeFunc::SameRefBindingType(fparam->ptype, arg->ptype))
      {
        match = false;
        break;
      }
    }

    if (!match)
    {
      continue;
    }

    for (size_t i = aargs.size() + hidden_this_count; i < sig->params.size(); ++i)
    {
      if (!sig->params[i]->defvalue)
      {
        match = false;
        break;
      }
      ++score.defaults;
    }

    if (!match)
    {
      continue;
    }

    if (!best_func)
    {
      best_func = ctor;
      best_score = score;
      ambiguous = false;
      continue;
    }

    int cmp = OTypeFunc::CompareCallCandidateScore(score, best_score);
    if (cmp < 0)
    {
      best_func = ctor;
      best_score = score;
      ambiguous = false;
    }
    else if (0 == cmp)
    {
      ambiguous = true;
    }
  }

  if (rambiguous)
  {
    *rambiguous = ambiguous;
  }
  return (ambiguous ? nullptr : best_func);
}

OValSymFunc * OTypeObject::FindConstructorMatchingSignature(OValSymFunc * acontract_ctor) const
{
  if (!acontract_ctor)
  {
    return FindSpecialMethod(OSF_CREATE, 0);
  }

  for (OValSymFunc * ctor : constructors)
  {
    if (acontract_ctor->UserSignaturesMatch(ctor))
    {
      return ctor;
    }
  }
  return nullptr;
}

bool OTypeObject::SupportsConstructorContractFrom(OTypeObject * abase) const
{
  if (!abase || !IsSameOrDerivedFrom(abase))
  {
    return false;
  }

  for (OValSymFunc * contract_ctor : abase->ConstructorContractSlots())
  {
    if (!contract_ctor)
    {
      if (!HasTrivialDefaultConstructor() && !FindConstructorMatchingSignature(nullptr))
      {
        return false;
      }
      continue;
    }
    if (!FindConstructorMatchingSignature(contract_ctor))
    {
      return false;
    }
  }
  return true;
}

vector<OValSymFunc *> OTypeObject::ConstructorContractSlots() const
{
  vector<OValSymFunc *> result;
  if (auto * base_obj = GetBaseObject())
  {
    for (OValSymFunc * base_contract : base_obj->ConstructorContractSlots())
    {
      result.push_back(FindConstructorMatchingSignature(base_contract));
    }
  }

  bool has_default_contract = false;
  for (OValSymFunc * ctor : constructors)
  {
    OTypeFunc * sig = dynamic_cast<OTypeFunc *>(ctor ? ctor->ptype : nullptr);
    if (sig && sig->params.size() == 1)
    {
      has_default_contract = true;
      break;
    }
  }
  if (HasTrivialDefaultConstructor() && !has_default_contract)
  {
    result.push_back(nullptr);
  }

  for (OValSymFunc * ctor : constructors)
  {
    bool inherited_slot = false;
    for (OValSymFunc * existing : result)
    {
      if ((existing == ctor) || (existing && existing->UserSignaturesMatch(ctor)))
      {
        inherited_slot = true;
        break;
      }
    }
    if (!inherited_slot)
    {
      result.push_back(ctor);
    }
  }
  return result;
}

int OTypeObject::FindConstructorContractSlot(OValSymFunc * acontract_ctor) const
{
  vector<OValSymFunc *> slots = ConstructorContractSlots();
  for (size_t i = 0; i < slots.size(); ++i)
  {
    OValSymFunc * slot_ctor = slots[i];
    if (!acontract_ctor)
    {
      if (!slot_ctor)
      {
        return int(i);
      }
      OTypeFunc * sig = dynamic_cast<OTypeFunc *>(slot_ctor->ptype);
      if (sig && sig->params.size() == 1)
      {
        return int(i);
      }
      continue;
    }
    if (slot_ctor && acontract_ctor->UserSignaturesMatch(slot_ctor))
    {
      return int(i);
    }
  }
  return -1;
}

OValSymFunc * OTypeObject::FindVirtualBaseMethod(OValSymFunc * afunc, OCompoundType ** rdecl_type) const
{
  OTypeFunc * fsig = dynamic_cast<OTypeFunc *>(afunc ? afunc->ptype : nullptr);
  if (!fsig)
  {
    return nullptr;
  }

  auto matches_method_signature = [fsig](OValSymFunc * method) -> bool
  {
    OTypeFunc * msig = dynamic_cast<OTypeFunc *>(method ? method->ptype : nullptr);
    if (!msig || !method->attr_is_virtual)
    {
      return false;
    }
    if (fsig->has_varargs != msig->has_varargs
        || fsig->ResolvedRetType() != msig->ResolvedRetType()
        || fsig->params.size() != msig->params.size())
    {
      return false;
    }
    for (size_t i = 1; i < fsig->params.size(); ++i)
    {
      OFuncParam * left = fsig->params[i];
      OFuncParam * right = msig->params[i];
      if (!left || !right || left->mode != right->mode || !left->ptype || !right->ptype
          || left->ptype->ResolveAlias() != right->ptype->ResolveAlias())
      {
        return false;
      }
    }
    return true;
  };

  for (OTypeObject * cur = GetBaseObject(); cur; cur = cur->GetBaseObject())
  {
    OValSym * vs = cur->member_scope.FindValSym(afunc->name, nullptr, false);
    if (auto * method = dynamic_cast<OValSymFunc *>(vs))
    {
      if (matches_method_signature(method))
      {
        if (rdecl_type)
        {
          *rdecl_type = cur;
        }
        return method;
      }
    }
    else if (auto * ovset = dynamic_cast<OValSymOverloadSet *>(vs))
    {
      for (OValSymFunc * method : ovset->funcs)
      {
        if (matches_method_signature(method))
        {
          if (rdecl_type)
          {
            *rdecl_type = cur;
          }
          return method;
        }
      }
    }
  }

  return nullptr;
}

int OTypeObject::FindVirtualSlot(OValSymFunc * afunc) const
{
  if (!afunc)
  {
    return -1;
  }
  OValSymFunc * base_virtual = afunc;
  if (afunc->owner_compound_type == this && afunc->attr_is_override)
  {
    base_virtual = FindVirtualBaseMethod(afunc);
  }

  for (size_t i = 0; i < virtual_methods.size(); ++i)
  {
    OValSymFunc * slot_func = virtual_methods[i];
    if (slot_func == afunc || slot_func == base_virtual)
    {
      return int(i);
    }
    auto * slot_owner = dynamic_cast<OTypeObject *>(slot_func ? slot_func->owner_compound_type : nullptr);
    if (slot_owner && base_virtual && slot_owner->FindVirtualBaseMethod(slot_func) == base_virtual)
    {
      return int(i);
    }
  }
  return -1;
}

void OTypeObject::UpdateObjectInheritanceFlags()
{
  virtual_methods.clear();
  if (GetBaseObject())
  {
    virtual_methods = GetBaseObject()->virtual_methods;
  }

  is_polymorphic = (base_type && base_type->is_polymorphic);
  is_abstract = false;

  auto register_method = [&](OValSymFunc * fn)
  {
    if (!fn)
    {
      return;
    }
    if (fn->attr_is_virtual || fn->attr_is_override)
    {
      is_polymorphic = true;
      if (fn->attr_is_override)
      {
        OValSymFunc * base_virtual = FindVirtualBaseMethod(fn);
        int slot = FindVirtualSlot(base_virtual);
        if (slot >= 0)
        {
          virtual_methods[size_t(slot)] = fn;
        }
      }
      else
      {
        virtual_methods.push_back(fn);
      }
    }
    if (fn->attr_is_abstract)
    {
      is_abstract = true;
    }
  };

  for (auto & [name, vs] : member_scope.valsyms)
  {
    (void)name;
    if (auto * fn = dynamic_cast<OValSymFunc *>(vs))
    {
      register_method(fn);
    }
    else if (auto * ovset = dynamic_cast<OValSymOverloadSet *>(vs))
    {
      for (OValSymFunc * fn : ovset->funcs)
      {
        register_method(fn);
      }
    }
  }

  for (OValSymFunc * fn : virtual_methods)
  {
    if (fn && fn->attr_is_abstract)
    {
      is_abstract = true;
      break;
    }
  }
}

void OTypeObject::GenVTableGlobal(bool apublic)
{
  EnsureLayout();

  if (ll_typeinfo && (!is_polymorphic || ll_vtable))
  {
    return;
  }

  llvm::PointerType * ptr_type = llvm::PointerType::get(ll_ctx, 0);
  bool is_imported = (module != nullptr) && (module != g_module);
  if (!is_imported && !apublic && g_module && g_module->scope_pub->FindType(name, nullptr, false) == this)
  {
    apublic = true;
  }

  string module_name = module ? module->name : (g_module ? g_module->name : "");
  auto mangle_symbol = [&](const char * prefix) -> string
  {
    string raw = prefix + name;
    return module_name.empty() ? raw : OModuleIntf::LinkerSymbolNameForModule(module_name, raw);
  };
  string ti_ll_name = mangle_symbol("_DQTI_");
  string vt_ll_name = mangle_symbol("_DQVT_");

  if (is_imported)
  {
    // Imported type: do not emit local definitions, just use external references
    if (!ll_typeinfo)
    {
      auto * ti_arrtype = llvm::ArrayType::get(ptr_type, 3 + ConstructorContractSlots().size());
      ll_typeinfo = new llvm::GlobalVariable(*ll_module, ti_arrtype, false, llvm::GlobalValue::ExternalLinkage, nullptr, ti_ll_name);
    }

    if (is_polymorphic && !ll_vtable)
    {
      auto * vt_arrtype = llvm::ArrayType::get(ptr_type, virtual_methods.size() + 2);
      ll_vtable = new llvm::GlobalVariable(*ll_module, vt_arrtype, false, llvm::GlobalValue::ExternalLinkage, nullptr, vt_ll_name);
    }
    return;
  }


  LlLinkType linktype = (apublic ? llvm::GlobalValue::ExternalLinkage
                                 : llvm::GlobalValue::InternalLinkage);

  // Generate TypeInfo
  if (!ll_typeinfo)
  {
    vector<llvm::Constant *> typeinfo_entries;
    auto * str_init = llvm::ConstantDataArray::getString(ll_ctx, name);
    auto * str_gv = new llvm::GlobalVariable(*ll_module, str_init->getType(), true, llvm::GlobalValue::PrivateLinkage, str_init, ".str.ti." + name);
    typeinfo_entries.push_back(str_gv);

    if (base_type)
    {
      OTypeObject * base_obj = static_cast<OTypeObject *>(base_type);
      if (!base_obj->ll_typeinfo)
      {
        base_obj->GenVTableGlobal(false);
      }
      typeinfo_entries.push_back(base_obj->ll_typeinfo);
    }
    else
    {
      typeinfo_entries.push_back(llvm::ConstantPointerNull::get(ptr_type));
    }

    typeinfo_entries.push_back(llvm::ConstantExpr::getIntToPtr(
        llvm::ConstantInt::get(g_builtins->native_uint->GetLlType(), bytesize), ptr_type));

    for (OValSymFunc * ctor : ConstructorContractSlots())
    {
      typeinfo_entries.push_back((ctor && ctor->ll_func)
          ? static_cast<llvm::Constant *>(ctor->ll_func)
          : static_cast<llvm::Constant *>(llvm::ConstantPointerNull::get(ptr_type)));
    }

    auto * ti_arrtype = llvm::ArrayType::get(ptr_type, typeinfo_entries.size());
    auto * ti_init = llvm::ConstantArray::get(ti_arrtype, typeinfo_entries);
    ll_typeinfo = new llvm::GlobalVariable(*ll_module, ti_arrtype, true, linktype, ti_init, ti_ll_name);
  }

  if (!is_polymorphic || ll_vtable)
  {
    return;
  }

  vector<llvm::Constant *> entries;
  entries.push_back(ll_typeinfo);

  if (destructor && destructor->ll_func)
  {
    entries.push_back(destructor->ll_func);
  }
  else
  {
    entries.push_back(llvm::ConstantPointerNull::get(ptr_type));
  }
  for (OValSymFunc * method : virtual_methods)
  {
    if (method && method->attr_is_abstract)
    {
      entries.push_back(llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0)));
    }
    else if (method && method->ll_func)
    {
      entries.push_back(method->ll_func);
    }
    else
    {
      entries.push_back(llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0)));
    }
  }

  auto * arrtype = llvm::ArrayType::get(ptr_type, entries.size());
  auto * init = llvm::ConstantArray::get(arrtype, entries);
  ll_vtable = new llvm::GlobalVariable(*ll_module, arrtype, true, linktype, init, vt_ll_name);
}

void OTypeObject::GenerateVTableStore(LlValue * ll_object_addr)
{
  if (!is_polymorphic || !ll_object_addr)
  {
    return;
  }
  if (!ll_vtable)
  {
    GenVTableGlobal(false);
  }

  OTypeObject * root = this;
  while (root->GetBaseObject())
  {
    root = root->GetBaseObject();
  }
  root->GetLlType();
  LlValue * ll_vptr_addr = ll_builder.CreateStructGEP(root->GetLlType(), ll_object_addr,
      root->vtable_field_index, "vtable.addr");
  LlValue * ll_zero = llvm::ConstantInt::get(LlType::getInt64Ty(ll_ctx), 0);
  LlValue * ll_vtable_ptr = ll_builder.CreateGEP(
      static_cast<llvm::GlobalVariable *>(ll_vtable)->getValueType(),
      ll_vtable, {ll_zero, ll_zero}, "vtable.ptr");
  ll_builder.CreateStore(ll_vtable_ptr, ll_vptr_addr);
}

void OTypeObject::GenerateFieldInitializers(OScope * scope, LlValue * ll_object_addr)
{
  GetLlType();
  for (OValSym * member : member_order)
  {
    if (!member) continue;

    LlValue * ll_field_addr = ll_builder.CreateStructGEP(GetLlType(), ll_object_addr,
        member->ll_field_index, member->name + ".addr");

    if (auto * objmember = dynamic_cast<OVsObject *>(member); objmember && objmember->IsFixedObjectStorage())
    {
      if (auto * array = objmember->EmbeddedArrayType())
      {
        ll_builder.CreateStore(llvm::Constant::getNullValue(array->GetLlType()), ll_field_addr);
      }
      objmember->GenerateConstructorCall(scope, ll_field_addr);
      if (objmember->EmbeddedArrayType() && objmember->ObjectCtorCallAtDecl())
      {
        objmember->MarkArrayConstructed(scope);
      }
      continue;
    }

    if (member->ptype && member->ptype->RequiresCleanup())
    {
      OType * storage_type = member->GetStorageType();
      ll_builder.CreateStore(llvm::Constant::getNullValue(storage_type->GetLlType()), ll_field_addr);
    }
    if (member->field_init_expr)
    {
      member->GenerateFieldInitStore(scope, ll_field_addr);
    }
  }
}

void OTypeObject::GenerateFieldDestructors(OScope * scope, LlValue * ll_object_addr)
{
  GetLlType();
  for (auto it = member_order.rbegin(); it != member_order.rend(); ++it)
  {
    OValSym * member = *it;
    LlValue * ll_field_addr = ll_builder.CreateStructGEP(GetLlType(), ll_object_addr,
        member->ll_field_index, member->name + ".addr");
    member->GenerateCleanup(scope, ll_field_addr);
  }
}

void OTypeObject::GenerateEmbeddedArrayUnwind(OScope * scope, LlValue * ll_object_addr)
{
  const auto & liveness = scope->GetFunction()->ll_embedded_array_liveness;
  for (auto it = member_order.rbegin(); it != member_order.rend(); ++it)
  {
    auto * field = dynamic_cast<OVsObject *>(*it);
    auto alive = liveness.find(field);
    if (alive != liveness.end())
    {
      LlValue * addr = ll_builder.CreateStructGEP(GetLlType(), ll_object_addr, field->ll_field_index);
      field->GenerateDestructorCall(scope, addr, alive->second);
    }
  }
}

LlValue * OTypeObject::GenerateInstanceOf(OScope * scope, OTypeObject * src_obj, LlValue * ll_src)
{
  (void)scope;
  if (!is_polymorphic || !src_obj || !src_obj->is_polymorphic)
  {
    throw runtime_error("RTTI instance check requires polymorphic objects.");
  }

  LlFunction * ll_func = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock * bb_check = LlBasicBlock::Create(ll_ctx, "rtti.check", ll_func);
  LlBasicBlock * bb_done = LlBasicBlock::Create(ll_ctx, "rtti.done", ll_func);

  LlValue * ll_null = llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
  LlValue * ll_is_null = ll_builder.CreateICmpEQ(ll_src, ll_null, "rtti.isnull");

  LlBasicBlock * bb_start = ll_builder.GetInsertBlock();
  ll_builder.CreateCondBr(ll_is_null, bb_done, bb_check);

  ll_builder.SetInsertPoint(bb_check);

  if (!ll_typeinfo)
  {
    GenVTableGlobal(false);
  }
  LlValue * target_ti = ll_typeinfo;

  src_obj->GetLlType();
  LlValue * ll_vptr_addr = ll_builder.CreateStructGEP(src_obj->GetLlType(), ll_src,
      src_obj->vtable_field_index, "vtable.addr");
  LlValue * ll_vptr = ll_builder.CreateLoad(llvm::PointerType::get(ll_ctx, 0), ll_vptr_addr, "vtable");

  LlValue * ll_ti_slot = ll_builder.CreateGEP(llvm::PointerType::get(ll_ctx, 0), ll_vptr,
      {llvm::ConstantInt::get(LlType::getInt64Ty(ll_ctx), 0)}, "ti.slot.addr");
  LlValue * ll_obj_ti = ll_builder.CreateLoad(llvm::PointerType::get(ll_ctx, 0), ll_ti_slot, "obj.ti");

  LlBasicBlock * bb_loop = LlBasicBlock::Create(ll_ctx, "rtti.loop", ll_func);
  LlBasicBlock * bb_fail = LlBasicBlock::Create(ll_ctx, "rtti.fail", ll_func);

  ll_builder.CreateBr(bb_loop);
  ll_builder.SetInsertPoint(bb_loop);

  llvm::PHINode * phi_ti = ll_builder.CreatePHI(llvm::PointerType::get(ll_ctx, 0), 2, "cur.ti");
  phi_ti->addIncoming(ll_obj_ti, bb_check);

  LlValue * is_match = ll_builder.CreateICmpEQ(phi_ti, target_ti, "ti.match");
  ll_builder.CreateCondBr(is_match, bb_done, bb_fail);

  ll_builder.SetInsertPoint(bb_fail);
  LlValue * is_ti_null = ll_builder.CreateICmpEQ(phi_ti, ll_null, "ti.isnull");

  LlBasicBlock * bb_next_ti = LlBasicBlock::Create(ll_ctx, "rtti.next_ti", ll_func);
  ll_builder.CreateCondBr(is_ti_null, bb_done, bb_next_ti);

  ll_builder.SetInsertPoint(bb_next_ti);
  LlValue * base_ti_ptr = ll_builder.CreateGEP(llvm::PointerType::get(ll_ctx, 0), phi_ti,
      {llvm::ConstantInt::get(LlType::getInt64Ty(ll_ctx), 1)}, "base.ti.ptr");
  LlValue * next_ti = ll_builder.CreateLoad(llvm::PointerType::get(ll_ctx, 0), base_ti_ptr, "next.ti");
  phi_ti->addIncoming(next_ti, bb_next_ti);
  ll_builder.CreateBr(bb_loop);

  ll_builder.SetInsertPoint(bb_done);
  llvm::PHINode * phi_res = ll_builder.CreatePHI(LlType::getInt1Ty(ll_ctx), 3, "rtti.res");
  phi_res->addIncoming(llvm::ConstantInt::getFalse(ll_ctx), bb_start);
  phi_res->addIncoming(llvm::ConstantInt::getFalse(ll_ctx), bb_fail);
  phi_res->addIncoming(llvm::ConstantInt::getTrue(ll_ctx), bb_loop);

  return phi_res;
}

LlValue * OTypeObject::GenerateDynamicCast(OScope * scope, OTypeObject * src_obj, LlValue * ll_src)
{
  LlValue * is_inst = GenerateInstanceOf(scope, src_obj, ll_src);
  LlValue * casted = ll_builder.CreateBitCast(ll_src, llvm::PointerType::get(ll_ctx, 0), "casted");
  LlValue * null_val = llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
  return ll_builder.CreateSelect(is_inst, casted, null_val, "cast.res");
}

LlValue * OTypeObject::GenerateConversion(OScope * scope, OExpr * src)
{
  OType * srctype = src ? src->ResolvedType() : nullptr;
  if (!srctype)
  {
    throw logic_error("Object conversion requires a source type");
  }

  if (TK_POINTER == srctype->kind || TK_OBJECT == srctype->kind)
  {
    LlValue * ll_value = src->Generate(scope);
    LlType * ll_objptr = GetPointerType()->GetLlType();
    if (ll_value->getType() == ll_objptr)
    {
      return ll_value;
    }
    return ll_builder.CreateBitCast(ll_value, ll_objptr);
  }

  throw logic_error(format("Unsupported object conversion from \"{}\"", src->ptype->name));
}



SObjectInitializer::~SObjectInitializer()
{
  for (OExpr * arg : args) OExpr::DeleteTree(arg);
}

void SObjectInitializer::Generate(OScope * scope, LlValue * addr, OTypeObject * object_type) const
{
  // A forward declaration may acquire its default constructor after this declaration is parsed.
  OValSymFunc * target = ctor ? ctor : object_type->FindConstructorForArgs(args);
  if (target && target->ll_func)
  {
    OTypeObject::GenerateConstructorCall(scope, addr, target, static_cast<LlFuncType *>(target->ptype->GetLlType()),
                                         target->ll_func, args);
  }
}

OType * OVsObject::GetStorageType() const
{
  return ((IsRefLike() || IsObjectReference()) ? ptype->GetPointerType() : ptype);
}

OTypeArray * OVsObject::EmbeddedArrayType() const
{
  auto * array = dynamic_cast<OTypeArray *>(ptype->ResolveAlias());
  return array && array->embedded_objects ? array : nullptr;
}

OTypeObject * OVsObject::ObjectType() const
{
  if (auto * array = EmbeddedArrayType())
  {
    return static_cast<OTypeObject *>(array->elemtype->ResolveAlias());
  }
  return dynamic_cast<OTypeObject *>(ptype->ResolveAlias());
}

OValSymFunc * OVsObject::FindDestructor() const
{
  OTypeObject * object_type = ObjectType();
  return (object_type ? object_type->FindSpecialMethod(OSF_DESTROY) : nullptr);
}

void OTypeObject::GenerateConstructorCall(OScope * scope, LlValue * ll_self, OValSymFunc * ctor_func,
                                          LlFuncType * ll_calltype, LlValue * ll_callee,
                                          const vector<OExpr *> & ctor_args)
{
  OTypeFunc * ctor_type = nullptr;
  if (ctor_func && ctor_func->ptype)
  {
    OType * resolved = ctor_func->ptype->ResolveAlias();
    if (TK_FUNCTION == resolved->kind)
    {
      ctor_type = static_cast<OTypeFunc *>(resolved);
    }
  }

  OCallLifetimeCleanup cleanup(scope, ctor_args);
  vector<LlValue *> ll_args;
  ll_args.push_back(ll_self);
  for (size_t i = 0; i < ctor_args.size(); ++i)
  {
    LlValue * arg_val = ctor_args[i]->Generate(scope);
    OFuncParam * param = (ctor_type && (i + 1) < ctor_type->params.size()) ? ctor_type->params[i + 1] : nullptr;
    cleanup.CaptureArgument(ctor_args[i], arg_val, param);
    ll_args.push_back(arg_val);
  }
  cleanup.Prepare();
  if (scope)
  {
    scope->GenerateCallOrInvoke(ll_calltype, ll_callee, ll_args);
  }
  else
  {
    ll_builder.CreateCall(ll_calltype, ll_callee, ll_args);
  }
  cleanup.Cleanup();
}

void OTypeObject::GenerateDestructorCall(OScope * scope, LlValue * ll_object_addr, bool virtual_dispatch) const
{
  OValSymFunc * dtor = FindSpecialMethod(OSF_DESTROY);
  if (!dtor)
  {
    return;
  }

  LlFuncType * dtor_type = static_cast<LlFuncType *>(dtor->ptype->GetLlType());
  LlValue * callee = dtor->ll_func;
  if (virtual_dispatch && is_polymorphic)
  {
    const OTypeObject * root = this;
    while (root->base_type)
    {
      root = root->GetBaseObject();
    }
    LlType * root_ll_type = const_cast<OTypeObject *>(root)->GetLlType();
    LlValue * vptr_addr = ll_builder.CreateStructGEP(root_ll_type, ll_object_addr,
        root->vtable_field_index, "dtor.vtable.addr");
    LlValue * vptr = ll_builder.CreateLoad(llvm::PointerType::get(ll_ctx, 0), vptr_addr, "dtor.vtable");
    LlValue * slot_addr = ll_builder.CreateGEP(llvm::PointerType::get(ll_ctx, 0), vptr,
        {llvm::ConstantInt::get(LlType::getInt64Ty(ll_ctx), 1)}, "dtor.slot");
    callee = ll_builder.CreateLoad(llvm::PointerType::get(ll_ctx, 0), slot_addr, "dtor.fn");
  }
  if (!callee)
  {
    return;
  }

  if (scope)
  {
    scope->GenerateCallOrInvoke(dtor_type, callee, {ll_object_addr});
  }
  else
  {
    ll_builder.CreateCall(dtor_type, callee, {ll_object_addr});
  }
}

void OVsObject::GenerateConstructorCall(OScope * scope, LlValue * ll_object_addr) const
{
  if (initializers.empty()) return;
  auto * array = EmbeddedArrayType();
  if (!array)
  {
    initializers.front().Generate(scope, ll_object_addr, ObjectType());
    return;
  }

  OTypeObject * element_type = ObjectType();
  LlType * index_type = g_builtins->native_int->GetLlType();
  LlValue * progress = nullptr;
  OCallLifetimeCleanup cleanup(scope, {});
  if (g_opt.exceptions && FindDestructor())
  {
    progress = CreateEntryBlockAlloca(index_type, nullptr, name + ".constructed");
    ll_builder.CreateStore(llvm::ConstantInt::get(index_type, 0), progress);
    cleanup.Prepare([&]
    {
      LlValue * count = ll_builder.CreateLoad(index_type, progress);
      array->GenerateElementLoop(ll_object_addr, count, true, [&](LlValue * addr, LlValue *)
      {
        element_type->GenerateDestructorCall(scope, addr, false);
      });
    });
  }
  auto construct = [&](const SObjectInitializer & init, LlValue * addr, LlValue * index)
  {
    init.Generate(scope, addr, element_type);
    if (progress)
    {
      ll_builder.CreateStore(ll_builder.CreateAdd(index, llvm::ConstantInt::get(index_type, 1)), progress);
    }
  };
  // The final initializer also covers a repeated constructor or a default-initialized tail.
  size_t prefix = initializers.size() - 1;
  for (size_t i = 0; i < prefix; ++i)
  {
    LlValue * index = llvm::ConstantInt::get(index_type, i);
    construct(initializers[i], array->GenerateElementAddress(ll_object_addr, index), index);
  }
  LlValue * start = llvm::ConstantInt::get(index_type, prefix);
  if (prefix + 1 == array->arraylength)
  {
    construct(initializers.back(), array->GenerateElementAddress(ll_object_addr, start), start);
  }
  else
  {
    array->GenerateElementLoop(ll_object_addr, llvm::ConstantInt::get(index_type, array->arraylength), false,
        [&](LlValue * addr, LlValue * index) { construct(initializers.back(), addr, index); }, start);
  }
  cleanup.Cleanup();
}

LlValue * OVsObject::CreateArrayLiveness() const
{
  auto * array = EmbeddedArrayType();
  if (!array || !FindDestructor())
  {
    return nullptr;
  }
  LlType * type = LlType::getInt1Ty(ll_ctx);
  if (!ObjectCtorCallAtDecl())
  {
    type = llvm::ArrayType::get(type, array->arraylength);
  }
  LlValue * alive = CreateEntryBlockAlloca(type, nullptr, name + ".constructed");
  ll_builder.CreateStore(llvm::Constant::getNullValue(type), alive);
  return alive;
}

void OVsObject::MarkArrayConstructed(OScope * scope, LlValue * index) const
{
  const auto & liveness = scope->GetFunction()->ll_embedded_array_liveness;
  auto it = liveness.find(this);
  if (it == liveness.end())
  {
    return;
  }
  LlValue * alive = it->second;
  if (index)
  {
    LlType * flags_type = cast<llvm::AllocaInst>(alive)->getAllocatedType();
    auto * zero = llvm::ConstantInt::get(index->getType(), 0);
    alive = ll_builder.CreateGEP(flags_type, alive, {zero, index});
  }
  ll_builder.CreateStore(llvm::ConstantInt::getTrue(ll_ctx), alive);
}

void OVsObject::GenerateDestructorCall(OScope * scope, LlValue * ll_object_addr, LlValue * alive) const
{
  if (!FindDestructor())
  {
    return;
  }
  OTypeObject * object_type = ObjectType();
  if (auto * array = EmbeddedArrayType())
  {
    LlType * index_type = g_builtins->native_int->GetLlType();
    LlType * flag_type = LlType::getInt1Ty(ll_ctx);
    LlValue * count = llvm::ConstantInt::get(index_type, array->arraylength);
    if (alive && ObjectCtorCallAtDecl())
    {
      LlValue * constructed = ll_builder.CreateLoad(flag_type, alive);
      count = ll_builder.CreateSelect(constructed, count, llvm::ConstantInt::get(index_type, 0));
      alive = nullptr;
    }
    array->GenerateElementLoop(ll_object_addr, count, true, [&](LlValue * addr, LlValue * index)
    {
      LlBasicBlock * next = nullptr;
      if (alive)
      {
        // Deferred elements can be initialized in any index order.
        LlType * flags_type = cast<llvm::AllocaInst>(alive)->getAllocatedType();
        LlValue * flag = ll_builder.CreateGEP(flags_type, alive, {llvm::ConstantInt::get(index_type, 0), index});
        LlFunction * func = ll_builder.GetInsertBlock()->getParent();
        LlBasicBlock * destroy = LlBasicBlock::Create(ll_ctx, "arr.life.destroy", func);
        next = LlBasicBlock::Create(ll_ctx, "arr.life.next", func);
        ll_builder.CreateCondBr(ll_builder.CreateLoad(flag_type, flag), destroy, next);
        ll_builder.SetInsertPoint(destroy);
      }
      object_type->GenerateDestructorCall(scope, addr, false);
      if (next)
      {
        ll_builder.CreateBr(next);
        ll_builder.SetInsertPoint(next);
      }
    });
  }
  else
  {
    object_type->GenerateDestructorCall(scope, ll_object_addr, false);
  }
}

bool OVsObject::RequiresCleanup() const
{
  return IsFixedObjectStorage() || super::RequiresCleanup();
}

void OVsObject::GenerateCleanup(OScope * scope, LlValue * addr)
{
  if (!addr)
  {
    addr = ll_value;
  }
  if (!addr)
  {
    return;
  }
  if (IsFixedObjectStorage())
  {
    if (addr == ll_value && ll_alive_flag)
    {
      LlValue * is_alive = ll_builder.CreateLoad(LlType::getInt1Ty(ll_ctx), ll_alive_flag, name + ".is_alive");
      LlFunction * func = ll_builder.GetInsertBlock()->getParent();
      LlBasicBlock * dtor_bb = LlBasicBlock::Create(ll_ctx, name + ".dtor", func);
      LlBasicBlock * done_bb = LlBasicBlock::Create(ll_ctx, name + ".dtor.done", func);
      ll_builder.CreateCondBr(is_alive, dtor_bb, done_bb);
      ll_builder.SetInsertPoint(dtor_bb);
      ll_builder.CreateStore(llvm::ConstantInt::getFalse(ll_ctx), ll_alive_flag);
      GenerateDestructorCall(scope, addr);
      ll_builder.CreateBr(done_bb);
      ll_builder.SetInsertPoint(done_bb);
      return;
    }
    GenerateDestructorCall(scope, addr);
    return;
  }
  super::GenerateCleanup(scope, addr);
}


void OCompoundType::AddMember(OValSym * amember, OAttr * attr)
{
  amember->ApplyAttributes(attr, ATGT_STRUCT_MEMBER);
  if (is_packed && attr && attr->IsSet(ATTF_ALIGN))
  {
    g_compiler->Warning(DQWARN_ATTR_IGNORED_FOR, AttrName(ATTF_ALIGN), "a field of a [[packed]] type", &attr->scpos);
    amember->attr_align = 0;
  }

  if (amember->is_anonymous_union)
  {
    for (OValSym * member : static_cast<OCompoundType *>(amember->ptype)->member_order)
    {
      member->member_visibility = amember->member_visibility;
      member->attr_is_volatile |= amember->attr_is_volatile;
      member->attr_no_read     |= amember->attr_no_read;
      member->attr_no_write    |= amember->attr_no_write;
      if (member_scope.FindValSym(member->name, nullptr, false)
          || (base_type && base_type->FindMemberSymbol(member->name)))
      {
        g_compiler->Error(DQERR_VS_ALREADY_DECL_SCOPE, member->name,
                          member_scope.debugname, &member->scpos);
      }
      else
      {
        member_scope.DefineValSym(member);
      }
    }
  }
  else
  {
    amember->is_field = true;
    member_scope.DefineValSym(amember);
  }
  member_order.push_back(amember);
  layout_ready = false;
}

void OCompoundType::AddProperty(OValSymProperty * aproperty)
{
  if (member_scope.DefineValSym(aproperty) == aproperty)
  {
    properties.push_back(aproperty);
  }
  else
  {
    delete aproperty;
  }
}

OValSymProperty * OCompoundType::FindDefaultProperty(OCompoundType ** rdecl_type) const
{
  for (const OCompoundType * cur = this; cur; cur = cur->base_type)
  {
    for (auto it = cur->properties.rbegin(); it != cur->properties.rend(); ++it)
    {
      if ((*it)->is_default)
      {
        if (rdecl_type)
        {
          *rdecl_type = const_cast<OCompoundType *>(cur);
        }
        return *it;
      }
    }
  }
  return nullptr;
}

int OCompoundType::FindMemberIndex(const string & aname) const
{
  for (int i = 0; i < (int)member_order.size(); ++i)
  {
    OValSym * member = member_order[i];
    if (member->is_anonymous_union
        ? static_cast<OCompoundType *>(member->ptype)->FindMemberIndex(aname) >= 0
        : member->name == aname)
    {
      return i;
    }
  }
  return -1;
}

OValSym * OCompoundType::FindMemberSymbol(const string & aname, OCompoundType ** rdecl_type) const
{
  for (const OCompoundType * cur = this; cur; cur = cur->base_type)
  {
    OValSym * vs = const_cast<OCompoundType *>(cur)->member_scope.FindValSym(aname, nullptr, false);
    if (vs)
    {
      if (rdecl_type)
      {
        *rdecl_type = const_cast<OCompoundType *>(cur);
      }
      return vs;
    }
  }
  return nullptr;
}

int OCompoundType::FindFieldIndex(const string & aname, OCompoundType ** rdecl_type) const
{
  for (const OCompoundType * cur = this; cur; cur = cur->base_type)
  {
    int idx = cur->FindMemberIndex(aname);
    if (idx >= 0)
    {
      if (rdecl_type)
      {
        *rdecl_type = const_cast<OCompoundType *>(cur);
      }
      return idx;
    }
  }
  return -1;
}

bool OCompoundType::IsSameOrDerivedFrom(OCompoundType * abase) const
{
  if (!abase)
  {
    return false;
  }

  for (const OCompoundType * cur = this; cur; cur = cur->base_type)
  {
    if (cur == abase)
    {
      return true;
    }
  }
  return false;
}

bool OCompoundType::IsAccessorVisible(OValSym * accessor, OTypeObject * context_owner) const
{
  if (!context_owner || !accessor)
  {
    return false;
  }
  if (context_owner == this || MV_PUBLIC == accessor->member_visibility)
  {
    return true;
  }
  return MV_PROTECTED == accessor->member_visibility && context_owner->IsSameOrDerivedFrom(const_cast<OCompoundType *>(this));
}

bool OCompoundType::ContainsManagedStorage() const
{
  if (OType::ContainsManagedStorage())
  {
    return true;
  }
  if (base_type && base_type->ContainsManagedStorage())
  {
    return true;
  }
  for (OValSym * member : member_order)
  {
    OType * storage_type = (member ? member->GetStorageType() : nullptr);
    if (storage_type && storage_type->ContainsManagedStorage())
    {
      return true;
    }
  }
  return false;
}

void OCompoundType::EnsureLayout()
{
  if (layout_ready)
  {
    return;
  }
  if (layout_busy)
  {
    throw logic_error(format("Recursive compound layout is not supported: {}", name));
  }

  layout_busy = true;

  if (IsUnion())
  {
    uint32_t max_size = 0;
    uint32_t max_align = 1;
    for (OValSym * member : member_order)
    {
      if (!member || !member->ptype)
      {
        continue;
      }
      OType * storage_type = member->GetStorageType();
      storage_type->EnsureLayout();
      member->field_offset = 0;
      max_size = max(max_size, storage_type->bytesize);
      max_align = max(max_align, EffectiveStorageAlign(storage_type, member->attr_align));
    }
    alignsize = max_align;
    bytesize = AlignUpU32(max_size, alignsize);
    manual_ll_layout = true;
    layout_ready = true;
    layout_busy = false;
    return;
  }

  uint32_t offset = 0;
  uint32_t max_align = 1;
  manual_ll_layout = is_packed;

  if (base_type)
  {
    base_type->EnsureLayout();
    offset = base_type->bytesize;
    max_align = max<uint32_t>(max_align, base_type->alignsize);
    if (base_type->manual_ll_layout && base_type->alignsize > 1) manual_ll_layout = true;
  }
  else if (is_polymorphic)
  {
    offset = TARGET_PTRSIZE;
    max_align = max<uint32_t>(max_align, TARGET_PTRSIZE);
  }

  for (OValSym * m : member_order)
  {
    if (!m || !m->ptype)
    {
      continue;
    }

    OType * storage_type = m->GetStorageType();
    storage_type->EnsureLayout();

    uint32_t field_align = 1;
    if (!is_packed)
    {
      field_align = max<uint32_t>(storage_type->alignsize, 1);
      // Imported and explicitly padded compounds use packed LLVM storage.
      // Arrays inherit its byte alignment, so the enclosing type must supply padding.
      if (field_align > 1 && !manual_ll_layout)
      {
        OType * element = storage_type->ResolveAlias();
        while (auto * array = dynamic_cast<OTypeArray *>(element)) element = array->ElementStorageType()->ResolveAlias();
        if (auto * compound = dynamic_cast<OCompoundType *>(element)) manual_ll_layout = compound->manual_ll_layout;
      }
      if (m->attr_align)
      {
        if (m->attr_align > storage_type->alignsize)
        {
          manual_ll_layout = true;
        }
        field_align = max(field_align, m->attr_align);
      }
      offset = AlignUpU32(offset, field_align);
      max_align = max(max_align, field_align);
    }

    m->field_offset = offset;
    offset += storage_type->bytesize;
  }

  alignsize = (is_packed ? 1 : max_align);
  bytesize = (is_packed ? offset : AlignUpU32(offset, alignsize));

  layout_ready = true;
  layout_busy = false;
}

LlType * OCompoundType::CreateLlType()
{
  EnsureLayout();

  if (IsUnion())
  {
    // LLVM has no union type. Use the naturally most-aligned member as the
    // storage anchor, followed by padding to the union's complete size. With
    // opaque pointers every source member can still address these same bytes.
    OValSym * anchor = nullptr;
    for (OValSym * member : member_order)
    {
      if (!anchor || EffectiveStorageAlign(member->GetStorageType(), member->attr_align)
          > EffectiveStorageAlign(anchor->GetStorageType(), anchor->attr_align))
      {
        anchor = member;
      }
      member->ll_field_index = 0;
    }

    vector<LlType *> storage;
    uint32_t stored_size = 0;
    if (anchor)
    {
      storage.push_back(anchor->GetStorageType()->GetLlType());
      stored_size = anchor->GetStorageType()->bytesize;
    }
    if (bytesize > stored_size)
    {
      storage.push_back(llvm::ArrayType::get(LlType::getInt8Ty(ll_ctx), bytesize - stored_size));
    }
    return llvm::StructType::create(ll_ctx, storage, name);
  }

  vector<LlType *> member_types;
  if (!manual_ll_layout)
  {
    uint32_t ll_index_base = 0;
    if (base_type)
    {
      member_types.push_back(base_type->GetLlType());
      ll_index_base = 1;
    }
    else if (is_polymorphic)
    {
      vtable_field_index = 0;
      member_types.push_back(llvm::PointerType::get(ll_ctx, 0));
      ll_index_base = 1;
    }
    for (int i = 0; i < (int)member_order.size(); ++i)
    {
      OValSym * m = member_order[i];
      m->ll_field_index = ll_index_base + uint32_t(i);
      member_types.push_back(m->GetStorageType()->GetLlType());
    }
    return llvm::StructType::create(ll_ctx, member_types, name);
  }

  uint32_t offset = 0;
  if (base_type)
  {
    member_types.push_back(base_type->GetLlType());
    offset = base_type->bytesize;
  }
  else if (is_polymorphic)
  {
    vtable_field_index = uint32_t(member_types.size());
    member_types.push_back(llvm::PointerType::get(ll_ctx, 0));
    offset = TARGET_PTRSIZE;
  }
  for (OValSym * m : member_order)
  {
    if (m->field_offset > offset)
    {
      member_types.push_back(llvm::ArrayType::get(LlType::getInt8Ty(ll_ctx), m->field_offset - offset));
      offset = m->field_offset;
    }

    m->ll_field_index = uint32_t(member_types.size());
    member_types.push_back(m->GetStorageType()->GetLlType());
    offset += m->GetStorageType()->bytesize;
  }

  if (bytesize > offset)
  {
    member_types.push_back(llvm::ArrayType::get(LlType::getInt8Ty(ll_ctx), bytesize - offset));
  }

  return llvm::StructType::create(ll_ctx, member_types, name, true);
}

LlDiType * OCompoundType::CreateDiType()
{
  EnsureLayout();
  uint64_t total_bits = uint64_t(bytesize) * 8;

  llvm::TempDIType temporary_type(di_builder->createReplaceableCompositeType(
      IsUnion() ? llvm::dwarf::DW_TAG_union_type : llvm::dwarf::DW_TAG_structure_type,
      name, nullptr, nullptr, 0,
      0, total_bits, alignsize * 8, llvm::DINode::FlagZero));
  di_type = temporary_type.get();

  vector<llvm::Metadata *> elements;
  if (base_type)
  {
    uint64_t size_bits = uint64_t(base_type->bytesize) * 8;
    elements.push_back(di_builder->createMemberType(
        nullptr, "__base", nullptr, 0, size_bits, 0,
        0, llvm::DINode::FlagZero, base_type->GetDiType()));
  }
  else if (is_polymorphic)
  {
    elements.push_back(di_builder->createMemberType(
        nullptr, "__vtable", nullptr, 0, TARGET_PTRSIZE * 8, 0,
        0, llvm::DINode::FlagZero, nullptr));
  }
  for (int i = 0; i < (int)member_order.size(); ++i)
  {
    OValSym * m = member_order[i];
    uint64_t offset_bits = uint64_t(m->field_offset) * 8;
    OType * storage_type = m->GetStorageType();
    uint64_t size_bits = uint64_t(storage_type->bytesize) * 8;
    elements.push_back(di_builder->createMemberType(
        nullptr, m->is_anonymous_union ? "" : m->name, nullptr, 0, size_bits, 0,
        offset_bits, llvm::DINode::FlagZero, storage_type->GetDiType()));
  }

  llvm::DINodeArray di_elements = di_builder->getOrCreateArray(elements);
  LlDiType * permanent_type;
  if (IsUnion())
  {
    permanent_type = di_builder->createUnionType(nullptr, name, nullptr, 0,
        total_bits, alignsize * 8, llvm::DINode::FlagZero, di_elements);
  }
  else
  {
    permanent_type = di_builder->createStructType(nullptr, name, nullptr, 0,
        total_bits, alignsize * 8, llvm::DINode::FlagZero, nullptr, di_elements);
  }
  di_type = di_builder->replaceTemporary(move(temporary_type), permanent_type);
  return di_type;
}

bool OCompoundType::WriteDqmIfDecl(ODqmIfWriter & writer)
{
  EnsureLayout();

  int begin_tag = IsObject() ? DQMIF_OBJ_BEGIN : (IsUnion() ? DQMIF_UNION_BEGIN : DQMIF_STRUCT_BEGIN);
  int end_tag = IsObject() ? DQMIF_OBJ_END : (IsUnion() ? DQMIF_UNION_END : DQMIF_STRUCT_END);
  const char * kind_name = IsObject() ? "object" : (IsUnion() ? "union" : "struct");

  if (!writer.AddRecStr(begin_tag, name)) return false;
  if (bytesize > uint32_t(numeric_limits<int32_t>::max()))
  {
    return writer.Fail(format("Compound type {} is too large for DQM interface: {}", name, bytesize));
  }
  if (!writer.AddRecI32(DQMIF_SIZE_SPEC, int32_t(bytesize))) return false;
  if (alignsize > uint32_t(numeric_limits<int32_t>::max()))
  {
    return writer.Fail(format("Compound type {} alignment is too large for DQM interface: {}", name, alignsize));
  }
  if (!writer.AddRecI32(DQMIF_ALIGN_SPEC, int32_t(alignsize))) return false;
  if (base_type)
  {
    if (base_type->module && !base_type->module->name.empty())
    {
      if (!writer.AddRecStringPair(DQMIF_OBJ_BASE_QUAL, base_type->module->name, base_type->name)) return false;
    }
    else if (!writer.AddRecStr(DQMIF_OBJ_BASE, base_type->name)) return false;
  }

  for (OValSym * member : member_order)
  {
    if (!member)
    {
      return writer.Fail(format("Compound type {} has a null member", name));
    }
    if (!writer.AddRecStr(DQMIF_FIELD_BEGIN, member->name)) return false;
    if (!member->WriteDqmIfAttributes(writer)) return false;
    if (!member->ptype)
    {
      return writer.Fail(format("Field {}.{} has no type", name, member->name));
    }
    if (member->field_offset > uint32_t(numeric_limits<int32_t>::max()))
    {
      return writer.Fail(format("Field {}.{} offset is too large for DQM interface: {}",
          name, member->name, member->field_offset));
    }
    if (!writer.AddRecI32(DQMIF_FIELD_OFFSET, int32_t(member->field_offset))) return false;
    if (!member->ptype->WriteDqmIfTypeSpec(writer)) return false;
    if (!writer.AddRecEmpty(DQMIF_FIELD_END)) return false;
  }

  for (auto & [mname, vs] : Members()->valsyms)
  {
    (void)mname;
    if (!vs || VSK_FUNCTION != vs->kind)
    {
      continue;
    }
    if (auto * fn = dynamic_cast<OValSymFunc *>(vs))
    {
      if (!fn->WriteDqmIfFunction(writer, true)) return false;
    }
    else if (auto * ovset = dynamic_cast<OValSymOverloadSet *>(vs))
    {
      if (!ovset->WriteDqmIfMethods(writer)) return false;
    }
    else
    {
      return writer.Fail(format("Unsupported {} method symbol: {}", kind_name, vs->name));
    }
  }

  for (OValSymProperty * property : properties)
  {
    if (!writer.AddRecStr(DQMIF_PROPERTY_BEGIN, property->name)) return false;
    if (!property->WriteDqmIfAttributes(writer)) return false;
    if (property->is_default && !writer.AddRecEmpty(DQMIF_PROPERTY_DEFAULT)) return false;
    for (const OPropertyIndex & index : property->indices)
    {
      if (!writer.AddRecStr(DQMIF_PROPERTY_INDEX_BEGIN, index.name)) return false;
      if (FPM_REF == index.mode && !writer.AddRecEmpty(DQMIF_FUNC_PARAM_MODE_REF)) return false;
      if (FPM_REFIN == index.mode && !writer.AddRecEmpty(DQMIF_FUNC_PARAM_MODE_REFIN)) return false;
      if (FPM_REFOUT == index.mode && !writer.AddRecEmpty(DQMIF_FUNC_PARAM_MODE_REFOUT)) return false;
      if (FPM_REFNIL == index.mode && !writer.AddRecEmpty(DQMIF_FUNC_PARAM_MODE_REFNIL)) return false;
      if (!index.ptype->WriteDqmIfTypeSpec(writer)) return false;
      if (!writer.AddRecEmpty(DQMIF_PROPERTY_INDEX_END)) return false;
    }
    if (!writer.AddRecEmpty(DQMIF_PROPERTY_VALUE_TYPE)) return false;
    if (!property->ptype->WriteDqmIfTypeSpec(writer)) return false;
    if (property->read_accessor
        && !writer.AddRecStr(DQMIF_PROPERTY_READ, property->read_accessor->name)) return false;
    if (property->write_accessor
        && !writer.AddRecStr(DQMIF_PROPERTY_WRITE, property->write_accessor->name)) return false;
    if (!writer.AddRecEmpty(DQMIF_PROPERTY_END)) return false;
  }

  return writer.AddRecEmpty(end_tag);
}

void OCompoundType::CollectInitFields(const vector<unsigned> & prefix,
                                     vector<SStructInitField> & result)
{
  // LLVM field indices are assigned while the concrete LLVM layout is built.
  GetLlType();
  if (base_type)
  {
    vector<unsigned> base_path(prefix);
    base_path.push_back(0);
    base_type->CollectInitFields(base_path, result);
  }
  for (OValSym * field : member_order)
  {
    vector<unsigned> path(prefix);
    path.push_back(field->ll_field_index);
    result.push_back({field, std::move(path)});
  }
}

OValueStruct::OValueStruct(OCompoundType * atype)
:
  super(atype)
{
  vector<SStructInitField> init_fields;
  atype->CollectInitFields({}, init_fields);
  fields.reserve(init_fields.size());
  for (const SStructInitField & init_field : init_fields)
  {
    OValue * field_value = init_field.field->ptype->CreateValue();
    if (!field_value)
    {
      throw logic_error(format("Struct field type \"{}\" does not support constant values",
                               init_field.field->ptype->name));
    }
    fields.push_back({init_field.field, init_field.ll_path, field_value});
  }
}

OValueStruct::~OValueStruct()
{
  for (OStructConstField & field : fields)
  {
    delete field.value;
  }
}

LlConst * OValueStruct::CreateLlConst()
{
  llvm::Constant * result = llvm::Constant::getNullValue(ptype->GetLlType());
  for (OStructConstField & field : fields)
  {
    result = llvm::ConstantFoldInsertValueInstruction(result, field.value->GetLlConst(), field.ll_path);
    if (!result)
    {
      throw logic_error(format("Could not build constant value for struct \"{}\"", ptype->name));
    }
  }
  return result;
}

bool OValueStruct::CopyFrom(const OValue * src)
{
  auto * src_struct = dynamic_cast<const OValueStruct *>(src);
  if (!src_struct || src_struct->fields.size() != fields.size())
  {
    return false;
  }
  for (size_t i = 0; i < fields.size(); ++i)
  {
    if (!fields[i].value || !src_struct->fields[i].value
        || !fields[i].value->CopyFrom(src_struct->fields[i].value))
    {
      return false;
    }
  }
  ll_const = nullptr;
  return true;
}

bool OValueStruct::CanWriteDqmIfInline() const
{
  for (const OStructConstField & field : fields)
  {
    if (!field.value || !field.value->CanWriteDqmIfInline())
    {
      return false;
    }
  }
  return true;
}

bool OValueStruct::CalculateConstant(OExpr * expr, bool emit_errors)
{
  if (!expr)
  {
    return false;
  }
  if (!expr->ptype
      && !g_compiler->ConvertExprToType(ptype, &expr, emit_errors ? EXPCF_GENERATE_ERRORS : 0))
  {
    return false;
  }
  if (auto * varref = dynamic_cast<OLValueVar *>(expr))
  {
    auto * vsconst = dynamic_cast<OValSymConst *>(varref->pvalsym);
    auto * src_struct = (vsconst ? dynamic_cast<OValueStruct *>(vsconst->pvalue) : nullptr);
    if (src_struct && src_struct->ResolvedType() == ptype->ResolveAlias())
    {
      return CopyFrom(src_struct);
    }
    if (emit_errors)
    {
      if (!vsconst) g_compiler->Error(DQERR_CONSTEXPR_NONCONST_SYM, varref->pvalsym->name, ptype->name);
      else          g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
    }
    return false;
  }
  auto * literal = dynamic_cast<OStructLit *>(expr);
  if (!literal || literal->ResolvedType() != ptype->ResolveAlias())
  {
    if (emit_errors) g_compiler->Error(DQERR_CONSTEXPR_INVALID_FOR, ptype->name);
    return false;
  }

  for (OStructLitEntry & entry : literal->entries)
  {
    OValue * target = nullptr;
    for (OStructConstField & field : fields)
    {
      if (field.field == entry.field)
      {
        target = field.value;
        break;
      }
    }
    if (!target || !target->CalculateConstant(entry.value, emit_errors))
    {
      return false;
    }
  }
  ll_const = nullptr;
  return true;
}

bool OValueStruct::WriteDqmIfValue(ODqmIfWriter & writer)
{
  if (!CanWriteDqmIfInline())
  {
    return writer.AddRecEmpty(DQMIF_VALUE_LINKED);
  }
  if (!writer.AddRecEmpty(DQMIF_VALUE_STRUCT_BEGIN)) return false;
  for (OStructConstField & field : fields)
  {
    if (!field.value->WriteDqmIfValue(writer)) return false;
  }
  return writer.AddRecEmpty(DQMIF_VALUE_STRUCT_END);
}

OValue * OCompoundType::CreateValue()
{
  return (TK_STRUCT == kind) ? new OValueStruct(this) : nullptr;
}

int OCompoundType::AnalyzeLiteral(OStructLit * literal, uint32_t aflags, bool convert)
{
  if (literal->entries.empty() && !literal->fill_missing)
  {
    if (TK_OBJECT == kind)
    {
      if (convert && (aflags & EXPCF_GENERATE_ERRORS))
      {
        g_compiler->Error(DQERR_NOT_SUPPORTED, "value-style object zero-initialization");
      }
      return -1;
    }
    if (convert)
    {
      literal->ptype = this;
    }
    return 0;
  }
  if ((TK_STRUCT != kind) && !IsUnion())
  {
    if (convert && (aflags & EXPCF_GENERATE_ERRORS))
    {
      g_compiler->Error(DQERR_STRUCT_INIT_CONTEXT);
    }
    return -1;
  }

  vector<SStructInitField> fields;
  CollectInitFields({}, fields);
  vector<bool> assigned(fields.size(), false);
  size_t cursor = 0;
  int total_cost = 0;

  for (OStructLitEntry & entry : literal->entries)
  {
    // All union alternatives share storage, so selecting any member completes
    // the union and a second selection would initialize that storage twice.
    if (IsUnion() && cursor)
    {
      if (convert && (aflags & EXPCF_GENERATE_ERRORS))
      {
        g_compiler->Error(DQERR_STRUCT_INIT_DUP_FIELD, fields[cursor - 1].field->name);
      }
      return -1;
    }
    size_t field_index = fields.size();
    if (entry.name.empty())
    {
      field_index = cursor;
      if (field_index >= fields.size())
      {
        if (convert && (aflags & EXPCF_GENERATE_ERRORS))
        {
          g_compiler->Error(DQERR_STRUCT_INIT_EXCESS, name);
        }
        return -1;
      }
      ++cursor;
    }
    else
    {
      OCompoundType * declaring_type = nullptr;
      int local_index = FindFieldIndex(entry.name, &declaring_type);
      if (local_index < 0)
      {
        if (convert && (aflags & EXPCF_GENERATE_ERRORS))
        {
          g_compiler->Error(DQERR_STRUCT_INIT_UNKNOWN_FIELD, entry.name, name);
        }
        return -1;
      }
      OValSym * named_field = declaring_type->member_order[size_t(local_index)];
      for (size_t i = 0; i < fields.size(); ++i)
      {
        if (fields[i].field == named_field)
        {
          field_index = i;
          break;
        }
      }
      cursor = field_index + 1;
    }

    if (assigned[field_index])
    {
      if (convert && (aflags & EXPCF_GENERATE_ERRORS))
      {
        g_compiler->Error(DQERR_STRUCT_INIT_DUP_FIELD, fields[field_index].field->name);
      }
      return -1;
    }

    OValSym * field = fields[field_index].field;
    bool promoted_union_entry = field->is_anonymous_union && !entry.name.empty();
    if (convert)
    {
      if (!entry.name.empty() && entry.name_pos.scfile)
      {
        g_module->RecordReference(entry.name_pos, promoted_union_entry ? FindMemberSymbol(entry.name) : field);
      }
      if (promoted_union_entry)
      {
        entry.value = new OStructLit({{entry.name, entry.value, nullptr, {}}}, false);
      }
      if (!g_compiler->ConvertExprToType(field->ptype, &entry.value,
                                         aflags | EXPCF_ALLOW_LAZY_EMBSTR))
      {
        return -1;
      }
      entry.field = field;
      entry.ll_path = fields[field_index].ll_path;
    }
    else
    {
      OType * target_type = promoted_union_entry ? FindMemberSymbol(entry.name)->ptype : field->ptype;
      int cost = g_compiler->GetAssignTypeConversionCost(
          target_type, entry.value, aflags | EXPCF_ALLOW_LAZY_EMBSTR);
      if (cost < 0)
      {
        return -1;
      }
      total_cost += cost;
    }
    assigned[field_index] = true;
  }

  size_t missing_index = fields.size();
  for (size_t i = 0; i < assigned.size(); ++i)
  {
    if (!assigned[i] && !(IsUnion() && !literal->entries.empty()))
    {
      missing_index = i;
      break;
    }
  }

  // Empty braces retain DQ's existing whole-aggregate default initialization.
  bool whole_default = literal->entries.empty();
  if ((missing_index < fields.size()) && !literal->fill_missing && !whole_default)
  {
    if (convert && (aflags & EXPCF_GENERATE_ERRORS))
    {
      g_compiler->Error(DQERR_STRUCT_INIT_MISSING, fields[missing_index].field->name, name);
    }
    return -1;
  }
  if (literal->fill_missing && (missing_index == fields.size()))
  {
    if (convert && (aflags & EXPCF_GENERATE_ERRORS))
    {
      g_compiler->Error(DQERR_STRUCT_INIT_FILL_REDUNDANT);
    }
    return -1;
  }

  if (convert)
  {
    literal->ptype = this;
  }
  return total_cost;
}

int OCompoundType::AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert)
{
  if (auto * literal = dynamic_cast<OStructLit *>(*rexpr); literal && !literal->ptype)
  {
    return AnalyzeLiteral(literal, aflags, convert);
  }
  OType * source_type = (*rexpr)->ResolvedType();
  return (source_type == this) ? 0 : ConversionError(source_type, aflags);
}


int OTypeObject::AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert)
{
  OExpr * src = *rexpr;
  if (dynamic_cast<OStructLit *>(src) && !src->ptype)
  {
    return OCompoundType::AnalyzeConversion(rexpr, aflags, convert);
  }
  OType * resolved_src = src->ResolvedType();
  ETypeKind tks = resolved_src->kind;
  bool is_explicit_cast = (aflags & EXPCF_EXPLICIT_CAST);

  OTypePointer * ptrsrc = (TK_POINTER == tks) ? static_cast<OTypePointer *>(resolved_src) : nullptr;
  OTypeObject * src_object = nullptr;
  if (TK_OBJECT == tks)
  {
    src_object = dynamic_cast<OTypeObject *>(resolved_src);
  }
  else if (ptrsrc)
  {
    src_object = dynamic_cast<OTypeObject *>(ptrsrc->basetype ? ptrsrc->basetype->ResolveAlias() : nullptr);
  }
  else
  {
    return OType::AnalyzeConversion(rexpr, aflags, convert);
  }

  if ((ptrsrc && ptrsrc->IsNullPointer()) || (src_object && src_object->IsSameOrDerivedFrom(this)))
  {
    if (convert)
    {
      if (src_object && (src_object != this))
      {
        *rexpr = new OObjectUpcastExpr(this, src);
      }
      else if (ptrsrc && is_explicit_cast)
      {
        WrapTypeConv(rexpr, true);
      }
    }
    return 0;
  }

  return is_explicit_cast ? WrapTypeConv(rexpr, convert) : ConversionError(resolved_src, aflags);
}


class OValueObjectTypeRef : public OValue
{
public:
  OValueObjectTypeRef(OType * atype)
  :
    OValue(atype)
  {
  }

  LlConst * CreateLlConst() override
  {
    return llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
  }

  bool CopyFrom(const OValue * src) override
  {
    if (!dynamic_cast<const OValueObjectTypeRef *>(src)) return false;
    ll_const = nullptr;
    return true;
  }
};

LlType * OTypeObjectTypeRef::CreateLlType()
{
  return llvm::PointerType::get(ll_ctx, 0);
}

LlDiType * OTypeObjectTypeRef::CreateDiType()
{
  return di_builder->createPointerType(nullptr, bytesize * 8);
}

OValue * OTypeObjectTypeRef::CreateValue()
{
  return new OValueObjectTypeRef(this);
}

LlValue * OTypeObjectTypeRef::GenerateConversion(OScope * scope, OExpr * src)
{
  return src->Generate(scope);
}

int OTypeObjectTypeRef::AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert)
{
  OExpr * src = (rexpr ? *rexpr : nullptr);
  OType * resolved_src = (src ? src->ResolvedType() : nullptr);
  auto * srcptr = dynamic_cast<OTypePointer *>(resolved_src);
  if (srcptr && srcptr->IsNullPointer())
  {
    return 0;
  }

  auto * srctype = dynamic_cast<OTypeObjectTypeRef *>(resolved_src);
  OTypeObject * src_obj = (srctype ? srctype->object_type : nullptr);
  if (!src_obj || !object_type || src_obj->is_abstract
      || !src_obj->IsSameOrDerivedFrom(object_type)
      || !src_obj->SupportsConstructorContractFrom(object_type))
  {
    return ConversionError(resolved_src, aflags & ~EXPCF_EXPLICIT_CAST);
  }

  if (src->ptype != this)
  {
    WrapTypeConv(rexpr, convert, 0);
  }
  return 0;
}

bool OTypeObjectTypeRef::WriteDqmIfTypeSpec(ODqmIfWriter & writer)
{
  if (!object_type)
  {
    return writer.Fail("Can not write an object type reference without an object type");
  }
  if (object_type->module && !object_type->module->name.empty())
  {
    return writer.AddRecStringPair(DQMIF_TYPE_SPEC_OBJECT_TYPE_QUAL,
                                   object_type->module->name, object_type->name);
  }
  return writer.AddRecStr(DQMIF_TYPE_SPEC_OBJECT_TYPE, object_type->name);
}
