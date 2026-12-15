/*
 * Copyright (c) 2026 Viktor Nagy
 * This file is part of the DQ-Compiler project at https://github.com/nvitya/dq-comp
 *
 * SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt for the full license text.
 * ---------------------------------------------------------------------------------
 * file:    dqc.cpp
 * authors: nvitya
 * created: 2026-01-31
 * brief:   DQ Compiler Object global instance
 */

#include <print>
#include <format>
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <filesystem>
#include <system_error>

#include "ll_defs.h"
#include "named_scopes.h"
#include "scope_builtins.h"
#include "scope_defines.h"

#include "dqc.h"
#include "comp_config.h"
#include "dq_module.h"
#include "version.h"
#include "artifact_lock.h"
#include "module_path.h"
#include "otype_func.h"
#include "processrunner.h"

ODqCompiler *  g_compiler = nullptr;

ODqCompiler::ODqCompiler()
{
}

ODqCompiler::~ODqCompiler()
{
}

string ODqCompiler::ModuleStackNameFromInput() const
{
  filesystem::path p(base_name);
  return p.filename().string();
}

bool ODqCompiler::ResolveModuleForMainSource(const string & module_name,
                                             OModulePath & rpath, string & rerror) const
{
  OModulePath current_module;
  if (!current_module.InitCurrent(in_filename, rerror))
  {
    return false;
  }

  if (!rpath.ParseUsePath(module_name, rerror))
  {
    return false;
  }

  return rpath.ResolveFrom(current_module, rerror);
}

void ODqCompiler::PrintModuleArtifactError(const OModulePath & module_path,
                                           const SModuleArtifactEnsureResult & result) const
{
  if (EModuleArtifactEnsureError::SOURCE_MISSING == result.error)
  {
    print("Module \"{}\" source file \"{}\" was not found\n",
          module_path.module_id, module_path.source_path.string());
    return;
  }

  if (EModuleArtifactEnsureError::ARTIFACT_MISSING == result.error)
  {
    print("Module \"{}\" requires missing compiled artifact \"{}\"\n",
          module_path.module_id, module_path.artifact_path.string());
    return;
  }

  print("Can not regenerate module \"{}\" from \"{}\": {}\n",
        module_path.module_id, module_path.source_path.string(), result.reason);
}

bool ODqCompiler::EnsureCompiledModuleArtifact(const OModulePath & module_path)
{
  OModuleIntf artifact_intf(g_builtins, module_path.module_id);
  SModuleArtifactEnsureResult result = artifact_intf.EnsureFreshCompiledArtifact(module_path);
  if (!result.Ok())
  {
    PrintModuleArtifactError(module_path, result);
    if (!fatal_error)
    {
      ++errorcnt;
      fatal_error = true;
    }
    return false;
  }

  return true;
}

bool ODqCompiler::AddImplicitUse(const string & module_name, const string & namespace_name,
                                 OScope * merge_scope, bool is_private,
                                 EModuleUseMergeMode merge_mode)
{
  if (fatal_error)
  {
    return false;
  }

  OModulePath module_path;
  string path_error;
  if (!ResolveModuleForMainSource(module_name, module_path, path_error))
  {
    print("Can not resolve implicit module {}: {}\n", module_name, path_error);
    return false;
  }

  if (g_module && module_path.module_id == g_module->name)
  {
    g_namespaces[namespace_name] = g_module->scope_pub;
    return true;
  }

  OModuleIntf artifact_intf(g_builtins, module_path.module_id);
  bool in_module_stack = artifact_intf.IsInModuleUseStack(module_path.module_id);
  if (g_opt.ifgen || g_opt.langserver_worker || in_module_stack)
  {
    SModuleArtifactEnsureResult result = artifact_intf.EnsureFreshInterfaceArtifact(module_path);
    if (!result.Ok())
    {
      PrintModuleArtifactError(module_path, result);
      ++errorcnt;
      fatal_error = true;
      return false;
    }

    string interface_load_path = module_path.interface_artifact_path.string();
    if (!g_module->UseCompiledModule(module_path.module_id, namespace_name,
                                     interface_load_path,
                                     module_path.artifact_path.string(), merge_scope,
                                     is_private, merge_mode, vector<string>(), false))
    {
      print("Can not load implicit module interface from \"{}\"\n", interface_load_path);
      return false;
    }
    return true;
  }

  if (!EnsureCompiledModuleArtifact(module_path))
  {
    return false;
  }

  if (!g_module->UseCompiledModule(module_path.module_id, namespace_name,
                                   module_path.interface_artifact_path.string(),
                                   module_path.artifact_path.string(), merge_scope,
                                   is_private, merge_mode, vector<string>(), false))
  {
    print("Can not load implicit module interface from \"{}\"\n",
          module_path.interface_artifact_path.string());
    return false;
  }

  return true;
}

