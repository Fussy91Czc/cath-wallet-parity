# Linux 1.0.34 final archive verification

`verify_packages_134.py` independently reads the final DEB and Legacy tar archives, extracts AppImage SquashFS with `unsquashfs`, and compares their actual serialized contents against the pinned public 1.0.33 packages. It checks full inventories, modes, numeric ownership, links, GUI and native RPC identities, and the DEB control change. It never executes a package payload. Fresh verification directories retain each result and inventory.

## AppImage metadata finding and correction

The first candidate copied the complete original AppImage runtime prefix. That preserved its executable code, but also copied the old populated 16-byte `.digest_md5` metadata field. A first verifier stopped at that populated field; subsequent inspection established that the old value was valid for 1.0.33 and stale for the newly serialized 1.0.34 image. The original candidate and failed verification receipt were retained.

The embedded digest uses the exact legacy chunk semantics in the pinned [upstream appimagetool digest implementation](https://github.com/AppImage/appimagetool/blob/11d54c9acc7f246df1398050a4b880314ac76862/src/digest.c). It does not equal an ordinary whole-file MD5 with reserved ranges zeroed. The Python implementation was checked against the public 1.0.33 stored value. A separately compiled calculator using unchanged upstream `digest.c` and `md5.c` then independently reproduced the stored values for both original 1.0.33 and corrected 1.0.34. This metadata digest is separate from the release's SHA-256 integrity checks.

`finalize_appimage_digest_134.py` creates a **new** package directory, preserving the original candidate and its receipt. It changes only the 16 reserved digest bytes; all other candidate bytes remain identical. Its inherited-packaging field links the old receipt without pretending that its original stages ran again. Run the independent verifier against this final directory before any runtime upgrade test or publication.

The corrected runtime prefix differs from the original prefix only in that digest field. The normalized prefix, with this field zeroed, is byte-identical to the original runtime. Reserved signature, public-key and update-information sections remain empty. Final serialized payload comparisons still permit only the GUI change, the exact DEB Version update, and the Legacy top-directory rename.

For fresh packaging runs, `cath-package-134-digest.patch` adds the same required metadata finalization directly to `package_134.py`. It imports the sibling verifier's AppImage parsing/digest functions; keep both scripts together when running that patch. Existing candidate artifacts must not be overwritten when applying the fix.

## Invocation

From a checkout containing these scripts, with the retained stage under its verified build root:

```bash
python3 qa/linux/finalize_appimage_digest_134.py \
  --stage "$CATH_STAGE" --package-dir packaging-final --output-dir packaging-digestfix
python3 qa/linux/verify_packages_134.py \
  --stage "$CATH_STAGE" --rootfs "$CATH_ROOTFS" --package-dir packaging-digestfix
```

These are static package checks. Successful results do not replace the separate actual old-wallet update and data-preservation tests.
