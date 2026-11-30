/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    module_intf.h
 * authors: nvitya
 * created: 2026-05-04
 * brief:   DQ Module Interface Class
 */

#pragma once

#include <string>
#include "otype_compound.h"
#include <format>
#include <map>
#include <set>
#include <vector>
#include <ostream>
#include <filesystem>
#include "dqm_if.h"
#include "scf_base.h"
#include "symbols.h"

using namespace std;

class OValSymFunc;
class OValSymOverloadSet;
class OTypeFunc;
class OTypeEnum;
class OModulePath;

enum class EModuleArtifactEnsureError
{
  NONE,
  SOURCE_MISSING,
  REGEN_FAILED,
  ARTIFACT_MISSING
};

struct SModuleArtifactEnsureResult
{
  EModuleArtifactEnsureError  error = EModuleArtifactEnsureError::NONE;
  string                      reason;

  bool Ok() const { return EModuleArtifactEnsureError::NONE == error; }
};

class OModuleIntf : public OModuleBase
{
private:
  typedef OModuleBase  super;

  struct SDqmIfAttributes
  {
    uint64_t  flags = 0;
    uint32_t  align = 0;
    string    external_linkage_name;
    string    external_module_name;
    string    linkage_name;
    string    section_name;
  };

  bool ReadDqmIfRecords(ODqmIfReader & reader, bool ainterface_only);
  bool ReadEmbeddedModule(ODqmIfReader & reader);
  bool ReadFlattenedExportGroup(ODqmIfReader & reader, bool aall);
  bool AddFlattenedExport(ODqmIfReader & reader, const string & amodule_name,
                          const string & asymbol_name, EIntfDeclKind akind);
  bool ReadTypeSpec(ODqmIfReader & reader, OType *& rtype);
  bool ReadTypeSpecInner(ODqmIfReader & reader, OType *& rtype, TDqmIfRecId aend_recid);
  bool ReadFunctionRefTypeSpec(ODqmIfReader & reader, bool aobject_ref, OType *& rtype);
  bool ReadTypeDecl(ODqmIfReader & reader);
  bool ReadEnumDecl(ODqmIfReader & reader);
  bool ReadConstDecl(ODqmIfReader & reader, bool adefine = false);
  bool ReadConstExprDecl(ODqmIfReader & reader);
  bool ReadDqmIfExpr(ODqmIfReader & reader, const OValSymConstExpr * cexpr, OExpr *& rexpr);
  bool ReadVarDecl(ODqmIfReader & reader);
  bool ReadFunctionDecl(ODqmIfReader & reader, OCompoundType * aowner_type, bool amethod);
  bool ReadFunctionParam(ODqmIfReader & reader, OTypeFunc * asigtype);
  bool ReadCompoundDecl(ODqmIfReader & reader, ETypeKind akind);
  bool ReadFieldDecl(ODqmIfReader & reader, OCompoundType * aowner_type);
  bool ReadPropertyDecl(ODqmIfReader & reader, OTypeObject * aowner_type);
  bool ReadAttributes(ODqmIfReader & reader, SDqmIfAttributes & rattrs);
  bool ReadInlineValue(ODqmIfReader & reader, OType * atype, OValue *& rvalue);
  bool ApplyDqmIfAttributes(OValSym * avalsym, const SDqmIfAttributes & attrs);
  bool AddLoadedFunction(OValSymFunc * afunc, bool aoverload, OCompoundType * aowner_type);
  OType * ResolveDqmIfTypeName(const string & atype_name);
  OType * ResolveDqmIfQualifiedType(const string & amodule_name, const string & atype_name);
  OValSym * ResolveDqmIfQualifiedValSym(const string & amodule_name, const string & avalsym_name);
  string FormatUnresolvedDqmIfTypeError(const string & atype_name) const;
  void ClearDqmIfMetadata();
  bool ReadDqmIfHeaderMetadata(ODqmIfReader & reader, bool abegin_current = false);
  bool ReadDqmIfSourceDependency(ODqmIfReader & reader, TDqmIfRecId begin_recid, TDqmIfRecId end_recid,
                                 vector<SSourceDependency> & rdeps);
  bool MetadataMatchesSourceSet(const vector<SSourceDependency> & sources,
                                const vector<pair<string, string>> & mod_sources,
                                bool require_non_empty, string & rreason) const;
  string DqmIfTargetArch() const;
  string DqmIfTargetRtl() const;
  string DqmIfBuildOptions(const vector<SSourceDependency> & sources) const;
  bool WriteDqmIfSourceMetadata(ODqmIfWriter & writer, const vector<SSourceDependency> & source_dependencies,
                                const vector<pair<string, string>> & module_sources,
                                const vector<SSourceDependency> & impl_source_dependencies,
                                const vector<pair<string, string>> & impl_module_sources,
                                const string & object_filename);
  bool WriteInterfaceRecords(ODqmIfWriter & writer, const vector<SSourceDependency> & source_dependencies,
                             const string & object_filename);
  bool ReadModuleInitDecl(ODqmIfReader & reader);
  bool RunModuleChildCompile(const vector<string> & args, const string & stale_reason, string & rreason);
  vector<OModuleIntf *> reexport_modules;
  OModuleIntf * embedded_owner = nullptr;
  map<string, set<pair<EIntfDeclKind, string>>> embedded_group_symbols;

