HOST_CC ?= cc
ARM_CC ?= clang
CFLAGS = -std=c89 -pedantic-errors -O1 -g -Wall -Wextra -Werror \
         -Wconversion -Wsign-conversion -fsanitize=address,undefined
ARM_CFLAGS = -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb \
             -mfloat-abi=soft -std=c89 \
             -pedantic-errors -Os -ffreestanding -fno-builtin \
             -Wall -Wextra -Werror -Wconversion -Wsign-conversion \
             -fstack-usage -I.
CORE = fi_plan fi_us_schedule fi_us_campaign fi_shape_compile fi_shape_campaign fi_shape_sweep fi_journal fi_sweep fi_campaign fi_adaptive fi_pattern fi_analog fi_sense_dac_replay fi_pmbus fi_mp2888b_vid fi_pmbus_profile_guard fi_pmbus_us fi_pmbus_tick_plan fi_pmbus_tick_runtime fi_pmbus_actuator fi_pmbus_runtime fi_hrtim_period_sequence fi_replay fi_follow fi_diag fi_ram_record_store fi_pwm_input fi_pwm_pulse fi_clone_train fi_clone_sweep fi_train_log fi_store fi_config fi_sense_condition fi_pwm_sequence fi_trigger_rules fi_response_rules
CORE += fi_hrtim_period_dma fi_pmbus_board_a_clock fi_pmbus_board_a_port
ARM_OBJECTS = $(addprefix build/,$(addsuffix .arm.o,$(CORE)))
HW_OBJECTS = build/fi_stm32_flash.arm.o build/fi_stm32_dac.arm.o build/fi_stm32_i2c1.arm.o build/fi_pmbus_i2c1_adapter.arm.o build/fi_stm32_pwm_high.arm.o build/fi_stm32_us_executor.arm.o build/fi_stm32_hrtim_period_dma.arm.o build/fi_pmbus_board_a_clock_stm32.arm.o
FORMAT_FILES = $(addsuffix .c,$(CORE)) $(addsuffix .h,$(CORE)) \
               $(addprefix tests/test_,$(addsuffix .c,$(CORE))) \
               fi_stm32_hrtim_period_dma.c fi_stm32_hrtim_period_dma.h \
               fi_pmbus_board_a_clock_stm32.c tests/fi_stm32_hrtim_period_dma_fake.h \
               tests/test_fi_stm32_hrtim_period_dma.c \
               fi_stm32_flash.c fi_stm32_flash.h fi_stm32_dac.c fi_stm32_dac.h \
               fi_stm32_i2c1.c fi_stm32_i2c1.h fi_pmbus_i2c1_adapter.c fi_pmbus_i2c1_adapter.h fi_stm32_pwm_high.c fi_stm32_pwm_high.h tests/stm32g474xx.h \
               fi_stm32_us_executor.c fi_stm32_us_executor.h tests/test_fi_stm32_us_executor.c \
               tests/test_fi_stm32_i2c1.c ../platform/parse_i32.h tests/test_parse_i32.c \
               simulation/test_roles.c tests/test_fi_campaign_provider.c

all: build/test_fi_plan build/test_fi_us_schedule build/test_fi_us_campaign build/test_fi_shape_compile build/test_fi_shape_sweep build/test_fi_sense_dac_replay build/test_fi_stm32_us_executor build/test_fi_journal build/test_fi_sweep build/test_fi_campaign build/test_fi_campaign_provider build/test_fi_adaptive build/test_fi_pattern build/test_fi_analog build/test_fi_pmbus build/test_fi_mp2888b_vid build/test_fi_pmbus_profile_guard build/test_fi_pmbus_us build/test_fi_pmbus_actuator build/test_fi_pmbus_runtime build/test_fi_hrtim_period_sequence build/test_fi_replay build/test_fi_follow build/test_fi_diag build/test_fi_ram_record_store build/test_fi_pwm_input build/test_fi_pwm_pulse build/test_fi_clone_train build/test_fi_clone_sweep build/test_fi_train_log build/test_fi_store build/test_fi_config build/test_fi_sense_condition build/test_fi_pwm_sequence build/test_fi_trigger_rules build/test_fi_response_rules build/test_parse_i32 build/test_fi_stm32_i2c1

