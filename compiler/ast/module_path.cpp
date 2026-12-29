/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    module_path.cpp
 * authors: nvitya
 * created: 2026-05-10
 * brief:   DQ module path resolution
 */

#include "module_path.h"

#include <format>
#include <set>
#include <unordered_map>

#include "comp_options.h"
#include "dq_utils.h"
#include "strparse.h"
#include "source_overlay.h"

using namespace std;

void OModulePath::Clear()
{
  source_text.clear();
  namespace_name.clear();
  kind = EKind::PACKAGE;

  root_dir.clear();
  package_name.clear();
  local_path.clear();
  module_id.clear();
  source_path.clear();
  missing_direct_source.clear();
  artifact_path.clear();
  interface_artifact_path.clear();
}

filesystem::path OModulePath::SourceIdentity(const filesystem::path & path)
{
  static unordered_map<string, filesystem::path> cache;
  filesystem::path norm = AbsNormPath(path);
  string key = norm.string();
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;

  filesystem::path result;
#if !defined(_WIN32)
  filesystem::path parent = norm.parent_path();
  if (!parent.empty() && parent != norm)
  {
    filesystem::path candidate = SourceIdentity(parent) / norm.filename();
    error_code ec;
    (void)filesystem::read_symlink(candidate, ec);
    result = ec ? candidate : SourcePathIdentity(candidate);
  }
  else
#endif
  {
    result = SourcePathIdentity(norm);
  }
  cache.emplace(std::move(key), result);
  return result;
}

bool OModulePath::IsDirectory(const filesystem::path & path)
{
  static unordered_map<string, bool> cache;
  string key = AbsNormPath(path).string();
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  error_code ec;
  bool result = filesystem::is_directory(key, ec) && !ec;
  cache.emplace(std::move(key), result);
  return result;
}

filesystem::path OModulePath::SourcePathForLocal(const filesystem::path & root_dir, const string & local_path)
{
  filesystem::path result = root_dir / local_path;
  result += ".dq";
  return result.lexically_normal();
}

filesystem::path OModulePath::BuildRootDir()
{
  if (!g_opt.build_root_dir.empty())
  {
    return SourceIdentity(g_opt.build_root_dir);
  }
  return SourceIdentity(filesystem::current_path());
}

filesystem::path OModulePath::BuildTagDir()
{
  filesystem::path result = BuildRootDir() / ".dqbuild";
  result /= (g_opt.build_tag.empty() ? "default" : g_opt.build_tag);
  return result.lexically_normal();
}

filesystem::path OModulePath::PackageBuildRootDir()
{
  if (!g_opt.package_build_root_dir.empty())
  {
    return AbsNormPath(g_opt.package_build_root_dir);
  }
  return BuildRootDir();
}

filesystem::path OModulePath::PackageBuildTagDir()
{
  filesystem::path result = PackageBuildRootDir() / ".dqbuild";
  result /= (g_opt.build_tag.empty() ? "default" : g_opt.build_tag);
  return result.lexically_normal();
}

bool OModulePath::IsPackageRoot(const string & package_name, const filesystem::path & root_dir)
{
  if (package_name.empty()) return false;
  filesystem::path selected_root;
  return ResolvePackageRoot(package_name, g_opt.packages, selected_root)
      && SourceIdentity(selected_root) == SourceIdentity(root_dir);
}

bool OModulePath::Contains(const filesystem::path & root, const filesystem::path & path)
{
  auto item = path.begin();
  for (const auto & component : root)
  {
    if (component.empty()) continue; // Trailing separator in a mapping such as project:.
    if (item == path.end() || *item != component) return false;
    ++item;
  }
  return true;
}

