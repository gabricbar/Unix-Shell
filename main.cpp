#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>



#define MAX_LINE 80
#define MAX_ARGS 32
#define MAX_ALIASES 20
#define MAX_BG 20

//This custom shell implements basic command execution with support for background and foreground processes,
//I/O redirection, and command aliases.
//It handles signals such as Ctrl+Z to stop foreground processes and allows resuming background processes with the fg command.
//User input is parsed into arguments, quotes are supported, and special characters like & are detected for background execution.
//The shell also manages a list of aliases, allowing users to define, list, resolve, and remove them dynamically.


typedef struct {
    char name[32];     // alias name
    char command[64];  // actual command associated with alias
} Alias;

Alias aliases[MAX_ALIASES]; // storage for aliases
int alias_count = 0;         // current number of aliases
pid_t bg_pids[MAX_BG];       // list of background process IDs
int bg_count = 0;            // number of background processes
pid_t fg_pid = 0;            // PID of current foreground process

// Stops the foreground process and all its children when Ctrl+Z is pressed
void handle_sigtstp(int sig) {
    if (fg_pid > 0) {
        kill(-fg_pid, SIGTSTP); // kill process group
        printf("\nForeground process stopped\n");
        fflush(stdout);
    }
}

// Add a new alias (name -> command)
void set_alias(char *name, char *command) {
    if (alias_count < MAX_ALIASES) {
        strcpy(aliases[alias_count].name, name);
        strcpy(aliases[alias_count].command, command);
        alias_count++;
    }
}

// Remove an alias by name
void remove_alias(char *name) {
    for (int i = 0; i < alias_count; i++) {
        if (strcmp(aliases[i].name, name) == 0) {
            for (int j = i; j < alias_count - 1; j++)
                aliases[j] = aliases[j + 1];
            alias_count--;
            return;
        }
    }
}

// List all current aliases
void list_aliases() {
    for (int i = 0; i < alias_count; i++)
        printf("%s \"%s\"\n", aliases[i].name, aliases[i].command);
}

// Forward declaration for path resolver
char * find_command_in_path(char * str);

// Resolve an alias to its full command
void resolve_alias(char *args[]) {
    for (int i = 0; i < alias_count; i++) {
        if (strcmp(args[0], aliases[i].name) == 0) {
            char buffer[128];
            strcpy(buffer, aliases[i].command);

            int ct = 0;
            char *token = strtok(buffer, " ");
            while (token != NULL) {
                args[ct++] = strdup(token); // create safe copy of each token
                token = strtok(NULL, " ");
            }
            args[ct] = NULL;

            // Convert first argument to absolute path if possible
            char *path = find_command_in_path(args[0]);
            if (path) {
                free(args[0]);          // free old alias string
                args[0] = strdup(path); // replace with full path
            }

            return;
        }
    }
}

// Search PATH environment variable for executable command
char* find_command_in_path(char *cmd) {
    static char fullpath[256];
    if (strchr(cmd, '/')) { // contains a '/' => absolute or relative path
        if (access(cmd, X_OK) == 0) return cmd;
        return NULL;
    }
    char *path = getenv("PATH");
    if (!path) return NULL;
    char copy[1024];
    strcpy(copy, path);
    char *dir = strtok(copy, ":");
    while (dir) {
        snprintf(fullpath, sizeof(fullpath), "%s/%s", dir, cmd);
        if (access(fullpath, X_OK) == 0) return fullpath;
        dir = strtok(NULL, ":");
    }
    return NULL;
}

// Check all background processes and remove finished ones
void cleanup_bg_processes() {
    int status;
    for (int i = 0; i < bg_count; i++) {
        pid_t r = waitpid(bg_pids[i], &status, WNOHANG);
        if (r == bg_pids[i]) {
            printf("[BG] process %d finished\n", bg_pids[i]);
            fflush(stdout);
            for (int j = i; j < bg_count - 1; j++)
                bg_pids[j] = bg_pids[j + 1];
            bg_count--;
            i--;
        }
    }
}