all: build/test_fi_pmbus_tick_plan build/test_fi_pmbus_tick_runtime
all: build/test_fi_hrtim_period_dma build/test_fi_stm32_hrtim_period_dma \
     build/test_fi_pmbus_board_a_clock build/test_fi_pmbus_board_a_port

build/test_fi_hrtim_period_dma: fi_hrtim_period_dma.c fi_hrtim_period_dma.h fi_hrtim_period_sequence.c fi_hrtim_period_sequence.h tests/test_fi_hrtim_period_dma.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_hrtim_period_dma.c fi_hrtim_period_sequence.c \
	    tests/test_fi_hrtim_period_dma.c -o $@

build/test_fi_stm32_hrtim_period_dma: fi_stm32_hrtim_period_dma.c fi_stm32_hrtim_period_dma.h fi_hrtim_period_dma.c fi_hrtim_period_sequence.c tests/fi_stm32_hrtim_period_dma_fake.h tests/test_fi_stm32_hrtim_period_dma.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -DFI_STM32_HRTIM_DMA_TEST -I. -Itests \
	    fi_stm32_hrtim_period_dma.c fi_hrtim_period_dma.c fi_hrtim_period_sequence.c \
	    tests/test_fi_stm32_hrtim_period_dma.c -o $@

build/test_fi_pmbus_board_a_clock: fi_pmbus_board_a_clock.c fi_pmbus_board_a_clock.h tests/test_fi_pmbus_board_a_clock.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_board_a_clock.c \
	    tests/test_fi_pmbus_board_a_clock.c -o $@

build/test_fi_pmbus_board_a_port: fi_pmbus_board_a_port.c fi_pmbus_board_a_port.h fi_pmbus_board_a_clock.c fi_pmbus_tick_runtime.c fi_pmbus_tick_plan.c fi_pmbus_us.c fi_mp2888b_vid.c fi_pmbus.c tests/test_fi_pmbus_board_a_port.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_board_a_port.c fi_pmbus_board_a_clock.c \
	    fi_pmbus_tick_runtime.c fi_pmbus_tick_plan.c fi_pmbus_us.c fi_mp2888b_vid.c \
	    fi_pmbus.c tests/test_fi_pmbus_board_a_port.c -o $@

build/test_fi_shape_compile: fi_shape_compile.c fi_shape_compile.h fi_us_schedule.c fi_us_schedule.h fi_plan.c fi_plan.h fi_stm32_us_executor.h tests/test_fi_shape_compile.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_shape_compile.c fi_us_schedule.c fi_plan.c \
	    tests/test_fi_shape_compile.c -o $@

build/test_fi_shape_campaign: fi_shape_campaign.c fi_shape_campaign.h fi_shape_compile.c fi_shape_compile.h fi_us_schedule.c fi_us_schedule.h fi_plan.c fi_plan.h tests/test_fi_shape_campaign.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_shape_campaign.c fi_shape_compile.c fi_us_schedule.c fi_plan.c \
	    tests/test_fi_shape_campaign.c -o $@

build/test_fi_shape_sweep: fi_shape_sweep.c fi_shape_sweep.h fi_shape_campaign.c fi_shape_campaign.h fi_shape_compile.c fi_shape_compile.h fi_us_schedule.c fi_us_schedule.h fi_plan.c fi_plan.h fi_config.h tests/test_fi_shape_sweep.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_shape_sweep.c fi_shape_campaign.c fi_shape_compile.c \
	    fi_us_schedule.c fi_plan.c tests/test_fi_shape_sweep.c -o $@

