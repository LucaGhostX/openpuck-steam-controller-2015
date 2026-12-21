# OpenPuck RP2040 — Steam Controller 2015

[English](README.md) | Italiano

Fork sperimentale non ufficiale di [OpenPuck](https://github.com/safijari/openpuck) per lo Steam Controller originale del 2015. Utilizza un Raspberry Pi Pico (RP2040) come adattatore USB con il dongle originale, senza richiedere l’hardware radio di OpenPuck.

## Funzionalità

- Modalità Xbox 360/XInput, DualShock 4, PS3/SIXAXIS, Switch Pro e adattatore GameCube per Wii U.
- Trackpad destro come joystick con comportamento simile al mouse e inerzia oppure joystick diretto; modalità predefinita configurabile.
- Touchpad DS4 con quattro layout, sensori di movimento e aptica indipendente dei trackpad.
- Configuratore WebHID bilingue locale, impostazioni persistenti e diagnostica opzionale.

## Hardware e installazione

Servono un Pico RP2040, uno Steam Controller 2015 e il suo dongle USB originale. Collega il dongle al Pico utilizzando un cavo USB adatto con connettore femmina oppure una porta USB femmina.

| Segnale USB | Collegamento Pico |
|---|---|
| D+ | GP2 |
| D− | GP3 |
| VBUS | VBUS (5 V, pin fisico 40 sul Pico originale) |
| GND | GND |

Il pin VBUS riceve 5 V dalla porta USB nativa quando questa è alimentata. Se usi un clone del Pico, controlla il suo pinout: VBUS potrebbe essere indicato come 5V.

**Attenzione:** verifica il pinout e la polarità dell'alimentazione prima di collegarla. Non invertire VBUS e GND, non scambiare D+ e D− e non applicare mai 5 V ai GPIO.

La porta USB nativa del Pico si collega al PC o alla console di destinazione.

Scegli **Standard** per l’uso normale o **Debug** per le acquisizioni USB/trackpad opzionali. Entrambe mantengono le modalità controller, il configuratore e il supporto all’autenticazione PS4. Scarica `OpenPuck-Standard.uf2` o `OpenPuck-Debug.uf2` da una [release pubblicata](https://github.com/LucaGhostX/openpuck-steam-controller-2015/releases) quando disponibile oppure compilalo. Tieni premuto BOOTSEL mentre colleghi il Pico e copia `OpenPuck.uf2` su `RPI-RP2`. Gli aggiornamenti normali non richiedono la cancellazione della flash.

## Combinazioni

| Tieni premuti Start + Back, poi | Azione |
|---|---|
| X | Xbox 360 |
| B | DualShock 4 |
| A | Switch Pro |
| Left Bumper | PS3 |
| Y | Adattatore GameCube |
| Right Grip | Cambia modalità trackpad destro |
| Left Grip (1 secondo) | Configuratore / salva acquisizione Debug attiva |

Il cambio di modalità controller viene salvato e riavvia il Pico. Lo Steam Controller potrebbe spegnersi dopo una combo di cambio modalità; in tal caso, riaccendilo. Il cambio temporaneo del trackpad torna al valore predefinito al riavvio.

## Configurazione

Pagine online (dopo la pubblicazione): [Configuratore](https://lucaghostx.github.io/openpuck/) · [Diagnostica](https://lucaghostx.github.io/openpuck/diagnostics.html). I file offline restano disponibili in `web/`.

Apri il [configuratore](web/index.html) in Chrome o Edge, entra in pairing con la combinazione indicata e seleziona OpenPuck Configurator. Usa la [diagnostica](web/diagnostics.html) con il firmware Debug. Consulta la [guida italiana](web/README.it.md). Se WebHID non funziona da file locale, ospita entrambe le pagine tramite HTTPS.

## Limitazioni

DualSense e autenticazione console Xbox sono disabilitate. L’autenticazione PS4 richiede credenziali autorizzate fornite dall’utente; nessuna è inclusa. Rumble dei giochi e passthrough nativo Steam Input non sono implementati. La verifica isolata del giroscopio PS3 è ancora da effettuare; GameCube è stato provato su Wii U, non su Switch o Dolphin. L’uso cablato dello Steam Controller e la compatibilità macOS/iPadOS non sono confermati. In assenza di dati reali della batteria viene usato un valore di ripiego. Il comportamento dei trackpad resta soggetto a verifica sul lungo periodo.

Questo fork è un port separato per RP2040, non un sostituto completo di OpenPuck originale. Lo stack radio upstream, ReversePuck, la modalità Lizard indipendente, wake HID e l’autenticazione sperimentale per console PS5 non sono stati portati. Consulta [ambito del port e componenti esclusi](docs/upstream-scope.it.md) per i dettagli e il riferimento ai sorgenti originali.

## Compilazione

Richiede Python 3.10+, Arduino CLI 1.6.0, Arduino-Pico 5.6.0 e Pico PIO USB 0.7.3. TinyUSB, Pico SDK e toolchain ARM sono gestiti dal core. Il manifest `build-dependencies.json` blocca le versioni; non garantisce binari identici tra sistemi operativi diversi.

```powershell
arduino-cli core update-index --additional-urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli core install rp2040:rp2040@5.6.0 --additional-urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli lib update-index
arduino-cli lib install --no-deps "Pico PIO USB@0.7.3"
py -3 .\tools\setup_mbedtls.py
pwsh -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

Aggiungi `-Standard` per la versione Standard. Su Linux: `python3 tools/setup_mbedtls.py`, poi `make build` (Debug) o `make build DIAGNOSTICS=0` (Standard). Entrambe producono `build/OpenPuck.uf2`: conserva separatamente i due file. Il setup verifica archivio e cache Mbed TLS 3.6.5; la build non scarica o ripara automaticamente dipendenze. È possibile fornire l’archivio ufficiale con `--archive <percorso>`. Usa `make check` per i test nativi e WebUI. Per il solo controllo delle dipendenze: `py -3 .\tools\check_dependencies.py` oppure `make check-dependencies`.

## Storia

Il progetto è nato come fork sperimentale di [HID Remapper](https://github.com/jfedor2/hid-remapper), passando poi a OpenPuck come base firmware. Sono state trasferite o reimplementate soltanto aggiunte sviluppate indipendentemente; nessuna implementazione originale del precedente upstream è stata importata.

## Disclaimer

Fork sperimentale sviluppato tramite **vibe coding (sviluppo assistito da AI)**. LucaGhostX non rivendica crediti per i progetti originali o il codice generato dall’AI; i crediti appartengono ai rispettivi autori e contributori. Il progetto è fornito così com’è, senza garanzie. LucaGhostX non si assume responsabilità per danni, malfunzionamenti, perdite o conseguenze d’uso nei limiti consentiti dalla legge.

L’uso online può violare le regole dei giochi o delle piattaforme e causare sospensioni o ban. La compatibilità con gli anti-cheat non è garantita. Verifica le regole applicabili. Non è un prodotto ufficiale né approvato da OpenPuck, GP2040-CE, Valve, Sony, Nintendo o Microsoft.

## Privacy

Zero cookie e zero tracciamento da parte dell’applicazione. Consulta l’[informativa privacy](docs/privacy.it.md).

## Crediti e licenze

- [OpenPuck](https://github.com/safijari/openpuck) — safijari and contributors, progetto originale (AGPL-3.0).
- [GP2040-CE](https://github.com/OpenStickCommunity/GP2040-CE) — contributi al backend PS4 e ai descrittori USB (MIT).
- [AL2009man / Gamepad Asset Pack](https://github.com/AL2009man/Gamepad-Asset-Pack) — grafica Steam Controller, © 2024 Al. Lopez (MIT; [licenza originale](web/assets/gamepad-asset-pack/LICENSE.txt)).
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) — libreria crittografica.

Altri componenti integrati o conservati: [libxsm3](https://github.com/InvoxiPlayGames/libxsm3) (inclusi [ExCrypt](https://github.com/emoose/ExCrypt), con i riconoscimenti originali a [XSM3](https://github.com/oct0xor/xbox_security_method_3), [cppDES](https://github.com/fffaraz/cppDES) and [TinySHA1](https://github.com/mohaps/TinySHA1) ; consulta licenza e NOTICE inclusi), [Arduino-Pico](https://github.com/earlephilhower/arduino-pico), [Pico SDK](https://github.com/raspberrypi/pico-sdk), [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) and [TinyUSB](https://github.com/hathach/tinyusb). GP2040-CE's historical [HoloPengin DS4-IMU snapshot](https://github.com/holopengin/GP2040-CE/tree/f6097fbe789b0f3f9964913095cf807e83c03581) ha contribuito ad alcuni elementi dei descrittori DS4. [BearSSL](https://www.bearssl.org/) è stato usato da un backend sperimentale precedente e non è più il backend PS4 attivo.

Consulta [NOTICE.md](NOTICE.md), [LICENSE](LICENSE) e le [licenze aggiuntive](licenses/) per attribuzioni complete e condizioni di distribuzione.

[Research acknowledgements](docs/research-references.md).
