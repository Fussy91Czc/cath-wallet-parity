# Android 1.0.34 — oprava pokračování postkvantové migrace

Podepsané Android ARM64 vydání je kvalifikované sestavením, čtyřmi cílenými regresními sadami a skutečnou aktualizací původní veřejné .33 přes aplikaci a systémový instalátor. Samotné zveřejnění a změna produkčního feedu jsou navazující kroky; jejich doklady se doplní po provedení.

## Opravené chování

Po potvrzené, ukončené nebo pozastavené předchozí migraci může uživatel zvolit **Pokračovat další dávkou**. Aplikace znovu ověří dosavadní potvrzení, připraví nový náhled a vyžádá nové schválení právě jedné transakce. Staré převody se tím znovu neodesílají. Příprava, čtení potvrzení a zrušení nic nepřevádějí.

Původní záznamy v1 se při otevření a přípravě nepřepisují. Teprve samostatné schválení nové dávky atomicky přidá záznam v2 se zachovanou historií a původními limity. Starší aplikace nové záznamy v2 neumějí číst; návrat na starší verzi po takovém schválení není podporovaný.

## Doklady

- [Poznámky k vydání a přesná identita APK](../../Android-1.0.34-Release-Notes.md)
- [Podepsaný build](android-build.json) a [úplný inventář 615 zdrojů](source-134-manifest.json)
- [Regresní sady](regression-tests.json) a [původní evidence včetně neúspěšných přípravných pokusů](evidence-index.json)
- [Přímá aktualizace .33 → .34, zachování dat a původní snímky](Android-direct-update-verification.md)
- [Podmínky vydání s přesnými kontrolními součty](android-preview-manifest.json)

## Rozsah

Nový APK je Android preview se stejným původním vydavatelským podpisem. Nativní uzel, wallet-RPC, crypto a SSL zůstávají bajtově totožné s .33. Nepřevádějí se žádné skutečné prostředky bez výslovného schválení dávky v aplikaci. Test aktualizace používá prázdnou syntetickou peněženku, nikoli uživatelské klíče nebo zůstatky.

Nejsou tím vydané nové Windows ani Linux balíčky. Windows kanál zůstává na 1.0.31, podporované Linux varianty na 1.0.33 a Debian 13 na dříve popsaném bezpečnostním pozastavení. Soukromá PQ migrace a společná platba z běžného a PQ zůstatku zůstávají mimo tuto opravu. Společné stabilní vydání zůstává 1.0.27.
