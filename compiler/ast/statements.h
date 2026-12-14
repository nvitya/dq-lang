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

#pragma once

#include <format>
#include <vector>
#include "symbols.h"
#include "ll_defs.h"
#include "expressions.h"

using namespace std;

bool GenerateAssignmentToAddress(OScope * scope, OType * targettype,
                                 LlValue * targetaddr, OExpr * value,
                                 bool volatile_store = false);
LlValue * GenerateModifyAssignValue(OType * valtype, EBinOp op,
                                    LlValue * ll_curval, LlValue * ll_mod_value,
                                    OType * modtype = nullptr);

class OStmt
{
public:
  OScPosition   scpos;

  OStmt(OScPosition & ascpos)
  :
    scpos(ascpos)
  {
  }

  virtual ~OStmt()  { }

  virtual void Generate(OScope * scope)
  {
    throw logic_error(std::format("Unhandled OStmt::Generate for \"{}\"", typeid(this).name()));
  }

  void EmitDebugLocation(OScope * scope, OScPosition * ascpos = nullptr);
};

class OValSymFunc;

struct OStmtReturn : public OStmt
{
private:
  using        super = OStmt;
public:
  OExpr *       value;
  OValSymFunc * vsfunc;

  OStmtReturn(OScPosition & ascpos, OExpr * v, OValSymFunc * avsfunc)
  :
    super(ascpos),
    value(v),
    vsfunc(avsfunc)
  {}

  ~OStmtReturn() override
  {
    delete value;
  }

  void Generate(OScope * scope) override;
};

class OStmtBlock
{
private:
  using        super = OStmt;
public:
  OScope *         scope; // owned
  vector<OStmt *>  stlist;

  OStmtBlock(OScope * aparentscope, const string adebugname)
  {
    scope = new OScope(aparentscope, adebugname);
    scope->warn_shadowing = true;
  }

  virtual ~OStmtBlock()
  {
    for (OStmt * st : stlist)
    {
      delete st;
    }
    stlist.clear();

    delete scope;
  }

  OStmt * AddStatement(OStmt * astmt)
  {
    stlist.push_back(astmt);
    return astmt;
  }

  OValSym * AddManagedTemporary(OScPosition & pos, OType * type, const string & name)
  {
    auto & temporary = managed_temporaries.emplace_back(make_unique<OValSym>(pos, name, type));
    scope->owned_objects.push_back(temporary.get());
    return temporary.get();
  }

  void Generate();

private:
  vector<unique_ptr<OValSym>> managed_temporaries;
};

class OStmtVarDecl : public OStmt
{
private:
  using        super = OStmt;
  llvm::AllocaInst * unwind_storage = nullptr;

  llvm::AllocaInst * AllocateStorage();

public:
  OValSym *  variable;
  OExpr *    initvalue;

  OStmtVarDecl(OScPosition & ascpos, OValSym * avariable, OExpr * ainitvalue)
  :
    super(ascpos),
    variable(avariable),
    initvalue(ainitvalue)
  {
    if (ainitvalue)
    {
      variable->initialized = true;
    }
  }

  ~OStmtVarDecl() override
  {
    delete initvalue;
  }

  void PrepareUnwindStorage();
  void Generate(OScope * scope) override;
};

class OStmtObjectCall : public OStmt
{
private:
  using        super = OStmt;
public:
  OLValueExpr *  target;
  OValSymFunc *  method;
  vector<OExpr *> args;

  OStmtObjectCall(OScPosition & ascpos, OLValueExpr * atarget, OValSymFunc * amethod,
                  const vector<OExpr *> & aargs = {})
  :
    super(ascpos),
    target(atarget),
    method(amethod),
    args(aargs)
  {}

  ~OStmtObjectCall();
  void Generate(OScope * scope) override;
};

class OStmtInheritedCall : public OStmt
{
private:
  using        super = OStmt;
public:
  OValSymFunc * caller;
  OValSymFunc * method;
  vector<OExpr *> args;
  bool emit_derived_field_init = false;
  bool emit_derived_field_destroy = false;

  OStmtInheritedCall(OScPosition & ascpos, OValSymFunc * acaller, OValSymFunc * amethod,
                     const vector<OExpr *> & aargs = {})
  :
    super(ascpos),
    caller(acaller),
    method(amethod),
    args(aargs)
  {}

