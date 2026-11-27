#C
CC	:= gcc
STD	:= c99
CFLAGS	:= -std=$(STD) -Wall -Wextra

ROOT_TARGET := ifj26
TARGET	:= build/app
SRCS	:= $(wildcard src/*.c)
HDRS	:= $(wildcard src/*.h)

OBJ_DIR   := build/obj
OBJS      := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(SRCS))

TOOLS := clang-tidy clang-format cppcheck

#C++ (google tests)
CXX	:= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -DCOMPILER_BIN=\"./$(TARGET)\"

LIB_OBJS  := $(filter-out $(OBJ_DIR)/main.o,$(OBJS))

TEST_SRCS := $(wildcard tests/*.cpp tests/*/*.cpp)
TEST_BIN  := build/tests
GTEST_LIBS := -lgtest -lgtest_main -pthread

# submission archive
ARCHIVE   ?= xotevrd00.zip
REQ_FILES := Makefile dokumentace.pdf rozdeleni rozsireni

.DEFAULT_GOAL := all
.PHONY: all build format check build-check clean .check-tools test pack
.SECONDEXPANSION:
.PRECIOUS: $(TEST_BIN)_%


# default target: compiles single executable into project root without keeping .o files
$(ROOT_TARGET): $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) $(SRCS) -o $@

all: $(ROOT_TARGET)


# creates .o files into /build/obj
$(OBJ_DIR)/%.o: src/%.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# links all .o files into app binary
$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(OBJS) -o $@

build: $(TARGET)


# checks if all needed tools are installed
.check-tools:
	@for tool in $(TOOLS); do \
		if ! which $$tool > /dev/null 2>&1; then \
			echo "Required tool '$$tool' not installed or included in PATH" >&2; \
			exit 1; \
		fi \
	done

# forcefully formats with clang-format
format: | .check-tools
	clang-format -i -Werror $(SRCS) $(HDRS)

# checks with all tools (no writes)
check: | .check-tools
	cppcheck --enable=warning,style,performance,portability --std=$(STD) --error-exitcode=1 --quiet src
	clang-tidy $(SRCS) -- $(CFLAGS) -Isrc

build-check: check build


# tests (all)
# links all objects (except main) to gtest source files (that are #include-d) and compiles with g++
$(TEST_BIN): $(LIB_OBJS) $(TEST_SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Isrc $(TEST_SRCS) $(LIB_OBJS) $(GTEST_LIBS) -o $@

# compiles and runs all tests
test: $(TEST_BIN) $(TARGET)
	./$(TEST_BIN)


# tests (single module via `make test-<module>`)
$(TEST_BIN)_%: $(LIB_OBJS) $$(wildcard tests/$$*/*.cpp) $(HDRS)
	@if [ -z "$(wildcard tests/$*/*.cpp)" ]; then \
		echo "No test files found in tests/$*/" >&2; \
		exit 1; \
	fi
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Isrc $(wildcard tests/$*/*.cpp) $(LIB_OBJS) $(GTEST_LIBS) -o $@

test-%: $(TEST_BIN)_% $(TARGET)
	./$<


# deletes all build files and root binary
clean:
	@rm -rf build $(ROOT_TARGET) $(ARCHIVE)


# submission archive creation
pack:
	@command -v zip >/dev/null 2>&1 || { echo "Error: 'zip' is not installed" >&2; exit 1; }
	@for f in $(REQ_FILES); do \
		if [ ! -f "$$f" ]; then \
			echo "Error: missing required file '$$f'" >&2; \
			exit 1; \
		fi; \
	done
	@for f in rozdeleni rozsireni; do \
		if LC_ALL=C grep -q "$$(printf '\r')" "$$f"; then \
			echo "Error: '$$f' contains CRLF line endings (Unix LF required)" >&2; \
			exit 1; \
		fi; \
		if [ -s "$$f" ] && [ "$$(tail -c 1 "$$f" | wc -l)" -ne 1 ]; then \
			echo "Error: '$$f' must end with a Unix newline (LF)" >&2; \
			exit 1; \
		fi; \
	done
	@awk -F: 'NF!=3 || $$1 !~ /^[0-9]+$$/ || $$2 == "" || $$3 !~ /^[0-9]+$$/ {bad=1; exit 1} {sum+=$$3} END {exit (bad || sum != 100)}' rozdeleni || { \
		echo "Error: 'rozdeleni' has invalid format or percentages do not sum to 100" >&2; \
		exit 1; \
	}
	@rm -f $(ARCHIVE)
	zip -q $(ARCHIVE) $(REQ_FILES) $(SRCS) $(HDRS)
	@echo "Created $(ARCHIVE)"
	@if command -v unzip >/dev/null 2>&1; then unzip -l $(ARCHIVE); fi