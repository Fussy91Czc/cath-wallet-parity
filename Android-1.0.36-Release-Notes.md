# CATH Wallet 1.0.36 — Android ARM64

Date: 2026-12-09 · Version code: 136 · Preview update

## Česky

Formulář PQ migrace mohl po vyplnění polí zaměnit částku určenou k zabezpečení s maximálním poplatkem. Verze 1.0.36 tuto nejasnost opravuje.

- Hlavní pole **Kolik CATH chceš zabezpečit** má trvalý popisek a vysvětlení, že se z této částky hradí i síťový poplatek.
- Maximální poplatek je oddělený v rozšířeném nastavení. Výchozích **0,10 CATH je ochranný limit**, nikoli odhad ani automaticky účtovaná částka.
- Náhled samostatně ukazuje skutečnou částku pod PQ ochranu, skutečný síťový poplatek, celkový úbytek běžných prostředků a zbytek pro případné další dávky.
- Větší převod může proběhnout po menších dávkách. Každá se stále připravuje a schvaluje samostatně. Kontrola stavu nic neodesílá.
- Vyplněné hodnoty se neztratí při neúspěšné přípravě nebo zrušení náhledu; nový souhlas a schválení zůstávají povinné. Text souhlasu se na úzkém displeji zalamuje.
- Přehled používá potvrzenou běžnou část ze stejného ověřeného stavu jako celkový součet a vysvětluje čekající převod. Ruční kontrola PQ prostředků je označená jako poslední ověřený stav a starý výsledek se při změně výšky či zjištěného bloku zneplatní.

APK instaluj jako aktualizaci přes stávající aplikaci. Nativní transakční knihovny, klíče, pravidla podepisování a potvrzování se touto opravou nemění.

## English

The migration form could confuse the amount allocated to protection with the maximum network fee after its placeholders disappeared. Persistent labels now distinguish these values. The main amount includes the fee; a separate expandable setting defaults to a **0.10 CATH safety cap**, not an estimate or a charge.

Review shows protected principal, actual fee, total debit and the untransferred remainder separately. Larger transfers can require multiple individually approved batches. Failed or cancelled preparation retains the entries while still requiring fresh acknowledgement and approval. The disclosure text wraps on narrow screens.

The overview pairs its confirmed total with the confirmed ordinary component from the same verified snapshot and explains pending migration. The manual PQ scan is labelled as the last verified result and is invalidated when the wallet height or an observed canonical tip changes. Install over the existing application; native transaction libraries and signing/relay authority remain unchanged.

## Deutsch

Nach dem Ausfüllen konnten die bisherigen Platzhalter den zur Absicherung vorgesehenen Betrag mit der maximalen Netzwerkgebühr verwechselbar machen. Dauerhafte Beschriftungen trennen diese Angaben jetzt. Die Netzwerkgebühr wird aus dem eingegebenen Betrag bezahlt. Die erweiterte Einstellung verwendet standardmäßig **0,10 CATH als Schutzlimit**, nicht als Schätzung oder automatisch berechnete Gebühr.

Die Vorschau zeigt den tatsächlich geschützten Betrag, die tatsächliche Gebühr, die gesamte Abbuchung und den verbleibenden Betrag getrennt. Größere Beträge können mehrere einzeln bestätigte Übertragungen erfordern. Fehlgeschlagene oder abgebrochene Vorbereitungen behalten die Eingaben, verlangen aber weiterhin eine neue Zustimmung und Bestätigung. Der Zustimmungstext wird auf schmalen Bildschirmen umgebrochen.

Die Übersicht verwendet den bestätigten regulären Anteil aus demselben geprüften Stand wie die Gesamtsumme und erklärt ausstehende Bestätigungen. Die manuelle PQ-Prüfung wird als letzter verifizierter Stand bezeichnet und bei geänderter Höhe oder erkanntem geändertem Block ungültig. Über die bestehende App installieren; native Transaktionsbibliotheken und Signaturbefugnisse bleiben unverändert.

## Verification and scope

- Exact source: `bee9767d92de2df158c12d977dbb4236f9182b4a`; all 621 wallet source paths, modes, Git blobs, sizes and SHA-256 values were checked against the build manifest.
- Focused Qt results: 33 migration-controller checks, 24 balance/status checks, 4 recovery checks, 16 scanner checks, and 13 journal checks passed. The existing journal ENOSPC case remains skipped without a dedicated small filesystem.
- Production migration QML passed in CS/EN/DE at 360 and 390 logical pixels. Six clearly labelled synthetic-wallet screenshots were independently reviewed.
- Actual Android 15 emulator upgrade from the exact published 1.0.35 using `adb install -r`: package UID, data directory, first installation time and encrypted keys preserved; original password, address and self-contact verified; new GUI unlocked. All seven required install checks and owned-fixture cleanup passed.
- The four native runtime/OpenSSL payloads are byte-identical to the preceding release. APK v2/v3 signatures and alignment passed with the original publisher certificate.
- Both emulator versions show the same pre-existing SwiftShader diagonal rendering artifacts. This verifies installation, data preservation and unlock, and does not qualify clean rendering on a physical phone. The unchanged in-app HTTPS download/installer flow was previously qualified for 1.0.34 → 1.0.35 and was not repeated here.
- No production wallet, private key or real funds were used for this release qualification. The existing desktop channels and Debian 13 hold are preserved.

## Exact artifact

- Package: `eu.lajkto.cathwallet`
- APK: `CATH-Wallet-Android-arm64-1.0.36.apk`
- Size: **47,075,505 bytes**
- SHA-256: `f100a44429d6e842e53f97f6b197a622130898f31d1cf49ee698c571f49f1522`
- Publisher certificate SHA-256: `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`

[Official APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.36.apk) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.36-SHA256SUMS.txt)
