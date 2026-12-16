/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    scf_dq.h
 * authors: nvitya
 * created: 2026-01-31
 * brief:
 */

#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include "stdint.h"
#include "scf_base.h"
#include "errorcodes.h"

using namespace std;

enum EScfCondState
{
  FCOND_IF    = 0,
  FCOND_ELIF  = 1,
  FCOND_ELSE  = 2
};

class OScfCondition
{
public:
  EScfCondState        state;
  bool                 parent_inactive = false;
  bool                 branch_taken = false;

  OScfCondition *      parent;
  OScPosition          startpos;
  OScPosition          elsepos;

  OScfCondition(OScfCondition * aparent, OScPosition astartpos, bool aparent_inactive)
  :
    state(FCOND_IF),
    parent_inactive(aparent_inactive),
    parent(aparent),
    startpos(astartpos)
  {
  }
};

class OScFeederDq : public OScFeederBase
{
private:
  using                super = OScFeederBase;

public:
  struct SInactiveRegion
  {
    string path;
    size_t start;
    size_t end;
  };

  filesystem::path     main_source_path;
  filesystem::path     header_source_path;

  vector<OScFile *>    scfiles;
  vector<OScPosition>  returnpos;
  vector<SSourceDependency> source_dependencies;
  vector<SInactiveRegion> inactive_regions;

  OScPosition          scpos_start_directive;

  OScFeederDq();
  virtual ~OScFeederDq();

  int Init(const string afilename) override;
  void Reset() override;

  OScFile * LoadFile(const filesystem::path & filename);
  void EnterImplementationSection() { implementation_section = true; }

public: // parsing functions
  inline bool Eof() { return ((curp >= bufend) and (returnpos.size() == 0)); }
  inline void SetDirectiveExprMode(bool avalue) { directive_expr_mode = avalue; }
  inline void SetAsmMode(bool avalue) { asm_mode = avalue; }

  void SkipWhite(bool alookahead = false); // lookahead leaves next-line directives pending
  bool LineEndsBeforeNextToken() const;
  bool ReadAsmText(string & rtext);

protected:

  OScfCondition *      curcond = nullptr;
  bool                 inactive_code = false;
  OScFile *            inactive_region_file = nullptr;
  size_t               inactive_region_start = 0;
  bool                 preproc_closer_brace = true;
  bool                 directive_expr_mode = false;
  bool                 asm_mode = false;
  bool                 implementation_section = false;

  void BeginInactiveRegion();
  void EndInactiveRegion(const OScFile * file, const char * end_pos);

  void ParseDirective();

  void PreprocError2(const TDiagDefErr & adiag, string_view par1, string_view par2, string_view par3, OScPosition * ascpos = nullptr, bool atryrecover = true);
  void PreprocError2(const TDiagDefErr & adiag, string_view par1, string_view par2, OScPosition * ascpos = nullptr, bool atryrecover = true);
  void PreprocError2(const TDiagDefErr & adiag, string_view par1, OScPosition * ascpos = nullptr, bool atryrecover = true);
  void PreprocError2(const TDiagDefErr & adiag, OScPosition * ascpos = nullptr, bool atryrecover = true);

  void ParseDirectiveInclude();
  void ParseDirectiveSourceDependency();
  void ParseDirectiveDefine();
  void ParseDirectiveLinkLib();
  bool FindDirectiveEnd(bool askipbody = false);

  void StartConditionalBranch();
  void ApplyConditionalResult(bool acondition_true);
  bool ContinueConditionalBranch(const string & adirective);
  bool ReadConditionalSymbol(const string & adirective, string & rnamespace, string & rsymbol);

  bool CheckConditionals(const string aid);  // processes if, ifdef, else, elif, elifdef, endif. Returns true, when one of those found

  void SkipInactiveCode();
  void SkipInactiveAsmCode();
  bool ResolveSourcePath(const string & source_text, filesystem::path & rpath) const;
  bool AddSourceDependency(const filesystem::path & path);
  bool AddSourceDependency(const OScFile * file);
};
