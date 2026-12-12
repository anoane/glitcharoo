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
LIVE_PORT_SOURCE = $(SHAPE_DEV_SOURCE) fault/fi_hrtim_period_sequence.c \
                   fault/fi_hrtim_period_dma.c fault/fi_stm32_hrtim_period_dma.c \
                   fault/fi_pmbus.c fault/fi_mp2888b_vid.c fault/fi_pmbus_us.c \
                   fault/fi_pmbus_tick_plan.c fault/fi_pmbus_tick_runtime.c \
                   fault/fi_pmbus_board_a_clock.c fault/fi_pmbus_board_a_clock_stm32.c \
                   fault/fi_pmbus_board_a_port.c fault/fi_stm32_i2c1.c
LIVE_PORT_LDFLAGS = -nostdlib -Wl,-T,fault/board_a_fault.ld \
                    -Wl,-e,Reset_Handler -Wl,--gc-sections \
                    -Wl,--undefined=fi_stm32_hrtim_period_dma_arm \
                    -Wl,--undefined=fi_pmbus_tick_runtime_prepare \
                    -Wl,--undefined=fi_pmbus_tick_runtime_start \
                    -Wl,--undefined=fi_pmbus_tick_runtime_poll \
                    -Wl,--undefined=fi_pmbus_tick_runtime_cancel \
                    -Wl,--undefined=fi_stm32_i2c1_open \
                    -Wl,-Map,build/board-a-live-port.map -lgcc

.PHONY: all base check format-check compat-check us-dev shape-dev live-port

all: build/board-a-live-port.bin

base: build/board-a.bin

live-port: build/board-a-live-port.bin

build/board-a-live-port.elf: $(LIVE_PORT_SOURCE) fault/board_a_fault.ld \
                             include/compile_compat.h include/compat_bool.h waveform/lab.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DBOARD_A_FI_US_DEV=1 -DBOARD_A_FI_SHAPE_DEV=1 \
	    -DBOARD_A_FI_PERIOD_DMA=1 -DBOARD_A_FI_PMBUS=1 \
	    $(LIVE_PORT_SOURCE) $(LIVE_PORT_LDFLAGS) -o $@

build/board-a-live-port.bin: build/board-a-live-port.elf
	$(OBJCOPY) -O binary $< $@

build/board-a.elf: $(SOURCE) fault/board_a_fault.ld include/compile_compat.h \
                   include/compat_bool.h waveform/lab.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SOURCE) $(LDFLAGS) -o $@

build/board-a.bin: build/board-a.elf
	$(OBJCOPY) -O binary $< $@

# Legacy TIM3-only development image. The default combined image also includes
# these commands alongside the shape-grid and live-port preview modules.
us-dev: build/board-a-us-dev.bin

build/board-a-us-dev.elf: $(US_DEV_SOURCE) fault/board_a_fault.ld include/compile_compat.h \
                           include/compat_bool.h waveform/lab.h \
                           fault/fi_stm32_us_executor.h fault/fi_us_schedule.h fault/fi_plan.h \
                           fault/fi_us_campaign.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DBOARD_A_FI_US_DEV=1 $(US_DEV_SOURCE) $(US_DEV_LDFLAGS) -o $@

build/board-a-us-dev.bin: build/board-a-us-dev.elf
	$(OBJCOPY) -O binary $< $@

# Legacy shape-grid development image. The default combined image retains this
# feature set; keep this target for artifact comparison and recovery builds.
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
