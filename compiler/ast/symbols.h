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

#pragma once

#include "stdint.h"

#include <format>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>
#include <map>

#include "ll_defs.h"

#include "comp_config.h"
#include "attributes.h"
#include "rtlint.h"

using namespace std;

class ODqCompBase;
class OType;
class OValue;
class OValSym;
class OScope;
class ODqmIfWriter;
class OModuleBase;
class OModuleUse;
class ODqCompAst;
class OExpr;
class OTypeObject;
class OValSymFunc;

struct SScopeLookupOptions
{
  OScope *  fallback_stop_scope = nullptr;
  bool      use_method_fallback_scopes = false;
};

// Symbol and Scope

class OSymbol
{
public:
  string         name;
  OType *        ptype;
  string         declaration_position;

  OModuleBase *  module = nullptr;
  OScPosition    scpos;

  OSymbol(const string aname, OType * atype = nullptr, OModuleBase * amodule = nullptr)
  :
    name(aname),
    ptype(atype),
    module(amodule)
  {
  }

  OType * ResolvedType() const;

  virtual ~OSymbol() = default;
};

class OScope
{
public:
  OScope *    parent_scope;
  OValSymFunc * function = nullptr; // Set only on a function body scope.
  OValSymFunc * GetFunction() const;
  string      debugname; // Helpful for debugging (e.g., "Class Body", "Func Body")
  bool        vs_lookup_parent = true;
  bool        warn_shadowing = false;
  bool        suppress_child_shadowing_warnings = false;

  map<string, OType *>    typesyms;
  map<string, OValSym *>  valsyms;
  vector<OScope *>        method_use_scopes;
  vector<string>          method_use_aliases;
  bool                    method_use_dot = false;
  bool                    method_use_star = false;

  vector<OValSym *>       firstassign; // list of the variables assigned here first
  vector<OValSym *>       owned_objects;

  LlDiScope * di_scope = nullptr;
  LlBasicBlock * exception_cleanup_bb = nullptr;
  LlBasicBlock * unwind_cleanup_bb = nullptr;

public:
  OScope(OScope * aparent, const string & adebugname)
  :
    parent_scope(aparent),
    debugname(adebugname)
  {
  }

  OType *     DefineType(OType * atype);
  OValSym *   DefineValSym(OValSym * atype);

  OType *     FindType(const string & name, OScope ** rscope = nullptr, bool arecursive = true);
  OValSym *   FindValSym(const string & name, OScope ** rscope = nullptr, bool arecursive = true);
  OValSym *   FindValSymEx(const string & name, OScope ** rscope, bool arecursive,
                           const SScopeLookupOptions & options);
  bool        MethodUseAliasVisible(const string & name, OScope * astop_scope = nullptr);
  bool        MethodUseDotVisible(OScope * astop_scope = nullptr);
  bool        MethodUseStarVisible(OScope * astop_scope = nullptr);
  void        AddMethodUseScope(OScope * ascope);
  void        AddMethodUseRootScopes(OScope * root_scope);
  OTypeObject * GetExceptionBaseType();

  LlDiScope *  GetDiScope();

  void        SetVarInitialized(OValSym * vs);
  void        RevertFirstAssignments();
  bool        FirstAssigned(OValSym * avs);

  void        EmitOwnedObjectDestructors();
  void        EmitOwnedObjectDestructorsUntil(OScope * stop_scope);
  void        EmitOwnedObjectDestructorsForReturn(class OValSymFunc * vsfunc);

  LlBasicBlock * GetExceptionCleanupBB();
  LlBasicBlock * GetUnwindCleanupBB();
  LlValue *      GenerateCallOrInvoke(LlFuncType * func_type, LlValue * callee, const std::vector<LlValue*> & args, const std::string & invoke_cont_name = "invoke.cont", LlBasicBlock * override_cleanup_bb = nullptr);
};

enum EIntfDeclKind
{
  IDK_TYPE,
  IDK_VALSYM
};

enum EModuleUseMergeMode
{
  MUM_ALL,
  MUM_NONE,
  MUM_ONLY,
  MUM_EXCLUDE
};

