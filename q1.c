#include <unistd.h>
#include <string.h>

/* Buffer limit and static shell messages to avoid magic numbers */
#define MAX_MSG_SIZE 4096
#define WELCOME_MSG "Welcome to ENSEA Tiny Shell.\nType 'exit' to quit.\n"
#define PROMPT "enseash % "

/*
 * Writes a null-terminated string to standard output using the write syscall
 * instead of printf to ensure compatibility with low-level read/write I/O.
 */
void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_MSG_SIZE));
}

int main(void) {
    /* Display initial greeting and shell prompt upon startup */
    display_message(WELCOME_MSG);
    display_message(PROMPT);

    return 0;
}