CROSS_COMPILE ?= arm-none-eabi-
HOST_CC ?= clang
CC = $(CROSS_COMPILE)gcc
OBJCOPY = $(CROSS_COMPILE)objcopy

INCLUDES = -Iinclude -Iplatform -Iwaveform -Icontrol -Ifault \
           -isystem vendor/cmsis_device_g4/Include \
           -isystem vendor/cmsis_core/CMSIS/Core/Include
CFLAGS = -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -std=c89 \
         -pedantic-errors -Dinline=__inline__ -D__PROGRAM_START=_start \
         -Os -ffreestanding -fno-builtin -Wall -Wextra -Werror \
         -Wdeclaration-after-statement -Wno-unused-parameter \
         -DSTM32G474xx -DUART_ON_BUS -DBAUD=921600u \
         -DFI_CLONE_SYNC_PROFILE -ffunction-sections -fdata-sections \
         $(INCLUDES)
LDFLAGS = -nostdlib -Wl,-T,fault/board_a_fault.ld \
          -Wl,-e,Reset_Handler -Wl,--gc-sections \
          -Wl,-Map,build/board-a.map -lgcc
US_DEV_LDFLAGS = -nostdlib -Wl,-T,fault/board_a_fault.ld \
                 -Wl,-e,Reset_Handler -Wl,--gc-sections \
                 -Wl,-Map,build/board-a-us-dev.map -lgcc
PLATFORM = $(wildcard platform/*.c)
CONTROL = control/duty.c control/profile.c control/protocol.c \
          control/session.c control/table.c
FAULT = fault/fi_plan.c fault/fi_replay.c fault/fi_follow.c fault/fi_diag.c \
        fault/fi_ram_record_store.c fault/fi_analog.c \
        fault/fi_stm32_dac.c fault/fi_sweep.c fault/fi_campaign.c \
        fault/fi_journal.c fault/fi_store.c fault/fi_config.c \
        fault/fi_stm32_flash.c fault/fi_pwm_pulse.c fault/fi_clone_train.c \
        fault/fi_train_log.c fault/fi_clone_sweep.c fault/fi_stm32_pwm_high.c
FAULT += fault/fi_sense_condition.c fault/fi_pwm_sequence.c fault/fi_trigger_rules.c \
         fault/fi_response_rules.c
SOURCE = app/main.c $(CONTROL) waveform/playback.c $(FAULT) $(PLATFORM)
US_DEV_SOURCE = $(SOURCE) fault/fi_us_schedule.c fault/fi_stm32_us_executor.c \
                fault/fi_us_campaign.c
SHAPE_DEV_SOURCE = $(US_DEV_SOURCE) fault/fi_shape_compile.c fault/fi_shape_campaign.c \
                   fault/fi_shape_sweep.c
SHAPE_DEV_LDFLAGS = -nostdlib -Wl,-T,fault/board_a_fault.ld \
                   -Wl,-e,Reset_Handler -Wl,--gc-sections \
                   -Wl,-Map,build/board-a-shape-dev.map -lgcc

.PHONY: all check format-check compat-check us-dev shape-dev

all: build/board-a.bin

build/board-a.elf: $(SOURCE) fault/board_a_fault.ld include/compile_compat.h \
                   include/compat_bool.h waveform/lab.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SOURCE) $(LDFLAGS) -o $@

build/board-a.bin: build/board-a.elf
	$(OBJCOPY) -O binary $< $@

# Source-only development image. The default target and installed image do not
# include TIM3 actuation or its UART commands.
us-dev: build/board-a-us-dev.bin

build/board-a-us-dev.elf: $(US_DEV_SOURCE) fault/board_a_fault.ld include/compile_compat.h \
                           include/compat_bool.h waveform/lab.h \
                           fault/fi_stm32_us_executor.h fault/fi_us_schedule.h fault/fi_plan.h \
                           fault/fi_us_campaign.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DBOARD_A_FI_US_DEV=1 $(US_DEV_SOURCE) $(US_DEV_LDFLAGS) -o $@

build/board-a-us-dev.bin: build/board-a-us-dev.elf
	$(OBJCOPY) -O binary $< $@

# Separate source-only opt-in. The reviewed us-dev binary and its flags are
# intentionally unchanged; this target must pass independent review first.
shape-dev: build/board-a-shape-dev.bin

build/board-a-shape-dev.elf: $(SHAPE_DEV_SOURCE) fault/board_a_fault.ld \
                             include/compile_compat.h include/compat_bool.h waveform/lab.h \
                             fault/fi_shape_compile.h fault/fi_shape_campaign.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DBOARD_A_FI_US_DEV=1 -DBOARD_A_FI_SHAPE_DEV=1 \
	    $(SHAPE_DEV_SOURCE) $(SHAPE_DEV_LDFLAGS) -o $@

build/board-a-shape-dev.bin: build/board-a-shape-dev.elf
	$(OBJCOPY) -O binary $< $@

format-check:
	clang-format --dry-run --Werror app/main.c include/compile_compat.h include/compat_bool.h \
		include/tests/test_compile_compat.c \
		platform/adc.c platform/log.c platform/health.c platform/comp.c platform/startup.c \
		platform/uart.c platform/tests/test_uart_receive.c \
		platform/bsp.h \
		platform/tests/test_adc_timeout.c

compat-check:
	$(HOST_CC) -std=c89 -pedantic-errors -Wall -Wextra -Werror -fsyntax-only \
		-Iinclude include/tests/test_compile_compat.c
	$(HOST_CC) -std=c89 -pedantic-errors -Wall -Wextra -Werror -fsyntax-only \
		-DBOARD_A_ASSERT_NEGATIVE_TEST -Iinclude include/tests/test_compile_compat.c
	$(HOST_CC) -std=c11 -pedantic-errors -Wall -Wextra -Werror -fsyntax-only \
		-Iinclude include/tests/test_compile_compat.c
	! $(HOST_CC) -std=c11 -pedantic-errors -Wall -Wextra -Werror -fsyntax-only \
		-DBOARD_A_ASSERT_NEGATIVE_TEST -Iinclude include/tests/test_compile_compat.c \
		>/dev/null 2>&1

check: format-check compat-check
	$(MAKE) -C platform/tests check
	$(MAKE) -C fault quality
	$(MAKE) -C control check
	$(MAKE) -C waveform check
