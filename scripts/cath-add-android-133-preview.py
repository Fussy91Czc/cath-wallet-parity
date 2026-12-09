#!/usr/bin/env python3
"""Prepare the Android 1.0.33 preview page after the in-app upgrade gate.

This command writes a new candidate file only. It does not publish an APK,
modify the live page, or substitute for release qualification and rollback.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re


SECTION = '''<section id="cath-wallet-android-preview-133">
<h3><?= ['cs'=>'Android 1.0.33 (133) · zkušební vydání', 'en'=>'Android 1.0.33 (133) · preview', 'de'=>'Android 1.0.33 (133) · Vorschau'][$lang] ?></h3>
<p><?= ['cs'=>'Nový přehled rozlišuje běžné a postkvantové prostředky a označuje neověřený stav. Původní verze 1.0.32 prošla stažením aktualizace přímo z aplikace, ověřením vydavatelského podpisu a potvrzením instalace v Androidu. Verze 1.0.33 zachovala testovací peněženku, adresu i kontakt a odemkla se původním heslem. V Nastavení zvolte Zkontrolovat aktualizace a potvrďte instalaci. Peněženku neodinstalovávejte ani nemažte její data; uchovejte zálohu.', 'en'=>'The new overview distinguishes ordinary and post-quantum funds and labels unverified state. The original 1.0.32 passed in-app update download, publisher-signature verification and Android system installation. Version 1.0.33 preserved the test wallet, address and contact and unlocked with the original password. In Settings choose Check for updates and confirm installation. Do not uninstall the wallet or erase its data; retain your backup.', 'de'=>'Die neue Übersicht unterscheidet reguläre und Post-Quanten-Mittel und kennzeichnet ungeprüfte Zustände. Die ursprüngliche Version 1.0.32 bestand Update-Download in der App, Prüfung der Herausgebersignatur und Android-Systeminstallation. Version 1.0.33 erhielt Test-Wallet, Adresse und Kontakt und ließ sich mit dem ursprünglichen Passwort entsperren. In den Einstellungen nach Updates suchen und die Installation bestätigen. Wallet nicht deinstallieren und keine App-Daten löschen; Sicherung behalten.'][$lang] ?></p>
<p><?= ['cs'=>'Ověření proběhlo na emulátoru Android 15 s prázdnou testovací peněženkou. Emulátor vykazoval stejné grafické artefakty ve verzích 1.0.32 i 1.0.33; čisté vykreslení na fyzickém telefonu, celý lokální explorer, příjem plateb při zamčeném displeji a výkon Helio G99 dosud nebyly ověřeny. Soukromá postkvantová ochrana ani společná platba z obou zůstatků nejsou dostupné.', 'en'=>'Verification used an Android 15 emulator and an empty test wallet. The emulator showed the same rendering artifacts in 1.0.32 and 1.0.33; clean rendering on a physical phone, the complete local explorer, payment receipt with a locked screen and Helio G99 performance remain unverified. Private post-quantum protection and combined payments from both balances are unavailable.', 'de'=>'Geprüft mit einem Android-15-Emulator und einer leeren Test-Wallet. Der Emulator zeigte dieselben Grafikartefakte in 1.0.32 und 1.0.33; fehlerfreie Darstellung auf einem echten Telefon, der vollständige lokale Explorer, Zahlungseingang bei gesperrtem Bildschirm und Helio-G99-Leistung sind noch ungeprüft. Privater Post-Quanten-Schutz und kombinierte Zahlungen aus beiden Guthaben sind nicht verfügbar.'][$lang] ?></p>
<p><a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.33.apk">Android ARM64 · 1.0.33</a> · <a href="/cath/downloads/CATH-Wallet-Android-arm64-1.0.33-SHA256SUMS.txt">SHA-256</a>: <code>05bd63e792655ce497ce4d0acfdabf158aa1d1bf65652f1271f600e3ad636486</code></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/Android-direct-update-verification.md"><?= ['cs'=>'Podklady a omezení ověření', 'en'=>'Verification evidence and limits', 'de'=>'Prüfnachweise und Einschränkungen'][$lang] ?></a></p>
</section>
'''

REPLACEMENTS = {
    'Android, Windows a Debian 13 zůstávají na dosavadních verzích.':
        'Windows zůstává na dosavadní verzi, Debian 13 je dočasně pozastaven. Android má vlastní sekci níže.',
    'Android, Windows and Debian 13 remain on their previous versions.':
        'Windows remains on its previous version; Debian 13 is temporarily on hold. Android has a separate section below.',
    'Android, Windows und Debian 13 bleiben bei ihren bisherigen Versionen.':
        'Windows bleibt bei seiner bisherigen Version; Debian 13 ist vorübergehend ausgesetzt. Android hat einen eigenen Abschnitt unten.',
}


def prepare(source: str) -> str:
    anchor = '<section id="cath-wallet-android-preview-132">'
    if source.count(anchor) != 1:
        raise ValueError('Expected Android 1.0.32 section is missing or ambiguous')
    if 'id="cath-wallet-android-preview-133"' in source:
        raise ValueError('Android 1.0.33 is already present; review the live page')
    if source.count('id="cath-wallet-debian13-review"') != 1:
        raise ValueError('Expected Debian 13 security hold is missing')
    candidate = source
    for before, after in REPLACEMENTS.items():
        if candidate.count(before) != 1:
            raise ValueError('Expected Linux platform-status wording changed')
        candidate = candidate.replace(before, after, 1)
    candidate = candidate.replace(anchor, SECTION + anchor, 1)
    # All pre-existing hrefs, including historical releases and hold anchors,
    # must remain exactly the same and in the same order.
    href = r'href\s*=\s*([\"\'])(.*?)\1'
    before_links = re.findall(href, source)
    retained_links = re.findall(href, candidate.replace(SECTION, '', 1))
    if before_links != retained_links:
        raise AssertionError('An unrelated link changed')
    if re.search(r'href=[\"\'][^\"\']*CATH-Wallet-[0-9.]+-Debian13-amd64\.deb', candidate):
        raise AssertionError('A held Debian 13 binary remains in the updater feed')
    return candidate


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--expected-sha256', required=True)
    args = parser.parse_args()
    before = args.input.read_bytes()
    digest = hashlib.sha256(before).hexdigest()
    if digest != args.expected_sha256:
        raise SystemExit('Input hash changed; inspect the current page before retrying')
    data = prepare(before.decode('utf-8')).encode('utf-8')
    with args.output.open('xb') as output:
        output.write(data)
    print(json.dumps({
        'before_sha256': digest,
        'after_sha256': hashlib.sha256(data).hexdigest(),
        'output_bytes': len(data),
        'existing_links_unchanged': True,
        'debian13_hold_retained': True,
        'live_deployment': False,
    }, indent=2))


if __name__ == '__main__':
    main()
