CC = clang
CFLAGS = -Os -flto -ffunction-sections -fdata-sections \
         -fno-unwind-tables -fno-asynchronous-unwind-tables \
         -fno-stack-protector -Wall -Wextra

TARGET = typr
SRC = main.c core.c input.c selection.c highlight.c search.c
HDR = $(wildcard *.h)
DEBUG = debug.c
RUN_ARGS := $(filter-out run all debug memory clean,$(MAKECMDGOALS))

ifneq ($(filter run,$(MAKECMDGOALS)),)
ifneq ($(RUN_ARGS),)
$(RUN_ARGS):
	@:
endif
endif

# Build the optimized editor binary.
all: $(TARGET)

# Link the editor sources into the target binary.
$(TARGET): $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC) $(LDFLAGS)

# Build an unoptimized binary with debug helpers enabled.
debug: $(SRC) $(DEBUG) $(HDR)
	$(CC) -O0 -DDEBUG_EXISTS -Wall -Wextra -o $(TARGET) \
	      $(SRC) $(DEBUG) $(LDFLAGS)

# Run the editor under Valgrind for leak checks.
memory:
	valgrind --leak-check=full ./$(TARGET)

# Remove the built binary.
clean:
	rm -f $(TARGET)

# Build, then run the editor with any extra goals as arguments.
run: $(TARGET)
	./$(TARGET) $(RUN_ARGS)

.PHONY: all debug memory clean run
