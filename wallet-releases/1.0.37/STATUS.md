# CATH Wallet — stav vydání 1.0.37

## Veřejná dostupnost k 10. 12. 2026

Android 1.0.37 je zveřejněný na oficiálním LAJKTO webu a nabízí jej aktualizátor peněženky v češtině, angličtině i němčině. GitHub zrcadlení používá samostatný ověřovací workflow; jeho skutečný stav je vidět v [GitHub vydáních](https://github.com/Fussy91Czc/cath-wallet-parity/releases) a [bězích workflow](https://github.com/Fussy91Czc/cath-wallet-parity/actions/workflows/android-1.0.37-release.yml). Samotná přítomnost tohoto dokumentu není potvrzením úspěchu běhu workflow.

| Platforma | Aktuálně veřejně nabízená verze | Celý PQ plán jedním schválením z 1.0.37 |
|---|---|---|
| Android ARM64 | **1.0.37** | Vydáno |
| Windows x64 | **1.0.31** preview | Nový desktopový balíček dosud nevydán |
| Ubuntu 22.04 DEB | **1.0.34** | Nový desktopový balíček dosud nevydán |
| Linux AppImage | **1.0.34** | Nový desktopový balíček dosud nevydán |
| Debian 11 Legacy | **1.0.34** | Nový desktopový balíček dosud nevydán |
| Debian 13 | Aktualizační kanál pozastaven | [Vlastní prověření a neuzavřené kvalifikace](../1.0.34/Debian13-independent-review.md) |

[Stáhnout Android APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.37.apk) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.37-SHA256SUMS.txt) · [Poznámky CZ/EN/DE](../../Android-1.0.37-Release-Notes.md) · [Oficiální aktualizátor](https://lajkto.eu/cath/mainnet/)

## Co se změnilo

Peněženka připraví přesný plán z více samostatných transakcí. Před jedním schválením ukáže skutečný chráněný obnos, souhrn skutečných poplatků, celkový odečet, počet transakcí a nepoužitý zbytek. Výchozí souhrnný limit poplatků je upravitelných 5 CATH; skutečně účtovanou částku ukazuje až připravený plán. Následující transakci odešle až po potvrzení předchozí. Zamknutí, zavření, přesun na pozadí nebo nejistý stav zastaví další odesílání. Restart nikdy neobnoví schválení automaticky. Konsenzuální hranice 16 vstupů na jednu transakci zůstává.

## Přesná identita vydání

- Zdroj sestaveného APK: `15ebd0f2cc4e15848db4ed60a166a5db1e70b67c`.
- 622 souborů GUI; manifest zdrojů SHA-256 `fc069716c8548e2d91a817d6e99523517c09a3cb4129b78a9175fd832b18aae6`.
- Balíček `eu.lajkto.cathwallet`, verze 1.0.37, kód 137, ARM64.
- APK 47 112 369 bajtů; SHA-256 `0cc5a71feda702aa5aec912577176de51092ad9ce39dd95b97f5a2a5b607301d`.
- Původní certifikát vydavatele SHA-256 `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`.
- Změněna je nativní podpisová RPC součást; nativní uzel a kryptografické knihovny zůstávají shodné s 1.0.36. Nedošlo ke změně genesis ani konsenzu.

## Provedené ověření a jeho meze

- [Podepsané sestavení](android-build.json): všech 11 kroků skončilo úspěšně, ověřen původní podpis a ZIP alignment.
- [Regrese](regression-tests.json): 42 kontrol řadiče migrace, 13 kontrol historie a CS/EN/DE úzké QML rozhraní. Jeden existující test plného disku byl přeskočen. Nativní Linux i ARM64 sestavení byla skutečně slinkována.
- [Izolovaná migrace](funded-e2e-result.json): 33 kontrol na dvou testovacích uzlech s odlišným QA genesis, obnovená již dříve migrovaná peněženka, 20 vstupů ve dvou transakcích. Zdroj 4 000 testovacích CATH, chráněná jistina 3 999,89880320, poplatek 0,10119680 a nezahrnutý zbytek nula. Nešlo o skutečné uživatelské prostředky.
- [Android aktualizace](release-install-gate.json): 7/7 kontrol přesné podepsané .36 → .37 pomocí `adb install -r`, zachovaná identita aplikace, šifrovaná peněženka, heslo, adresa a kontakt. GUI bylo odemčeno. Test proběhl s prázdnou testovací peněženkou na emulátoru Android 15 se zablokovaným síťovým provozem hosta Android.
- Kořenový kontrolor vizuálně zkontroloval původní snímky obou verzí. Čísla verzí a odemčená navigace jsou viditelné; oba snímky vykazují stejné diagonální grafické artefakty emulátoru. Toto není potvrzení bezchybného vykreslení na fyzickém telefonu. Identitu snímků uvádí [manifest](android-preview-manifest.json).
- Fyzický telefon a úplný průchod stahováním uvnitř aplikace nebyly znovu testovány. [Skutečný shipping parser](shipping-feed-verification.json) přesto ověřil všech sedm aktualizačních kanálů na živém webu v CS/EN/DE, včetně zachování desktopových verzí a pozastavení Debianu 13.
- [Zveřejnění na LAJKTO](publication-receipt.json): kompletní APK staženo přes HTTPS, velikost i SHA-256 shodné; ověřené kontrolní součty a aktualizační odkazy.

Původní záznam regrese vznikl před testem Android aktualizace a historicky uvádí, že instalace ještě zbývá. Pozdější `release-install-gate.json` tento krok dokládá; původní záznam nebyl zpětně upravován. Stejně tak `published: false` v záznamu sestavení označuje stav před zveřejněním, které následně dokládá samostatný záznam publikace.

## GitHub zrcadlení

Workflow přijímá pouze přesný SHA-256 a velikost již ověřeného APK z oficiálního webu. Před vytvořením nového tagu a vydání znovu kontroluje shodu zdrojů GUI i nativního patche, všechny doklady a neměnnost větve. Nevyměňuje existující vydání, tagy ani přílohy. Zveřejňuje APK, kontrolní součty a licenci jako samostatné Android preview; společné stabilní vydání 1.0.27 nepřepisuje.
