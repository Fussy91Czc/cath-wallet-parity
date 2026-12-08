# CATH Wallet Android 1.0.31 — preview

**Experimental ARM64 APK only / Experimentální APK jen pro ARM64 / Experimentelle APK nur für ARM64.**
Package: `eu.lajkto.cathwallet` · Version code: `131` · Original release signing certificate unchanged.
APK SHA-256: `154e8cb5a6c3c21c9e9223fe288ff5b44367e52be315d31418406141eb47e62f`
Signing cert SHA-256: `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`

## Čeština
- Po opuštění aplikace se citlivý obsah hned skryje. Peněženka po 120 sekundách vyžaduje odemknutí. Synchronizace vlastního uzlu na pozadí se povoluje zvlášť. Příjem při zamknutém displeji zatím není ověřený.
- Těžba má úpravy SHA-256d a pojistku při nedostatku paměti. Výkon ani stabilitu na fyzickém telefonu s Helio G99 jsme dosud neověřili.
- Lokální prohlížeč vlastního uzlu je pouze pro čtení. Experimentální export/import připravuje data bokem: neobnovuje blockchain a nepřepíná aktivní data uzlu.
- Na izolovaném emulátoru s Androidem 15 prošla aktualizace z 1.0.30 bez odinstalace a start aplikace. Stabilní 1.0.27 ani automatický aktualizační kanál se nemění.

## English
- The wallet hides sensitive content immediately on leaving the app and requires unlocking after 120 seconds. Own-node background synchronization is opt-in. Receiving while the screen is locked has not been verified.
- Mining changes cover SHA-256d and a low-memory guard. Performance and stability on a physical Helio G99 device are unverified.
- The local node explorer is read-only. Experimental export/import only stages data; it does not restore the blockchain or switch the active node data.
- Upgrade from 1.0.30 without uninstalling and application launch passed on an isolated Android 15 emulator. Stable 1.0.27 and the automatic update channel are unchanged.

## Deutsch
- Beim Verlassen der App werden sensible Inhalte sofort ausgeblendet. Nach 120 Sekunden muss die Wallet entsperrt werden. Die Hintergrundsynchronisierung des eigenen Knotens ist optional. Der Empfang bei gesperrtem Bildschirm wurde noch nicht verifiziert.
- Änderungen beim Mining betreffen SHA-256d und den Schutz bei Speichermangel. Leistung und Stabilität auf einem physischen Helio-G99-Gerät wurden noch nicht geprüft.
- Der lokale Knoten-Explorer ist schreibgeschützt. Der experimentelle Export/Import bereitet Daten nur vor. Er stellt die Blockchain nicht wieder her und wechselt die aktiven Knotendaten nicht.
- Das Upgrade von 1.0.30 ohne Deinstallation und der App-Start wurden in einem isolierten Android-15-Emulator getestet. Die stabile Version 1.0.27 und der automatische Update-Kanal bleiben unverändert.

This Android-only preview was built and verified separately. The repository tag is a release reference, not a claim that GitHub's automatic source archives reproduce this APK.
[Repository license (BSD-3-Clause)](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/LICENSE).