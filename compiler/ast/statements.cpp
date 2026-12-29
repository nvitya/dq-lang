/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    statements.h
 * authors: nvitya
 * created: 2026-02-07
 * brief:   statements, statement blocks
 */

#include <format>
#include <llvm/Support/SaveAndRestore.h>
#include "scope_builtins.h"
#include "statements.h"
#include "otype_array.h"
#include "otype_embstr.h"
#include "otype_string.h"
#include "otype_anyvalue.h"
#include "otype_func.h"
#include "otype_compound.h"
#include "comp_options.h"
#include "named_scopes.h"
#include "dqc.h"

using namespace std;

bool GenerateAssignmentToAddress(OScope * scope, OType * targettype,
                                 LlValue * targetaddr, OExpr * value,
                                 bool volatile_store)
{
  if (!targettype || !targetaddr || !value)
  {
    return false;
  }
  return targettype->GenerateAssignment(scope, targetaddr, value, volatile_store);
}

void OStmt::EmitDebugLocation(OScope * scope, OScPosition * ascpos)
{
  if (not g_opt.dbg_info)
  {
    return;
  }

  if (not scope)
  {
    ll_builder.SetCurrentDebugLocation(llvm::DebugLoc());
    return;
  }

  OScPosition * scp = (ascpos ? ascpos : &scpos);

  ll_builder.SetCurrentDebugLocation(llvm::DILocation::get(ll_ctx, scp->line, scp->col, scope->GetDiScope()));
}

void OStmtBlock::Generate()
{
  llvm::SaveAndRestore<OScope *> current_scope(g_compiler->ll_codegen_scope, scope);
  LlFunction * ll_func = ll_builder.GetInsertBlock()->getParent();

  for (const auto & temporary : managed_temporaries)
  {
    LlType * type = temporary->ptype->GetLlType();
    temporary->ll_value = CreateEntryBlockAlloca(type, nullptr, temporary->name);
    ll_builder.CreateStore(llvm::Constant::getNullValue(type), temporary->ll_value);
  }

  LlBasicBlock * saved_unwind_lpad_bb = scope->exception_cleanup_bb; // We repurpose exception_cleanup_bb as unwind_lpad_bb
  LlBasicBlock * saved_unwind_cleanup_bb = scope->unwind_cleanup_bb;

  bool needs_unwind = g_opt.exceptions && !scope->owned_objects.empty();
  
  LlBasicBlock * my_lpad_bb = nullptr;
  LlBasicBlock * my_cleanup_bb = nullptr;
  LlBasicBlock * my_done_bb = nullptr;

  if (needs_unwind)
  {
    // The shared landing pad can run before a managed declaration is reached.
    // Clear its storage on every entry, including each iteration of a loop.
    for (OStmt * statement : stlist)
    {
      if (auto * declaration = dynamic_cast<OStmtVarDecl *>(statement))
      {
        declaration->PrepareUnwindStorage();
      }
    }

    my_lpad_bb = LlBasicBlock::Create(ll_ctx, scope->debugname + ".lpad", ll_func);
    my_cleanup_bb = LlBasicBlock::Create(ll_ctx, scope->debugname + ".cleanup", ll_func);
    my_done_bb = LlBasicBlock::Create(ll_ctx, scope->debugname + ".done", ll_func);
    
    scope->exception_cleanup_bb = my_lpad_bb;
    scope->unwind_cleanup_bb = my_cleanup_bb;
  }

  for (OStmt * bstmt : stlist)
  {
    bstmt->EmitDebugLocation(scope);
    bstmt->Generate(scope);
    if (ll_builder.GetInsertBlock()->getTerminator()) break;
  }

  // A cleanup failure propagates to the enclosing scope; it must not enter
  // this block's cleanup again.
  scope->exception_cleanup_bb = saved_unwind_lpad_bb;
  scope->unwind_cleanup_bb = saved_unwind_cleanup_bb;

  if (!ll_builder.GetInsertBlock()->getTerminator())
  {
    scope->EmitOwnedObjectDestructors();
    if (my_done_bb)
    {
      ll_builder.CreateBr(my_done_bb);
    }
  }

  if (needs_unwind)
  {
    ll_builder.SetInsertPoint(my_lpad_bb);
    g_compiler->EnsurePersonalityFn(ll_func);
    llvm::LandingPadInst * lpad = ll_builder.CreateLandingPad(
        llvm::StructType::get(ll_ctx, {llvm::PointerType::get(ll_ctx, 0), llvm::Type::getInt32Ty(ll_ctx)}),
        1, "lpad");
    lpad->setCleanup(true);
    
    // We need to save the lpad value. We can allocate a global storage per function, but it's easier to just pass it!
    // Wait, since we are chaining blocks, we can just use a PHI node or alloca. Let's use g_compiler->ll_exn_storage.
    if (!g_compiler->ll_exn_storage)
    {
      LlBasicBlock * entry = &ll_func->getEntryBlock();
      llvm::IRBuilder<> tmp_b(entry, entry->begin());
      g_compiler->ll_exn_storage = tmp_b.CreateAlloca(lpad->getType(), nullptr, "exn.storage");
    }
    ll_builder.CreateStore(lpad, g_compiler->ll_exn_storage);
    ll_builder.CreateBr(my_cleanup_bb);

    ll_builder.SetInsertPoint(my_cleanup_bb);
    scope->EmitOwnedObjectDestructors();
    
    LlBasicBlock * target_cleanup_bb = scope->GetUnwindCleanupBB();
    
    if (target_cleanup_bb)
    {
      ll_builder.CreateBr(target_cleanup_bb);
    }
    else
    {
      // Final resume
      LlValue * exn_val = ll_builder.CreateLoad(lpad->getType(), g_compiler->ll_exn_storage, "exn.val");
      ll_builder.CreateResume(exn_val);
    }
    
    ll_builder.SetInsertPoint(my_done_bb);
  }

  scope->exception_cleanup_bb = saved_unwind_lpad_bb;
  scope->unwind_cleanup_bb = saved_unwind_cleanup_bb;
}

