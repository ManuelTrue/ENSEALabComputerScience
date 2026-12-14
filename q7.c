#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <fcntl.h>

/* Buffer limits, constants and static shell messages */
#define MAX_BUFFER_SIZE 4096
#define MAX_PROMPT_SIZE 64
#define MAX_ARGS 64
#define ARG_DELIMITERS " \t"
#define REDIR_IN "<"
#define REDIR_OUT ">"
#define FILE_PERMISSIONS 0644
#define WELCOME_MSG "Welcome to ENSEA Tiny Shell.\nType 'exit' to quit.\n"
#define PROMPT "enseash % "
#define PROMPT_EXIT_FORMAT "enseash [exit:%d|%ldms] %% "
#define PROMPT_SIGN_FORMAT "enseash [sign:%d|%ldms] %% "
#define ERROR_EXEC_MSG "Command not found or execution failed.\n"
#define ERROR_FORK_MSG "Failed to create child process.\n"
#define ERROR_OPEN_MSG "Failed to open redirection file.\n"
#define EXIT_MESSAGE "exit"
#define BYE_MSG "Bye Bye...\n"
#define NO_STATUS (-1)
#define MS_PER_SEC 1000
#define NS_PER_MS 1000000

/*
 * Writes a null-terminated string to standard output using write().
 */
void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_BUFFER_SIZE));
}

/*
 * Displays the prompt with exit code or signal and execution time in ms.
 */
void display_prompt(int status, long elapsed_ms) {
    char prompt[MAX_PROMPT_SIZE];

    if (status == NO_STATUS) {
        display_message(PROMPT);
        return;
    }

    if (WIFEXITED(status)) {
        snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_EXIT_FORMAT, WEXITSTATUS(status), elapsed_ms);
    } else if (WIFSIGNALED(status)) {
        snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_SIGN_FORMAT, WTERMSIG(status), elapsed_ms);
    } else {
        display_message(PROMPT);
        return;
    }

    display_message(prompt);
}

/*
 * Computes the elapsed time in milliseconds between start and end.
 */
long compute_elapsed_ms(struct timespec start, struct timespec end) {
    long seconds = end.tv_sec - start.tv_sec;
    long nanoseconds = end.tv_nsec - start.tv_nsec;
    return seconds * MS_PER_SEC + nanoseconds / NS_PER_MS;
}

/*
 * Splits a command line into arguments and detects '<' and '>' redirections.
 */
int parse_command(char *command, char *argv[], char **input_file, char **output_file) {
    int count = 0;
    char *token = strtok(command, ARG_DELIMITERS);

    *input_file = NULL;
    *output_file = NULL;

    while (token != NULL && count < MAX_ARGS - 1) {
        if (strncmp(token, REDIR_IN, MAX_BUFFER_SIZE) == 0) {
            /* Next token is the input filename */
            *input_file = strtok(NULL, ARG_DELIMITERS);
        } else if (strncmp(token, REDIR_OUT, MAX_BUFFER_SIZE) == 0) {
            /* Next token is the output filename */
            *output_file = strtok(NULL, ARG_DELIMITERS);
        } else {
            argv[count] = token;
            count++;
        }
        token = strtok(NULL, ARG_DELIMITERS);
    }

    argv[count] = NULL;
    return count;
}

/*
 * Redirects stdin and/or stdout to the given files inside the child process.
 */
void apply_redirections(const char *input_file, const char *output_file) {
    if (input_file != NULL) {
        int fd_in = open(input_file, O_RDONLY);
        if (fd_in < 0) {
            display_message(ERROR_OPEN_MSG);
            exit(EXIT_FAILURE);
        }
        dup2(fd_in, STDIN_FILENO);
        close(fd_in);
    }

    if (output_file != NULL) {
        int fd_out = open(output_file, O_WRONLY | O_CREAT | O_TRUNC, FILE_PERMISSIONS);
        if (fd_out < 0) {
            display_message(ERROR_OPEN_MSG);
            exit(EXIT_FAILURE);
        }
        dup2(fd_out, STDOUT_FILENO);
        close(fd_out);
    }
}

/*
 * Executes a command with optional '<' and '>' redirections.
 */
int execute_command(char *command, long *elapsed_ms) {
    char *argv[MAX_ARGS];
    char *input_file = NULL;
    char *output_file = NULL;
    int status;
    struct timespec start;
    struct timespec end;

    if (parse_command(command, argv, &input_file, &output_file) == 0) {
        return NO_STATUS;
    }

    clock_gettime(CLOCK_MONOTONIC, &start);

    pid_t pid = fork();
    if (pid < 0) {
        display_message(ERROR_FORK_MSG);
        return NO_STATUS;
    }

    if (pid == 0) {
        apply_redirections(input_file, output_file);
        execvp(argv[0], argv);
        display_message(ERROR_EXEC_MSG);
        exit(EXIT_FAILURE);
    }

    wait(&status);
    clock_gettime(CLOCK_MONOTONIC, &end);
    *elapsed_ms = compute_elapsed_ms(start, end);

    return status;
}

int main(void) {
    char buffer[MAX_BUFFER_SIZE];
    ssize_t bytes_read;
    int status = NO_STATUS;
    long elapsed_ms = 0;

    display_message(WELCOME_MSG);

    /* Main REPL (Read-Eval-Print Loop) */
    while (1) {
        display_prompt(status, elapsed_ms);

        bytes_read = read(STDIN_FILENO, buffer, MAX_BUFFER_SIZE - 1);
        if (bytes_read <= 0) {
            break;
        }

        /* Null-terminate and remove the trailing newline */
        buffer[bytes_read] = '\0';
        if (buffer[bytes_read - 1] == '\n') {
            buffer[bytes_read - 1] = '\0';
        }

        /* Ignore empty lines */
        if (strnlen(buffer, MAX_BUFFER_SIZE) == 0) {
            continue;
        }

        /* Built-in exit command */
        if (strncmp(buffer, EXIT_MESSAGE, MAX_BUFFER_SIZE) == 0) {
            break;
        }

        status = execute_command(buffer, &elapsed_ms);
    }

    display_message(BYE_MSG);
    return 0;
}
