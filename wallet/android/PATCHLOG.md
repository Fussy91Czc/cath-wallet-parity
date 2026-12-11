## 1.0.40 – oprava skutečného počítadla PQ migrace a ochrana uloženého plánu

- Po restartu a ověření dřívějších bloků peněženka správně ukáže např. **1/38 potvrzených, 2. transakce čeká v poolu**. Dříve v této situaci chybně zobrazovala 0/38.
- Po dobu opětovného ověřování se místo nepravdivé nuly zobrazuje stav kontroly.
- Pokud se do migrace vloží jiná platba, staking nebo dočasně zmizí možnost pokračovat, plán se bezpečně pozastaví. **Nemaže se uložené schválení ani již podepsané transakce.** Původní verze 1.0.39 mohla v tomto případě celý plán zrušit.
- Schválený plán po uspání/zamknutí zůstává uložený a po odemčení se znovu ověří; nejasný převod se neopakuje.
- Nový plán ani výplata se neodešle bez ověření, podpisu a předchozího souhlasu. Konsenzus CATH, Genesis, klíče, staking, limit 16 vstupů a poplatky se nemění.
- To **není** změna v automatickou nepřetržitou těžbu nebo odesílání na zamčeném telefonu. Po uspání/uzamčení Androidu může být nutné klepnout na „Pokračovat ve schváleném plánu“.

## 1.0.39 — rozpracovaná oprava dokončení migračního plánu
- Odstraněno automatické zahození schváleného plánu při přepnutí Androidu na pozadí.
- Schválené podepsané transakce se před prvním odesláním atomicky ukládají do soukromých dat aktivní peněženky, bez seedu a privátních klíčů.
- Po restartu nebo zamknutí lze navázat na přesně stejný plán bez nového schvalování každé dávky. Je nutné odemknout původní peněženku; podpis původního plánu a již potvrzené transakce se znovu ověří.
- Zrušení a zastavení blokují další odesílání; nejisté odeslání se znovu automaticky neprovádí. Neúplný plán není označen za kompletní migraci.
- Starší plány vytvořené ve verzi 1.0.38 nebyly uloženy: pro zbývající prostředky je potřeba nový schválený plán jednou.
- Blockchain, genesis, staking i limit 16 vstupů na transakci zůstávají nedotčeny.
- Toto je zatím zdrojový kandidát. Vydání APK a platformových balíčků vyžaduje samostatné dokončení testů, podpisu a aktualizačního kanálu.

## 1.0.38 · Kandidát: přehled bez technických odstavců

- Společný přehled pro Android a desktop zobrazuje celkem, běžný zůstatek, běžnou částku k odeslání (je-li aktuálně ověřená) a PQ prostředky. Stav převodu je krátký.
- Při novém bloku zůstává poslední společně ověřený součet a jeho dvě přesné složky, výslovně označené jako historické. Nikdy se nesčítají různé bloky. Změna peněženky, PQ klíče, uzlu nebo zamknutí historické hodnoty vymaže.
- Vysvětlení PQ ochrany, záloha, detaily bloků, farnost a údržba zůstávají dostupné v Nastavení.
- Nový přehled nemění pravidla blockchainu, podpisy, zůstatky, migraci ani odesílání. Kandidát se zatím nesmí vydávat za ověřený instalační balíček.

## 1.0.36 · Srozumitelná částka PQ převodu

- Formulář odděluje částku určenou k zabezpečení od rozšířeného nastavení maximálního poplatku. Trvalé popisky a vysvětlení zůstávají viditelné i po vyplnění polí.
- Náhled samostatně ukazuje skutečnou částku pod PQ ochranu, síťový poplatek a celkový úbytek běžných prostředků. Vysvětluje, že převod může proběhnout po menších dávkách.
- Přehled páruje součet potvrzených prostředků s potvrzeným běžným zůstatkem a vysvětluje převod čekající na potvrzení.
- Každá dávka nadále vyžaduje kontrolu a samostatné schválení; nativní transakční jádro a původní klíče se nemění.

## 1.0.22 · Postkvantová záloha a viditelnost částek

- V Nastavení lze vytvořit nezávislý postkvantový klíč, uložit jeho šifrovanou zálohu a ověřit obnovení pomocí kódu uloženého zvlášť. Dosavadní mince zůstávají na svých výstupech.
- Každá peněženka si samostatně ukládá volbu zveřejnit nebo skrýt částku u budoucího postkvantového převodu. Při prvním spuštění není zvolena žádná možnost.
- Nabídku lze odložit a kdykoli znovu otevřít v Nastavení.

## 1.0.19 · Android ARM64

