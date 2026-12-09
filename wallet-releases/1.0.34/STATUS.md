# CATH Wallet 1.0.34 — stav vydání k 9. 12. 2026

**Android i tři podporované Linux varianty jsou vydané a oficiální aktualizační kanál je nabízí.** Převod zbývajících skutečných prostředků nadále vyžaduje samostatné schválení každé dávky v peněžence.

| Platforma | Aktuální výsledek |
| --- | --- |
| Android ARM64 | Podepsaná **1.0.34**, stejný vydavatelský certifikát jako .33; ověřený přechod přes systémový instalátor na emulátoru. |
| Ubuntu 22.04 amd64 | **1.0.34 DEB vydáno**, ověřená aktualizace veřejné .33 a otevření stejné prázdné testovací peněženky. |
| Debian 11 Legacy x86_64 | **1.0.34 TAR.GZ vydáno**, ověřená výměna programu z .33 se zachováním testovacích dat. |
| Linux AppImage x86_64 | **1.0.34 vydáno**, ověřený přechod z .33 rozbalením a spuštěním; FUSE nebylo testované. |
| Windows x64 | Veřejný kanál **1.0.31**. Nový kandidát **1.0.34** je sestavený; úplné běžné runtime ověření zůstává nedokončené. |
| Debian 13 | Kandidát **1.0.34** je sestavený; dva nové native buildy jsou bitově shodné a omezený offline RPC test prošel. Nový nález Defenderu trvá; balíček není vydaný a plný GUI upgrade není kvalifikovaný. Na neodeslané podání Microsoftu se nečeká. |

## Stažení

- [Android APK 1.0.34](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.34.apk) · [Android GitHub preview](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-android-v1.0.34-preview)
- [Ubuntu 22.04 DEB 1.0.34](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb)
- [Debian 11 Legacy TAR.GZ 1.0.34](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz)
- [Linux AppImage 1.0.34](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage)
- [SHA-256 Linux balíčků](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt) · [Linux GitHub preview](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.34)

## Opravené chování migrace

Po potvrzení všech dříve odeslaných transakcí lze zvolit **Pokračovat další dávkou**, také po ukončeném nebo pozastaveném běhu. Aplikace znovu ověří potvrzení, připraví nový náhled a vyžádá samostatné schválení právě jedné další transakce. Staré převody se tím znovu neodesílají. Příprava, čtení potvrzení a zrušení náhledu nic nepřevádějí.

Původní záznamy v1 se při otevření a přípravě nepřepisují. Teprve schválení nové dávky atomicky přidá záznam v2 se zachovanou historií a původními limity. **Starší aplikace nové záznamy v2 neumějí číst; po takovém schválení není návrat na starší aplikaci podporovaný.** Návrat webové stránky nevrací historii peněženky.

## Linux: sestavení a skutečné aktualizace

Oba Linux profily byly sestavené z veřejného commitu **0216ee347155699b2cfe88f0766c66857ae84d78**. Všech **615 zdrojových souborů GUI** odpovídá použitému manifestu a implementaci Androidu .34. Prošly cílené regresní sady i test skutečného řídicího kódu se syntetickými RPC odpověďmi. Finální GUI nemá RPATH/RUNPATH ke knihovnám sestavovacího stroje.

Nezávislá kontrola skutečně vytvořených archivů porovnala soubory, oprávnění, vlastníky a odkazy. Původní nativní RPC, knihovny, prostředky a licence zůstaly zachované. Kromě GUI se mění verze DEB, kořenový název přenosného archivu a vnitřní digest AppImage. Opravený digest potvrdila také nezměněná upstream C implementace; původní neúspěšná kontrola zůstává v dokladech.

Ve všech třech kanálech skutečná veřejná **1.0.33** nabídla správnou **1.0.34**. Řízený test zachytil URL předanou prohlížeči, stáhl celý soubor přes izolované HTTPS a nainstaloval nebo nahradil právě tento balíček. Zachovaly se bajty šifrovaných klíčů i jejich inode, adresa, kontakt a původní heslo. Peněženka se poté otevřela běžným rozhraním .34. Původní snímky nabídky a odemčeného přehledu nezávisle prohlédli kontrolní agent i root.

Testy používají **nové prázdné syntetické peněženky**, izolovanou síť a testovací obsluhu hranice prohlížeče. Nejde o ověření skutečného převodu prostředků, fyzického počítače, všech historických instalací nebo AppImage FUSE. Přípravné chyby testovacích souřadnic a testovací CA zůstávají přiznané; kvalifikaci tvoří konečné úspěšné běhy nad přesnými vydanými soubory.

