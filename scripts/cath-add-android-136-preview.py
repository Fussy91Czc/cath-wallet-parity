#!/usr/bin/env python3
"""Prepare one qualified Android 1.0.36 section without changing other channels."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

from cath_android_136_gate import GateError, TAG, need, sha256, verify_local

BASE_SHA = "8555745d1223b5a1c049c50fe0932d2f72d91746dca4026ec2d7ac93ac7961b7"
BASE_BYTES = 57588
SECTION = '''<section id="cath-wallet-android-preview-136">
<h3><?= ['cs'=>'Android 1.0.36 (136) · srozumitelný PQ převod', 'en'=>'Android 1.0.36 (136) · clearer PQ transfers', 'de'=>'Android 1.0.36 (136) · verständlichere PQ-Übertragung'][$lang] ?></h3>
<p><?= ['cs'=>'Formulář má jedno hlavní pole pro částku určenou k zabezpečení. Trvalé vysvětlení říká, že se z této částky hradí i síťový poplatek. Rozšířené nastavení odděluje maximální poplatek za jednu dávku; výchozích 0,10 CATH je ochranný limit, nikoli odhad účtovaného poplatku. Před schválením jsou samostatně vidět skutečná částka pod PQ ochranu, skutečný poplatek a celkový úbytek běžných prostředků. Větší převod může vyžadovat několik samostatně schválených dávek.', 'en'=>'The form has one main field for the amount allocated to protection. A persistent explanation says that the network fee is paid from that amount. Advanced settings separate the maximum fee for one batch; the default 0.10 CATH is a safety limit, not an estimate of the charged fee. Before approval, the actual amount protected, actual fee and total ordinary-funds debit are shown separately. Larger transfers can require several individually approved batches.', 'de'=>'Das Formular hat ein Hauptfeld für den zur Absicherung vorgesehenen Betrag. Eine dauerhafte Erklärung weist darauf hin, dass die Netzwerkgebühr aus diesem Betrag bezahlt wird. Die erweiterten Einstellungen trennen die maximale Gebühr pro Übertragung; der Standardwert von 0,10 CATH ist ein Schutzlimit, keine Schätzung der berechneten Gebühr. Vor der Bestätigung werden der tatsächlich geschützte Betrag, die tatsächliche Gebühr und die gesamte Abbuchung getrennt angezeigt. Größere Beträge können mehrere einzeln bestätigte Übertragungen erfordern.'][$lang] ?></p>
<p><?= ['cs'=>'Přehled nyní používá potvrzený běžný zůstatek ze stejného ověřeného stavu jako celkový součet a vysvětluje převod čekající na potvrzení. Starší výsledek kontroly PQ zůstatku v migračním panelu se po změně řetězce nezobrazuje jako aktuální.', 'en'=>'The overview now uses the confirmed ordinary balance from the same verified snapshot as its total and explains a transfer awaiting confirmation. An older PQ balance scan in the migration panel is no longer presented as current after the chain changes.', 'de'=>'Die Übersicht verwendet jetzt das bestätigte reguläre Guthaben aus demselben verifizierten Stand wie die Gesamtsumme und erklärt ausstehende Bestätigungen. Ein älterer PQ-Prüfstand im Migrationsformular wird nach einer Änderung der Blockchain nicht mehr als aktuell angezeigt.'][$lang] ?></p>
<p><?= ['cs'=>'Vydání zachovává původní podpis aplikace a stejné nativní transakční knihovny. Ověření zahrnuje testy částek, řízení migrace, rozhraní v CS/EN/DE a instalaci aktualizace 1.0.35 → 1.0.36 přes existující aplikaci na emulátoru s prázdnou testovací peněženkou. Test nepoužívá skutečné prostředky. V Nastavení zvolte Zkontrolovat aktualizace nebo stáhněte APK níže.', 'en'=>'This release preserves the original application signature and native transaction libraries. Verification includes amount, migration-controller and CS/EN/DE interface tests, plus an upgrade installation from 1.0.35 to 1.0.36 over the existing application on an emulator with an empty test wallet. No real funds are used. Choose Check for updates in Settings or download the APK below.', 'de'=>'Diese Version behält die ursprüngliche App-Signatur und die nativen Transaktionsbibliotheken bei. Geprüft werden Beträge, Migrationssteuerung und die Oberfläche in CS/EN/DE sowie die Installation des Updates von 1.0.35 auf 1.0.36 über die bestehende App im Emulator mit einer leeren Test-Wallet. Es werden keine echten Mittel verwendet. In den Einstellungen nach Updates suchen oder die APK unten herunterladen.'][$lang] ?></p>
<p><a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.36.apk">Android ARM64 · 1.0.36</a> · <a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.36-SHA256SUMS.txt">SHA-256</a>: <code>__APK_SHA__</code></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-android-v1.0.36-preview"><?= ['cs'=>'Podrobnosti vydání a ověření', 'en'=>'Release and verification details', 'de'=>'Release- und Prüfdetails'][$lang] ?></a></p>
</section>
'''


def prepare(source, manifest):
    anchor = '<section id="cath-wallet-android-preview-135">'
    need(source.count(anchor) == 1, "Expected Android .35 section missing or ambiguous")
    need('id="cath-wallet-android-preview-136"' not in source, "Android .36 already present")
    need(source.count('id="cath-wallet-debian13-review"') == 1, "Debian 13 hold missing")
    need(manifest["tag"] == TAG, "Wrong release target")
    section = SECTION.replace("__APK_SHA__", manifest["artifact"]["sha256"])
    candidate = source.replace(anchor, section + anchor, 1)
    need(candidate.replace(section, "", 1) == source, "Existing content changed")
    href = r'href\s*=\s*(["\'])(.*?)\1'
    need(re.findall(href, candidate.replace(section, "", 1)) == re.findall(href, source), "Existing link changed")
    need(not re.search(r'href=["\'][^"\']*CATH-Wallet-[0-9.]+-Debian13-amd64\.deb', candidate),
         "A held Debian 13 binary remains in updater feed")
    need(len(candidate.encode("utf-8")) < 256 * 1024, "Updater page exceeds read bound")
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
         "Production page changed; inspect it before revising the base identity")
    candidate = prepare(before.decode("utf-8"), manifest).encode("utf-8")
    with args.output.open("xb") as handle:
        handle.write(candidate)
    result = subprocess.run(["php", "-l", str(args.output)], capture_output=True, text=True, timeout=30)
    need(result.returncode == 0, "Candidate PHP syntax failed; candidate has not been deployed")
    print(json.dumps({"before_sha256": BASE_SHA, "after_sha256": sha256(candidate),
                      "output_bytes": len(candidate), "existing_content_and_links_unchanged": True,
                      "debian13_hold_retained": True, "php_lint": "pass", "live_deployment": False}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
