# Debian 13 — nezávislé přečtení omezeného dynamického výsledku

**Původní syntetický scénář byl dokončen a jeho doklady nezávisle zkontrolovány. Nález Defenderu zůstává nevyřešený.** Tato revize žádný další RPC běh nespouštěla; četla existující execution/observation, mountinfo, procesní vzorky a původní privátní syscall traces. [Strojově čitelný receipt](Debian13-independent-runtime-review.json) uvádí ověřené hashe, přesná počítadla a meze.

Testovaný i po běhu znovu přepočtený RPC má SHA-256 `ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba` a 18 569 864 bajtů. [Execution](debian13-followup/runtime/completed/execution.json) má SHA-256 `598b422a83a9d473eb094a9eb04460485ced23ff08ecf45dfea9f73a30d8349c`, [observation](debian13-followup/runtime/completed/out/observation.json) `6b1dd19667110ad4a9f60e89206b17b0a920d161d38110f78ae0b97649e4131f`. Shodoval se také hash skutečně použitého a přečteného skriptu i všech sedmi původních artefaktů. Raw traces a procesní log zůstávají privátní; do této revize se dostaly pouze hashe, cíle operací a počítadla.

## Co doklady skutečně ukazují

| Oblast | Nezávisle ověřené pozorování |
| --- | --- |
| Izolace | Všech šest namespace ID se liší od hostu. Mountinfo má read-only root, vlastní work/out/tmp/dev/proc a čtyři základní zařízení. Žádné hostitelské home či datové mounty. Zděděné FD pouze stdin a vlastní testovací logy; před startem prošly kontroly nulových capabilities a no-new-privileges. |
| Síť | Jediná interface `lo`, bez IPv4 trasy; IPv6 řádky se vztahují pouze k loopbacku. RPC bind `127.0.0.1:18083`. Právě tři odchozí connect pokusy, všechny `127.0.0.1:18081`, následně všechny `SO_ERROR=ECONNREFUSED`. |
| Procesy | Jediný `execve` spouští `/opt/cath-wallet-rpc`; jediný `clone3` vytváří další vlákno (`CLONE_THREAD`). Žádný další zachycený child executable nebo fork. |
| Zápisy | Vlastní wallet, login, log a ring databáze v `/work`; stdout ve vlastním privátním procesním logu a interní eventfd. Žádný z vybraných přístupů k hostitelským credential cestám nebyl zachycen. |
| Auth a wallet | Login soubor 0400; anonymní RPC vrací 401, následně funguje Digest autentizace. Nová prázdná syntetická peněženka se vytvořila, zavřela a otevřela stejným heslem. Adresa i hash šifrovaných klíčů zůstaly stejné; finální klíčový soubor byl nezávisle znovu přepočten. |
| Idle | Dva desetisekundové pozorovací úseky, každý deset vzorků. RPC má dvě vlákna. Mezi prvním a posledním vzorkem: před peněženkou 0 user / 1 system tick, po otevření 0 / 0, při HZ=100. Ve vzorcích není soustavná CPU zátěž. |
| Mining indikátory | Trace neobsahuje hledané řetězce `start_mining`, `rpc_access_submit_nonce` nebo `stratum`. Absence řetězce a krátký idle nejsou důkazem absence veškerého těžebního nebo odloženého chování. |

Krátká kryptografická práce při create/open je očekávatelná: [statická revize](Debian13-native-static-review.md) doložila CryptoNight i v odvození klíče z hesla. Tento běh však neobsahuje profilování funkcí, které by jednoznačně přiřadilo každý CPU tick konkrétní metodě.

## Přiznané meze a přípravné pokusy

První příprava byla odmítnuta CATH startup guardem kvůli tvaru `http://127.0.0.1:18081`; opravena byla jen syntaxe na `127.0.0.1:18081`. Druhá ověřila login a anonymní 401, ale nedokončila Digest autentizaci klientem urllib. Opravený klient zachoval challenge i autorizovaný POST na stejném spojení. Oba neúspěšné receipty zůstávají vedle [dokončeného scénáře](debian13-followup/runtime/completed/).

**Teardown byl vynucený:** `tracer_exit_code=-9` po pětisekundovém čekání, bez normálního exit markeru v trace. Úspěch controlleru neznamená ověřený graceful shutdown RPC. Kvůli této mezi nebyl požadován další běh.

User namespace mapuje volajícího pomocí `--map-root-user`; nejde o samostatně provisionovaného hostitelského uživatele ani VM. Sdílí se hostitelský kernel. Limity jsou per-process/per-UID, nikoli souhrnný cgroup limit. Payload a controller mají stejný mapovaný UID a writable testovací výstup není odolný proti úmyslnému tamperingu. Syscall výběr a 128bajtové řetězce nepokrývají všechen strojový kód ani všechny odložené podmínky.

Nebyl použit skutečný daemon, blockchain ani prostředky. Neověřoval se plný GUI unlock či aktualizace staré aplikace na nový Debian balíček. Nové pozorování doplňuje source/rebuild/scanner doklady; nevyvrací Defender a samo neuděluje bezpečnostní clearance ani souhlas s veřejným vydáním.