## Zveřejnění a aktualizační kanál

Celé soubory z oficiálních veřejných HTTPS adres byly znovu stažené a jejich velikosti i SHA-256 souhlasí. GitHub workflow **48309735998** úspěšně zveřejnil Linux prerelease s přesnými pěti položkami: tři balíčky, kontrolní součty a licenci. Publikační commit je **7a4c9f7b2775a7f95b0c570c4ab6b12ffdf1cd33**. Nezávislá kontrola potvrdila Git tag, všechny asset digests a zachování společného stabilního vydání **1.0.27**.

Na /www/cath/mainnet/index.php přibyl pouze nový Linux blok v CS/EN/DE; obsah mimo něj je bajtově zachovaný. Stránka prošla PHP lintem, má ověřenou zálohu a plán podmíněného návratu. Atomická výměna zachovala vlastníka a oprávnění. Chráněné soubory FussAI zůstaly beze změny.

Nezměněný parser používaný veřejnou starší peněženkou prošel **21 kontrolami nad živým webem**: v CS, EN i DE vybírá Android .34, Windows .31 a všechny tři Linux kanály .34; Debian 13 a nepodporované kanály nevybírají žádný balíček.

## Doklady

- [Linux poznámky k vydání](../../Linux-1.0.34-Release-Notes.md) · [Přesný kvalifikační manifest](linux-preview-manifest.json)
- [Původní build](linux-build/build-receipt.json), [finální relink](linux-build/finalized-build.json) a [inventář zdrojů](linux-build/source-manifest.json)
- [Kontrola skutečných archivů a AppImage oprava](linux-packages-digestfix/README.md)
- [Skutečné přechody .33 → .34, původní snímky a přiznané přípravné pokusy](linux-upgrade-qa/README.md)
- [Zveřejnění souborů na webu](Linux-assets-publication.json) · [GitHub publication receipt](Linux-publication.json) · [Nezávislé ověření GitHubu](Linux-publication-review.json)
- [Úspěšný GitHub workflow](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48309735998) · [Doklad workflow](Linux-workflow-publication.json)
- [Nasazení stránky](Linux-feed-promotion.json) · [Plán podmíněného návratu](Linux-feed-rollback-plan.json) · [Původní živé odpovědi a parser](Linux-feed-verification/)
- [Android podepsaný build](android-build.json), [regrese](regression-tests.json), [přímá aktualizace a snímky](Android-direct-update-verification.md), [zveřejnění](Android-publication.json) a [původní přepnutí Android kanálu](Android-feed-promotion.json)

## Zbývající práce

**Windows:** [Kandidát 1.0.34](Windows-candidate-status.md) prošel sestavením, osmi cílenými sadami a porovnáním skutečného ZIP. Úplný běžný přechod z veřejné .31 zůstává nedokončený kvůli dříve zaznamenanému reputačnímu upozornění SmartScreen při spuštění nepodepsané .31. V kontrolovaných Windows certifikátových úložištích nebyl nalezen použitelný certifikát pro podepisování kódu. Ochrana nebyla potlačená a kandidát nebyl vydaný.

**Debian 13:** [Vlastní prověření bez čekání na Microsoft](Debian13-independent-review.md) doložilo dvě bitově shodná nová native sestavení, cílený source/ELF audit a 29,84sekundový izolovaný běh. Prázdná syntetická peněženka se znovu otevřela stejným heslem se stejnou adresou a šifrovanými klíči; byly zaznamenané procesy, zápisy a pouze loopback spojení. RPC i výsledný DEB prošly ClamAV bez nálezu, avšak Defender nový RPC znovu označil a svou testovací kopii odstranil. Nový nález je svázaný s přesným SHA-256. Balíček se nezveřejnil; úplný běžný GUI upgrade ani bezpečnostní vyřešení nálezu nejsou hotové. Microsoftu se nic neodeslalo a žádná jeho odpověď nečeká na vyřízení. [Původní záznam](../1.0.33/Debian13-security-hold.md) a [doklady původu](Debian13-provenance-followup.md) zůstávají zachované.

**Funkce a skutečné prostředky:** Soukromá PQ migrace a společná platba z běžného a PQ zůstatku nejsou součástí dokončené opravy. Uživatelské klíče, hesla, adresy a skutečné prostředky nebyly těmito testy otevřené ani převedené. Stav skutečné migrace potvrdí až samostatně schválené dávky a síťová potvrzení v uživatelově peněžence.
