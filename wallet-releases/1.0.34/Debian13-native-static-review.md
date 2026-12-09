# Debian 13 — cílená statická bezpečnostní revize native RPC

Datum: 9. 12. 2026. Poslední nezávislá kontrola zdrojů a nového ELF v tomto dokladu: 13:44:52 UTC.

## Závěr a další krok

**Nález Defenderu zůstává reprodukovaný a nevyřešený.** Nová sestava z přesně určených zdrojů byla znovu označena jako `Trojan:Linux/CoinMiner.MK!MTB`. Statická revize doložila skutečný, převážně byte-identický upstream těžební a kryptografický obsah a jeho zamýšlené použití. Nedoložila, že právě tento obsah vyvolal detekci, ani nevyloučila všechny možné škodlivé či chybné cesty programu. Nelze vydat verdikt „false positive“, „bez malwaru“ nebo „schváleno Defenderem“.

V cíleně prohlédnutých cestách nebyl nalezen konkrétní důkaz skryté instalace mineru, boot persistence, sběru cizích přihlašovacích údajů ani svévolného odesílání seedů na pevně vložený cíl. Tento negativní výsledek má omezený rozsah popsaný níže. Záměrné citlivé funkce programu skutečně existují: autorizované RPC umí vrátit klíče, podepisovat a převádět prostředky; samostatný light-wallet režim umí poslat privátní view key vybranému serveru.

**Přiměřený další výzkumný krok je omezená offline dynamická analýza nového vlastního Linux buildu v izolovaném prostředí.** Jejím účelem je pozorovat chování podezřelého artefaktu, nikoli obejít antivirus nebo prohlásit vydání za bezpečné. Použije pouze nový pinned soubor, neobnovuje karanténní kopii, nemění ochrany a neposkytuje programu skutečné peněženky, hostitelská data ani přístup k síti mimo vlastní loopback. Výsledky takového běhu nejsou součástí tohoto statického dokladu. Veřejné vydání ani převod prostředků tento dokument neschvaluje.

## Přesný rozsah a identita

| Předmět | Identita / rozsah |
| --- | --- |
| Native commit | `8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03` |
| Native Git tree | `132f2f49a5b7c2256827cba7ca98519b46fa48c9` |
| Skutečně přečtené tracked soubory | 2 665 souborů, 59 881 964 bajtů |
| Shoda working files s Git tree | Nezávisle přepočten Git blob hash každého skutečného souboru: 0 rozdílů; pracovní strom čistý |
| Nový RPC | 18 569 864 bajtů, SHA-256 `ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba` |
| Statické binární operace | SHA-256 a `readelf -W -s -C`, `readelf -W -d`; žádné spuštění ELF, loaderu ani `ldd` |
| Starý archivní RPC | SHA-256 `aefc744cd0074da9520dcf3fbb09bac5d97eb66b9c921d2a4240b17c28d48476`; v tomto auditu nebyl spuštěn |

Zdrojové cesty a čísla řádků níže patří tomuto native commitu. [Číslované výřezy](Debian13-native-static-review/source-excerpts.json), [inventář a 31 jednotlivých SHA-256 pinů](Debian13-native-static-review/source-inventory.json) a [nezávislý statický ELF doklad](Debian13-native-static-review/fresh-rpc-elf.json) umožňují závěry zpětně zkontrolovat. Veřejný native ZIP a jeho odchylku v rozsahu proti checkoutu popisuje [dřívější provenance follow-up](Debian13-provenance-followup.md); zdrojové soubory ZIPu byly dříve porovnány s checkoutem. Toto není nový úplný audit všech kryptografických a konsenzuálních změn CATH.

Samostatný [rebuild workstream](debian13-rebuild/README.md) následně doložil dva oddělené source/build adresáře se shodným výsledným SHA-256 uvedeným výše. Jde o opakovatelnost na témže zaznamenaném hostu. Tento statický audit nezávisle přepočetl a prohlédl první z těchto ELF; druhý build sám neprováděl.

## Co přesně hlásí scannery

Zkontrolovány byly uložené receipty samostatného scan workstreamu; tyto scany neprováděl autor statické revize.

