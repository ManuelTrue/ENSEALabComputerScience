# ENSEA Tiny Shell (enseash)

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

**Execution**: `fork` creates a child, which is replaced by the command via `execlp`; the parent waits with `wait`.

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
