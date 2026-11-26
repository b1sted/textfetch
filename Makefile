# SPDX-License-Identifier: MIT
#
# textfetch build system.

SHELL := /bin/sh

CC ?= gcc
# Keep formatting deterministic; CI selects the clang-format-18 binary.
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
CPPCHECK ?= cppcheck

# `include/config.h` is the single source of truth for the default version.
VERSION ?= $(shell sed -n 's/.*APP_VERSION "\([^"]*\)".*/\1/p' include/config.h)
VERSION_NUMBER := $(patsubst v%,%,$(VERSION))
ifeq ($(strip $(VERSION_NUMBER)),)
$(error Could not read APP_VERSION from include/config.h; pass VERSION explicitly)
endif

CPPFLAGS ?=
override CPPFLAGS += -Iinclude -MMD -MP -DAPP_VERSION=\"$(VERSION_NUMBER)\"
CFLAGS ?=
LDFLAGS ?=

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man/man1

COMMON_CFLAGS := -std=c99 -Wall -Wextra -D_POSIX_C_SOURCE=200809L
RELEASE_CFLAGS := $(COMMON_CFLAGS) -O3 -DNDEBUG -ffunction-sections \
	-fdata-sections
DEV_CFLAGS := $(COMMON_CFLAGS) -g -O0 -DDEBUG
LEAKS_CFLAGS := $(COMMON_CFLAGS) -g -O0 -DDEBUG -fsanitize=address \
	-fsanitize=undefined
LEAKS_LDFLAGS := -fsanitize=address -fsanitize=undefined

UNAME_S := $(shell uname -s)
UNAME_O := $(shell uname -o 2>/dev/null)

PLATFORM_SUBDIRS := posix

ifeq ($(UNAME_S),Darwin)
	PLATFORM_SUBDIRS += macos
	override CPPFLAGS += -D_DARWIN_C_SOURCE
	DEV_CFLAGS += -gdwarf-4
	VERSION_SOURCE := $(shell printf '%s\n' '$(VERSION_NUMBER)' | \
		sed -nE 's/^([0-9]+(\.[0-9]+)*).*/\1/p')
	ifeq ($(strip $(VERSION_SOURCE)),)
		VERSION_SOURCE := 0.0.0
	endif
	RELEASE_LDFLAGS := -Wl,-dead_strip,-source_version,$(VERSION_SOURCE)
	override LDFLAGS += -framework IOKit -framework CoreFoundation
else ifneq (,$(filter $(UNAME_S),Linux Android))
	PLATFORM_SUBDIRS += linux-common
	RELEASE_LDFLAGS := -Wl,--gc-sections -s
	ifeq ($(UNAME_O),Android)
		PLATFORM_SUBDIRS += android
		override LDFLAGS += -ldl
	else
		PLATFORM_SUBDIRS += linux
	endif
else
	$(error Platform $(UNAME_S) not supported)
endif

BIN_DIR := bin
OBJ_DIR := obj
SRC_DIR := src

RELEASE_OBJDIR := $(OBJ_DIR)/release
DEV_OBJDIR := $(OBJ_DIR)/dev
LEAKS_OBJDIR := $(OBJ_DIR)/leaks

TARGET := $(BIN_DIR)/textfetch
TARGET_DEV := $(BIN_DIR)/textfetch-dev
TARGET_LEAKS := $(BIN_DIR)/textfetch-leaks
VERSION_STAMP := $(OBJ_DIR)/.version

