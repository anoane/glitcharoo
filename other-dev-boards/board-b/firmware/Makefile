LLVM_BIN ?= /opt/homebrew/opt/llvm/bin
CC = $(LLVM_BIN)/clang
OBJCOPY = $(LLVM_BIN)/llvm-objcopy
CLANG_FORMAT = $(LLVM_BIN)/clang-format
CLANG_TIDY = $(LLVM_BIN)/clang-tidy
CPPCHECK ?= cppcheck
HOST_CC ?= cc
BOARD_A_FW = ../../../board-a/firmware
PLATFORM = $(BOARD_A_FW)/platform
WAVEFORM = $(BOARD_A_FW)/waveform
FAULT = $(BOARD_A_FW)/fault
VENDOR = $(BOARD_A_FW)/vendor
BOOL_HEADER = $(BOARD_A_FW)/include/compat_bool.h
INC = -I. -I$(PLATFORM) -I$(WAVEFORM) -I$(VENDOR)/cmsis_device_g4/Include -I$(VENDOR)/cmsis_core/CMSIS/Core/Include
CFLAGS = --target=arm-none-eabi -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -std=c11 -O2 -DFAST_CCM \
         -ffreestanding -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
         -Wall -Wextra -Werror -Wno-unused-parameter -DSTM32G474xx -DBAUD=921600 \
         -ffunction-sections -fdata-sections $(INC)
C89_CFLAGS = $(filter-out -std=c11,$(CFLAGS)) -std=c89 -pedantic-errors \
             -Dinline=__inline__ -D__PROGRAM_START=_start -Wdeclaration-after-statement
C89_HOST_CFLAGS = -std=c89 -pedantic-errors -O1 -g -Wall -Wextra -Werror \
                  -fsanitize=address,undefined -I. -I$(WAVEFORM)
COMMON = $(PLATFORM)/adc.c $(PLATFORM)/comp.c $(PLATFORM)/health.c $(PLATFORM)/hrpwm.c \
         $(PLATFORM)/inst.c $(PLATFORM)/log.c $(PLATFORM)/meter.c $(PLATFORM)/shape.c \
         $(PLATFORM)/sys.c $(PLATFORM)/uart.c
SRC = $(COMMON) $(WAVEFORM)/lab.c startup.c main.c acq_bridge.c acquisition.c \
      b_mode.c b_lease.c b_output.c b_target_sim.c playback.c runtime.c

all: build/weact_stm32g474ceu6_target_sim_dev-review.bin build/weact_stm32g474ceu6_target_sim_dev-app.bin

build/weact_stm32g474ceu6_target_sim_dev-review.elf: $(SRC) $(BOOL_HEADER) $(WAVEFORM)/lab.h acq_bridge.h acquisition.h b_mode.h b_lease.h b_target_sim.h playback.h connected_b_v61.ld
	mkdir -p build
	$(CC) $(CFLAGS) -nostdlib -fuse-ld=lld -Wl,-T,connected_b_v61.ld \
	  -Wl,--nmagic -Wl,--gc-sections -Wl,-Map,build/weact_stm32g474ceu6_target_sim_dev-review.map \
	  $(SRC) -o $@

build/weact_stm32g474ceu6_target_sim_dev-review.bin: build/weact_stm32g474ceu6_target_sim_dev-review.elf
	$(OBJCOPY) -O binary $< $@

build/weact_stm32g474ceu6_target_sim_dev-c89.elf: $(SRC) $(BOOL_HEADER) $(WAVEFORM)/lab.h acq_bridge.h acquisition.h b_mode.h b_lease.h b_target_sim.h playback.h connected_b_v61.ld
	mkdir -p build
	$(CC) $(C89_CFLAGS) -nostdlib -fuse-ld=lld -Wl,-T,connected_b_v61.ld \
	  -Wl,--nmagic -Wl,--gc-sections -Wl,-Map,build/weact_stm32g474ceu6_target_sim_dev-c89.map \
	  $(SRC) -o $@

