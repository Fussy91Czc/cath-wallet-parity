#!/usr/bin/env python3
"""Prepare the reviewed Debian 13 channel hold; never edit a live file in place.

The legacy updater scans all matching hrefs, including historical sections.
Published package bytes must remain immutable. Deployment, backups and rollback
are separate from this pure page transformation.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re


MARKER = 'id="cath-wallet-debian13-review"'
TARGET = re.compile(
    r'href\s*=\s*([\"\'])(?:https://lajkto\.eu)?'
    r'/cath/downloads/CATH-Wallet-[0-9]{1,4}\.[0-9]{1,4}\.[0-9]{1,4}'
    r'-Debian13-amd64\.deb\1'
)
NOTICE = '''<section id="cath-wallet-debian13-review">
<h3><?= ['cs'=>'Debian 13: aktualizace dočasně pozastavené', 'en'=>'Debian 13: updates temporarily on hold', 'de'=>'Debian 13: Updates vorübergehend ausgesetzt'][$lang] ?></h3>
<p><?= ['cs'=>'Při přípravě verze 1.0.33 Microsoft Defender označil součást cath-wallet-rpc. Nález se prověřuje; zatím není rozhodnuto, zda jde o skutečnou hrozbu nebo falešný poplach. Archivované balíčky Debian 13 ve verzích 1.0.27, 1.0.31 a 1.0.33 obsahují stejné bajty této součásti. Proto do vyjasnění nenabízíme balíčky Debian 13 v aktualizačním kanálu. Nyní je neinstalujte. Nemažte peněženky ani jejich zálohy.', 'en'=>'During preparation of version 1.0.33, Microsoft Defender flagged the cath-wallet-rpc component. The finding is under review; it has not been determined whether this is a threat or a false positive. The archived Debian 13 packages for versions 1.0.27, 1.0.31 and 1.0.33 contain identical bytes of this component. Debian 13 packages are therefore withheld from the update channel pending review. Do not install them at present. Retain your wallet data and backups.', 'de'=>'Bei der Vorbereitung von Version 1.0.33 meldete Microsoft Defender die Komponente cath-wallet-rpc. Der Befund wird geprüft; ob eine Bedrohung oder ein Fehlalarm vorliegt, ist noch ungeklärt. Die archivierten Debian-13-Pakete der Versionen 1.0.27, 1.0.31 und 1.0.33 enthalten identische Bytes dieser Komponente. Bis zur Klärung werden Debian-13-Pakete im Update-Kanal nicht angeboten. Bitte derzeit nicht installieren. Wallet-Daten und Sicherungen aufbewahren.'][$lang] ?></p>
<p><a href="https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/Debian13-security-hold.md"><?= ['cs'=>'Stav prověření a doložené podklady', 'en'=>'Review status and evidence', 'de'=>'Prüfstatus und Belege'][$lang] ?></a></p>
</section>
'''


def prepare(source: str) -> tuple[str, int]:
    if MARKER in source:
        raise ValueError('Debian 13 hold is already present; review current page')
    anchor = '<section id="cath-wallet-current-127">'
    if source.count(anchor) != 1:
        raise ValueError('Expected stable-release section is missing or ambiguous')
    candidate, count = TARGET.subn('href="#cath-wallet-debian13-review"', source)
    if not count:
        raise ValueError('No matching Debian 13 download links found')
    headings = {
        'Aktuální peněženky 1.0.27 na všech šesti platformách':
            'Stabilní vydání 1.0.27 · Debian 13 dočasně pozastaven',
        'Current wallets 1.0.27 on all six platforms':
            'Stable release 1.0.27 · Debian 13 temporarily on hold',
        'Aktuelle Wallets 1.0.27 für alle sechs Plattformen':
            'Stabile Version 1.0.27 · Debian 13 vorübergehend ausgesetzt',
    }
    for before, after in headings.items():
        if candidate.count(before) != 1:
            raise ValueError('Expected stable-release heading changed')
        candidate = candidate.replace(before, after, 1)
    candidate = candidate.replace(anchor, NOTICE + anchor, 1)
    if TARGET.search(candidate):
        raise AssertionError('A Debian 13 download remains in the updater feed')
    return candidate, count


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
    candidate, count = prepare(before.decode('utf-8'))
    data = candidate.encode('utf-8')
    with args.output.open('xb') as output:
        output.write(data)
    print(json.dumps({
        'before_sha256': digest,
        'after_sha256': hashlib.sha256(data).hexdigest(),
        'replaced_download_links': count,
        'output_bytes': len(data),
        'live_deployment': False,
    }, indent=2))


if __name__ == '__main__':
    main()