build/test_fi_sense_dac_replay: fi_sense_dac_replay.c fi_sense_dac_replay.h fi_analog.c fi_analog.h tests/test_fi_sense_dac_replay.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_sense_dac_replay.c fi_analog.c \
	    tests/test_fi_sense_dac_replay.c -o $@

build/test_fi_us_campaign: fi_us_campaign.c fi_us_campaign.h fi_us_schedule.c fi_plan.c fi_sweep.c fi_response_rules.c tests/test_fi_us_campaign.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_us_campaign.c fi_us_schedule.c fi_plan.c fi_sweep.c fi_response_rules.c \
	    tests/test_fi_us_campaign.c -o $@

build/test_fi_adaptive: fi_adaptive.c fi_adaptive.h fi_campaign.c fi_campaign.h fi_sweep.c fi_plan.c fi_us_schedule.c fi_trigger_rules.c fi_response_rules.c tests/test_fi_adaptive.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_adaptive.c fi_campaign.c fi_sweep.c fi_plan.c \
	    fi_us_schedule.c fi_trigger_rules.c fi_response_rules.c tests/test_fi_adaptive.c -o $@

build/test_fi_us_schedule: fi_us_schedule.c fi_us_schedule.h fi_plan.c fi_plan.h tests/test_fi_us_schedule.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_us_schedule.c fi_plan.c tests/test_fi_us_schedule.c -o $@

build/test_fi_stm32_us_executor: fi_stm32_us_executor.c fi_stm32_us_executor.h fi_trigger_rules.h fi_us_schedule.c fi_plan.c tests/stm32g474xx.h tests/test_fi_stm32_us_executor.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -Itests -I. fi_stm32_us_executor.c fi_us_schedule.c fi_plan.c tests/test_fi_stm32_us_executor.c -o $@

build/test_fi_ram_record_store: fi_ram_record_store.c fi_ram_record_store.h fi_journal.c fi_journal.h tests/test_fi_ram_record_store.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_ram_record_store.c fi_journal.c tests/test_fi_ram_record_store.c -o $@

build/test_fi_diag: fi_diag.c fi_diag.h tests/test_fi_diag.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_diag.c tests/test_fi_diag.c -o $@

build/test_fi_follow: fi_follow.c fi_follow.h fi_replay.h tests/test_fi_follow.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_follow.c tests/test_fi_follow.c -o $@

build/test_fi_response_rules: fi_response_rules.c fi_response_rules.h tests/test_fi_response_rules.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_response_rules.c tests/test_fi_response_rules.c -o $@

build/test_fi_trigger_rules: fi_trigger_rules.c fi_trigger_rules.h tests/test_fi_trigger_rules.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_trigger_rules.c tests/test_fi_trigger_rules.c -o $@

build/test_fi_pwm_sequence: fi_pwm_sequence.c fi_pwm_sequence.h tests/test_fi_pwm_sequence.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pwm_sequence.c tests/test_fi_pwm_sequence.c -o $@

build/test_role_simulation: simulation/test_roles.c fi_pwm_sequence.c fi_clone_train.c \
                            fi_clone_sweep.c fi_sense_condition.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pwm_sequence.c fi_clone_train.c \
	    fi_clone_sweep.c fi_sense_condition.c simulation/test_roles.c -o $@

build/test_fi_sense_condition: fi_sense_condition.c fi_sense_condition.h tests/test_fi_sense_condition.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_sense_condition.c tests/test_fi_sense_condition.c -o $@

build/test_parse_i32: ../platform/parse_i32.h tests/test_parse_i32.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) tests/test_parse_i32.c -o $@

build/test_fi_stm32_i2c1: fi_stm32_i2c1.c fi_stm32_i2c1.h tests/stm32g474xx.h tests/test_fi_stm32_i2c1.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -Itests -I. fi_stm32_i2c1.c tests/test_fi_stm32_i2c1.c -o $@

build/test_fi_plan: fi_plan.c fi_plan.h tests/test_fi_plan.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_plan.c tests/test_fi_plan.c -o $@

