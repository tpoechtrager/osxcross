#!/usr/bin/env bash
#
# Checks that the tests find bugs: builds the wrapper with one bug at a time
# and runs the tests, which must fail for each of these variants.
#
# Each variant is a copy of ../src with one literal replacement in a source
# file, such as the byte order of binary property lists or the choice of the
# first instead of the last of repeated keys. The script prints the variant,
# how many tests fail and the first one. A variant that no test finds is a
# gap in the tests, and so is a replacement that does not apply to the
# source. The exit status is 1 if there is a gap.
#
# Usage: mutate.sh [name...]
#        CXX=clang++ SANITIZE=address,undefined JOBS=8 mutate.sh
#
# The tests are built without sanitizers unless SANITIZE is set, which makes
# a variant much faster. The script first builds and runs the unchanged
# sources, which must pass. Each variant starts from a copy of that build,
# so only the changed file is compiled again. JOBS/4 variants (at least
# one) run at the same time. It is not part of run.sh.

dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd) || exit 1
self=$dir/scripts/mutate.sh
src="$dir/../src"
jobs=${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)}

case $(uname -s) in
  DragonFly|FreeBSD|NetBSD|OpenBSD) make=gmake ;;
  *) make=make ;;
esac

cleanEnv=(HOME="$HOME" PATH=/usr/bin:/bin:/usr/sbin "SANITIZE=${SANITIZE-}")

# The wrapper is built with clang++ (tools/tools.sh), so the tests are too,
# or with g++ without it.
if [ -z "${CXX+x}" ] && ! CXX=$(type -P clang++ || type -P g++); then
  echo "mutate.sh: cannot find clang++ or g++ in the PATH; set CXX" 1>&2
  exit 1
fi

cleanEnv+=("CXX=$CXX")

declare -a names=() files=() olds=() news=()

# variant <name> <file in src> <old text> <new text>
variant() {
  names+=("$1")
  files+=("$2")
  olds+=("$3")
  news+=("$4")
}

#
# The variants
#

variant bplist-byte-order tools/plist.cpp \
  'result = (result << 8) | static_cast<unsigned char>(data[pos + i]);' \
  'result |= static_cast<uint64_t>(static_cast<unsigned char>(data[pos + i])) << (8 * i);'

variant json-first-key tools/json.cpp \
  'for (size_t i = keys.size(); i > 0; --i) {' \
  'for (size_t i = 1; i <= keys.size(); ++i) {'

variant plist-first-key tools/plist.cpp \
  'for (size_t i = keys.size(); i > 0; --i) {' \
  'for (size_t i = 1; i <= keys.size(); ++i) {'

variant base64-padding-ignored tools/plist.cpp \
  'return lastGroup && lastGroup + padding == 4;' \
  'return true;'

variant json-depth-65 tools/json.cpp \
  'constexpr int MaxDepth = 64;' 'constexpr int MaxDepth = 65;'

variant plist-depth-65 tools/plist.cpp \
  'constexpr int MaxDepth = 64;' 'constexpr int MaxDepth = 65;'

variant response-file-backslash-in-quotes tools/response-file.cpp \
  "if (c == '\\\\' && (quote != '\\'' || syntax != Syntax::GCC)) {" \
  "if (c == '\\\\' && quote == '\\0') {"

variant response-file-nesting-257 tools/response-file.cpp \
  'MaxNestingDepth = 256' 'MaxNestingDepth = 257'

variant argument-parser-first-action programs/argument-parser.cpp \
  $'    case Kind::ACTION:\n      action = option;' \
  $'    case Kind::ACTION:\n      if (action)\n        break;\n      action = option;'

variant m64-gives-arm64 tools/toolchain.h \
  'return bits == 64 ? Arch::X86_64 : arch;' \
  'return bits == 64 ? Arch::ARM64 : arch;'

variant lld-for-every-call driver/target/target.cpp \
  'if (buildFlavor.isLLVM() && commandLine.linking)' 'if (buildFlavor.isLLVM())'

variant empty-linker-version-passed-on driver/target/target.cpp \
  'if (!buildFlavor.isLLVM() && linkerVersion && linkerVersion[0])' \
  'if (linkerVersion)'

