#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_MSG_LEN 256
#define WELCOME_MSG "Bienvenue dans le Shell ENSEA.\nPour quitter, tapez 'exit'.\n"
#define PROMPT_MSG "enseash % "

/* Writes a message to standard output. */
static void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_MSG_LEN));
}

int main(void) {
    display_message(WELCOME_MSG);
    display_message(PROMPT_MSG);
    return EXIT_SUCCESS;
}