build/test_fi_journal: fi_journal.c fi_journal.h tests/test_fi_journal.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_journal.c tests/test_fi_journal.c -o $@

build/test_fi_sweep: fi_sweep.c fi_sweep.h fi_plan.c fi_plan.h tests/test_fi_sweep.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_sweep.c fi_plan.c tests/test_fi_sweep.c -o $@

build/test_fi_campaign: fi_campaign.c fi_campaign.h fi_sweep.c fi_sweep.h fi_plan.c fi_plan.h fi_journal.h tests/test_fi_campaign.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_campaign.c fi_sweep.c fi_plan.c tests/test_fi_campaign.c -o $@

build/test_fi_campaign_provider: fi_campaign.c fi_campaign.h fi_shape_sweep.c fi_shape_sweep.h fi_shape_campaign.c fi_shape_campaign.h fi_shape_compile.c fi_shape_compile.h fi_us_schedule.c fi_us_schedule.h fi_sweep.c fi_sweep.h fi_plan.c fi_plan.h fi_journal.h tests/test_fi_campaign_provider.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_campaign.c fi_shape_sweep.c fi_shape_campaign.c \
	    fi_shape_compile.c fi_us_schedule.c fi_sweep.c fi_plan.c \
	    tests/test_fi_campaign_provider.c -o $@

build/test_fi_pattern: fi_pattern.c fi_pattern.h tests/test_fi_pattern.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pattern.c tests/test_fi_pattern.c -o $@

build/test_fi_analog: fi_analog.c fi_analog.h tests/test_fi_analog.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_analog.c tests/test_fi_analog.c -o $@

build/test_fi_pmbus: fi_pmbus.c fi_pmbus.h tests/test_fi_pmbus.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus.c tests/test_fi_pmbus.c -o $@

build/test_fi_mp2888b_vid: fi_mp2888b_vid.c fi_mp2888b_vid.h fi_pmbus.c fi_pmbus.h tests/test_fi_mp2888b_vid.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_mp2888b_vid.c fi_pmbus.c tests/test_fi_mp2888b_vid.c -o $@

build/test_fi_pmbus_profile_guard: fi_pmbus_profile_guard.c fi_pmbus_profile_guard.h fi_pmbus.c fi_pmbus.h tests/test_fi_pmbus_profile_guard.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_profile_guard.c fi_pmbus.c tests/test_fi_pmbus_profile_guard.c -o $@

build/test_fi_pmbus_us: fi_pmbus_us.c fi_pmbus_us.h fi_mp2888b_vid.c fi_mp2888b_vid.h fi_pmbus.c fi_pmbus.h tests/test_fi_pmbus_us.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_us.c fi_mp2888b_vid.c fi_pmbus.c tests/test_fi_pmbus_us.c -o $@

build/test_fi_pmbus_tick_plan: fi_pmbus_tick_plan.c fi_pmbus_tick_plan.h fi_pmbus_us.h tests/test_fi_pmbus_tick_plan.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_tick_plan.c tests/test_fi_pmbus_tick_plan.c -o $@

build/test_fi_pmbus_tick_runtime: fi_pmbus_tick_runtime.c fi_pmbus_tick_runtime.h fi_pmbus_tick_plan.c fi_pmbus_tick_plan.h fi_pmbus_us.c fi_pmbus_us.h fi_mp2888b_vid.c fi_mp2888b_vid.h fi_pmbus.c fi_pmbus.h tests/test_fi_pmbus_tick_runtime.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_tick_runtime.c fi_pmbus_tick_plan.c \
	    fi_pmbus_us.c fi_mp2888b_vid.c fi_pmbus.c \
	    tests/test_fi_pmbus_tick_runtime.c -o $@

build/test_fi_pmbus_actuator: fi_pmbus_actuator.c fi_pmbus_actuator.h fi_pmbus.c fi_pmbus.h fi_stm32_i2c1.h tests/test_fi_pmbus_actuator.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_actuator.c fi_pmbus.c tests/test_fi_pmbus_actuator.c -o $@