variant sdk-plist-ignored tools/sdk.cpp \
  'if (!sdkInfo.version.isSet()) {' 'if (false) {'

variant sdk-plist-beats-json tools/sdk.cpp \
  'if (!sdkInfo.version.isSet()) {' 'if (true) {'

variant xcrun-status-1 programs/xcode/xcrun.cpp \
  'constexpr int UsageError = 64;' 'constexpr int UsageError = 1;'

variant darwin-19-mapping tools/toolchain.cpp \
  'return OSVersion(10, major - 4);' 'return OSVersion(10, major - 5);'

variant passthrough-tables-swapped driver/commandopts.cpp \
  $'  if (target.isClang())\n    options.add(PassthroughClangOptions);' \
  $'  if (target.isClang())\n    options.add(PassthroughGCCOptions);'

variant strict-version-accepts-trailing-text tools/toolchain.cpp \
  'if (strict && (!endsWithNumber || *p))' 'if (strict && !endsWithNumber)'

variant split-path-keeps-empty-elements tools/tools.cpp \
  'if (end > start)' 'if (true)'

variant temp-dir-not-writable tools/tools.cpp \
  '!access(dir, W_OK | X_OK)' '!access(dir, X_OK)'

variant escape-path-colon tools/tools.cpp \
  $'    case \':\':\n' ''

variant ld-macosx-version-min-passed programs/llvm/ld.cpp \
  '         !strcmp(arg, "-macosx_version_min")) &&' \
  '         false) &&'