void OStmtReturn::Generate(OScope * scope)
{
  if (value)
  {
    if (not vsfunc->vsresult)
    {
      throw logic_error("OStmtReturn::Generate(): return value provided for void function");
    }
    if (!GenerateAssignmentToAddress(scope, vsfunc->vsresult->ptype, vsfunc->vsresult->ll_value, value))
    {
      throw logic_error("Unsupported return value");
    }
  }

  g_compiler->EmitActiveFinallyBlocks();
  if (ll_builder.GetInsertBlock()->getTerminator())
  {
    return;
  }

  scope->EmitOwnedObjectDestructorsForReturn(vsfunc);
  vsfunc->GenerateFuncRet();
}

llvm::AllocaInst * OStmtVarDecl::AllocateStorage()
{
  OType * storage_type = variable->GetStorageType();
  auto * alloca = CreateEntryBlockAlloca(storage_type->GetLlType(), nullptr, variable->name);
  alloca->setAlignment(llvm::Align(EffectiveStorageAlign(storage_type, variable->attr_align)));
  return alloca;
}

void OStmtVarDecl::PrepareUnwindStorage()
{
  if (variable->RequiresCleanup() && variable->ptype->RequiresCleanup())
  {
    unwind_storage = AllocateStorage();
    ll_builder.CreateStore(llvm::Constant::getNullValue(unwind_storage->getAllocatedType()), unwind_storage);
    variable->ll_value = nullptr;
  }
}

void OStmtVarDecl::Generate(OScope * scope)
{
  auto * alloca = unwind_storage ? unwind_storage : AllocateStorage();
  LlType * ll_type = alloca->getAllocatedType();
  variable->ll_value = alloca;
  if (g_opt.dbg_info)
  {
    llvm::DILocalVariable * di_var = di_builder->createAutoVariable(
        scope->GetDiScope(), variable->name, scpos.scfile->di_file, scpos.line, variable->GetStorageType()->GetDiType() );
    di_builder->insertDeclare(variable->ll_value, di_var, di_builder->createExpression(),
        llvm::DILocation::get(ll_ctx, scpos.line, scpos.col, scope->GetDiScope()), ll_builder.GetInsertBlock() );
  }

  if (variable->IsRefLike())
  {
    if (!initvalue)
    {
      throw logic_error(std::format("Reference variable \"{}\" requires an initializer", variable->name));
    }

    LlValue * ll_initaddr = initvalue->Generate(scope);
    ll_builder.CreateStore(ll_initaddr, variable->ll_value);
    return;
  }

  if (variable->ptype && variable->ptype->RequiresCleanup())
  {
    if (!unwind_storage)
    {
      ll_builder.CreateStore(llvm::Constant::getNullValue(ll_type), variable->ll_value);
    }
    if (initvalue && !GenerateAssignmentToAddress(scope, variable->ptype, variable->ll_value, initvalue))
    {
      throw logic_error(std::format("Unsupported managed initializer for \"{}\"", variable->name));
    }
    variable->initialized = true;
    return;
  }

  if (TK_STRSLICE == variable->ptype->ResolveAlias()->kind || TK_ROSTR == variable->ptype->ResolveAlias()->kind)
  {
    if (!initvalue)
    {
      LlConst * ll_zero = llvm::ConstantAggregateZero::get(variable->ptype->GetLlType());
      ll_builder.CreateStore(ll_zero, variable->ll_value);
      variable->initialized = true;
      return;
    }
  }

  auto * objvar = dynamic_cast<OVsObject *>(variable);
  if (objvar && objvar->IsObjectReference())
  {
    LlValue * ll_init = nullptr;
    if (initvalue)
    {
      ll_init = initvalue->Generate(scope);
    }
    else
    {
      ll_init = llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
    }
    ll_builder.CreateStore(ll_init, variable->ll_value);
    return;
  }

  if (objvar && objvar->IsFixedObjectStorage())
  {
    objvar->ll_alive_flag = nullptr;
    if (g_opt.exceptions && objvar->ObjectCtorCallAtDecl())
    {
      auto * alive = CreateEntryBlockAlloca(LlType::getInt1Ty(ll_ctx), nullptr, variable->name + ".alive");
      llvm::IRBuilder<> entry_b(alive->getParent(), std::next(alive->getIterator()));
      entry_b.CreateStore(llvm::ConstantInt::getFalse(ll_ctx), alive);
      objvar->ll_alive_flag = alive;
    }
    LlConst * ll_zero = llvm::ConstantAggregateZero::get(variable->ptype->GetLlType());
    ll_builder.CreateStore(ll_zero, variable->ll_value);
    objvar->GenerateConstructorCall(scope, variable->ll_value);
    if (objvar->ll_alive_flag)
    {
      ll_builder.CreateStore(llvm::ConstantInt::getTrue(ll_ctx), objvar->ll_alive_flag);
    }
    return;
  }

  if (auto * embstrtype = dynamic_cast<OTypeEmbStr *>(variable->ptype->ResolveAlias()))
  {
    if (embstrtype->GenerateStore(scope, variable->ll_value, initvalue))
    {
      return;
    }
  }

  // Only static arrays default to zero here. Later field assignments can
  // mark a struct initialized without requesting any store at declaration.
  if (!initvalue && TK_ARRAY == variable->ptype->ResolveAlias()->kind)
  {
    LlConst * ll_zero = llvm::ConstantAggregateZero::get(ll_type);
    ll_builder.CreateStore(ll_zero, variable->ll_value);
    return;
  }

  if (initvalue)
  {
    LlValue * ll_initval = initvalue->Generate(scope);
    ll_builder.CreateStore(ll_initval, variable->ll_value);
  }
}

