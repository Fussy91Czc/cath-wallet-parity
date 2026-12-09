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
| Android ARM64 | **1.0.32 v aktualizátoru; samostatné preview 1.0.33** | Přesný podepsaný `adb install-r` z veřejné .32, zachování klíčů/adresy/kontaktu a vizuálně ověřené odemčení | Celý in-app download/installer, dodatečný RPC probe (HTTP 401) a fyzické telefony; celý původní harness skončil exit 1 |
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
kvůli aktualizaci neodinstalovávej ani nemaž její data. Podepsaný kandidát 1.0.33 prošel výše vymezeným ověřením aktualizace;
[preview 1.0.33 je zveřejněné na GitHubu](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-android-v1.0.33-preview) pro samostatnou volbu a instalaci přes existující aplikaci. Běžný aktualizátor zatím nabízí 1.0.32; nový APK odkaz nebyl přidán do jeho HTML feedu.
[Podrobný Android report včetně neúspěšné dodatečné automatické kontroly](Android-upgrade-verification.md).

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

- [Zveřejnění přesného Android APK a zachování původního feedu](Android-publication.json)

- [Linux upgrade](Linux-upgrade-verification.md)
- [Android: podepsaná aktualizace a meze ověření](Android-upgrade-verification.md)
- [Windows upgrade a přesné hranice testů](Windows-upgrade-verification.md)
- [Původní aktualizační parser a pozastavení celého Debian13 kanálu](Update-channel-verification.md)
- [Strojově čitelný Windows záznam](Windows-upgrade-evidence.json)
- [Strojově čitelný záznam kanálů](Update-channel-evidence.json)
- [Debian13 statický bezpečnostní audit](Debian13-security-hold.md)
- [Debian13: stav podání Microsoftu](Debian13-submission-status.md)
