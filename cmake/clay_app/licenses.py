#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Puts the licence texts of everything in a Windows package into it (#786).

  licenses.py --package <dir> --qt-sbom <Qt kit>/sbom [--text <name>|<file>]...

Run by package.cmake for a clay_app_package(... LICENSES). It writes
<package>/licenses:

  README.txt      which file of the package comes from whom, under what
                  licence, and where the sources are
  Qt.txt          what others wrote and Qt has in it, with their copyright
  <name>.txt      the licence of a library Clayground brings (--text, from the
                  global property CLAY_LICENSE_TEXTS)
  texts/<id>.txt  the licence texts the other files name, by their SPDX id

What Qt has in it comes from the parts lists (SPDX) Qt ships in its kit, so a
new Qt changes the files by itself. The texts are in licenses/ beside this
script, from https://github.com/spdx/license-list-data (v3.27.0).

It fails when a .dll or .exe of the package belongs to nobody it knows, or a
licence has no text here: a package that leaves one out says nothing about it.
"""

import argparse
import glob
import json
import os
import re
import shutil
import sys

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
        self.gpl_only = set()       # files without an LGPL choice, "Qt6Quick3D.dll"
        self.tools = set()          # Qt's programs, "qsb.exe"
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
                    self.tools.add(name + ".exe")
                if "LGPL" not in licence:
                    self.gpl_only.add(name + ".exe" if kind == "APPLICATION" else f"Qt6{name}.dll")
                continue
            # Without a licence: the module itself, tools of the build, and
            # libraries of the system
            if licence == "NOASSERTION" or name.startswith(NOT_SHIPPED):
                continue
            said = dict(re.findall(r"^ *(Name|Qt usage): (.*)$", p.get("comment", ""), re.M))
            version = p.get("versionInfo", "")
            key = (said.get("Name", name), "" if version == "unknown" else version)
            self.others[key] = (licence, p.get("copyrightText", ""), said.get("Qt usage", ""))


def owner(rel, names, qt):
    """Whose a file is: one of the names above, one of OTHERS or of --text."""
    folder, name = os.path.split(rel.replace("\\", "/"))
    for pattern, who, *_ in OTHERS:
        if re.fullmatch(pattern, name, re.I):
            return who
    stem = os.path.splitext(name)[0]
    # "Box2Dplugin.dll" in qml/ belongs to Box2D
    base = re.sub(r"plugin$", "", stem).lower()
    for text in names:
        if base == text.lower() or base in LIBRARIES.get(text, ()):
            return text
    if re.match(r"clay", stem, re.I):
        return CLAYGROUND
    # Its QML modules lie in qml/Qt..., and every other folder is one that
    # windeployqt made for a kind of Qt's plugins
    if (re.match(r"Qt6", stem) or name in qt.tools or re.match(r"qml/Qt", folder)
            or (folder and folder.split("/")[0] != "qml")):
        return QT
    return None


# The files of a library that are not called what it is called
LIBRARIES = {
    "libdatachannel": ("datachannel",),
    "llama.cpp": ("llama", "ggml", "ggml-base", "ggml-cpu"),
}


def write(path, text):
    # CRLF: whoever opens it is on Windows
    with open(path, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(text.rstrip() + "\n")


def collect(package, qt, texts, app_files):
    out = os.path.join(package, "licenses")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(os.path.join(out, "texts"))

    files, unknown = {}, []
    for folder, _, names in os.walk(package):
        for name in sorted(names):
            if not name.lower().endswith((".dll", ".exe")):
                continue
            rel = os.path.relpath(os.path.join(folder, name), package).replace("\\", "/")
            who = CLAYGROUND if rel in app_files else owner(rel, texts, qt)
            if who is None:
                unknown.append(rel)
            else:
                files.setdefault(who, []).append(rel)
    if unknown:
        raise Problem("whose are these files? licenses.py does not know: " + ", ".join(sorted(unknown)))

    wanted = {"GPL-3.0-only", "LGPL-3.0-only"}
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
        write(os.path.join(out, who + ".txt"), text)

    write(os.path.join(out, "Qt.txt"), qt_file(qt, wanted))
    write(os.path.join(out, "README.txt"), readme(files, qt, texts, wanted))

    missing = []
    for spdx_id in sorted(wanted):
        target = os.path.join(out, "texts", text_name(spdx_id) + ".txt")
        source = os.path.join(TEXTS, text_name(spdx_id) + ".txt")
        if spdx_id in qt.texts:
            write(target, qt.texts[spdx_id])
        elif os.path.isfile(source):
            with open(source, encoding="utf-8") as f:
                write(target, f.read())
        else:
            missing.append(spdx_id)
    if missing:
        raise Problem(f"no text in {TEXTS} for: " + ", ".join(missing))
    return files


def qt_file(qt, wanted):
    lines = [f"What others wrote and Qt {qt.version} has in it",
             "",
             "From the parts lists that come with Qt. They are about all of Qt, so some of",
             "this may not be in this folder. The licences are in texts\\ by their short name.",
             ""]
    for (name, version), (licence, copyright_text, use) in sorted(qt.others.items(),
                                                                  key=lambda kv: kv[0][0].lower()):
        wanted.update(licence_ids(licence))
        lines += ["-" * 72, f"{name} {version}".strip(), f"Licence: {licence}"]
        if use:
            lines.append(use)
        lines += ["", copyright_text.strip(), ""]
    return "\n".join(lines)


def readme(files, qt, texts, wanted):
    strict = sorted(f for f in files.get(QT, []) if os.path.basename(f) in qt.gpl_only)
    if any(f in qt.tools for f in strict):
        wanted.add("Qt-GPL-exception-1.0")
    series = ".".join(qt.version.split(".")[:2])
    lines = ["The licences of what is in this folder",
             "",
             "Clayground is under the MIT licence. This folder also has libraries of others.",
             ""]
    if strict:
        lines += ["Some parts of Qt are offered under the GNU General Public License 3 and not under",
                  "the LGPL, Qt Quick 3D above all. They are in here, so this folder as a whole may be",
                  "passed on under the terms of the GPL 3: texts\\GPL-3.0.txt.", ""]
    lines += ["Where the sources are:",
              f"- Qt {qt.version}: https://download.qt.io/archive/qt/{series}/{qt.version}/single/",
              "- Clayground, and which version of the other libraries it takes from where:",
              "  https://github.com/MisterGC/clayground",
              ""]

    def entry(who, licence, more=()):
        lines.extend(["-" * 72, who, f"Licence: {licence}", *more])
        lines.extend("  " + f.replace("/", "\\") for f in files.get(who, []))
        lines.append("")

    entry(CLAYGROUND, "MIT, Clayground.txt")
    entry(QT, "LGPL-3.0-only, texts\\LGPL-3.0.txt",
          ["Copyright (C) The Qt Company Ltd. and other contributors.",
           "What others wrote and is in it: Qt.txt"]
          + (["Only under GPL-3.0-only, texts\\GPL-3.0.txt:", *("  " + f.replace("/", "\\") for f in strict),
              "All of it:"] if strict else []))
    for _, who, licence, copyright_text, source in OTHERS:
        if who not in files:
            continue
        if licence:
            wanted.update(licence_ids(licence))
            entry(who, f"{licence}, in texts\\", [copyright_text, source])
        else:
            entry(who, "no free software. Microsoft lets programs bring these files along.",
                  [copyright_text, source])
    for who in sorted(texts, key=str.lower):
        if who != CLAYGROUND:
            entry(who, f"{who}.txt",
                  [] if who in files else ["Part of the files of Clayground or of another library."])
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--package", required=True)
    ap.add_argument("--qt-sbom", required=True)
    ap.add_argument("--text", action="append", default=[], metavar="NAME|FILE")
    ap.add_argument("--app", action="append", default=[], metavar="FILE",
                    help="a program of the app's own, by its name in the package")
    args = ap.parse_args()
    try:
        texts = dict(t.split("|", 1) for t in args.text)
        qt = QtParts(args.qt_sbom)
        files = collect(args.package, qt, texts, set(args.app))
    except Problem as p:
        print(f"licenses.py: {p}", file=sys.stderr)
        return 1
    print(f"licenses.py: {sum(map(len, files.values()))} programs and libraries of {len(files)} "
          f"owners, {len(qt.others)} parts of others in Qt {qt.version}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
