# Debian 13 — stav podání Microsoftu

Stav k 9. prosinci 2026: **podklad je připravený; podání zatím není odeslané**.
Není k dispozici identifikátor podání ani verdikt Microsoftu.

Pro oficiální [formulář Microsoft Security Intelligence](https://www.microsoft.com/en-us/wdsi/filesubmission)
byla vybrána cesta **Software developer**. Portál před pokračováním požaduje
přihlášení k účtu Microsoft. Požadavek na přihlášení byl odmítnut a přihlášení
nebylo dokončeno; žádný soubor ani formulář proto nebyl odeslán.

Také byl ověřen aktuální [oficiální návod Microsoftu](https://learn.microsoft.com/defender-xdr/submission-guide):
vzorky se nepřijímají e-mailem a podání bez přihlášení není podporované.
Podání tedy nebylo nahrazeno odesláním jinému příjemci nebo jinou kategorií.

Připravený vzorek je už veřejný balíček
`CATH-Wallet-1.0.31-Debian13-amd64.deb`, nikoli privátní kandidát .33.
Úplný soubor byl znovu stažen z oficiální HTTPS adresy a ověřen:

- Velikost: **8 609 568 bajtů**.
- SHA-256: `d1101ff63e52013a235faa6134f7f30bbd8aedf4e1fbc487aba29cd47796d91b`.
- [Veřejný archiv](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.31-Debian13-amd64.deb).
- [Připravený anglický text žádosti](Debian13-submission-request.txt).

Při přípravě podání nebyl obsah balíčku spuštěn. Text žádosti výslovně odlišuje
hash archivovaného RPC od chybějícího původního souboru v karanténě a nežádá
automatické označení nálezu za falešný poplach.

Po skutečném odeslání sem doplnit identifikátor podání, hash analyzovaného
souboru a následný verdikt. Do té doby platí [bezpečnostní pozastavení](Debian13-security-hold.md)
a veřejný Debian 13 aktualizační kanál zůstává uzavřený.
