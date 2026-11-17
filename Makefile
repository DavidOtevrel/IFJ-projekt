#C
CC	:= gcc
STD	:= c99
CFLAGS	:= -std=$(STD) -Wall -Wextra

TARGET	:= build/app
SRCS	:= $(wildcard src/*.c)
HDRS	:= $(wildcard src/*.h)

OBJ_DIR   := build/obj
OBJS      := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(SRCS))

TOOLS := clang-tidy clang-format cppcheck

#C++ (google tests)
CXX	:= g++
CXXFLAGS := -std=c++17 -Wall -Wextra

LIB_OBJS  := $(filter-out $(OBJ_DIR)/main.o,$(OBJS))

TEST_SRCS := $(wildcard tests/*.cpp tests/*/*.cpp)
TEST_BIN  := build/tests
GTEST_LIBS := -lgtest -lgtest_main -pthread

.PHONY: build format check build-check clean .check-tools test
.SECONDEXPANSION:
.PRECIOUS: $(TEST_BIN)_%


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
test: $(TEST_BIN)
	./$(TEST_BIN)


# tests (single module via `make test-<module>`)
$(TEST_BIN)_%: $(LIB_OBJS) $$(wildcard tests/$$*/*.cpp) $(HDRS)
	@if [ -z "$(wildcard tests/$*/*.cpp)" ]; then \
		echo "No test files found in tests/$*/" >&2; \
		exit 1; \
	fi
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Isrc $(wildcard tests/$*/*.cpp) $(LIB_OBJS) $(GTEST_LIBS) -o $@

test-%: $(TEST_BIN)_%
	./$<


# deletes all build files
clean:
	@rm -rf build