OStmtObjectCall::~OStmtObjectCall()
{
  OExpr::DeleteTree(target);
  target = nullptr;
  for (OExpr *& arg : args)
  {
    OExpr::DeleteTree(arg);
    arg = nullptr;
  }
  args.clear();
}

void OStmtObjectCall::Generate(OScope * scope)
{
  if (!method || !method->ll_func || !target
      || method->CanOmitEmptyCall(false) || method->CanOmitConstantCall(false))
  {
    return;
  }

  OCallLifetimeCleanup cleanup(scope, args);
  auto * method_sig = dynamic_cast<OTypeFunc *>(method->ptype ? method->ptype->ResolveAlias() : nullptr);
  vector<LlValue *> ll_args;
  ll_args.push_back(target->GenerateObjectAddress(scope));
  for (size_t i = 0; i < args.size(); ++i)
  {
    LlValue * arg_val = args[i]->Generate(scope);
    OFuncParam * param = (method_sig && (i + 1) < method_sig->params.size()) ? method_sig->params[i + 1] : nullptr;
    cleanup.CaptureArgument(args[i], arg_val, param);
    ll_args.push_back(arg_val);
  }
  cleanup.Prepare();
  GenerateFunctionCall(scope, method, ll_args);
  cleanup.Cleanup();
}

OStmtInheritedCall::~OStmtInheritedCall()
{
  for (OExpr *& arg : args)
  {
    OExpr::DeleteTree(arg);
    arg = nullptr;
  }
  args.clear();
}

void OStmtInheritedCall::Generate(OScope * scope)
{
  if (!caller || !method || !method->ll_func || !caller->receiver_arg)
  {
    return;
  }
  if (!emit_derived_field_init && !emit_derived_field_destroy
      && (method->CanOmitEmptyCall(true) || method->CanOmitConstantCall(true)))
  {
    return;
  }

  OLValueVar this_expr(caller->receiver_arg);
  LlValue * ll_this = this_expr.GenerateAddress(scope);

  if (emit_derived_field_destroy)
  {
    auto * object_type = dynamic_cast<OTypeObject *>(caller->owner_compound_type);
    if (object_type)
    {
      object_type->GenerateFieldDestructors(scope, ll_this);
    }
  }

  OCallLifetimeCleanup cleanup(scope, args);
  auto * method_sig = dynamic_cast<OTypeFunc *>(method->ptype ? method->ptype->ResolveAlias() : nullptr);
  vector<LlValue *> ll_args;
  ll_args.push_back(ll_this);
  for (size_t i = 0; i < args.size(); ++i)
  {
    LlValue * arg_val = args[i]->Generate(scope);
    OFuncParam * param = (method_sig && (i + 1) < method_sig->params.size()) ? method_sig->params[i + 1] : nullptr;
    cleanup.CaptureArgument(args[i], arg_val, param);
    ll_args.push_back(arg_val);
  }
  cleanup.Prepare();
  GenerateFunctionCall(scope, method, ll_args, true);
  cleanup.Cleanup();

  if (emit_derived_field_init && caller->owner_compound_type)
  {
    auto * owner_object = dynamic_cast<OTypeObject *>(caller->owner_compound_type);
    if (owner_object)
    {
      owner_object->GenerateVTableStore(ll_this);
      owner_object->GenerateFieldInitializers(scope, ll_this);
    }
  }
}

void OStmtConstructFixedObject::Generate(OScope * scope)
{
  (void)scope;
  auto * objvar = dynamic_cast<OVsObject *>(variable);
  if (!objvar || !objvar->IsFixedObjectStorage())
  {
    return;
  }
  objvar->GenerateConstructorCall(scope, variable->ll_value);
}

void OStmtConstructDynArray::Generate(OScope * scope)
{
  auto * dyntype = dynamic_cast<OTypeDynArray *>(variable && variable->ptype ? variable->ptype->ResolveAlias() : nullptr);
  if (!dyntype || !variable->ll_value)
  {
    return;
  }
  dyntype->GenerateCreate(scope, variable->ll_value);
}

