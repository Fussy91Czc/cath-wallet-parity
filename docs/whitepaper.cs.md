# Catholic Coin
## Holy Trinity Protocol

Technický whitepaper · návrh pro vydání · 28. listopadu 2026

### 1. Jeden řetězec, tři druhy práce

Catholic Coin (CATH) je nativní měna projektu LajkTo. Jedna historie bloků spojuje těžaře se zařízeními pro SHA-256d, Scrypt a RandomX. Síť vede společné účty za převody v jednotkách po 0,00000001 CATH. Biblické názvy označují části protokolu a spojují je s literárním světem Biblia Catholica.

Plné kolo má v pořadí Otec (SHA-256d), Syn (Scrypt) a Duch svatý (RandomX) tři bloky a cíl přibližně 180 sekund. Pro každou větev práce uzel připraví šablonu vázanou na společného rodiče, cíl a výplatní výstup. Z řešení znovu ověří kryptografický důkaz. Bloky v uzavřeném kole se zapíší v určeném pořadí.

Protokol po uplynutí 180 sekund od uzavření rodičovského kola připouští také kolo se dvěma platnými algoritmy za podmínek času řetězce. Referenční sdílený pool připravuje plná kola. Každý algoritmus upravuje svou obtížnost odděleně. Uzel pro úpravu vyžaduje nejméně čtyři souvislá časová měření, uchovává nejvýše osm a od šesti měření vynechá oba extrémy.

### 2. Ověření řetězce a svátky

Replika si z HTTPS protějšku stáhne uzavřená kola, ověří pravidla a uloží vlastní kopii řetězce. Verze pravidel je 1. Při výběru větve rozhoduje kumulativní práce. Při stejné práci synchronizační klient upřednostní nižší hash konce větve. Obě veřejné repliky LajkTo mají vlastní databáze a sdílejí jeden VPS. Nezávislý provozovatel může použít vlastní repliku a domluvit vzájemné přebírání kol.

Datum pro Boží požehnání vychází z mediánu času rodičovského řetězce v UTC. Dne 6. ledna klesá obtížnost o 18 %, na Velikonoční neděli o 25 %, na Dušičky 2. listopadu a 25. prosince o 30 %. Změna platí pro všechny tři algoritmy.

### 3. Emise a staking

Genesis přiděluje zakladatelskému výstupu 150 000 000 CATH s odemčením ve výšce 60. Počáteční základní těžební odměna je 200 CATH za blok. Poprvé se půlí v bloku 2 125 001, potom vždy po 2 125 000 blocích. Zaokrouhlení v atomových jednotkách a závěrečné dorovnání dávají dohromady 850 000 000 CATH základní těžební emise. Od bloku 74 375 002 následuje bez časového omezení 7,5 CATH za blok. Celková emise proto dál roste.

Staking se aktivuje od bloku 10 000 včetně. Protokol eviduje rezervu 2 000 000 000 CATH pro odměny. Rezerva se do zásoby v oběhu promítá postupně skutečným čerpáním. Na oddělené síti prošel podepsaný vklad, předčasný výběr, výběr po dozrání i návrat větve. Dobu uzamčení při zkoušce určoval čas řetězce.

### 4. Padlí andělé, mana a karma

Nebeská brána spojuje nárok na manu s obtížností RandomX. Práh je 5 000 000 000 od výšky 144 při 11 vzorcích. Peněženka podepisuje jednorázovou výzvu poolu. Uzel ověřuje práci proti šabloně, rodiči, cíli a adrese. Ověřený doklad lze použít jednou. Odpojení větve vede k přepočtu připsaných výstupů.

Příděl činí nejvýše 1 000 000 CATH na 36 měsíců. Rozpočet se uvolňuje postupně, nevyužitá část se převádí v rámci cyklu a na jeho konci propadá. Pracovní sazba je 0,00000050 CATH za 130 000 jednotek očekávané práce. Karma vyhodnocuje posledních 100 pokusů od 20 zaznamenaných pokusů. Podíl platné práce nejvýše 40 % příjem many pozastaví, při 50 % se obnoví. Aura sleduje sedm dní UTC. Test dvou poolů používal společnou evidenci. Výměna karmy mezi nezávislými provozovateli a živé doručování rozpracovaných dokladů do peněženky zůstávají ve vývoji.

### 5. Pool, SOLO a výplaty

V režimu pool činí provize 1 % odměny bloku. Zbytek se rozdělí podle přijaté práce na daném algoritmu v tomtéž kole. Při nálezu v režimu SOLO připadne 98 % odměny nálezci bloku a 2 % tvoří provizi. Dva uzly ověřují shodu bloku. Výplatní program ověřuje i vlastnictví vytěžených výstupů.

Po 60 potvrzeních posledního bloku kola se provize vypořádá na zveřejněnou adresu zakladatele. Síťový poplatek hradí provozovatel ze své provize. Čisté nároky těžaře se sčítají podle adresy přes kola, algoritmy a oba režimy. Při dosažení alespoň 20 CATH se vyplácí celý čistý nárok. Pool má samostatnou podepsanou výplatní adresu. Odměna z genesis má vlastní adresu a jiné podmínky odemčení.

### 6. Co už lze ověřit

Veřejný testnet prošel přes bloky 63, 64 a 65 a potvrdil výplaty. Oddělená zkouška přepočtu obtížnosti ověřila 90 kol a 270 bloků na druhém uzlu. Na oddělené síti přešlo 19,99999999 CATH do dalšího kola a po připsání jednoho atomu dostal těžař přesně 20 CATH. Oba režimy na všech třech ostrých portech vydaly úlohu. Kontrola dne 28. listopadu 2026 zachytila oba hlavní uzly ve výšce 0. První vytěžené kolo a první dozrálá výplata na hlavní síti zbývají doložit.

Peněženka uchovává klíče u vlastníka. Zakladatelův telefon potvrdil příjem 1,25 testovacího CATH v bloku 147. Obousměrnou platbu s fyzickým telefonem je ještě třeba zdokumentovat. Projekt plánuje věnovat 50 % příjmů z dobrovolných služeb po případné DPH. Souhlas příjemců a uskutečněné převody se budou dokládat samostatně.

## Identity a ověření

Genesis hlavní sítě `699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb`.

[Zdrojový kód uzlu](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip) · [Ověření výplatní adresy](https://lajkto.eu/cath/mainnet/pool-payout-owner.json) · [Stav hlavní sítě](https://lajkto.eu/cath/mainnet/)