bool OModulePath::ConfigurePackages(string & error)
{
  auto & packages = g_opt.packages;
  auto & roots = packages.roots;
  roots.clear();
  auto add = [&](const string & name, const filesystem::path & root)
  {
    for (const auto & [other, dir] : roots)
    {
      if (Contains(dir, root) || Contains(root, dir))
      {
        error = format("Package roots overlap: {} ({}) and {} ({})",
                       other, dir.string(), name, root.string());
        return false;
      }
    }
    roots.emplace(name, root);
    return true;
  };

  // Select each name once, in lookup priority order, before checking ownership.
  for (const auto & mapping : packages.mappings)
  {
    if (!add(mapping.name, SourceIdentity(mapping.directory))) return false;
  }
  // Child compilers inherit search paths, including the compiler defaults.
  set<string> scanned;
  for (auto it = packages.paths.rbegin(); it != packages.paths.rend(); ++it)
  {
    if (!scanned.insert(*it).second) continue;
    error_code ec;
    filesystem::directory_iterator entry(*it, ec), end;
    for (; !ec && entry != end; entry.increment(ec))
    {
      string name = entry->path().filename().string();
      if (name == "project" || roots.contains(name)) continue;
      TStrParseObj parser(name.data(), name.size());
      string identifier;
      if (!parser.ReadIdentifier(identifier) || parser.readptr != parser.bufend) continue;
      if (IsDirectory(entry->path()) && !add(name, SourceIdentity(entry->path()))) return false;
    }
  }

  // Workers may be editing a dependency. Anchor discovery at the project main.
  const auto & input = g_opt.project_main_filename.empty() ? g_opt.input_filename : g_opt.project_main_filename;
  auto main = SourceIdentity(input);
  string owner;
  filesystem::path root;
  if (!FindPackage(main, owner, root))
  {
    if (roots.contains("project") || !g_opt.module_name.empty())
    {
      error = format("Source {} is outside all configured packages", main.string());
      return false;
    }
    root = main.parent_path();
    if (!add("project", root)) return false;
    packages.mappings.push_back({"project", root.string()});
  }
  return true;
}

bool OModulePath::FindPackage(const filesystem::path & source, string & rpackage,
                              filesystem::path & rroot)
{
  auto identity = SourceIdentity(source);
  for (const auto & [name, root] : g_opt.packages.roots)
  {
    if (!Contains(root, identity)) continue;
    rpackage = name;
    rroot = root;
    return true;
  }
  return false;
}

bool OModulePath::ResolvePackageRoot(const string & package_name, const OPackageOptions & packages,
                                     filesystem::path & rroot_dir)
{
  if (!packages.roots.empty())
  {
    auto it = packages.roots.find(package_name);
    if (it == packages.roots.end()) return false;
    rroot_dir = it->second;
    return true;
  }

  // During project evaluation only declarations encountered so far are visible.
  for (auto it = packages.mappings.rbegin(); it != packages.mappings.rend(); ++it)
  {
    if (it->name != package_name) continue;
    if (!IsDirectory(it->directory)) return false;
    rroot_dir = SourceIdentity(it->directory);
    return true;
  }
  for (auto it = packages.paths.rbegin(); it != packages.paths.rend(); ++it)
  {
    if (!IsDirectory(*it)) continue;
    filesystem::path candidate = AbsNormPath(filesystem::path(*it) / package_name);
    if (IsDirectory(candidate))
    {
      rroot_dir = SourceIdentity(candidate);
      return true;
    }
  }
  return false;
}

filesystem::path OModulePath::BuildArtifactPathForModule(const string & package_name, const string & local_path,
                                                         const filesystem::path & root_dir, bool interface_only)
{
  bool is_package = package_name != "project";
  filesystem::path result = (is_package ? PackageBuildTagDir() : BuildTagDir());
  if (is_package)
  {
    result /= "pkg";
    result /= package_name;
  }
  else
  {
    filesystem::path source = SourcePathForLocal(root_dir, local_path);
    filesystem::path relative = source.lexically_relative(BuildRootDir());
    if (relative.empty() || *relative.begin() == "..")
    {
      result /= "external";
      relative = source.relative_path();
      if (source.has_root_name())
      {
        string drive = source.root_name().string();
        for (char & ch : drive)
        {
          if (ch == ':' || ch == '/' || ch == '\\') ch = '_';
        }
        result /= drive;
      }
    }
    else
    {
      result /= "local";
    }
    result /= relative;
    result.replace_extension(interface_only ? ".dqm_if" : ".o");
    return result.lexically_normal();
  }

  result /= local_path;

  result += (interface_only ? ".dqm_if" : ".o");
  return result.lexically_normal();
}