string ODqCompiler::HostedRtlModuleName() const
{
  if (g_opt.target.IsBare()) return "rtl/rtl_bare";
  if (g_opt.target.IsWindows()) return "rtl/rtl_windows";
  if (g_opt.target.IsWasi()) return "rtl/rtl_wasi";
  return "rtl/rtl_linux";
}

string ODqCompiler::DefaultLinkDriver(string & rerror) const
{
  const char * env_driver = getenv("DQ_LINKER_DRIVER");
  if (env_driver && env_driver[0])
  {
    return env_driver;
  }

#if !defined(_WIN32)
  if (g_opt.target.IsWindows())
  {
    const char * mingw_root = getenv("DQ_MINGW_ROOT");
    if (mingw_root && mingw_root[0])
    {
      filesystem::path driver = filesystem::path(mingw_root) / "bin" / "x86_64-w64-mingw32-clang++";
      error_code ec;
      if (filesystem::is_regular_file(driver, ec) && !ec)
      {
        return driver.string();
      }
      rerror = format("DQ_MINGW_ROOT has no Windows cross-link driver: \"{}\"", driver.string());
      return "";
    }
    if (!g_opt.compiler_executable_dir.empty())
    {
      filesystem::path root_dir = filesystem::path(g_opt.compiler_executable_dir).parent_path();
      for (const filesystem::path & toolchain : {
          root_dir / "toolchain" / "llvm-mingw", root_dir / "llvm-mingw",
          root_dir / "sysroots" / "llvm-mingw-x86_64"})
      {
        filesystem::path driver = toolchain / "bin" / "x86_64-w64-mingw32-clang++";
        error_code ec;
        if (filesystem::is_regular_file(driver, ec) && !ec)
        {
          return driver.string();
        }
      }
    }
    return "x86_64-w64-mingw32-clang++";
  }
#else
  // The bundled Windows-hosted driver also handles non-Windows targets.
  {
    if (!g_opt.compiler_executable_dir.empty())
    {
      filesystem::path bin_dir = g_opt.compiler_executable_dir;
      filesystem::path root_dir = (bin_dir / "..").lexically_normal();

      vector<filesystem::path> candidates = {
        root_dir / "toolchain" / "llvm-mingw" / "bin" / "clang++.exe",
        root_dir / "toolchain" / "bin" / "clang++.exe",
        root_dir / "llvm-mingw" / "bin" / "clang++.exe",
        bin_dir / "clang++.exe"
      };

      error_code ec;
      auto add_toolchain_dir_candidates = [&](const filesystem::path & parent_dir)
      {
        ec.clear();
        if (!filesystem::is_directory(parent_dir, ec) || ec)
        {
          return;
        }

        ec.clear();
        for (const filesystem::directory_entry & entry : filesystem::directory_iterator(parent_dir, ec))
        {
          if (ec)
          {
            break;
          }
          ec.clear();
          if (entry.is_directory(ec) && !ec)
          {
            candidates.push_back(entry.path() / "bin" / "clang++.exe");
          }
        }
      };
      add_toolchain_dir_candidates(root_dir);
      add_toolchain_dir_candidates(root_dir / "toolchain");

      for (const filesystem::path & path : candidates)
      {
        ec.clear();
        if (filesystem::is_regular_file(path, ec) && !ec)
        {
          return path.lexically_normal().string();
        }
      }
    }

    if (g_opt.target.IsWindows()) return "clang++.exe";
  }
#endif

  {
    if (!g_opt.compiler_executable_dir.empty())
    {
      filesystem::path bin_dir = g_opt.compiler_executable_dir;
      filesystem::path root_dir = (bin_dir / "..").lexically_normal();

      vector<filesystem::path> candidates = {
        root_dir / "toolchain" / "bin" / "clang++",
        root_dir / "toolchain" / "bin" / format("clang++-{}", LLVM_VERSION_MAJOR),
        bin_dir / "clang++",
        bin_dir / format("clang++-{}", LLVM_VERSION_MAJOR)
      };

      error_code ec;
      for (const filesystem::path & path : candidates)
      {
        ec.clear();
        if (filesystem::is_regular_file(path, ec) && !ec)
        {
          return path.lexically_normal().string();
        }
      }
    }

    #ifdef DQ_DEFAULT_LINK_DRIVER
    error_code ec;
    filesystem::path default_driver(DQ_DEFAULT_LINK_DRIVER);
    if (filesystem::is_regular_file(default_driver, ec) && !ec)
    {
      return default_driver.string();
    }
    #endif
    return "clang++";
  }
}