| Kontrola nového přesného RPC | Pozorování |
| --- | --- |
| [Microsoft Defender](debian13-security/defender-rpc-scan.json) | Signature `1.465.15.0`, nález `Trojan:Linux/CoinMiner.MK!MTB`, Threat ID `2147983715`, severity ID 5. Detekce 13:40:19.877 UTC, následná úspěšná remediace 13:40:37.793 UTC; scan kopie zmizela. |
| Význam exit kódu Defenderu | Exit 0 znamenal úspěšně dokončenou remediaci nalezené hrozby, **nikoli scan bez nálezu**. `DidThreatExecute=false`. |
| Stav ochrany při novém scanu | Antivirus a služba zapnuté; real-time ochrana byla při prvním i posledním čtení vypnutá. Workstream ji neměnil. Řádný on-demand scan přesto soubor zachytil. Kontrola výjimek skončila `AccessDenied`; nebyla obcházena. |
| [ClamAV](debian13-security/clamav-rpc-scan.json) | ClamAV 1.4.6, daily databáze 28206 ze dne 9. 12. 2026, ověřené podpisy databází; u stejných bajtů bez nálezu. Tento výsledek nevyvrací nález jiného enginu. |

Historická karanténní kopie není dostupná a nebyla obnovena. Její přímou byte-identitu se starým archivním RPC nelze zpětně dokázat. Nová detekce už má explicitně přiřazený přesný SHA-256 a zachovaný doklad.

