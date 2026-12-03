# SPDX-License-Identifier: MIT
#
# textfetch build system.
#
# Production builds intentionally do NOT define feature-test macros here:
# every platform source defines its own macro at the top of the file
# (#define _POSIX_C_SOURCE 200809L or #define _DARWIN_C_SOURCE 1). The test
# binaries define _POSIX_C_SOURCE for the host-side test harness.

SHELL := /bin/sh

CC ?= cc
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
CPPCHECK ?= cppcheck

# SPDX identifier enforced by tools/style-check.sh for every C source/header.
SPDX_LICENSE ?= MIT

# `include/config.h` is the single source of truth for the default version.
VERSION ?= $(shell sed -n 's/.*APP_VERSION "\([^"]*\)".*/\1/p' include/config.h)
VERSION_NUMBER := $(patsubst v%,%,$(VERSION))
ifeq ($(strip $(VERSION_NUMBER)),)
$(error Could not read APP_VERSION from include/config.h; pass VERSION explicitly)
endif

CPPFLAGS ?=
override CPPFLAGS += -DAPP_VERSION=\"$(VERSION_NUMBER)\"
CFLAGS ?=
OPT ?= -O3
PROFILE ?= 0
LDFLAGS ?=
LDLIBS ?=

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man/man1

COMMON_CFLAGS := -std=c99 -Wall -Wextra -Wshadow -Wstrict-prototypes \
	-Wmissing-prototypes -Wvla -pedantic -fno-common
RELEASE_CFLAGS := $(COMMON_CFLAGS) $(OPT) -DNDEBUG -ffunction-sections \
	-fdata-sections
ifeq ($(PROFILE),1)
RELEASE_CFLAGS += -DTF_PROFILE
endif
DEV_CFLAGS := $(COMMON_CFLAGS) -g -O0 -DDEBUG -Werror -Wconversion \
	-Wsign-conversion -Wcast-qual -Wwrite-strings -Wformat=2 -Wundef \
	-Wpointer-arith -Wmissing-declarations
LEAKS_CFLAGS := $(COMMON_CFLAGS) -g -O1 -DDEBUG -fsanitize=address \
	-fsanitize=undefined -fno-omit-frame-pointer
LEAKS_LDFLAGS := -fsanitize=address -fsanitize=undefined

UNAME_S := $(shell uname -s)
UNAME_O := $(shell uname -o 2>/dev/null)

# Portable core sources are listed explicitly so link order stays deterministic.
# Add new src/core/*.c files here as their modules are implemented.
CORE_SRCS := src/core/binary_trees.c src/core/bitset.c src/core/config.c \
	src/core/hardware.c src/core/hashtable.c src/core/sys_utils.c \
	src/core/system.c src/core/textfetch.c src/core/ui.c

# Platform sources are listed explicitly for the same reason.
POSIX_SRCS := src/platform/posix/hardware.c src/platform/posix/system.c \
	src/platform/posix/terminal.c
LINUX_COMMON_SRCS := src/platform/linux-common/capture.c \
	src/platform/linux-common/hardware.c src/platform/linux-common/system.c \
	src/platform/linux-common/terminal.c
LINUX_SRCS := src/platform/linux/hardware.c src/platform/linux/system.c
MACOS_SRCS := src/platform/macos/capture.c src/platform/macos/hardware.c \
	src/platform/macos/system.c src/platform/macos/terminal.c
ANDROID_SRCS := src/platform/android/hardware.c src/platform/android/system.c

PLATFORM_SRCS := $(POSIX_SRCS)

ifeq ($(UNAME_S),Darwin)
	PLATFORM_SRCS += $(MACOS_SRCS)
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
	PLATFORM_SRCS += $(LINUX_COMMON_SRCS)
	RELEASE_LDFLAGS := -Wl,--gc-sections -s
	ifeq ($(UNAME_O),Android)
		PLATFORM_SRCS += $(ANDROID_SRCS)
		override LDFLAGS += -ldl
	else
		PLATFORM_SRCS += $(LINUX_SRCS)
	endif
else
	$(error Platform $(UNAME_S) not supported)
endif

SRCS := $(CORE_SRCS) $(PLATFORM_SRCS)

BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj
BIN_DIR := $(BUILD_DIR)/bin