CORE_SRCS := $(wildcard $(SRC_DIR)/core/*.c)
PLATFORM_SRCS := $(foreach dir,$(PLATFORM_SUBDIRS),$(wildcard $(SRC_DIR)/platform/$(dir)/*.c))
SRCS := $(CORE_SRCS) $(PLATFORM_SRCS)

LINT_SRCS := $(CORE_SRCS) $(wildcard $(SRC_DIR)/platform/posix/*.c)
LINT_TESTS := $(filter-out tests/platform/test_capture.c tests/platform/test_linux_%.c,$(wildcard tests/core/test_*.c tests/platform/test_*.c))
LINT_TEST_SUPPORT := $(wildcard tests/support/*.c)

ifeq ($(UNAME_S),Darwin)
	LINT_SRCS += $(wildcard $(SRC_DIR)/platform/macos/*.c)
else ifneq (,$(filter $(UNAME_S),Linux Android))
	LINT_SRCS += $(wildcard $(SRC_DIR)/platform/linux-common/*.c)
	LINT_TESTS += tests/platform/test_capture.c $(wildcard tests/platform/test_linux_*.c)
	ifneq ($(UNAME_O),Android)
		LINT_SRCS += $(wildcard $(SRC_DIR)/platform/linux/*.c)
	endif
endif

OBJS_REL := $(patsubst $(SRC_DIR)/%.c,$(RELEASE_OBJDIR)/%.o,$(SRCS))
OBJS_DEV := $(patsubst $(SRC_DIR)/%.c,$(DEV_OBJDIR)/%.o,$(SRCS))
OBJS_LEAKS := $(patsubst $(SRC_DIR)/%.c,$(LEAKS_OBJDIR)/%.o,$(SRCS))

DEPS := $(OBJS_REL:.o=.d) $(OBJS_DEV:.o=.d) $(OBJS_LEAKS:.o=.d)

FORMAT_FILES := $(shell find src include tests -type f \
	\( -name '*.c' -o -name '*.h' \) 2>/dev/null | LC_ALL=C sort)

# `STATIC=1` links the release binary statically. Only Linux ships a static
# libc; elsewhere the flag is ignored with a warning.
ifeq ($(STATIC),1)
	ifeq ($(UNAME_S),Linux)
		RELEASE_LDFLAGS += -static
	else
		$(warning STATIC=1 is supported only on Linux; ignoring)
	endif
endif

.PHONY: all dev leaks test lint format format-check clean install uninstall \
	arm-ids arm-ids-check validate-ids FORCE

all: $(TARGET)

dev: $(TARGET_DEV)

$(TARGET): $(OBJS_REL)
	@mkdir -p $(dir $@)
	$(CC) $(RELEASE_CFLAGS) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(RELEASE_LDFLAGS)

$(TARGET_DEV): $(OBJS_DEV)
	@mkdir -p $(dir $@)
	$(CC) $(DEV_CFLAGS) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(TARGET_LEAKS): $(OBJS_LEAKS)
	@mkdir -p $(dir $@)
	$(CC) $(LEAKS_CFLAGS) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LEAKS_LDFLAGS)

$(VERSION_STAMP): FORCE
	@mkdir -p $(dir $@)
	@printf '%s\n' '$(VERSION_NUMBER)' | cmp -s - $@ || \
		printf '%s\n' '$(VERSION_NUMBER)' > $@

FORCE:

$(RELEASE_OBJDIR)/%.o: $(SRC_DIR)/%.c $(VERSION_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(RELEASE_CFLAGS) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

$(DEV_OBJDIR)/%.o: $(SRC_DIR)/%.c $(VERSION_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(DEV_CFLAGS) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

$(LEAKS_OBJDIR)/%.o: $(SRC_DIR)/%.c $(VERSION_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(LEAKS_CFLAGS) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

test: $(TARGET)
	$(MAKE) -C tests test TEXTFETCH_BIN="$(abspath $(TARGET))"

leaks: $(TARGET_LEAKS)
	ASAN_OPTIONS=detect_leaks=1 \
	UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
	./$(TARGET_LEAKS)

lint: format-check
	@command -v $(CLANG_TIDY) >/dev/null 2>&1 || { \
		echo "error: $(CLANG_TIDY) is required for linting" >&2; \
		exit 1; \
	}
	@set -e; \
	for file in $(LINT_SRCS); do \
		echo "$(CLANG_TIDY) $$file"; \
		$(CLANG_TIDY) --quiet "$$file" -- -Iinclude -std=c99; \
	done
	@set -e; \
	for file in $(LINT_TESTS) $(LINT_TEST_SUPPORT); do \
		echo "$(CLANG_TIDY) $$file"; \
		$(CLANG_TIDY) --quiet "$$file" -- -Iinclude -Itests/support \
			-Itests/support/stubs -std=c99 -D_POSIX_C_SOURCE=200809L; \
	done
	@command -v $(CPPCHECK) >/dev/null 2>&1 || { \
		echo "error: $(CPPCHECK) is required for linting" >&2; \
		exit 1; \
	}
	$(CPPCHECK) --enable=warning,performance,portability --error-exitcode=1 \
		--std=c99 --suppress=missingIncludeSystem --suppress=unusedFunction \
		--suppress=normalCheckLevelMaxBranches \
		--suppress='nullPointerRedundantCheck:tests/*' \
		--suppress='doubleFree:tests/*' \
		-Iinclude -Itests/support -Itests/support/stubs \
		$(LINT_SRCS) $(LINT_TESTS) $(LINT_TEST_SUPPORT)

format:
	@if [ -z "$(FORMAT_FILES)" ]; then \
		echo "format: no C sources or headers found" >&2; \
		exit 1; \
	fi
	$(CLANG_FORMAT) -i $(FORMAT_FILES)

format-check:
	@if [ -z "$(FORMAT_FILES)" ]; then \
		echo "format-check: no C sources or headers found" >&2; \
		exit 1; \
	fi
	$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_FILES)

arm-ids:
	bash scripts/generate_arm_ids.sh

arm-ids-check:
	bash scripts/generate_arm_ids.sh --check

validate-ids:
	bash scripts/validate_arm_ids.sh

install: $(TARGET)
	install -d "$(DESTDIR)$(BINDIR)"
	install -m 755 "$(TARGET)" "$(DESTDIR)$(BINDIR)/textfetch"
	@if [ -f "man/textfetch.1" ]; then \
		install -d "$(DESTDIR)$(MANDIR)"; \
		install -m 644 "man/textfetch.1" "$(DESTDIR)$(MANDIR)/textfetch.1"; \
	fi

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/textfetch"
	rm -f "$(DESTDIR)$(MANDIR)/textfetch.1"

clean:
	rm -rf $(BIN_DIR) $(OBJ_DIR)

-include $(DEPS)