void OStmtAssign::Generate(OScope * scope)
{
  if (auto * idx = dynamic_cast<OLValueIndex *>(target))
  {
    if (auto * dyntype = dynamic_cast<OTypeDynString *>(idx->containertype ? idx->containertype->ResolveAlias() : nullptr))
    {
      dyntype->GenerateSetChar(scope, idx->base, idx->indexexpr, value);
      return;
    }
  }

  LlValue * ll_addr = target->GenerateAddress(scope);
  if (!GenerateAssignmentToAddress(scope, target->ptype, ll_addr, value, target->RequiresVolatileMemoryAccess()))
  {
    throw logic_error("Unsupported assignment");
  }
}

void OStmtModifyAssign::Generate(OScope * scope)
{
  LlValue * ll_addr = target->GenerateAddress(scope);
  OType * valtype = target->ptype;

  if (auto * dyntype = dynamic_cast<OTypeDynString *>(valtype->ResolveAlias()); dyntype && BINOP_ADD == op)
  {
    LlValue * ll_newval = OTypeDynString::GenerateConcat(scope, target, value);
    dyntype->GenerateDestroy(scope, ll_addr);
    ll_builder.CreateStore(ll_newval, ll_addr);
    return;
  }

  // Load current value
  llvm::LoadInst * ll_curval = ll_builder.CreateLoad(valtype->GetLlType(), ll_addr, "cur");
  ll_curval->setVolatile(target->RequiresVolatileMemoryAccess());
  LlValue * ll_mod_value = value->Generate(scope);
  LlValue * ll_newval = GenerateModifyAssignValue(valtype, op, ll_curval, ll_mod_value, value->ResolvedType());
  llvm::StoreInst * store = ll_builder.CreateStore(ll_newval, ll_addr);
  store->setVolatile(target->RequiresVolatileMemoryAccess());
}

LlValue * GenerateModifyAssignValue(OType * valtype, EBinOp op,
                                    LlValue * ll_curval, LlValue * ll_mod_value,
                                    OType * modtype)
{
  LlValue * ll_newval = nullptr;
  if (TK_POINTER == valtype->kind)
  {
    OTypePointer * ptrtype = static_cast<OTypePointer *>(valtype);
    LlType * ll_elemtype = ptrtype->basetype->GetLlType();
    LlValue * ll_offset = ToNativeInt(ll_mod_value, modtype);
    if (BINOP_ADD == op)
      ll_newval = ll_builder.CreateGEP(ll_elemtype, ll_curval, {ll_offset}, "ptr.adv");
    else if (BINOP_SUB == op)
      ll_newval = ll_builder.CreateGEP(ll_elemtype, ll_curval, {ll_builder.CreateNeg(ll_offset)}, "ptr.rev");
  }
  else if (TK_FLOAT == valtype->kind)
  {
    if      (BINOP_ADD == op)  ll_newval = ll_builder.CreateFAdd(ll_curval, ll_mod_value);
    else if (BINOP_SUB == op)  ll_newval = ll_builder.CreateFSub(ll_curval, ll_mod_value);
    else if (BINOP_MUL == op)  ll_newval = ll_builder.CreateFMul(ll_curval, ll_mod_value);
    else if (BINOP_DIV == op)  ll_newval = ll_builder.CreateFDiv(ll_curval, ll_mod_value);
  }
  else if (TK_INT == valtype->kind)
  {
    OTypeInt * dst_int = static_cast<OTypeInt *>(valtype->ResolveAlias());
    OTypeInt * calc_int = (modtype && (TK_INT == modtype->ResolveAlias()->kind))
        ? static_cast<OTypeInt *>(modtype->ResolveAlias())
        : dst_int;
    LlValue * ll_lhs = ll_curval;
    if (calc_int->bitlength > dst_int->bitlength)
    {
      ll_lhs = dst_int->issigned
          ? ll_builder.CreateSExt(ll_curval, calc_int->GetLlType())
          : ll_builder.CreateZExt(ll_curval, calc_int->GetLlType());
    }

    bool issigned = calc_int->issigned;
    if      (BINOP_ADD  == op)  ll_newval = ll_builder.CreateAdd(ll_lhs, ll_mod_value);
    else if (BINOP_SUB  == op)  ll_newval = ll_builder.CreateSub(ll_lhs, ll_mod_value);
    else if (BINOP_MUL  == op)  ll_newval = ll_builder.CreateMul(ll_lhs, ll_mod_value);
    else if (BINOP_IDIV == op)  ll_newval = ( issigned ? ll_builder.CreateSDiv(ll_lhs, ll_mod_value)
                                                       : ll_builder.CreateUDiv(ll_lhs, ll_mod_value) );
    else if (BINOP_IREM == op)  ll_newval = calc_int->GenerateRemainder(ll_lhs, ll_mod_value);
    else if (BINOP_IMOD == op)  ll_newval = calc_int->GenerateModulo(ll_lhs, ll_mod_value);
    else if (BINOP_IAND == op)  ll_newval = ll_builder.CreateAnd(ll_lhs, ll_mod_value);
    else if (BINOP_IOR  == op)  ll_newval = ll_builder.CreateOr (ll_lhs, ll_mod_value);
    else if (BINOP_IXOR == op)  ll_newval = ll_builder.CreateXor(ll_lhs, ll_mod_value);
    else if (BINOP_ISHL == op)  ll_newval = ll_builder.CreateShl (ll_lhs, ll_mod_value);
    else if (BINOP_ISHR == op)  ll_newval = ( issigned ? ll_builder.CreateAShr(ll_lhs, ll_mod_value)
                                                       : ll_builder.CreateLShr(ll_lhs, ll_mod_value) );

    if (ll_newval && (calc_int->bitlength > dst_int->bitlength))
    {
      ll_newval = ll_builder.CreateTrunc(ll_newval, dst_int->GetLlType());
    }
  }
  else
  {
    throw logic_error(std::format("Unsupported modify-assign type: {}", valtype->name));
  }

  if (ll_newval)
  {
    return ll_newval;
  }
  throw logic_error(std::format("Unsupported modify-assign operation: {}", int(op)));
}

