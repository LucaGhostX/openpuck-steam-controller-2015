.DEFAULT_GOAL := build
CLI ?= arduino-cli
PYTHON ?= python3
FQBN := rp2040:rp2040:rpipico:freq=120,usbstack=tinyusb,flash=2097152_65536
EXTRA_FLAGS ?=
LINK_FLAGS := -Wl,--wrap=tud_vendor_control_xfer_cb -Wl,--wrap=tud_descriptor_string_cb
PS4_LOG ?= 1
# Standard excludes captures, not the WebHID / PS4 feature stack.
DIAGNOSTICS ?= 1
ifeq ($(DIAGNOSTICS),0)
EXTRA_FLAGS += -DPORT_NO_DIAGNOSTICS=1
endif
ifeq ($(PS4_LOG),1)
EXTRA_FLAGS += -DPORT_PS4_LOG=1
LINK_FLAGS += -Wl,--wrap=dcd_event_handler
CRYPTO_ARGS := --library "$(CURDIR)/third_party/OpenPuckMbedTLS"
else
CHECK_ARGS := --without-mbedtls
endif
CLANG_FORMAT ?= clang-format-18
FORMAT_FILES := $(shell find OpenPuck tests \( -name '*.cpp' -o -name '*.h' -o -name '*.ino' \) -not -path 'OpenPuck/src/libxsm3/*')
.PHONY: build check-dependencies test check format
check-dependencies:
	$(PYTHON) tools/check_dependencies.py --cli "$(CLI)" $(CHECK_ARGS)
build:
	mkdir -p build
	rm -f build/OpenPuck.uf2 build/OpenPuck.ino.uf2
	$(PYTHON) tools/check_dependencies.py --cli "$(CLI)" $(CHECK_ARGS)
	"$(CLI)" compile $(CRYPTO_ARGS) --fqbn $(FQBN) --build-path build --build-property 'build.extra_flags=$(EXTRA_FLAGS)' --build-property 'compiler.c.elf.extra_flags=$(LINK_FLAGS)' OpenPuck
	mv build/OpenPuck.ino.uf2 build/OpenPuck.uf2
	wc -c build/OpenPuck.uf2
test:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -IOpenPuck tests/final_contract_test.cpp -o build/final_contract_test
	build/final_contract_test
	$(PYTHON) tests/build_dependencies_test.py
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -IOpenPuck tests/battery_test.cpp -o build/battery_test
	./build/battery_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -Itests/host_mock -IOpenPuck tests/input_state_test.cpp OpenPuck/input_state.cpp -o build/input_state_test
	./build/input_state_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_BOOT_MODE=7 -DPORT_FORCE_MODE=7 -Itests/config_mock -IOpenPuck tests/config_mode_test.cpp OpenPuck/config.cpp -o build/config_mode_test
	./build/config_mode_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -IOpenPuck tests/pad_haptics_test.cpp -o build/pad_haptics_test
	./build/pad_haptics_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -IOpenPuck tests/steam2015_test.cpp OpenPuck/steam2015.cpp -o build/steam2015_test
	./build/steam2015_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -DOPENPUCK_M04C_FALLBACK -IOpenPuck tests/steam2015_test.cpp OpenPuck/steam2015.cpp -o build/steam2015_fallback_test
	./build/steam2015_fallback_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -DOPENPUCK_M04C_FALLBACK -Itests/host_mock -IOpenPuck tests/steam_host_test.cpp OpenPuck/steam_host.cpp OpenPuck/steam2015.cpp OpenPuck/pad_trace.cpp -o build/steam_host_test
	./build/steam_host_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -Itests/host_mock -IOpenPuck tests/steam_host_test.cpp OpenPuck/steam_host.cpp OpenPuck/steam2015.cpp OpenPuck/pad_trace.cpp -o build/steam_host_m06_test
	./build/steam_host_m06_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -Itests/gamecube_mock -IOpenPuck tests/gamecube_test.cpp OpenPuck/mode_gamecube.cpp -o build/gamecube_test
	./build/gamecube_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -IOpenPuck tests/ps_touch_test.cpp OpenPuck/gamepad_util.cpp OpenPuck/steam2015.cpp -o build/ps_touch_test
	./build/ps_touch_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -Itests/ds4_mock -IOpenPuck tests/ds4_features_test.cpp OpenPuck/mode_hidgyro.cpp OpenPuck/gamepad_util.cpp -o build/ds4_features_test
	./build/ds4_features_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -Itests/ps4_log_mock -IOpenPuck tests/ps4_log_test.cpp tests/ps4_auth_mock.cpp OpenPuck/ps4_log.cpp OpenPuck/pad_trace.cpp -o build/ps4_log_test
	./build/ps4_log_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -Itests/ds4_mock -Itests/ps4_log_mock -IOpenPuck tests/ds4_features_test.cpp OpenPuck/mode_hidgyro.cpp OpenPuck/gamepad_util.cpp OpenPuck/ps4_log.cpp OpenPuck/pad_trace.cpp tests/ps4_auth_mock.cpp -o build/ds4_webhid_test
	./build/ds4_webhid_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -IOpenPuck tests/ps4_auth_test.cpp -o build/ps4_auth_test
	./build/ps4_auth_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -pthread -IOpenPuck tests/ps4_auth_mailbox_test.cpp -o build/ps4_auth_mailbox_test
	./build/ps4_auth_mailbox_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -Itests/ds4_mock -IOpenPuck tests/usb_tx_trace_test.cpp OpenPuck/usb_tx.cpp OpenPuck/pad_trace.cpp -o build/usb_tx_trace_test
	./build/usb_tx_trace_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -Itests/ps4_log_mock -IOpenPuck tests/diagnostic_buffers_test.cpp tests/ps4_auth_mock.cpp OpenPuck/ps4_log.cpp OpenPuck/pad_trace.cpp -o build/diagnostic_buffers_test
	./build/diagnostic_buffers_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -DPORT_NO_DIAGNOSTICS=1 -Itests/ps4_log_mock -IOpenPuck tests/diagnostic_buffers_test.cpp tests/ps4_auth_mock.cpp OpenPuck/ps4_log.cpp OpenPuck/pad_trace.cpp -o build/standard_diagnostics_test
	./build/standard_diagnostics_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -DPORT_NO_DIAGNOSTICS=1 -IOpenPuck tests/steam2015_test.cpp OpenPuck/steam2015.cpp -o build/standard_steam2015_test
	./build/standard_steam2015_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -DPORT_NO_DIAGNOSTICS=1 -Itests/host_mock -IOpenPuck tests/steam_host_test.cpp OpenPuck/steam_host.cpp OpenPuck/steam2015.cpp OpenPuck/pad_trace.cpp -o build/standard_steam_host_test
	./build/standard_steam_host_test
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -DPORT_PS4_LOG=1 -DPORT_NO_DIAGNOSTICS=1 -Itests/ds4_mock -Itests/ps4_log_mock -IOpenPuck tests/ds4_features_test.cpp OpenPuck/mode_hidgyro.cpp OpenPuck/gamepad_util.cpp OpenPuck/ps4_log.cpp OpenPuck/pad_trace.cpp tests/ps4_auth_mock.cpp -o build/standard_ds4_test
	./build/standard_ds4_test
	python3 tools/generate-webui.py --check
	node tests/ps4_log_web_test.cjs
	node tests/web_pages_test.cjs
check: test
format:
	$(CLANG_FORMAT) -i $(FORMAT_FILES)
