/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc_parser_stmt.h
 * authors: nvitya
 * created: 2026-06-13
 * brief:   Statement parsing layer
 */

#pragma once

#include "dqc_parser_expr.h"

class ODqCompParserStmt : public ODqCompParserExpr
{
public: // statement blocks
  void ReadStatementBlock(OStmtBlock * stblock, const string blockend, string * rendstr = nullptr);
  bool ParseStatement(const string & block_closer);
  virtual void ParseSubFunction() = 0;
  void ParseStmtBreak();
  void ParseStmtContinue();
  void ParseAssignOrCallStmt();
  void ParseStmtIncDec(EBinOp op);
  void ParseStmtMarkInit();
  void ParseStmtReturn();
  void ParseStmtWhile();
  void ParseStmtFor();
  void ParseStmtIf();
  void ParseStmtTry();
  void ParseStmtRaise();
  void ParseStmtDelete();
  void ParseStmtInherited();
  void ParseStmtMethodUse();
  void FinalizeStmtVoidCall(OExpr * callexpr);

  void ParseStmtVar(bool arootstmt);  // used for statement blocks too
  void ParseStmtConst(bool arootstmt);  // used for statement blocks too
  void ParseStmtConstExpr(bool arootstmt);  // used for statement blocks too
  void ParseStmtRef();

  EBinOp ParseAssignOp();

protected:
  OExpr * ParseCondition(const char * statement);
  OValue * ParseConstInitializer(const string & sid, OType *& ptype, bool aallow_untyped = false);
  void ParseConstDecl(bool arootstmt, OType * asharedtype, bool agroupmember);
  bool ParseTypeSpecOrInference(OType *& rtype, bool & rinfer_type, bool & rinfer_autofree);
  OType * GetInferredDeclType(OExpr * ainitexpr, OType *& rdetectedtype);
  OType * GetAutoFreeInferredType(OType * type);
  bool InferArrayLength(OType *& rtype, OExpr * initexpr);
  OValSym * CreateRefLocal(OScPosition & scpos, const string & name, OType * type);
  void WarnLocalVarObjectMemberCollision(const string & name, OScPosition & scpos);

  struct TLoopState
  {
    OScope * body;
    bool unconditional;
    bool has_break = false;
    vector<OValSym *> assigned_at_break;
  };
  TLoopState * current_loop = nullptr;
  void ReadLoopBody(OStmtBlock * body, const string & closer, bool unconditional = false);

  int except_depth = 0;
  vector<string> expected_block_closers;
};
