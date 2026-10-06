#C
CC	:= gcc
STD	:= c99
CFLAGS	:= -std=$(STD) -Wall -Wextra

TARGET	:= build/app
SRCS	:= $(wildcard src/*.c)
HDRS	:= $(wildcard src/*.h)

OBJ_DIR   := build/obj
OBJS      := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(SRCS))

DB		:= compile_commands.json
TOOLS := bear clang-tidy clang-format cppcheck

#C++ (google tests)
CXX	:= g++
CXXFLAGS := -std=c++17 -Wall -Wextra

LIB_OBJS  := $(filter-out $(OBJ_DIR)/main.o,$(OBJS))

TEST_SRCS := $(wildcard tests/*.cpp)
TEST_BIN  := build/tests
GTEST_LIBS := -lgtest -lgtest_main -pthread

.PHONY: build format check build-check clean .check-tools test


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

# builds database with bear (required for clang-tidy)
# TODO: this compiles twice during build-check (once for bear, secondly for the build target)
$(DB): $(SRCS) $(HDRS) | .check-tools
	@$(MAKE) clean
	bear -- $(CC) $(CFLAGS) -fsyntax-only $(SRCS)

# forcefully formats with clang-format
format: | .check-tools
	clang-format -i -Werror $(SRCS) $(HDRS)

# checks with all tools (no writes)
check: $(DB) | .check-tools
	clang-format --dry-run -Werror $(SRCS) $(HDRS)
	cppcheck --enable=warning,style,performance,portability --std=$(STD) --error-exitcode=1 --quiet src
	clang-tidy -p . $(SRCS)

build-check: check build


# tests
# links all objects (except main) to gtest source files (that are #include-d) and compiles with g++
$(TEST_BIN): $(LIB_OBJS) $(TEST_SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Isrc $(TEST_SRCS) $(LIB_OBJS) $(GTEST_LIBS) -o $@

# compiles and runs tests
test: $(TEST_BIN)
	./$(TEST_BIN)


# deletes all build files
clean:
	@rm -rf build $(DB)