check-c89: build/weact_stm32g474ceu6_target_sim_dev-c89.elf

build/weact_stm32g474ceu6_target_sim_dev-app.bin: build/weact_stm32g474ceu6_target_sim_dev-review.bin package.py ../mkimage.py ../tools/tester_update.py
	python3 package.py

build/test_policy: b_mode.c b_lease.c b_output.c tests/test_policy.c
	mkdir -p build
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	  -I. b_mode.c b_lease.c b_output.c tests/test_policy.c -o $@

build/test_acquisition: acquisition.c acquisition.h tests/test_acquisition.c
	mkdir -p build
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	  -I. acquisition.c tests/test_acquisition.c -o $@

build/test_dac_program: playback.c playback.h b_lease.c b_mode.c b_output.c tests/test_dac_program.c $(WAVEFORM)/lab.c $(WAVEFORM)/lab.h $(BOOL_HEADER)
	mkdir -p build
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	  -I. -I$(WAVEFORM) playback.c $(WAVEFORM)/lab.c b_lease.c b_mode.c b_output.c \
	  tests/test_dac_program.c -o $@

build/c89-playback.o: playback.c playback.h $(WAVEFORM)/lab.h $(BOOL_HEADER)
	@mkdir -p build
	$(HOST_CC) $(C89_HOST_CFLAGS) -c playback.c -o $@

build/c89-lab.o: $(WAVEFORM)/lab.c $(WAVEFORM)/lab.h $(BOOL_HEADER)
	@mkdir -p build
	$(HOST_CC) $(C89_HOST_CFLAGS) -c $(WAVEFORM)/lab.c -o $@

build/c89-b_lease.o: b_lease.c b_lease.h
	@mkdir -p build
	$(HOST_CC) $(C89_HOST_CFLAGS) -c b_lease.c -o $@

build/c89-b_mode.o: b_mode.c b_mode.h
	@mkdir -p build
	$(HOST_CC) $(C89_HOST_CFLAGS) -c b_mode.c -o $@

build/c89-b_output.o: b_output.c b_output.h
	@mkdir -p build
	$(HOST_CC) $(C89_HOST_CFLAGS) -c b_output.c -o $@

build/test_dac_program_c89: build/c89-playback.o build/c89-lab.o build/c89-b_lease.o \
                            build/c89-b_mode.o build/c89-b_output.o tests/test_dac_program.c
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	  -I. -I$(WAVEFORM) build/c89-playback.o build/c89-lab.o build/c89-b_lease.o \
	  build/c89-b_mode.o build/c89-b_output.o tests/test_dac_program.c -o $@

build/c89-acquisition.o: acquisition.c acquisition.h $(BOOL_HEADER)
	@mkdir -p build
	$(HOST_CC) $(C89_HOST_CFLAGS) -c acquisition.c -o $@

build/test_acquisition_c89: build/c89-acquisition.o tests/test_acquisition.c
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	  -I. build/c89-acquisition.o tests/test_acquisition.c -o $@

build/test_bool_abi_c89: tests/test_bool_abi.c playback.h acquisition.h $(WAVEFORM)/lab.h $(BOOL_HEADER)
	@mkdir -p build
	$(HOST_CC) -std=c89 -pedantic-errors -O1 -Wall -Wextra -Werror \
	  -I. -I$(WAVEFORM) tests/test_bool_abi.c -o $@

build/test_bool_abi_c11: tests/test_bool_abi.c playback.h acquisition.h $(WAVEFORM)/lab.h $(BOOL_HEADER)
	@mkdir -p build
	$(HOST_CC) -std=c11 -pedantic-errors -O1 -Wall -Wextra -Werror \
	  -I. -I$(WAVEFORM) tests/test_bool_abi.c -o $@