OStmtPropertyAssign::~OStmtPropertyAssign()
{
  OExpr::DeleteTree(target);
  target = nullptr;
  OExpr::DeleteTree(value);
  value = nullptr;
}

void OStmtPropertyAssign::Generate(OScope * scope)
{
  if (BINOP_NONE == op)
  {
    target->GenerateWrite(scope, value);
  }
  else
  {
    target->GenerateModifyWrite(scope, op, value);
  }
}

void OStmtVoidCall::Generate(OScope * scope)
{
  if (auto * call = dynamic_cast<OCallExpr *>(callexpr);
      call && call->vsfunc
      && (call->vsfunc->CanOmitEmptyCall(call->force_direct)
          || call->vsfunc->CanOmitConstantCall(call->force_direct)))
  {
    return;
  }

  LlValue * ll_value = callexpr->Generate(scope);
  if (callexpr->ResolvedType() && TK_DYNSTR == callexpr->ResolvedType()->ResolveAlias()->kind)
  {
    LlValue * tmp = CreateEntryBlockAlloca(g_builtins->type_str->GetLlType(), nullptr, "voidcall.tmp");
    ll_builder.CreateStore(ll_value, tmp);
    g_builtins->type_str->GenerateDestroy(scope, tmp);
  }
}

void OStmtDelete::Generate(OScope * scope)
{
  if (!memfree_func || !memfree_func->ll_func)
  {
    throw runtime_error("OStmtDelete::Generate(): missing MemFree function");
  }

  OTypeObject * object_type = dynamic_cast<OTypeObject *>(ptrexpr->ResolvedType());
  LlValue * ll_ptr = nullptr;
  if (object_type)
  {
    auto * lval = dynamic_cast<OLValueExpr *>(ptrexpr);
    ll_ptr = (lval ? lval->GenerateObjectAddress(scope) : ptrexpr->Generate(scope));
  }
  else
  {
    ll_ptr = ptrexpr->Generate(scope);
  }

  LlFunction * ll_func = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock * bb_delete = LlBasicBlock::Create(ll_ctx, "delete.run", ll_func);
  LlBasicBlock * bb_done = LlBasicBlock::Create(ll_ctx, "delete.done", ll_func);
  LlValue * ll_null = llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0));
  LlValue * ll_is_null = ll_builder.CreateICmpEQ(ll_ptr, ll_null, "delete.is_null");
  ll_builder.CreateCondBr(ll_is_null, bb_done, bb_delete);

  ll_builder.SetInsertPoint(bb_delete);
  if (clear_after_free)
  {
    auto * lval = dynamic_cast<OLValueExpr *>(ptrexpr);
    if (!lval)
    {
      throw logic_error("OStmtDelete::Generate(): clear target is not an lvalue");
    }

    LlValue * ll_addr = lval->GenerateAddress(scope);
    ll_builder.CreateStore(ll_null, ll_addr);
  }
  if (object_type)
  {
    object_type->GenerateDestructorCall(scope, ll_ptr, true);
  }
  scope->GenerateCallOrInvoke(
      static_cast<LlFuncType *>(memfree_func->ptype->GetLlType()),
      memfree_func->ll_func, {ll_ptr});

  ll_builder.CreateBr(bb_done);
  ll_builder.SetInsertPoint(bb_done);
}

void OStmtModuleInitCalls::Generate(OScope * scope)
{
  if (guard)
  {
    LlType * bool_type = g_builtins->type_bool->GetLlType();
    LlValue * initialized = ll_builder.CreateLoad(bool_type, guard->ll_value, guard->name);
    LlFunction * ll_curfunc = ll_builder.GetInsertBlock()->getParent();
    LlBasicBlock * bb_run = LlBasicBlock::Create(ll_ctx, "module_init.run", ll_curfunc);
    LlBasicBlock * bb_done = LlBasicBlock::Create(ll_ctx, "module_init.done", ll_curfunc);

    ll_builder.CreateCondBr(initialized, bb_done, bb_run);
    ll_builder.SetInsertPoint(bb_done);
    ll_builder.CreateRetVoid();

    ll_builder.SetInsertPoint(bb_run);
    ll_builder.CreateStore(llvm::ConstantInt::get(static_cast<llvm::IntegerType *>(bool_type), 1), guard->ll_value);
  }

  for (OValSymFunc * init_func : init_funcs)
  {
    if (!init_func || !init_func->ll_func)
    {
      throw runtime_error("OStmtModuleInitCalls::Generate(): missing module init function");
    }
    GenerateFunctionCall(scope, init_func, {});
  }
}

