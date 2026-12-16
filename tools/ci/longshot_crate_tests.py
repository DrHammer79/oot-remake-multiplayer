#!/usr/bin/env python3
"""Longshot's own Rust crate tests on our patched tree (row tooling-ci-longshot-crates-0144).

  python3 -I tools/ci/longshot_crate_tests.py <patched Longshot source> --patches hookshot/patches-v4 --cache <folder>
         [--work <folder>] [--jobs N] [--list]

Runs `cargo test -p <crate>` for crash and for every Longshot crate a patch of --patches touches (the paths in its
diff headers: builder/crates/<dir>/ or game/crates/<dir>/), one crate per invocation (modtool turns on features the game's
crates must not see, so crates are never unified), with the pinned Rust and the crates Cargo.lock pins, offline, as
Longshot's own scripts/longshot_builder.py packages (same toolchain, linker, sysroot, shaderc). Every crate is run even
when an earlier one fails; exits 1 if any failed, naming each one. --list prints the crates and runs nothing.
Python's standard library only (plus Longshot's scripts/, put on the path here)."""
import argparse
import glob
import os
import re
import shutil
import sys

ALWAYS = ("crash",)
# Upstream tests left out by name (cargo test's --skip), each with the reason it is no patch of ours: a test that fails
# on the unpatched pin too, or one that fails by the runner's timing. fix-ci-longshot-crates-tests-0144; re-check each at
# a new PIN-v4 (drop the entry once upstream fixed it).
SKIP = {
    "modtool": [
        ("testing_game::tests::a_system_mod_inspects_the_mods_beside_it_and_its_controls_are_listed",
         "stale upstream at the pin: Longshot 5d1c896db raised script::limits::MOD_FRAME_FAULT_NS from 8 to 50 ms and "
         "left this test's budgetUsed at 0.25 (2 ms of 8; 0.04 of 50); no patch touches game/crates/script or "
         "services/inspect.rs"),
    ],
    "build-driver": [
        ("folder::tests::an_install_with_a_base_links_the_files_that_are_the_bases",
         "upstream timing: the base's data/b is rewritten at the same size inside one mtime tick of its install, so its "
         "stat still matches the note and it is linked, (2, 2) for (2, 1) (Build full 49819041015; passed in "
         "49825125528); our patches touch only build-driver's bug_report.rs"),
    ],
}
DIR_RE = re.compile(r"^(?:---|\+\+\+) [ab]/((?:builder|game)/crates/[^/\s]+)/")
NAME_RE = re.compile(r"^name\s*=\s*\"([^\"]+)\"", re.M)


def touched_dirs(patch_dir):
    """The crate folders (builder/crates/<dir>, crates/<dir>) any patch in patch_dir has a diff header in, sorted"""
    found = set()
    for path in sorted(glob.glob(os.path.join(patch_dir, "*.patch"))):
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = DIR_RE.match(line)
                if m:
                    found.add(m.group(1))
    return sorted(found)


def package_name(source, folder):
    """The [package] name in folder's Cargo.toml, or None when the folder has none (a crate the patch adds is there
    after patching; a missing one is a pin the patches no longer fit)"""
    toml = os.path.join(source, folder, "Cargo.toml")
    if not os.path.isfile(toml):
        return None
    with open(toml, encoding="utf-8") as f:
        text = f.read()
    package = text.split("[package]", 1)
    if len(package) < 2:
        return None
    m = NAME_RE.search(package[1])
    return m.group(1) if m else None


def crates(source, patch_dir):
    """(names to test, folders without a Cargo.toml): crash first, then what the patches touch"""
    names, missing = [], []
    for folder in ["builder/crates/" + c for c in ALWAYS] + touched_dirs(patch_dir):
        name = package_name(source, folder)
        if name is None:
            missing.append(folder)
        elif name not in names:
            names.append(name)
    return names, missing


def llvm_path(llvm_bin, work, path):
    """(PATH for the tests, whether LONGSHOT_NO_CLANG=1): tools.lock's llvm first, with an lld-link beside it.

    The tests that compile or link for real take the first "clang" on PATH and say LONGSHOT_NO_CLANG=1 only when there
    is none (build-compile's toolchain and prepare tests, longshot-builder's site_hooks). The ubuntu-22.04 runner HAS
    one, /usr/bin/clang 14: it cannot read the site hooks' opaque-pointer IR ("expected type", Build full 49795029657)
    and has no lld, so the switch alone never applies. tools.lock's llvm (clang + ld.lld: the packager's own) goes in
    front, and the Windows link's lld-link (clang -fuse-ld=lld for an msvc target; the bundle has none, posix_spawn
    failed in 49825125528) is its ld.lld by that name: lld picks its flavour by the name it is run as. A bundle with no
    clang or no ld.lld: the PATH as it was, and the switch."""
    clang, lld = (shutil.which(n, path=llvm_bin) for n in ("clang", "ld.lld"))
    if clang is None or lld is None:
        print("longshot_crate_tests: no clang and ld.lld in %s: LONGSHOT_NO_CLANG=1" % llvm_bin)
        return path, True
    alias = os.path.join(work, "lld-link-bin")
    os.makedirs(alias, exist_ok=True)
    link = os.path.join(alias, "lld-link")
    if not os.path.lexists(link):
        os.symlink(os.path.realpath(lld), link)
    print("longshot_crate_tests: clang, ld.lld from %s, lld-link -> %s" % (llvm_bin, os.path.realpath(lld)))
    return os.pathsep.join([llvm_bin, alias, path]), False