[Microsoft popisuje příponu začínající `!` jako interní indikátor](https://learn.microsoft.com/en-us/defender-xdr/malware-naming). Samotné `!MTB` proto zde není interpretováno jako důkaz konkrétního detekčního mechanismu či spuštění programu. [Oficiální Monero FAQ](https://www.getmonero.org/get-started/faq/index.html) popisuje falešné alarmy související s integrovaným minerem. To je relevantní obecný kontext, nikoli verdikt o CATH nebo důvod zavádět AV výjimku.

## Role označeného programu a skutečný mining obsah

`src/wallet/CMakeLists.txt:70–109` sestavuje `wallet_rpc_server.cpp` do výstupu `cath-wallet-rpc-regtest`. Jde o server peněženky, který spravuje klíče a poskytuje JSON-RPC. Název `regtest` sám neurčuje bezpečnost nebo síťový profil; fresh build workstream používá explicitně zaznamenaný mainnet/PQ release profil.

PoW obsah je skutečný. `src/crypto/CMakeLists.txt:29–75` zahrnuje CryptoNight, RandomX a JIT podpůrný kód; `src/cryptonote_basic/CMakeLists.txt:47–56` zahrnuje `miner.cpp`. Nezávislý `readelf` nového přesného RPC nalezl přímo funkce `cn_slow_hash`, `rx_slow_hash`, `wallet2::search_for_rpc_payment`, `cryptonote::miner::worker_thread`, `background_worker_thread` a `start`. Nejde pouze o domněnku z názvů závislostí. Přítomnost symbolu ovšem nedokazuje jeho automatické volání ani příčinu AV detekce.

Přečtené hlavní cesty:

| Cesta | Zjištěné chování |
| --- | --- |
| `wallet_rpc_server.cpp:3774–3812` | `start_mining` odmítá restricted režim, vyžaduje otevřenou peněženku a trusted daemon, omezuje počet vláken a pošle `/start_mining` vybranému daemonu s vlastní adresou peněženky. |
| `wallet_rpc_server.cpp:395,424–479` | Inicializace kontroluje uložené nastavení background mining. `No` se vrátí, `Maybe` pouze nabídne opt-in a vrátí se. Při `Yes` a trusted daemonu může požádat daemon o background mining jedním vláknem. |
| `wallet2.cpp:1238,5175,5367–5368` | Výchozí a fallback hodnota background mining je `BackgroundMiningMaybe`. Tato výchozí větev sama mining nespustí. |
| `miner.cpp:323–338` | Daemon autostart mining nastaví při explicitním `--start-mining` s platnou adresou. Možnost background tuning sama o sobě neznamená zapnutou těžbu. |
| `wallet_rpc_payments.cpp:105–205` | Upstream knihovna obsahuje hledání nonce pro placené RPC a používá RandomX/CryptoNight. V tracked `src` byl nalezen jediný přímý volající této metody v `simplewallet.cpp:9457`, žádný v `wallet_rpc_server.cpp`. Není to úplný důkaz nepřímé nedosažitelnosti strojem vygenerovaného kódu. |
| `crypto/chacha.h:73–79`; `wallet2.cpp:4739,4975,5022` a další | CryptoNight se používá také při odvození šifrovacího klíče z hesla peněženky. Krátká CPU zátěž při vytvoření, otevření nebo odemčení sama není důkaz mining aktivity. |

Checkout obsahuje také oddělený Qt Stratum miner v `src/wallet_gui/miner`. Nebylo by pravdivé tvrdit, že zdroje žádný miner neobsahují. U kontrolovaného RPC ELF nejsou v `NEEDED` knihovny Qt a zvolený symbolový výpis neobsahuje `QApplication`, `QProcess` ani `Stratum`; GUI miner není sestavovaným RPC targetem.

## Nezávislé srovnání s oficiálním upstreamem

`src/version.cpp.in` uvádí 0.18.5.1. Oficiální tag [Monero v0.18.5.1](https://github.com/monero-project/monero/releases/tag/v0.18.5.1) byl nezávisle rozlišen přes GitHub API na tag objekt `fe7ebfe689234a885ab2f478b0303ce930810e3b` a commit `4f92268d7c16741cfb41e5bbe2aa46cc260a9ea5`. GitHub uvádí podpis tagu jako ověřený; samostatná lokální GPG validace provedena nebyla.

Porovnáno bylo všech 1 377 upstream souborů mimo obsah submodulů: 1 195 souhlasí obsahem i módem, 66 má identický obsah a změněný executable bit, 88 se obsahem liší a 28 v native checkoutu chybí. Vedle toho jsou přidané CATH soubory. **Ne všech 88 rozdílů a všechny nové CATH algoritmy byly v tomto cíleném auditu ručně semanticky přezkoumány.** [Úplný srovnávací inventář](Debian13-native-static-review/upstream-comparison.json) uchovává blob piny, chybějící soubory i rozdíly.

Pro předmět alertu byly ověřeny tyto konkrétní shody:

| Oblast | Výsledek porovnání |
| --- | --- |
| `src/crypto` | Obsah všech odpovídajících souborů identický; 11 změn je pouze odebraný executable bit u helper zdrojů. V této oblasti nebyly přidány nové soubory. |
| `src/daemonizer` | Celý Git subtree identický s oficiálním Monero commitem. |
| `spawn.cpp`, `notify.cpp`, `updates.cpp`, `miner.cpp`, `wallet_rpc_payments.cpp` | Obsah identický s oficiálním upstreamem. |
| `src/common` | Jediný obsahový rozdíl je `dns_utils.cpp`: odstranění automatického Monero DNSSEC probe a automatického přepnutí na vložené veřejné resolvery. Explicitní `DNS_PUBLIC` zůstává. |
| `contrib/epee` | Jediný obsahový rozdíl je doplnění `<cstddef>` a `<cstdint>` do `fnv1.h`. |
| RandomX | 149/151 souborů přesně shodných s upstream submodule commitem `6c4340ba4561aec9a3611c1aedf9931239777fb3`; dva rozdíly vypínají AArch64 JIT pouze pro Android, nikoli Debian x86-64. |
| RapidJSON | Všech 299 souborů obsahově shodných s `129d19ba7f496df5e33658527a7158c79b99c21c`; dva mode-only rozdíly. |
| SUPERCOP | Všech 149 souborů přesně shodných s `633500ad8c8759995049ccd022107d1fa8a1bbc9`. |
| Trezor common | 290 přítomných souborů obsahově shodných s `bff7fdfe436c727982cc553bdfb29a9021b423b0`; devět mode-only rozdílů, chybí upstream `defs/coins`. Fresh RPC build má Trezor vypnutý. |

[Čtyři malé obsahové diffy](Debian13-native-static-review/upstream-small-diffs.json) jsou uchovány samostatně. Identita s upstreamem snižuje konkrétní nejistotu o vloženém alternativním mineru v těchto souborech. Nevylučuje upstream chyby, kompromitovaný nástrojový řetězec nebo škodlivé chování jiných změněných cest.

## RPC oprávnění, klíče a odchozí provoz

Tuto část nezávisle přečetl také paralelní wallet-RPC reviewer na commitu `8a1c278`; jeho konkrétní rozsahy jsou v [peer review](Debian13-native-static-review/rpc-peer-review.json).

Obecný upstream helper `rpc_args.cpp:92–101,148–196` nastavuje výchozí bind na `127.0.0.1`, alternativně `::1` s IPv6 výchozím vypnutím; externí bind vyžaduje explicitní potvrzení. CORS je výchozí prázdný. `wallet_rpc_server.cpp:141,307–389,414–420` má autentizaci výchozí zapnutou; bez dodaného loginu generuje 16 náhodných bajtů hesla a privátní login soubor. Vypnutí autentizace je explicitní volba. `common/util.cpp:215–270` na Linuxu používá owner-only soubor, exkluzivní vytvoření a kontrolu inode/device. Autentizovaný klient přitom zůstává plně důvěryhodnou hranicí.

**Konkrétní CATH entrypoint má přísnější podmínku při startu.** `wallet_rpc_server.cpp:5399–5415` vyžaduje daemon přesně ve tvaru `127.0.0.1:<číslice portu>` bez `http://`, explicitní `wallet-dir`, nepoužití `wallet-file`/`generate-from-json`, mainnet, prázdný proxy, RPC bind `127.0.0.1` a vypnuté IPv6. Obecné `confirm-external-bind` tedy v tomto programu nepovolí externí startup bind. [Přímý číslovaný výřez a následné set-daemon cesty](Debian13-native-static-review/entry-guard.json) byly doplněny po přípravném dynamickém pokusu, který nesprávný URL tvar správně odmítl před vytvořením peněženky. Původní popis samotného obecného helperu tuto další CATH restrikci nevystihoval.

`query_key` (`wallet_rpc_server.cpp:2562–2630`) může oprávněnému volajícímu vrátit mnemonic, view key či spend key. Převody, export outputs/key images, `on_sign`, otevření/vytvoření peněženky a změna daemonu mají prohlédnuté restricted kontroly. Jména peněženek při create/open odmítají oddělovače cest. Režim restricted nelze popsat jako zákaz všech podpisových operací: `get_spend_proof:3068–3090` a `get_reserve_proof:3118–3145` vlastní restricted guard nemají.

`wallet2.cpp:398–433,1384–1432` používá zvolený daemon a výchozí localhost; `on_set_daemon:4983–5057` umožňuje autorizovanou změnu cíle i explicitní uvolnění TLS kontrol. `wallet2.cpp:7741–7760` odesílá transakci vybranému daemonu. Při uživatelském zadání adresy lze očekávat také DNS/OpenAlias rozlišení. Kontrola loopback z `main()` se v `on_set_daemon` ani v `wallet2::set_daemon` znovu neprovádí. Oprávněný unrestricted RPC klient proto může po startu zvolit jiný cíl; startup guard není trvalá záruka loopback-only odchozího provozu. Nejde o důkaz, že program nemůže odchozí provoz nikdy provést.

Výslovná privacy výjimka: light-wallet režim je výchozí vypnutý (`wallet2.cpp:1251`), ale jeho login/import posílá privátní view key zvolenému serveru (`10717–10728`, `10746–10753`). Setter je používán odděleným wallet API, nikoli přímo prohlédnutým RPC serverem. To odpovídá záměrné funkci a není samo důkazem skryté exfiltrace; současně vylučuje obecné tvrzení „žádný klíč nikdy neopustí wallet2“.

## Spouštění procesů, persistence, aktualizace a vložená data

`common/notify.cpp:48–81` a `common/spawn.cpp:52–113` představují záměrné spouštění operátorem zadaného programu. POSIX větev používá `fork`/`execve`, nesestavuje implicitní shell command. `wallet2.cpp:279,498–499` zapíná `tx-notify` jen explicitní volbou; jeho výchozí hodnota je prázdná. To je privilegovaná konfigurace, nikoli bezpečná funkce pro nedůvěryhodný vstup.

`posix_daemonizer.inl:42–49,85–104` provádí detach pouze podle `--detach`, s volitelným PID souborem. Samo neinstaluje boot službu. Cílené hledání v runtime zdrojích a epee nenalezlo cesty instalace cron/systemd/autostart/SSH persistence, `LD_PRELOAD` ani sběr browser credential souborů. [Výsledky hledání](Debian13-native-static-review/targeted-searches.json) mají explicitní rozsah; chybějící textový match nevylučuje jinou implementaci. `contrib/lajkto/runtime_supervisor.py` je samostatný deployment helper pro explicitní spouštění daemonu, není součástí RPC targetu ani jeho automatickou startup cestou.

Zachovaný upstream daemon updater má default `notify` (`cryptonote_core.cpp:174–178,717–729`), používá Monero update DNS/domény (`common/updates.cpp:48–58,103–119`) a při explicitním download režimu kontroluje SHA-256 staženého souboru. Na konci `cryptonote_core.cpp:1793–1797` automatické provedení update není implementováno. Toto jsou daemon/core cesty, nikoli nový CATH GUI updater. Jejich upstream původ nevytváří závěr, že jde o správný aktualizační kanál CATH. CATH `lkct_update_notice.cpp:18–21,54–74,77–101` ověřuje Ed25519 oznámení z lokálního pinovaného veřejného klíče, přijímá omezené údaje o protokolu a loguje upozornění; nestahuje ani nespouští program.

Dílčí zděděný validační nedostatek: `common/updates.cpp:74–82` odmítá hash pole pouze při současně nesprávné délce a nealfanumerickém znaku. Není to přísná kontrola 64 hex znaků. Pozdější download cesta porovnává skutečný SHA-256 s očekávaným řetězcem (`cryptonote_core.cpp:1737–1748`), takže tento samotný nedostatek neprokazuje obejití kontroly stažených bajtů. Je to konkrétní kandidát pro oddělenou údržbu updateru, nikoli vysvětlení nálezu CoinMiner; při této revizi nebyl měněn.

Inventář všech tracked souborů nenalezl ELF/PE/Unix archive magic ani symlinky. 189 souborů s nulovým bajtem v prvních 8 KiB tvoří dokumentaci, obrázky, encoding fixtures, blockchain checkpoints a testovací data, plus bzip2 zdrojový archiv ccache. Není to úplný detektor vloženého nebo zakódovaného kódu. `ccache-3.3.4.tar.bz2` má přesný SHA-256 předepsaný upstream `native_ccache.mk`; zkontrolovaných 112 členů neobsahuje traversal, linky ani speciální soubory. Další `contrib/depends/work` obsah je zdrojový ccache build materiál; fresh build má ccache vypnutý. Z inventáře nelze udělat závěr, že všechny parsery těchto dat byly auditovány.

## Podmínky smysluplné dynamické analýzy

Další běh má být neprivilegovaný, časově a paměťově omezený, s odděleným UID a user/mount/PID/net namespaces, minimálním read-only rootem bez hostitelských home adresářů, klíčů, agent socketů nebo skutečných wallet dat. Vlastní loopback je určen pouze pro syntetický test RPC; ostatní egress není zpřístupněn. Zápisy patří do nového disposable prostoru. Před startem se znovu ověří hash nového RPC. Karanténa ani ochrany se nemění.

Zaznamenat je třeba procesy a `execve`/fork, `connect`/bind, zapisované cesty, průběh CPU a případné požadavky `/start_mining`. Při fresh wallet bez mining opt-in a bez skutečného daemonu se očekává lokální RPC, privátní wallet/login/log soubory a omezená kryptografická práce. Samotné nenalezení odchylky v jednom krátkém testu neprokazuje bezpečnost všech režimů, odložených podmínek či síťových vstupů. Namespace izolace sdílí hostitelský kernel; není rovnocenná oddělenému fyzickému hostu nebo plné virtuální mašině.

Nezkoušet měnit kompilátor, obfuskovat nebo odstraňovat funkce jen kvůli průchodu detektorem. Nový odborně podložený výsledek má doplnit zjištěné chování a reprodukovatelnost. Trvající Defender alert se v konečném rozhodnutí zachová bez ohledu na to, zda později přijde stanovisko Microsoftu.

## Meze této revize

Toto je cílený source/ELF audit detekovaného wallet RPC, nikoli formální audit kryptografie, úplný audit konsenzu/PQ/staking změn, vulnerability/CVE audit všech závislostí, analýza všech inicializátorů a strojového kódu nebo důkaz důvěryhodnosti kompilátoru. Kontrola upstream shody neznamená, že celý CATH fork je upstream Monero. Nový build a jeho opakovatelnost mají vlastní receipty; dva buildy na témže hostu nejsou dva nezávisle provisionované build hosty. Neprovedli jsme převod, otevření skutečné peněženky, spuštění starého či nového RPC v tomto workstreamu, obnovení karantény, úpravu AV, publikaci ani externí zaslání vzorku.
