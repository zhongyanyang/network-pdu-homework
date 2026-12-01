CC ?= gcc
CPPFLAGS ?=
CFLAGS ?= -std=c99 -Wall -Wextra -Wpedantic -Werror -O2
LDFLAGS ?=
LDLIBS ?=

SOURCES = ethernet_pack.c ethernet_unpack.c ipv4_pack.c ipv4_unpack.c \
          udp_pack.c udp_unpack.c net_utils.c

.PHONY: all run test sanitize clean

all: build/pdu_demo

build:
	mkdir -p build

build/pdu_demo: demo_flow.c $(SOURCES) net_pdu.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. demo_flow.c $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

build/test_net_pdu: tests/test_net_pdu.c $(SOURCES) net_pdu.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. tests/test_net_pdu.c $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

run: build/pdu_demo
	./build/pdu_demo

test: build/test_net_pdu
	./build/test_net_pdu

build/test_net_pdu_sanitize: tests/test_net_pdu.c $(SOURCES) net_pdu.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I. tests/test_net_pdu.c $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

sanitize: build/test_net_pdu_sanitize
	./build/test_net_pdu_sanitize

clean:
	rm -rf build
