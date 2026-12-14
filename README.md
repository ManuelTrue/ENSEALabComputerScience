# ENSEA Tiny Shell (enseash)     Manuel ALMENDRA IPIA, Théodore CONDETTE

Micro-shell written in C, without `printf`: all I/O goes through `read` / `write`.

Build: `gcc -Wall -Wextra -o enseash qX.c`

---

## Q1: Welcome message and prompt — [q1.c](q1.c)

Output via the `write` system call on standard output, with a length bounded by `strnlen`.

```c
write(STDOUT_FILENO, message, strnlen(message, MAX_MSG_SIZE));
```

---

## Q2: Executing simple commands (REPL) — [q2.c](q2.c)

**Reading**: `read` does not terminate the string and keeps the `'\n'` → we add `'\0'` and remove the `'\n'`.

```c
bytes_read = read(STDIN_FILENO, buffer, MAX_BUFFER_SIZE - 1);
buffer[bytes_read] = '\0';
if (buffer[bytes_read - 1] == '\n') {
    buffer[bytes_read - 1] = '\0';
}
```

**Execution**: `fork` creates a child, which is replaced by the command via `execlp`; the parent waits with `wait`. Without it 'exelp' would **replaced the terminal** and so interrupt our program.

```c
pid_t pid = fork();
if (pid == 0) {
    execlp(command, command, (char *)NULL); /* only returns on error */
    exit(EXIT_FAILURE);
}
wait(&status);
```

---

## Q3: Exiting the shell with `exit` or `<Ctrl>+D` — [q3.c](q3.c)

- `exit`: built-in command, compared to the buffer (without `'\n'`).
- `<Ctrl>+D`: end of file, `read` returns `0`.

```c
if (bytes_read <= 0) {
    break;                                  /* <Ctrl>+D */
}
if (strncmp(buffer, EXIT_MESSAGE, MAX_BUFFER_SIZE) == 0) {
    break;                                  /* exit */
}
```
---

## Q4: Exit code / signal in the prompt — [q4.c](q4.c)

`wait(&status)` fills `status`, decoded with the `W...` macros:

```c
if (WIFEXITED(status)) {
    snprintf(prompt, MAX_PROMPT_SIZE, "enseash [exit:%d] %% ", WEXITSTATUS(status));
} else if (WIFSIGNALED(status)) {
    snprintf(prompt, MAX_PROMPT_SIZE, "enseash [sign:%d] %% ", WTERMSIG(status));
}
```

```text
enseash % false
enseash [exit:1] % cat        (killed by kill -9)
enseash [sign:9] %
```
here 9 is the code for SIGKILL.

---

## Q5: Measuring execution time with `clock_gettime` — [q5.c](q5.c)
First we add the header '<time.h>' to use time functions.

We record `CLOCK_MONOTONIC` right before `fork()` and right after `wait()`, then convert the difference to milliseconds.

```c
clock_gettime(CLOCK_MONOTONIC, &start);
/* fork() + execlp() + wait(&status) */
clock_gettime(CLOCK_MONOTONIC, &end);
*elapsed_ms = (end.tv_sec - start.tv_sec) * MS_PER_SEC
            + (end.tv_nsec - start.tv_nsec) / NS_PER_MS;


status = execute_simple_command(buffer, &elapsed_ms);
```

```text
enseash % pwd
/home/.../ENSEALabComputerScience
enseash [exit:0|4ms] %
```
In q5.c, this line runs the command stored in `buffer` and retrieves two results:

- **`status`** (return value): the child's exit/signal status from `wait()`.
- **`&elapsed_ms`** (pointer argument): passes the address of `elapsed_ms` so the function can write the execution time (in ms) directly into it, since C functions can only return one value.
---

## Q6: Commands with arguments — [q6.c](q6.c)

The command line is split on spaces/tabs with `strtok` into a `NULL`-terminated `argv[]` array, then launched with `execvp`.

```c
char *token = strtok(command, ARG_DELIMITERS);
while (token != NULL && count < MAX_ARGS - 1) {
    argv[count++] = token;
    token = strtok(NULL, ARG_DELIMITERS);                  
}
argv[count] = NULL;
execvp(argv[0], argv);
```
"The first call to strtok must pass the C string to tokenize, and subsequent calls must specify NULL as the first argument, which tells the function to continue tokenizing the string you passed in first." stack overflow 

```text
enseash % echo hello world
hello world
enseash [exit:0|2ms] %
```

---

## Q7: Input/output redirections (`<` and `>`) — [q7.c](q7.c)

When `<` or `>` is found while parsing, we save the filename and redirect `STDIN_FILENO` / `STDOUT_FILENO` in the child using `open` + `dup2` before `execvp`.

```c
int fd_out = open(output_file, O_WRONLY | O_CREAT | O_TRUNC, FILE_PERMISSIONS);
dup2(fd_out, STDOUT_FILENO);
close(fd_out);
```

```text
enseash % ls > filelist.txt
enseash [exit:0|1ms] % wc -l < filelist.txt
13
enseash [exit:0|4ms] %
```

---

## Q8: Pipe redirection (`|`) — [q8.c](q8.c)

When `|` is found, the line is split into `left_cmd` and `right_cmd`. A `pipe(pipefd)` connects the first child's `stdout` to the second child's `stdin`; the parent closes both pipe ends and waits for both children.

```c
pipe(pipefd);
/* Child 1 (left_cmd): */  dup2(pipefd[PIPE_WRITE], STDOUT_FILENO);
/* Child 2 (right_cmd): */ dup2(pipefd[PIPE_READ], STDIN_FILENO);
/* Parent: */ close(pipefd[PIPE_READ]); close(pipefd[PIPE_WRITE]);
waitpid(pid1, NULL, 0);
waitpid(pid2, &status, 0);
```

```text
enseash % ls | wc -l
14
enseash [exit:0|3ms] %
```

---

## Q9: Background execution (`&`) and `wait4` — [q9.c](q9.c)

- **Data structure (9a)**: a fixed-size array of `struct bg_job` stores each active job's ID, PID, and command string.
- **Immediate prompt (9c)**: if the line ends with `&`, we fork without blocking, print `[id] pid`, and show `enseash [N&] %`.
- **Non-blocking wait & time measurement (9b, 9d)**: on each loop iteration, `wait4(pid, &status, WNOHANG, &usage)` detects finished background jobs without blocking and reads their actual CPU time (`ru_utime + ru_stime`) from `struct rusage`.

```c
struct bg_job {
    int active;
    int job_id;
    pid_t pid;
    char command[MAX_CMD_NAME];
};

pid_t res = wait4(jobs[i].pid, &status, WNOHANG, &usage);
if (res > 0) {
    /* Print "[id]+ Ended: <cmd>" and compute time from usage.ru_utime + usage.ru_stime */
}
```

```text
enseash % sleep 1 &
[1] 41
enseash [1&] %
[1]+ Ended: sleep 1 &
enseash [exit:0|3ms] %
```