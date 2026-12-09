/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    otype_compound.h
 * authors: nvitya
 * created: 2026-05-22
 * brief:   object type and value symbol helpers
 */

#pragma once

#include "symbols.h"

class OValSymFunc;
class OStructLit;
class OTypeObject;

struct SStructInitField
{
  OValSym * field = nullptr;
  vector<unsigned> ll_path;
};

struct OStructConstField
{
  OValSym * field = nullptr;
  vector<unsigned> ll_path;
  OValue * value = nullptr;
};

class OValueStruct : public OValue
{
private:
  using super = OValue;

public:
  vector<OStructConstField> fields;

  OValueStruct(OCompoundType * atype);
  ~OValueStruct() override;
  LlConst * CreateLlConst() override;
  bool CalculateConstant(OExpr * expr, bool emit_errors = true) override;
  bool CopyFrom(const OValue * src) override;
  bool CanWriteDqmIfInline() const override;
  bool WriteDqmIfValue(ODqmIfWriter & writer) override;
};

class OCompoundType : public OType
{
private:
  using        super = OType;

public:
  OScope       member_scope;
  vector<OValSym *>  member_order;  // declaration order for LLVM struct layout
  vector<OValSymProperty *> properties;
  OCompoundType * base_type = nullptr;
  bool         is_packed = false;
  bool         is_polymorphic = false;
  uint32_t     vtable_field_index = 0;
  bool         layout_ready = false;
  bool         layout_busy = false;
  bool         manual_ll_layout = false;

  OCompoundType(const string name, OScope * aparent_scope, ETypeKind akind = TK_STRUCT)
  :
    super(name, akind),
    member_scope(aparent_scope, name)
  {
  }

  inline OScope * Members() { return &member_scope; }

  void AddMember(OValSym * amember);
  void AddProperty(OValSymProperty * aproperty);
  OValSymProperty * FindDefaultProperty(OCompoundType ** rdecl_type = nullptr) const;
  int  FindMemberIndex(const string & aname) const;
  virtual OValSym * FindMemberSymbol(const string & aname, OCompoundType ** rdecl_type = nullptr) const;
  virtual int FindFieldIndex(const string & aname, OCompoundType ** rdecl_type = nullptr) const;
  virtual bool IsObject() const { return false; }
  bool IsUnion() const { return TK_UNION == kind; }
  virtual bool IsSameOrDerivedFrom(OCompoundType * abase) const;
  bool ContainsManagedStorage() const override;

  void        EnsureLayout() override;
  LlType *    CreateLlType() override;
  LlDiType *  CreateDiType() override;
  OValue *    CreateValue() override;
  bool        WriteDqmIfDecl(ODqmIfWriter & writer) override;
  int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert) override;

  void CollectInitFields(const vector<unsigned> & prefix, vector<SStructInitField> & result);
  int  AnalyzeLiteral(OStructLit * literal, uint32_t aflags, bool do_convert);
  bool IsAccessorVisible(OValSym * accessor, OTypeObject * context_owner) const;
};


class OTypeObject : public OCompoundType
{
private:
  using  super = OCompoundType;

public:
  OTypeObject * GetBaseObject() const { return static_cast<OTypeObject *>(base_type); }

  bool          is_abstract = false;
  LlValue *     ll_vtable = nullptr;
  llvm::GlobalVariable * ll_typeinfo = nullptr;
  vector<OValSymFunc *> virtual_methods;
  vector<OValSymFunc *> constructors;
  OValSymFunc * destructor = nullptr;

  OTypeObject(const string name, OScope * aparent_scope)
  :
    super(name, aparent_scope, TK_OBJECT)
  {
    member_scope.vs_lookup_parent = false;
    member_scope.suppress_child_shadowing_warnings = true;
  }

