# CATH Wallet 1.0.33 — stav vydání a aktualizací

Stav ověřený 9. prosince 2026. Tento dokument rozlišuje zveřejněné balíčky,
ověřené kroky aktualizace a zbývající podmínky vydání.

## Platformy

| Platforma | Veřejná nabídka | Co je ověřené | Co zbývá |
| --- | --- | --- | --- |
| Ubuntu 22.04 | **1.0.33** | Skutečný aktualizátor 1.0.31, správný DEB, instalace přes `dpkg`, zachování testovací peněženky, otevření GUI | Zde uvedené testy nepokrývají každý historický spouštěč |
| Debian 11 Legacy | **1.0.33** | Skutečný aktualizátor 1.0.31, správný archiv, zachování testovací peněženky a GUI | Další jiné distribuce nejsou tímto testem kvalifikované |
| Linux AppImage | **1.0.33** | Skutečný aktualizátor 1.0.31, správný AppImage, zachování dat a GUI v extract-and-run | FUSE mounting nebyl ověřen |
| Windows x64 | **1.0.31 preview** | Kandidát .33: přesné balíčky, offline zachování klíčového souboru/adresy/kontaktu, vestavěný GUI layout test | Běžné odemčení po aktualizaci a celý aktualizátor/nahrazení/restart v odděleném Windows profilu nebo runneru |
| Android ARM64 | **1.0.33 preview v aktualizátoru i na GitHubu** | Skutečná .32: tlačítko kontroly, DownloadManager, původní podpis, systémový instalátor, zachování testovacích dat a vizuální odemčení .33; řízené HTTPS s obsluhou | Fyzické telefony a čisté vykreslení, runtime přechod .27 → .33; původní oddělený install-r harness nadále exit 1 / RPC HTTP 401 |
| Debian 13 | **Kanál pozastaven** | Statická shoda prověřovaného RPC v archivech .27/.31/.33 a přesný rozsah nálezu Defenderu | Bezpečnostní rozhodnutí k analyzovanému souboru, potom izolovaný upgrade a GUI |
| macOS / iOS | Bez vydaného balíčku | Tato sada je nekvalifikuje | Platformní sestavení, podpisy a instalační/upgrade testy |

Linuxové balíčky jsou v [jediném repozitáři CATH](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.33).
Označení GitHub prerelease zachovává společný stabilní tag `cath-wallet-v1.0.27`;
není to společné vydání 1.0.33 pro všechny platformy.

## Aktualizace ze staré peněženky

Na počítači otevři **Nastavení → Zkontrolovat aktualizace**. Ověřená aplikace
1.0.31 zvolí správný Linux balíček 1.0.33 a předá odkaz operačnímu systému.
Instalaci DEB nebo výměnu přenosné aplikace dokončíš ručně. Zachovej existující
data peněženky a zálohu.

Zdrojový parser je shodný i ve zkontrolovaném zdroji 1.0.27. To však neprokazuje,
který program spouští každá starší nabídka systému. Starší Ubuntu může nabídnout
AppImage; pro nainstalovaný Ubuntu DEB použij výslovný odkaz na oficiální stránce.

Android má vlastní kontrolu podpisu a systémové potvrzení instalace. Peněženku
kvůli aktualizaci neodinstalovávej ani nemaž její data. Běžný aktualizátor nyní nabízí **1.0.33 preview**; živý HTML feed byl ověřen v CS/EN/DE.
Přesná veřejná .32 v novém, obsluhovaném testu přes řízené HTTPS stáhla a ověřila
podepsanou .33, otevřela normální systémový instalátor a po potvrzení aktualizace
zachovala UID, první instalaci, šifrované klíče, adresu, kontakt i odemčení původním heslem.
Samotný upgrade na .33 provedl systémový instalátor, nikoli `adb install-r`.
[Průchod, snímky obrazovek a přesné meze](Android-direct-update-verification.md).
[Nasazení a výsledek skutečného parseru pro CS/EN/DE](Android-feed-promotion.json)
uchovává i první automatický rollback po doručení staré stránky z cache; následné atomické
nasazení s čerstvým časem změny souboru prošlo ve všech třech jazycích.

