# Stránka poolu

Vystav obsah této složky přes HTTP nebo HTTPS. Přiložená konfigurace obsahuje adresu oficiálního mainnetového poolu. U svého poolu uprav `host`, `tip` a `identity`, aby odpovídaly tvému serveru a jeho veřejně ověřitelnému podpisu. `feed` je relativní cesta k veřejnému souboru, který referenční pool aktualizuje. Výchozí `public_feed` v příkladu zapisuje přímo do `web/pool-data/status.json`.

Webový server potřebuje oprávnění číst statistický soubor a projít jeho nadřazenými adresáři. Připrav složku pro veřejná data pod webovým účtem nebo mu povol průchod skupinovým ACL. Podepisovací klíče, peněženka a účetní databáze zůstávají v soukromém adresáři mimo web. Vlastní veřejnou stránku lze během ověření otevřít spuštěním `python3 -m http.server --bind 127.0.0.1 --directory web 8080`.

Režim se přepíná pomocí `?mode=pool` nebo `?mode=solo`, jazyk pomocí `lang=cs`, `en` nebo `de`. Výkon všech tří algoritmů vychází z přijaté práce v pozorovaných obdobích. Grafy používají data obou režimů. Neaktivní měřený úsek má nulový výkon. Chybějící nebo starý zdroj a cizí genesis mají vlastní stav. Uživatel zadává pouze veřejnou adresu pro příkaz těžaře.
