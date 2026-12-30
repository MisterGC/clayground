#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Puts the licence texts of everything in a package into it: a folder for Windows
(#786) or macOS (#808), or an Android app (#788).

  licenses.py --package <dir> --system windows|macos
              --qt-sbom <Qt kit>/sbom [--text <name>|<file>]...
  licenses.py --android <dir> --qt-sbom <Qt kit>/sbom [--text <name>|<file>]...
  licenses.py --check <apk> --app <name> [--needs <name>]...

The first is run by package.cmake for a clay_app_package(... LICENSES), the
second by the build of an Android package (clay_app), before the package is
made: its texts lie in it as assets/licenses, and <dir> is that folder. They
write, the first into <package>/licenses:

  README.txt      which file of the package comes from whom, under what
                  licence, and where the sources are; for Android the kinds of
                  files, as Qt's tool chooses them later
  Qt.txt          what others wrote and Qt has in it, with their copyright
  <name>.txt      the licence of a library Clayground brings (--text, from the
                  global property CLAY_LICENSE_TEXTS)
  texts/<id>.txt  the licence texts the other files name, by their SPDX id

What Qt has in it comes from the parts lists (SPDX) Qt ships in its kit, so a
new Qt changes the files by itself. The texts are in licenses/ beside this
script, from https://github.com/spdx/license-list-data (v3.27.0).

It fails when a program or library of the package belongs to nobody it knows, or a
licence has no text here: a package that leaves one out says nothing about it.
For an Android app --check says that afterwards, of the finished package.
"""

import argparse
import glob
import json
import os
import re
import shutil
import sys
import zipfile

TEXTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "licenses")

QT = "Qt"
CLAYGROUND = "Clayground"
MICROSOFT = "Microsoft"

# What Windows packages hold besides Qt's, Clayground's and the libraries that
# come with a --text: file name, whose it is, licence, copyright, source.
OTHERS = [
    (r"(avcodec|avformat|avutil|swresample|swscale)-\d+\.dll", "FFmpeg", "LGPL-2.1-or-later",
     "Copyright (c) the FFmpeg developers", "https://ffmpeg.org"),
    (r"lib(crypto|ssl)-3(-x64)?\.dll", "OpenSSL 3", "Apache-2.0",
     "Copyright (c) The OpenSSL Project Authors", "https://www.openssl.org"),
    (r"opengl32sw\.dll", "Mesa 3D, with LLVM", "MIT AND Apache-2.0 WITH LLVM-exception",
     "Copyright (C) 1999-2007 Brian Paul and the Mesa authors", "https://www.mesa3d.org"),
    (r"dxcompiler\.dll", "DirectX Shader Compiler", "NCSA",
     "Copyright (c) 2003-2015 University of Illinois at Urbana-Champaign, "
     "Copyright (c) Microsoft Corporation",
     "https://github.com/microsoft/DirectXShaderCompiler"),
    (r"(dxil|d3dcompiler_47|(vcruntime|msvcp|vcomp|concrt)\d+(_\w+)?)\.dll", MICROSOFT, None,
     "Copyright (c) Microsoft Corporation",
     "Visual Studio's and the Windows SDK's list of files that may be passed on"),
]

# The same for macOS, where Microsoft has nothing in it
MACOS_OTHERS = [
    (r"lib(avcodec|avformat|avutil|swresample|swscale)(\.\d+)+\.dylib", *OTHERS[0][1:]),
    (r"lib(crypto|ssl)\.3\.dylib", *OTHERS[1][1:]),
]

# The same for an Android app. What is Java or Kotlin has no file name of its
# own there: it is all in classes.dex.
APACHE = "Apache-2.0"
ANDROID_OTHERS = [
    (r"lib(avcodec|avformat|avutil|swresample|swscale)\.so", "FFmpeg", "LGPL-2.1-or-later",
     "Copyright (c) the FFmpeg developers", "https://ffmpeg.org"),
    (r"libc\+\+_shared\.so", "LLVM's C++ library, from the Android NDK",
     "Apache-2.0 WITH LLVM-exception", "Copyright (c) the LLVM Project contributors", "https://libcxx.llvm.org"),
    (None, "AndroidX", APACHE, "Copyright (C) The Android Open Source Project",
     "https://developer.android.com/jetpack/androidx (androidx.* in classes.dex)"),
    (None, "Kotlin and kotlinx.coroutines", APACHE,
     "Copyright JetBrains s.r.o. and Kotlin Programming Language contributors",
     "https://github.com/JetBrains/kotlin, https://github.com/Kotlin/kotlinx.coroutines "
     "(kotlin.*, kotlinx.*, org.jetbrains.*, org.intellij.* in classes.dex)"),
    (None, "JSpecify, and ListenableFuture of Guava", APACHE,
     "Copyright The JSpecify Authors, Copyright (C) The Guava Authors",
     "https://github.com/jspecify/jspecify, https://github.com/google/guava "
     "(org.jspecify.*, com.google.common.* in classes.dex)"),
]
ANDROID_QT = r"lib(Qt6|plugins_|qml_Qt).*\.so"

# In Qt's parts lists, but in no package: Qt's own build and its test library
NOT_SHIPPED = ("Bootstrap", "Test_", "TestInternals", "Platform_")

# Offered by Qt beside the open ones, and not what is used here
COMMERCIAL = "LicenseRef-Qt-Commercial"


class Problem(Exception):
    pass


def licence_ids(expression):
    return [i for i in re.findall(r"[\w.+-]+", expression or "") if i not in ("AND", "OR", "WITH")]


def text_name(spdx_id):
    """"GPL-3.0-only" and "GPL-3.0-or-later" have one text."""
    return re.sub(r"-(only|or-later)$", "", spdx_id)


class QtParts:
    """What the parts lists say."""

    def __init__(self, sbom_dir):
        self.version = ""
        self.gpl_only = set()       # modules and programs without an LGPL choice, "Quick3D"
        self.tools = set()          # Qt's programs, "qsb"
        self.others = {}            # (name, version) -> licence, copyright, use
        self.texts = {}             # licences no SPDX list has -> text
        lists = sorted(f for f in glob.glob(os.path.join(sbom_dir, "*.spdx.json"))
                       if not f.endswith(".source.spdx.json"))
        if not lists:
            raise Problem(f"no parts lists of Qt (*.spdx.json) in {sbom_dir}")
        for path in lists:
            with open(path, encoding="utf-8") as f:
                self.read(json.load(f))

    def read(self, document):
        for e in document.get("hasExtractedLicensingInfos", []):
            self.texts[e["licenseId"]] = e["extractedText"]
        for p in document["packages"]:
            name, licence = p["name"], p.get("licenseConcluded") or "NOASSERTION"
            if COMMERCIAL in licence:
                if name == "Core":
                    self.version = p["versionInfo"]
                kind = p.get("primaryPackagePurpose")
                if kind == "APPLICATION":
                    self.tools.add(name)
                if "LGPL" not in licence:
                    self.gpl_only.add(name)
                continue
            # Without a licence: the module itself, tools of the build, and
            # libraries of the system
            if licence == "NOASSERTION" or name.startswith(NOT_SHIPPED):
                continue
            said = dict(re.findall(r"^ *(Name|Qt usage): (.*)$", p.get("comment", ""), re.M))
            version = p.get("versionInfo", "")
            key = (said.get("Name", name), "" if version == "unknown" else version)
            self.others[key] = (licence, p.get("copyrightText", ""), said.get("Qt usage", ""))


class Windows:
    """How a package for Windows looks: which files are programs and libraries, and
    what they are called."""
    others, slash = OTHERS, "\\"
    newline = "\r\n"                # whoever opens a text is on Windows
    module = r"Qt6(\w+)\.dll"

    @staticmethod
    def is_binary(path):
        return path.lower().endswith((".dll", ".exe"))

    @staticmethod
    def stem(name):
        return os.path.splitext(name)[0]


class MacOS:
    others, slash, newline = MACOS_OTHERS, "/", "\n"
    module = r"Qt(\w+)"             # in Frameworks/Qt<module>.framework

    @staticmethod
    def is_binary(path):
        if os.path.islink(path):
            return False
        with open(path, "rb") as f:
            return f.read(4) in (b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe")

    @staticmethod
    def stem(name):
        return re.sub(r"^lib|(\.\d+)*\.dylib$", "", name)


SYSTEMS = {"windows": Windows, "macos": MacOS}


def qt_part(rel, system):
    """The name that Qt's parts lists have for a file: "Quick3D", "qsb"."""
    name = os.path.basename(rel)
    module = re.fullmatch(system.module, name)
    return module.group(1) if module else system.stem(name)


def owner(rel, names, qt, system):
    """Whose a file is: one of the names above, one of the others or of --text."""
    folder, name = os.path.split(rel)
    for pattern, who, *_ in system.others:
        if re.fullmatch(pattern, name, re.I):
            return who
    stem = system.stem(name)
    # "Box2Dplugin.dll" in qml/ belongs to Box2D
    base = re.sub(r"plugin$", "", stem).lower()
    for text in names:
        if base == text.lower() or base in LIBRARIES.get(text, ()):
            return text
    if re.match(r"clay", stem, re.I):
        return CLAYGROUND
    # Its QML modules lie in qml/Qt..., and every other folder is one that
    # the deploy tool made for a kind of Qt's plugins. macOS has them all in
    # one, and Frameworks has libraries of anybody
    top = folder.split("/")[0]
    if (re.fullmatch(system.module, name) or (not folder and stem in qt.tools)
            or re.match(r"qml/Qt", folder) or (top and top not in ("qml", "Frameworks"))):
        return QT
    return None


# The files of a library that are not called what it is called
LIBRARIES = {
    "libdatachannel": ("datachannel",),
    "llama.cpp": ("llama", "ggml", "ggml-base", "ggml-cpu", "ggml-metal"),
}


def write(path, text, newline):
    with open(path, "w", encoding="utf-8", newline=newline) as f:
        f.write(text.rstrip() + "\n")


def collect(package, qt, texts, app_files, system):
    """The texts of a package that is a folder; its files by their owner."""
    files, unknown = {}, []
    for folder, _, names in os.walk(package):
        for name in sorted(names):
            if not system.is_binary(os.path.join(folder, name)):
                continue
            rel = os.path.relpath(os.path.join(folder, name), package).replace("\\", "/")
            who = CLAYGROUND if rel in app_files else owner(rel, texts, qt, system)
            if who is None:
                unknown.append(rel)
            else:
                files.setdefault(who, []).append(rel)
    if unknown:
        raise Problem("whose are these files? licenses.py does not know: " + ", ".join(sorted(unknown)))

    wanted = {"GPL-3.0-only", "LGPL-3.0-only"}
    about = readme(files, qt, texts, wanted, system)
    write_texts(os.path.join(package, "licenses"), about, qt, texts, wanted, system.slash, system.newline)
    return files


def write_texts(out, about, qt, texts, wanted, slash, newline):
    """README.txt, Qt.txt and every text that they or --text name."""
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(os.path.join(out, "texts"))
    for who, path in texts.items():
        if not os.path.isfile(path):
            raise Problem(f"the licence of {who} is not in {path}")
        with open(path, encoding="utf-8", errors="replace") as f:
            text = f.read()
        # A library that is one file has its licence at the top of it
        if path.endswith((".h", ".hpp")):
            comment = re.match(r"\s*/\*(.*?)\*/", text, re.S)
            if not comment:
                raise Problem(f"{path} does not begin with the licence of {who}")
            text = re.sub(r"^ ?\* ?", "", comment.group(1), flags=re.M).strip()
        write(os.path.join(out, who + ".txt"), text, newline)

    write(os.path.join(out, "Qt.txt"), qt_file(qt, wanted, slash), newline)
    write(os.path.join(out, "README.txt"), about, newline)

    missing = []
    for spdx_id in sorted(wanted):
        target = os.path.join(out, "texts", text_name(spdx_id) + ".txt")
        source = os.path.join(TEXTS, text_name(spdx_id) + ".txt")
        if spdx_id in qt.texts:
            write(target, qt.texts[spdx_id], newline)
        elif os.path.isfile(source):
            with open(source, encoding="utf-8") as f:
                write(target, f.read(), newline)
        else:
            missing.append(spdx_id)
    if missing:
        raise Problem(f"no text in {TEXTS} for: " + ", ".join(missing))


def qt_file(qt, wanted, slash):
    lines = [f"What others wrote and Qt {qt.version} has in it",
             "",
             "From the parts lists that come with Qt. They are about all of Qt, so some of",
             f"this may not be in this package. The licences are in texts{slash} by their short name.",
             ""]
    for (name, version), (licence, copyright_text, use) in sorted(qt.others.items(),
                                                                  key=lambda kv: kv[0][0].lower()):
        wanted.update(licence_ids(licence))
        lines += ["-" * 72, f"{name} {version}".strip(), f"Licence: {licence}"]
        if use:
            lines.append(use)
        lines += ["", copyright_text.strip(), ""]
    return "\n".join(lines)


def readme(files, qt, texts, wanted, system):
    slash = system.slash
    strict = sorted(f for f in files.get(QT, []) if qt_part(f, system) in qt.gpl_only)
    if any(qt_part(f, system) in qt.tools for f in strict):
        wanted.add("Qt-GPL-exception-1.0")
    series = ".".join(qt.version.split(".")[:2])
    lines = ["The licences of what is in this folder",
             "",
             "Clayground is under the MIT licence. This folder also has libraries of others.",
             ""]
    if strict:
        lines += ["Some parts of Qt are offered under the GNU General Public License 3 and not under",
                  "the LGPL, Qt Quick 3D above all. They are in here, so this folder as a whole may be",
                  f"passed on under the terms of the GPL 3: texts{slash}GPL-3.0.txt.", ""]
    lines += ["Where the sources are:",
              f"- Qt {qt.version}: https://download.qt.io/archive/qt/{series}/{qt.version}/single/",
              "- Clayground, and which version of the other libraries it takes from where:",
              "  https://github.com/MisterGC/clayground",
              ""]

    def entry(who, licence, more=()):
        lines.extend(["-" * 72, who, f"Licence: {licence}", *more])
        lines.extend("  " + f.replace("/", slash) for f in files.get(who, []))
        lines.append("")

    entry(CLAYGROUND, "MIT, Clayground.txt")
    entry(QT, f"LGPL-3.0-only, texts{slash}LGPL-3.0.txt",
          ["Copyright (C) The Qt Company Ltd. and other contributors.",
           "What others wrote and is in it: Qt.txt"]
          + ([f"Only under GPL-3.0-only, texts{slash}GPL-3.0.txt:", *("  " + f.replace("/", slash) for f in strict),
              "All of it:"] if strict else []))
    for _, who, licence, copyright_text, source in system.others:
        if who not in files:
            continue
        if licence:
            wanted.update(licence_ids(licence))
            entry(who, f"{licence}, in texts{slash}", [copyright_text, source])
        else:
            entry(who, "no free software. Microsoft lets programs bring these files along.",
                  [copyright_text, source])
    for who in sorted(texts, key=str.lower):
        if who != CLAYGROUND:
            entry(who, f"{who}.txt",
                  [] if who in files else ["Part of the files of Clayground or of another library."])
    return "\n".join(lines)


def android_readme(qt, texts, wanted):
    """The same for an Android app, whose files are not chosen yet."""
    series = ".".join(qt.version.split(".")[:2])
    lines = ["The licences of what is in this app",
             "",
             "Clayground is under the MIT licence. This app also has libraries of others.",
             "",
             "Some parts of Qt are offered under the GNU General Public License 3 and not under",
             "the LGPL, Qt Quick 3D above all. They are in here, so this app as a whole may be",
             "passed on under the terms of the GPL 3: texts/GPL-3.0.txt.",
             "",
             "Where the sources are:",
             f"- Qt {qt.version}: https://download.qt.io/archive/qt/{series}/{qt.version}/single/",
             "- Clayground, and which version of the other libraries it takes from where:",
             "  https://github.com/MisterGC/clayground",
             ""]

    def entry(who, licence, more=()):
        lines.extend(["-" * 72, who, f"Licence: {licence}", *more, ""])

    entry(CLAYGROUND, "MIT, Clayground.txt")
    entry(QT, "LGPL-3.0-only, texts/LGPL-3.0.txt, some parts GPL-3.0-only, texts/GPL-3.0.txt",
          ["Copyright (C) The Qt Company Ltd. and other contributors.",
           "What others wrote and is in it: Qt.txt", "  libQt6*.so, libplugins_*.so, libqml_Qt*.so"])
    for _, who, licence, copyright_text, source in ANDROID_OTHERS:
        wanted.update(licence_ids(licence))
        entry(who, f"{licence}, in texts/", [copyright_text, source])
    for who in sorted(texts, key=str.lower):
        if who != CLAYGROUND:
            entry(who, f"{who}.txt", ["Built into the app's own library."])
    return "\n".join(lines)


def check(apk, app, needs):
    """That a finished Android package has a text for all that is in it."""
    with zipfile.ZipFile(apk) as z:
        names = set(z.namelist())
        top = "assets/licenses/"
        if top + "README.txt" not in names:
            raise Problem(f"{apk} has no licence texts")
        about = z.read(top + "README.txt").decode("utf-8")
    missing = [n for n in ("Qt", CLAYGROUND, "texts/GPL-3.0", "texts/LGPL-3.0", *needs)
               if f"{top}{n}.txt" not in names]
    # What README.txt names has to be there as well
    missing += [n for n in re.findall(r"^Licence: ([^,\n]+)\.txt$", about, re.M) if f"{top}{n}.txt" not in names]
    if missing:
        raise Problem(f"{apk} has no licence text of: " + ", ".join(sorted(set(missing))))
    libraries = sorted(n for n in names if n.startswith("lib/") and n.endswith(".so"))
    unknown = []
    for path in libraries:
        name = os.path.basename(path)
        if not (re.fullmatch(rf"lib{re.escape(app)}_[\w-]+\.so", name) or re.fullmatch(ANDROID_QT, name)
                or any(pattern and re.fullmatch(pattern, name) for pattern, *_ in ANDROID_OTHERS)):
            unknown.append(path)
    if unknown:
        raise Problem("whose are these files? licenses.py does not know: " + ", ".join(unknown))
    return len(libraries), len([n for n in names if n.startswith(top)])


def main():
    ap = argparse.ArgumentParser()
    what = ap.add_mutually_exclusive_group(required=True)
    what.add_argument("--package", metavar="DIR")
    what.add_argument("--android", metavar="DIR")
    what.add_argument("--check", metavar="APK")
    ap.add_argument("--system", choices=SYSTEMS, default="windows", help="what --package is for")
    ap.add_argument("--qt-sbom")
    ap.add_argument("--needs", action="append", default=[], metavar="NAME",
                    help="with --check: a library whose text has to be there")
    ap.add_argument("--text", action="append", default=[], metavar="NAME|FILE")
    ap.add_argument("--app", action="append", default=[], metavar="FILE",
                    help="a program of the app's own, by its name in the package")
    args = ap.parse_args()
    if args.check and len(args.app) != 1:
        ap.error("--check needs the app's name, --app")
    if not args.check and not args.qt_sbom:
        ap.error("--qt-sbom is missing")
    try:
        if args.check:
            libraries, found = check(args.check, args.app[0], args.needs)
            print(f"licenses.py: {libraries} libraries in the package, all known, and {found} licence files")
            return 0
        texts = dict(t.split("|", 1) for t in args.text)
        qt = QtParts(args.qt_sbom)
        if args.android:
            wanted = {"GPL-3.0-only", "LGPL-3.0-only"}
            about = android_readme(qt, texts, wanted)
            write_texts(args.android, about, qt, texts, wanted, "/", "\n")
            print(f"licenses.py: {len(texts)} libraries, {len(qt.others)} parts of others in Qt {qt.version}")
            return 0
        files = collect(args.package, qt, texts, set(args.app), SYSTEMS[args.system])
    except Problem as p:
        print(f"licenses.py: {p}", file=sys.stderr)
        return 1
    print(f"licenses.py: {sum(map(len, files.values()))} programs and libraries of {len(files)} "
          f"owners, {len(qt.others)} parts of others in Qt {qt.version}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
