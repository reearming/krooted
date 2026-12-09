CC := aarch64-linux-android28-clang
LD ?= lld

CFLAGS ?=	-O2 -Wall -Wextra
BUILD_DIR ?= ../out

SRCS := su.c
OBJS := $(patsubst %.c,%.o,$(notdir $(SRCS)))

TARGET := su

.PHONY: all

all: su

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(foreach m,$^,$(BUILD_DIR)/$(m)) -o $(BUILD_DIR)/$@
	
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $(BUILD_DIR)/$(notdir $@)