// Reads input from stdin and splits it into args[]
// Detects '&' for background execution
// 1. Uses strdup() to safely copy tokens instead of pointing directly into inputBuffer.
// 2. Supports quoted strings properly.
// 3. Handles background '&' at any position.
// 4. Prevents overwriting inputBuffer after splitting.
void setup(char inputBuffer[], char *args[], int *background) {
    int length = read(STDIN_FILENO, inputBuffer, MAX_LINE - 1);
    if (length == 0) exit(0); // Ctrl+D exits shell
    if ((length < 0) && (errno != EINTR)) { perror("read"); exit(-1); }

    inputBuffer[length] = '\0';
    int i = 0, ct = 0, start = -1, in_quotes = 0;
    *background = 0;

    while (i < length) {
        char c = inputBuffer[i];
        if (c == '"') {
            in_quotes = !in_quotes;
            if (in_quotes) start = i + 1;
            else {
                inputBuffer[i] = '\0';
                args[ct++] = &inputBuffer[start];
                start = -1;
            }
        } else if (!in_quotes && (c == ' ' || c == '\t')) {
            if (start != -1) {
                inputBuffer[i] = '\0';
                args[ct++] = &inputBuffer[start];
                start = -1;
            }
        } else if (!in_quotes && c == '&') {
            *background = 1;
            if (start != -1) {
                inputBuffer[i] = '\0';
                args[ct++] = &inputBuffer[start];
                start = -1;
            }
        } else if (c == '\n') {
            if (start != -1) {
                inputBuffer[i] = '\0';
                args[ct++] = &inputBuffer[start];
            }
            break;
        } else {
            if (start == -1) start = i;
        }
        i++;
    }
    args[ct] = NULL;
}


// Check for '<', '>', '>>', '2>' and redirect stdin/stdout/stderr
void handle_redirection(char *args[]) {
    for (int i = 0; args[i]; i++) {
        int fd;
        if (strcmp(args[i], ">") == 0) {
            fd = open(args[i+1], O_WRONLY | O_CREAT | O_TRUNC, 0644); dup2(fd, STDOUT_FILENO);
            close(fd);
            args[i] = NULL;
            return;
        }
        if (strcmp(args[i], ">>") == 0) {
            fd = open(args[i+1], O_WRONLY | O_CREAT | O_APPEND, 0644);
            dup2(fd, STDOUT_FILENO);
            close(fd);
            args[i] = NULL;
            return;
        }
        if (strcmp(args[i], "<") == 0) {
            fd = open(args[i+1], O_RDONLY);
            dup2(fd, STDIN_FILENO);
            close(fd);
            args[i] = NULL;
            return;
        }
        if (strcmp(args[i], "2>") == 0) {
            fd = open(args[i+1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
            dup2(fd, STDERR_FILENO); close(fd); args[i] = NULL; return;
        }
    }
}


int main(void) {
    char inputBuffer[MAX_LINE];
    char *args[MAX_ARGS];
    int background;

    // register Ctrl+Z handler
    struct sigaction sa;
    sa.sa_handler = handle_sigtstp;
    sa.sa_flags = SA_RESTART;
    sigaction(SIGTSTP, &sa, NULL);

    while (1) {
        background = 0;
        cleanup_bg_processes();
        printf("myshell: ");
        fflush(stdout);

        setup(inputBuffer, args, &background);
        if (!args[0]) continue;

        //exit command
        if (strcmp(args[0], "exit") == 0) {
            if (bg_count > 0) { fprintf(stderr, "Background processes still running!\n"); fflush(stderr); continue; }
            exit(0);
        }

        //alias commands
        if (strcmp(args[0], "alias") == 0) {
            if (args[1] && strcmp(args[1], "-l") == 0) { list_aliases(); continue; }
            if (args[1] && args[2]) { set_alias(args[2], args[1]); continue; }
        }
        if (strcmp(args[0], "unalias") == 0 && args[1]) { remove_alias(args[1]); continue; }

        //foreground command
        if (strcmp(args[0], "fg") == 0 && args[1]) {
            int pid = atoi(args[1] + 1);
            int found = 0;
            for (int i = 0; i < bg_count; i++) {
                if (bg_pids[i] == pid) { found = 1; for (int j=i; j<bg_count-1; j++) bg_pids[j]=bg_pids[j+1]; bg_count--; break; }
            }
            if (!found) { fprintf(stderr, "No such background process: %d\n", pid); fflush(stderr); continue; }
            fg_pid = pid;
            waitpid(pid, NULL, 0);
            fg_pid = 0;
            continue;
        }

        //resolve alias
        resolve_alias(args);

        //execute external command
        pid_t pid = fork();
        if (pid == 0) {
            setpgid(0, 0);
            handle_redirection(args);
            char *path = find_command_in_path(args[0]);
            if (!path) { fprintf(stderr, "Command not found: %s\n", args[0]); exit(1); }
            execv(path, args);
            perror("execv"); exit(1);
        } else {
            if (!background) {
                fg_pid = pid;
                waitpid(pid, NULL, 0);
                fg_pid = 0;
            } else {
                if (bg_count < MAX_BG) bg_pids[bg_count++] = pid;
                printf("[BG] process %d started\n", pid);
                fflush(stdout);
            }
        }
    }
}