bool ODqCompiler::LinkInputForArtifact(const string & artifact_filename, string & rinput_filename,
                                       string & rerror) const
{
  if (LTOMODE_FULL != g_opt.lto_mode)
  {
    rinput_filename = artifact_filename;
    return true;
  }

  filesystem::path bitcode_path = ArtifactBitcodeSidecarPathForObject(artifact_filename);
  error_code ec;
  if (!filesystem::exists(bitcode_path, ec) || ec)
  {
    rerror = format("LTO bitcode sidecar is missing for \"{}\": \"{}\"",
                    artifact_filename, bitcode_path.string());
    return false;
  }

  rinput_filename = bitcode_path.string();
  return true;
}

bool ODqCompiler::BuildLinkArgs(const string & object_filename, const string & executable_filename,
                                vector<string> & rargs, string & rerror) const
{
  rargs.clear();
  string driver = DefaultLinkDriver(rerror);
  if (driver.empty()) return false;
  rargs.push_back(driver);
  rargs.push_back("--target=" + g_opt.target.llvm_triple);
  if (!g_opt.sysroot_dir.empty())
  {
    rargs.push_back("--sysroot=" + g_opt.sysroot_dir);
  }

  rargs.push_back("-fuse-ld=lld");
  if (g_opt.target.IsWasi())
  {
    // DQ's exception-free WASI runtime only needs libc. Avoid making the
    // target depend on libc++ and libc++abi being installed in the WASI SDK.
    rargs.push_back("-nostdlib++");
  }
  string compiler_runtime = g_opt.EffectiveCompilerRuntime();
  string c_runtime = g_opt.EffectiveCRuntime();
  string gcc_multilib_dir;
  if (g_opt.target.IsBare())
  {
    rargs.push_back("-nostdlib");
    if ((("none" != compiler_runtime) || ("none" != c_runtime))
        && !g_opt.ResolveGccMultilibDir(gcc_multilib_dir, rerror))
    {
      return false;
    }
  }
  for (const string & linker_arg : g_opt.linker_args)
  {
    // Clang must also see -static to select static startup files and runtimes.
    if ("-static" != linker_arg) rargs.push_back("-Xlinker");
    rargs.push_back(linker_arg);
  }
  if ("newlib-nano" == c_runtime)
  {
    rargs.push_back("-Xlinker");
    rargs.push_back("--library-path=" + gcc_multilib_dir);
  }
  if (LTOMODE_FULL == g_opt.lto_mode)
  {
    rargs.push_back("-flto=full");
    rargs.push_back(string("-O") + g_opt.OptimizationLevelName());
    if (OPTLEVEL_O1 == g_opt.optlevel && !g_opt.target.IsWindows())
    {
      // LLD's regular full-LTO O1 pipeline does not run the cost-based
      // inliner.  Run it after the normal O1 pipeline so inline-hinted calls
      // can be inlined once all module bodies are available.
      rargs.push_back("-Xlinker");
      rargs.push_back("--lto-newpm-passes=default<O1>,cgscc(inline)");
    }
    if (g_opt.target.IsArm())
    {
      rargs.push_back("-mcpu=" + g_opt.target.llvm_cpu);
      if (!g_opt.target.clang_fpu.empty())
      {
        rargs.push_back("-mfpu=" + g_opt.target.clang_fpu);
      }
      rargs.push_back(TARGET_FLOAT_ABI_HARD == g_opt.target.float_abi
          ? "-mfloat-abi=hard" : "-mfloat-abi=soft");
    }
    if (!g_opt.target.clang_arch.empty())
    {
      rargs.push_back("-march=" + g_opt.target.clang_arch);
    }
    if (!g_opt.target.llvm_abi.empty())
    {
      rargs.push_back("-mabi=" + g_opt.target.llvm_abi);
    }
    // LLVM canonicalizes the target triple during the Clang LTO link. DQ's
    // bitcode uses the equivalent unqualified triple, so Clang otherwise
    // emits one -Woverride-module diagnostic for every linked module.
    rargs.push_back("-Wno-override-module");
  }

  string link_input;
  if (!LinkInputForArtifact(object_filename, link_input, rerror))
  {
    return false;
  }
  rargs.push_back(link_input);
  for (const string & artifact_path : g_module->link_module_artifacts)
  {
    if (!LinkInputForArtifact(artifact_path, link_input, rerror))
    {
      return false;
    }
    rargs.push_back(link_input);
  }
  for (const string & object_path : g_opt.link_objects)
  {
    rargs.push_back(object_path);
  }
  rargs.push_back("-o");
  rargs.push_back(executable_filename);
  if (g_opt.target.IsWindows() && !filesystem::path(executable_filename).has_extension())
  {
    // Clang's MinGW driver appends .exe to extensionless -o names. Tell LLD
    // the exact output path as well so explicit DQ filenames stay unchanged.
    rargs.push_back("-Xlinker");
    rargs.push_back("-o");
    rargs.push_back("-Xlinker");
    rargs.push_back(executable_filename);
  }

  // wasm-ld resolves archive members without the ELF linker's group options.
  bool use_archive_group = g_opt.target.IsBare() && !g_opt.target.IsWasm();
  if (use_archive_group)
  {
    rargs.push_back("-Xlinker");
    rargs.push_back("--start-group");
  }
  for (const string & libname : g_opt.link_libraries)
  {
    rargs.push_back("-l" + libname);
  }
  auto add_bundled_archive = [&](const char * name) -> bool
  {
    filesystem::path archive = filesystem::path(gcc_multilib_dir) / name;
    error_code ec;
    if (!filesystem::is_regular_file(archive, ec) || ec)
    {
      rerror = format("Bundled runtime archive is missing: \"{}\"", archive.string());
      return false;
    }
    rargs.push_back(archive.string());
    return true;
  };
  if ("newlib-nano" == c_runtime)
  {
    if (!add_bundled_archive("libc_nano.a") || !add_bundled_archive("libnosys.a")) return false;
  }
  if ("libgcc" == compiler_runtime)
  {
    if (!add_bundled_archive("libsupc++_nano.a") || !add_bundled_archive("libgcc.a")) return false;
  }
  if (use_archive_group)
  {
    rargs.push_back("-Xlinker");
    rargs.push_back("--end-group");
  }

  return true;
}