- Adresář umožňuje klepnout na jméno i celou adresu. Kontakty lze procházet a filtrovat samostatně, upravit a odstranit přes nabídku řádku.
- Karta Přijmout zobrazuje QR přímo pod adresou. Adresa s variabilním symbolem má svůj samostatný QR kód. Klepnutím se kód zvětší.
- Biometrické odemykání lze nastavit také při synchronizaci a ze zamčené peněženky po ověření hesla. Stav čtečky se obnoví po návratu ze systémových nastavení.
- Upozornění na příchozí platby mají zkušební oznámení, přibalený tón CATH, systémový či vlastní zvuk a možnost tichého režimu.

# CATH Wallet 1.0.18 for Android

- Switch among SHA-256d, Scrypt and RandomX in POOL or SOLO, including during a running session.
- Continue user-started mining and wallet synchronization when switching apps. Download and verify updates using Android DownloadManager.
- Configure incoming-payment notification sounds, use offline address QR codes, unlock with biometrics, and back up or restore an encrypted seed using NFC. Show seconds in payment history.
- Retain the address book, encrypted per-recipient messages and large split payments introduced in earlier releases.

# CATH Wallet 1.0.14 candidate

- Show actual confirmation count on every displayed history entry, including zero for pending/failed; normal maturity is 10 blocks for payments and 60 for mined rewards. Mark stale history.
- MP3 attachments: up to 512000 bytes and 30 seconds; microphone recordings remain limited to 256000 bytes and 30 seconds.
- Pair with corrected native output-selection engine r1. Do not publish a GUI-only update as the full fix.

# CATH Wallet 1.0.13 candidate

- Normalize the native getblocks_by_height.bin alias to the existing public gateway route.
- Recover confirmed founder migration by native scan_tx of the verified mainnet transaction; compare the input key image and exact locally owned atomic amount.
- Store and preserve an encrypted wallet cache backup before targeted scan. No new transaction, no key changes, no consensus changes.

# CATH Wallet 1.0.12 candidate

- Recover a confirmed or superseded Genesis relay journal without rebroadcasting; archive the journal and rebuild history using native soft rescan.
- Verify original founder output against the blockchain and store synchronized wallet state.
- Attach MP3 or microphone audio, max 30 seconds and 256000 bytes.
- Encrypted local incoming/outgoing replay cache, per-transaction Play, authenticated attachment index, one-time automatic playback for new confirmed incoming payments while unlocked and active.
- No consensus or key changes.

# CATH Wallet 1.0.11 candidate

- Manual synchronization invokes native refresh; periodic synchronization refreshes when local and verified network heights differ.
- Do not display 100% or permit new payments against a stale/unverified balance.
- Expose exact local/network block counts, refresh errors and an explicit synchronization action. No chain reset, key changes or forced rescan.

# CATH Wallet 1.0.10 candidate

- Fix missing advertising chapter button; scrollable chapter rail, settings shortcut.
- Add persistent labels for address, amount and optional variable symbol; keep voice recording and reception controls.
- Regression checks click the actual advertising navigation buttons and locate payment controls.
- Advertising catalog remains empty and paid ad rewards are not active.

# CATH Wallet 1.0.9 candidate · 2026-11-29

- Preserve 1.0.8 voice attachments and ads.
- Updates: keep Android certificate verification, separate installed Debian 13 / Ubuntu 22.04 DEB channels, legacy Debian 11 and AppImage channels. Download opens the exact matching official package, not a generic web page.
- Show native RPC error codes for failed payments.
- Explicit genesis self-conversion preview via existing native sweep_dust with do_not_relay. Validate original unlocked genesis input, its key image, one transaction and exact amount plus fee. No automatic transfer or consensus change.
- New UI and runtime strings in CS/EN/DE.
- This is a candidate: production founder spend still requires validation and explicit confirmation.

# CATH Wallet 1.0.8

- Jedna platba umožňuje nahrát a poslat zvuk z mikrofonu společně s variabilním symbolem. Příjemce si jednou zapne příjem zvuku pro svou hlavní adresu a přílohu přehraje v Historii. Přenos ověřuje nativní CATH doklad o transakci. Zvuk je šifrovaný, na službě zůstává nejvýše 30 dní.
- Pokud zvuk po odeslání platby čeká ve frontě, Historie nabízí opakované doručení samotné přílohy.
- Po odeslání se vyčistí příjemce, částka i VS. Úvodní nuly se zachovávají.
- Záložka Reklamy obsahuje dobrovolný příjem, volbu zobrazení při zamknutí, denní limit, minimální odměnu a ručně zadanou zemi a region. Katalog zobrazuje schválené nabídky. Výplaty CATH zatím nejsou aktivní.

# CATH Wallet 1.0.7 — Windows

- Kulaté logo Catholic Coin jako ikona okna, hlavního panelu, zástupce i souboru EXE.
- Windows zobrazuje verzi 1.0.7 ve vlastnostech programu.

# CATH Wallet 1.0.6

