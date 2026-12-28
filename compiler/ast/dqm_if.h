/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqm_if.h
 * authors: nvitya
 * created: 2026-05-06
 * brief:   DQ Module Interface Definitions
 */

#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include "stdint.h"

using namespace std;

//                                    MAJOR          MINOR
const uint32_t  DQMIF_VERSION      ( (    1 << 16) |    37 );  // generated version
const uint32_t  DQMIF_MIN_VERSION  ( (    1 << 16) |    36 );  // minimal required version

struct TDqmIfHeader // compact global header (32 bytes)
{
  char      magic[6];              // "DQMIF\0"
  uint16_t  header_size;           // sizeof(TDqmIfHeader) for this writer
  uint32_t  version;               // format version
  uint32_t  payload_size;          // record stream size
  uint64_t  payload_hash;          // hash/checksum of record stream
  uint64_t  header_csum;           // header checksum
};

typedef const uint16_t  TDqmIfRecId;

struct TDqmIfRec
{
  uint16_t  recid;
  uint16_t  len;
};

class ODqmIfWriter
{
public:
  vector<uint8_t>  payload;
  string           error;

  bool Ok() const { return error.empty(); }
  bool Fail(const string & amsg);

  bool AddRec(TDqmIfRecId arecid, const void * adata, size_t alen);
  bool AddRec(TDqmIfRecId arecid, const vector<uint8_t> & adata);
  bool AddRecStr(TDqmIfRecId arecid, const string & avalue);
  bool AddRecStringPair(TDqmIfRecId arecid, const string & afirst, const string & asecond);
  bool AddRecEmpty(TDqmIfRecId arecid);
  bool AddRecU8(TDqmIfRecId arecid, uint8_t avalue);
  bool AddRecU32(TDqmIfRecId arecid, uint32_t avalue);
  bool AddRecI32(TDqmIfRecId arecid, int32_t avalue);
  bool AddRecU64(TDqmIfRecId arecid, uint64_t avalue);
  bool AddRecI64(TDqmIfRecId arecid, int64_t avalue);
  bool AddTypeSpecRec(TDqmIfRecId arecid, const string & atypename);

  void AddU8(vector<uint8_t> & rdst, uint8_t avalue) const;
  void AddU16(vector<uint8_t> & rdst, uint16_t avalue) const;
  void AddU32(vector<uint8_t> & rdst, uint32_t avalue) const;
  void AddU64(vector<uint8_t> & rdst, uint64_t avalue) const;

  uint64_t Checksum(const vector<uint8_t> & adata) const;
  bool BuildFileData(vector<uint8_t> & rdata);
  bool WriteToFile(const string & filename);
};

class ODqmIfReader
{
public:
  vector<uint8_t>  payload;
  string           error;

  size_t           pos = 0;
  uint16_t         recid = 0;
  uint16_t         reclen = 0;
  size_t           recpos = 0;

  bool Ok() const { return error.empty(); }
  bool Fail(const string & amsg);

  uint64_t Checksum(const vector<uint8_t> & adata) const;
  bool ReadFromData(const vector<uint8_t> & data, const string & filename);
  bool ReadFromFile(const string & filename);

  bool Eof() const { return pos >= payload.size(); }
  bool NextRec();
  bool ExpectEmpty(TDqmIfRecId arecid);
  bool ReadString(string & rvalue);
  bool ReadStringPair(string & rfirst, string & rsecond);
  bool ReadU8(uint8_t & rvalue);
  bool ReadU32(uint32_t & rvalue);
  bool ReadI32(int32_t & rvalue);
  bool ReadU64(uint64_t & rvalue);
  bool ReadI64(int64_t & rvalue);
  bool ReadBlob(vector<uint8_t> & rvalue);
  bool SkipGroup(TDqmIfRecId abegin_recid, TDqmIfRecId aend_recid);
};

// DQM Record Ids

// Universal records

TDqmIfRecId  DQMIF_INVALID                = 0x0000;

