#define _DEFAULT_SOURCE

#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <fcntl.h>

/* Buffer limits, constants and static shell messages */
#define MAX_BUFFER_SIZE 4096
#define MAX_PROMPT_SIZE 128
#define MAX_CMD_NAME 256
#define MAX_ARGS 64
#define MAX_BG_JOBS 32
#define ARG_DELIMITERS " \t"
#define REDIR_IN "<"
#define REDIR_OUT ">"
#define PIPE_CHAR '|'
#define BG_CHAR '&'
#define PIPE_FDS 2
#define PIPE_READ 0
#define PIPE_WRITE 1
#define FILE_PERMISSIONS 0644
#define WELCOME_MSG "Welcome to ENSEA Tiny Shell.\nType 'exit' to quit.\n"
#define PROMPT "enseash % "
#define PROMPT_BG_FORMAT "enseash [%d&] %% "
#define PROMPT_EXIT_MS_FORMAT "enseash [exit:%d|%ldms] %% "
#define PROMPT_EXIT_S_FORMAT "enseash [exit:%d|%lds] %% "
#define PROMPT_SIGN_MS_FORMAT "enseash [sign:%d|%ldms] %% "
#define PROMPT_SIGN_S_FORMAT "enseash [sign:%d|%lds] %% "
#define BG_START_FORMAT "[%d] %d\n"
#define BG_END_FORMAT "[%d]+ Ended: %s\n"
#define ERROR_EXEC_MSG "Command not found or execution failed.\n"
#define ERROR_FORK_MSG "Failed to create child process.\n"
#define ERROR_OPEN_MSG "Failed to open redirection file.\n"
#define ERROR_PIPE_MSG "Failed to create pipe.\n"
#define ERROR_BG_FULL_MSG "Too many background processes.\n"
#define EXIT_MESSAGE "exit"
#define BYE_MSG "Bye Bye...\n"
#define NO_STATUS (-1)
#define MS_PER_SEC 1000
#define US_PER_MS 1000
#define NS_PER_MS 1000000

/*
 * Structure holding one background job (Question 9a).
 */
struct bg_job {
    int active;                 /* 1 if running, 0 if slot is free */
    int job_id;                 /* Job number shown in [1] */
    pid_t pid;                  /* Child process ID */
    char command[MAX_CMD_NAME]; /* Original command string */
};

/*
 * Writes a null-terminated string to standard output using write().
 */
void display_message(const char *message) {
    write(STDOUT_FILENO, message, strnlen(message, MAX_BUFFER_SIZE));
}

/*
 * Counts how many background jobs are currently running.
 */
int count_active_jobs(struct bg_job jobs[]) {
    int count = 0;
    for (int i = 0; i < MAX_BG_JOBS; i++) {
        if (jobs[i].active) {
            count++;
        }
    }
    return count;
}

/*
 * Displays the prompt: background count [N&], or exit/signal status with time.
 */
void display_prompt(int status, long elapsed_ms, int show_bg_prompt, int active_jobs) {
    char prompt[MAX_PROMPT_SIZE];

    if (show_bg_prompt && active_jobs > 0) {
        snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_BG_FORMAT, active_jobs);
        display_message(prompt);
        return;
    }

    if (status == NO_STATUS) {
        display_message(PROMPT);
        return;
    }

    if (WIFEXITED(status)) {
        if (elapsed_ms >= MS_PER_SEC) {
            snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_EXIT_S_FORMAT,
                     WEXITSTATUS(status), elapsed_ms / MS_PER_SEC);
        } else {
            snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_EXIT_MS_FORMAT,
                     WEXITSTATUS(status), elapsed_ms);
        }
    } else if (WIFSIGNALED(status)) {
        if (elapsed_ms >= MS_PER_SEC) {
            snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_SIGN_S_FORMAT,
                     WTERMSIG(status), elapsed_ms / MS_PER_SEC);
        } else {
            snprintf(prompt, MAX_PROMPT_SIZE, PROMPT_SIGN_MS_FORMAT,
                     WTERMSIG(status), elapsed_ms);
        }
    } else {
        display_message(PROMPT);
        return;
    }

    display_message(prompt);
}

/*
 * Computes wall-clock elapsed time in milliseconds between start and end.
 */
long compute_elapsed_ms(struct timespec start, struct timespec end) {
    long seconds = end.tv_sec - start.tv_sec;
    long nanoseconds = end.tv_nsec - start.tv_nsec;
    return seconds * MS_PER_SEC + nanoseconds / NS_PER_MS;
}

/*
 * Computes CPU time in milliseconds from struct rusage returned by wait4().
 */
