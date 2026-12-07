#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <stdlib.h>

/* Buffer limits and static shell messages to avoid magic numbers */
#define MAX_BUFFER_SIZE 4096
#define WELCOME_MSG "Welcome to ENSEA Tiny Shell.\nType 'exit' to quit.\n"
#define PROMPT "enseash % "
#define ERROR_EXEC_MSG "Command not found or execution failed.\n"
#define ERROR_FORK_MSG "Failed to create child process.\n"
#define EXIT_MESSAGE "exit"

/*
 * Writes a null-terminated string to standard output using the write syscall
 * instead of printf to avoid buffering conflicts with read/write I/O.
 */
void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_BUFFER_SIZE));
}

/*
 * Spawns a child process to execute a single command without arguments.
 * The parent blocks until the child process terminates.
 */
void execute_simple_command(const char *command) {
    pid_t pid = fork();

    if (pid < 0) {
        display_message(ERROR_FORK_MSG);
        return;
    }

    if (pid == 0) {
        /* Child process: replace process image with the requested command */
        execlp(command, command, (char *)NULL);

        /* execlp only returns if an error occurs  */
        display_message(ERROR_EXEC_MSG);
        exit(EXIT_FAILURE);
        
    } else {
        /* Parent process: wait for the child process to complete (to avoid zombie) */
        int status;
        wait(&status);
    }
}

int main(void) {
    char buffer[MAX_BUFFER_SIZE];
    ssize_t bytes_read;

    display_message(WELCOME_MSG);

    /* Main REPL (Read-Eval-Print Loop) */
    while (1) {
        display_message(PROMPT);

        /* Read user input from standard input, leaving space for '\0' */
        bytes_read = read(STDIN_FILENO, buffer, MAX_BUFFER_SIZE - 1);
        if (bytes_read <= 0) {
            /* Ctrl+D (EOF): read returns 0, leave the shell */
            break;
        }

        /* Null-terminate the string and strip the trailing newline character */
        buffer[bytes_read] = '\0';
        if (buffer[bytes_read - 1] == '\n') {
            buffer[bytes_read - 1] = '\0';
        }

        /* Built-in command: leave the shell when the user types "exit" */
        if (strncmp(buffer, EXIT_MESSAGE, MAX_BUFFER_SIZE) == 0) {
            break;
        }

        execute_simple_command(buffer);
    }

    display_message("Bye Bye...\n");
    return 0;
}