TDqmIfRecId  DQMIF_TYPE_SPEC_SIMPLE       = 0x8000;  // str, simple named type spec
TDqmIfRecId  DQMIF_TYPE_SPEC_BEGIN        = 0x8001;  // 0: complex type spec begin
TDqmIfRecId  DQMIF_TYPE_SPEC_NAME         = 0x8002;  // str, named type inside complex type spec
TDqmIfRecId  DQMIF_TYPE_SPEC_PTR          = 0x8003;  // 0: pointer wrapper inside complex type spec
TDqmIfRecId  DQMIF_TYPE_SPEC_QUALIFIED    = 0x8004;  // str pair: canonical module id, type name
TDqmIfRecId  DQMIF_TYPE_SPEC_ARRAY_BEGIN  = 0x8010;  // int32: fixed array wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_EMBEDDED_ARRAY_BEGIN = 0x8011; // int32: inline object array
TDqmIfRecId  DQMIF_TYPE_SPEC_ARRAY_END    = 0x801F;  // 0
TDqmIfRecId  DQMIF_TYPE_SPEC_SLICE_BEGIN  = 0x8020;  // 0: array slice wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_SLICE_END    = 0x802F;  // 0
TDqmIfRecId  DQMIF_TYPE_SPEC_DYN_ARRAY_BEGIN = 0x8030;  // 0: dynamic array wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_DYN_ARRAY_END   = 0x803F;  // 0
TDqmIfRecId  DQMIF_TYPE_SPEC_AUTOFREE_BEGIN  = 0x8040;  // 0: ownership-qualified type wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_AUTOFREE_END    = 0x804F;  // 0
TDqmIfRecId  DQMIF_TYPE_SPEC_FUNCREF      = 0x80F0;  // 0: function reference wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_OBJFUNCREF   = 0x80F8;  // 0: object function reference wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_OBJECT_TYPE  = 0x80FC;  // 0: object type reference wrapper begin
TDqmIfRecId  DQMIF_TYPE_SPEC_OBJECT_TYPE_QUAL = 0x80FD; // str pair: module id, object type name
TDqmIfRecId  DQMIF_TYPE_SPEC_END          = 0x80FF;  // 0: complex type spec end

TDqmIfRecId  DQMIF_VALUE_INLINE           = 0x8100;  // blob, variable length
TDqmIfRecId  DQMIF_VALUE_LINKED           = 0x8101;  // 0: value is stored in linked object data (aggregates)
TDqmIfRecId  DQMIF_VALUE_EMBSTR_POINTER  = 0x8102;  // str: relocatable ^char string literal
TDqmIfRecId  DQMIF_VALUE_STRUCT_BEGIN     = 0x8110;  // 0: inline struct constant fields in layout init order
TDqmIfRecId  DQMIF_VALUE_STRUCT_END       = 0x811F;  // 0
TDqmIfRecId  DQMIF_VALUE_ARRAY_BEGIN      = 0x8120;  // 0: inline fixed-array constant elements in index order
TDqmIfRecId  DQMIF_VALUE_ARRAY_END        = 0x812F;  // 0

TDqmIfRecId  DQMIF_ATTR_FLAGS             = 0x8200;  // uint64
TDqmIfRecId  DQMIF_ATTR_ALIGN_VALUE       = 0x8201;  // int32
TDqmIfRecId  DQMIF_ATTR_EXT_LINK_NAME     = 0x8202;  // str
TDqmIfRecId  DQMIF_ATTR_SECTION_NAME      = 0x8203;  // str
TDqmIfRecId  DQMIF_ATTR_LINK_NAME         = 0x8204;  // str
TDqmIfRecId  DQMIF_ATTR_EXT_MODULE_NAME   = 0x8205;  // str
TDqmIfRecId  DQMIF_DECL_SOURCE_POS        = 0x8206;  // str: formatted declaration source position

