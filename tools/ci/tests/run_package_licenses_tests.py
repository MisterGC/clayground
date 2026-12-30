#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""cmake/clay_app/licenses.py, which gives a package for Windows (#786) or macOS
(#808) and an Android app (#788) their licence texts, on made-up packages and a made-up parts list of
Qt."""

import json
import os
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SCRIPT = os.path.join(ROOT, "cmake", "clay_app", "licenses.py")
QT_LGPL = "LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-3.0-only"
QT_GPL = "LicenseRef-Qt-Commercial OR GPL-3.0-only"
FILES = ["claydojo.exe", "qsb.exe", "ClayText.dll", "Qt6Core.dll", "Qt6Quick3D.dll", "avcodec-61.dll",
         "libcrypto-3-x64.dll", "vcruntime140_1.dll", "llama.dll", "ggml-cpu.dll", "platforms/qwindows.dll",
         "assetimporters/assimp.dll", "qmltooling/qmldbg_server.dll",
         "qml/QtQuick/qtquick2plugin.dll", "qml/Clayground/Text/ClayTextplugin.dll", "qml/Box2D/Box2Dplugin.dll"]
CORE = "Frameworks/QtCore.framework/Versions/A/QtCore"
MAC_FILES = ["claydojo", "qsb", "Frameworks/libClayText.dylib", CORE,
             "Frameworks/QtQuick3D.framework/Versions/A/QtQuick3D", "Frameworks/libavcodec.61.dylib",
             "Frameworks/libcrypto.3.dylib", "Frameworks/libllama.0.dylib",
             "Frameworks/libggml-metal.0.25.3.dylib", "plugins/platforms/libqcocoa.dylib",
             "qml/QtQuick/libqtquick2plugin.dylib", "qml/Clayground/Text/libClayTextplugin.dylib",
             "qml/Box2D/libBox2Dplugin.dylib"]

failed = []


def check(name, ok, detail=""):
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok else f"  ({detail})"))
    if not ok:
        failed.append(name)


def part(name, licence, kind="LIBRARY", version="6.11.3", comment="", copyright_text=""):
    return {"name": name, "licenseConcluded": licence, "primaryPackagePurpose": kind,
            "versionInfo": version, "comment": comment, "copyrightText": copyright_text}


def run(files=FILES, more_parts=(), hold_back=(), android=False, system="windows"):
    """The exit code, what it said, and the files it wrote by their name."""
    with tempfile.TemporaryDirectory() as work:
        package, sbom = os.path.join(work, "package"), os.path.join(work, "sbom")
        for f in files:
            os.makedirs(os.path.dirname(os.path.join(package, f)), exist_ok=True)
            # On macOS a program is known by how it begins, not by its name
            with open(os.path.join(package, f), "wb") as out:
                out.write(b"\xcf\xfa\xed\xfe")
        os.makedirs(package, exist_ok=True)
        with open(os.path.join(package, "qt.conf"), "w") as f:
            f.write("[Paths]\n")
        os.makedirs(sbom)
        with open(os.path.join(sbom, "qtbase-6.11.3.spdx.json"), "w", encoding="utf-8") as f:
            json.dump({"packages": [
                part("Core", QT_LGPL), part("Quick3D", QT_GPL),
                part("qsb", QT_GPL + " WITH Qt-GPL-exception-1.0", "APPLICATION"),
                part("BundledPcre2", "LicenseRef-Pcre2", version="10.49",
                     comment="\n    Name: PCRE2\n    Qt usage: Used in Qt Core.\n",
                     copyright_text="Copyright (c) 1997 University of Cambridge"),
                part("Test_Attribution_perf", "Licence-Nobody-Has"), *more_parts],
                "hasExtractedLicensingInfos": [
                    {"licenseId": "LicenseRef-Pcre2", "extractedText": "the words of PCRE2"}]}, f)
        header = os.path.join(work, "mio.hpp")
        with open(header, "w") as f:
            f.write("/* Copyright mio\n * do as you like\n */\n#define MIO\n")
        texts = {"Clayground": os.path.join(ROOT, "LICENSE"), "llama.cpp": os.path.join(ROOT, "LICENSE"),
                 "Box2D": os.path.join(ROOT, "LICENSE"), "mio": header}
        args = [a for name, path in texts.items() if name not in hold_back
                for a in ("--text", f"{name}|{path}")]
        written, top = {}, os.path.join(package, "licenses")
        what = ["--android", top] if android else [
            "--package", package, "--system", system, "--app", files[0]]
        done = subprocess.run([sys.executable, SCRIPT, *what, "--qt-sbom", sbom, *args],
                              capture_output=True, text=True)
        for folder, _, names in os.walk(top):
            for name in names:
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", newline="" if system == "macos" else None) as f:
                    written[os.path.relpath(path, top).replace("\\", "/")] = f.read()
        return done.returncode, done.stdout + done.stderr, written


def section(readme, who):
    """The part of README.txt about one owner."""
    return next((s for s in readme.split("-" * 72 + "\n") if s.startswith(who + "\n")), "")


code, said, files = run()
check("a package whose files are all known gets its licences", code == 0, said)
readme = files.get("README.txt", "")
for who, name in (("Clayground", "claydojo.exe"), ("Clayground", r"qml\Clayground\Text\ClayTextplugin.dll"),
                  ("Qt", "qsb.exe"), ("Qt", r"platforms\qwindows.dll"), ("Qt", r"assetimporters\assimp.dll"),
                  ("Qt", r"qml\QtQuick\qtquick2plugin.dll"),
                  ("FFmpeg", "avcodec-61.dll"), ("OpenSSL 3", "libcrypto-3-x64.dll"),
                  ("Microsoft", "vcruntime140_1.dll"), ("llama.cpp", "ggml-cpu.dll"),
                  ("Box2D", r"qml\Box2D\Box2Dplugin.dll")):
    check(f"README.txt has {name} under {who}", f"  {name}\n" in section(readme, who), readme)
strict = section(readme, "Qt").split("All of it:")[0]
check("it names what of Qt is under the GPL alone",
      "Qt6Quick3D.dll" in strict and "qsb.exe" in strict and "Qt6Core.dll" not in strict, strict)
check("it says where Qt's sources are", "/qt/6.11/6.11.3/single/" in readme, readme)
for name in ("texts/GPL-3.0.txt", "texts/LGPL-3.0.txt", "texts/LGPL-2.1.txt", "texts/Apache-2.0.txt",
             "texts/Qt-GPL-exception-1.0.txt", "Clayground.txt", "llama.cpp.txt"):
    check(f"{name} is there", len(files.get(name, "")) > 500, sorted(files))
check("a licence only Qt's list has comes from there",
      "the words of PCRE2" in files.get("texts/LicenseRef-Pcre2.txt", ""), sorted(files))
check("Qt.txt has what others wrote, with its copyright",
      "PCRE2 10.49" in files.get("Qt.txt", "") and "University of Cambridge" in files["Qt.txt"], files.get("Qt.txt"))
check("and not what is only in Qt's test library", "perf" not in files.get("Qt.txt", ""), files.get("Qt.txt"))
check("a library that is one file: only its licence is copied",
      files.get("mio.txt", "") == "Copyright mio\ndo as you like\n", files.get("mio.txt"))

code, said, _ = run(files=FILES + ["MyPlugin.dll"])
check("a library of nobody's is refused by its name", code == 1 and "MyPlugin.dll" in said, said)
code, said, _ = run(hold_back=["llama.cpp"])
check("and so is one whose licence was not handed on", code == 1 and "llama.dll" in said, said)
code, said, _ = run(more_parts=[part("BundledNew", "New-License-9.0")])
check("a licence without a text is refused by its name", code == 1 and "New-License-9.0" in said, said)

code, said, files = run(files=MAC_FILES, system="macos")
check("a package for macOS gets its licences", code == 0 and "13 programs and libraries" in said, said)
readme = files.get("README.txt", "")
for who, name in (("Clayground", "claydojo"), ("Clayground", "Frameworks/libClayText.dylib"),
                  ("Clayground", "qml/Clayground/Text/libClayTextplugin.dylib"), ("Qt", "qsb"), ("Qt", CORE),
                  ("Qt", "plugins/platforms/libqcocoa.dylib"), ("Qt", "qml/QtQuick/libqtquick2plugin.dylib"),
                  ("FFmpeg", "Frameworks/libavcodec.61.dylib"), ("OpenSSL 3", "Frameworks/libcrypto.3.dylib"),
                  ("llama.cpp", "Frameworks/libllama.0.dylib"),
                  ("llama.cpp", "Frameworks/libggml-metal.0.25.3.dylib"),
                  ("Box2D", "qml/Box2D/libBox2Dplugin.dylib")):
    check(f"README.txt has {name} under {who}", f"  {name}\n" in section(readme, who), readme)
strict = section(readme, "Qt").split("All of it:")[0]
check("it names what of Qt is under the GPL alone, there too",
      "/QtQuick3D\n" in strict and "  qsb\n" in strict and "QtCore" not in strict, strict)
check("its texts have no backslash and no line end of Windows",
      not any("\r" in t for t in files.values()) and "\\" not in readme, readme)
for stray in ("Frameworks/libstray.1.dylib", "Frameworks/Stray.framework/Versions/A/Stray", "stray"):
    code, said, _ = run(files=MAC_FILES + [stray], system="macos")
    check(f"{stray} is nobody's and refused by its name", code == 1 and stray in said, said)


# An Android app: the texts before it is packed, the check of it afterwards
APP = ["libxr_live_arm64-v8a.so", "libQt6Core_arm64-v8a.so", "libplugins_platforms_qtforandroid_arm64-v8a.so",
       "libqml_QtQuick_qtquick2plugin_arm64-v8a.so", "libavcodec.so", "libc++_shared.so"]


def check_app(texts, libraries=APP, needs=()):
    with tempfile.TemporaryDirectory() as work:
        apk = os.path.join(work, "x.apk")
        with zipfile.ZipFile(apk, "w") as z:
            for name in libraries:
                z.writestr("lib/arm64-v8a/" + name, "x")
            for name, text in texts.items():
                z.writestr("assets/licenses/" + name, text)
        done = subprocess.run([sys.executable, SCRIPT, "--check", apk, "--app", "xr_live",
                               *(a for n in needs for a in ("--needs", n))], capture_output=True, text=True)
        return done.returncode, done.stdout + done.stderr


code, said, files = run(files=[], android=True)
check("an Android app gets its licences", code == 0, said)
for name in ("Qt.txt", "Clayground.txt", "Box2D.txt", "mio.txt", "texts/GPL-3.0.txt", "texts/LGPL-2.1.txt",
             "texts/Apache-2.0.txt", "texts/LLVM-exception.txt", "texts/LicenseRef-Pcre2.txt"):
    check(f"{name} is there", name in files, sorted(files))
for who in ("Clayground", "Qt", "FFmpeg", "AndroidX", "Kotlin and kotlinx.coroutines", "Box2D"):
    check(f"README.txt has {who}", section(files.get("README.txt", ""), who), files.get("README.txt"))
code, said = check_app(files, needs=["Box2D", "mio"])
check("the finished app passes the check", code == 0 and "6 libraries" in said, said)
code, said = check_app(files, needs=["earcut"])
check("one without a text that it needs does not", code == 1 and "earcut" in said, said)
code, said = check_app({n: t for n, t in files.items() if n != "Box2D.txt"})
check("nor one without a text that its README.txt names", code == 1 and "Box2D" in said, said)
code, said = check_app({})
check("nor one without any", code == 1 and "no licence texts" in said, said)
code, said = check_app(files, APP + ["libsomething.so"])
check("nor one with a library of nobody's", code == 1 and "libsomething.so" in said, said)

print(f"\n{len(failed)} failed")
sys.exit(1 if failed else 0)
