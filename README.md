# OpenPuck RP2040 — Steam Controller 2015

English | [Italiano](README.it.md)

Unofficial experimental fork of [OpenPuck](https://github.com/safijari/openpuck) for the original Steam Controller (2015). Use a Raspberry Pi Pico (RP2040) as a USB controller adapter with the original Steam Controller dongle. No OpenPuck radio hardware is required.

## Features

- Xbox 360/XInput, DualShock 4, PS3/SIXAXIS, Switch Pro and Wii U GameCube Adapter modes.
- Right trackpad as mouse-like joystick with inertia or direct joystick; configurable default.
- DS4 touchpad with four layouts, motion sensors and independent trackpad haptics.
- Local bilingual WebHID configurator, persistent controller settings and optional diagnostics.

## Hardware and installation

Use an RP2040 Pico, a Steam Controller 2015 and its original USB dongle. Connect the dongle to the Pico using a suitable USB cable with a female connector or a female USB port.

| USB signal | Pico connection |
|---|---|
| D+ | GP2 |
| D− | GP3 |
| VBUS | VBUS (5 V, physical pin 40 on the original Pico) |
| GND | GND |

The VBUS pin receives 5 V from the powered native USB port. If you use a Pico clone, check its pinout: VBUS may be labelled 5V.

**Warning:** Check the pinout and power supply polarity before connecting power. Do not reverse VBUS and GND, do not swap D+ and D−, and never apply 5 V to GPIO pins.

The Pico's native USB port connects to the target PC or console.

Choose **Standard** for normal use or **Debug** for optional USB/trackpad captures. Both retain controller modes, configuration and PS4 authentication support. Obtain `OpenPuck-Standard.uf2` or `OpenPuck-Debug.uf2` from a [published release](https://github.com/LucaGhostX/openpuck-steam-controller-2015/releases) when available, or build it using the instructions below. Hold BOOTSEL while connecting the Pico, then copy `OpenPuck.uf2` to `RPI-RP2`. Normal updates do not require erasing flash.

## Controls

| Hold Start + Back, then | Action |
|---|---|
| X | Xbox 360 |
| B | DualShock 4 |
| A | Switch Pro |
| Left Bumper | PS3 |
| Y | GameCube Adapter |
| Right Grip | Toggle right trackpad mode |
| Left Grip (hold for 1 second) | Enter configurator / save active Debug capture |

Controller mode changes are saved and reboot the Pico. The Steam Controller may turn off after a mode-switch shortcut; if this happens, turn it back on. The temporary trackpad toggle resets to the configured default at reboot.

## Configuration

Hosted pages (after deployment): [Configurator](https://lucaghostx.github.io/openpuck/) · [Diagnostics](https://lucaghostx.github.io/openpuck/diagnostics.html). Offline files remain available in `web/`.

Open [Configurator](web/index.html) in a WebHID-compatible browser (Chrome or Edge), enter pairing mode using the shortcut above, and select OpenPuck Configurator. Use [Diagnostics](web/diagnostics.html) with Debug firmware. See the [user guide](web/README.md) for settings, PS4 provisioning and capture instructions. If local WebHID is unavailable, serve both pages over HTTPS.

## Limitations

DualSense and Xbox console authentication are disabled. PS4 authentication requires authorized user-supplied credentials; none are included. Game rumble and native Steam Input passthrough are not implemented. Independent PS3 gyroscope validation remains pending; GameCube mode was tested on Wii U, not Switch or Dolphin. Wired Steam Controller input and macOS/iPadOS compatibility are not confirmed. Battery reports use a fallback when actual battery data is unavailable. Long-term trackpad behaviour remains subject to real-world testing.

This fork is a separate RP2040 port, not a feature-complete replacement for the original OpenPuck. The upstream radio stack, ReversePuck, independent Lizard mode, wake HID and experimental PS5 console authentication were not ported. See [upstream scope and excluded components](docs/upstream-scope.md) for details and the original source reference.

## Build from source


Requires Python 3.10+, Arduino CLI **1.6.0**, Arduino-Pico board package **5.6.0** (including its bundled Adafruit TinyUSB, Pico SDK and ARM toolchain) and Pico PIO USB **0.7.3**. The build scripts use `build-dependencies.json` as the version lock and check installed versions before compilation. The bundled Arduino-Pico components are selected through the pinned board package; their independent source/binary digests are not checked by this project. Arduino CLI's Board Manager and Library Manager validate package downloads during installation. Keep the core-managed TinyUSB, not a second sketchbook copy.

The scripts do not install dependencies, update indexes or change system configuration. A version mismatch stops the build. This controls dependency versions, not bit-for-bit reproducibility across different host operating systems or independently modified SDK installations.

If dependencies are missing, install via Arduino IDE's Boards Manager (add `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json` in Preferences) and Library Manager, or run these CLI commands with a CLI already on PATH:

```powershell
arduino-cli core update-index --additional-urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli core install rp2040:rp2040@5.6.0 --additional-urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli lib update-index
arduino-cli lib install --no-deps "Pico PIO USB@0.7.3"
```

If Arduino CLI itself is missing, install [Arduino CLI 1.6.0](https://github.com/arduino/arduino-cli/releases/tag/v1.6.0). An Arduino IDE 2 bundled copy is accepted only if it matches the locked version. If GitHub is inaccessible, dependency installation may still fail; the project cannot compile without those dependencies.

In the extracted project directory, prepare the authenticated local dependency once:

```powershell
py -3 .\tools\setup_mbedtls.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

Optional: append `-CliPath 'C:\path\arduino-cli.exe'` to specify another CLI. Output is always `build\OpenPuck.uf2`; a failed build removes any stale UF2. Linux: `python3 tools/setup_mbedtls.py`, then `make build`. Native input tests on Linux: `make test`. To verify without building, use `py -3 .\tools\check_dependencies.py` (Windows) or `make check-dependencies` (Linux); use `--cli <path>` if needed. No firmware is produced by preflight.

Standard: append `-Standard` to `build.ps1`, or run `make build DIAGNOSTICS=0`. Debug is the default. Both output `build/OpenPuck.uf2`; save each separately if building both. Run `make check` for native and WebUI tests.

## Project history


The project initially began as an experimental fork of [HID Remapper](https://github.com/jfedor2/hid-remapper) before transitioning to OpenPuck as its new firmware base. Only independently developed additions from the previous project were carried over or reimplemented for OpenPuck; no original implementation from the previous upstream project was imported.

## Disclaimer


This experimental fork was developed through **vibe coding (AI-assisted development)**. LucaGhostX claims no credit for the original projects or AI-generated code; credit belongs to the respective authors and contributors. The project is provided **as is**, without warranties. LucaGhostX accepts no responsibility for damage, malfunction, loss or consequences of use to the extent permitted by applicable law.

**Online games:** using this adapter or firmware may violate a game or platform's terms or anti-cheat rules and may result in account suspension or a ban. Anti-cheat compatibility is not guaranteed. Check the applicable rules before use. Use at your own risk. This is not an official product or endorsed by OpenPuck, GP2040-CE, Valve, Sony, Nintendo or Microsoft.

## Privacy

Zero cookies and zero tracking by the application. See the [privacy policy](docs/privacy.md) for local processing and hosting limitations.

## Credits and licenses

- [OpenPuck](https://github.com/safijari/openpuck) — safijari and contributors, original project (AGPL-3.0).
- [GP2040-CE](https://github.com/OpenStickCommunity/GP2040-CE) — PS4 backend and USB descriptor contributions (MIT).
- [AL2009man / Gamepad Asset Pack](https://github.com/AL2009man/Gamepad-Asset-Pack) — Steam Controller artwork, © 2024 Al. Lopez (MIT; [original license](web/assets/gamepad-asset-pack/LICENSE.txt)).
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) — cryptographic library.

Other integrated or retained components: [libxsm3](https://github.com/InvoxiPlayGames/libxsm3) (including [ExCrypt](https://github.com/emoose/ExCrypt), with the original [XSM3](https://github.com/oct0xor/xbox_security_method_3), [cppDES](https://github.com/fffaraz/cppDES) and [TinySHA1](https://github.com/mohaps/TinySHA1) acknowledgements; see its bundled license/NOTICE), [Arduino-Pico](https://github.com/earlephilhower/arduino-pico), [Pico SDK](https://github.com/raspberrypi/pico-sdk), [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) and [TinyUSB](https://github.com/hathach/tinyusb). GP2040-CE's historical [HoloPengin DS4-IMU snapshot](https://github.com/holopengin/GP2040-CE/tree/f6097fbe789b0f3f9964913095cf807e83c03581) informed and contributed selected DS4 descriptor elements. [BearSSL](https://www.bearssl.org/) was used by an earlier experimental backend and is no longer the active PS4 crypto backend.

See [NOTICE.md](NOTICE.md), [LICENSE](LICENSE) and [additional licenses](licenses/) for full attribution and distribution terms.

[Research acknowledgements](docs/research-references.md).