variant ld-env-deployment-target-ignored programs/llvm/ld.cpp \
  '} else if (envMinimum &&
               tools::toolchain::parseOSVersion(envMinimum).isSet()) {' \
  '} else if (false) {'

variant ld-sdk-version-passed-on programs/llvm/ld.cpp \
  'if (!strcmp(arg, "-sdk_version") && i + 1 < expanded.argc) {' \
  'if (false) {'

variant ld-version-starts-linker programs/llvm/ld.cpp \
  'std::cout << versionLine << std::endl;
    return 0;' \
  'std::cout << versionLine << std::endl;'

variant as-keeps-q programs/llvm/as.cpp \
  'if (!strcmp(arg, "-Q") || !strcmp(arg, "-q"))' \
  'if (!strcmp(arg, "-Q"))'

variant as-no-default-output programs/llvm/as.cpp \
  'if (!outputSpecified) {' \
  'if (false) {'

variant as-input-file-is-stdin programs/llvm/as.cpp \
  'if (!someInputFiles)
    args.push_back("-");' \
  'if (someInputFiles)
    args.push_back("-");'

variant lipo-force-llvm-ignored programs/llvm/lipo.cpp \
  'if (!getenv("OSXCROSS_FORCE_LLVM_LIPO"))' \
  'if (true)'

variant man-gcc-names-without-triple programs/host/osxcross-man.cpp \
  'arg = gccTriple + "-" + arg;' \
  'arg = arg;'

variant pkg-config-noop-succeeds programs/host/pkg-config.cpp \
  '       << warn.endl();

  return 1;' \
  '       << warn.endl();

  return 0;'

variant pkg-config-native-variables-kept programs/host/pkg-config.cpp \
  'unsetenv(envVar.name.c_str());' \
  '(void)envVar;'

variant pkg-config-libdir-always-empty programs/host/pkg-config.cpp \
  'if (!getenv("PKG_CONFIG_LIBDIR"))' \
  'if (true)'

variant sdk-search-dir-ignored driver/target/target-legacy.cpp \
  'if (sdkSearchDir && sdkSearchDir[0]) {' \
  'if (false) {'

variant process-signal-not-passed-on tools/process.cpp \
  'kill(pid, Signals[i]);' \
  '(void)pid;'

variant process-signal-not-raised-again tools/process.cpp \
  '    raise(sig);' \
  '    (void)sig;'

variant tool-name-cc-is-not-clang driver/tool-name.cpp \
  'target.compiler = getDefaultCompilerIdentifier();
    target.compilerName = getDefaultCompilerName();' \
  'target.compiler = getDefaultCXXCompilerIdentifier();
    target.compilerName = getDefaultCXXCompilerName();'

# The default C++ library, the environment of the compiler and the checks of
# the version of Clang.

variant libcxx-default-dt-10.8 driver/target/target-cxx-stdlib.cpp \
  '(deploymentTarget >= OSVersion(10, 9) ||' \
  '(deploymentTarget >= OSVersion(10, 8) ||'

variant libcxx-default-sdk-10.13 driver/target/target-cxx-stdlib.cpp \
  '(deploymentTarget >= OSVersion(10, 9) || !hasSDKLibstdCXX());' \
  '(deploymentTarget >= OSVersion(10, 9) || sdk.version >= OSVersion(10, 13));'

variant libcxx-no-dt-raise driver/target/target.cpp \
  '      commonTarget = std::max(commonTarget, OSVersion(10, 7));' \
  ''

variant unknown-compiler-gets-cxx-headers driver/target/target.cpp \
  $'  if (isClang() || isGCC()) {\n    if (!resolveCXXStdlibs())' \
  $'  if (true) {\n    if (!resolveCXXStdlibs())'

variant cxx-headers-after-intrinsics driver/target/target.cpp \
  $'      addWrapperArgs(\n          {"-isystem", findClangIntrinsicHeaders(clangResourceDir)});' \
  'wrapperArgs.insert(wrapperArgs.end() - (cxxHeaderDirs.empty() ? 0 : 2 * cxxHeaderDirs[0].size()), {"-isystem", findClangIntrinsicHeaders(clangResourceDir)});'

variant clang-no-libcxx-options driver/target/target-cxx-stdlib.cpp \
  'addMaybeUnusedArgs(dest, {"-stdlib=libc++", "-nostdinc++"});' \
  '(void)0;'

variant clang-no-sdk-libstdcxx-option driver/target/target-cxx-stdlib.cpp \
  $'  else\n    addMaybeUnusedArgs(dest, {"-stdlib=libstdc++"});' \
  ''

variant clang-no-gcc-libstdcxx-options driver/target/target-cxx-stdlib.cpp \
  '  // Clang knows the libstdc++ of ./build_gcc.sh as libstdc++.' \
  $'  if (!isCXXDriver())\n    return;\n  // Clang knows the libstdc++ of ./build_gcc.sh as libstdc++.'

variant gcc-libstdcxx-i386-headers-of-x86_64 driver/target/target-cxx-stdlib.cpp \
  '  if (arch == Arch::I386) {
    // GCC searches' \
  '  if (false) {
    // GCC searches'

variant gcc-libstdcxx-i386-multilib-not-checked driver/target/target-cxx-stdlib.cpp \
  '    if (!dirExists(i386Dir) ||' \
  '    if (false ||'

variant clang-gets-emulated-tls driver/target/target-cxx-stdlib.cpp \
  $'  if (!isCXXDriver())\n    return;\n\n  // Match the TLS ABI' \
  '  // Match the TLS ABI'

variant compiler-path-not-set main.cpp \
  '  prependEnvVariable("COMPILER_PATH", target.execDir);' \
  '  (void)target.execDir;'

variant gcc-libstdcxx-env-not-set driver/target/target.cpp \
  'setenv("OSXCROSS_GCC_LIBSTDCXX", "1", 1);' \
  '(void)isGCCLibstdcxx;'

variant gcc-as-target-version-not-set driver/target/target.cpp \
  $'    setenv("OSXCROSS_AS_TARGET_VERSION",\n           archs[0].deploymentTarget.str().c_str(), 1);' \
  ''

variant gcc-sdkroot-not-passed driver/target/target-sdk.cpp \
  'setenv("SDKROOT", makeAbsolutePath(sdk.path).c_str(), 1);' \
  '(void)sdk;'

variant intrinsics-first-version-wins driver/target/target-clang.cpp \
  $'      if (!findClangIntrinsicHeaders(versionDir).empty() &&\n          cv > bestVersion) {' \
  $'      if (!findClangIntrinsicHeaders(versionDir).empty() &&\n          bestVersion == ClangVersion()) {'

variant intrinsic-path-legacy-form-dropped driver/target/target-clang.cpp \
  '    dirs.push_back(clangBinDir + intrinsicPath);' \
  ''

variant xarch-stdlib-allowed driver/commandopts.cpp \
  '    cxxStdlib, isysroot, sysroot, noStandardHeaders, useGCCLibstdcxx,' \
  '    isysroot, sysroot, noStandardHeaders, useGCCLibstdcxx,'

variant xarch-target-options-allowed driver/commandopts.cpp \
  'if (fun && selectsTarget(fun))' 'if (false)'

variant xarch-target-equals-allowed driver/commandopts.cpp \
  'if (!strncmp(arg, "-target=", 8))' 'if (false)'

variant xarch-include-path-unchecked driver/commandopts.cpp \
  $'      checkIncludePath(\n          {opt.target, opt.commandLine, entry->name, path, opt.args + 1});' \
  '      (void)path;'

variant xarch-version-min-passed-on driver/commandopts.cpp \
  $'                                             targetOSValue});\n\n    return true;' \
  $'                                             targetOSValue});\n\n    return passOn();'

variant xarch-gcc-version-min-passed-on driver/commandopts.cpp \
  '(fun == versionMin || fun == targetOS || fun == cxxStdlib);' \
  '(fun == cxxStdlib);'

variant xarch-gcc-stdlib-refused driver/commandopts.cpp \
  '(opt.target.isClang() || opt.target.isGCC()) && fun == cxxStdlib;' \
  'opt.target.isClang() && fun == cxxStdlib;'

variant xarch-version-min-forwarded driver/commandopts.cpp \
  'if (fun == versionMin || fun == targetOS || xarchCXXStdlib) {' \
  'if (xarchCXXStdlib) {'

variant xarch-version-min-no-alias driver/commandopts.cpp \
  'const Arch xarchArch = parseArch(opt.val);' \
  'const Arch xarchArch = getArchName(parseArch(opt.val)) == std::string(opt.val) ? parseArch(opt.val) : Arch::UNKNOWN_ARCH;'

variant xarch-note-dropped driver/commandopts.cpp \
  "note << \"osxcross applies '\"" \
  "note << \"osxcross uses '\""

variant version-min-first-wins driver/target/target-archs.cpp \
  '      last = &option;' '      if (!last) last = &option;'

# A deployment target for each architecture (Clang).

variant arch-dt-default-raised-for-all driver/target/target.cpp \
  $'    if (!isClang()) {\n      // Default to >= 11.0' \
  $'    if (true) {\n      // Default to >= 11.0'

variant arch-dt-not-raised driver/target/target-archs.cpp \
  $'    if (isClang())\n      target = std::max(target, getMinDeploymentTargetForArch(archTarget.arch));' \
  ''

variant arch-dt-family-warning-dropped driver/target/target-archs.cpp \
  $'      if (last->arch != Arch::UNKNOWN_ARCH)\n        xarchTargets.push_back(archTarget.arch);' \
  ''

variant arch-dt-families-differ driver/target/target-archs.cpp \
  'if (first->deploymentTarget == second->deploymentTarget)' 'if (true)'

variant arch-dt-unused-not-reported driver/target/target-archs.cpp \
  '    if (!used) {' '    if (false) {'

variant arch-dt-other-x86_64-ignored driver/target/target-archs.cpp \
  'return x86Pair && !hasArch(optionArch);' 'return false;'

variant arch-dt-triple-keeps-them driver/target/target-archs.cpp \
  $'    if (macosTripleVersion) {\n      if (versionMin &&' \
  $'    if (false) {\n      if (versionMin &&'

variant arch-dt-triple-warned-for-each driver/target/target-archs.cpp \
  '        tripleWarned = true;' ''

variant arch-dt-with-mtargetos driver/target/target-archs.cpp \
  'if (targetOS && versionMin) {' 'if (false) {'

variant arch-dt-mtargetos-with-triple driver/target/target-archs.cpp \
  'if (targetOS && commandLine.hasUserTriple() && !darwinTriple) {' \
  'if (false) {'

variant arch-dt-options-of-all-archs driver/target/target-archs.cpp \
  $'      if (!isOptionForArch(option.arch, archTarget.arch))\n        continue;\n' \
  ''

variant xarch-mtargetos-as-version-min driver/commandopts.cpp \
  'const char *targetOSValue = fun == targetOS ? value : nullptr;' \
  'const char *targetOSValue = nullptr;'

variant arch-dt-sdk-max-uses-lowest driver/target/target-sdk.cpp \
  'const OSVersion highestTarget = highestDeploymentTarget();' \
  'const OSVersion highestTarget = lowestDeploymentTarget();'

variant arch-dt-sdk-min-uses-highest driver/target/target-sdk.cpp \
  'const OSVersion lowestTarget = lowestDeploymentTarget();' \
  'const OSVersion lowestTarget = highestDeploymentTarget();'

variant arch-dt-libcxx-default-not-lowest driver/target/target-cxx-stdlib.cpp \
  'OSVersion deploymentTarget = lowestDeploymentTarget();' \
  'OSVersion deploymentTarget = highestDeploymentTarget();'

variant arch-dt-always-xarch driver/target/target.cpp \
  'if (std::equal(args.begin() + 1, args.end(), args.begin())) {' \
  'if (false) {'

variant arch-dt-outdated-warning-repeated driver/target/target.cpp \
  'if (!outdatedClangWarned)' 'if (true)'

variant gcc-libstdcxx-all-archs-passed driver/target/target-cxx-stdlib.cpp \
  '  archs.resize(1);' ''

# A C++ library for each architecture (Clang 16 and later).

variant xarch-stdlib-for-all-archs driver/commandopts.cpp \
  $'        opt.commandLine.cxxStdlibOptions.push_back(\n            {xarchArch, archCXXStdlib});' \
  $'        opt.commandLine.cxxStdlibOptions.push_back(\n            {Arch::UNKNOWN_ARCH, archCXXStdlib});'

variant xarch-stdlib-unused-not-reported driver/target/target-cxx-stdlib.cpp \
  '    if (!used)' '    if (false)'

variant xarch-stdlib-first-wins driver/target/target-cxx-stdlib.cpp \
  '      if (isOptionForArch(options[i].arch, archs[j].arch)) {' \
  '      if (isOptionForArch(options[i].arch, archs[j].arch) && setBy[j] < 0) {'

variant xarch-stdlib-pairs-differ driver/target/target-cxx-stdlib.cpp \
  '    if (cxxStdlibs[first] == cxxStdlibs[second])' '    if (true)'

variant xarch-stdlib-pair-first-wins driver/target/target-cxx-stdlib.cpp \
  'cxxStdlibs[setBy[first] > setBy[second] ? first : second];' \
  'cxxStdlibs[first];'

variant xarch-stdlib-clang-15 driver/target/target-cxx-stdlib.cpp \
  'return isClang() && clangVersion >= ClangVersion(16, 0);' \
  'return isClang() && clangVersion >= ClangVersion(15, 0);'

variant xarch-stdlib-old-clang-no-error driver/target/target-cxx-stdlib.cpp \
  '  if (hasCXXStdlibForEachArch() ||' '  if (true ||'

variant xarch-stdlib-libcxx-checks-lowest driver/target/target-cxx-stdlib.cpp \
  'if (archs[i].deploymentTarget < OSVersion(10, 7)) {' \
  'if (archs[0].deploymentTarget < OSVersion(10, 7)) {'

variant xarch-stdlib-missing-gcc-stops driver/target/target-cxx-stdlib.cpp \
  '        found = false;' '        return false;'

variant xarch-stdlib-always-xarch driver/target/target.cpp \
  $'  if (std::equal(argsOfArchs.begin() + 1, argsOfArchs.end(),\n                 argsOfArchs.begin())) {' \
  '  if (false) {'

variant xarch-stdlib-not-marked driver/target/target.cpp \
  '  addMaybeUnusedWrapperArgs(xarchArgs);' '  addWrapperArgs(xarchArgs);'

variant xarch-stdlib-separate-values driver/target/target.cpp \
  '        xarchArg = arg + args[++j];' '        xarchArg = arg;'

variant xarch-stdlib-plain-l driver/target/target.cpp \
  '        xarchArg = "-Wl,-l" + args[++j];' '        xarchArg = "-l" + args[++j];'

variant xarch-stdlib-plain-files driver/target/target.cpp \
  '        xarchArg = "-Wl," + arg;' '        xarchArg = arg;'

variant xarch-stdlib-gcc-first-arch driver/target/target-cxx-stdlib.cpp \
  $'    addGCCLibstdCXXArgs(commandLine, arch, dest);\n    return true;\n  case CXXStdlib::UNSET:' \
  $'    addGCCLibstdCXXArgs(commandLine, archs[0].arch, dest);\n    return true;\n  case CXXStdlib::UNSET:'

variant xarch-stdlib-raise-only-common driver/target/target.cpp \
  'if (std::count(cxxStdlibs.begin(), cxxStdlibs.end(), CXXStdlib::LIBCXX)) {' \
  'if (cxxStdlibs[0] == CXXStdlib::LIBCXX) {'

variant i386-max-sdk-10.14 tools/sdk.h \
  'return OSVersion(10, 13);' 'return OSVersion(10, 14);'

variant gcc-lgcc_s-for-new-sdk driver/target/target-cxx-stdlib.cpp \
  'if (sdk.version <= OSVersion(10, 13)) {' \
  'if (sdk.version <= OSVersion(99, 0)) {'

variant gcc-header-gets-no-compact-unwind driver/target/target.cpp \
  'if (!buildFlavor.isLLVM() && !commandLine.isGCH())' \
  'if (!buildFlavor.isLLVM())'

variant gcc-header-gets-static-runtime driver/target/target-cxx-stdlib.cpp \
  'if (!commandLine.isGCH() && useStaticGCCRuntime()) {' \
  'if (useStaticGCCRuntime()) {'

variant nostdlib-keeps-gcc-runtime driver/target/target-gcc.cpp \
  '  if (!noDefaultLibs) {' '  if (true) {'

variant nostdlib-keeps-libstdcxx driver/target/target-gcc.cpp \
  '  if (!noStdlibCXX) {' '  if (true) {'

variant nostdlibxx-ignored driver/target/target-gcc.cpp \
  'noDefaultLibs || hasOptionForArch(commandLine.noStdlibCXX, arch);' \
  'noDefaultLibs;'

variant nostdlibxx-as-nostdlib driver/commandopts.cpp \
  'if (!strcmp(name, "-nostdlib++"))' 'if (false)'

variant xarch-nostdlib-all-archs driver/commandopts.cpp \
  'addNoStandardLibs(opt.commandLine, entry->name, xarchArch);' \
  'addNoStandardLibs(opt.commandLine, entry->name, Arch::UNKNOWN_ARCH);'

variant gcc-libcxx-nostdlib-ignored driver/target/target-cxx-stdlib.cpp \
  '!hasOptionForArch(commandLine.noDefaultLibs, triple.arch)) {' 'true) {'

variant gcc-libcxx-nostdlibxx-ignored driver/target/target-cxx-stdlib.cpp \
  'if (!hasOptionForArch(commandLine.noStdlibCXX, triple.arch))' 'if (true)'

variant macports-pkgconfig-no-colon driver/target/target-macports.cpp \
  $'    if (!path.empty())\n      path += \':\';' \
  $'    if (!path.empty())\n      path += \' \';'

variant sw-vers-invalid-version-not-sdk programs/macos/sw_vers.cpp \
  'if (!osNum.isSet()) {' 'if (false) {'

variant xcodebuild-nonstring-kept programs/xcode/xcodebuild.cpp \
  'values.erase(root.keys[i]);' '(void)i;'

variant clang-10.16-threshold-13 driver/target/target.cpp \
  'if (isClang() && clangVersion < ClangVersion(11, 0) &&' \
  'if (isClang() && clangVersion < ClangVersion(13, 0) &&'

variant sdk14-macro-threshold-18 driver/target/target.cpp \
  'sdk.version >= OSVersion(14, 0) && clangVersion < ClangVersion(17, 0)' \
  'sdk.version >= OSVersion(14, 0) && clangVersion < ClangVersion(18, 0)'

#
# Running them
#

replace() { # file old new: the first occurrence of old becomes new
  local file=$1 old=$2 new=$3 content prefix suffix
  content=$(<"$file") || return 1

  if [[ $content != *"$old"* ]]; then
    return 1
  fi

  # Not ${content/"$old"/"$new"}: bash 3.2 and 4.2 keep the quotes of the
  # replacement, and bash 5.2 reads an & in it as the match.
  prefix=${content%%"$old"*}
  suffix=${content#*"$old"}
  printf '%s\n' "$prefix$new$suffix" > "$file"
}

# build <copy>: builds the tests of <copy>/src into <copy>/obj
build() {
  env -i "${cleanEnv[@]}" "$make" -C "$dir" -j"$2" SRC="$1/src" \
    OBJ="$1/obj" DATA="$work/data" all >"$1/build.log" 2>&1
}

# runTests <copy>: runs them, four at a time, as JOBS/4 variants run at
# once; prints the number of failed tests and the first one in the order of
# the names, which does not depend on the order in which the tests ended.
runTests() {
  env -i "${cleanEnv[@]}" "$1/obj/unit-tests" -j4 >"$1/test.log" 2>&1
  printf '%s\t%s\n' "$(grep -c '^\[  FAILED  \]' "$1/test.log")" \
    "$(grep '^\[  FAILED  \]' "$1/test.log" |
       sed -E 's/^\[  FAILED  \] \[ *[0-9]+\/[0-9]+\] //' | sort | head -n 1)"
}

# One variant, started by the script itself: mutate.sh --variant <index>
# <work>. Prints the line of the result and writes "found" or "gap" to
# <work>/status.<index>.
if [ "${1-}" = "--variant" ]; then
  i=$2
  work=$3
  name=${names[$i]}
  copy="$work/$name"
  # A copy that keeps the times of the files, so make rebuilds only what
  # the replacement changes.
  mkdir -p "$copy" &&
    cp -Rp "$work/base/src" "$work/base/obj" "$copy" || exit 1
  status=gap

  # The dependencies of the objects name the headers of the base build.
  case ${files[$i]} in
    *.h) rm -rf "$copy/obj" ;;
  esac

  if ! replace "$copy/src/${files[$i]}" "${olds[$i]}" "${news[$i]}"; then
    printf '%-42s %6s  %s\n' "$name" "-" "THE REPLACEMENT DOES NOT APPLY"
  elif ! build "$copy" 4; then
    printf '%-42s %6s  %s\n' "$name" "-" "THE BUILD FAILS"
    tail -5 "$copy/build.log" | sed 's/^/    /'
  else
    IFS=$'\t' read -r failing first < <(runTests "$copy")

    if [ "$failing" -eq 0 ]; then
      printf '%-42s %6s  %s\n' "$name" 0 "SURVIVED"
    else
      printf '%-42s %6s  %s\n' "$name" "$failing" "$first"
      status=found
    fi
  fi

  echo "$status" > "$work/status.$i"
  rm -rf "$copy"
  exit 0