enum EDqmIfAttrFlag : uint64_t
{
  DQMIF_ATTRF_OVERLOAD          = (1ull <<  0),
  DQMIF_ATTRF_OVERRIDE          = (1ull <<  1),
  DQMIF_ATTRF_VIRTUAL           = (1ull <<  2),
  DQMIF_ATTRF_VOLATILE          = (1ull <<  3),
  DQMIF_ATTRF_REF_ALIAS         = (1ull <<  4),
  DQMIF_ATTRF_REF_NULLABLE      = (1ull <<  5),
  DQMIF_ATTRF_EXTERNAL          = (1ull <<  6),
  DQMIF_ATTRF_HAS_LINKAGE_NAME  = (1ull <<  7),
  DQMIF_ATTRF_OBJECT_REF        = (1ull <<  8),
  DQMIF_ATTRF_OBJECT_FIXED      = (1ull <<  9),
  DQMIF_ATTRF_PRIVATE           = (1ull << 10),
  DQMIF_ATTRF_PROTECTED         = (1ull << 11),
  DQMIF_ATTRF_ABSTRACT          = (1ull << 12),
  DQMIF_ATTRF_FINAL             = (1ull << 13),
  DQMIF_ATTRF_INLINE            = (1ull << 14),
  DQMIF_ATTRF_ALWAYS_INLINE     = (1ull << 15),
  DQMIF_ATTRF_NOINLINE          = (1ull << 16),
  DQMIF_ATTRF_NOREAD            = (1ull << 17),
  DQMIF_ATTRF_NOWRITE           = (1ull << 18),
  DQMIF_ATTRF_USED              = (1ull << 19),
  DQMIF_ATTRF_ANONYMOUS_UNION   = (1ull << 20),
  DQMIF_ATTRF_EMPTY_BODY        = (1ull << 21),
  DQMIF_ATTRF_IRQ               = (1ull << 22),
};

TDqmIfRecId  DQMIF_SIZE_SPEC              = 0x8304;  // int32: size specifier (structs / objects)
TDqmIfRecId  DQMIF_ALIGN_SPEC             = 0x8305;  // int32: storage alignment (structs / objects)

// 8400: Reduced constant expression AST records (for constexpr)

