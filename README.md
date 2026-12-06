# Unix Shell

Academic command-line shell developed during an Erasmus+ exchange at Marmara University. The implementation uses C-style code in a C++ source file and POSIX system calls to explore process management on Unix-like systems.

## Features

- External command execution and executable lookup through `PATH`.
- Foreground and background process execution using `fork`, `execv` and `waitpid`.
- Basic signal handling and an experimental `fg` command.
- Input, output, append and standard-error redirection (`<`, `>`, `>>`, `2>`).
- Command aliases, alias listing and removal.
- Basic command parsing, including double-quoted arguments.

## Technologies

C-style C++, POSIX, Linux, GNU C++ compiler (G++).

## Build and run

Use a Linux terminal (or WSL on Windows) with G++ installed. From the repository directory:

```bash
g++ main.cpp -o myshell
./myshell
```

Example commands to type at the `myshell:` prompt:

```text
echo hello
echo hello > sample.txt
cat sample.txt
alias "echo hello" greet
greet
alias -l
unalias greet
exit
```

## Repository structure

- `main.cpp` — shell implementation.
- `README.md` — project documentation.

## Status and limitations

This is the original academic implementation, not a production-ready shell. Compilation and basic interactive command, alias and output-redirection smoke tests passed on Linux. Job control and signal handling are incomplete; pipelines are not supported. Input parsing and fixed-size buffers have limitations. Run only in a local test environment and avoid untrusted input.

## Academic context and credits

Marmara University — Unix Systems Programming coursework. This was a collaborative academic assignment; the source is preserved as submitted. The repository documentation does not imply sole authorship or a new implementation.
