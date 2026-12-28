#!/usr/bin/env python3
"""Resolve the camera-preview Maven closure into a standalone probe layout.

Reads the exact coordinates from modules/host/camera-preview/service.json,
resolves the transitive closure with the sleep Gradle wrapper inside a
temporary Gradle project, then unpacks every artifact: classes for the
compile class path and dex, merged resources and assets for aapt2,
armeabi-v7a native libraries, and the AAR manifest components merged into
the probe manifest.
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

ANDROID_NS = "http://schemas.android.com/apk/res/android"
A = "{%s}" % ANDROID_NS
SERVICE = "modules/host/camera-preview/service.json"
GRADLE = "/mnt/storage/Projects/kryon/sleep/gradlew"
EXTRA_ROOTS = ["androidx.activity:activity:1.10.1"]
APP_CHILD_TAGS = {
    "activity", "activity-alias", "service", "receiver", "provider",
    "meta-data", "uses-library",
}
ROOT_TAGS = {"uses-permission", "uses-permission-sdk-23", "uses-feature", "permission"}

BUILD = """
repositories { google(); mavenCentral() }
configurations { probe }
dependencies {
%s
}
task fetch(type: Copy) {
    from configurations.probe
    into project.property('out')
}
"""


def gradle_environment():
    environment = dict(os.environ)
    environment["GRADLE_OPTS"] = (
        environment.get("GRADLE_OPTS", "")
        + " -Dorg.gradle.jvmargs=-Xmx1g -XX:MaxMetaspaceSize=384m"
    )
    return environment


def resolve_artifacts(roots, artifacts):
    project = Path(tempfile.mkdtemp(prefix="camerapreview-gradle."))
    try:
        (project / "settings.gradle").write_text(
            "rootProject.name = 'camera-preview-probe'\n")
        lines = "".join("    probe '%s'\n" % root for root in roots)
        (project / "build.gradle").write_text(BUILD % lines)
        subprocess.run(
            [GRADLE, "-p", str(project), "--no-daemon", "--console=plain", "-q",
             "-Pout=" + str(artifacts), "fetch"],
            check=True, env=gradle_environment(),
        )
    finally:
        shutil.rmtree(project, ignore_errors=True)


def element_key(element):
    key = element.tag
    for attribute in (A + "name", "name"):
        if element.get(attribute):
            return key + "/" + element.get(attribute)
    return key


def canonical(element):
    return ET.tostring(element)


def merge_values(out_res, entries):
    """Merge every values XML into one tree per input filename."""
    merged = {}
    for name, tree, archive in entries:
        target = merged.setdefault(name, ET.Element("resources"))
        for element in tree:
            key = element_key(element)
            for child in list(target):
                if element_key(child) == key:
                    if canonical(child) != canonical(element):
                        print("warning: values clash %s from %s; keeping first"
                              % (key, archive), file=sys.stderr)
                    break
            else:
                target.append(element)
    for name, tree in merged.items():
        path = out_res / name
        path.parent.mkdir(parents=True, exist_ok=True)
        ET.ElementTree(tree).write(path, encoding="utf-8", xml_declaration=True)


def copy_unique(target, data, archive):
    if target.exists():
        if target.read_bytes() == data:
            return
        print("warning: clash at %s from %s; keeping first" % (target, archive),
              file=sys.stderr)
        return
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)


def substitute_application_id(manifest, application_id):
    """Do the ${applicationId} substitution Gradle's merger normally performs."""
    for element in manifest.iter():
        for key, value in list(element.attrib.items()):
            if "${applicationId}" in value:
                element.set(key, value.replace("${applicationId}", application_id))


def merge_component(target, source):
    """Combine duplicate manifest components, merging their children by name."""
    index = {element_key(child): child for child in target}
    for child in source:
        twin = index.get(element_key(child))
        if twin is None:
            target.append(child)
        elif canonical(twin) != canonical(child):
            merge_component(twin, child)


def main():
    sdk_root = Path(sys.argv[2]).resolve()
    out = Path(sys.argv[1]).resolve()
    manifest_template = sdk_root / "tests/android/camera-preview/AndroidManifest.xml"
    roots = json.loads((sdk_root / SERVICE).read_text())["android"]["maven"]
    roots = roots + EXTRA_ROOTS

    jars = out / "jars"
    out_res = out / "res"
    assets = out / "assets"
    libs = out / "lib" / "armeabi-v7a"
    artifacts = out / "artifacts"
    for directory in (jars, out_res, assets, libs, artifacts):
        directory.mkdir(parents=True, exist_ok=True)

    resolve_artifacts(roots, artifacts)

    packages = set()
    root_children = []
    app_children = []
    values_entries = []
    native_count = 0
    for archive in sorted(artifacts.iterdir()):
        stem = archive.stem
        if archive.suffix == ".jar":
            shutil.copy(archive, jars / archive.name)
            continue
        if archive.suffix != ".aar":
            sys.exit("unexpected artifact: %s" % archive)
        with zipfile.ZipFile(archive) as bundle:
            manifest = ET.fromstring(bundle.read("AndroidManifest.xml"))
            package = manifest.get("package")
            if package:
                packages.add(package)
            for element in manifest:
                if element.tag == "application":
                    for child in element:
                        if child.tag in APP_CHILD_TAGS:
                            app_children.append((child, archive.name))
                elif element.tag in ROOT_TAGS:
                    root_children.append((element, archive.name))
            for member in bundle.namelist():
                if member.endswith("/"):
                    continue
                if member == "classes.jar":
                    (jars / (stem + "-classes.jar")).write_bytes(bundle.read(member))
                elif member.startswith("res/values") and member.endswith(".xml"):
                    tree = ET.fromstring(bundle.read(member))
                    values_entries.append((member[len("res/"):], tree, archive.name))
                elif member.startswith("res/"):
                    copy_unique(out_res / member[len("res/"):],
                                bundle.read(member), archive.name)
                elif member.startswith("assets/"):
                    copy_unique(assets / member[len("assets/"):],
                                bundle.read(member), archive.name)
                elif member.startswith(("jni/armeabi-v7a/", "libs/armeabi-v7a/")):
                    library = libs / Path(member).name
                    data = bundle.read(member)
                    if library.exists() and library.read_bytes() != data:
                        sys.exit("native library clash: %s from %s"
                                 % (library, archive.name))
                    library.write_bytes(data)
                    native_count += 1

    merge_values(out_res, values_entries)

    template = ET.parse(manifest_template)
    root = template.getroot()
    application = root.find("application")
    if application is None:
        sys.exit("probe manifest has no application element")
    present = {element_key(element) for element in root if element.tag in ROOT_TAGS}
    for element, origin in root_children:
        if element_key(element) in present:
            continue
        root.insert(list(root).index(application), element)
        present.add(element_key(element))
    merged = {}
    for element, origin in app_children:
        key = element_key(element)
        existing = merged.get(key)
        if existing is None:
            merged[key] = element
            application.append(element)
            continue
        merge_component(existing, element)
    substitute_application_id(root, root.get("package"))
    ET.register_namespace("android", ANDROID_NS)
    template.write(out / "manifest.xml", encoding="utf-8", xml_declaration=True)

    (out / "packages.txt").write_text(
        "".join("%s\n" % package
                for package in sorted(packages - {root.get("package")})))
    print("resolved %d artifacts, %d packages, %d native libraries"
          % (len(list(artifacts.iterdir())), len(packages), native_count))


if __name__ == "__main__":
    main()
