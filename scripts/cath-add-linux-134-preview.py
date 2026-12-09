#!/usr/bin/env python3
"""Prepare the qualified Linux .34 section without modifying the live page.

The operator separately backs up the reviewed production page, publishes exact
artifacts, performs compare-before-replace and checks the live shipping parser.
"""
import argparse
from pathlib import Path
import re
import subprocess
from cath_linux_134_gate import need, sha256, verify_local

BASE_SHA = "352919625d0670ab1f05a4733516d3872cb5df6743bb04626513ad4ba1f1de7e"
BASE_BYTES = 48759
SECTION = '''<section id="cath-wallet-linux-134">
<h3><?= ['cs'=>'CATH Wallet 1.0.34 pro Linux x64', 'en'=>'CATH Wallet 1.0.34 for Linux x64', 'de'=>'CATH Wallet 1.0.34 für Linux x64'][$lang] ?></h3>
<p><?= ['cs'=>'Oprava pokračování postkvantové migrace. Jakmile jsou všechny dříve odeslané transakce potvrzené, použijte Pokračovat další dávkou; pokračovat lze také po ukončeném nebo pozastaveném běhu migrace. Peněženka znovu ověří potvrzení a připraví nový náhled. Každou další dávku schvalujete samostatně; samotná příprava nic neodesílá. Dosavadní historie převodů zůstává zachovaná.', 'en'=>'Fixes continuing post-quantum migration. Once every previously submitted transaction is confirmed, choose Continue with another batch; this also supports a stopped or paused migration run. The wallet checks confirmations again and prepares a fresh preview. Every further batch needs its own approval; preparing a preview sends nothing. Existing transfer history is retained.', 'de'=>'Behebt das Fortsetzen der Post-Quanten-Migration. Sobald alle zuvor gesendeten Transaktionen bestätigt sind, Mit einer weiteren Übertragung fortfahren wählen; dies ist auch nach einem beendeten oder pausierten Migrationslauf möglich. Die Wallet prüft die Bestätigungen erneut und erstellt eine neue Vorschau. Jede weitere Übertragung benötigt eine eigene Bestätigung; die Vorbereitung sendet nichts. Der bisherige Verlauf bleibt erhalten.'][$lang] ?></p>
<p><?= ['cs'=>'Aktualizace 1.0.33 → 1.0.34 byla ověřena na Ubuntu 22.04 a Debianu 11 s prázdnými testovacími peněženkami: správný výběr balíčku, stažení, instalace nebo výměna programu, zachování klíčů, adresy a kontaktu i odemčení původním heslem. AppImage bylo ověřeno v režimu rozbalení a spuštění bez FUSE. Zachovejte existující data a zálohu.', 'en'=>'The 1.0.33 → 1.0.34 upgrade was verified on Ubuntu 22.04 and Debian 11 with empty test wallets: correct package selection, download, installation or portable replacement, preserved keys, address and contact, and unlock with the original password. AppImage was verified using extract-and-run without FUSE. Retain your existing data and backup.', 'de'=>'Das Update 1.0.33 → 1.0.34 wurde unter Ubuntu 22.04 und Debian 11 mit leeren Test-Wallets geprüft: richtige Paketauswahl, Download, Installation oder Austausch des portablen Programms, unveränderte Schlüssel, Adresse und Kontakt sowie Entsperrung mit dem bisherigen Passwort. AppImage wurde im Extract-and-run-Modus ohne FUSE geprüft. Vorhandene Daten und Sicherung behalten.'][$lang] ?></p>
<p><?= ['cs'=>'Po schválení nové migrační dávky se nevracejte ke starší aplikaci: nový formát migrační historie starší verze neumějí číst. Tato oprava nepřidává soukromou PQ migraci ani společnou platbu z běžného a PQ zůstatku. Převody skutečných prostředků vyžadují vaše samostatné schválení.', 'en'=>'After approving a new migration batch, do not downgrade the application: earlier versions cannot read the new migration-history format. This repair does not add private PQ migration or combined ordinary/PQ payments. Transfers of actual funds require your separate approval.', 'de'=>'Nach der Bestätigung einer neuen Migrationsübertragung die Anwendung nicht auf eine ältere Version zurücksetzen: Frühere Versionen können das neue Verlaufsformat nicht lesen. Diese Korrektur ergänzt weder private PQ-Migration noch kombinierte Zahlungen aus regulären und PQ-Guthaben. Die Übertragung echter Mittel benötigt Ihre gesonderte Bestätigung.'][$lang] ?></p>
<p><a href="/cath/downloads/CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb">Ubuntu 22.04 amd64 · 1.0.34 (DEB)</a> · <a href="/cath/downloads/CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz">Debian 11 Legacy · 1.0.34 (tar.gz)</a> · <a href="/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage">Linux x64 AppImage · 1.0.34</a> · <a href="/cath/downloads/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt">SHA-256</a></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.34"><?= ['cs'=>'Podrobnosti vydání a ověření', 'en'=>'Release and verification details', 'de'=>'Release- und Prüfdetails'][$lang] ?></a></p>
</section>
'''


def prepare(source):
    anchor = '<section id="cath-wallet-linux-133">'
    need(source.count(anchor) == 1, "Expected Linux .33 section changed")
    need('id="cath-wallet-linux-134"' not in source, "Linux .34 section already exists")
    need(source.count('id="cath-wallet-debian13-review"') == 1, "Debian 13 hold changed")
    candidate = source.replace(anchor, SECTION + anchor, 1)
    need(candidate.replace(SECTION, "", 1) == source, "Unrelated page content changed")
    need(not re.search(r'href=["\'][^"\']*CATH-Wallet-[0-9.]+-Debian13-amd64\.deb', candidate),
         "A held Debian 13 package is linked by the updater feed")
    need(len(candidate.encode()) < 256 * 1024, "Page exceeds the shipping updater bound")
    return candidate


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("input", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--repo-root", type=Path, default=Path.cwd())
    p.add_argument("--expected-sha256", required=True)
    args = p.parse_args()
    manifest = verify_local(args.repo_root.resolve())
    need(manifest["tag"] == "cath-wallet-linux-v1.0.34", "Unexpected release")
    before = args.input.read_bytes()
    need(args.expected_sha256 == BASE_SHA and sha256(before) == BASE_SHA and len(before) == BASE_BYTES,
         "The live base changed; review it before updating the pin")
    candidate = prepare(before.decode()).encode()
    with args.output.open("xb") as output:
        output.write(candidate)
    result = subprocess.run(["php", "-l", str(args.output)], capture_output=True, text=True, timeout=30)
    need(result.returncode == 0, "Candidate PHP syntax failed; live page was not changed")
    print("Prepared qualified Linux .34 section; SHA-256 " + sha256(candidate))


if __name__ == "__main__":
    main()