  void WriteTypeDump(ostream & out, OType * atype, const string & indent);
  void WriteValSymDump(ostream & out, OValSym * avsym, const string & indent);
  void WriteFunctionDump(ostream & out, OValSymFunc * afunc, const string & indent);
  void WriteOverloadSetDump(ostream & out, OValSymOverloadSet * aovset, const string & indent);
  void WriteCompoundDump(ostream & out, OCompoundType * atype, const string & indent);

public:
  map<string, OValSymConst *> exported_defines;
  vector<SSourceDependency> source_dependencies;
  vector<pair<string, string>> module_sources;
  vector<SSourceDependency> impl_source_dependencies;
  vector<pair<string, string>> impl_module_sources;
  int64_t  object_filesize = 0;
  int64_t  object_filetime = 0;
  string   target_arch;
  string   target_rtl;
  string   build_options;
  string   interface_filename;
  vector<string> link_dependencies;
  vector<string> dependency_module_init_linkage_names;
  string module_init_linkage_name;
  string last_interface_error;
  OValSymFunc * module_init_func = nullptr;

  bool     has_object_filesize = false;
  bool     has_object_filetime = false;
  bool     has_target_arch = false;
  bool     has_target_rtl = false;
  bool     has_build_options = false;
  bool     partial_interface = false;

  OModuleIntf(OScope * aparent, const string aname)
  :
    super(aparent, aname)
  {
  }

  virtual ~OModuleIntf();

  OIntfDecl * AddPublicType(OType * atype);
  OIntfDecl * AddPublicValSym(OValSym * avalsym);
  static string LinkerSymbolNameForModule(const string & module_name, const string & symbol_name);

  bool WriteInterface(const string & filename, const vector<SSourceDependency> & source_dependencies,
                      const string & object_filename = "");
  bool ReadInterface(const string & filename);
  bool ReadInterface(const string & filename, bool alock, bool aquiet = false, bool ainterface_only = false);
  bool ReadMetadata(const string & filename, string & rerror, bool alock = true);
  bool MetadataMatchesCurrentBuild(string & rreason) const;
  bool MetadataMatchesSources(string & rreason) const;
  bool InterfaceArtifactIsFresh(const filesystem::path & interface_path, string & rreason, bool alock = true);
  bool ObjectArtifactIsFresh(const filesystem::path & object_path, const filesystem::path & interface_path,
                             string & rreason, bool alock = true);
  bool IsInModuleUseStack(const string & module_path) const;
  string FormatModuleCycle(const string & module_path) const;
  SModuleArtifactEnsureResult EnsureFreshInterfaceArtifact(const OModulePath & module_path);
  SModuleArtifactEnsureResult EnsureFreshCompiledArtifact(const OModulePath & module_path);
  vector<string> ChildCompileArgs(const filesystem::path & source_path, const filesystem::path & artifact_path,
                                  const string & module_path, const filesystem::path & module_root_dir) const;
  vector<string> ChildInterfaceArgs(const filesystem::path & source_path,
                                    const filesystem::path & interface_artifact_path,
                                    const string & module_path,
                                    const filesystem::path & module_root_dir) const;
  void WriteDump(ostream & out);
};

bool DumpModuleInterface(const string & filename);
