CC ?= cc
CFLAGS ?= -std=c89 -pedantic-errors -Wall -Wextra -Werror -O1 -g

.PHONY: check lint clean

check: build/test_adc_timeout build/test_uart_receive build/test_uart_receive_bus lint
	./build/test_adc_timeout
	ASAN_OPTIONS=detect_leaks=0 ./build/test_uart_receive
	ASAN_OPTIONS=detect_leaks=0 ./build/test_uart_receive_bus

build/test_adc_timeout: test_adc_timeout.c ../adc.c
	@mkdir -p build
	$(CC) $(CFLAGS) $< -o $@

build/test_uart_receive: test_uart_receive.c ../uart.c ../parse_i32.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Wno-int-to-pointer-cast -fsanitize=address,undefined $< -o $@

build/test_uart_receive_bus: test_uart_receive.c ../uart.c ../parse_i32.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DUART_ON_BUS -Wno-int-to-pointer-cast \
		-fsanitize=address,undefined $< -o $@

lint:
	clang-format --dry-run --Werror ../uart.c test_uart_receive.c
	clang-tidy ../uart.c --checks='-*,clang-analyzer-*,bugprone-*,cert-*,misc-*,-misc-include-cleaner,-misc-use-internal-linkage' \
		--warnings-as-errors='*' -- -target armv7em-none-eabi -mcpu=cortex-m4 \
		-mthumb -std=c89 -Dinline=__inline__ -DSTM32G474xx -I.. \
		-isystem ../../vendor/cmsis_device_g4/Include \
		-isystem ../../vendor/cmsis_core/CMSIS/Core/Include
	cppcheck --enable=warning,style,performance,portability --std=c89 \
		--error-exitcode=1 --suppress=missingIncludeSystem --suppress=variableScope \
		../uart.c test_uart_receive.c

clean:
	rm -f build/test_adc_timeout build/test_uart_receive build/test_uart_receive_bus