TDqmIfRecId  DQMIF_EXPR_INT_LIT           = 0x8401;  // int64: followed by type spec
TDqmIfRecId  DQMIF_EXPR_FLOAT_LIT         = 0x8402;  // uint64 (IEEE bits): followed by type spec
TDqmIfRecId  DQMIF_EXPR_BOOL_LIT          = 0x8403;  // uint8 (0/1)
TDqmIfRecId  DQMIF_EXPR_NULL_LIT          = 0x8404;  // 0
TDqmIfRecId  DQMIF_EXPR_STR_LIT           = 0x8405;  // str: embedded string literal
TDqmIfRecId  DQMIF_EXPR_ENUM_LIT          = 0x8406;  // uint64: followed by enum type spec
TDqmIfRecId  DQMIF_EXPR_PARAM             = 0x8408;  // uint32: constexpr parameter index
TDqmIfRecId  DQMIF_EXPR_SYMBOL            = 0x8409;  // str pair: canonical module id, symbol name
TDqmIfRecId  DQMIF_EXPR_TYPE_CONV         = 0x8410;  // 0: followed by dst type spec + src expr
TDqmIfRecId  DQMIF_EXPR_BIN               = 0x8411;  // uint32 (EBinOp): followed by result type spec + left + right
TDqmIfRecId  DQMIF_EXPR_COMPARE           = 0x8412;  // uint32 (ECompareOp): followed by left + right
TDqmIfRecId  DQMIF_EXPR_LOGICAL           = 0x8413;  // uint8 (ELogicalOp): followed by left + right
TDqmIfRecId  DQMIF_EXPR_UNARY             = 0x8414;  // uint8 (0=neg, 1=binnot, 2=not): followed by result type spec + operand
TDqmIfRecId  DQMIF_EXPR_ROUND             = 0x8415;  // uint8 (ERoundMode): followed by result type spec + operand
TDqmIfRecId  DQMIF_EXPR_IIF               = 0x8416;  // 0: followed by result type spec + cond + then + else
TDqmIfRecId  DQMIF_EXPR_TEXT_BORROW       = 0x8417;  // 0: followed by dst type spec + source expr
TDqmIfRecId  DQMIF_EXPR_STRUCT_LIT_BEGIN  = 0x8420;  // uint8 (fill_missing): followed by struct type spec + entries + END
TDqmIfRecId  DQMIF_EXPR_STRUCT_ENTRY      = 0x8421;  // uint32 (CollectInitFields index): followed by value expr
TDqmIfRecId  DQMIF_EXPR_STRUCT_LIT_END    = 0x842F;  // 0
TDqmIfRecId  DQMIF_EXPR_ARRAY_LIT_BEGIN   = 0x8430;  // 0: followed by array type spec + element exprs + END
TDqmIfRecId  DQMIF_EXPR_ARRAY_LIT_END     = 0x843F;  // 0
TDqmIfRecId  DQMIF_EXPR_ADDROF            = 0x8440;  // 0: followed by target lvalue expr
TDqmIfRecId  DQMIF_EXPR_MEMBER            = 0x8441;  // uint32 (memberindex): followed by struct type spec + base lvalue expr
TDqmIfRecId  DQMIF_EXPR_INDEX             = 0x8442;  // 0: followed by container type spec + base lvalue expr + index expr
TDqmIfRecId  DQMIF_EXPR_DEREF             = 0x8443;  // 0: followed by ptr expr
TDqmIfRecId  DQMIF_EXPR_PTR_INDEX         = 0x8444;  // 0: followed by ptr expr + index expr
TDqmIfRecId  DQMIF_EXPR_ARRAY_META        = 0x8445;  // uint8 (EArrayMetaField): followed by container type spec + target lvalue expr
TDqmIfRecId  DQMIF_EXPR_BOUND_METHOD      = 0x8446;  // str (method name): followed by funcref type spec + receiver lvalue expr

// 0100: Header records

TDqmIfRecId  DQMIF_H_BEGIN                = 0x0100;  // 0
TDqmIfRecId  DQMIF_H_END                  = 0x01FF;  // 0
TDqmIfRecId  DQMIF_H_OBJ_FILESIZE         = 0x0103;  // int64, optional for interface-only artifacts
TDqmIfRecId  DQMIF_H_OBJ_FILETIME         = 0x0104;  // int64, optional for interface-only artifacts
TDqmIfRecId  DQMIF_H_TARGET_ARCH          = 0x0108;  // str
TDqmIfRecId  DQMIF_H_TARGET_RTL           = 0x0109;  // str: AKA OS
TDqmIfRecId  DQMIF_H_BUILD_OPTIONS        = 0x010A;  // str
TDqmIfRecId  DQMIF_H_SRC_BEGIN            = 0x0110;  // 0
TDqmIfRecId  DQMIF_H_SRC_FILENAME         = 0x0112;  // str
TDqmIfRecId  DQMIF_H_SRC_FILESIZE         = 0x0113;  // int64
TDqmIfRecId  DQMIF_H_SRC_FILETIME         = 0x0114;  // int64
TDqmIfRecId  DQMIF_H_MODULE_SOURCE        = 0x0115;  // str pair: canonical module id, source filename
TDqmIfRecId  DQMIF_H_MODULE_ID             = 0x0116;  // str: canonical module id
TDqmIfRecId  DQMIF_H_SRC_END              = 0x011F;  // 0
TDqmIfRecId  DQMIF_H_IMPL_SRC_BEGIN       = 0x0120;  // 0: implementation-only source dependency
TDqmIfRecId  DQMIF_H_IMPL_MODULE_SOURCE   = 0x0125;  // str pair: implementation-only canonical module id, source filename
TDqmIfRecId  DQMIF_H_IMPL_SRC_END         = 0x012F;  // 0


// 0200: Type aliases