class OIntfDecl
{
public:
  EIntfDeclKind  kind;

  union
  {
    OType *      ptype;
    OValSym *    pvalsym;
  };

  bool           is_forward = false;

  OIntfDecl(OType * atype, bool aforward = false)
  :
    kind(IDK_TYPE),
    ptype(atype),
    is_forward(aforward)
  {
  }

  OIntfDecl(OValSym * avalsym)
  :
    kind(IDK_VALSYM),
    pvalsym(avalsym)
  {
  }
};

class OModuleUse
{
public:
  OModuleBase *        module = nullptr;
  OScope *             scope_use = nullptr;
  string               namespace_name;
  bool                 is_private = false;
  bool                 reexport = false;
  EModuleUseMergeMode  merge_mode = MUM_ALL;
  const vector<string> symbol_names;

  OModuleUse(OModuleBase * amodule, const string & anamespace_name,
             bool ais_private, EModuleUseMergeMode amerge_mode,
             const vector<string> & asymbol_names, bool areexport = false)
  :
    module(amodule),
    namespace_name(anamespace_name),
    is_private(ais_private),
    reexport(areexport),
    merge_mode(amerge_mode),
    symbol_names(asymbol_names),
    symbol_name_set(asymbol_names.begin(), asymbol_names.end())
  {
  }

  ~OModuleUse()
  {
    delete scope_use;
  }

  bool SymbolSelected(const string & aname) const;
  bool ValidateSymbolNames() const;
  void CopySelectedSymbolsTo(OScope * adst) const;
  void FillScope() const;
  vector<string> EffectiveSymbolNames() const;

private:
  // Selection is tested for every public symbol, which can number in the tens of thousands.
  const unordered_set<string> symbol_name_set;
};

class OModuleBase
{
public:
  string           name;
  OScope *         scope_pub;

  vector<OIntfDecl *>  declarations;  // interface declarations in source code order
  vector<OModuleUse *>  used_modules;  // semantic use records

  OModuleBase(OScope * aparent, const string aname)
  :
    name(aname)
  {
    scope_pub = new OScope(aparent, aname);
  }

  virtual ~OModuleBase()
  {
    for (OIntfDecl * decl : declarations)
    {
      delete decl;
    }
    for (OModuleUse * use : used_modules)
    {
      delete use;
    }
    delete scope_pub;
  }

  OModuleUse * FindModuleUseByNamespace(const string & namespace_name) const
  {
    for (OModuleUse * use : used_modules)
    {
      if (use && (use->namespace_name == namespace_name))
      {
        return use;
      }
    }
    return nullptr;
  }
};

class OExpr;
class OValSymFunc;
class OValSymConstExpr;

struct SConstExprSubstCtx
{
  const OValSymConstExpr * cexpr = nullptr;
  vector<OExpr *> *        args = nullptr;
  vector<uint32_t>         remaining_uses;
  bool                     error = false;
  OScPosition              callpos;
};

bool WriteDqmIfTypeRef(ODqmIfWriter & writer, uint16_t arecid, OType * atype);

enum EObjectStorageKind
{
  OSK_PLAIN = 0,
  OSK_OBJECT_REF,
  OSK_OBJECT_FIXED
};

enum EObjectSpecFuncKind
{
  OSF_NONE = 0,
  OSF_CREATE,
  OSF_DESTROY
};

enum EMemberVisibility
{
  MV_PRIVATE = 0,
  MV_PROTECTED,
  MV_PUBLIC
};

class OTypePointer;      // forward declaration
class OTypeFuncRef;      // forward declaration
class OTypeArray;        // forward declaration
class OTypeArraySlice;   // forward declaration
class OTypeDynArray;     // forward declaration
class OTypeAutoFree;     // forward declaration
class OCompoundType;     // forward declaration
class OTypeObject;       // forward declaration
class OTypeObjectTypeRef;// forward declaration

class OType : public OSymbol
{
private:
  using           super = OSymbol;