void OStmtWhile::Generate(OScope * scope)
{
  LlFunction *    ll_func    = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock *  ll_cond_bb = LlBasicBlock::Create(ll_ctx, "while.cond", ll_func);
  LlBasicBlock *  ll_body_bb = LlBasicBlock::Create(ll_ctx, "while.body", ll_func);
  LlBasicBlock *  ll_end_bb  = LlBasicBlock::Create(ll_ctx, "while.end", ll_func);

  // Push loop context for break/continue
  ll_loop_stack.push_back({ll_cond_bb, ll_end_bb, body->scope});

  // Jump to condition check
  ll_builder.CreateBr(ll_cond_bb);

  // Generate condition
  ll_builder.SetInsertPoint(ll_cond_bb);
  EmitDebugLocation(scope);
  LlValue * ll_cond = condition->Generate(scope);
  if (ll_cond->getType() != g_builtins->type_bool->GetLlType())
  {
    throw logic_error("Type mismatch: while condition must be bool");
  }

  ll_builder.CreateCondBr(ll_cond, ll_body_bb, ll_end_bb);

  // Generate body
  ll_builder.SetInsertPoint(ll_body_bb);
  body->Generate();

  // Jump back to condition
  if (!ll_builder.GetInsertBlock()->getTerminator())
  {
    ll_builder.CreateBr(ll_cond_bb);
  }

  ll_loop_stack.pop_back();

  // Continue after loop
  ll_builder.SetInsertPoint(ll_end_bb);
}

void OStmtFor::Generate(OScope * scope)
{
  init->Generate();
  if (ll_builder.GetInsertBlock()->getTerminator())
  {
    return;
  }

  LlFunction *    ll_func    = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock *  ll_cond_bb = LlBasicBlock::Create(ll_ctx, "for.cond", ll_func);
  LlBasicBlock *  ll_body_bb = LlBasicBlock::Create(ll_ctx, "for.body", ll_func);
  LlBasicBlock *  ll_step_bb = LlBasicBlock::Create(ll_ctx, "for.step", ll_func);
  LlBasicBlock *  ll_end_bb  = LlBasicBlock::Create(ll_ctx, "for.end", ll_func);

  ll_loop_stack.push_back({ll_step_bb, ll_end_bb, body->scope});

  ll_builder.CreateBr(ll_cond_bb);

  ll_builder.SetInsertPoint(ll_cond_bb);
  EmitDebugLocation(init->scope);
  LlValue * ll_cond = condition->Generate(init->scope);
  if (ll_cond->getType() != g_builtins->type_bool->GetLlType())
  {
    throw logic_error("Type mismatch: for condition must be bool");
  }

  ll_builder.CreateCondBr(ll_cond, ll_body_bb, ll_end_bb);

  ll_builder.SetInsertPoint(ll_body_bb);
  body->Generate();
  if (!ll_builder.GetInsertBlock()->getTerminator())
  {
    ll_builder.CreateBr(ll_step_bb);
  }

  ll_builder.SetInsertPoint(ll_step_bb);
  step->Generate();
  if (!ll_builder.GetInsertBlock()->getTerminator())
  {
    ll_builder.CreateBr(ll_cond_bb);
  }

  ll_loop_stack.pop_back();

  ll_builder.SetInsertPoint(ll_end_bb);
}

void OBreakStmt::Generate(OScope * scope)
{
  if (ll_loop_stack.size() < 1)
  {
    throw logic_error("BreakStmt::Generate(): empty loop_stack!");
  }

  g_compiler->EmitActiveFinallyBlocks();
  if (ll_builder.GetInsertBlock()->getTerminator())
  {
    return;
  }

  scope->EmitOwnedObjectDestructorsUntil(ll_loop_stack.back().cleanup_scope);
  ll_builder.CreateBr(ll_loop_stack.back().end_bb);
}

void OContinueStmt::Generate(OScope * scope)
{
  if (ll_loop_stack.size() < 1)
  {
    throw logic_error("BreakStmt::Generate(): empty loop_stack!");
  }

  g_compiler->EmitActiveFinallyBlocks();
  if (ll_builder.GetInsertBlock()->getTerminator())
  {
    return;
  }

  scope->EmitOwnedObjectDestructorsUntil(ll_loop_stack.back().cleanup_scope);
  ll_builder.CreateBr(ll_loop_stack.back().cond_bb);
}