  ~OStmtInheritedCall();
  void Generate(OScope * scope) override;
};

class OStmtConstructFixedObject : public OStmt
{
private:
  using        super = OStmt;
public:
  OValSym * variable;

  OStmtConstructFixedObject(OScPosition & ascpos, OValSym * avariable)
  :
    super(ascpos),
    variable(avariable)
  {}

  void Generate(OScope * scope) override;
};

class OStmtConstructDynArray : public OStmt
{
private:
  using        super = OStmt;
public:
  OValSym *  variable;

  OStmtConstructDynArray(OScPosition & ascpos, OValSym * avariable)
  :
    super(ascpos),
    variable(avariable)
  {}

  void Generate(OScope * scope) override;
};

class OStmtAssign : public OStmt
{
private:
  using        super = OStmt;
public:
  OLValueExpr *  target;
  OExpr *        value;
  OStmtAssign(OScPosition & ascpos, OLValueExpr * atarget, OExpr * avalue)
  :
    super(ascpos),
    target(atarget),
    value(avalue)
  {}

  ~OStmtAssign() override
  {
    delete target;
    delete value;
  }

  void Generate(OScope * scope) override;
};

class OStmtModifyAssign : public OStmt
{
private:
  using        super = OStmt;
public:
  OLValueExpr *  target;
  EBinOp         op;
  OExpr *        value;
  OStmtModifyAssign(OScPosition & ascpos, OLValueExpr * atarget, EBinOp aop, OExpr * avalue)
  :
    super(ascpos),
    target(atarget),
    op(aop),
    value(avalue)
  {}

  ~OStmtModifyAssign() override
  {
    delete target;
    delete value;
  }

  void Generate(OScope * scope) override;
};

class OStmtPropertyAssign : public OStmt
{
public:
  OPropertyExpr * target;
  EBinOp          op;
  OExpr *         value;

  OStmtPropertyAssign(OScPosition & ascpos, OPropertyExpr * atarget, EBinOp aop, OExpr * avalue)
  :
    OStmt(ascpos),
    target(atarget),
    op(aop),
    value(avalue)
  {}

  ~OStmtPropertyAssign() override;
  void Generate(OScope * scope) override;
};

class OStmtVoidCall : public OStmt
{
private:
  using        super = OStmt;
public:
  OExpr *      callexpr;
  OStmtVoidCall(OScPosition & ascpos, OExpr * acallexpr)
  :
    super(ascpos),
    callexpr(acallexpr)
  {}

  ~OStmtVoidCall() override
  {
    delete callexpr;
  }

  void Generate(OScope * scope) override;
};

class OStmtDelete : public OStmt
{
private:
  using        super = OStmt;
public:
  OExpr *        ptrexpr;
  bool           clear_after_free;
  OValSymFunc *  memfree_func;

  OStmtDelete(OScPosition & ascpos, OExpr * aptrexpr, bool aclear_after_free, OValSymFunc * amemfree_func)
  :
    super(ascpos),
    ptrexpr(aptrexpr),
    clear_after_free(aclear_after_free),
    memfree_func(amemfree_func)
  {}

  ~OStmtDelete() override
  {
    delete ptrexpr;
  }

  void Generate(OScope * scope) override;
};

class OStmtModuleInitCalls : public OStmt
{
private:
  using        super = OStmt;
public:
  OValSym *              guard;
  vector<OValSymFunc *>  init_funcs;

  OStmtModuleInitCalls(OScPosition & ascpos, OValSym * aguard, const vector<OValSymFunc *> & ainit_funcs)
  :
    super(ascpos),
    guard(aguard),
    init_funcs(ainit_funcs)
  {}

  void Generate(OScope * scope) override;
};

class OStmtWhile : public OStmt
{
private:
  using        super = OStmt;
public:
  OExpr *       condition;
  OStmtBlock *  body;
  OStmtWhile(OScPosition & ascpos, OExpr * acondition, OScope * ascope)
  :
    super(ascpos),
    condition(acondition)
  {
    body = new OStmtBlock(ascope, "while");
  }

  ~OStmtWhile() override
  {
    delete condition;
    delete body;
  }

  void Generate(OScope * scope) override;
};

