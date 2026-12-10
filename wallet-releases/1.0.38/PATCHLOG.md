# CATH Wallet 1.0.38 — přehled změn

## Přehled peněženky

- Celkový zůstatek, běžné prostředky a zabezpečené PQ prostředky mají vlastní
  krátké řádky. Malý štít označuje ověřené PQ prostředky.
- Částka běžných prostředků dostupná k odeslání se ukáže až po aktuálním
  ověření. Neznámý údaj se nenahrazuje nulou.
- Při novém ověřování může zůstat vidět poslední společně ověřený součet,
  označený „Naposledy ověřeno · aktualizuji…“. Obě složky patří ke stejnému
  ověření; různě staré běžné a PQ částky se nemíchají.
- Dočasný přehled se vymaže při zamknutí nebo změně peněženky, vlastníka
  či ověřeného místního uzlu. Neuchovává se na disku a nepoužívá se k autorizaci
  plateb.
- Dlouhá vysvětlení, záloha, podrobnosti bloků, farnost a oprava historie
  jsou v Nastavení. Tlačítko podrobností pouze přepne stránku.
- Čeština, angličtina a němčina používají tentýž kompaktní přehled.

## Převod pod postkvantovou ochranu

Verze 1.0.38 zachovává celý migrační plán zavedený v Androidu 1.0.37. Uživatel
zadává částku k zabezpečení. Před jediným schválením vidí skutečný chráněný
obnos, součet skutečných poplatků, celkový odečet, počet transakcí a nezahrnutý
zbytek. Výchozí upravitelný limit 5 CATH je souhrnný strop poplatků plánu.

Další transakce se odešle až po potvrzení předchozí. Zamknutí, zavření, přesun
aplikace na pozadí nebo nejistý stav zastaví další odesílání. Restart neobnoví
schválení. Konsenzuální hranice 16 vstupů na transakci zůstává.

## Balíčky a ověření

[Stav vydaných platforem a původní doklady](STATUS.md) uvádí konkrétní balíčky,
jejich kontrolní součty, skutečné aktualizace a meze provedeného ověření.
Sdílený zdroj se sám o sobě nepovažuje za vydaný balíček pro každou platformu.

Historický soubor `wallet/android/PATCHLOG.md` je součástí přesného zdrojového
snímku použitých sestavení a zachovává označení kandidáta před vydáním. Tento
přehled a dokumenty jednotlivých vydání zachycují následné dokončení a publikaci.

## Kontrola dokumentace, webu a desktopů (10. 12. 2026)

Česká, anglická a německá hlavní stránka CATH nyní správně zveřejňují šest balíčků 1.0.38 a archivní stabilní 1.0.27. Windows i Linux dodatečně prošly izolovaným testem rozvržení (3/3 každá platforma). Podrobnosti, kontrolní součty a rozdíly oproti Androidu jsou v [auditu](Desktop-and-site-parity-20261210.md). Jde o kontrolu a sjednocení webu/dokumentace; samotné již vydané binární balíčky 1.0.38 se tím neměnily.
