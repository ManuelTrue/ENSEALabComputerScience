#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <stdio.h>

/* Buffer limits and static shell messages to avoid magic numbers */
#define MAX_BUFFER_SIZE 4096
#define MAX_PROMPT_SIZE 64
#define WELCOME_MSG "Welcome to ENSEA Tiny Shell.\nType 'exit' to quit.\n"
#define PROMPT "enseash % "
#define PROMPT_EXIT_FORMAT "enseash [exit:%d] %% "
#define PROMPT_SIGN_FORMAT "enseash [sign:%d] %% "
#define ERROR_EXEC_MSG "Command not found or execution failed.\n"
#define ERROR_FORK_MSG "Failed to create child process.\n"
#define EXIT_MESSAGE "exit"
#define BYE_MSG "Bye Bye...\n"
#define NO_STATUS (-1)

/*
 * Writes a null-terminated string to standard output using the write syscall
 * instead of printf to avoid buffering conflicts with read/write I/O.
 */
void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_BUFFER_SIZE));
}

/*
 * Displays the prompt with the exit code or the signal of the previous command.
 * Before the first command (status == NO_STATUS), the simple prompt is shown.
 */
void display_prompt(int status) {
    char prompt[MAX_PROMPT_SIZE];

    if (status == NO_STATUS) {
        display_message(PROMPT);
        return;
    }

    if (WIFEXITED(status)) {
        /* Normal termination: show the value given to exit() / return */
        snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_EXIT_FORMAT, WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        /* Killed by a signal: show the signal number (ex: 9 for SIGKILL) */
        snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_SIGN_FORMAT, WTERMSIG(status));
    } else {
        display_message(PROMPT);
        return;
    }

    display_message(prompt);
}

/*
 * Spawns a child process to execute a single command without arguments.
 * The parent blocks until the child process terminates and returns its status.
 */
int execute_simple_command(const char *command) {
    int status;
    pid_t pid = fork();

    if (pid < 0) {
        display_message(ERROR_FORK_MSG);
        return NO_STATUS;
    }

    if (pid == 0) {
        /* Child process: replace process image with the requested command */
        execlp(command, command, (char *)NULL);

        /* execlp only returns if an error occurs  */
        display_message(ERROR_EXEC_MSG);
        exit(EXIT_FAILURE);
    }

    /* Parent process: wait for the child and get its termination status */
    wait(&status);
    return status;
}

int main(void) {
    char buffer[MAX_BUFFER_SIZE];
    ssize_t bytes_read;
    int status = NO_STATUS;

    display_message(WELCOME_MSG);

    /* Main REPL (Read-Eval-Print Loop) */
    while (1) {
        /* Prompt shows the result of the previous command */
        display_prompt(status);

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

        /* Keep the status to display it in the next prompt */
        status = execute_simple_command(buffer);
    }

    display_message(BYE_MSG);
    return 0;
}
