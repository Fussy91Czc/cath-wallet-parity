# CATH Wallet 1.0.21 – Linux audio compatibility

## Česky
Debian 11 x64 (glibc 2.31), Ubuntu 22.04 DEB a AppImage mají vlastní GStreamer 1.18.4, plugin scanner, audio kodeky a jejich knihovny. Systémový GStreamer se nemusí doinstalovávat. Používají privátní registr a pluginy, aby se nemíchaly nekompatibilní verze. Testy: 10/10 regresí Debian 11, WAV/MP3/Vorbis/FLAC/M4A/Opus dekódování, ALSA null výstup, Opus encode/decode, QMediaPlayer s vestavěným zvukem a pěti dalšími soubory přes izolovaný PulseAudio null sink. Všechny tři distribuční balíčky prošly kontrolou závislostí a rozložení 320/390/1180. Fyzický reproduktor a mikrofon uživatele nebyly testovány. Skutečný zvuk vyžaduje funkční audio službu nebo zařízení OS. Android, Windows a Debian 13 zůstávají na 1.0.20. Profil peněženky, nativní RPC, konsenzus a výplaty jsou nezměněny. Starší verze zůstávají dostupné. Závislosti mají odpovídající licenční a zdrojové archivy.

## English
Bundled, Debian 11-compatible GStreamer 1.18.4, scanner, plugins and codec libraries for Debian 11 legacy, Ubuntu 22.04 DEB and AppImage. No system GStreamer installation is required. Debian 11: 10/10 wallet regressions, six audio formats decoded, ALSA null output and Opus encoding/decoding passed; Qt player reached end of media using an isolated PulseAudio null sink. All three packages passed layout and dependency checks. Physical speaker and microphone not tested; a working OS audio service or device is necessary. Android, Windows and Debian 13 remain on 1.0.20. Native core and wallet data paths are unchanged.

## Deutsch
Debian-11-kompatibler GStreamer 1.18.4 mit Scanner, Plugins und Audio-Codecs ist in Debian-11-Legacy, Ubuntu-22.04-DEB und AppImage enthalten. Keine systemweite GStreamer-Installation nötig. Debian 11: 10/10 Regressionstests; sechs Audioformate, ALSA-Nullausgabe, Opus und Qt-Wiedergabe mit isoliertem PulseAudio-Nullausgang geprüft. Physische Lautsprecher und Mikrofone wurden nicht getestet. Ein funktionierendes Audiosystem bleibt notwendig. Android, Windows und Debian 13 bleiben bei 1.0.20.

The current Android, Windows and Debian 13 1.0.20 binaries and matching source are also included unchanged for convenience. Earlier release tags and files are preserved.

Official downloads: https://lajkto.eu/cath/mainnet/#wallet
