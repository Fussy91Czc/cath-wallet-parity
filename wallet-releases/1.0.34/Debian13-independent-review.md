# Debian 13 — vlastní prověření bez čekání na Microsoft

**9. prosince 2026. Microsoftu nebyl odeslán vzorek a neexistuje číslo podání ani čekající odpověď.** Na pokyn vlastníka projektu se pokračuje vlastní kontrolou zdrojů, novým sestavením a měřením výsledného programu. Podání Microsoftu není závislostí těchto prací.

Nový soubor je přesně identifikovaný a pochází z nově sestaveného veřejného zdroje. **Defender jej při novém cíleném skenu znovu označil.** Tento nový výsledek nelze zaměnit za pouhé čekání na vyřízení původního nálezu ani za potvrzení falešného poplachu.

Dvě sestavení v oddělených nových zdrojových a sestavovacích adresářích na stejném zaznamenaném Debianu 13 dala **bitově shodný RPC**: [recept a původní doklady](debian13-rebuild/README.md), [finální dokončení](debian13-rebuild/completion.json). Shodu obou hotových souborů nezávisle přepočítal i koordinující agent: [kontrola identity](debian13-security/root-artifact-identity.json). Druhý běh po časovém limitu dokončil tři zbývající kroky bez změny zdrojů nebo překladačových voleb; nejde o dvě nezávisle připravené sestavovací stanice.

## Nový skutečný výsledek antivirové kontroly

Kontrolovaný nativní RPC má **18 569 864 bajtů**, SHA-256:

```text
ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba
```

| Kontrola | Skutečný výsledek |
| --- | --- |
| ClamAV 1.4.6, oficiální podepsané databáze; daily 28206 z 9. 12. 2026 | Celý RPC přečten, 1 soubor, 0 nálezů, bez chyby nebo varování. |
| Microsoft Defender 4.18.26100.4, signatury 1.465.15.0 | `Trojan:Linux/CoinMiner.MK!MTB`, Threat ID 2147983715, Severity ID 5. Testovací kopie odstraněna při nápravě. |
| Spuštění souboru při těchto skenech | Ne. Defender zaznamenal `DidThreatExecute=false`. |
| Změny antiviru, výjimky, obnova karantény | Žádné. |
| Podání vzorku externí službě | Žádné. |

Nový nález vznikl **9. 12. 2026 ve 14:40:19,877 SEČ**; náprava skončila ve **14:40:37,793 SEČ**. Návratový kód `0` z `MpCmdRun` zde znamená úspěšně dokončené odstranění nalezené hrozby, **nikoli čistý výsledek skenu**. Původní chybějící karanténní soubor z ranního nálezu nebyl obnoven; tento test se týká jiné, před skenem přesně zahashované kopie nového sestavení.

Defender při prvním čtení v tomto pokračování uváděl zapnutou antivirovou službu a vypnutou ochranu v reálném čase. Tato práce nastavení nezměnila. Ručně vyvolaný sken přesto nalezl a odstranil svou testovací kopii. Kontrola výjimek přes `-CheckExclusion` byla odepřena kvůli oprávnění; žádné oprávnění ani pravidlo se neobcházelo.

Doklady: [Defender](debian13-security/defender-rpc-scan.json), [ClamAV](debian13-security/clamav-rpc-scan.json), [původní výstup ClamAV](debian13-security/clamav-rpc-scan.log), [původ skeneru a jeho příprava](debian13-security/clamav-setup.json), [opakovatelný postup skenu](../../qa/linux/scan_debian13.py).

## Konkrétní nový balíček

Soukromý kandidát **CATH-Wallet-1.0.34-Debian13-amd64.deb** má **10 119 904 bajtů**, SHA-256 `524b78a39daf24594a60ec1cc35bb0dbccf72fb4bd024676c492ea24f290f45b`. Obsahuje přesně výše uvedený nový RPC a již sestavené GUI 1.0.34. Proti původnímu DEB byly nahrazeny pouze GUI a RPC; dalších 127 položek payloadu včetně oprávnění, vlastníků, odkazů a licencí zůstalo zachovaných. V řídicím souboru se změnila verze; původní soubor nemá pole `Installed-Size`.

[Doklady balení a omezeného runtime ověření](debian13-followup/README.md) obsahují také přesné inventáře a přiznané přípravné pokusy. Soukromá pomocná varianta se starším GUI již před jakýmkoliv plánovaným startem nahrazuje starý RPC novým; nejde o nezměněný veřejný balíček a nebyla použita jako důkaz plného veřejného upgradu.

Také tento celý DEB byl samostatně předán ClamAV a sken skončil bez nálezu a bez varování: [výsledek skenu balíčku](debian13-security/clamav-deb-scan.json), [původní výstup](debian13-security/clamav-deb-scan.log). Před a po skenu souhlasí jeho SHA-256. Známý nález Defenderu u jeho přesně identifikované RPC součásti tím nezaniká. Balíček není publikovaný a úplný běžný přechod původní veřejné instalace zatím není kvalifikovaný.

## Co může a nemůže rozhodnout kontrola zdrojů

