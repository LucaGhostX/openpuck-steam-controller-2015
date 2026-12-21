# WebHID user guide

English | [Italiano](README.it.md) | [Project](../README.md)

## Connect and configure

Hold Start + Back + Left Grip for one second. After the Pico reboots, open [Configurator](index.html) in Chrome or Edge, click Connect Pico and select OpenPuck Configurator. Reconnect after navigating between pages. Save settings explicitly; they apply at the next normal boot. English is the default language; Italian can be selected without reconnecting. The language preference is not stored.

Configure the default right trackpad mode, independent Nintendo and GameCube face-button swaps, and each trackpad's haptic intensity and enabled contexts. The four DS4 touch layouts are original (right grip = left pad, left grip = click), shared (right grip = both pads, left grip = click), crossed (right grip = left pad, left grip = right pad), and separate (left grip = left pad, right grip = right pad). In crossed and separate layouts click the active pad for touchpad click.

## Debug captures

Open [Diagnostics](diagnostics.html) and reconnect. Standard firmware does not support captures. Automatic USB logging is off by default; enable it explicitly or arm a one-shot USB or trackpad capture. Reboot normally to start. Save using Start + Back + Left Grip held for one second or a normally open switch between GP14 (pin 19) and GND (pin 18). USB captures can be saved after expiry. Keep power connected until reboot. Export and delete saved logs explicitly to free space; nothing is automatically deleted by the capacity check. Unsaved data is lost on power removal. A failed save can be retried with GP14 while powered. Trackpad capture is rolling; an aborted save chord may freeze it.

## PS4 credentials

Use only authorized credentials: unencrypted RSA-2048 `key.pem`, `serial.txt` (16 or 32 hex digits), and `sig.bin` (256 bytes). Files are processed locally and stored on the Pico over USB. Stored status does not prove successful console authentication. Flash is unencrypted; deletion does not guarantee physical erasure. No credential export is provided.

## Firmware update

Use the configurator BOOTSEL button or physical BOOTSEL, then copy the UF2 onto RPI-RP2. No automatic firmware upload or flash erase is performed by the page.

[Privacy](../docs/privacy.md) · [Credits and licenses](../NOTICE.md)
