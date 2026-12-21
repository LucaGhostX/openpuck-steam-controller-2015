# Upstream scope and excluded components

English | [Italiano](upstream-scope.it.md) · [README](../README.md)

This fork targets the original Steam Controller (2015) through its USB dongle on Raspberry Pi Pico (RP2040). The original OpenPuck targets different hardware and controller generations. The port does not aim for feature parity with upstream.

| Original component | Status in this RP2040 fork |
|---|---|
| nRF52840 board support, proprietary radio link, pairing/bond storage, RF diagnostics and radio tools | Not ported; controller communication uses the original USB dongle instead. |
| ReversePuck firmware and host utilities, pairing TUI and RF sniffer | Not ported; separate upstream tools for the original radio hardware. |
| Independent Lizard mode and wake HID | Not ported. The configurable trackpad modes in this fork are separate features. |
| Experimental PS5 console authentication (upstream mode 13) | Not ported or validated on RP2040. The upstream implementation uses an external USB host and authentication adapter; this fork has no PS5 console support. The retained DualSense emulation code is a separate, disabled mode. |
| Original WebUSB configurator, board-specific diagnostics, update and power-management utilities | Not ported as-is. The fork uses its own WebHID interface, build process and diagnostics. |
| Original workflow, development documentation and platform-specific tests | Not carried over as-is; the fork has its own build instructions and tests. |

## Original sources and potential future work

The port was based on [OpenPuck at commit `512a406e4749ee31b8887f57ad2f9160d89e9e80`](https://github.com/safijari/openpuck/tree/512a406e4749ee31b8887f57ad2f9160d89e9e80). The original sources, documentation (including [PS5 console mode](https://github.com/safijari/openpuck/blob/512a406e4749ee31b8887f57ad2f9160d89e9e80/docs/PS5_AUTH.md)) and tools remain available in the upstream history. Their absence from this fork does not mean they have been removed from the original project.

A future experimental branch may adapt selected components if suitable hardware and validation become available. They must be reviewed against the RP2040 architecture and current firmware before integration; copying the original files back into this branch is not a supported upgrade path. No PS5 implementation or other port is currently promised.

Original authorship and license terms remain applicable. See [NOTICE](../NOTICE.md) and [LICENSE](../LICENSE).
