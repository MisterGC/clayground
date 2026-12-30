#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""quest-run --for, which builds the headset app that fits a package of the
Dojo (#788), on a repository and packages made for it. git is the real one;
Qt, the Android tools and the build are stand-ins (desk.py), so what the real
app says of itself is not covered here.

    python3 tools/quest-run/tests/run_quest_for_tests.py
"""

import io
import os
import subprocess
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from desk import FAILED, Desk, check  # noqa: E402
import quest_run as Q  # noqa: E402

LICENSES = '''import os, sys
if os.path.exists(%r): sys.exit("licenses.py: no text of plog")
'''


def git(desk, *args, cwd="project"):
    return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com",
                           "-c", "commit.gpgsign=false", *args], cwd=desk.path(cwd), env=desk.env,
                          check=True, capture_output=True, text=True).stdout.strip()


def commit(desk, version):
    desk.file("project/VERSION", version + "\n")
    git(desk, "add", ".")
    git(desk, "commit", "-q", "-m", version)
    return git(desk, "rev-parse", "HEAD")


def repository(desk):
    """The commits of two states of the code; the later one is checked out."""
    desk.file("project/CMakeLists.txt", "xr_live:development\n")
    desk.file("project/.gitignore", "build*\n")
    desk.file("project/tools/session/commit.cmake")
    desk.file("project/cmake/clay_app/licenses.py", LICENSES % desk.path("no-text"))
    git(desk, "init", "-q")
    return commit(desk, "2026.16"), commit(desk, "2026.17")


def package(desk, says, name="ClaygroundDojo-windows-x64.zip", wrapped=False):
    held = io.BytesIO()
    with zipfile.ZipFile(held, "w") as z:
        z.writestr("ClaygroundDojo/claydojo.exe", "x")
        if says is not None:
            z.writestr("ClaygroundDojo/commit.txt", says)
    if wrapped:
        inner, held = held.getvalue(), io.BytesIO()
        with zipfile.ZipFile(held, "w") as z:
            z.writestr("ClaygroundDojo-windows-x64.zip", inner)
    with open(desk.path(name), "wb") as f:
        f.write(held.getvalue())
    return desk.path(name)


ROOT = "project/build-quest/for-dojo/"

with Desk(devices=[]) as desk:
    old, new = repository(desk)
    code, result, err = desk.result("--for", package(desk, old + "\n"))
    check("a package's zip: exit 0, without a headset", code == 0 and result["ok"], str(result) + err)
    apk = desk.path(ROOT + f"xr_live-2026.16-{old[:8]}.apk")
    check("the app is of the commit it names, not of the one checked out",
          result["build"]["commit"] == old and result["build"]["apk"] == apk and os.path.isfile(apk), str(result))
    check("Android gets the version and the commit",
          f"-DCLAY_QUEST_VERSION_NAME=2026.16-{old[:8]}" in desk.calls()
          and result["app"]["version"] == f"2026.16-{old[:8]}", desk.calls())
    check("signed with the same key as every other", "dev-keys/quest-dev.keystore" in desk.calls(), desk.calls())
    check("this checkout stays as it is", git(desk, "rev-parse", "HEAD") == new
          and git(desk, "status", "--porcelain") == "" and "for-dojo" not in git(desk, "worktree", "list"))
    check("no adb was asked for a headset", "devices" not in desk.calls(), desk.calls())
    first = result["app"]["version_code"]

    code, result, err = desk.result("--for", package(desk, new + "\n", "github.zip", wrapped=True))
    check("the zip as GitHub hands it out, in another one", code == 0 and result["build"]["commit"] == new,
          str(result) + err)
    check("a later app has a higher version code, also in the same minute",
          result["app"]["version_code"] > first, f"{first}, {result['app']['version_code']}")
    second = result["app"]["version_code"]
    code, result, err = desk.result("--for", old[:10])
    check("a commit by its short hash, back to the older one", code == 0 and result["build"]["commit"] == old,
          str(result) + err)
    check("which still installs over the later one", result["app"]["version_code"] > second, str(result))
    desk.file("unpacked/ClaygroundDojo/commit.txt", new + "\r\n")
    for folder in ("unpacked", "unpacked/ClaygroundDojo"):
        code, result, err = desk.result("--for", desk.path(folder))
        check(f"the unpacked folder, {folder}", code == 0 and result["build"]["commit"] == new, str(result) + err)

    built = desk.calls().count("--build ")
    git(desk, "rm", "-q", "tools/session/commit.cmake")
    early = commit(desk, "2020.1")
    code, result, _ = desk.result("--for", early)
    check("a commit from before apps said it: exit 2, and why", code == 2 and "from before" in result["error"],
          str(result))
    for name, what, words in (
            ("with changes in no commit", package(desk, new + " with changes\n", "1.zip"), "in no commit"),
            ("from source without git", package(desk, "unknown\n", "2.zip"), "unknown"),
            ("that names none", package(desk, None, "3.zip"), "no commit.txt"),
            ("that names something else", package(desk, "--upload-pack=touch x\n", "4.zip"), "does not say which"),
            ("that is not there", desk.path("nowhere.zip"), "no package of the Dojo"),
            ("whose commit nobody has", package(desk, "0" * 40 + "\n", "5.zip"), "no origin")):
        code, result, _ = desk.result("--for", what)
        check(f"a package {name}: exit 2, and why", code == 2 and words in result["error"], str(result))
    check("and nothing is built for any", desk.calls().count("--build ") == built)
    desk.file("no.zip", "no zip")
    check("a file that is no zip: exit 2", desk.run("--for", desk.path("no.zip"))[0] == 2)
    desk.file("no-text")
    code, result, _ = desk.result("--for", new)
    check("an app without a licence text is not handed out: exit 4",
          code == 4 and "licence texts" in result["error"], str(result))

# A commit that only the origin has
with Desk(devices=[]) as desk:
    old, new = repository(desk)
    git(desk, "clone", "-q", "--bare", ".", desk.path("origin.git"))
    git(desk, "remote", "add", "origin", "file://" + desk.path("origin.git"))
    git(desk, "clone", "-q", desk.path("origin.git"), desk.path("other"))
    desk.file("other/VERSION", "2026.18\n")
    git(desk, "commit", "-q", "-a", "-m", "elsewhere", cwd="other")
    git(desk, "push", "-q", "origin", "HEAD", cwd="other")
    elsewhere = git(desk, "rev-parse", "HEAD", cwd="other")
    code, result, err = desk.result("--for", elsewhere)
    check("a commit that is not here comes from the origin", code == 0 and result["build"]["commit"] == elsewhere,
          str(result) + err)
    code, result, _ = desk.result("--for", "0" * 40)
    check("one that is not there either: exit 2, and why", code == 2 and "no branch and no tag" in result["error"],
          str(result))

    # The origin hands this one out when asked for it, as GitHub does for pull
    # requests, but no branch and no tag has it
    git(desk, "checkout", "-q", "--detach", cwd="other")
    git(desk, "commit", "-q", "--allow-empty", "-m", "loose", cwd="other")
    loose = git(desk, "rev-parse", "HEAD", cwd="other")
    git(desk, "push", "-q", "origin", "HEAD:refs/pull/7/head", cwd="other")
    git(desk, "config", "uploadpack.allowAnySHA1InWant", "true", cwd="origin.git")
    built = desk.calls().count("cmake ")

    def refused(name):
        code, result, _ = desk.result("--for", package(desk, loose + "\n", "loose.zip"))
        head = git(desk, "rev-parse", "HEAD", cwd=ROOT + "source")
        check(name + ": exit 2, nothing checked out, configured or built",
              code == 2 and "no branch and no tag" in result["error"] and head == elsewhere
              and desk.calls().count("cmake ") == built, str(result))

    refused("a commit that the origin has on no branch or tag")
    git(desk, "fetch", "-q", "origin", "refs/pull/7/head:refs/remotes/origin/pr/7")
    refused("the same when it was fetched into this repository")
    git(desk, "push", "-q", "origin", "HEAD:refs/tags/v1", cwd="other")
    code, result, err = desk.result("--for", loose)
    check("with a tag there it is built", code == 0 and result["build"]["commit"] == loose, str(result) + err)

with Desk(devices=[], says="0" * 40 + "\n") as desk:
    old, new = repository(desk)
    code, result, _ = desk.result("--for", old)
    check("an app that says another commit is not handed out: exit 4", code == 4 and "says: 000" in result["error"],
          str(result))
    for more in (["my_room"], ["--sbx", "x.qml"], ["--wifi"], ["--seconds", "2"], ["--", "x"]):
        check(f"--for goes with no {more[0]}", desk.run("--for", old, *more)[0] == 2)

check("the version code stays within what Android takes", 260000000 < Q.version_code_now() <= 2100000000)

print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