RELEASE_OBJDIR := $(OBJ_DIR)/rel
DEV_OBJDIR := $(OBJ_DIR)/dev
LEAKS_OBJDIR := $(OBJ_DIR)/asan

ifeq ($(PROFILE),1)
RELEASE_OBJDIR := $(OBJ_DIR)/profile
endif

TEST_BINDIR := $(BIN_DIR)/tests

TARGET := $(BIN_DIR)/textfetch
TARGET_DEV := $(BIN_DIR)/textfetch-dev

ifeq ($(PROFILE),1)
TARGET := $(BIN_DIR)/textfetch-profile
endif
TARGET_LEAKS := $(BIN_DIR)/textfetch-leaks
VERSION_STAMP := $(OBJ_DIR)/.version

RELEASE_OBJS := $(SRCS:%.c=$(RELEASE_OBJDIR)/%.o)
DEV_OBJS := $(SRCS:%.c=$(DEV_OBJDIR)/%.o)
LEAKS_OBJS := $(SRCS:%.c=$(LEAKS_OBJDIR)/%.o)
DEPS := $(RELEASE_OBJS:.o=.d) $(DEV_OBJS:.o=.d) $(LEAKS_OBJS:.o=.d)

TEST_CPPFLAGS := -Iinclude -Itests/support -Itests/support/stubs
TEST_CFLAGS := -std=c99 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -DTF_TEST

ifeq ($(UNAME_S),Darwin)
	TEST_CFLAGS += -D_DARWIN_C_SOURCE
	TEST_LDFLAGS_test_terminal := -framework CoreFoundation
	TEST_LDFLAGS_test_macos_hardware := -framework IOKit -framework CoreFoundation
endif

TEST_RELEASE_CFLAGS := $(TEST_CFLAGS) -g -O1
TEST_LEAKS_CFLAGS := $(TEST_CFLAGS) -g -O1 -fsanitize=address \
	-fsanitize=undefined -fno-omit-frame-pointer
TEST_LEAKS_LDFLAGS := -fsanitize=address -fsanitize=undefined

# Each test is a single translation-unit build. Several platform tests include
# the implementation file under test so their static helpers stay reachable.
CORE_BASE_SRCS := src/core/config.c src/core/sys_utils.c \
	src/core/binary_trees.c src/core/bitset.c src/core/hashtable.c \
	src/core/ui.c

TEST_NAMES := test_bitset test_hashtable test_binary_trees test_config \
	test_sys_utils test_ui test_system test_terminal test_posix_system \
	test_android_system test_cli

ifeq ($(UNAME_S),Linux)
	TEST_NAMES += test_capture test_linux_system test_linux_terminal \
		test_linux_hardware test_linux_common_hardware
endif
ifeq ($(UNAME_S),Darwin)
	TEST_NAMES += test_macos_hardware
endif

TEST_SRCS_test_bitset := tests/core/test_bitset.c src/core/bitset.c \
	src/core/config.c
TEST_SRCS_test_hashtable := tests/core/test_hashtable.c src/core/hashtable.c
TEST_SRCS_test_binary_trees := tests/core/test_binary_trees.c \
	src/core/binary_trees.c src/core/config.c
TEST_SRCS_test_config := tests/core/test_config.c src/core/config.c
TEST_SRCS_test_sys_utils := tests/core/test_sys_utils.c src/core/sys_utils.c \
	src/core/binary_trees.c src/core/config.c
TEST_SRCS_test_ui := tests/core/test_ui.c src/core/ui.c src/core/config.c
TEST_SRCS_test_system := tests/core/test_system.c tests/support/test_stubs.c \
	src/core/system.c src/core/hardware.c src/core/ui.c src/core/config.c
TEST_SRCS_test_terminal := tests/core/test_terminal.c \
	src/platform/posix/terminal.c src/core/ui.c src/core/config.c
TEST_SRCS_test_posix_system := tests/platform/test_posix_system.c \
	src/core/config.c
TEST_SRCS_test_android_system := tests/platform/test_android_system.c \
	src/core/config.c
TEST_SRCS_test_cli := tests/core/test_cli.c

TEST_SRCS_test_capture := tests/platform/test_capture.c \
	src/platform/linux-common/capture.c src/core/config.c