  bool IsObject() const override { return true; }
  OValSym * CreateValSym(OScPosition & apos, const string aname) override;
  bool IsSameOrDerivedFrom(OCompoundType * abase) const override;
  bool HasTrivialDefaultConstructor() const;
  OValSymFunc * FindSpecialMethod(EObjectSpecFuncKind akind, size_t auser_arg_count = size_t(-1)) const;
  OValSymFunc * FindConstructorForArgs(const vector<OExpr *> & aargs, bool * rambiguous = nullptr, OExpr ** rejected_pack = nullptr) const;
  OValSymFunc * FindConstructorMatchingSignature(OValSymFunc * acontract_ctor) const;
  bool SupportsConstructorContractFrom(OTypeObject * abase) const;
  vector<OValSymFunc *> ConstructorContractSlots() const;
  int FindConstructorContractSlot(OValSymFunc * acontract_ctor) const;
  OValSymFunc * FindVirtualBaseMethod(OValSymFunc * afunc, OCompoundType ** rdecl_type = nullptr) const;
  int FindVirtualSlot(OValSymFunc * afunc) const;
  void UpdateObjectInheritanceFlags();
  void GenVTableGlobal(bool apublic);
  void GenerateVTableStore(LlValue * ll_object_addr);
  static void GenerateConstructorCall(OScope * scope, LlValue * ll_self, OValSymFunc * ctor_func,
                                      LlFuncType * ll_calltype, LlValue * ll_callee,
                                      const vector<OExpr *> & ctor_args);
  void GenerateDestructorCall(OScope * scope, LlValue * ll_object_addr, bool virtual_dispatch) const;
  void GenerateFieldInitializers(OScope * scope, LlValue * ll_object_addr);
  void GenerateFieldDestructors(OScope * scope, LlValue * ll_object_addr);
  void GenerateEmbeddedArrayUnwind(OScope * scope, LlValue * ll_object_addr);
  LlValue * GenerateInstanceOf(OScope * scope, OTypeObject * src_obj, LlValue * ll_src);
  LlValue * GenerateDynamicCast(OScope * scope, OTypeObject * src_obj, LlValue * ll_src);

  LlValue *   GenerateConversion(OScope * scope, OExpr * src) override;
  int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert) override;
};

class OTypeObjectTypeRef : public OType
{
private:
  using super = OType;

public:
  OTypeObject * object_type = nullptr;

  OTypeObjectTypeRef(OTypeObject * aobject_type)
  :
    super("type of " + (aobject_type ? aobject_type->name : string("?")), TK_OBJECT_TYPE),
    object_type(aobject_type)
  {
    bytesize = TARGET_PTRSIZE;
    alignsize = TARGET_PTRSIZE;
  }

  LlType * CreateLlType() override;
  LlDiType * CreateDiType() override;
  OValue * CreateValue() override;
  LlValue * GenerateConversion(OScope * scope, OExpr * src) override;
  int AnalyzeConversion(OExpr ** rexpr, uint32_t aflags, bool convert) override;
  bool WriteDqmIfTypeSpec(ODqmIfWriter & writer) override;
};

class OVsObject : public OValSym
{
private:
  using  super = OValSym;

public:
  EObjectStorageKind object_storage = OSK_OBJECT_REF;
  vector<OExpr *>    object_ctor_args;
  bool               object_ctor_call_at_decl = false;
  LlValue *          ll_alive_flag = nullptr;

  OVsObject(OScPosition & apos, const string aname, OType * atype,
            EValSymKind akind = VSK_VARIABLE, EObjectStorageKind astorage = OSK_OBJECT_REF)
  :
    super(apos, aname, atype, akind),
    object_storage(astorage)
  {
  }

  ~OVsObject() override;

  EObjectStorageKind ObjectStorage() const { return object_storage; }
  void SetObjectStorage(EObjectStorageKind astorage) { object_storage = astorage; }
  bool IsObjectReference() const { return (OSK_OBJECT_REF == object_storage); }
  bool IsFixedObjectStorage() const { return (OSK_OBJECT_FIXED == object_storage); }
  bool ObjectCtorCallAtDecl() const { return object_ctor_call_at_decl; }
  void SetObjectCtorCallAtDecl(bool acall) { object_ctor_call_at_decl = acall; }
  vector<OExpr *> & ObjectCtorArgs() { return object_ctor_args; }
  const vector<OExpr *> & ObjectCtorArgs() const { return object_ctor_args; }
  void SetObjectCtorArgs(vector<OExpr *> aargs);
  void ConfigureFixedStorage(vector<OExpr *> aargs, bool actor_call_at_decl);
  OType * GetStorageType() const override;
  bool RequiresCleanup() const override;
  void GenerateCleanup(OScope * scope, LlValue * addr = nullptr) override;

  OTypeArray * EmbeddedArrayType() const;
  OTypeObject * ObjectType() const;
  OValSymFunc * FindConstructor() const;
  OValSymFunc * FindDestructor() const;
  void GenerateConstructorCall(OScope * scope, LlValue * ll_object_addr) const;
  void GenerateDestructorCall(OScope * scope, LlValue * ll_object_addr, LlValue * alive = nullptr) const;
  LlValue * CreateArrayLiveness() const;
  void MarkArrayConstructed(OScope * scope, LlValue * index = nullptr) const;
};
