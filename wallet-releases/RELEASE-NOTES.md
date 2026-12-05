# CATH Wallet 1.0.23 - Android hotfix

## CZ
- Přehled a Nastavení ukazují černobílý štít a skutečný stav zálohy.
- Již ověřený klíč z 1.0.22 je zachován. Automatická připomínka se po ověření nevrací.
- Po novém úspěšném uložení zálohy se zachová veřejný identifikátor; ověření lze dokončit po restartu bez vytváření dalšího klíče.
- Aktualizace používá původní Android podpis. Instaluj přes stávající aplikaci, neodinstalovávej ji.
- Pokud byla záloha ve starší verzi pouze uložena bez ověření, její stav nelze zpětně odvodit. Použij Ověřit existující zálohu.
- Ověřená záloha sama nechrání dosavadní mince. PQ převody na mainnetu nejsou v této verzi aktivní. Nativní RPC, konsenzus a zůstatky zůstávají beze změny.

## EN
The Overview and Settings now show the backup state separately from confirmed PQ funds. A previously verified owner is preserved. New saved-but-unverified backups retain their public commitment across restarts. The reminder no longer opens for a saved or verified backup. Same Android signing identity as 1.0.22. Update in place; do not uninstall. Mainnet PQ transfers are not enabled. Older exported-only backups must still be verified; no funds move in this release.

## DE
Übersicht und Einstellungen zeigen den Sicherungsstatus getrennt vom PQ-Schutz der Mittel. Ein bereits überprüfter Schlüssel bleibt erhalten. Der öffentliche Identifikator einer neu gespeicherten Sicherung bleibt über Neustarts erhalten. Die Erinnerung erscheint bei gespeicherten oder überprüften Sicherungen nicht erneut. Dieselbe Android-Signatur wie 1.0.22. Als Update installieren, nicht deinstallieren. PQ-Überweisungen im Mainnet sind noch nicht aktiv. Eine ältere nur exportierte Sicherung muss noch überprüft werden.

## Internal QA
Six Linux test suites passed, including durable backup state, previous owner compatibility, reminder and layouts. Android ARM64 signed build verified against the prior certificate and unchanged RPC engine. In-place update on isolated Android 15 emulator preserved the installed wallet; final grayscale shield rendered. Full physical-phone backup restore flow was not rerun for this hotfix. No production wallet data or real coins were accessed.


# CATH Wallet 1.0.23 - Desktop hotfix

## CZ
Windows x64, Debian 13, Ubuntu 22.04, Linux AppImage a Debian 11 Legacy nyní obsahují stejnou opravu stavu PQ zálohy jako Android 1.0.23. Zachovávají existující ověřený identifikátor klíče, ukládají rozpracované ověření a neotevírají automatickou výzvu po uložení nebo ověření zálohy. Šedý štít a stav zálohy jsou v Přehledu a Nastavení. Záloha není potvrzením ochrany mincí.
Aktualizuj celé balení v jeho vlastní instalační složce. Neměň ani nemaž složky s peněženkami. Nativní RPC, produkční konsenzus a dosavadní prostředky se nemění.

## EN
All five desktop packages contain the same backup-state fix as Android 1.0.23. Previously verified keys remain registered; newly saved backups can be verified after restarting. The reminder does not reopen for saved or verified backups. The grey shield and separate backup status appear in Overview and Settings. No mainnet PQ migration or spending is enabled. Preserve existing wallet data.

## DE
Alle fünf Desktop-Pakete enthalten dieselbe Korrektur des Sicherungsstatus wie Android 1.0.23. Bereits überprüfte Schlüssel bleiben registriert; neu gespeicherte Sicherungen können nach einem Neustart überprüft werden. Die Erinnerung erscheint bei gespeicherten oder überprüften Sicherungen nicht erneut. Das graue Schild und der separate Sicherungsstatus erscheinen in Übersicht und Einstellungen. Keine PQ-Migration oder PQ-Ausgabe im Mainnet. Wallet-Daten bleiben unverändert.

## QA
Windows 12/12, Debian 13 14/14, Debian 11 compatible runtime 13/13. Extracted desktop packages launched at 390 and 1180 pixels; Windows and Debian 13 also at 320 pixels. The three older Linux distributions retain the existing runtime and native engine. Ubuntu and AppImage were tested inside the compatible Debian 11 environment, not on separate physical installations. AppImage filesystem extraction used its pinned runtime offset because /proc/self/exe was unavailable in the isolated chroot. Existing Windows media codec capability warnings remained, not QML failures.
The published Android package is signed with the original certificate. Desktop archives are checksum-verified; this is not a hybrid-signed node update. Mainnet activation remains inactive. Native source and unchanged Linux dependency archives remain available under the prior 1.0.22 release.