  OTypePointer *     ptr_type = nullptr;    // cached pointer-to-this type
  OTypeArraySlice *  slice_type = nullptr;  // cached slice type
  OTypeDynArray *    dyn_array_type = nullptr; // cached dynamic array type
  OTypeAutoFree *    autofree_type = nullptr;  // cached ownership-qualified type
  map<pair<uint32_t, bool>, OTypeArray *> array_types; // cached fixed-size array types

public:
  ETypeKind    kind;
  bool         incomplete = false;
  uint32_t     bytesize = 0;  // 0 = size is not fixed (string, dyn. array)
  uint32_t     alignsize = 1;

  LlType *     ll_type = nullptr;
  LlDiType *   di_type = nullptr;

  OType(const string aname, ETypeKind akind)
  :
    super(aname, nullptr),  // Types usually don't have a "type" themselves, or are meta-types
    kind(akind)
  {
  }

  virtual ~OType();

  virtual void EnsureLayout() {}
  virtual LlType *  CreateLlType() { return nullptr; }
  virtual LlType *  GetLlType()
  {
    EnsureLayout();
    if (!ll_type)
    {
      ll_type = CreateLlType();
    }
    return ll_type;
  }

  virtual LlDiType *  CreateDiType() { return nullptr; }
  virtual LlDiType *  GetDiType()
  {
    if (!di_type)
    {
      di_type = CreateDiType();
    }
    return di_type;
  }

  inline bool        IsString()     { return (TK_EMBSTR == kind) || (TK_STRSLICE == kind) || (TK_ROSTR == kind) || (TK_DYNSTR == kind); }
  inline bool        IsCompound()   { return (TK_STRUCT == kind) || (TK_OBJECT == kind) || (TK_UNION == kind); }
  bool               IsTextSource();
  bool               IsStringComparable();
  bool               IsStringFamily();
  virtual OType *    ResolveAlias() { return this; }
  virtual bool       ContainsManagedStorage() const;
  virtual bool       SupportsUnionStorage() const;
  OTypePointer *     GetPointerType();
  OTypeArray *       GetArrayType(uint32_t alength, bool aembedded_objects = false);
  OTypeArraySlice *  GetSliceType();
  OTypeDynArray *    GetDynArrayType();
  OTypeAutoFree *    GetAutoFreeType();
  virtual OValSym *  CreateValSym(OScPosition & apos, const string aname);
  virtual OValue *   CreateValue()  { return nullptr; }
  virtual LlValue *  GenerateConversion(OScope * scope, OExpr * src)  { return nullptr; }
  // Single source of the conversion rules: returns the conversion cost (>= 0) or -1 when *rexpr
  // can not be converted to this type. Only when convert is true *rexpr is rewritten and side effects
  // (RTL usage, diagnostics with EXPCF_GENERATE_ERRORS) are performed.
  virtual int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert);
  bool ConvertFromExpr(OExpr ** rexpr, uint32_t aflags);
  int  GetConversionCostFromExpr(OExpr * expr, uint32_t aflags);
  int  ConversionError(OType * srctype, uint32_t aflags);
  int  WrapTypeConv(OExpr ** rexpr, bool convert, int cost = 1);
  virtual bool GenerateAssignment(OScope * scope, LlValue * targetaddr, OExpr * value, bool volatile_store = false);
  virtual bool RequiresCleanup() const { return false; }
  virtual void GenerateCleanup(OScope * scope, LlValue * addr) {}
  virtual bool       WriteDqmIfTypeSpec(ODqmIfWriter & writer);
  virtual bool       WriteDqmIfDecl(ODqmIfWriter & writer);
  bool               WriteDqmIfTypeRef(ODqmIfWriter & writer, uint16_t arecid) const;
  bool               WriteDqmIfTypeSpecInner(ODqmIfWriter & writer) const;
  uint32_t           EffectiveAlign(uint32_t aattr_align = 0);
};

uint32_t AlignUpU32(uint32_t avalue, uint32_t aalign);
uint32_t EffectiveStorageAlign(OType * atype, uint32_t aattr_align = 0);

inline OType * OSymbol::ResolvedType() const
{
  return (ptype ? ptype->ResolveAlias() : nullptr);
}

