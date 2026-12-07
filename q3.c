#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_MSG_LEN 256
#define MAX_CMD_LEN 256
#define CHILD_PID 0
#define SYS_ERROR (-1)
#define EMPTY_READ 0
#define STR_EQUAL 0

#define WELCOME_MSG "Bienvenue dans le Shell ENSEA.\nPour quitter, tapez 'exit'.\n"
#define PROMPT_MSG "enseash % "
#define BYE_MSG "Bye bye...\n"
#define EXIT_CMD "exit"
#define EXEC_ERR_MSG "Command not found.\n"

/* Writes a message to standard output using the write system call. */
static void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_MSG_LEN));
}

/* Reads a command from standard input and strips the trailing newline. */
static ssize_t read_command(char *buffer, size_t max_len) {
    ssize_t bytes_read = read(STDIN_FILENO, buffer, max_len - 1);
    if (bytes_read <= EMPTY_READ) {
        return bytes_read;
    }

    buffer[bytes_read] = '\0';
    if (buffer[bytes_read - 1] == '\n') {
        buffer[bytes_read - 1] = '\0';
    }
    return bytes_read;
}

/* Returns non-zero if the user entered the built-in exit command. */
static int is_exit_command(const char *command) {
    return strncmp(command, EXIT_CMD, MAX_CMD_LEN) == STR_EQUAL;
}

/* Forks a child process to execute a simple command (no arguments) and waits for it. */
static void execute_command(const char *command) {
    pid_t pid = fork();

    if (pid == SYS_ERROR) {
        return;
    }

    if (pid == CHILD_PID) {
        /* Child process: replace image with the requested command from PATH. */
        execlp(command, command, (char *)NULL);
        display_message(EXEC_ERR_MSG);
        exit(EXIT_FAILURE);
    }

    /* Parent process: wait until the child finishes before showing the next prompt. */
    wait(NULL);
}

int main(void) {
    char command[MAX_CMD_LEN];

    display_message(WELCOME_MSG);

    /* Main Read-Eval-Print Loop (REPL). */
    while (1) {
        display_message(PROMPT_MSG);

        /* Exit on Ctrl+D (EOF) or read error. */
        if (read_command(command, MAX_CMD_LEN) <= EMPTY_READ) {
            break;
        }

        /* Exit when the user types "exit". */
        if (is_exit_command(command)) {
            break;
        }

        /* Ignore empty lines when the user just presses Enter. */
        if (command[0] != '\0') {
            execute_command(command);
        }
    }

    display_message(BYE_MSG);
    return EXIT_SUCCESS;
}