string ODqCompiler::FormatLinkCommandForLog(const vector<string> & args) const
{
  string result;
  for (const string & arg : args)
  {
    if (!result.empty())
    {
      result += " ";
    }

    if (arg.empty() || (arg.find_first_of(" \t\n\"") != string::npos))
    {
      result += "\"";
      for (char c : arg)
      {
        if ('"' == c)
        {
          result += "\\\"";
        }
        else
        {
          result.push_back(c);
        }
      }
      result += "\"";
    }
    else
    {
      result += arg;
    }
  }
  return result;
}

bool ODqCompiler::LinkExecutable(const string & object_filename, const string & executable_filename) const
{
  vector<string> args;
  string args_error;
  if (!BuildLinkArgs(object_filename, executable_filename, args, args_error))
  {
    print("{}\n", args_error);
    return false;
  }

  if (g_opt.verblevel >= VERBLEVEL_STATUS)
  {
    print("Linking: \"{}\"...\n", executable_filename);
  }
  if (g_opt.verblevel >= VERBLEVEL_INFO)
  {
    print("Link cmd: {}\n", FormatLinkCommandForLog(args));
  }

  int rc = -1;
  string errtxt;
  vector<pair<string, string>> env_overrides;
#if defined(_WIN32)
  filesystem::path driver_dir = filesystem::path(args.front()).parent_path();
  if (!driver_dir.empty())
  {
    // Make companion tools available to the driver without changing the user's PATH.
    string path = driver_dir.string();
    const char * old_path = getenv("PATH");
    if (old_path && old_path[0])
    {
      path += ";";
      path += old_path;
    }
    env_overrides.emplace_back("PATH", path);
  }
#endif
  bool exec_ok = RunInteractiveProcess(args, rc, &errtxt, "", env_overrides);
  if (!exec_ok && !errtxt.empty())
  {
    print("{}\n", errtxt);
  }
  if (!exec_ok || (0 != rc))
  {
    print("Link error.\n");
    return false;
  }

  return true;
}