class OTypeVoid : public OType
{
private:
  using        super = OType;

public:
  OTypeVoid()
  :
    super("void", TK_VOID)
  {
    bytesize = 1;
    alignsize = 1;
  }

  LlType * CreateLlType() override
  {
    return LlType::getVoidTy(ll_ctx);
  }

  LlDiType * GetDiType() override
  {
    return nullptr;
  }
};

class OTypeAlias : public OType
{
private:
  using        super = OType;

public:
  OType *      ptype;

  OTypeAlias(const string aname, OType * aptype)
  :
    super(aname, (aptype ? aptype->kind : TK_ALIAS)),
    ptype(aptype)
  {
    bytesize = (ptype ? ptype->bytesize : 0);
    alignsize = (ptype ? ptype->alignsize : 1);
  }

  void EnsureLayout() override
  {
    if (ptype)
    {
      ptype->EnsureLayout();
      bytesize = ptype->bytesize;
      alignsize = ptype->alignsize;
    }
  }

  OType * ResolveAlias() override
  {
    return (ptype ? ptype->ResolveAlias() : this);
  }

  bool ContainsManagedStorage() const override
  {
    return ptype && ptype->ContainsManagedStorage();
  }
  bool RequiresCleanup() const override
  {
    return ptype && ptype->RequiresCleanup();
  }
  void GenerateCleanup(OScope * scope, LlValue * addr) override
  {
    if (ptype) ptype->GenerateCleanup(scope, addr);
  }
  bool GenerateAssignment(OScope * scope, LlValue * targetaddr, OExpr * value, bool volatile_store = false) override
  {
    return ptype && ptype->GenerateAssignment(scope, targetaddr, value, volatile_store);
  }

  OValSym * CreateValSym(OScPosition & apos, const string aname) override;

  OValue * CreateValue() override
  {
    return (ptype ? ptype->CreateValue() : nullptr);
  }

  LlValue * GenerateConversion(OScope * scope, OExpr * src) override
  {
    return (ptype ? ptype->GenerateConversion(scope, src) : nullptr);
  }
  int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert) override
  {
    return (ptype ? ptype->AnalyzeConversion(rexpr, aflags, convert) : -1);
  }

  LlType * GetLlType() override
  {
    return ptype->GetLlType();
  }

  LlDiType * CreateDiType() override
  {
    return ptype->GetDiType();
  }

  bool WriteDqmIfDecl(ODqmIfWriter & writer) override;
};



class OTypePointer : public OType
{
private:
  using        super = OType;

public:
  OType *      basetype;
  bool         is_opaque = false;
  bool         is_null_literal = false;

  OTypePointer(OType * abasetype, const string & aname = "", bool aopaque = false, bool anull_literal = false)
  :
    super((aname.empty() ? "^" + (abasetype ? abasetype->name : "void") : aname), TK_POINTER),
    basetype(abasetype),
    is_opaque(aopaque),
    is_null_literal(anull_literal)
  {
    bytesize = TARGET_PTRSIZE;
    alignsize = TARGET_PTRSIZE;
  }

  bool IsTypedPointer() const
  {
    return (basetype != nullptr) && !is_opaque && !is_null_literal;
  }

  bool IsOpaquePointer() const
  {
    return is_opaque;
  }

  bool IsNullPointer() const
  {
    return is_null_literal;
  }

  LlType * CreateLlType() override
  {
    return llvm::PointerType::get(ll_ctx, 0);
  }

  LlDiType * CreateDiType() override
  {
    return di_builder->createPointerType(
        basetype ? basetype->GetDiType() : nullptr,
        bytesize * 8
    );
  }

  OValue * CreateValue() override;
  LlValue * GenerateConversion(OScope * scope, OExpr * src) override;
  int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert) override;

  static OTypePointer * GetNullPtrType()
  {
    static OTypePointer instance(nullptr, "nil", false, true);
    return &instance;
  }
};

// Ownership-qualified object or pointer type.  It has the same storage and
// expression representation as basetype, but remains distinguishable in
// declarations and reference-parameter compatibility checks.
class OTypeAutoFree : public OType
{
private:
  using super = OType;

public:
  OType * basetype;

