# Stránka poolu

Vystav obsah této složky přes HTTP nebo HTTPS. Přiložená konfigurace obsahuje adresu oficiálního mainnetového poolu. U svého poolu uprav `host`, `tip` a `identity`, aby odpovídaly tvému serveru a jeho veřejně ověřitelnému podpisu. `feed` je relativní cesta k veřejnému souboru, který referenční pool aktualizuje. Výchozí `public_feed` v příkladu zapisuje přímo do `web/pool-data/status.json`.

Webový server potřebuje oprávnění číst statistický soubor a projít jeho nadřazenými adresáři. Připrav složku pro veřejná data pod webovým účtem nebo mu povol průchod skupinovým ACL. Podepisovací klíče, peněženka a účetní databáze zůstávají v soukromém adresáři mimo web. Vlastní veřejnou stránku lze během ověření otevřít spuštěním `python3 -m http.server --bind 127.0.0.1 --directory web 8080`.

Režim se přepíná pomocí `?mode=pool` nebo `?mode=solo`, jazyk pomocí `lang=cs`, `en` nebo `de`. Výkon všech tří algoritmů vychází z přijaté práce v pozorovaných obdobích. Grafy používají data obou režimů. Neaktivní měřený úsek má nulový výkon. Chybějící nebo starý zdroj a cizí genesis mají vlastní stav. Uživatel zadává pouze veřejnou adresu pro příkaz těžaře.

## Grafy CATH na lajkto.eu

V [grafu hlavní sítě](https://lajkto.eu/pool/cath.php?lang=cs) lze pro SHA-256d, Scrypt a RandomX zobrazit výkon poolu, potvrzenou práci za sekundu a obtížnost. Práce za sekundu se počítá za posledních 15 minut přes celé kolo včetně čekání na ostatní algoritmy. Celkový hashrate potřebuje nezávislé měření času těžby jednotlivých algoritmů. Obtížnost vyjadřuje očekávaný počet hashů ke splnění těžebního cíle. Jednotlivé algoritmy mají vlastní stupnice.

Sběrač `mainnet/cath-network.py` ověřuje hlavičky proti genesis a práci uložené v bloku a obnovuje cíle podle pravidel HTP. Oficiální PHP brána `/cath/mainnet/cath-network.php` čte pouze ověřenou síť a poskytuje agregované řady pro graf.