def cargo_env(lb, rt, cache, work):
    """The environment and cargo path of longshot_builder.cmd_packager (pinned Rust, offline crates, tools.lock's clang
    against its sysroot), for tests: same linker and shaderc, so what links in the packager links here"""
    triple = lb.TARGETS["linux"]
    tools = os.path.join(cache, "link-tools")
    linker = os.path.join(lb.lock_tool("llvm", "linux-x64", os.path.join(tools, "llvm"), cache), "bin", "clang")
    sysroot = lb.lock_tool("sysroot", "linux-x64", os.path.join(tools, "sysroot"), cache)
    bin_dir = rt.toolchain(cache, "linux")
    home = lb.offline_cargo_home(cache, work)
    under = triple.replace("-", "_")
    flags, cxx = lb.linux_link(linker, sysroot, work, under)
    env = dict(os.environ)
    path, no_clang = llvm_path(os.path.dirname(linker), work, env.get("PATH", ""))
    if no_clang:
        env["LONGSHOT_NO_CLANG"] = "1"
    env.update({
        "PATH": os.pathsep.join([bin_dir, path]),
        "RUSTC": os.path.join(bin_dir, "rustc"),
        "CARGO_HOME": home,
        "CARGO_TARGET_DIR": os.path.join(work, "target"),
        "CARGO_TARGET_%s_LINKER" % under.upper(): linker,
        "CXXSTDLIB_" + under: "",
        "SHADERC_LIB_DIR": lb.shaderc_lib("linux", cache),
        "CARGO_PROFILE_TEST_DEBUG": "false",
        "CARGO_PROFILE_DEV_DEBUG": "false",
        "CARGO_ENCODED_RUSTFLAGS": "\x1f".join(["-C", "link-arg=-Wl,--build-id=none"] + flags),
    })
    env.update(cxx)
    for k in ("RUSTUP_TOOLCHAIN", "CARGO_BUILD_TARGET", "RUSTFLAGS"):
        env.pop(k, None)
    return os.path.join(bin_dir, "cargo"), triple, env


def cargo_cmd(cargo, name, triple, jobs=0):
    """The cargo test command of crate name: SKIP's tests of it left out by their exact names"""
    cmd = [cargo, "test", "--locked", "--offline", "-p", name, "--target", triple] + (
        ["--jobs", str(jobs)] if jobs else [])
    skips = sum((["--skip", test] for test, _ in SKIP.get(name, [])), [])
    return cmd + (["--", "--exact"] + skips if skips else [])


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("source", help="Longshot's source with our patches applied")
    p.add_argument("--patches", default="hookshot/patches-v4")
    p.add_argument("--cache", default="")
    p.add_argument("--work", default="")
    p.add_argument("--jobs", type=int, default=0)
    p.add_argument("--list", action="store_true")
    a = p.parse_args(argv)
    source = os.path.abspath(a.source)
    names, missing = crates(source, a.patches)
    for folder in missing:
        print("longshot_crate_tests: %s has no Cargo.toml in the patched tree (skipped)" % folder)
    print("longshot_crate_tests: %d crates: %s" % (len(names), " ".join(names)), flush=True)
    if a.list:
        return 0
    if not names or "crash" not in names:
        print("::error::no crash crate in the patched tree: the pin and the patches no longer fit")
        return 1
    if not a.cache:
        print("--cache is needed to run")
        return 2
    import subprocess
    sys.path.insert(0, os.path.join(source, "scripts"))
    import longshot_builder as lb  # noqa: E402
    import rust_toolchain as rt  # noqa: E402
    cache = os.path.abspath(a.cache)
    work = os.path.abspath(a.work or cache + "-work")
    cargo, triple, env = cargo_env(lb, rt, cache, work)
    failed = []
    for name in names:
        for test, why in SKIP.get(name, []):
            print("longshot_crate_tests: %s: %s left out: %s" % (name, test, why))
        cmd = cargo_cmd(cargo, name, triple, a.jobs)
        print("::group::cargo test -p %s" % name, flush=True)
        code = subprocess.run(cmd, cwd=source, env=env).returncode
        print("::endgroup::", flush=True)
        if code:
            failed.append(name)
            print("::error::cargo test -p %s failed (exit %d)" % (name, code), flush=True)
    print("longshot_crate_tests: %d of %d crates passed%s" % (
        len(names) - len(failed), len(names), "; FAILED: " + " ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