TEST_SRCS_test_linux_system := tests/platform/test_linux_system.c \
	src/platform/linux-common/system.c src/core/sys_utils.c \
	src/core/binary_trees.c src/core/bitset.c src/core/config.c
TEST_SRCS_test_linux_terminal := tests/platform/test_linux_terminal.c \
	src/platform/posix/terminal.c src/platform/linux-common/capture.c \
	src/core/ui.c src/core/config.c
TEST_SRCS_test_linux_hardware := tests/platform/test_linux_hardware.c \
	$(CORE_BASE_SRCS)
TEST_SRCS_test_linux_common_hardware := \
	tests/platform/test_linux_common_hardware.c src/platform/posix/hardware.c \
	$(CORE_BASE_SRCS)
TEST_SRCS_test_macos_hardware := tests/platform/test_macos_hardware.c \
	src/platform/posix/hardware.c $(CORE_BASE_SRCS)

# Some tests include the implementation under test to reach static helpers.
# Those files are prerequisites, but must not be compiled a second time.
TEST_DEPS_test_android_system := src/platform/android/system.c \
	src/platform/android/hardware.c
TEST_DEPS_test_posix_system := src/platform/posix/system.c
TEST_DEPS_test_linux_system := src/platform/linux/system.c
TEST_DEPS_test_linux_terminal := src/platform/linux-common/terminal.c
TEST_DEPS_test_linux_hardware := src/platform/linux/hardware.c
TEST_DEPS_test_linux_common_hardware := src/platform/linux-common/hardware.c
TEST_DEPS_test_macos_hardware := src/platform/macos/hardware.c

TEST_BINS := $(addprefix $(TEST_BINDIR)/rel/,$(TEST_NAMES))
TEST_LEAKS_BINS := $(addprefix $(TEST_BINDIR)/asan/,$(TEST_NAMES))