- Hromadná platba pro 2 až 100 různých příjemců zůstává jednou transakcí. Před odesláním se zobrazují jednotlivé adresy a částky, součet i skutečný síťový poplatek.
- Hromadný formulář přijímá formát LKCT adresa;částka a CSV, s desetinnou čárkou i tečkou. VS zůstává v jednotlivých platbách.

# CATH Wallet 1.0.4

- Zpovědnice je veřejný globální chat CATH s jazykovými místnostmi, automatickými satirickými přezdívkami, počtem přítomných a hlášením zpráv.
- Nastavení nabízí spuštění peněženky po přihlášení do Windows nebo Linuxu a samostatně automatický start těžby. K těžbě při zamčení se používá uložená veřejná adresa. Přepnutí na jinou peněženku ukončí těžbu pod předchozí adresou.

# CATH Wallet 1.0.3 · kandidát

- Nastavení ukazuje nainstalovanou verzi. Automatické hledání je samostatná trvalá volba. Dostupnost lze ověřit i ručně přes oficiální stránku vydání. Novou verzi uživatel instaluje ze stránky.
- Přehled ukazuje skutečný počet proskenovaných bloků, zbývající bloky a procenta proti ověřené výšce hlavní sítě. Blok genesis se počítá mezi bloky. Výpadek spojení má vlastní stav.
- Kapitola Staking ukazuje hranici 10 000 a zbývající bloky. Po aktivaci připravuje vklady a výběry přes nativní jádro. Přehled poplatku a potvrzení předcházejí vysílání.
- Překlady nových položek jsou v češtině, angličtině a němčině. Kandidát vychází ze zdrojů Androidu 1.0.2 s variabilním symbolem a přepínáním peněženek.
- Vestavěný RandomX nabízí společnou těžbu a SOLO. Režim, počet vláken a limit CPU si peněženka pamatuje. Při zavírání knihy se bezpečně ukončí probíhající požadavky na uzel.
- Linux Legacy pro Debian 11 amd64 používá vlastní kanál aktualizací a nativní jádro CATH mainnet sestavené pro glibc 2.31.

# CATH Wallet 1.0.2 · 29. listopadu 2026

- Přehled a Přijmout nabízejí Moje peněženky už s první knihou. Odtud lze vytvořit nebo obnovit další a vybrat uloženou adresu. Při změně knihy se ukončí těžba pod předchozí adresou.
- Těžba zobrazuje posledních 50 zpráv s časem, odpovědi poolu na podíly a oznámení o potvrzeném bloku, maně a Třech králích. Oznámení přicházejí při přihlášení, podílech a při pravidelné kontrole spojení.
- Přijmout umí vytvořit adresu s variabilním symbolem. Odeslat přenáší VS v nativním šifrovaném identifikátoru platby a ukáže ho ke kontrole. Historie přečte VS odesílatele i příjemce. Formát zachovává 1 až 10 číslic včetně počátečních nul.
- Aktualizace používá dosavadní úložiště knih a zachovává zobrazení vlastního výstupu genesis z verze 1.0.1.

# CATH Wallet 1.0.1 · 29. listopadu 2026

- Historie zakladatelské peněženky načte vlastní výstup genesis z bloku 0. Zobrazí ho i po více než 50 dalších platbách. Čekající platby si ponechají svůj stav.

# 0.2.6-dev · 28. listopadu 2026

- V mobilní peněžence se po otevření knihy zasune horní lišta. Tlačítko ji opakovaně rozbalí a skryje. Zvolená kapitola i rozepsaný obsah zůstávají otevřené.
- Přijmout po podpisu zobrazí celý veřejný JSON. Doklad lze zkopírovat s kontrolou obsahu schránky nebo uložit přes systémový výběr souboru. Chyba hesla i výsledek exportu jsou přímo u dokladu. Přihlášení těžaře má samostatné ovládání.
- Kandidát genesis na obrazovce rozlišuje zakladatelskou a jinou aktivní adresu. Podepisuje se přesná zpráva s adresou a hashem kandidáta.

# 0.2.5-dev · 28. listopadu 2026

- Volba CS / EN / DE je na obálce i v každé otevřené kapitole. České počítadlo těžby zobrazuje přijaté a odmítnuté podíly.
- V Božích slovech lze vytvořit novou adresu s náhodnými 25 slovy, obnovit nativní 25slovnou frázi nebo uložit adresu s vlastními slovy a přenosným šifrovaným souborem .cathkeys. Pro obnovu osobní zálohy potřebuješ vlastní slova i tento soubor. Předchozí adresy a jejich zůstatky jsou dostupné v Přehledu.

# 0.2.4-dev · 28. listopadu 2026