long compute_rusage_ms(struct rusage usage) {
    long total_sec = usage.ru_utime.tv_sec + usage.ru_stime.tv_sec;
    long total_usec = usage.ru_utime.tv_usec + usage.ru_stime.tv_usec;
    return total_sec * MS_PER_SEC + total_usec / US_PER_MS;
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
            *input_file = strtok(NULL, ARG_DELIMITERS);
        } else if (strncmp(token, REDIR_OUT, MAX_BUFFER_SIZE) == 0) {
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
 * Redirects stdin and/or stdout to the given files inside a child process.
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
 * Parses and runs a single command inside an already-forked child process.
 */
void run_child_command(char *command) {
    char *argv[MAX_ARGS];
    char *input_file = NULL;
    char *output_file = NULL;

    if (parse_command(command, argv, &input_file, &output_file) == 0) {
        exit(EXIT_SUCCESS);
    }

    apply_redirections(input_file, output_file);
    execvp(argv[0], argv);
    display_message(ERROR_EXEC_MSG);
    exit(EXIT_FAILURE);
}

/*
 * Finds the first '|' character in a command string, or returns NULL if none.
 */
char *find_pipe(char *command) {
    size_t length = strnlen(command, MAX_BUFFER_SIZE);
    for (size_t i = 0; i < length; i++) {
        if (command[i] == PIPE_CHAR) {
            return &command[i];
        }
    }
    return NULL;
}

/*
 * Checks if the command ends with '&'. If so, removes '&' and returns 1.
 */
int is_background_command(char *command) {
    size_t length = strnlen(command, MAX_BUFFER_SIZE);

    /* Skip trailing spaces or tabs */
    while (length > 0 && (command[length - 1] == ' ' || command[length - 1] == '\t')) {
        length--;
    }

    if (length > 0 && command[length - 1] == BG_CHAR) {
        command[length - 1] = '\0';
        return 1;
    }

    return 0;
}

/*
 * Stores a newly started background process in the jobs array and prints "[id] pid".
 */
void add_background_job(struct bg_job jobs[], pid_t pid, const char *original_cmd) {
    char info[MAX_PROMPT_SIZE];

    for (int i = 0; i < MAX_BG_JOBS; i++) {
        if (!jobs[i].active) {
            jobs[i].active = 1;
            jobs[i].job_id = i + 1;
            jobs[i].pid = pid;
            strncpy(jobs[i].command, original_cmd, MAX_CMD_NAME - 1);
            jobs[i].command[MAX_CMD_NAME - 1] = '\0';

            snprintf(info, MAX_PROMPT_SIZE, BG_START_FORMAT, jobs[i].job_id, pid);
            display_message(info);
            return;
        }
    }

    display_message(ERROR_BG_FULL_MSG);
}

/*
 * Checks all background jobs without blocking using wait4(..., WNOHANG, &usage)
 * (Questions 9b, 9c, 9d). Returns 1 if at least one job finished.
 */
int check_background_jobs(struct bg_job jobs[], int *last_status, long *last_elapsed_ms) {
    int finished_any = 0;
    char info[MAX_BUFFER_SIZE];

    for (int i = 0; i < MAX_BG_JOBS; i++) {
        if (!jobs[i].active) {
            continue;
        }

        int status;
        struct rusage usage;
        pid_t res = wait4(jobs[i].pid, &status, WNOHANG, &usage);

        if (res > 0) {
            snprintf(info, MAX_BUFFER_SIZE, BG_END_FORMAT, jobs[i].job_id, jobs[i].command);
            display_message(info);

            /* wait4() fills rusage with the real CPU time (user + system) of the child */
            *last_status = status;
            *last_elapsed_ms = compute_rusage_ms(usage);
            jobs[i].active = 0;
            finished_any = 1;
        }
    }

    return finished_any;
}

/*
 * Executes a command in the background without waiting for it to finish.
 */
void execute_background_command(char *command, const char *original_cmd, struct bg_job jobs[]) {
    pid_t pid = fork();
    if (pid < 0) {
        display_message(ERROR_FORK_MSG);
        return;
    }

    if (pid == 0) {
        run_child_command(command);
    }

    add_background_job(jobs, pid, original_cmd);
}

/*
 * Executes two commands connected by a pipe: left_cmd | right_cmd.
 */
int execute_pipe_command(char *left_cmd, char *right_cmd, long *elapsed_ms) {
    int pipefd[PIPE_FDS];
    int status = NO_STATUS;
    struct timespec start;
    struct timespec end;
    struct rusage usage;

    if (pipe(pipefd) < 0) {
        display_message(ERROR_PIPE_MSG);
        return NO_STATUS;
    }

    clock_gettime(CLOCK_MONOTONIC, &start);

    pid_t pid1 = fork();
    if (pid1 < 0) {
        display_message(ERROR_FORK_MSG);
        close(pipefd[PIPE_READ]);
        close(pipefd[PIPE_WRITE]);
        return NO_STATUS;
    }
    if (pid1 == 0) {
        dup2(pipefd[PIPE_WRITE], STDOUT_FILENO);
        close(pipefd[PIPE_READ]);
        close(pipefd[PIPE_WRITE]);
        run_child_command(left_cmd);
    }

    pid_t pid2 = fork();
    if (pid2 < 0) {
        display_message(ERROR_FORK_MSG);
        close(pipefd[PIPE_READ]);
        close(pipefd[PIPE_WRITE]);
        wait4(pid1, NULL, 0, NULL);
        return NO_STATUS;
    }
    if (pid2 == 0) {
        dup2(pipefd[PIPE_READ], STDIN_FILENO);
        close(pipefd[PIPE_READ]);
        close(pipefd[PIPE_WRITE]);
        run_child_command(right_cmd);
    }

    close(pipefd[PIPE_READ]);
    close(pipefd[PIPE_WRITE]);

    wait4(pid1, NULL, 0, NULL);
    wait4(pid2, &status, 0, &usage);

    clock_gettime(CLOCK_MONOTONIC, &end);
    *elapsed_ms = compute_elapsed_ms(start, end);

    return status;
}

/*
 * Executes a single foreground command and waits for it with wait4().
 */
int execute_single_command(char *command, long *elapsed_ms) {
    int status;
    struct timespec start;
    struct timespec end;
    struct rusage usage;

    clock_gettime(CLOCK_MONOTONIC, &start);

    pid_t pid = fork();
    if (pid < 0) {
        display_message(ERROR_FORK_MSG);
        return NO_STATUS;
    }

    if (pid == 0) {
        run_child_command(command);
    }

    wait4(pid, &status, 0, &usage);
    clock_gettime(CLOCK_MONOTONIC, &end);
    *elapsed_ms = compute_elapsed_ms(start, end);

    return status;
}

/*
 * Dispatches between a piped command (cmd1 | cmd2) and a regular foreground command.
 */
int execute_foreground_command(char *command, long *elapsed_ms) {
    char *pipe_pos = find_pipe(command);

    if (pipe_pos != NULL) {
        *pipe_pos = '\0';
        return execute_pipe_command(command, pipe_pos + 1, elapsed_ms);
    }

    return execute_single_command(command, elapsed_ms);
}

int main(void) {
    char buffer[MAX_BUFFER_SIZE];
    char original_cmd[MAX_CMD_NAME];
    struct bg_job jobs[MAX_BG_JOBS];
    ssize_t bytes_read;
    int status = NO_STATUS;
    long elapsed_ms = 0;
    int show_bg_prompt = 0;

    /* Mark all background job slots as free */
    for (int i = 0; i < MAX_BG_JOBS; i++) {
        jobs[i].active = 0;
    }

    display_message(WELCOME_MSG);

    /* Main REPL (Read-Eval-Print Loop) */
    while (1) {
        display_prompt(status, elapsed_ms, show_bg_prompt, count_active_jobs(jobs));

        bytes_read = read(STDIN_FILENO, buffer, MAX_BUFFER_SIZE - 1);
        if (bytes_read <= 0) {
            break;
        }

        /* Null-terminate and remove the trailing newline */
        buffer[bytes_read] = '\0';
        if (buffer[bytes_read - 1] == '\n') {
            buffer[bytes_read - 1] = '\0';
        }

        /* Check if any background job has finished since last prompt */
        if (check_background_jobs(jobs, &status, &elapsed_ms)) {
            show_bg_prompt = 0;
        }

        /* Ignore empty lines */
        if (strnlen(buffer, MAX_BUFFER_SIZE) == 0) {
            continue;
        }

        /* Built-in exit command */
        if (strncmp(buffer, EXIT_MESSAGE, MAX_BUFFER_SIZE) == 0) {
            break;
        }

        /* Keep a copy of the full command before '&' is removed */
        strncpy(original_cmd, buffer, MAX_CMD_NAME - 1);
        original_cmd[MAX_CMD_NAME - 1] = '\0';

        if (is_background_command(buffer)) {
            execute_background_command(buffer, original_cmd, jobs);
            show_bg_prompt = 1;
        } else {
            status = execute_foreground_command(buffer, &elapsed_ms);
            show_bg_prompt = 0;
        }
    }

    display_message(BYE_MSG);
    return 0;
}