build/test_fi_pmbus_runtime: fi_pmbus_runtime.c fi_pmbus_runtime.h fi_pmbus_actuator.c fi_pmbus_actuator.h fi_pmbus.c fi_pmbus.h tests/test_fi_pmbus_runtime.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pmbus_runtime.c fi_pmbus_actuator.c fi_pmbus.c \
	    tests/test_fi_pmbus_runtime.c -o $@

build/test_fi_hrtim_period_sequence: fi_hrtim_period_sequence.c fi_hrtim_period_sequence.h ../control/duty.c ../control/duty.h ../waveform/playback.h tests/test_fi_hrtim_period_sequence.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. -I../waveform fi_hrtim_period_sequence.c ../control/duty.c \
	    tests/test_fi_hrtim_period_sequence.c -o $@

build/test_fi_replay: fi_replay.c fi_replay.h fi_plan.c fi_plan.h tests/test_fi_replay.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_replay.c fi_plan.c tests/test_fi_replay.c -o $@

build/test_fi_pwm_input: fi_pwm_input.c fi_pwm_input.h fi_replay.h tests/test_fi_pwm_input.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pwm_input.c tests/test_fi_pwm_input.c -o $@

build/test_fi_pwm_pulse: fi_pwm_pulse.c fi_pwm_pulse.h fi_plan.c fi_plan.h tests/test_fi_pwm_pulse.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_pwm_pulse.c fi_plan.c tests/test_fi_pwm_pulse.c -o $@

build/test_fi_clone_train: fi_clone_train.c fi_clone_train.h tests/test_fi_clone_train.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_clone_train.c tests/test_fi_clone_train.c -o $@

build/test_fi_clone_sweep: fi_clone_sweep.c fi_clone_sweep.h fi_clone_train.c fi_clone_train.h tests/test_fi_clone_sweep.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_clone_sweep.c fi_clone_train.c tests/test_fi_clone_sweep.c -o $@

build/test_fi_train_log: fi_train_log.c fi_train_log.h fi_clone_train.c fi_clone_train.h fi_journal.c fi_journal.h tests/test_fi_train_log.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_train_log.c fi_clone_train.c fi_journal.c tests/test_fi_train_log.c -o $@

build/test_fi_store: fi_store.c fi_store.h fi_journal.c fi_journal.h fi_config.c fi_config.h tests/test_fi_store.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_store.c fi_journal.c fi_config.c tests/test_fi_store.c -o $@

build/test_fi_config: fi_config.c fi_config.h fi_journal.c fi_journal.h tests/test_fi_config.c
	@mkdir -p build
	$(HOST_CC) $(CFLAGS) -I. fi_config.c fi_journal.c tests/test_fi_config.c -o $@

check: build/test_fi_plan build/test_fi_us_schedule build/test_fi_us_campaign build/test_fi_shape_compile build/test_fi_shape_campaign build/test_fi_shape_sweep build/test_fi_sense_dac_replay build/test_fi_stm32_us_executor build/test_fi_journal build/test_fi_sweep build/test_fi_campaign build/test_fi_campaign_provider build/test_fi_adaptive build/test_fi_pattern build/test_fi_analog build/test_fi_pmbus build/test_fi_mp2888b_vid build/test_fi_pmbus_profile_guard build/test_fi_pmbus_us build/test_fi_pmbus_actuator build/test_fi_pmbus_runtime build/test_fi_hrtim_period_sequence build/test_fi_replay build/test_fi_follow build/test_fi_diag build/test_fi_ram_record_store build/test_fi_pwm_input build/test_fi_pwm_pulse build/test_fi_clone_train build/test_fi_clone_sweep build/test_fi_train_log build/test_fi_store build/test_fi_config build/test_fi_sense_condition build/test_fi_pwm_sequence build/test_fi_trigger_rules build/test_fi_response_rules build/test_role_simulation build/test_parse_i32 build/test_fi_stm32_i2c1
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_plan
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_us_schedule
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_us_campaign
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_shape_compile
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_shape_campaign
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_shape_sweep
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_sense_dac_replay
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_stm32_us_executor
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_journal
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_sweep
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_campaign
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_campaign_provider
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_adaptive
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pattern
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_analog
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_mp2888b_vid
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_profile_guard
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_us
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_tick_plan
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_tick_runtime
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_actuator
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_runtime
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_hrtim_period_sequence
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_replay
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_follow
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_diag
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_ram_record_store
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pwm_input
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pwm_pulse
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_clone_train
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_clone_sweep
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_train_log
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_store
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_config
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_sense_condition
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pwm_sequence
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_trigger_rules
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_response_rules
	ASAN_OPTIONS=detect_leaks=0 ./build/test_role_simulation
	ASAN_OPTIONS=detect_leaks=0 ./build/test_parse_i32
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_stm32_i2c1

