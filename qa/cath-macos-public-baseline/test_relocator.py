#!/usr/bin/env python3
from pathlib import Path
import tempfile
import uuid
import unittest
from unittest.mock import patch
import relocate_deps as r

class HelpersTest(unittest.TestCase):
    def test_otool_loads(self):
        self.assertEqual(r.deps("x:\n\t@rpath/QtCore.framework/Versions/A/QtCore (compatibility version 6.0.0, current version 6.7.3)\n\t/usr/lib/libc++.1.dylib (compatibility version 1.0.0, current version 1.0.0)\n"), ["@rpath/QtCore.framework/Versions/A/QtCore", "/usr/lib/libc++.1.dylib"])
        self.assertEqual(r.rpaths("Load command\n cmd LC_RPATH\n path @executable_path/../Frameworks (offset 12)\n"), ["@executable_path/../Frameworks"])
        self.assertTrue(r.system_dep("/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"))
        self.assertFalse(r.system_dep("/opt/homebrew/lib/libcrypto.3.dylib"))

    def test_loader_relative(self):
        self.assertEqual(r.replacement_for(Path("/tmp/CATH QA.app/Contents/MacOS/cath-wallet"), Path("/tmp/CATH QA.app/Contents/Frameworks/libsample.dylib")), "@loader_path/../Frameworks/libsample.dylib")

    def test_untrusted_load_refused(self):
        with tempfile.TemporaryDirectory() as d:
            base=Path(d)
            bundle=base/"CATH QA.app"
            exe=bundle/"Contents"/"MacOS"/"cath-wallet"
            exe.parent.mkdir(parents=True)
            exe.write_bytes(b"\xfe\xed\xfa\xcf"+b"example")
            lib=base/"untrusted"/"dependency.dylib"
            lib.parent.mkdir()
            lib.write_bytes(b"example")
            trusted=base/"trusted"
            trusted.mkdir()
            def mock(*args):
                if args[:4]==("otool","-arch","arm64","-L"):
                    return f"{exe}:\n\t{lib} (compatibility version 1.0.0, current version 1.0.0)\n"
                return ""
            with patch.object(r,"command",side_effect=mock):
                with self.assertRaisesRegex(ValueError, "non-pinned SDK"):
                    r.relocate(bundle, "arm64", [trusted])
            self.assertFalse((bundle/"Contents"/"Frameworks"/"dependency.dylib").exists())

    def test_scoped_qt_sdk_rpath_and_local_target(self):
        for depth, via_alias, kind, expected in (
            (4, False, "good", True), (5, True, "good", True),
            (6, False, "good", True), (9, False, "good", False),
            (4, True, "wrong_suffix", False), (5, False, "wrong_kind", False),
            (5, False, "wrong_uuid", False), (5, False, "wrong_sdk_target", False),
        ):
            with self.subTest(depth=depth, via_alias=via_alias, kind=kind), tempfile.TemporaryDirectory() as d:
                original = "@loader_path/" + "../" * depth + ("bad" if kind == "wrong_suffix" else "lib")
                actual = Path(d).resolve() / "actual"
                actual.mkdir()
                alias = Path(d) / "alias"
                alias.symlink_to(actual, target_is_directory=True)
                root = alias if via_alias else actual
                supplied_bundle = root / "QA.app"
                bundle = actual / "QA.app"
                plugin_dir = "platforms" if kind == "wrong_kind" else "quick"
                exe = bundle / "Contents" / "PlugIns" / plugin_dir / "libqtgoodplugin.dylib"
                lib = bundle / "Contents" / "Frameworks" / "libqt.dylib"
                qt = actual / "qt"
                (qt / "lib").mkdir(parents=True)
                source = qt / "qml"
                for n in range(depth - (1 if kind != "wrong_sdk_target" else 2)):
                    source /= f"module{n}"
                sdk = source / exe.name
                for p in (exe, lib, sdk):
                    p.parent.mkdir(parents=True, exist_ok=True)
                    p.write_bytes(b"\xfe\xed\xfa\xcf" + b"example")
                commands = []
                state = {"dep": "@rpath/libqt.dylib", "rpath": original}
                def mock(*args):
                    commands.append(args)
                    if args[:4] == ("otool", "-arch", "arm64", "-L") and args[-1] == str(exe):
                        return f"{exe}:\n\t{state['dep']} (compatibility version 1.0.0, current version 1.0.0)\n"
                    if args[:4] == ("otool", "-arch", "arm64", "-l") and args[-1] == str(exe):
                        text = " uuid 5C2D935A-2564-447C-A444-49E504C62D28\n"
                        return text + (f" path {state['rpath']} (offset 12)\n" if state["rpath"] else "")
                    if args[:4] == ("otool", "-arch", "arm64", "-l") and args[-1] == str(sdk):
                        ident = "F" if kind == "wrong_uuid" else "5"
                        return f" uuid {ident}C2D935A-2564-447C-A444-49E504C62D28\n path {original} (offset 12)\n"
                    if args[:2] == ("install_name_tool", "-change"):
                        state["dep"] = args[3]
                    if args[:2] == ("install_name_tool", "-delete_rpath"):
                        state["rpath"] = None
                    return ""
                with patch.object(r, "command", side_effect=mock):
                    if expected:
                        r.relocate(supplied_bundle, "arm64", [], qt)
                        self.assertEqual(state["dep"], "@loader_path/../../Frameworks/libqt.dylib")
                        self.assertIsNone(state["rpath"])
                    else:
                        with self.assertRaisesRegex(ValueError, "RPATH escapes bundle"):
                            r.relocate(bundle, "arm64", [])

    def test_recursive_loader_siblings_only_from_verified_homebrew_origin(self):
        for kind in ("good", "wrong_uuid", "alien_sibling"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as d:
                base = Path(d).resolve()
                bundle = base / "QA.app"
                frameworks = bundle / "Contents" / "Frameworks"
                frameworks.mkdir(parents=True)
                brew = base / "brew"
                cellar = brew / "Cellar" / "boost" / "1.92.0_1"
                libs = cellar / "lib"
                libs.mkdir(parents=True)
                (brew / "opt").mkdir()
                (brew / "opt" / "boost").symlink_to(cellar, target_is_directory=True)
                names = ["libboost_date_time.dylib", "libboost_container.dylib", "libboost_atomic.dylib"]
                identities = {n: str(uuid.uuid5(uuid.NAMESPACE_DNS, n)) for n in names}
                for n in names:
                    (libs / n).write_bytes(b"\xfe\xed\xfa\xcf" + b"example")
                (frameworks / names[0]).write_bytes(b"\xfe\xed\xfa\xcf" + b"example")
                if kind == "alien_sibling":
                    alien = base / names[1]
                    alien.write_bytes((libs / names[1]).read_bytes())
                    (libs / names[1]).unlink()
                    (libs / names[1]).symlink_to(alien)
                changed = {}
                def mock(*args):
                    obj = Path(args[-1])
                    if args[:2] == ("install_name_tool", "-change"):
                        changed[obj] = args[3]
                    if args[:4] == ("otool", "-arch", "arm64", "-l"):
                        value = identities[obj.name]
                        if kind == "wrong_uuid" and obj == frameworks / names[0]:
                            value = "d0000000-0000-0000-0000-000000000000"
                        return f" uuid {value}\n"
                    if args[:4] == ("otool", "-arch", "arm64", "-L"):
                        child = names.index(obj.name) + 1
                        if child < len(names):
                            tag = "@rpath" if child == 2 else "@loader_path"
                            dep = changed.get(obj, f"{tag}/{names[child]}")
                            return f"{obj}:\n\t{dep} (compatibility version 1.0.0, current version 1.0.0)\n"
                    return ""
                with patch.object(r, "command", side_effect=mock):
                    if kind == "good":
                        r.relocate(bundle, "arm64", [brew], brew_root=brew)
                        self.assertTrue(all((frameworks / n).is_file() for n in names))
                    else:
                        with self.assertRaisesRegex(ValueError, "no verified source|escapes approved roots"):
                            r.relocate(bundle, "arm64", [brew], brew_root=brew)
                        self.assertFalse((frameworks / names[1]).exists())

if __name__=="__main__":
    unittest.main()