TDqmIfRecId  DQMIF_TYPE_BEGIN             = 0x0200;  // str: type alias name
// exp.:     type spec
TDqmIfRecId  DQMIF_TYPE_END               = 0x02FF;  // 0

TDqmIfRecId  DQMIF_ENUM_BEGIN             = 0x0240;  // str: enum name
TDqmIfRecId  DQMIF_ENUM_ITEM_NAME         = 0x0241;  // str
TDqmIfRecId  DQMIF_ENUM_ITEM_VALUE        = 0x0242;  // uint64
TDqmIfRecId  DQMIF_ENUM_END               = 0x024F;  // 0


// 0300: Constants

TDqmIfRecId  DQMIF_DEFINE                = 0x0301;  // 0: next constant belongs to @def
TDqmIfRecId  DQMIF_CONST_BEGIN            = 0x0300;  // str: constant name
// exp.:     type spec
// exp.:     DQMIF_VALUE_INLINE / DQMIF_VALUE_LINKED
TDqmIfRecId  DQMIF_CONST_END              = 0x03FF;  // 0

TDqmIfRecId  DQMIF_CONSTEXPR_BEGIN        = 0x0310;  // str: constexpr name
// opt.:     DQMIF_DECL_SOURCE_POS, attributes
// exp.:     DQMIF_FUNC_PARAM_* (0..N), DQMIF_FUNC_RETVAL, DQMIF_EXPR_*
TDqmIfRecId  DQMIF_CONSTEXPR_END          = 0x031F;  // 0

// 0400: Global Variables

TDqmIfRecId  DQMIF_VAR_BEGIN              = 0x0400;  // str: variable name
// opt.:     attributes (at the front only)
// exp.:     type spec
TDqmIfRecId  DQMIF_VAR_END                = 0x04FF;  // 0


// 0500: Functions

TDqmIfRecId  DQMIF_FUNC_BEGIN             = 0x0500;  // str: function name
TDqmIfRecId  DQMIF_FUNC_END               = 0x05FF;  // 0
// opt.:     attributes (at the front only)
TDqmIfRecId  DQMIF_FUNC_RETVAL            = 0x0501;  // 0, followed by type spec
TDqmIfRecId  DQMIF_FUNC_SPECIAL_KIND      = 0x0502;  // uint8: ESpecialFuncKind
TDqmIfRecId  DQMIF_FUNC_CONST_RESULT      = 0x0503;  // 0, followed by DQMIF_VALUE_*
TDqmIfRecId  DQMIF_FUNC_INLINE_ASM_BODY    = 0x0510;  // str: processed LLVM asm template
TDqmIfRecId  DQMIF_FUNC_INLINE_ASM_KINDS   = 0x0511;  // blob: EInlineAsmOperandKind per parameter
TDqmIfRecId  DQMIF_FUNC_INLINE_ASM_CLOBBER = 0x0512;  // str: ordered clobber, repeatable

// 0600: function Parameters

TDqmIfRecId  DQMIF_FUNC_PARAM_BEGIN       = 0x0600;  // str
TDqmIfRecId  DQMIF_FUNC_PARAM_MODE_REF    = 0x0613;  // 0
TDqmIfRecId  DQMIF_FUNC_PARAM_MODE_REFIN  = 0x0611;  // 0
TDqmIfRecId  DQMIF_FUNC_PARAM_MODE_REFOUT = 0x0612;  // 0
TDqmIfRecId  DQMIF_FUNC_PARAM_MODE_REFNIL  = 0x0614;  // 0
// exp.:     type spec
// opt.:     DQMIF_VALUE_INLINE (for default value)
TDqmIfRecId  DQMIF_FUNC_PARAM_END         = 0x06FF;  // 0
TDqmIfRecId  DQMIF_FUNC_PARAM_VARARGS     = 0x06A0;  // 0

// 0700: Structures, objects

