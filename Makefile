# Host-side unit tests for the portable C core (no Android needed).
CFLAGS=-std=c11 -Wall -Wextra -Werror -Wno-misleading-indentation -g -fsanitize=address,undefined
test: tests/test_core.c core/*.c
	$(CC) $(CFLAGS) -o tests/run tests/test_core.c $(filter-out core/database.c,$(wildcard core/*.c)) -lm && ./tests/run
	$(CC) $(CFLAGS) -w -o tests/run_input tests/test_input.c ui/*.c $(filter-out core/database.c,$(wildcard core/*.c)) -lm && ./tests/run_input
