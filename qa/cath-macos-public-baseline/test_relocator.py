#!/usr/bin/env python3
from pathlib import Path
import tempfile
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
                if args[:2]==("otool","-L"):
                    return f"{exe}:\n\t{lib} (compatibility version 1.0.0, current version 1.0.0)\n"
                return ""
            with patch.object(r,"command",side_effect=mock):
                with self.assertRaisesRegex(ValueError, "non-pinned SDK"):
                    r.relocate(bundle, "arm64", [trusted])
            self.assertFalse((bundle/"Contents"/"Frameworks"/"dependency.dylib").exists())

if __name__=="__main__":
    unittest.main()
