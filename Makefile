CC      ?= gcc
PREFIX  ?= /usr/local
DESTDIR ?=

CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Wformat=2 -Werror -O2 -g \
           -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -Iinclude
LDFLAGS :=

TARGET  := usb-flash-id
SOLIB   := libufid.so
TESTBIN := build/test_ufid

LIB_SRCS := src/sysfs.c \
            src/scsi.c \
            src/controller.c \
            src/nand_id.c \
            src/nand_db.c \
            src/output.c \
            src/drivers/phison.c \
            src/drivers/smi.c

API_SRC  := src/api.c
MAIN_SRC := src/main.c
TEST_SRC := tests/test_ufid.c

LIB_OBJS := $(patsubst src/%.c,build/%.o,$(LIB_SRCS))
PIC_OBJS := $(patsubst src/%.c,build/pic/%.o,$(LIB_SRCS) $(API_SRC))
MAIN_OBJ := build/main.o
TEST_OBJ := build/test_ufid.o

.PHONY: all lib test asan install clean

all: $(TARGET) $(SOLIB)

lib: $(SOLIB)

build build/drivers build/pic build/pic/drivers:
	@mkdir -p build/drivers build/pic/drivers

build/%.o: src/%.c include/ufid.h | build build/drivers
	$(CC) $(CFLAGS) -c $< -o $@

build/pic/%.o: src/%.c include/ufid.h include/ufid_api.h | build/pic build/pic/drivers
	$(CC) $(CFLAGS) -fPIC -fvisibility=hidden -c $< -o $@

build/test_ufid.o: tests/test_ufid.c include/ufid.h | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(LIB_OBJS) $(MAIN_OBJ)
	$(CC) $(CFLAGS) $(LIB_OBJS) $(MAIN_OBJ) -o $@ $(LDFLAGS)

$(SOLIB): $(PIC_OBJS)
	$(CC) $(CFLAGS) -shared $(PIC_OBJS) -o $@ $(LDFLAGS)

$(TESTBIN): $(LIB_OBJS) $(TEST_OBJ)
	$(CC) $(CFLAGS) $(LIB_OBJS) $(TEST_OBJ) -o $@ $(LDFLAGS)

test: $(TARGET) $(SOLIB) $(TESTBIN)
	./$(TESTBIN)
	python3 tests/test_python_and_usbmon.py

asan: | build
	$(CC) $(CFLAGS) -O1 -fsanitize=address,undefined $(LIB_SRCS) $(TEST_SRC) -o build/test_ufid_asan
	./build/test_ufid_asan

install: all
	install -Dm755 $(TARGET) "$(DESTDIR)$(PREFIX)/bin/$(TARGET)"
	install -Dm755 $(SOLIB) "$(DESTDIR)$(PREFIX)/lib/$(SOLIB)"
	install -Dm644 include/ufid_api.h "$(DESTDIR)$(PREFIX)/include/ufid_api.h"
	install -Dm644 data/nand_db.tsv "$(DESTDIR)$(PREFIX)/share/usb-flash-id/nand_db.tsv"
	install -Dm755 tools/usbmon_cdb.py "$(DESTDIR)$(PREFIX)/bin/usbmon-cdb"
	install -Dm644 man/usb-flash-id.1 "$(DESTDIR)$(PREFIX)/share/man/man1/usb-flash-id.1"
	install -Dm644 LICENSE "$(DESTDIR)$(PREFIX)/share/licenses/usb-flash-id/LICENSE"

clean:
	rm -rf build $(TARGET) $(SOLIB)