check: build/test_fi_pmbus_tick_plan build/test_fi_pmbus_tick_runtime
new-port-check: build/test_fi_hrtim_period_dma build/test_fi_stm32_hrtim_period_dma \
                build/test_fi_pmbus_board_a_clock build/test_fi_pmbus_board_a_port
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_hrtim_period_dma
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_stm32_hrtim_period_dma
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_board_a_clock
	ASAN_OPTIONS=detect_leaks=0 ./build/test_fi_pmbus_board_a_port

check: new-port-check

build/%.arm.o: %.c %.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@

arm-check: $(ARM_OBJECTS)

build/fi_shape_sweep.c11.arm.o: fi_shape_sweep.c fi_shape_sweep.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

build/fi_campaign.c11.arm.o: fi_campaign.c fi_campaign.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

build/fi_sense_dac_replay.c11.arm.o: fi_sense_dac_replay.c fi_sense_dac_replay.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

c11-check: build/fi_campaign.c11.arm.o build/fi_shape_sweep.c11.arm.o build/fi_sense_dac_replay.c11.arm.o

build/fi_pmbus_tick_plan.c11.arm.o: fi_pmbus_tick_plan.c fi_pmbus_tick_plan.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

build/fi_pmbus_tick_runtime.c11.arm.o: fi_pmbus_tick_runtime.c fi_pmbus_tick_runtime.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

c11-check: build/fi_pmbus_tick_plan.c11.arm.o build/fi_pmbus_tick_runtime.c11.arm.o

build/fi_hrtim_period_dma.c11.arm.o: fi_hrtim_period_dma.c fi_hrtim_period_dma.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

build/fi_pmbus_board_a_clock.c11.arm.o: fi_pmbus_board_a_clock.c fi_pmbus_board_a_clock.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=c11 -c $< -o $@

c11-check: build/fi_hrtim_period_dma.c11.arm.o build/fi_pmbus_board_a_clock.c11.arm.o

build/fi_stm32_flash.arm.o: fi_stm32_flash.c fi_stm32_flash.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=gnu11 -DSTM32G474xx \
	    -I../vendor/cmsis_device_g4/Include \
	    -I../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

hardware-check: $(HW_OBJECTS)

build/fi_stm32_hrtim_period_dma.arm.o: fi_stm32_hrtim_period_dma.c fi_stm32_hrtim_period_dma.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -Dinline=__inline__ -DSTM32G474xx \
	    -I../platform -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

build/fi_pmbus_board_a_clock_stm32.arm.o: fi_pmbus_board_a_clock_stm32.c fi_pmbus_board_a_clock.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -Dinline=__inline__ -DSTM32G474xx -I../platform \
	    -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)