  OTypeAutoFree(OType * abasetype)
  :
    super("autofree " + (abasetype ? abasetype->name : string("?")), TK_AUTOFREE),
    basetype(abasetype)
  {
    bytesize = basetype ? basetype->bytesize : 0;
    alignsize = basetype ? basetype->alignsize : 1;
  }

  void EnsureLayout() override;
  OType * ResolveAlias() override;
  bool ContainsManagedStorage() const override { return true; }
  bool SupportsUnionStorage() const override { return false; }
  OValSym * CreateValSym(OScPosition & apos, const string aname) override;
  OValue * CreateValue() override;
  LlValue * GenerateConversion(OScope * scope, OExpr * src) override;
  int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert) override
  {
    return (basetype ? basetype->AnalyzeConversion(rexpr, aflags, convert) : -1);
  }
  LlType * GetLlType() override;
  LlDiType * CreateDiType() override;
  bool RequiresCleanup() const override { return true; }
  void GenerateCleanup(OScope * scope, LlValue * addr) override;
  bool GenerateAssignment(OScope * scope, LlValue * targetaddr, OExpr * value, bool volatile_store = false) override;
  void GenerateMoveAssignment(OScope * scope, LlValue * targetaddr, LlValue * sourceaddr, bool volatile_store = false);
};

inline OTypeAutoFree * AsAutoFreeType(OType * type)
{
  while (auto * alias = dynamic_cast<OTypeAlias *>(type))
  {
    type = alias->ptype;
  }
  return dynamic_cast<OTypeAutoFree *>(type);
}

// Values

class OExpr;

struct SConstAddress
{
  OValSym *  symbol = nullptr;  // non-null: global storage symbol; null: absolute address
  uint64_t   address = 0;       // absolute address when symbol == nullptr
  int64_t    offset = 0;        // signed byte offset when symbol != nullptr

  bool IsNull() const { return !symbol && (0 == address); }
  void Reset() { symbol = nullptr; address = 0; offset = 0; }
  void MaskAbsoluteAddress();
  void AddByteOffset(int64_t abyte_offset);
  LlConst * CreateLlConst(LlType * ll_ptr_type) const;
};

class OValue
{
public:
  OType *       ptype = nullptr;
  LlConst *     ll_const = nullptr;

  virtual ~OValue() {};
  OValue(OType * atype)
  :
    ptype(atype)
  {
  }

  virtual LlConst * CreateLlConst() { return nullptr; }

  virtual LlConst * GetLlConst()
  {
    if (!ll_const)
    {
      ll_const = CreateLlConst();
    }
    return ll_const;
  }

  virtual bool CalculateConstant(OExpr * expr, bool emit_errors = true) { return false; }
  virtual bool CopyFrom(const OValue * src) { (void)src; return false; }
  virtual bool CanWriteDqmIfInline() const { return false; }
  virtual bool WriteDqmIfValue(ODqmIfWriter & writer);

  inline OType * ResolvedType() const
  {
    return (ptype ? ptype->ResolveAlias() : nullptr);
  }
};

class OValuePointer : public OValue
{
private:
  using        super = OValue;

public:
  SConstAddress const_addr;
  bool         has_string_literal = false;
  string       string_literal;
  OValuePointer * string_literal_source = nullptr;

  OValuePointer(OType * atype, uint64_t aaddress)
  :
    super(atype)
  {
    const_addr.address = aaddress;
  }

  LlConst *  CreateLlConst() override;
  bool       CalculateConstant(OExpr * expr, bool emit_errors = true) override;
  bool       CopyFrom(const OValue * src) override;
  bool       CanWriteDqmIfInline() const override { return !const_addr.symbol; }
  bool       WriteDqmIfValue(ODqmIfWriter & writer) override;

  const string * GetStringLiteral() const;
};

// Expression Base

class OExpr
{
public:
  OType *  ptype; // result type (of this node), defaults to int

  OExpr();

  virtual ~OExpr() = default;

