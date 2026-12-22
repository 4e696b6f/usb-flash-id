CC      ?= gcc
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -g \
           -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -Iinclude
LDFLAGS :=

TARGET  := usb-flash-id
TESTBIN := build/test_ufid

LIB_SRCS := src/sysfs.c \
            src/scsi.c \
            src/controller.c \
            src/nand_id.c \
            src/nand_db.c \
            src/output.c \
            src/drivers/phison.c \
            src/drivers/smi.c

MAIN_SRC := src/main.c
TEST_SRC := tests/test_ufid.c

LIB_OBJS  := $(patsubst src/%.c,build/%.o,$(LIB_SRCS))
MAIN_OBJ  := build/main.o
TEST_OBJ  := build/test_ufid.o

.PHONY: all test clean

all: $(TARGET)

build build/drivers:
	@mkdir -p build/drivers

build/%.o: src/%.c include/ufid.h | build build/drivers
	$(CC) $(CFLAGS) -c $< -o $@

build/test_ufid.o: tests/test_ufid.c include/ufid.h | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(LIB_OBJS) $(MAIN_OBJ)
	$(CC) $(CFLAGS) $(LIB_OBJS) $(MAIN_OBJ) -o $@ $(LDFLAGS)

$(TESTBIN): $(LIB_OBJS) $(TEST_OBJ)
	$(CC) $(CFLAGS) $(LIB_OBJS) $(TEST_OBJ) -o $@ $(LDFLAGS)

test: $(TESTBIN)
	./$(TESTBIN)

clean:
	rm -rf build $(TARGET)
