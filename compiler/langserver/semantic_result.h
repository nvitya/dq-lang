/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstddef>
#include <string>

using namespace std;

// Order of the token types in the server's legend.
enum class ESemanticTokenKind { Constant, Field, EnumMember, Type, BuiltinFunction, Keyword };

struct SSemanticToken
{
  size_t start;
  size_t length;
  ESemanticTokenKind kind;
};

bool WriteDqLanguageServerSemanticResult(const string & filename, bool success, string & rerror);
