# CATH Wallet 1.0.33 — Android ARM64 preview

Official in-wallet update source: https://lajkto.eu/cath/mainnet/

The overview distinguishes standard and post-quantum funds. An unverified balance is not zero. This update does not introduce combined-source payments or private PQ receipts. Existing public PQ rules and genesis are unchanged.

## Updating an existing wallet

Open **Settings → Wallet updates → Check for updates**, download the verified package, and confirm the update in Android. Keep the existing app data and your backup; do not uninstall or clear data. At the initial GitHub publication this was an opt-in preview and the ordinary feed still offered 1.0.32. The ordinary update feed now offers Android 1.0.33 preview; CS/EN/DE feed selection was verified separately after deployment. See the [current platform and update status](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/STATUS.md).

The package remains `eu.lajkto.cathwallet`, version name `1.0.33`, version code `133`, with the same publisher certificate as the public 1.0.32 package. Android retains its final installation confirmation.

The [live-feed deployment receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/Android-feed-promotion.json) records the exact shipping parser's selection in CS/EN/DE, unchanged protected files, and the initial automatic rollback when an immediate check served the previous cached page. The successful atomic deployment refreshed the file timestamp and passed all three language checks. Debian 13 remains withheld from the feed.

## New direct in-app qualification

In a separate **operator-assisted, controlled-HTTPS API 35 emulator test**, the exact public .32 app's update button found .33, Android DownloadManager fetched the unchanged publisher-signed APK, and the old app verified its package/version/publisher signature. The old app then opened the normal Android installation-source permission and system update confirmation. After confirmation, Android installed .33 without using `adb install-r` for the upgrade. The original UID, first-install time, encrypted keys, synthetic address/contact and original-password GUI unlock were preserved.

The controlled server payload, verified app cache and installed APK independently matched the published SHA-256. This does not claim that .32 itself downloads an external checksum file. TLS validation and the publisher pin remained active; the disposable guest trusted a QA CA and public egress was blocked.

[Full direct-update report and screenshots](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/Android-direct-update-verification.md) · [machine-readable direct-update evidence](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/android-direct-update-qa.json).

## Preserved history and remaining limits

The earlier, separate package-manager test used `adb install-r`. Its complete harness still records **exit 1 / HTTP 401** from an auxiliary authenticated GUI-RPC probe. Its original [receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/android-runtime-qa.json) remains unchanged. The new direct-update controller exited 0 with operator assistance; it is not a relabeling of the old run or a claim that every helper invocation passed unattended.

Only a synthetic zero-funds wallet was used. Shared .32/.33 SwiftShader artifacts remain; clean physical-phone rendering, background reliability, payment reception and Helio G99 performance were not established. The controlled offline balance display does not establish synchronized live balances.

Public 1.0.27 was checked **statically only**: exact APK hash, package identity, original publisher certificate and increasing version code 127 → 132 → 133. **A runtime .27 → .33 update was not tested.** This qualification covers the actual .32 → .33 path, not every historical Android version or OEM installer.

## CZ

Přehled nyní zřetelně odděluje běžné a postkvantové prostředky. Neověřený zůstatek neznamená nulu. Aktualizaci spustíš ve stávající aplikaci přes **Nastavení → Aktualizace peněženky → Zkontrolovat aktualizace** a potvrdíš ji v Androidu. Peněženku neodinstalovávej; zachovej data i zálohu. Běžný aktualizátor nyní nabízí Android 1.0.33 preview; výběr živého feedu byl po nasazení ověřen v CS/EN/DE.

Nový test ověřil skutečný průchod .32 → .33 z aplikace přes DownloadManager a běžný systémový instalátor, zachování testovací peněženky a odemčení původním heslem. Šlo o řízené HTTPS v emulátoru s obsluhou. Starší oddělený install-r harness nadále eviduje exit 1 a RPC HTTP 401. U .27 je potvrzená jen statická kompatibilita; její runtime upgrade ani fyzické telefony nejsou tímto výsledkem ověřené. Preview nezavádí soukromé PQ příjmy ani společnou platbu z obou zdrojů.

## DE

Die Übersicht trennt reguläre und Post-Quanten-Mittel. Ein ungeprüfter Saldo ist nicht null. Das Update in der bestehenden App unter **Einstellungen → Wallet-Updates → Nach Updates suchen** starten und in Android bestätigen. Die App nicht deinstallieren; Wallet-Daten und Sicherung behalten. Der reguläre Updater bietet jetzt Android 1.0.33 Preview an; die Auswahl im Live-Feed wurde nach der Bereitstellung für CS/EN/DE geprüft.

Ein neuer, bedienerunterstützter Test mit kontrolliertem HTTPS im Emulator prüfte den tatsächlichen Weg .32 → .33 über DownloadManager und den normalen Android-Systeminstaller, Datenerhalt und Entsperrung mit dem bisherigen Passwort. Der frühere separate install-r-Test behält Exit 1 und RPC HTTP 401. Für .27 wurde nur die statische Kompatibilität geprüft; ein Laufzeit-Upgrade von .27 und echte Telefone sind damit nicht verifiziert. Diese Vorschau führt weder private PQ-Eingänge noch Zahlungen aus beiden Quellen ein.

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
