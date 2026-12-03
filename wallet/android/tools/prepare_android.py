"""Prepare the project's Qt/Gradle Android resources after androiddeployqt --aux-mode."""
import argparse
import hashlib
from urllib.request import urlopen
import json
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET

def prepare(settings, gradle):
    cfg = json.loads(settings.read_text(encoding="utf-8"))
    src = Path(__file__).resolve().parents[1] / "android"
    tokens = {"VERSION_CODE": cfg["android-version-code"], "VERSION_NAME": cfg["android-version-name"],
              "APP_LIB_NAME": cfg["application-binary"], "APP_ARGUMENTS": ""}
    manifest = (src / "AndroidManifest.xml").read_text(encoding="utf-8")
    for name,value in tokens.items():
        manifest = manifest.replace("-- %%INSERT_"+name+"%% --",str(value))
    if "%%INSERT_" in manifest:
        raise ValueError("Unresolved Android manifest field")
    root = ET.fromstring(manifest)
    a = "{http://schemas.android.com/apk/res/android}"
    app = root.find("application")
    if app.get(a+"allowBackup") != "false" or app.find("activity").get(a+"name") != "eu.lajkto.cathwallet.CathActivity":
        raise ValueError("Unexpected CATH application or activity")
    if not (gradle / "gradlew.bat").is_file() and not (gradle / "gradlew").is_file():
        raise ValueError("Missing generated Qt/Gradle project")
    # In Qt's aux-mode the generated Gradle project can omit the properties
    # normally supplied by androiddeployqt during an integrated package build.
    abi = "arm64-v8a"
    qt_root = cfg["qt"][abi] if isinstance(cfg["qt"], dict) else cfg["qt"]
    java_root = (Path(qt_root) / "src/android/java").as_posix()
    target = str(cfg["android-target-sdk-version"])
    properties = {
        "androidPackageName": root.attrib["package"],
        "androidBuildToolsVersion": cfg["sdkBuildToolsRevision"],
        "androidCompileSdkVersion": "android-" + target,
        "androidNdkVersion": Path(cfg["ndk"]).name,
        "qt5AndroidDir": java_root,
        "qtAndroidDir": java_root,
        "qtMinSdkVersion": str(cfg["android-min-sdk-version"]),
        "qtTargetSdkVersion": target,
        "buildDir": "build",
        "qtTargetAbiList": abi,
    }
    path = gradle / "gradle.properties"
    existing = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
    kept = [line for line in existing if line.split("=", 1)[0].strip() not in properties]
    kept.extend(f"{key}={value}" for key, value in properties.items())
    path.write_text("\n".join(kept) + "\n", encoding="utf-8")
    library = gradle / "libs" / "zxing-core-3.5.3.jar"
    library.parent.mkdir(exist_ok=True)
    bundled = src / "libs" / library.name
    if bundled.is_file():
        data = bundled.read_bytes()
    elif library.is_file():
        data = library.read_bytes()
    else:
        with urlopen("https://repo.maven.apache.org/maven2/com/google/zxing/core/3.5.3/core-3.5.3.jar", timeout=45) as response:
            data = response.read(1_000_000)
    if hashlib.sha256(data).hexdigest() != "8d8064c1636fdaef7189dd9055c7d59950a8940a12f2293956446ec3c109fd82":
        raise ValueError("Unexpected ZXing 3.5.3 artifact")
    library.write_bytes(data)
    build = gradle / "build.gradle"
    if build.is_file():
        build.write_text(build.read_text().replace('resConfig "en"', 'resConfigs "en", "cs", "de"'))
    for name in ("assets","res","src"):
        for file in (src / name).rglob("*"):
            if file.is_file():
                dest = gradle / file.relative_to(src)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(file,dest)
    (gradle / "AndroidManifest.xml").write_text(manifest,encoding="utf-8")

if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("settings",type=Path)
    cli.add_argument("gradle",type=Path)
    args=cli.parse_args()
    prepare(args.settings,args.gradle)