class OStmtFor : public OStmt
{
private:
  using        super = OStmt;
public:
  OExpr *       condition = nullptr;
  OStmtBlock *  init;
  OStmtBlock *  body;
  OStmtBlock *  step;

  OStmtFor(OScPosition & ascpos, OScope * ascope)
  :
    super(ascpos)
  {
    init = new OStmtBlock(ascope, "for");
    body = new OStmtBlock(init->scope, "forbody");
    step = new OStmtBlock(init->scope, "forstep");
  }

  ~OStmtFor() override
  {
    delete condition;
    delete init;
    delete body;
    delete step;
  }

  void Generate(OScope * scope) override;
};

class OIfBranch
{
public:
  OExpr *       condition; // nullptr for else branch
  OStmtBlock *  body;
  OIfBranch(OExpr * acondition, OScope * aparentscope)
  :
    condition(acondition)
  {
    body = new OStmtBlock(aparentscope, "ifbranch");
  }

  ~OIfBranch()
  {
    delete condition;
    delete body;
  }
};

class OStmtIf : public OStmt
{
private:
  using        super = OStmt;
public:
  OScope *             parentscope;
  bool                 else_present = false;
  vector<OIfBranch *>  branches; // if, elif..., else
  OStmtIf(OScPosition & ascpos, OScope * aparentscope)
  :
    super(ascpos),
    parentscope(aparentscope)
  {
  }

  ~OStmtIf()
  {
    for (OIfBranch * b : branches)
    {
      delete b;
    }
  }

  OIfBranch * AddBranch(OExpr * acondition)
  {
    OIfBranch * result = new OIfBranch(acondition, parentscope);
    branches.push_back(result);
    return result;
  }

  void Generate(OScope * scope) override;
};

class OExceptBranch
{
public:
  OTypeObject *  exception_type = nullptr;  // nullptr means catch-all
  OValSym *      bound_variable = nullptr;
  OStmtBlock *   body = nullptr;

  OExceptBranch(OTypeObject * atype, OValSym * avar, OScope * aparentscope)
  :
    exception_type(atype),
    bound_variable(avar)
  {
    body = new OStmtBlock(aparentscope, "except");
    if (bound_variable)
    {
      bound_variable->initialized = true;
      body->scope->DefineValSym(bound_variable);
    }
  }

  ~OExceptBranch()
  {
    delete body;
  }
};

class OStmtTry : public OStmt
{
private:
  using        super = OStmt;
public:
  OStmtBlock *             body;
  vector<OExceptBranch *>  except_branches;
  OStmtBlock *             finally_body = nullptr;

  OStmtTry(OScPosition & ascpos, OScope * aparentscope)
  :
    super(ascpos)
  {
    body = new OStmtBlock(aparentscope, "try");
  }

  ~OStmtTry()
  {
    delete body;
    for (OExceptBranch * branch : except_branches)
    {
      delete branch;
    }
    delete finally_body;
  }

  OExceptBranch * AddExceptBranch(OTypeObject * atype, OValSym * avar, OScope * aparentscope)
  {
    OExceptBranch * result = new OExceptBranch(atype, avar, aparentscope);
    except_branches.push_back(result);
    return result;
  }

  OStmtBlock * EnsureFinally(OScope * aparentscope)
  {
    if (!finally_body)
    {
      finally_body = new OStmtBlock(aparentscope, "finally");
    }
    return finally_body;
  }

  void Generate(OScope * scope) override;
};

class OStmtRaise : public OStmt
{
private:
  using        super = OStmt;
public:
  OExpr *  value = nullptr;  // nullptr means re-raise

  OStmtRaise(OScPosition & ascpos, OExpr * avalue)
  :
    super(ascpos),
    value(avalue)
  {}

  ~OStmtRaise()
  {
    OExpr::DeleteTree(value);
  }

  void Generate(OScope * scope) override;
};

class OBreakStmt : public OStmt
{
private:
  using        super = OStmt;
public:
  OBreakStmt(OScPosition & ascpos)
  :
    super(ascpos)
  {}

  void Generate(OScope * scope) override;
};

class OContinueStmt : public OStmt
{
private:
  using        super = OStmt;
public:
  OContinueStmt(OScPosition & ascpos)
  :
    super(ascpos)
  {}

  void Generate(OScope * scope) override;
};
