CC	:= gcc
STD	:= c99
CFLAGS	:= -Wall -Wextra

TARGET	:= build/app
SRCS	:= $(wildcard src/*.c)
HDRS	:= $(wildcard src/*.h)
DB		:= compile_commands.json

TOOLS := bear clang-tidy clang-format cppcheck

.PHONY: build format check build-check clean .check-tools

#TODO: make this depend on .o files if compilation slows down, so only the changes compile again
build:
	@mkdir -p $(dir $(TARGET))
	$(CC) -std=$(STD) $(CFLAGS) $(SRCS) -o $(TARGET)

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
	bear -- $(CC) -std=$(STD) $(CFLAGS) -fsyntax-only $(SRCS)

format: | .check-tools
	clang-format -i -Werror $(SRCS) $(HDRS)

check: $(DB) | .check-tools
	clang-format --dry-run -Werror $(SRCS) $(HDRS)
	cppcheck --enable=warning,style,performance,portability --std=$(STD) --error-exitcode=1 --quiet src
	clang-tidy -p . $(SRCS)

build-check: check build

clean:
	@rm -rf $(dir $(TARGET)) $(DB)