void ODqCompiler::Run()
{
  errorcnt = 0;
  OScPosition scpos;

  if (g_opt.verblevel >= VERBLEVEL_STATUS)
  {
    print("DQ Compiler - v{}\n", DQ_COMPILER_VERSION);
  }

  PrepareOutputPaths();
  if (errorcnt)
  {
    return;
  }

  if (g_opt.print_version) // print only the version
  {
    print("{}\n", DQ_COMPILER_VERSION);
    return;
  }

  if (g_opt.ifdump)
  {
    if (!DumpModuleInterface(in_filename))
    {
      ++errorcnt;
    }
    return;
  }

  OArtifactLock output_artifact_lock;
  OArtifactLock interface_artifact_lock;
  // Root analysis does not publish artifacts. Only interface-generation
  // children need output locks, always under the server's private build root.
  if (!out_filename.empty() && (!g_opt.langserver_worker || g_opt.ifgen))
  {
    if (!output_artifact_lock.Lock(out_filename, EArtifactLockMode::EXCLUSIVE))
    {
      ++errorcnt;
      print("{}\n", output_artifact_lock.error);
      return;
    }
    if (g_opt.regen_if_stale)
    {
      OModuleIntf artifact_intf(g_builtins, "regen_check");
      string stale_reason;
      bool fresh = g_opt.ifgen
          ? artifact_intf.InterfaceArtifactIsFresh(out_filename, stale_reason, false)
          : artifact_intf.ObjectArtifactIsFresh(out_filename, interface_out_filename, stale_reason, false);
      if (fresh)
      {
        return;
      }
    }
  }

  if (g_opt.module_use_stack.empty())
  {
    g_opt.module_use_stack.push_back(ModuleStackNameFromInput());
  }
  g_module->name = g_opt.module_use_stack.back();

  if ((g_opt.verblevel >= VERBLEVEL_STATUS) and not in_filename.empty())
  {
    print("Compiling: \"{}\"...\n", in_filename);
  }

  for (const OCmdLineDefine & def : g_opt.cmdline_defines)
  {
    if (def.has_bool_value)
    {
      g_defines->DefineValSym(g_builtins->type_bool->CreateConst(scpos, def.name, def.bool_value));
    }
    else if (def.has_int_value)
    {
      g_defines->DefineValSym(g_builtins->native_int->CreateConst(scpos, def.name, def.int_value));
    }
    else
    {
      g_defines->DefineValSym(g_builtins->type_bool->CreateConst(scpos, def.name, true));
    }
  }
  if (errorcnt)
  {
    return;
  }

  // initialize the source code feeder:
  if (scf->Init(in_filename) != 0)
  {
    ++errorcnt;
    return;
  }

  ll_init_debug_info();

  bool use_sys = !g_opt.no_use_sys;
  OModulePath current_module;
  string module_error;
  if (use_sys && current_module.InitCurrent(in_filename, module_error))
  {
    use_sys = !OModulePath::SuppressesImplicitSys(current_module.module_id, current_module.root_dir);
  }

  if (use_sys)
  {
    if (!AddImplicitUse("rtl/sys", "sys", g_module->scope_pub, false, MUM_ALL))
    {
      ++errorcnt;
      return;
    }
  }

  ParseModule();
  if (errorcnt)
  {
    if (g_opt.verblevel >= VERBLEVEL_STATUS)
    {
      print("Compile error.\n");
    }
    return;
  }

  if (g_opt.langserver_worker && !g_opt.ifgen)
  {
    return;
  }

  OValSymFunc * main_func = g_module->app_main_func;
  bool has_app_main = (nullptr != main_func);
  bool should_link = g_opt.ShouldLink(has_app_main);

  if (g_opt.ifgen)
  {
    if (!g_module->WriteInterface(out_filename, scf->source_dependencies))
    {
      ++errorcnt;
    }
    return;
  }

  bool generate_app_init = should_link && has_app_main && !g_opt.target.IsBare();
  if (g_opt.target.IsBare() && !g_opt.regen_if_stale)
  {
    // Bare-metal applications own their entry point and call dq_module_init()
    // explicitly after their memory has been initialized. Dependency modules
    // only emit their module-local initializer.
    generate_app_init = true;
  }
  if (generate_app_init)
  {
    OScPosition & init_scpos = main_func ? main_func->scpos : scpos_statement_start;
    g_module->EnsureAppInitFunc(init_scpos);
  }

  GenerateIr();
  if (errorcnt)
  {
    print("Code generation error.\n");
    return;
  }

  if (LTOMODE_FULL == g_opt.lto_mode)
  {
    EmitBitcode(ArtifactBitcodeSidecarPathForObject(out_filename).string());
  }

  if (g_opt.ir_print)
  {
    PrintIr();
  }

  EmitObject(out_filename);
  if (errorcnt)
  {
    return;
  }

  if (!interface_artifact_lock.Lock(interface_out_filename, EArtifactLockMode::EXCLUSIVE))
  {
    ++errorcnt;
    print("{}\n", interface_artifact_lock.error);
    return;
  }
  if (!g_module->WriteInterface(interface_out_filename, scf->source_dependencies, out_filename))
  {
    ++errorcnt;
    return;
  }

  // linking decision
  if (should_link)
  {
    if (has_app_main && !g_opt.target.IsBare())
    {
      if (!AddImplicitUse(HostedRtlModuleName(), "__dq_rtl", nullptr, true, MUM_NONE))
      {
        ++errorcnt;
        return;
      }
    }

    if (!LinkExecutable(out_filename, link_output))
    {
      ++errorcnt;
    }
  }
  else if ((DQC_LINK_AUTO == g_opt.link_mode) && !g_opt.target.IsBare() && has_output)
  {
    // Automatic mode without an application entry point publishes the module
    // object at the explicitly requested path.
    if (out_filename != link_output)
    {
      filesystem::path target_interface = ArtifactInterfacePathForObject(link_output);
      string move_error;
      bool move_ok = ArtifactAtomicReplace(out_filename, link_output, move_error)
          && ArtifactAtomicReplace(interface_out_filename, target_interface, move_error);
      if (move_ok && (LTOMODE_FULL == g_opt.lto_mode))
      {
        move_ok = ArtifactAtomicReplace(ArtifactBitcodeSidecarPathForObject(out_filename),
                                        ArtifactBitcodeSidecarPathForObject(link_output), move_error);
      }
      if (!move_ok)
      {
        ++errorcnt;
        print("Can not move compiled module artifacts: {}\n", move_error);
      }
    }
  }

  if ((0 == errorcnt) and (g_opt.verblevel >= VERBLEVEL_STATUS))
  {
    print("OK.\n");
  }

  return;
}