Původní samostatný [ADB report](Android-upgrade-verification.md) a `android-runtime-qa.json`
zůstávají nezměněné: celý původní harness skončil exit 1 kvůli dodatečnému RPC probe HTTP 401.
Nový controller skončil 0, ale výsledek je výslovně s obsluhou a známými zásahy do QA helperů.
Veřejná síť byla při runtime testu blokovaná; správné neověřené zůstatky nejsou důkazem živé synchronizace.

U stabilní **1.0.27** byl staticky ověřen přesný veřejný APK, stejný balíček a vydavatelský podpis
a vzestup kódu verze 127 → 132 → 133. **Runtime aktualizace .27 → .33 se neprováděla.**
[Statický doklad](android-127-static-compatibility.json). Fyzické telefony, čisté vykreslení
bez SwiftShader artefaktů a každý historický/OEM instalační postup zůstávají mimo tento test.

U Debianu 13 starý aktualizátor nyní nenajde žádný balíček a může zobrazit
„Vydání se nepodařilo ověřit“. Konkrétní důvod vysvětluje
[bezpečnostní audit](Debian13-security-hold.md). Samotný návrat na .27 či .31
neřeší prověřovanou shodu RPC. Archivy zůstaly neměnné; nejsou doporučením
k nynější instalaci.

Podklad pro Microsoft je připravený včetně ověřeného veřejného balíčku .31.
Přihlášení do portálu nebylo dokončeno, takže podání **zatím není odeslané**
a není k dispozici identifikátor ani verdikt. [Stav podání a připravený text](Debian13-submission-status.md).

## Zdrojový kód a platby

[Úplné zdroje GUI 1.0.33 a jejich ověření](source/) obsahují společný přesný
snapshot 615 souborů Linux/Android, manifest a návod k sestavení. Čerstvé
sestavení GUI a sedm vybraných testovacích sad prošly. Jde o sestavitelnost
zdrojového snapshotu, nikoli důkaz deterministického zopakování starých binárek.

[Samostatný platební QA prototyp](../../qa/payment-routing/) má controllerem
vázané potvrzení, kontrolu stáří a změn náhledu, celočíselných částek a součtů.
Prošlo 56 C++ kontrol a 12 Qt Quick případů včetně inicializace a úklidu.
Prototyp není zapojen do vydané aplikace. Skutečné ověření párování příjemce,
výběr vstupů, podpis, odeslání a obnova částečné platby zůstávají podmínkami
[produkční integrace](../../qa/payment-routing/INTEGRATION-CONTRACT.md).
Společná produkční platba ani soukromá PQ migrace nejsou touto prací aktivované.

## Podklady

- [Zveřejnění přesného Android APK a stav přepnutí feedu](Android-publication.json)
- [Živý Android feed a parser CS/EN/DE](Android-feed-promotion.json)
- [Android: skutečná in-app aktualizace přes systémový instalátor](Android-direct-update-verification.md)
- [Android: strojově čitelný přímý test](android-direct-update-qa.json)
- [Android .27: pouze statická kompatibilita](android-127-static-compatibility.json)

- [Linux upgrade](Linux-upgrade-verification.md)
- [Android: podepsaná aktualizace a meze ověření](Android-upgrade-verification.md)
- [Windows upgrade a přesné hranice testů](Windows-upgrade-verification.md)
- [Původní aktualizační parser a pozastavení celého Debian13 kanálu](Update-channel-verification.md)
- [Strojově čitelný Windows záznam](Windows-upgrade-evidence.json)
- [Strojově čitelný záznam kanálů](Update-channel-evidence.json)
- [Debian13 statický bezpečnostní audit](Debian13-security-hold.md)
- [Debian13: stav podání Microsoftu](Debian13-submission-status.md)
