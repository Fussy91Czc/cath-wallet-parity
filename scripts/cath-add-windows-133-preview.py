#!/usr/bin/env python3
"""Prepare one new Windows preview page candidate after actual normal GUI QA.

Reads the exact reviewed page; writes a new file only after evidence gates and
PHP syntax validation. No server/API calls, live replacement or wallet launch.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from cath_windows_release_gate import GateError, PACKAGE_SHA, TAG, need, verify_local

BASE_SHA256 = "0865ea2e6f72c7797c9e461b377e3e78a3a1bc434f70d3c0e10dbbbb2b8e9b80"
SECTION_ID = "cath-wallet-windows-preview-133"
ANCHOR = '<section id="cath-wallet-desktop-preview-131">'
PROTECTED = ("cath-wallet-android-preview-133", "cath-wallet-debian13-review", "cath-wallet-current-127")
SECTION = '''<section id="cath-wallet-windows-preview-133">
<h3><?= ['cs'=>'Windows x64 1.0.33 · zkušební vydání', 'en'=>'Windows x64 1.0.33 · preview', 'de'=>'Windows x64 1.0.33 · Vorschau'][$lang] ?></h3>
<p><?= ['cs'=>'Přehled samostatně zobrazuje běžné a postkvantové prostředky a označuje neověřený stav. Tato verze nezavádí společnou platbu z obou zdrojů ani soukromou PQ migraci.', 'en'=>'The overview separates ordinary and post-quantum funds and labels unverified state. This version does not introduce combined payments from both balances or private PQ migration.', 'de'=>'Die Übersicht trennt reguläre und Post-Quanten-Mittel und kennzeichnet ungeprüfte Zustände. Diese Version führt weder Zahlungen aus beiden Guthaben noch private PQ-Migration ein.'][$lang] ?></p>
<p><?= ['cs'=>'Ve staré peněžence otevřete Nastavení, zvolte Zkontrolovat aktualizace a Otevřít oficiální stažení. Po stažení ZIP peněženku zavřete a nahraďte pouze její programové soubory. Poté ji znovu spusťte; zachovejte složku s daty peněženky, původní heslo i zálohu. Aktualizátor otevře prohlížeč, výměnu přenosného programu neprovádí automaticky.', 'en'=>'In the old wallet open Settings, choose Check for updates and Open official download. After downloading the ZIP, close the wallet and replace only its program files. Then reopen it; retain the wallet data directory, original password and backup. The updater opens the browser; it does not automatically replace the portable program.', 'de'=>'In der alten Wallet die Einstellungen öffnen, nach Updates suchen und den offiziellen Download öffnen. Nach dem ZIP-Download die Wallet schließen und nur die Programmdateien ersetzen. Danach erneut starten; Wallet-Datenverzeichnis, ursprüngliches Passwort und Sicherung behalten. Der Updater öffnet den Browser; er ersetzt das portable Programm nicht automatisch.'][$lang] ?></p>
<p><?= ['cs'=>'Aktualizace z 1.0.31 byla ověřena v běžném grafickém rozhraní na oddělené Windows testovací instalaci s prázdnou peněženkou: původní aktualizátor vybral správný balík, prohlížeč jej stáhl a 1.0.33 odemkla stejnou peněženku se zachovanou adresou, kontaktem a souborem klíčů. Zdroj aktualizace při testu poskytoval místní HTTPS server. Funkční ověření nepředstavuje antivirové schválení; stav ochrany se při testu neměnil a bezpečnostní varování se neobcházela.', 'en'=>'The update from 1.0.31 was verified in the normal graphical interface on an isolated Windows test installation with an empty wallet: the old updater selected the correct package, the browser downloaded it, and 1.0.33 unlocked the same wallet with its address, contact and key file preserved. The test update source was a local HTTPS server. Functional verification is not antivirus clearance; protection settings were unchanged and security warnings were not bypassed.', 'de'=>'Das Update von 1.0.31 wurde in der normalen grafischen Oberfläche auf einer getrennten Windows-Testinstallation mit leerer Wallet geprüft: Der alte Updater wählte das richtige Paket, der Browser lud es herunter und 1.0.33 entsperrte dieselbe Wallet mit erhaltener Adresse, Kontakt und Schlüsseldatei. Die Update-Quelle im Test war ein lokaler HTTPS-Server. Die Funktionsprüfung ist keine Antivirus-Freigabe; Schutzeinstellungen blieben unverändert und Sicherheitswarnungen wurden nicht umgangen.'][$lang] ?></p>
<p><a href="/cath/downloads/CATH-Wallet-1.0.33-Windows-x64.zip">Windows x64 · 1.0.33 (ZIP)</a> · <a href="/cath/downloads/CATH-Wallet-1.0.33-Windows-SHA256SUMS.txt">SHA-256</a>: <code>__PACKAGE_SHA__</code></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/__TAG__">GitHub · Windows preview</a> · <a href="https://github.com/Fussy91Czc/cath-wallet-parity/blob/__TAG__/wallet-releases/1.0.33/windows-preview-manifest.json"><?= ['cs'=>'Podklady a omezení ověření', 'en'=>'Verification evidence and limits', 'de'=>'Prüfnachweise und Einschränkungen'][$lang] ?></a></p>
</section>
'''.replace("__PACKAGE_SHA__", PACKAGE_SHA).replace("__TAG__", TAG)

REPLACEMENTS = {
    'Windows zůstává na dosavadní verzi, Debian 13 je dočasně pozastaven. Android má vlastní sekci níže.':
        'Windows a Android mají vlastní sekce níže; Debian 13 je dočasně pozastaven.',
    'Windows remains on its previous version; Debian 13 is temporarily on hold. Android has a separate section below.':
        'Windows and Android have separate sections below; Debian 13 remains temporarily on hold.',
    'Windows bleibt bei seiner bisherigen Version; Debian 13 ist vorübergehend ausgesetzt. Android hat einen eigenen Abschnitt unten.':
        'Windows und Android haben eigene Abschnitte unten; Debian 13 bleibt vorübergehend ausgesetzt.',
}


def section(source, identifier):
    matches = re.findall(r'<section id="' + re.escape(identifier) + r'">.*?</section>', source, re.DOTALL)
    need(len(matches) == 1, "A protected platform section is missing or ambiguous")
    return matches[0]


def prepare(source):
    need(source.count(ANCHOR) == 1, "Expected Windows/Linux 1.0.31 anchor changed")
    need('id="' + SECTION_ID + '"' not in source, "Windows 1.0.33 section already exists")
    need('href="/cath/downloads/CATH-Wallet-1.0.33-Windows-x64.zip"' not in source,
         "Windows 1.0.33 is already in the updater feed")
    before_sections = {identifier: section(source, identifier) for identifier in PROTECTED}
    candidate = source
    for before, after in REPLACEMENTS.items():
        need(candidate.count(before) == 1, "Expected platform-status wording changed")
        candidate = candidate.replace(before, after, 1)
    candidate = candidate.replace(ANCHOR, SECTION + ANCHOR, 1)
    href = r'href\s*=\s*(["\'])(.*?)\1'
    need(re.findall(href, source) == re.findall(href, candidate.replace(SECTION, "", 1)),
         "A pre-existing link changed or moved")
    for identifier, original in before_sections.items():
        need(section(candidate, identifier) == original, "An unrelated platform/stable section changed")
    need(not re.search(r'href=["\'][^"\']*CATH-Wallet-[0-9.]+-Debian13-amd64\.deb', candidate),
         "A held Debian 13 binary would enter the update feed")
    need(candidate.count('href="/cath/downloads/CATH-Wallet-1.0.33-Windows-x64.zip"') == 1,
         "Windows updater link is missing or duplicated")
    return candidate


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    # No bypass flag: the template cannot generate publication claims while
    # normal GUI evidence, exact hashes or screenshot review remain pending.
    verify_local(args.repo_root)
    need(args.input.resolve() != args.output.resolve(), "Candidate output must differ from the input")
    need(not args.output.exists(), "Candidate output already exists; refusing overwrite")
    before = args.input.read_bytes()
    need(hashlib.sha256(before).hexdigest() == BASE_SHA256, "Live-page baseline changed; reread and review before preparing a new patch")
    candidate = prepare(before.decode("utf-8")).encode("utf-8")
    php = shutil.which("php")
    need(php is not None, "PHP CLI is required to lint the candidate before writing output")
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(prefix="cath-windows-133-", suffix=".php", dir=args.output.parent, delete=False) as handle:
            temporary_path = Path(handle.name)
            handle.write(candidate)
        checked = subprocess.run([php, "-n", "-l", str(temporary_path)], capture_output=True, timeout=30)
        need(checked.returncode == 0, "Candidate PHP syntax check failed")
        with args.output.open("xb") as output:
            output.write(candidate)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
    print(json.dumps({"before_sha256": BASE_SHA256, "candidate_sha256": hashlib.sha256(candidate).hexdigest(),
                      "candidate_bytes": len(candidate), "php_lint": "pass", "existing_links_unchanged": True,
                      "android_133_section_unchanged": True, "debian13_hold_unchanged": True,
                      "stable_127_section_unchanged": True, "live_deployment": False}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
