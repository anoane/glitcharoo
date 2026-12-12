ARM_PREFIX ?= arm-none-eabi-
PYTHON ?= python3

.PHONY: firmware firmware-check core-quality host-tests pico-native verify check

firmware:
	$(MAKE) -C board-a/firmware CROSS_COMPILE=$(ARM_PREFIX)

firmware-check: firmware
	$(MAKE) -C board-a/firmware check

core-quality:
	$(MAKE) -C board-a/firmware/fault quality

host-tests:
	PYTHONPATH=. $(PYTHON) -m pytest -q board_a_host/tests

pico-native:
	sh other-dev-boards/pico2/test_native_v78.sh

verify:
	$(PYTHON) qualification/verify_release.py

check: firmware-check host-tests pico-native verify
