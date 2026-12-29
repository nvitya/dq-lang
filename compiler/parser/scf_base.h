/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    scf_base.h
 * authors: nvitya
 * created: 2026-01-31
 * brief:
 */

#pragma once

#include <string>
#include <functional>
#include <vector>
#include "stdint.h"
#include "ll_defs.h"

#include "comp_config.h"

using namespace std;

struct SSourceDependency
{
  string   filename;
  int64_t  filesize = 0;  // -1 when a directory import depends on this file being absent
  int64_t  filetime = 0;
};

class OScFile
{
public:
  int       index = 0;
  string    name = "";
  string    fullpath = "";
  string    body = "";
  int32_t   length = -1;
  int64_t   filetime = 0;
  char *    pstart = nullptr;
  char *    pend   = nullptr;

  int       usagecount = 1;

  LlDiFile *  di_file = nullptr;

  OScFile();
  ~OScFile();

  bool Load(const string aname, const string afullpath);
};

class OScPosition
{
public:
  OScFile *  scfile;
  char *     pos;
  int        line;
  int        col;

  OScPosition()
  {
    scfile = nullptr;
    pos    = nullptr;
    line   = 0;
    col    = 0;
  }

  OScPosition(OScFile * ascfile, char * apos)
  {
    scfile = ascfile;
    pos    = apos;
    RecalcLineCol(); // this is slow
  }

  void Assign(OScPosition & ascpos)
  {
    scfile = ascpos.scfile;
    pos    = ascpos.pos;
    line   = ascpos.line;
    col    = ascpos.col;
  }

  void RecalcLineCol(); // this is slow, searches lineends backwards

  string Format();
};

class OScFeederBase
{
public:
  OScFile *            curfile = nullptr;

  char *               curp = nullptr;    // current parsing position
  char *               bufend = nullptr;
  char *               prevp = nullptr;   // previous token start position
  int                  prevlen = 0;       // usually signs token length

  int                  curline = 0;       // for debug info generation the current line and column must be tracked continuously
  int                  curcol  = 0;
  char *               clstart = nullptr;  // current line start pointer (for fast column position calculation)

  char                 line_end_char = '\n';  // this handles only DOS and UNIX, but not MAC

  OScPosition          prevpos;
  int                  last_token_end_line = 1;

  OScFeederBase();
  virtual ~OScFeederBase();

  virtual int Init(const string afilename);
  virtual void Reset();

public: // parsing functions

  void SaveCurPos(OScPosition & rpos);
  void SetCurPos(OScPosition & rpos);
  void SetCurPos(OScFile * afile, char * apos = nullptr);

  void SkipSpaces(bool askiplineend = true);  // jumps to the first non-space character

  bool IsIntLiteral();  // is an integer literal at the current position?
  bool IsNumChar();     // is a number [0-9] at the current position?

  bool ReadLine();                 // sets prevptr, prevlen
  bool ReadTo(const char * checkchars);  // sets prevptr, prevlen
  bool ReadToChar(char achar);     // sets prevptr, prevlen
  bool CheckSymbol(const char * checkstring, bool aconsume = true);
  bool CheckKeyword(const char * checkstring, bool aconsume = true);
  bool SearchPattern(const char * checkchars, bool aconsume = true);  // sets prevptr, prevlen

  bool ReadIdentifier(string & rvalue, bool aconsume = true);  // returns "" when invalid
  bool ReadInt64Value(int64_t & rvalue);
  bool ReadHex64Value(uint64_t & rvalue);
  bool ReadQuotedString(string & rvalue, const function<bool(string &)> & interpolation = {});

  bool ReadFloatFracExp(double & rvalue);

  bool ReadDecimalNumbers();       // sets prevptr, prevlen
  bool ReadHexNumbers();           // sets prevptr, prevlen
  bool ReadFloatNum();             // sets prevptr, prevlen

  string PrevStr();

  void SearchClStart();
  inline void RecalcCurCol()  { curcol = (curp - clstart) + 1; }
  void RecalcCurLineCol();

};

string ExtractFilePath(const string & full_path);
string ExtractFileName(const string & full_path);