tidy-check:
	clang-tidy $(addsuffix .c,$(CORE)) -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -std=c89 -I.
	clang-tidy fi_stm32_us_executor.c -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=c89 \
	    -Dinline=__inline__ -DSTM32G474xx \
	    -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -I.
	clang-tidy fi_stm32_flash.c -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=gnu11 \
	    -DSTM32G474xx -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -I.

	clang-tidy fi_stm32_dac.c -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=gnu11 \
	    -DSTM32G474xx -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -I.
	clang-tidy fi_stm32_i2c1.c -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=gnu11 \
	    -DSTM32G474xx -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -I.
	clang-tidy fi_pmbus_i2c1_adapter.c -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=c89 -I.
	clang-tidy fi_stm32_pwm_high.c -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=gnu11 \
	    -DSTM32G474xx -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -I. -I../platform
	clang-tidy fi_stm32_hrtim_period_dma.c fi_pmbus_board_a_clock_stm32.c \
	    -warnings-as-errors='*' \
	    -checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner' \
	    -- -target armv7em-none-eabi -mcpu=cortex-m4 -mthumb -std=c89 \
	    -Dinline=__inline__ -DSTM32G474xx -I. -I../platform \
	    -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include

cppcheck-check:
	cppcheck --enable=warning,style,performance,portability --error-exitcode=1 \
	    --std=c89 --suppress=missingIncludeSystem --suppress=variableScope \
	    -I. -Itests -I../platform fi_journal.c fi_store.c fi_config.c fi_campaign.c fi_adaptive.c fi_sweep.c fi_pmbus.c fi_mp2888b_vid.c fi_pmbus_profile_guard.c fi_pmbus_us.c fi_pmbus_tick_plan.c fi_pmbus_tick_runtime.c fi_pmbus_actuator.c fi_pmbus_runtime.c fi_pmbus_i2c1_adapter.c \
	    fi_pwm_pulse.c fi_us_schedule.c fi_us_campaign.c fi_shape_compile.c fi_shape_campaign.c fi_shape_sweep.c fi_sense_dac_replay.c fi_hrtim_period_sequence.c fi_hrtim_period_dma.c fi_stm32_hrtim_period_dma.c fi_pmbus_board_a_clock.c fi_pmbus_board_a_clock_stm32.c fi_pmbus_board_a_port.c fi_clone_train.c fi_clone_sweep.c fi_train_log.c \
	    fi_sense_condition.c fi_pwm_sequence.c fi_trigger_rules.c fi_response_rules.c fi_follow.c \
	    fi_diag.c fi_ram_record_store.c \
	    fi_stm32_i2c1.c fi_stm32_us_executor.c ../platform/parse_i32.h
	cppcheck --enable=warning,style,performance,portability --error-exitcode=1 \
	    --std=c11 --suppress=missingIncludeSystem --suppress=variableScope \
	    -I. -I../platform fi_stm32_pwm_high.c

build/fi_stm32_dac.arm.o: fi_stm32_dac.c fi_stm32_dac.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=gnu11 -DSTM32G474xx \
	    -I../vendor/cmsis_device_g4/Include \
	    -I../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

build/fi_stm32_i2c1.arm.o: fi_stm32_i2c1.c fi_stm32_i2c1.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=gnu11 -DSTM32G474xx \
	    -I../vendor/cmsis_device_g4/Include \
	    -I../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

build/fi_stm32_pwm_high.arm.o: fi_stm32_pwm_high.c fi_stm32_pwm_high.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -std=gnu11 -DSTM32G474xx -I../platform \
	    -I../vendor/cmsis_device_g4/Include \
	    -I../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

build/fi_stm32_us_executor.arm.o: fi_stm32_us_executor.c fi_stm32_us_executor.h fi_trigger_rules.h fi_us_schedule.h fi_plan.h
	@mkdir -p build
	$(ARM_CC) $(ARM_CFLAGS) -Dinline=__inline__ -DSTM32G474xx \
	    -isystem ../vendor/cmsis_device_g4/Include \
	    -isystem ../vendor/cmsis_core/CMSIS/Core/Include -c $< -o $@

quality: check arm-check c11-check hardware-check format-check tidy-check cppcheck-check

.PHONY: all check new-port-check arm-check c11-check hardware-check format-check tidy-check cppcheck-check quality