  static void DeleteTree(OExpr * expr) { delete expr; }
  static void FoldTree(OExpr ** rexpr);
  static OExpr * FoldScalarExpr(OExpr * expr);
  static bool TryFoldScalarReplacement(OExpr * expr, OExpr ** rreplacement);

  LlValue * GenerateAggregateElement(OScope * scope, OType * target);
  virtual LlValue * Generate(OScope * scope)
  {
    throw logic_error(std::format("Unhandled OExpr::Generate for \"{}\"", typeid(this).name()));
  }

  // Arguments may create storage that is valid only until their consuming call
  // returns. Calls invoke this hook on both their normal and unwind paths.
  virtual bool NeedsCallCleanup() const { return false; }
  virtual void GenerateCallCleanup(OScope * scope) {}

  virtual bool IsStableStorageLValue() const { return false; }

  virtual void FoldChildren()
  {
  }

  virtual bool TryFoldSelf(OExpr ** rreplacement)
  {
    (void)rreplacement;
    return false;
  }

  virtual void CountParamUses(const OValSymConstExpr * cexpr, vector<uint32_t> & counts) const
  {
    (void)cexpr;
    (void)counts;
  }

  virtual OExpr * CloneSubstitute(SConstExprSubstCtx & ctx) const
  {
    (void)ctx;
    return nullptr;
  }

  virtual bool CanSerializeDqmIfExpr(const OValSymConstExpr * cexpr) const
  {
    (void)cexpr;
    return false;
  }

  virtual bool WriteDqmIfExpr(ODqmIfWriter & writer, const OValSymConstExpr * cexpr) const
  {
    (void)writer;
    (void)cexpr;
    return false;
  }

  virtual void CollectDqmIfDeps(const OValSymConstExpr * cexpr,
                                const function<void(OType *)> & on_type,
                                const function<void(OValSym *)> & on_sym) const
  {
    (void)cexpr;
    (void)on_type;
    (void)on_sym;
  }

  inline OType * ResolvedType() const
  {
    return (ptype ? ptype->ResolveAlias() : nullptr);
  }

  OTypeObject * GetExceptionObjectType() const;
};

// Value Symbols

enum EValSymKind
{
  VSK_CONST = 0,
  VSK_VARIABLE,
  VSK_PARAMETER,
  VSK_FUNCTION,
  VSK_PROPERTY,
  VSK_CONSTEXPR
};

enum EParamMode
{
  FPM_VALUE = 0,
  FPM_REF,
  FPM_REFIN,
  FPM_REFOUT,
  FPM_REFNIL
};

inline bool ParamModeIsRefLike(EParamMode amode)
{
  return (FPM_VALUE != amode);
}

class OValSym : public OSymbol
{
private:
  using        super = OSymbol;

public:
  EValSymKind  kind;
  OValSymFunc * owner_function = nullptr;
  bool         initialized = false;  // reading of uninitialized results to an error
  LlValue *    ll_value = nullptr;
  EParamMode   param_mode = FPM_VALUE;
  bool         is_ref_alias = false;
  bool         ref_nullable = false;
  uint32_t     field_offset = 0;
  uint32_t     ll_field_index = 0;
  bool         is_anonymous_union = false;
  bool         is_field = false;
  struct SValueReferences * references = nullptr;

  uint32_t     attr_align = 0;
  string       attr_section_name = "";
  bool         attr_is_external = false;
  string       attr_external_linkage_name = "";
  bool         attr_has_linkage_name = false;
  string       attr_linkage_name = "";
  bool         attr_is_used = false;
  string       owner_module_name = "";
  bool         attr_is_overload = false;
  bool         attr_is_override = false;
  bool         attr_is_virtual = false;
  bool         attr_is_abstract = false;
  bool         attr_is_final = false;
  bool         attr_is_volatile = false;
  bool         attr_no_read = false;
  bool         attr_no_write = false;
  bool         attr_is_inline = false;
  bool         attr_is_always_inline = false;
  bool         attr_is_noinline = false;
  OExpr *      field_init_expr = nullptr;
  EMemberVisibility member_visibility = MV_PUBLIC;

