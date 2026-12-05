/***********************************************************************
 *  OSXCross Compiler Wrapper                                          *
 *  Copyright (C) 2014-2026 by Thomas Poechtrager                      *
 *  t.poechtrager@gmail.com                                            *
 *                                                                     *
 *  This program is free software; you can redistribute it and/or      *
 *  modify it under the terms of the GNU General Public License        *
 *  as published by the Free Software Foundation; either version 2     *
 *  of the License, or (at your option) any later version.             *
 *                                                                     *
 *  This program is distributed in the hope that it will be useful,    *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of     *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the      *
 *  GNU General Public License for more details.                       *
 *                                                                     *
 *  You should have received a copy of the GNU General Public License  *
 *  along with this program; if not, write to the Free Software        *
 *  Foundation, Inc.,                                                  *
 *  51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.      *
 ***********************************************************************/

#include "compat.h"

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

#include "tools/tools.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

bool Target::resolveArchs(const CommandLine &commandLine) {
  // The deployment targets are set by resolveDeploymentTargets().
  for (const Arch arch : commandLine.archs)
    archs.push_back({arch, OSVersion()});

  if (archs.empty()) {
    // Without -arch, the triple of the user gives the architecture, and
    // -m32 and -m64 change it, as with Clang and GCC.
    if (commandLine.hasUserTriple())
      triple.arch = commandLine.userTriple.arch;

    if (commandLine.mArchBits) {
      const Arch arch = applyArchBits(triple.arch, commandLine.mArchBits);

      if (arch == Arch::UNKNOWN_ARCH) {
        err << "'-m" << commandLine.mArchBits << "' is not supported for '"
            << getArchName(triple.arch) << "': macOS has no 32-bit ARM"
            << err.endl();
        return false;
      }

      // GCC for arm64 does not know -m64; the wrapper accepts it as Clang
      // does.
      if (isGCC() && commandLine.mArchBits == 64 && arch == Arch::ARM64)
        warnExtension("'-m64' for 'arm64'");

      triple.arch = arch;
    }

    archs.push_back({triple.arch, OSVersion()});
  } else if (isGCC()) {
    // GCC builds for one architecture: the last -arch counts.
    const Arch arch = archs.back().arch;

    if (archs.size() > 1)
      warn << "gcc can compile for one architecture only: using the last "
           << "'-arch " << getArchName(arch) << "'" << warn.endl();

    // With -arch, -m32 and -m64 have no effect. GCC's driver warns about
    // the conflict, but never sees the options, so the wrapper does.
    if (commandLine.mArchBits &&
        applyArchBits(arch, commandLine.mArchBits) != arch)
      warn << "'-m" << commandLine.mArchBits << "' conflicts with '-arch "
           << getArchName(arch) << "' ('-m" << commandLine.mArchBits
           << "' ignored)" << warn.endl();

    triple.arch = arch;
    archs.assign(1, {arch, OSVersion()});
  }

  return true;
}

bool Target::checkArchsAreSupported() {
  // build.sh sets the architectures of Clang and GCC only.
  if (!isKnownCompiler())
    return true;

  for (const ArchTarget &archTarget : archs) {
    if (!isArchSupported(compiler, archTarget.arch)) {
      err << "architecture '" << getArchName(archTarget.arch)
          << "' is not supported!" << err.endl();
      return false;
    }
  }

  return true;
}

bool Target::hasArch(const Arch arch) const {
  for (const ArchTarget &archTarget : archs) {
    if (archTarget.arch == arch)
      return true;
  }
  return false;
}

// Clang 23 matches -Xarch_<arch> by the architecture of the triple, in which
// x86_64h is x86_64 and arm64e is not arm64. So with only one of x86_64 and
// x86_64h built, -Xarch_ with the other one applies to it. Older Clang
// versions match differently; the wrapper follows Clang 23 for all of them.
bool Target::isOptionForArch(const Arch optionArch, const Arch arch) const {
  if (optionArch == Arch::UNKNOWN_ARCH || optionArch == arch)
    return true;

  const bool x86Pair =
      (optionArch == Arch::X86_64 && arch == Arch::X86_64H) ||
      (optionArch == Arch::X86_64H && arch == Arch::X86_64);

  return x86Pair && !hasArch(optionArch);
}

bool Target::hasOptionForArch(const std::vector<Arch> &optionArchs,
                              const Arch arch) const {
  for (const Arch optionArch : optionArchs) {
    if (isOptionForArch(optionArch, arch))
      return true;
  }

  return false;
}

std::vector<std::pair<size_t, size_t>> Target::getArchPairs() const {
  static const Arch Pairs[][2] = {
    {Arch::X86_64, Arch::X86_64H},
    {Arch::ARM64, Arch::ARM64E}
  };

  std::vector<std::pair<size_t, size_t>> pairs;

  for (const auto &pair : Pairs) {
    size_t first = archs.size();
    size_t second = archs.size();

    for (size_t i = 0; i < archs.size(); ++i) {
      if (archs[i].arch == pair[0])
        first = i;
      else if (archs[i].arch == pair[1])
        second = i;
    }

    if (first < archs.size() && second < archs.size())
      pairs.push_back(std::make_pair(first, second));
  }

  return pairs;
}