TDqmIfRecId  DQMIF_STRUCT_BEGIN           = 0x0700;  // str: name
TDqmIfRecId  DQMIF_STRUCT_END             = 0x07FF;  // 0
TDqmIfRecId  DQMIF_STRUCT_FWD             = 0x070E;  // str: name
TDqmIfRecId  DQMIF_UNION_FWD              = 0x070D;  // str: name
TDqmIfRecId  DQMIF_OBJ_FWD                = 0x070F;  // str: name
TDqmIfRecId  DQMIF_OBJ_BEGIN              = 0x0701;  // str: name
TDqmIfRecId  DQMIF_UNION_BEGIN            = 0x0704;  // str: name
TDqmIfRecId  DQMIF_OBJ_BASE               = 0x0702;  // str: base compound type name
TDqmIfRecId  DQMIF_OBJ_BASE_QUAL          = 0x0703;  // str pair: canonical module id, base type name
TDqmIfRecId  DQMIF_OBJ_END                = 0x07FE;  // 0
TDqmIfRecId  DQMIF_UNION_END              = 0x07FD;  // 0
// exp.:     DQMIF_SIZE_SPEC, DQMIF_ALIGN_SPEC
TDqmIfRecId  DQMIF_FIELD_BEGIN            = 0x0710;  // str
TDqmIfRecId  DQMIF_FIELD_END              = 0x071F;  // 0
TDqmIfRecId  DQMIF_FIELD_OFFSET           = 0x0711;  // int32
// exp.:     type spec
// opt.:     DQMIF_VALUE_INLINE (for default value)
// opt.:     attributes (at the front only)

TDqmIfRecId  DQMIF_PROPERTY_BEGIN         = 0x0720;  // str
TDqmIfRecId  DQMIF_PROPERTY_DEFAULT       = 0x0721;  // 0
TDqmIfRecId  DQMIF_PROPERTY_INDEX_BEGIN   = 0x0722;  // str: optional index name
TDqmIfRecId  DQMIF_PROPERTY_INDEX_END     = 0x0723;  // 0
TDqmIfRecId  DQMIF_PROPERTY_VALUE_TYPE    = 0x0724;  // 0, followed by type spec
TDqmIfRecId  DQMIF_PROPERTY_READ          = 0x0725;  // str: accessor name
TDqmIfRecId  DQMIF_PROPERTY_WRITE         = 0x0726;  // str: accessor name
TDqmIfRecId  DQMIF_PROPERTY_END           = 0x072F;  // 0

TDqmIfRecId  DQMIF_METHOD_BEGIN           = 0x0780;  // str
TDqmIfRecId  DQMIF_METHOD_END             = 0x078F;  // 0

// 0800: Linking
TDqmIfRecId  DQMIF_LINKLIB                = 0x0800;  // str, no end marker
TDqmIfRecId  DQMIF_LINKDEP                = 0x0801;  // str, module id required for final linking

// 0A00: module lifecycle
TDqmIfRecId  DQMIF_MODULE_INIT            = 0x0A00;  // str, module initializer linker symbol
TDqmIfRecId  DQMIF_DEP_MODULE_INIT        = 0x0A01;  // str, transitive dependency initializer linker symbol

// 0B00: flattened declarations from reexported modules
TDqmIfRecId  DQMIF_EMBED_MODULE_BEGIN     = 0x0B00;  // str: canonical origin module id
TDqmIfRecId  DQMIF_EMBED_MODULE_END       = 0x0B0F;  // 0
TDqmIfRecId  DQMIF_EXPORT_MODULE_ALL      = 0x0B12;  // str: export every embedded symbol from module
TDqmIfRecId  DQMIF_EXPORT_MODULE_BEGIN    = 0x0B20;  // str: origin module id
TDqmIfRecId  DQMIF_EXPORT_MODULE_TYPE     = 0x0B21;  // str: type name
TDqmIfRecId  DQMIF_EXPORT_MODULE_VALSYM   = 0x0B22;  // str: value-symbol name
TDqmIfRecId  DQMIF_EXPORT_MODULE_END      = 0x0B2F;  // 0