fi

selected=()

for i in "${!names[@]}"; do
  if [ $# -eq 0 ]; then
    selected+=("$i")
    continue
  fi

  for want in "$@"; do
    if [ "$want" = "${names[$i]}" ]; then
      selected+=("$i")
    fi
  done
done

work=$(mktemp -d "${TMPDIR:-/tmp}/mutate.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT

# The unchanged sources: the build that each variant copies, and a run
# that must pass, so that a failure means that a test found the variant.
mkdir -p "$work/base"
cp -R "$src" "$work/base/src" && rm -rf "$work/base/src/obj" || exit 1

if ! build "$work/base" "$jobs"; then
  echo "mutate.sh: the build of the unchanged sources fails:" 1>&2
  tail -5 "$work/base/build.log" 1>&2
  exit 1
fi

IFS=$'\t' read -r failing first < <(runTests "$work/base")

if [ "$failing" -ne 0 ]; then
  echo "mutate.sh: $failing tests fail without a variant, first: $first" 1>&2
  exit 1
fi

parallel=$((jobs / 4))
[ "$parallel" -ge 1 ] || parallel=1

printf '%-42s %6s  %s\n' variant failing "first failing test"

# Each variant writes its result to a file of its own; they are printed in
# the order of the list.
printf '%s\n' "${selected[@]}" |
  xargs -P "$parallel" -I{} sh -c '"$0" --variant "$1" "$2" > "$2/result.$1"' \
    "$self" {} "$work"

total=0
killed=0

for i in "${selected[@]}"; do
  total=$((total + 1))
  cat "$work/result.$i"

  if [ "$(cat "$work/status.$i" 2>/dev/null)" = found ]; then
    killed=$((killed + 1))
  fi
done

echo
echo "$killed of $total variants found by the tests"
[ "$killed" -eq "$total" ]