Základem je nativní commit `8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03` a veřejný archiv `CATH-Native-1.2.0-source.zip` s SHA-256 `d74fa92f937cce4743b476356c5c7527027616b83f18b3e8dd5d1c681fe3680b`. Nové sestavení zachovává mainnet, PQ aktivaci 4657, staking 10000 a vypnuté laboratorní i zakladatelské přepínače. Kód ani nastavení sestavení se nemění podle výsledku antiviru za účelem obejití detekce.

Samostatná [cílená kontrola nativního kódu](Debian13-native-static-review.md) porovnává skutečné zdrojové soubory s přesným Gitem a s oficiálním Monero upstreamem. Nový ELF skutečně obsahuje CryptoNight, RandomX a funkce mineru. Tyto funkce jsou legitimní součástí tohoto otevřeného kryptoměnového projektu; samotná jejich přítomnost ale neprokazuje, která část souboru vyvolala heuristiku Defenderu.

CryptoNight se používá také při odvozování šifrovacího klíče peněženky z hesla. Krátká zátěž CPU při vytvoření nebo odemčení peněženky proto není sama o sobě důkazem těžby. Výchozí volba těžbu na pozadí sama nezapíná; explicitní těžební RPC předává požadavek vybranému důvěryhodnému daemonu. Audit současně přiznává opt-in režim light wallet, který podle svého účelu předává view key zvolenému serveru. Netvrdí tedy, že žádný klíč za žádných okolností nemůže opustit proces.

Oficiální [Monero FAQ](https://www.getmonero.org/get-started/faq/) popisuje možnost falešných antivirových nálezů souvisejících s integrovaným minerem. Jde o relevantní obecné vysvětlení, **nikoli verdikt o CATH nebo o tomto konkrétním hashi**. Ani nulový nález ClamAV sám nevyvrací nález jiného produktu.

## Dokončené omezené měření

Nový vlastní Linux RPC prošel skutečným **29,84sekundovým izolovaným během**, včetně dvou klidových pozorování po deseti sekundách. Prostředí má oddělené user, mount, PID, network, IPC a UTS namespaces, read-only základ systému, odebraná capabilities a `no_new_privs`. Nezpřístupňuje hostitelské home adresáře, peněženky, klíče, agent sockety ani internet. Existuje pouze vlastní loopback; základ tvoří ověřené rozbalené Debian balíčky, nikoli dokončená čistá instalace přes dpkg.

Skutečně prošlo:

- Odmítnutí nepřihlášeného RPC požadavku stavem **401** a následný přístup se správným Digest ověřením; náhodný login soubor má oprávnění **0400**.
- Vytvoření nové prázdné syntetické peněženky, zavření a otevření stejným náhodně vygenerovaným heslem. Adresa i SHA-256 šifrovaných klíčů zůstaly stejné; zůstatek je nula.
- Pozorování přesně jednoho `execve` pro RPC a jednoho vytvořeného vlákna. Nebyl pozorován další spouštěný program.
- Jeden bind na `127.0.0.1:18083` a tři pokusy připojit se k nepřítomnému daemonu na `127.0.0.1:18081`. Zápisy patřily vlastnímu testovacímu prostoru a zachycenému výstupu.
- V obou klidových úsecích nulový přírůstek uživatelského CPU; systémový CPU se v prvním zvýšil o jeden tick při 100 Hz, ve druhém o nulu. V zachyceném výstupu nebyl nalezen požadavek `start_mining`.

Koordinující agent nezávisle přečetl finální execution receipt `598b422a83a9d473eb094a9eb04460485ced23ff08ecf45dfea9f73a30d8349c`, ověřil jeho vazbu na observation receipt `6b1dd19667110ad4a9f60e89206b17b0a920d161d38110f78ae0b97649e4131f` a přečetl trace summary `d1ac443226f777d07a1f158dda26729434d453bc51bd7de87bc8e8665d251d6a`.

Samostatný reviewer také přímo přečetl původní soukromé trace a ověřil všechny jejich hashové vazby: [nezávislá revize běhu](Debian13-independent-runtime-review.md). Ta potvrzuje uvedená pozorování i jejich omezený rozsah.

Toto pozorování **nevyvrací nález Defenderu** ani nevylučuje odložené či jiné nevyzkoušené cesty. Limity jsou na proces/UID, nikoli agregované cgroup kvóty; controller a payload mají stejný mapovaný UID, takže záznam není odolný proti úmyslnému přepsání skutečně nepřátelským procesem. Po dokončení scénáře cleanup po pěti sekundách ukončil tracer signálem SIGKILL; běžné ukončení přes GUI tím není ověřeno. Soukromé syrové trace obsahují syntetické přihlašovací údaje, proto jsou veřejné pouze jejich hashe a popis skutečných pozorování.

GUI 1.0.34 bylo na Debianu 13 ověřeno pouze příkazem `--version`. **Plný normální přechod veřejné .31 na .34 přes GUI, updater a instalátor zatím není kvalifikovaný.** Nebyly použity skutečné uživatelské prostředky. Windows Defender ani karanténa se během Linux analýzy neměnily.

Původní veřejné balíčky se nepřepisují. Běžící Android a ostatní již vydané Linux kanály nejsou závislé na tomto Debian 13 prověření. Veřejný Debian 13 kanál se samotným novým sestavením ani skenem automaticky nezapíná.
