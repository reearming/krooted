CC := aarch64-linux-android26-clang
LD ?= lld

export CFLAGS ?=	-O2 -Wall -Wextra
export BUILD_DIR := $(CURDIR)/out

.PHONY: all 

all: prepare target

prepare:
	mkdir -p $(BUILD_DIR)

target: 
	$(MAKE) -C su
	