string OModulePath::ModuleIdFromPackageLocal(const string & package_name, const string & local_path)
{
  if (local_path == package_name)
  {
    return package_name;
  }
  return package_name + "/" + local_path;
}

bool OModulePath::IsRtlPackageSubmodule(const string & module_id, const filesystem::path & root_dir)
{
  if (!module_id.starts_with("rtl/"))
  {
    return false;
  }
  return IsPackageRoot("rtl", root_dir);
}

bool OModulePath::SuppressesImplicitSys(const string & module_id, const filesystem::path & root_dir)
{
  if (module_id.starts_with("libc/"))
  {
    return IsPackageRoot("libc", root_dir);
  }
  return IsRtlPackageSubmodule(module_id, root_dir);
}

bool OModulePath::InitCurrent(const filesystem::path & asource_path, string & rerror)
{
  Clear();
  rerror.clear();
  if (!FindPackage(asource_path, package_name, root_dir))
  {
    rerror = format("Source {} is outside all configured packages", asource_path.string());
    return false;
  }
  SetSource(asource_path);
  namespace_name = source_path.stem().string();
  return true;
}

void OModulePath::SetSource(const filesystem::path & source)
{
  source_path = SourceIdentity(source);
  local_path = source_path.lexically_relative(root_dir).replace_extension().generic_string();
  module_id = ModuleIdFromPackageLocal(package_name, local_path);

  artifact_path = BuildArtifactPathForModule(package_name, local_path, root_dir, false);
  interface_artifact_path = BuildArtifactPathForModule(package_name, local_path, root_dir, true);
}

bool OModulePath::ParseUsePath(const string & apath_text, string & rerror)
{
  Clear();
  rerror.clear();
  source_text = apath_text;

  if (apath_text.starts_with("./") || apath_text.starts_with("../"))
  {
    kind = EKind::LOCAL_RELATIVE;
  }
  else if (apath_text.starts_with("^/"))
  {
    kind = EKind::ROOT_RELATIVE;
  }

  // Expanded paths must obey the same grammar as paths written in source.
  TStrParseObj parser(source_text.data(), source_text.size());
  if (!parser.CheckSymbol("^/") && !parser.CheckSymbol("./"))
  {
    while (parser.CheckSymbol("../")) {}
  }
  string component;
  do
  {
    if (!parser.ReadIdentifier(component))
    {
      rerror = apath_text;
      return false;
    }
  } while (parser.CheckSymbol("/"));
  if (parser.readptr != parser.bufend)
  {
    rerror = apath_text;
    return false;
  }
  namespace_name = component;
  return true;
}

bool OModulePath::ResolvePackageModule(const string & id, string & error)
{
  size_t slash = id.find('/');
  package_name = id.substr(0, slash);
  if (!ResolvePackageRoot(package_name, g_opt.packages, root_dir))
  {
    error = package_name;
    return false;
  }
  string local = slash == string::npos ? package_name : id.substr(slash + 1);
  SetSource(SourcePathForLocal(root_dir, local));
  return true;
}

bool OModulePath::ResolveCanonical(const string & id)
{
  string error;
  return ResolvePackageModule(id, error) && module_id == id && Contains(root_dir, source_path);
}

bool OModulePath::ResolveFrom(const OModulePath & current, string & rerror)
{
  rerror.clear();
  if (kind == EKind::PACKAGE)
  {
    if (!ResolvePackageModule(source_text, rerror)) return false;
  }
  else
  {
    package_name = current.package_name;
    root_dir = current.root_dir;
    auto target = kind == EKind::ROOT_RELATIVE ? root_dir / source_text.substr(2)
                                               : current.source_path.parent_path() / source_text;
    target += ".dq";
    SetSource(target);
  }

  // Bare package names already select the package's root module.
  if (source_text.contains('/') && !g_source_overlay.Exists(source_path))
  {
    auto nested = source_path.parent_path() / source_path.stem() / source_path.filename();
    if (g_source_overlay.Exists(nested))
    {
      missing_direct_source = source_path;
      SetSource(nested);
    }
  }

  if (Contains(root_dir, source_path)) return true;
  rerror = format("Import {} leaves package {} ({})", source_text, package_name, root_dir.string());
  return false;
}