void OStmtIf::Generate(OScope * scope)
{
  LlFunction *   ll_func   = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock * bb_merge  = LlBasicBlock::Create(ll_ctx, "if.end", ll_func);

  for (size_t i = 0; i < branches.size(); i++)
  {
    OIfBranch * branch = branches[i];
    if (branch->condition == nullptr)
    {
      // else branch - just emit the body
      branch->body->Generate();
      if (!ll_builder.GetInsertBlock()->getTerminator())
      {
        ll_builder.CreateBr(bb_merge);
      }
    }
    else // if or elif branch
    {
      LlValue * ll_cond = branch->condition->Generate(scope);
      if (ll_cond->getType() != g_builtins->type_bool->GetLlType())
      {
        throw runtime_error("Type mismatch: if condition must be bool");
      }

      LlBasicBlock * bb_then = LlBasicBlock::Create(ll_ctx, "if.then", ll_func);
      LlBasicBlock * bb_else;

      // If there's a next branch, the else goes to it; otherwise to merge
      if (i + 1 < branches.size())
      {
        bb_else = LlBasicBlock::Create(ll_ctx, "if.else", ll_func);
      }
      else
      {
        bb_else = bb_merge;
      }

      ll_builder.CreateCondBr(ll_cond, bb_then, bb_else);

      // Generate then body
      ll_builder.SetInsertPoint(bb_then);
      branch->body->Generate();

      if (!ll_builder.GetInsertBlock()->getTerminator())
      {
        ll_builder.CreateBr(bb_merge);
      }

      // Set insert point to else block for next branch
      if (bb_else != bb_merge)
      {
        ll_builder.SetInsertPoint(bb_else);
      }
    }
  }

  ll_builder.SetInsertPoint(bb_merge);
}

void OStmtRaise::Generate(OScope * scope)
{
  (void)scope;

  if (!value)
  {
    llvm::FunctionCallee fn_rethrow = ll_module->getOrInsertFunction("__cxa_rethrow", LlFuncType::get(llvm::Type::getVoidTy(ll_ctx), {}, false));
    scope->GenerateCallOrInvoke(fn_rethrow.getFunctionType(), fn_rethrow.getCallee(), {});
    ll_builder.CreateUnreachable();
    return;
  }

  OValSymFunc * fn = g_compiler->DqExceptionFunc("DqExcRaise");
  if (!fn || !fn->ll_func)
  {
    throw runtime_error("OStmtRaise::Generate(): missing DqExcRaise");
  }

  LlValue * exc = value->Generate(scope);
  bool owns_ref = (dynamic_cast<ONewExpr *>(value) != nullptr)
      || (dynamic_cast<ODynamicNewObjectExpr *>(value) != nullptr);
  LlValue * owns_initial_ref = llvm::ConstantInt::get(g_builtins->type_bool->GetLlType(), owns_ref ? 1 : 0);
  
  scope->GenerateCallOrInvoke(static_cast<LlFuncType *>(fn->ptype->GetLlType()), fn->ll_func, {exc, owns_initial_ref});
}