OSVersion Target::commonDeploymentTarget(const CommandLine &commandLine) {
  const OSVersion &tripleVersion = commandLine.userTriple.osVersion;
  const bool darwinTriple = startsWith(commandLine.userTriple.os, "darwin");
  const bool macosTripleVersion =
      commandLine.hasUserTriple() && tripleVersion.isSet() && !darwinTriple;
  OSVersion commonTarget = macosTripleVersion ? tripleVersion : OSVersion();

  if (char *p = getenv("MACOSX_DEPLOYMENT_TARGET")) {
    if (!commonTarget.isSet())
      commonTarget = parseOSVersion(p);

    unsetenv("MACOSX_DEPLOYMENT_TARGET");
  }

  if (commandLine.hasUserTriple() && darwinTriple && !commonTarget.isSet())
    commonTarget = tripleVersion;

  return commonTarget;
}

OSVersion Target::lowestDeploymentTarget() const {
  OSVersion lowest;

  for (const ArchTarget &archTarget : archs) {
    if (!lowest.isSet() || archTarget.deploymentTarget < lowest)
      lowest = archTarget.deploymentTarget;
  }

  return lowest;
}

OSVersion Target::highestDeploymentTarget() const {
  OSVersion highest;

  for (const ArchTarget &archTarget : archs)
    highest = std::max(highest, archTarget.deploymentTarget);

  return highest;
}

bool Target::resolveDeploymentTargets(const CommandLine &commandLine,
                                      const OSVersion &commonTarget) {
  const OSVersion &tripleVersion = commandLine.userTriple.osVersion;
  const bool darwinTriple = startsWith(commandLine.userTriple.os, "darwin");
  const bool macosTripleVersion =
      commandLine.hasUserTriple() && tripleVersion.isSet() && !darwinTriple;

  bool tripleWarned = false;
  // The architectures whose target the user gave with -Xarch_, so that the
  // family check below can warn when it raises one of them.
  std::vector<Arch> xarchTargets;

  for (ArchTarget &archTarget : archs) {
    // Clang reads the options that apply to the architecture in the given
    // order, and the last one counts. A plain one replaces the -Xarch_ ones
    // before it, and the other way round.
    const CommandLine::VersionMin *last = nullptr;
    // -mmacosx-version-min and -mtargetos= conflict even if one replaces the
    // other, so the last one of each kind is kept as well.
    const CommandLine::VersionMin *versionMin = nullptr;
    const CommandLine::VersionMin *targetOS = nullptr;

    for (const CommandLine::VersionMin &option : commandLine.versionMins) {
      if (!isOptionForArch(option.arch, archTarget.arch))
        continue;

      last = &option;

      if (option.targetOS)
        targetOS = &option;
      else if (option.version.isSet())
        versionMin = &option;
    }

    if (targetOS && versionMin) {
      err << "cannot specify '-mmacos-version-min="
          << versionMin->version.displayStr() << "' along with '-mtargetos="
          << targetOS->targetOS << "'" << err.endl();
      return false;
    }

    if (targetOS && commandLine.hasUserTriple() && !darwinTriple) {
      err << "cannot specify '-mtargetos=" << targetOS->targetOS
          << "' along with '-target'" << err.endl();
      return false;
    }

    OSVersion &target = archTarget.deploymentTarget;

    if (macosTripleVersion) {
      if (versionMin && versionMin->version != tripleVersion &&
          !tripleWarned) {
        warn << "overriding the deployment target "
             << versionMin->version.displayStr() << " with the version of "
             << "the target triple '" << commandLine.userTriple.str() << "'"
             << warn.endl();
        tripleWarned = true;
      }

      target = tripleVersion;
    } else if (last && last->version.isSet()) {
      target = last->version;

      if (last->arch != Arch::UNKNOWN_ARCH)
        xarchTargets.push_back(archTarget.arch);
    } else {
      target = commonTarget;
    }

    // Clang links arm64 for at least 11.0 by itself, but the SDK headers
    // would see the lower target.
    if (isClang())
      target = std::max(target, getMinDeploymentTargetForArch(archTarget.arch));
  }

  for (const CommandLine::VersionMin &versionMin : commandLine.versionMins) {
    const bool used =
        std::any_of(archs.begin(), archs.end(), [&](const ArchTarget &a) {
          return isOptionForArch(versionMin.arch, a.arch);
        });

    if (!used) {
      warn << "argument unused during compilation: '-Xarch_"
           << getArchName(versionMin.arch) << " ";

      if (versionMin.targetOS)
        warn << "-mtargetos=" << versionMin.targetOS;
      else
        warn << "-mmacosx-version-min=" << versionMin.version.displayStr();

      warn << "'" << warn.endl();
    }
  }

  // Depending on its version, Clang applies -Xarch_x86_64 to x86_64h as well,
  // and -Xarch_arm64 to arm64e, so both architectures of each pair get the
  // higher of their targets.
  for (const std::pair<size_t, size_t> &pair : getArchPairs()) {
    ArchTarget *first = &archs[pair.first];
    ArchTarget *second = &archs[pair.second];

    if (first->deploymentTarget == second->deploymentTarget)
      continue;

    const OSVersion higher =
        std::max(first->deploymentTarget, second->deploymentTarget);

    for (ArchTarget *member : {first, second}) {
      if (member->deploymentTarget != higher &&
          std::count(xarchTargets.begin(), xarchTargets.end(), member->arch))
        warn << "'" << getArchName(first->arch) << "' and '"
             << getArchName(second->arch) << "' cannot have different "
             << "deployment targets; using " << higher.displayStr()
             << " for both" << warn.endl();

      member->deploymentTarget = higher;
    }
  }

  return true;
}

} // namespace target
} // namespace driver
