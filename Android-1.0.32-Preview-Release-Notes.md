# CATH Wallet Android 1.0.32 — integrity hotfix preview

Android ARM64 · `eu.lajkto.cathwallet` · versionCode 132 · original publisher signature.

## Čeština
- Oprava verze vestavěného uzlu: 1.0.31 kontrolovala testovací označení, přestože obsahovala originální uzel CATH 1.2.0. 1.0.32 používá ověřený produkční profil; kontrola podpisu a integrity zůstává zapnutá.
- Aktualizujte přes starou instalaci: Nastavení → Aktualizace peněženky → Zkontrolovat aktualizace. Neodinstalovávejte ani nemažte data. Android vyžaduje potvrzení instalace.
- V izolovaném Androidu 15 prošla aktualizace přes 1.0.31 a start aplikace. Přibalený uzel skutečně běžel v izolovaném Androidu a přes místní RPC vrátil správnou síť a staking 10 000. Test neověřil plný průchod přes ovládání lokálního exploreru ani příjem při vypnutém displeji na fyzickém telefonu.
- Zůstává dvouminutový zámek, opt-in synchronizace na pozadí, lokální explorer a dřívější oprava mineru. Experimentální export/import řetězce je v této opravě vypnutý. Neaktivuje soukromou PQ ochranu. Stabilní 1.0.27 zůstává k dispozici; aktualizátor Androidu nabízí tuto opravu.

## English
- Fixes the built-in node version check: 1.0.31 expected a test label while the package actually included the official CATH 1.2.0 node. Restores the validated public PQ release profile; integrity and signature checks remain enabled.
- Update over the existing installation. Do not uninstall or clear data. Android requires installation confirmation.
- Same-signer upgrade from 1.0.31 and app launch passed on isolated Android 15. The exact bundled node ran and returned the expected blockchain identity and staking height 10,000 via local RPC. Full app-owned Explorer flow and physical screen-off receipt are not verified.
- Two-minute lock, opt-in background sync, local explorer and the prior miner fix are retained. Experimental chain export/import is disabled in this hotfix. No private PQ activation. Stable 1.0.27 remains available; this repair is offered by the Android updater.

## Deutsch
- Korrigiert die Versionsprüfung des integrierten Knotens. 1.0.31 erwartete eine Testkennung, obwohl der offizielle CATH 1.2.0‑Knoten enthalten war. Das öffentliche PQ‑Freigabeprofil ist wieder aktiv; Integritäts- und Signaturprüfung bleiben eingeschaltet.
- Über die vorhandene App aktualisieren, nicht deinstallieren und keine Daten löschen. Android verlangt eine Installationsbestätigung.
- Update von 1.0.31 und App-Start auf isoliertem Android 15 geprüft. Der integrierte Knoten lieferte über lokales RPC die erwartete Netzwerkidentität und Staking-Höhe 10.000. Der vollständige Explorer-Ablauf in der App und Empfang bei gesperrtem Bildschirm auf einem echten Gerät sind noch nicht verifiziert.
- Zwei-Minuten-Sperre, optionale Hintergrundsynchronisierung, lokaler Explorer und die vorherige Miner-Korrektur bleiben erhalten. Experimenteller Export/Import ist deaktiviert, keine private PQ-Aktivierung. Stabile 1.0.27 bleibt verfügbar; Android bietet dieses Update an.

The release tag records publication notes for the detached signed build; the automatically generated source archive does not reproduce this APK. [BSD 3-Clause license](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/LICENSE).
