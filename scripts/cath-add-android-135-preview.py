#!/usr/bin/env python3
"""Prepare one new Android 1.0.35 section after exact qualification.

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

from cath_android_135_gate import GateError, TAG, need, sha256, verify_local

BASE_SHA = "3081379a33cff3b622e62ba03349fc506082739bb71f6be0a803a0cb7048ddd2"
BASE_BYTES = 53065
SECTION = '''<section id="cath-wallet-android-preview-135">
<h3><?= ['cs'=>'Android 1.0.35 (135) · opravné zkušební vydání', 'en'=>'Android 1.0.35 (135) · preview update', 'de'=>'Android 1.0.35 (135) · Vorschau-Update'][$lang] ?></h3>
<p><?= ['cs'=>'Pokračování potvrzené PQ migrace po znovuotevření peněženky nově ověří původní podepsaný souhlas se stejným PQ klíčem. Platný souhlas umožní připravit další dávku bez opakovaného výběru zálohy. Každou novou dávku stále schválíte po kontrole částky a poplatku. Přehled přidává přesný součet potvrzených běžných a PQ prostředků; při aktualizaci označí poslední ověřený PQ zůstatek. Čekající platby se nezapočítají dvakrát.', 'en'=>'After reopening the wallet, confirmed PQ migration can continue by verifying the original signed consent for the same PQ key. Valid consent allows another batch to be prepared without selecting the backup again. Each new batch still requires approval after reviewing its amount and fee. The overview adds an exact total of confirmed ordinary and PQ funds and labels the last verified PQ balance while updating. Pending payments are not counted twice.', 'de'=>'Nach erneutem Öffnen der Wallet kann eine bestätigte PQ-Migration fortgesetzt werden, indem die ursprüngliche signierte Zustimmung für denselben PQ-Schlüssel geprüft wird. Eine gültige Zustimmung ermöglicht die Vorbereitung einer weiteren Übertragung ohne erneute Auswahl der Sicherung. Jede neue Übertragung wird nach Prüfung von Betrag und Gebühr bestätigt. Die Übersicht ergänzt die genaue Summe bestätigter regulärer und PQ-Mittel und kennzeichnet bei der Aktualisierung den zuletzt verifizierten PQ-Stand. Ausstehende Zahlungen werden nicht doppelt gezählt.'][$lang] ?></p>
<p><?= ['cs'=>'Aktualizace z původní 1.0.34 byla ověřena přes stažení v peněžence, kontrolu stejného vydavatelského podpisu a systémový instalátor Androidu. V Nastavení zvolte Zkontrolovat aktualizace a nainstalujte aktualizaci přes stávající aplikaci. Testovací peněženka, klíče, adresa, kontakt a odemčení původním heslem zůstaly zachované.', 'en'=>'The update from the original 1.0.34 was verified through in-wallet download, the same publisher-signature check and the Android system installer. In Settings choose Check for updates and install over the existing application. The test wallet, keys, address, contact and original-password unlock were preserved.', 'de'=>'Das Update von der ursprünglichen 1.0.34 wurde über Download in der Wallet, Prüfung derselben Herausgebersignatur und den Android-Systeminstaller geprüft. In den Einstellungen nach Updates suchen und über die vorhandene App installieren. Test-Wallet, Schlüssel, Adresse, Kontakt und Entsperrung mit dem bisherigen Passwort blieben erhalten.'][$lang] ?></p>
<p><?= ['cs'=>'Průchod aktualizací byl ověřen na emulátoru s prázdnou testovací peněženkou. Pokračování dávek ověřují samostatné testy řízení migrace, historie a rozhraní v CS/EN/DE. Nejde o test převodu skutečných prostředků ani o ověření konkrétního telefonu. Soukromá PQ migrace a společná platba z běžného a PQ zůstatku zůstávají mimo tuto opravu.', 'en'=>'The upgrade flow was verified on an emulator with an empty test wallet. Separate migration-controller, history and CS/EN/DE interface tests verify batch continuation. This is not a funded-transfer or physical-device qualification. Private PQ migration and combined ordinary/PQ payments remain outside this fix.', 'de'=>'Der Update-Ablauf wurde im Emulator mit einer leeren Test-Wallet geprüft. Separate Tests von Migrationssteuerung, Verlauf und Oberfläche in CS/EN/DE prüfen das Fortsetzen weiterer Übertragungen. Dies qualifiziert weder einen Transfer echter Mittel noch ein bestimmtes Telefon. Private PQ-Migration und kombinierte Zahlungen aus regulären und PQ-Guthaben sind nicht Teil dieser Korrektur.'][$lang] ?></p>
<p><a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.35.apk">Android ARM64 · 1.0.35</a> · <a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.35-SHA256SUMS.txt">SHA-256</a>: <code>__APK_SHA__</code></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-android-v1.0.35-preview"><?= ['cs'=>'Podrobnosti vydání a ověření', 'en'=>'Release and verification details', 'de'=>'Release- und Prüfdetails'][$lang] ?></a></p>
</section>
'''


def prepare(source, manifest):
    anchor = '<section id="cath-wallet-android-preview-134">'
    need(source.count(anchor) == 1, "Expected Android .34 section is missing or ambiguous")
    need('id="cath-wallet-android-preview-135"' not in source, "Android .35 is already present")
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
