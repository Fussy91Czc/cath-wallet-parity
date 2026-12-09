#!/usr/bin/env python3
"""Prepare one new Android 1.0.34 section after exact qualification.

Writes an exclusive candidate file only, with PHP lint. Root owns the separate
backup/CAS deployment, fresh modification time, rollback and live channel check.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

from cath_android_134_gate import GateError, TAG, need, sha256, verify_local

BASE_SHA = "0865ea2e6f72c7797c9e461b377e3e78a3a1bc434f70d3c0e10dbbbb2b8e9b80"
BASE_BYTES = 44711
SECTION = '''<section id="cath-wallet-android-preview-134">
<h3><?= ['cs'=>'Android 1.0.34 (134) · opravné zkušební vydání', 'en'=>'Android 1.0.34 (134) · preview update', 'de'=>'Android 1.0.34 (134) · Vorschau-Update'][$lang] ?></h3>
<p><?= ['cs'=>'Oprava pokračování postkvantové migrace po potvrzené, ukončené nebo pozastavené dávce. V panelu migrace zvolte Pokračovat další dávkou, připravte nový náhled a po kontrole částky a poplatku schvalte tuto jednu dávku. Dosavadní historie převodů zůstane zachovaná. Každá další dávka má vlastní schválení.', 'en'=>'Fixes continuing post-quantum migration after a confirmed, stopped or paused batch. In the migration panel choose Continue with another batch, prepare a new preview and approve that one batch after reviewing its amount and fee. Existing transfer history is retained. Every further batch has its own approval.', 'de'=>'Behebt das Fortsetzen der Post-Quanten-Migration nach einer bestätigten, beendeten oder pausierten Übertragung. Im Migrationsbereich Mit einer weiteren Übertragung fortfahren wählen, eine neue Vorschau vorbereiten und nach Prüfung von Betrag und Gebühr diese eine Übertragung bestätigen. Der bisherige Verlauf bleibt erhalten. Jede weitere Übertragung benötigt eine eigene Bestätigung.'][$lang] ?></p>
<p><?= ['cs'=>'Aktualizace z původní 1.0.33 byla ověřena přes stažení v peněžence, kontrolu stejného vydavatelského podpisu a systémový instalátor Androidu. V Nastavení zvolte Zkontrolovat aktualizace a nainstalujte aktualizaci přes stávající aplikaci. Testovací peněženka, klíče, adresa, kontakt a odemčení původním heslem zůstaly zachované.', 'en'=>'The update from the original 1.0.33 was verified through in-wallet download, the same publisher-signature check and the Android system installer. In Settings choose Check for updates and install over the existing application. The test wallet, keys, address, contact and original-password unlock were preserved.', 'de'=>'Das Update von der ursprünglichen 1.0.33 wurde über Download in der Wallet, Prüfung derselben Herausgebersignatur und den Android-Systeminstaller geprüft. In den Einstellungen nach Updates suchen und über die vorhandene App installieren. Test-Wallet, Schlüssel, Adresse, Kontakt und Entsperrung mit dem bisherigen Passwort blieben erhalten.'][$lang] ?></p>
<p><?= ['cs'=>'Průchod aktualizací byl ověřen na emulátoru s prázdnou testovací peněženkou. Pokračování dávek ověřují samostatné testy řízení migrace, historie a rozhraní v CS/EN/DE. Nejde o test převodu skutečných prostředků ani o ověření konkrétního telefonu. Soukromá PQ migrace a společná platba z běžného a PQ zůstatku zůstávají mimo tuto opravu.', 'en'=>'The upgrade flow was verified on an emulator with an empty test wallet. Separate migration-controller, history and CS/EN/DE interface tests verify batch continuation. This is not a funded-transfer or physical-device qualification. Private PQ migration and combined ordinary/PQ payments remain outside this fix.', 'de'=>'Der Update-Ablauf wurde im Emulator mit einer leeren Test-Wallet geprüft. Separate Tests von Migrationssteuerung, Verlauf und Oberfläche in CS/EN/DE prüfen das Fortsetzen weiterer Übertragungen. Dies qualifiziert weder einen Transfer echter Mittel noch ein bestimmtes Telefon. Private PQ-Migration und kombinierte Zahlungen aus regulären und PQ-Guthaben sind nicht Teil dieser Korrektur.'][$lang] ?></p>
<p><a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.34.apk">Android ARM64 · 1.0.34</a> · <a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.34-SHA256SUMS.txt">SHA-256</a>: <code>__APK_SHA__</code></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-android-v1.0.34-preview"><?= ['cs'=>'Podrobnosti vydání a ověření', 'en'=>'Release and verification details', 'de'=>'Release- und Prüfdetails'][$lang] ?></a></p>
</section>
'''


def prepare(source, manifest):
    anchor = '<section id="cath-wallet-android-preview-133">'
    need(source.count(anchor) == 1, "Expected Android .33 section is missing or ambiguous")
    need('id="cath-wallet-android-preview-134"' not in source, "Android .34 is already present")
    need(source.count('id="cath-wallet-debian13-review"') == 1, "Expected Debian 13 hold is missing")
    section = SECTION.replace("__APK_SHA__", manifest["artifact"]["sha256"])
    need(manifest["tag"] == TAG, "Wrong release target")
    candidate = source.replace(anchor, section + anchor, 1)
    need(candidate.replace(section, "", 1) == source, "Content outside the new Android section changed")
    href = r'href\s*=\s*(["\'])(.*?)\1'
    need(re.findall(href, candidate.replace(section, "", 1)) == re.findall(href, source),
         "An existing link changed")
    need(not re.search(r'href=["\'][^"\']*CATH-Wallet-[0-9.]+-Debian13-amd64\.deb', candidate),
         "A held Debian 13 binary remains in the updater feed")
    need(len(candidate.encode("utf-8")) < 256 * 1024, "Page exceeds the shipping updater read bound")
    return candidate


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    parser.add_argument("--expected-sha256", required=True)
    args = parser.parse_args()
    manifest = verify_local(args.repo_root)
    before = args.input.read_bytes()
    need(args.expected_sha256 == BASE_SHA and sha256(before) == BASE_SHA and len(before) == BASE_BYTES,
         "Production page changed; review its exact current contents before updating this base pin")
    candidate = prepare(before.decode("utf-8"), manifest).encode("utf-8")
    with args.output.open("xb") as handle:
        handle.write(candidate)
    try:
        result = subprocess.run(["php", "-l", str(args.output)], capture_output=True, text=True, timeout=30)
        need(result.returncode == 0, "Candidate PHP syntax check failed")
    except Exception:
        args.output.unlink()
        raise
    print(json.dumps({"before_sha256": BASE_SHA, "after_sha256": sha256(candidate),
                      "output_bytes": len(candidate), "existing_content_and_links_unchanged": True,
                      "debian13_hold_retained": True, "php_lint": "pass", "live_deployment": False}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