void OStmtTry::Generate(OScope * scope)
{
  LlFunction * ll_func = ll_builder.GetInsertBlock()->getParent();
  LlBasicBlock * bb_lpad = LlBasicBlock::Create(ll_ctx, "try.lpad", ll_func);
  LlBasicBlock * bb_dispatch = LlBasicBlock::Create(ll_ctx, "try.dispatch", ll_func);
  LlBasicBlock * bb_after_handlers = LlBasicBlock::Create(ll_ctx, "try.after_handlers", ll_func);
  LlBasicBlock * bb_finally = finally_body ? LlBasicBlock::Create(ll_ctx, "try.finally", ll_func) : nullptr;
  LlBasicBlock * bb_done = LlBasicBlock::Create(ll_ctx, "try.done", ll_func);

  LlBasicBlock * saved_unwind_lpad_bb = scope->exception_cleanup_bb;
  LlBasicBlock * saved_unwind_cleanup_bb = scope->unwind_cleanup_bb;

  scope->exception_cleanup_bb = bb_lpad;
  scope->unwind_cleanup_bb = bb_dispatch;

  if (finally_body)
  {
    g_compiler->ll_finally_stack.push_back(finally_body);
  }
  body->Generate();
  if (finally_body)
  {
    g_compiler->ll_finally_stack.pop_back();
  }
  if (!ll_builder.GetInsertBlock()->getTerminator())
  {
    ll_builder.CreateBr(bb_after_handlers);
  }

  // Restore the exception scopes here so that exceptions thrown in except or finally blocks propagate correctly
  scope->exception_cleanup_bb = saved_unwind_lpad_bb;
  scope->unwind_cleanup_bb = saved_unwind_cleanup_bb;

  // LPAD BLOCK
  ll_builder.SetInsertPoint(bb_lpad);
  g_compiler->EnsurePersonalityFn(ll_func);
  llvm::LandingPadInst * lpad = ll_builder.CreateLandingPad(
      llvm::StructType::get(ll_ctx, {llvm::PointerType::get(ll_ctx, 0), llvm::Type::getInt32Ty(ll_ctx)}),
      1, "lpad");
  lpad->setCleanup(true);
  if (!except_branches.empty())
  {
    lpad->addClause(llvm::ConstantPointerNull::get(llvm::PointerType::get(ll_ctx, 0)));
  }
  if (!g_compiler->ll_exn_storage)
  {
    LlBasicBlock * entry = &ll_func->getEntryBlock();
    llvm::IRBuilder<> tmp_b(entry, entry->begin());
    g_compiler->ll_exn_storage = tmp_b.CreateAlloca(lpad->getType(), nullptr, "exn.storage");
  }
  ll_builder.CreateStore(lpad, g_compiler->ll_exn_storage);
  ll_builder.CreateBr(bb_dispatch);

  // DISPATCH BLOCK
  ll_builder.SetInsertPoint(bb_dispatch);
  if (except_branches.empty())
  {
    if (finally_body)
    {
      finally_body->Generate();
    }
    if (!ll_builder.GetInsertBlock()->getTerminator())
    {
      if (saved_unwind_cleanup_bb)
      {
        ll_builder.CreateBr(saved_unwind_cleanup_bb);
      }
      else
      {
        LlValue * exn_val = ll_builder.CreateLoad(lpad->getType(), g_compiler->ll_exn_storage, "exn.val");
        ll_builder.CreateResume(exn_val);
      }
    }
  }
  else
  {
    llvm::FunctionCallee fn_begin_catch = ll_module->getOrInsertFunction("__cxa_begin_catch", 
        LlFuncType::get(llvm::PointerType::get(ll_ctx, 0), {llvm::PointerType::get(ll_ctx, 0)}, false));
    LlValue * exn_val = ll_builder.CreateLoad(lpad->getType(), g_compiler->ll_exn_storage);
    LlValue * exn_ptr = ll_builder.CreateExtractValue(exn_val, {0});
    LlValue * user_ptr = ll_builder.CreateCall(fn_begin_catch, {exn_ptr});
    LlValue * dq_exc = ll_builder.CreateLoad(llvm::PointerType::get(ll_ctx, 0), user_ptr, "dq.exc");

    if (!g_compiler->ll_current_exc_storage)
    {
      LlBasicBlock * entry = &ll_func->getEntryBlock();
      llvm::IRBuilder<> tmp_b(entry, entry->begin());
      g_compiler->ll_current_exc_storage = tmp_b.CreateAlloca(llvm::PointerType::get(ll_ctx, 0), nullptr, "cur_exc.storage");
    }
    ll_builder.CreateStore(dq_exc, g_compiler->ll_current_exc_storage);

    LlBasicBlock * bb_rethrow = LlBasicBlock::Create(ll_ctx, "except.rethrow", ll_func);

    for (size_t i = 0; i < except_branches.size(); ++i)
    {
      OExceptBranch * branch = except_branches[i];
      LlBasicBlock * bb_match = LlBasicBlock::Create(ll_ctx, "except.match", ll_func);
      LlBasicBlock * bb_next = (i + 1 < except_branches.size())
          ? LlBasicBlock::Create(ll_ctx, "except.next", ll_func)
          : bb_rethrow;

      g_compiler->GenerateExceptBranchMatch(branch, bb_match, bb_next);

      ll_builder.SetInsertPoint(bb_match);
      if (branch->bound_variable)
      {
        OType * storage_type = branch->bound_variable->GetStorageType();
        auto * alloca = CreateEntryBlockAlloca(storage_type->GetLlType(), nullptr, branch->bound_variable->name);
        alloca->setAlignment(llvm::Align(EffectiveStorageAlign(storage_type, branch->bound_variable->attr_align)));
        branch->bound_variable->ll_value = alloca;
        LlValue * exc = g_compiler->DqCurrentExceptionValue();
        if (exc && exc->getType() != storage_type->GetLlType())
        {
          exc = ll_builder.CreateBitCast(exc, storage_type->GetLlType(), "except.cast");
        }
        if (exc)
        {
          ll_builder.CreateStore(exc, branch->bound_variable->ll_value);
        }
      }
      
      if (finally_body)
      {
        g_compiler->ll_finally_stack.push_back(finally_body);
      }
      branch->body->Generate();
      if (finally_body)
      {
        g_compiler->ll_finally_stack.pop_back();
      }
      
      if (!ll_builder.GetInsertBlock()->getTerminator())
      {
        llvm::FunctionCallee fn_end_catch = ll_module->getOrInsertFunction("__cxa_end_catch", LlFuncType::get(llvm::Type::getVoidTy(ll_ctx), {}, false));
        ll_builder.CreateCall(fn_end_catch, {});
        ll_builder.CreateBr(bb_after_handlers);
      }

      if (bb_next != bb_after_handlers && bb_next != bb_rethrow)
      {
        ll_builder.SetInsertPoint(bb_next);
      }
    }
    
    // RETHROW BLOCK
    ll_builder.SetInsertPoint(bb_rethrow);
    if (finally_body)
    {
      finally_body->Generate();
    }
    llvm::FunctionCallee fn_rethrow = ll_module->getOrInsertFunction("__cxa_rethrow", LlFuncType::get(llvm::Type::getVoidTy(ll_ctx), {}, false));
    scope->GenerateCallOrInvoke(fn_rethrow.getFunctionType(), fn_rethrow.getCallee(), {}, "rethrow.cont", saved_unwind_lpad_bb);
    ll_builder.CreateUnreachable();
  }

  ll_builder.SetInsertPoint(bb_after_handlers);
  if (finally_body)
  {
    ll_builder.CreateBr(bb_finally);
    ll_builder.SetInsertPoint(bb_finally);
    finally_body->Generate();
    if (!ll_builder.GetInsertBlock()->getTerminator())
    {
      ll_builder.CreateBr(bb_done);
    }
  }
  else if (!ll_builder.GetInsertBlock()->getTerminator())
  {
    ll_builder.CreateBr(bb_done);
  }

  ll_builder.SetInsertPoint(bb_done);
}
