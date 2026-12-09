# CATH Wallet 1.0.33 — Android ARM64 preview

Official in-wallet update source: https://lajkto.eu/cath/mainnet/

The overview distinguishes standard and post-quantum funds. An unverified balance is not zero. This update does not introduce combined-source payments or private PQ receipts. Existing public PQ rules and genesis are unchanged.

## Updating an existing wallet

This is an **opt-in preview**. Download the APK attached to this release, open it and confirm the update in Android over the existing installation. Keep your app data and backup; do not uninstall or clear data. At initial publication the ordinary in-app feed still offers 1.0.32. See the [current platform and update status](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/STATUS.md) before choosing a version.

The package remains `eu.lajkto.cathwallet`, version name `1.0.33`, version code `133`, with the same publisher certificate as the public 1.0.32 package. Android retains its final installation confirmation. The exact release qualification and its scope are recorded in the accompanying [Android runtime QA receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/android-1.0.33-release/wallet-releases/1.0.33/android-runtime-qa.json). Source compilation and an emulator test do not establish performance or background reliability on every physical handset.

## Exact qualification and remaining limits

The exact official 1.0.32 → publisher-signed 1.0.33 package-manager update passed. Encrypted keys, the test address and saved contact were preserved, and the actual opened GUI was independently viewed. The **complete original harness exited 1** because an additional GUI-owned RPC probe returned HTTP 401; its authentication mismatch remains unresolved. It is not an all-green automated run.

The original test used `adb install-r`; it did not exercise the complete online downloader and system installer opened from the old app. The same renderer artifacts occurred in .32 and .33 under the isolated emulator. Clean physical-phone rendering, background reliability, payment reception and Helio G99 performance remain unverified. Only a synthetic wallet without funds was used. This GitHub prerelease does not itself promote the ordinary old-wallet update feed.

## CZ

Přehled nyní zřetelně odděluje běžné a postkvantové prostředky. Neověřený zůstatek neznamená nulu. Toto dobrovolné preview zvolíš stažením přiloženého APK a instalací přes existující aplikaci; aktualizaci potvrdíš v Androidu. Běžný aktualizátor při prvním zveřejnění tohoto preview ještě nabízí 1.0.32. Peněženku neodinstalovávej a zachovej její data i zálohu. Toto preview nezavádí soukromé PQ příjmy ani společnou platbu z obou zdrojů. Přesná balíčková aktualizace, zachování dat a vizuální odemčení jsou ověřené; celý původní harness skončil exit 1 kvůli nevyřešenému dodatečnému RPC ověření HTTP 401. Celý online průchod ze staré aplikace ani fyzické telefony tím nejsou ověřené.

## DE

Die Übersicht trennt reguläre und Post-Quanten-Mittel. Ein ungeprüfter Saldo ist nicht null. Diese freiwillige Vorschau über die beigefügte APK auswählen und als Update der bestehenden App in Android bestätigen. Der normale In-App-Updater bietet bei der ersten Veröffentlichung dieser Vorschau weiterhin 1.0.32 an. Die App nicht deinstallieren; Wallet-Daten und Sicherung behalten. Diese Vorschau führt weder private PQ-Eingänge noch Zahlungen aus beiden Quellen ein. Paket-Update, Datenerhalt und visuelle Entsperrung sind geprüft; der vollständige ursprüngliche Test endete wegen einer ungeklärten zusätzlichen RPC-Prüfung mit HTTP 401 und Exit 1. Der gesamte Online-Update-Ablauf aus der alten App und echte Telefone sind damit nicht geprüft.

## Package identity

```text
Package: eu.lajkto.cathwallet
Version: 1.0.33 / 133
Bytes: 47038641
Publisher certificate SHA-256:
d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb

05bd63e792655ce497ce4d0acfdabf158aa1d1bf65652f1271f600e3ad636486  CATH-Wallet-Android-arm64-1.0.33.apk
```

This Android preview mirrors the exact official APK. It does not replace the common stable GitHub release or publish another platform's candidate.
