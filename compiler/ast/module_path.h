/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    module_path.h
 * authors: nvitya
 * created: 2026-05-10
 * brief:   DQ module path resolution
 */

#pragma once

#include <filesystem>
#include <string>

using namespace std;

class OPackageOptions;

class OModulePath
{
public:
  enum class EKind
  {
    LOCAL_RELATIVE,
    ROOT_RELATIVE,
    PACKAGE
  };

public:
  string            source_text;
  string            namespace_name;
  EKind             kind = EKind::PACKAGE;

  filesystem::path  root_dir;
  string            package_name;
  string            local_path;
  string            module_id;
  filesystem::path  source_path;
  filesystem::path  missing_direct_source;
  filesystem::path  artifact_path;
  filesystem::path  interface_artifact_path;

public:
  void Clear();

  bool InitCurrent(const filesystem::path & asource_path, string & rerror);
  bool ParseUsePath(const string & apath_text, string & rerror);
  bool ResolveFrom(const OModulePath & current, string & rerror);
  bool ResolveCanonical(const string & id);

  static bool IsRtlPackageSubmodule(const string & module_id, const filesystem::path & root_dir);
  static bool SuppressesImplicitSys(const string & module_id, const filesystem::path & root_dir);
  static bool ResolvePackageRoot(const string & package_name, const OPackageOptions & packages,
                                 filesystem::path & rroot_dir);
  static bool ConfigurePackages(string & error);
  static bool FindPackage(const filesystem::path & source, string & rpackage, filesystem::path & rroot);
  static filesystem::path BuildRootDir();
  static filesystem::path BuildTagDir();
  static filesystem::path PackageBuildRootDir();
  static filesystem::path PackageBuildTagDir();

private:
  void SetSource(const filesystem::path & source);
  bool ResolvePackageModule(const string & id, string & error);
  static filesystem::path SourceIdentity(const filesystem::path & path);
  static bool IsDirectory(const filesystem::path & path);
  static filesystem::path SourcePathForLocal(const filesystem::path & root_dir, const string & local_path);
  static filesystem::path BuildArtifactPathForModule(const string & package_name, const string & local_path,
                                                     const filesystem::path & root_dir, bool interface_only);
  static bool IsPackageRoot(const string & package_name, const filesystem::path & root_dir);
  static string ModuleIdFromPackageLocal(const string & package_name, const string & local_path);
  static bool Contains(const filesystem::path & root, const filesystem::path & path);
};
