# Native tests for the connected Board A control code. The legacy headers use
# stdbool.h, so these tests require C11. The parent Makefile builds firmware.
HOST_CC ?= cc
HOST_CFLAGS = -std=c11 -O1 -g -Wall -Wextra -Werror \
              -fsanitize=address,undefined -I. -I../waveform
TESTS = build/test_duty build/test_protocol build/test_session \
        build/test_profile build/test_flow

.PHONY: all check

all: check

build/test_duty: duty.c duty.h protocol.c protocol.h table.c \
                 ../waveform/playback.c ../waveform/playback.h tests/test_duty.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) duty.c protocol.c table.c \
	    ../waveform/playback.c tests/test_duty.c -o $@

build/test_protocol: protocol.c protocol.h tests/test_protocol.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) protocol.c tests/test_protocol.c -o $@

build/test_session: session.c session.h tests/test_session.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) session.c tests/test_session.c -o $@

build/test_profile: profile.c profile.h duty.c duty.h tests/test_profile.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) profile.c duty.c tests/test_profile.c -o $@

build/test_flow: duty.c duty.h protocol.c protocol.h session.c session.h \
                 table.c ../waveform/playback.c tests/test_flow.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) duty.c protocol.c session.c table.c \
	    ../waveform/playback.c tests/test_flow.c -o $@

check: $(TESTS)
	ASAN_OPTIONS=detect_leaks=0 ./build/test_duty
	ASAN_OPTIONS=detect_leaks=0 ./build/test_protocol
	ASAN_OPTIONS=detect_leaks=0 ./build/test_session
	ASAN_OPTIONS=detect_leaks=0 ./build/test_profile
	ASAN_OPTIONS=detect_leaks=0 ./build/test_flow