LINT_SRCS := $(SRCS)
LINT_TESTS := $(foreach test,$(TEST_NAMES),$(word 1,$(TEST_SRCS_$(test))))
LINT_TEST_SUPPORT := $(wildcard tests/support/*.c)

FORMAT_FILES := $(shell find src include tests -type f \
	\( -name '*.c' -o -name '*.h' \) 2>/dev/null | LC_ALL=C sort)

# `STATIC=1` links the release binary statically. Only Linux ships a static
# libc; elsewhere the flag is ignored with a warning.
ifeq ($(STATIC),1)
	ifeq ($(UNAME_S),Linux)
		RELEASE_LDFLAGS += -static
		override CPPFLAGS += -DTF_STATIC
	else
		$(warning STATIC=1 is supported only on Linux; ignoring)
	endif
endif

# Keep the version stamp in sync at parse time. A FORCE rule here would make
# every `make` invocation "do something" and suppress make's standard
# "Nothing to be done for 'all'." message on an up-to-date tree.
ifneq ($(MAKECMDGOALS),clean)
ifneq ($(MAKECMDGOALS),uninstall)
$(shell mkdir -p $(OBJ_DIR) && { printf '%s\n' '$(VERSION_NUMBER)' | cmp -s - $(VERSION_STAMP) || printf '%s\n' '$(VERSION_NUMBER)' > $(VERSION_STAMP); })
endif
endif

.PHONY: all dev leaks test lint format format-check style-check clean install \
	uninstall arm-ids arm-ids-check validate-ids

all: $(TARGET)

dev: $(TARGET_DEV)

$(TARGET): $(RELEASE_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(RELEASE_LDFLAGS) $(LDLIBS)

$(TARGET_DEV): $(DEV_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(TARGET_LEAKS): $(LEAKS_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LEAKS_LDFLAGS) $(LDLIBS)

$(RELEASE_OBJDIR)/%.o: %.c $(VERSION_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(RELEASE_CFLAGS) $(CFLAGS) $(CPPFLAGS) -Iinclude -MMD -MP -c $< -o $@

$(DEV_OBJDIR)/%.o: %.c $(VERSION_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(DEV_CFLAGS) $(CFLAGS) $(CPPFLAGS) -Iinclude -MMD -MP -c $< -o $@

$(LEAKS_OBJDIR)/%.o: %.c $(VERSION_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(LEAKS_CFLAGS) $(CFLAGS) $(CPPFLAGS) -Iinclude -MMD -MP -c $< -o $@

# Secondary expansion lets the pattern rule pick up the per-test source list.
.SECONDEXPANSION:

$(TEST_BINDIR)/rel/%: $$(TEST_SRCS_$$*) $$(TEST_DEPS_$$*)
	@mkdir -p $(dir $@)
	$(CC) $(TEST_CPPFLAGS) $(TEST_RELEASE_CFLAGS) $(CFLAGS) $(TEST_SRCS_$*) -o $@ \
		$(LDFLAGS) $(TEST_LDFLAGS_$*)

$(TEST_BINDIR)/asan/%: $$(TEST_SRCS_$$*) $$(TEST_DEPS_$$*)
	@mkdir -p $(dir $@)
	$(CC) $(TEST_CPPFLAGS) $(TEST_LEAKS_CFLAGS) $(CFLAGS) $(TEST_SRCS_$*) -o $@ \
		$(LDFLAGS) $(TEST_LEAKS_LDFLAGS) $(TEST_LDFLAGS_$*)

test: $(TARGET) $(TEST_BINS)
	@set -e; \
	for test_bin in $(TEST_BINS); do \
		echo "RUN $$test_bin"; \
		./$$test_bin "$(abspath $(TARGET))"; \
	done

leaks: $(TARGET_LEAKS) $(TEST_LEAKS_BINS)
	@set -e; \
	asan_opts="detect_leaks=1"; \
	probe_err=$$(ASAN_OPTIONS=detect_leaks=1 ./$(TARGET_LEAKS) -V 2>&1 || true); \
	case "$$probe_err" in \
	*"detect_leaks is not supported"*) \
		echo "leaks: LeakSanitizer unsupported on this host, running ASan+UBSan only"; \
		asan_opts="" ;; \
	esac; \
	echo "RUN ./$(TARGET_LEAKS) --no-color"; \
	ASAN_OPTIONS="$$asan_opts" \
	UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
	./$(TARGET_LEAKS) --no-color >/dev/null; \
	for test_bin in $(TEST_LEAKS_BINS); do \
		echo "RUN $$test_bin"; \
		ASAN_OPTIONS="$$asan_opts" \
		UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
		./$$test_bin "$(abspath $(TARGET_LEAKS))"; \
	done

lint: style-check format-check
	@if command -v $(CLANG_TIDY) >/dev/null 2>&1; then \
		for src in $(LINT_SRCS); do \
			echo "$(CLANG_TIDY) $$src"; \
			$(CLANG_TIDY) --quiet "$$src" -- -Iinclude -std=c99 || exit 1; \
		done; \
		for src in $(LINT_TESTS) $(LINT_TEST_SUPPORT); do \
			echo "$(CLANG_TIDY) $$src"; \
			$(CLANG_TIDY) --quiet "$$src" -- -Iinclude -Itests/support \
				-Itests/support/stubs -std=c99 -D_POSIX_C_SOURCE=200809L -DTF_TEST || exit 1; \
		done; \
	elif [ "$${CI:-}" = "true" ]; then \
		echo "error: $(CLANG_TIDY) is required in CI" >&2; \
		exit 1; \
	else \
		echo "lint: $(CLANG_TIDY) not found, skipping"; \
	fi
	@if command -v $(CPPCHECK) >/dev/null 2>&1; then \
		$(CPPCHECK) --enable=warning,performance,portability \
			--error-exitcode=1 --std=c99 --suppress=missingIncludeSystem \
			--suppress=unusedFunction \
			--suppress=normalCheckLevelMaxBranches \
			--suppress='nullPointerRedundantCheck:tests/*' \
			--suppress='doubleFree:tests/*' \
			-Iinclude -Itests/support -Itests/support/stubs \
			$(LINT_SRCS) $(LINT_TESTS) $(LINT_TEST_SUPPORT); \
	elif [ "$${CI:-}" = "true" ]; then \
		echo "error: $(CPPCHECK) is required in CI" >&2; \
		exit 1; \
	else \
		echo "lint: $(CPPCHECK) not found, skipping"; \
	fi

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

style-check:
	@SPDX_LICENSE='$(SPDX_LICENSE)' sh tools/style-check.sh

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
	rm -rf $(BUILD_DIR)

-include $(DEPS)