  OValSym(OScPosition & apos, const string aname, OType * atype, EValSymKind akind = VSK_VARIABLE)
  :
    super(aname, atype),  // Types usually don't have a "type" themselves, or are meta-types
    kind(akind)
  {
    scpos = apos;
  }

  virtual ~OValSym();
  virtual void ApplyAttributes(OAttr * attr, EAttrTarget atarget);
  virtual void GenGlobalDecl(bool apublic, OValue * ainitval = nullptr);
  void GenGlobalImportDecl();
  void PreserveUsedDefinition(LlValue * avalue);
  string GetLinkageName(bool apublic, const string & asymbol_name = "") const;
  bool GenerateFieldInitStore(OScope * scope, LlValue * ll_field_addr);
  virtual bool WriteDqmIfAttributes(ODqmIfWriter & writer, uint64_t aextra_flags = 0);
  virtual bool WriteDqmIfDecl(ODqmIfWriter & writer);

  inline bool IsRefLike() const
  {
    return (is_ref_alias || ParamModeIsRefLike(param_mode));
  }

  bool IsObjectType() const;
  bool HasGlobalStorage() const;

  inline bool IsRefNullable() const
  {
    return (IsRefLike() && (ref_nullable || (FPM_REFNIL == param_mode)));
  }

  inline bool IsRefWriteable() const
  {
    return (!IsRefLike() || (FPM_REFIN != param_mode)) && (!ptype || TK_VARARGS != ptype->ResolveAlias()->kind);
  }

  virtual OType * GetStorageType() const;
  virtual bool RequiresCleanup() const;
  virtual void GenerateCleanup(OScope * scope, LlValue * addr = nullptr);
};

struct OPropertyIndex
{
  string      name;
  OType *     ptype = nullptr;
  EParamMode  mode = FPM_VALUE;
};

enum EPropertyAccessorMismatch
{
  PAM_NONE,
  PAM_TYPE,
  PAM_SIGNATURE,
  PAM_MODE
};

enum EPropertyAccessorStatus
{
  PAS_OK = 0,
  PAS_NOT_FOUND,
  PAS_NOT_VISIBLE,
  PAS_IS_PROPERTY,
  PAS_INDEXED_REQUIRES_METHOD,
  PAS_TYPE_MISMATCH,
  PAS_MODE_MISMATCH,
  PAS_SIGNATURE_MISMATCH,
  PAS_AMBIGUOUS
};

class OValSymProperty : public OValSym
{
private:
  using super = OValSym;

public:
  vector<OPropertyIndex> indices;
  OValSym *              read_accessor = nullptr;
  OValSym *              write_accessor = nullptr;
  OCompoundType *        read_decl_type = nullptr;
  OCompoundType *        write_decl_type = nullptr;
  bool                   is_default = false;

  OValSymProperty(OScPosition & apos, const string & aname, OType * atype)
  :
    super(apos, aname, atype, VSK_PROPERTY)
  {
    initialized = true;
  }

  bool IsIndexed() const { return !indices.empty(); }
  bool SameType(OType * other_type) const
  {
    return ptype && other_type && (ptype->ResolveAlias() == other_type->ResolveAlias());
  }
  EPropertyAccessorMismatch MatchMethod(OValSymFunc * method, bool write) const;
  EPropertyAccessorStatus ResolveAccessor(OCompoundType * owner_type,
                                          const string & accessor_name,
                                          bool write,
                                          OValSym *& raccessor,
                                          OCompoundType *& rdecl_type,
                                          OTypeObject * context_owner = nullptr) const;
};

class OValSymConst : public OValSym
{
private:
  using        super = OValSym;

public:
  OValue *     pvalue;

  OValSymConst(OScPosition & apos, const string aname, OType * atype, OValue * avalue = nullptr)
  :
    super(apos, aname, atype, VSK_CONST)
  {
    initialized = true;
    if (avalue)
    {
      pvalue = avalue;
    }
    else
    {
      pvalue = atype->CreateValue();
    }
  }

  ~OValSymConst()
  {
    delete pvalue;
  }

  bool WriteDqmIfDecl(ODqmIfWriter & writer) override;
};
