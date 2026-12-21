# Provenance

Based on the user-provided `openpuck-main(1).zip` snapshot of [OpenPuck](https://github.com/safijari/openpuck), copyright its original contributors, AGPL-3.0; see `LICENSE`. Existing controller personalities and report builders retain upstream provenance. `OpenPuck/src/libxsm3/` carries its own LGPL-2.1 license and NOTICE, retained unchanged. See upstream history for existing third-party attributions.

The Steam Controller 2015 report decoder and trackball behaviour were reimplemented against OpenPuck using only the independently developed custom mapping and algorithm from Luca's previous project. See the project history in README.md. No third-party mapping engine, descriptor framework, or PS4 key material was imported from that project.

This snapshot includes new Pico port code under the repository license. Original upstream Git history was unavailable in the supplied archive; the Git bundle contains an unmodified baseline commit and one port commit, not the original upstream commit graph.

The Lizard update uses protocol facts (0x81, 0x87, right-trackpad setting 0x08, value 0x0007), independently implemented in the existing Pico host scheduler. References: [Steam Controller protocol documentation](https://dennis-hamester.gitlab.io/scraw/protocol/) and [Linux hid-steam protocol behavior](https://linux.googlesource.com/linux/kernel/git/torvalds/linux.git/+/refs/heads/master/drivers/hid/hid-steam.c). No driver source or proprietary firmware incorporated in this update.

The left-axis multiplex fix uses publicly documented protocol behavior (alternating pad/stick coordinates, byte 10 bits 3 and 7; see [SDL Steam HID protocol handling](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_steam.c)). Implemented independently in the existing decoder; no SDL source or proprietary firmware included.

GameCube: report descriptor and mapping facts from Luca’s independently developed profile 7 in the previous project. New report builder and HID interface integration written for OpenPuck, without importing the previous upstream framework. User reported old profile worked on Switch and Wii U; new implementation is not yet hardware-validated.

Motion port: independently implemented protocol constants, sample offsets and nominal conversion arithmetic, using public descriptions as references: [SDL Steam Controller protocol settings](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/steam/controller_constants.h), [state packet layout](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/steam/controller_structs.h), [Steam Input motion units](https://partner.steamgames.com/doc/api/ISteamInput#GetMotionData), [SDL Steam input sensor conventions](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_steam.c), [Sony USB sensor units](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_ps4.c), [DsHidMini motion documentation](https://github.com/nefarius/DsHidMini/blob/master/docs/MOTION.md), [RPCS3 motion conversion](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Input/ds4_pad_handler.cpp). No driver functions, decompiled proprietary firmware, or private credentials imported by this patch. Physical axis calibration is pending hardware testing.

PS4 recognition experiment 7A: existing OpenPuck DS4 HID descriptor extended with independently authored feature declarations and a synthetic capability report. Report identifiers, sizes and interpretation are protocol observations (old profile read-only; https://www.psdevwiki.com/ps4/DS4-USB and https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_ps4.c). The definition header is an observed wire constant, not an imported implementation. No captured capability blob, private credentials, or firmware images imported by this patch. Authentication remains unimplemented.

PS4 recognition experiment 7B: public non-secret version-report wire metadata values from [GP2040-CE PS4Driver.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/main/src/drivers/ps4/PS4Driver.cpp), copyright OpenStickCommunity contributors. Field offsets cross-checked against [Linux hid-playstation.c](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-playstation.c). Independently constructed response; no driver implementation, firmware image, cryptographic keys or authentication data imported.

PS4 recognition experiment 7E: only the public 36-byte `output_0x02` calibration table is reused from [GP2040-CE v0.7.12, PS4Driver.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/v0.7.12/src/drivers/ps4/PS4Driver.cpp), under MIT (see `LICENSE-GP2040-CE.txt`). It is diagnostic reference data, not a calibration measurement of the Steam Controller. It is returned only during a prepared capture. Normal calibration remains unchanged. No Passing Link code imported, no authentication implementation or credentials included.


PS4 recognition experiment 7G: the prepared-capture-only HID descriptor adapts the hat-switch physical range/unit and the separate vendor feature collection from the historical [HoloPengin GP2040-CE DS4-IMU snapshot, commit f6097fbe789b0f3f9964913095cf807e83c03581](https://github.com/holopengin/GP2040-CE/tree/f6097fbe789b0f3f9964913095cf807e83c03581), `headers/gamepad/descriptors/PS4Descriptors.h` (`ps4_report_descriptor`), copyright (c) 2021 Jason Skuby (mytechtoybox.com) and contributors, MIT (see `LICENSE-GP2040-CE.txt`). The single interrupt-IN configuration and control GET_REPORT behavior are based on the same revision's `ps4_configuration_descriptor` and `lib/TinyUSB_Gamepad/src/tusb_driver.cpp`; integration, bounds checks, neutral initialization and cached-input handling are independently written for OpenPuck. The existing input builder, normal DS4 descriptor, touch mapping, IMU, and all other profiles are retained. The historical descriptor is not imported wholesale. The feature declarations are a diagnostic probe only; no authentication implementation, credentials, signing code or successful authentication replies are provided. GP2040-CE v0.7.12 remains the source of the previously attributed 7E calibration data. [Passing Link](https://github.com/passinglink/passinglink) was consulted for comparison only; no code from it is imported by 7G. TinyUSB HID documentation was consulted for control report semantics. Changes are AI-assisted; source attribution does not imply endorsement or proven console compatibility.

PS4 recognition experiment 7I: prepared-capture-only HID declarations reconstructed from the public 467-byte DS4 V1 report descriptor, [PS4 Developer Wiki, DS4-USB](https://www.psdevwiki.com/ps4/DS4-USB#HID_Report_Descriptor), using the existing OpenPuck/7G input descriptor prefix and independently expressed HID feature items (IDs, usage pages, usages and counts). The Android CTS CUH-ZCT1U fixture ([revision 2b3c2576be0](https://android.googlesource.com/platform/cts/+/2b3c2576be0/tests/tests/hardware/res/raw/sony_dualshock4_usb_register.json)) was consulted as an additional reference; that fixture has additional B1/B2 declarations and is not the selected 467-byte variant. No captured feature payloads, proprietary firmware, pairing secrets, authentication implementation or code from Passing Link is imported. Existing GP2040-CE MIT attributions remain applicable to the retained portions of the driver. Unsupported reports remain unsupported; declaring a feature is not implementing it.

7I configurator update: automatic capture and WebHID BOOTSEL request handling are independently implemented for OpenPuck. The existing Arduino-Pico bundled Pico SDK `reset_usb_boot(0,0)` ROM API is called via `pico/bootrom.h` (reference: https://github.com/raspberrypi/pico-sdk/blob/master/src/rp2_common/pico_bootrom/include/pico/bootrom.h). No SDK source, new dependency or third-party implementation is copied. Prior attributions remain unchanged.

PS4 recognition experiment 7J: the diagnostic USB identity and separate vendor feature collection follow [GP2040-CE v0.7.12, PS4Descriptors.h](https://github.com/OpenStickCommunity/GP2040-CE/blob/v0.7.12/headers/drivers/ps4/PS4Descriptors.h), copyright (c) 2024 OpenStickCommunity (gp2040-ce.info), MIT (see `LICENSE-GP2040-CE.txt`). Adapted the existing 7I HID declarations using the reference's capability report 0x03 and vendor collection, including F3; the 0x03 touchpad parameters and magic ID follow [PS4Driver.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/v0.7.12/src/drivers/ps4/PS4Driver.cpp), while capability flags and motion scales reflect OpenPuck's own implementation. OpenPuck strings, existing USB endpoint allocation, input builder and bounded callbacks are retained; this is not a full GP2040-CE driver port or an official Razer device. [dsremap protocol documentation](https://dsremap.readthedocs.io/en/latest/reverse.html#bluetooth-is-mandatory) and [GP2040-CE identification-mode documentation](https://gp2040-ce.info/web-configurator/menu-pages/settings/#additional-ps4-settings) explain the rationale. No Passing Link code, Bluetooth link keys, authentication credentials, or authentication implementation imported. No unsupported pairing or authentication reports are implemented in this experiment.

SC1 shared left-pad/joystick click: independently implemented normalization in the existing decoder, informed by the public [SDL Steam HID protocol handling](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_steam.c), which documents legacy controllers reporting the pad click when the joystick is pressed and the pad is inactive. No SDL code imported. The revised live controller illustration is original inline SVG, with no external assets.

- PS4 local provisioning: the three-file format is documented by [GP2040-CE](https://gp2040-ce.info/web-configurator/menu-pages/settings/). New WebHID framing, local WebCrypto validation and LittleFS storage are independently implemented for OpenPuck; no additional GP2040-CE code, credential material or cryptographic signing implementation is imported in this change.

Phase 8 experimental PS4 authentication: public protocol reference [GP2040-CE v0.7.12 PS4Auth.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/v0.7.12/src/drivers/ps4/PS4Auth.cpp) and [PS4Driver.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/v0.7.12/src/drivers/ps4/PS4Driver.cpp), MIT. Independently implemented bounded protocol state machine and integration; no full driver or credential material imported. Cryptographic operations use [BearSSL](https://www.bearssl.org/), copyright Thomas Pornin, MIT, as supplied by the existing pinned Arduino-Pico core. No new library installation or copied cryptographic source.


### Phase 8 — GP2040-CE authentication backend adaptation (2026-12-15)

`OpenPuck/ps4_auth_crypto.cpp` adapts the RSA key-mode initialization, nonce hashing, PSS signing and response-export sequence in [GP2040-CE, `src/drivers/ps4/PS4Auth.cpp`](https://github.com/OpenStickCommunity/GP2040-CE/blob/main/src/drivers/ps4/PS4Auth.cpp), public `main` snapshot consulted on 2026-12-15. Copyright (c) 2024 OpenStickCommunity (gp2040-ce.info) and (c) 2021 Jason Skuby (mytechtoybox.com); MIT terms retained in `LICENSE-GP2040-CE.txt`. The exact commit and the v0.7.12 source bytes could not be retrieved in this session; no fabricated commit or claim of an exact tagged import is made. Adaptations include the pre-existing local PKCS#8 storage, bounded input validation, error handling, hardware-seeded HMAC-DRBG in place of fixed-seed `rand()`, and a separate one-slot mailbox (`ps4_auth_mailbox.h`) for job/result ownership. The original OpenPuck USB-side framing and provisioning are retained; the former BearSSL authentication implementation and its blocking mutex are removed from the current backend. Other existing attribution entries are historical and remain applicable to their respective changes.

The selected dependency is [Mbed TLS 3.6.5](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.5), copyright The Mbed TLS Contributors, Apache-2.0 OR GPL-2.0-or-later as indicated in its upstream source headers. `tools/setup_mbedtls.py` obtains the official release archive, verifies its published SHA-256 `4a11f1777bb95bf4ad96721cac945a26e04bf19f57d905f241fe77ebeddf46d8`, copies selected unmodified cryptographic source modules and headers, and replaces only the copied configuration header with `tools/mbedtls_config.h`. It retains the upstream LICENSE and any NOTICE file present. This project-local dependency is not bundled as bytes in the initial source ZIP because the release archive was inaccessible from the authoring environment. No private credentials or proprietary firmware are included. Neither upstream project endorses this unofficial AI-assisted adaptation. No claim of console acceptance or release-ready security is made.

### Phase 9 — WebHID artwork and credits

Original Steam Controller 2015 black-theme PNG assets from [AL2009man / Gamepad Asset Pack](https://github.com/AL2009man/Gamepad-Asset-Pack), copyright (c) 2024 Al. Lopez, MIT. Original license retained at `web/assets/gamepad-asset-pack/LICENSE.txt`. The supplied main ZIP does not establish a Git commit; the asset manifest (`SOURCE.md`) records exact source paths and SHA-256 hashes. The WebUI embeds the original image bytes with independently authored layout and input bindings. The upstream README notes that some artwork derives from official sources and discourages use in commercial games; no additional trademark or third-party rights are claimed.

This is an unofficial experimental vibe-coded (AI-assisted) fork. LucaGhostX claims no credit for original projects or AI-generated code and accepts no responsibility for consequences of use to the extent permitted by law. Online use may violate game/platform rules and may result in suspension or bans. No anti-cheat compatibility or endorsement is claimed. See README and the visible WebUI disclaimer.

### Phase 9 — English UI, privacy and offline licenses

The WebUI contains direct links to [AL2009man](https://github.com/AL2009man) and the [Gamepad Asset Pack](https://github.com/AL2009man/Gamepad-Asset-Pack), as well as the original projects and other dependencies. `web/licenses/` preserves copies of bundled license files and supplies clearly labeled standard license texts for dependencies not vendored in the ZIP. Exact Mbed TLS release notices are retained by its setup script; exact SDK/library notices remain in the installed distribution. No network or browser storage is introduced. See README and the visible Privacy & Cookie Policy for hosting-specific data processing.

### Phase 11A movement references

Valve Steam Input documentation and user-provided local configurations and static binary-analysis
results, SC Controller, DS4MapperTest, Ynsta steamcontroller and PadForge
were consulted for behavioural comparison. The new velocity/response model
is independently implemented; no proprietary Valve code or binary and no
third-party movement implementation are included. See [research acknowledgements](docs/research-references.md) for public references; detailed development records are retained separately.

Revision 2 also cross-checks the user-supplied alternative firmware `steam-controller-open-firmware` for behavioural context; no code from it or any of the reference implementations is imported. The time-weighted launch and coast calibration are independent design choices.


Revision 4: additional reference analysis covered the supplied SC Controller
`scc/modifiers.py` and `scc/drivers/sc_dongle.py`, Ynsta `uinput.py` and
`__init__.py`, lilphil `aim.rs` and `trackpad.rs`, DS4MapperTest
`TouchpadMouseJoystick.cs`, and PadForge `SourceCoercion.cs`. The user-provided
Steam client binary was inspected for momentum-filter registration and usage;
its actual per-device runtime values and all equations are not established.
The new sequence gate, terminal-history selection and tests are independent
OpenPuck work. No reference implementation, code snippets or proprietary
binaries are distributed. README now consolidates the documented references
from the older phases as well; detailed historical provenance above remains
unchanged. Credits for the original work belong to the respective contributors.


### Phase 12 — R33 A01: inherited source notices and release verification

The supplied original OpenPuck archive was compared against R32: all 14
files under `OpenPuck/src/libxsm3/` (including LICENSE and NOTICE), the
repository LICENSE and the inherited XInput descriptor header are byte-identical.
The original libxsm3 NOTICE retains its ExCrypt copyright and BSD terms and
acknowledges cppDES and TinySHA1. The corresponding upstream permission
notices are additionally provided at [cppDES MIT](licenses/cppDES-MIT.txt)
([upstream](https://github.com/fffaraz/cppDES)) and
[TinySHA1 ISC](licenses/TinySHA1-ISC.txt)
([upstream](https://github.com/mohaps/TinySHA1)). These supplement, rather
than replace, the original attribution. Exact historical revisions of those
two acknowledged references are not established by the original snapshot;
no new implementation is imported.

The upstream XSM3 sources and their static material are retained under the
user's conservative preservation decision. Xbox console authentication
remains disabled in this port. Public upstream provenance does not by itself
establish permission to redistribute every underlying value or establish
whether that material is present in a linked firmware image. No user-supplied
authentication files or additional authentication material are included in
this change.

The WebUI license copies and embedded artwork were checked against their
local source files; the 14 artwork hashes also match the asset manifest.
No change to the WebUI or firmware is required for this source-notice update.

**Before publishing firmware binaries (Standard and Debug):**

- Preserve the exact corresponding source revision, dependency lock, build
  inputs and instructions and make the required corresponding source
  available under the applicable license terms.
- Collect the exact copyright, license and applicable NOTICE files for
  the installed Arduino-Pico package and components actually distributed
  in each build (including its SDK/USB dependencies, Pico PIO USB and Mbed
  TLS). The standard reference texts are not substitutes for those notices.
- Inspect the final ELF/link map for retained libxsm3 code and static
  material, and assess redistribution and any applicable LGPL source and
  relinking requirements for the actual linked firmware. Disabled runtime
  features do not prove absence from a binary. Resolve any remaining
  redistribution uncertainty before publishing affected artifacts.
- Keep private provisioning files, local development material and logs
  separate from published artifacts.

A01 source review is complete; final binary-distribution checks are deferred
to release preparation because the final binaries and installed toolchain
are not available in the audit environment. This is not a legal certification.
