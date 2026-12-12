# Native tests use C11 syntax; compile the owned waveform core separately
# under strict C89 as well as running the C11 sanitizer suites.
HOST_CC ?= cc
HOST_CFLAGS = -std=c11 -O1 -g -Wall -Wextra -Werror \
              -fsanitize=address,undefined -I. -I../control
TESTS = build/test_lab build/test_playback

.PHONY: all check

all: check

build/test_lab: lab.c lab.h ../platform/sine_tab.h tests/test_lab.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) lab.c tests/test_lab.c -o $@

build/test_playback: playback.c playback.h lab.h ../control/table.c tests/test_playback.c
	@mkdir -p build
	$(HOST_CC) $(HOST_CFLAGS) playback.c ../control/table.c tests/test_playback.c -o $@

build/lab-c89.o: lab.c lab.h ../platform/sine_tab.h
	@mkdir -p build
	$(HOST_CC) -std=c89 -pedantic-errors -O1 -Wall -Wextra -Werror -c lab.c -o $@

check: $(TESTS) build/lab-c89.o
	ASAN_OPTIONS=detect_leaks=0 ./build/test_lab
	ASAN_OPTIONS=detect_leaks=0 ./build/test_playback