check-bool-abi: build/test_bool_abi_c89 build/test_bool_abi_c11
	./build/test_bool_abi_c89 > build/bool-abi-c89.txt
	./build/test_bool_abi_c11 > build/bool-abi-c11.txt
	cmp build/bool-abi-c89.txt build/bool-abi-c11.txt

check-bool-abi-target: tests/test_bool_abi_target.c playback.h acquisition.h $(WAVEFORM)/lab.h $(BOOL_HEADER)
	$(CC) $(C89_CFLAGS) -fsyntax-only tests/test_bool_abi_target.c
	$(CC) $(CFLAGS) -pedantic-errors -fsyntax-only tests/test_bool_abi_target.c

build/test_target_sim: b_target_sim.c b_target_sim.h tests/test_target_sim.c
	@mkdir -p build
	$(HOST_CC) -std=c89 -pedantic-errors -O1 -g -Wall -Wextra -Werror \
	  -fsanitize=address,undefined -I. b_target_sim.c tests/test_target_sim.c -o $@

build/test_target_campaign: b_target_sim.c b_target_sim.h tests/test_target_campaign.c \
                            $(FAULT)/fi_plan.c $(FAULT)/fi_sweep.c \
                            $(FAULT)/fi_campaign.c $(FAULT)/fi_pwm_pulse.c
	@mkdir -p build
	$(HOST_CC) -std=c89 -pedantic-errors -O1 -g -Wall -Wextra -Werror \
	  -Wconversion -Wsign-conversion -fsanitize=address,undefined -I. -I$(FAULT) \
	  b_target_sim.c $(FAULT)/fi_plan.c $(FAULT)/fi_sweep.c \
	  $(FAULT)/fi_campaign.c $(FAULT)/fi_pwm_pulse.c \
	  tests/test_target_campaign.c -o $@

check-style:
	$(CLANG_FORMAT) --dry-run --Werror b_target_sim.c b_target_sim.h tests/test_target_sim.c tests/test_target_campaign.c
	$(CLANG_FORMAT) --dry-run --Werror startup.c main.c acquisition.h playback.c playback.h \
	  tests/test_bool_abi.c tests/test_bool_abi_target.c $(WAVEFORM)/lab.c $(WAVEFORM)/lab.h \
	  $(BOOL_HEADER)
	$(CLANG_TIDY) b_target_sim.c tests/test_target_sim.c tests/test_target_campaign.c \
	  --checks='clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	  --warnings-as-errors='*' -- -std=c89 -pedantic-errors -I. -I$(FAULT)
	$(CPPCHECK) --enable=warning,style,performance,portability --std=c89 \
	  --error-exitcode=1 --suppress=missingIncludeSystem b_target_sim.c tests/test_target_sim.c tests/test_target_campaign.c
	$(CPPCHECK) --addon=misra --std=c89 --error-exitcode=1 \
	  --suppress=missingIncludeSystem --suppress=misra-c2012-8.7 b_target_sim.c

check: check-style check-c89 check-bool-abi check-bool-abi-target build/test_policy build/test_acquisition build/test_acquisition_c89 build/test_dac_program build/test_dac_program_c89 build/test_target_sim build/test_target_campaign
	ASAN_OPTIONS=detect_leaks=0 ./build/test_policy
	ASAN_OPTIONS=detect_leaks=0 ./build/test_acquisition
	ASAN_OPTIONS=detect_leaks=0 ./build/test_acquisition_c89
	ASAN_OPTIONS=detect_leaks=0 ./build/test_dac_program
	ASAN_OPTIONS=detect_leaks=0 ./build/test_dac_program_c89
	ASAN_OPTIONS=detect_leaks=0 ./build/test_target_sim
	ASAN_OPTIONS=detect_leaks=0 ./build/test_target_campaign
	$(MAKE) -C $(WAVEFORM) check

.PHONY: all check check-style check-c89 check-bool-abi check-bool-abi-target