- Androidová peněženka obsahuje čtečku vydání Biblia Catholica 0.4.0 v češtině, angličtině a němčině. Offline zpřístupňuje všech 73 knih a 277 kapitol, včetně 1 367 původních veršů, předmluvy, slovníku, pramenů a ilustrací.
- Čtečka se otevírá i se zamčenou peněženkou. Pamatuje si rozečtenou kapitolu napříč jazyky.

# 0.2.3-dev · 28. listopadu 2026

- Přibyly čeština, angličtina a němčina. Volba v Nastavení platí také pro původní vývojovou knihu a oznámení o těžbě.
- Těžba používá jádro LKCT Wallet, RandomX v úsporném paměťovém režimu a veřejný testovací pool CATH na portu 43335. Těžař si zvolí počet vláken a vytížení CPU. Výplatní adresu dodá odemčená nativní peněženka. Na Androidu může těžba pokračovat na pozadí s oznámením a ovládáním pro zastavení.
- Snímky obrazovky lze povolit v Nastavení. Výchozí volba je vypnuta.

# 0.2.2-dev · 28. listopadu 2026

- Kapitola Přijmout vytváří po kontrole hesla a místním ověření podpisu veřejný doklad pro kandidáta genesis CATH.
- Vznikl samostatný ověřovač veřejného dokladu, test hesla, vazby na adresu, verze podpisu a zamčení peněženky.
- Příprava ARM64 doplňuje nastavení Gradlu z údajů sestaveného projektu Qt.

# CATH Wallet 0.2.0 · 27. listopadu 2026

- Nová nativní kniha používá jádro z LKCT Wallet 2.0 pro CATH a veřejnou vývojovou síť. Příjem, dostupný zůstatek, historie, příprava platby s poplatkem a potvrzení odeslání fungují přes místní proces.
- Kapitola **Boží slova** odhalí původních 25 slov po novém zadání hesla. Skryjí se po 30 sekundách, při odchodu z kapitoly, zavření knihy a přepnutí aplikace na pozadí. Obnova vytvoří stejnou nativní adresu.
- Při potvrzení odeslání se uloží podepsaná transakce. Případný další pokus používá stejnou transakci.
- Na Androidu aplikace používá zabezpečené okno a vypnuté systémové zálohy. Balík ARM64 má stejnou identitu a certifikát jako verze 0.1.2.
- Původní vývojová kniha s adresami `ctd1…`, lokálními koncepty a hlasovou přílohou je přístupná z přehledu.

Ověřený převod 1,25 testovacího CATH viděly v historii obě peněženky. Na Linuxu byl potvrzen v bloku 105, na Windows v bloku 123 a na emulovaném Androidu 15 v bloku 141. Android spustil ARM64 jádro z APK. V kapitole Boží slova distribuovaného APK prošla kontrola chybného i správného hesla a následného automatického skrytí. Automatizovaná zkouška peněženky použila samostatný balíček se stejným řadičem a jádrem.

# CATH Wallet 0.1.2

- Vytvoření příjmové adresy `ctd1…`, šifrovaný klíč v zařízení a odemknutí adresy heslem.
- Přehled a Historie čtou data transakčního uzlu HTP 0.4.0. Uživatel může sledovat vlastní i zadanou testovací adresu.
- Offline ukázka z vývojové zkoušky s ověřenými převody. Rozhraní zobrazuje původ údajů a výšku.
- Opraven chybějící znak v horní liště Androidu.

# CATH Wallet 0.1.1

- Nativní balíček pro Android ARM64 s vlastní ikonou a identitou CATH.
- Ovládání zpět zavře otevřenou knihu. Formulář se přizpůsobí při zobrazení klávesnice.
- Nahrávání žádá o mikrofon při použití a zastaví se při odchodu z aplikace.
- CATH Wallet zůstává ve vývojovém stavu s lokálním konceptem platby.

# CATH Wallet 0.1.0

- Kožená obálka s otevřením knihy, obsah kapitol a pergamenové stránky.
- Dvě strany na velké obrazovce a jedna čitelná stránka na mobilní šířce.
- Lokální koncept platby s přesným převodem na osm desetinných míst. Převzat formát částek z LKCT R15.
- Hlas z mikrofonu lze připojit ke konceptu, přehrát a odstranit v aktuální relaci.
- Přehled ověřeného snímku CATH devnetu a odkaz do prohlížeče bloků.


## 1.0.20 – Transaction history and desktop parity (2026-12-04)
- Full native transaction history with filters, search and pagination; exact locally known recipients, receiving account, fees and status.
- Mandatory native checksum and mainnet validation before preparing every payment. No address guessed from blockchain ring members.
- Store local recipient metadata inside the encrypted native wallet cache, never on a remote service. Old unavailable addresses are explicitly marked unknown.
- Windows/Linux address QR generation and QR import from an image; Android camera scanner retained. Desktop in-app payment alerts and custom notification sounds.
- Existing Android biometrics and NFC remain Android-only; no changes to chain consensus, node, or payout services.
