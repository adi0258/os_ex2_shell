#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdlib.h>

#define MAX_LINE 2048
#define MAX_ARGS 200
#define STR_SEP " \t\n"

// Helper to handle redirection within a child process
// Returns -1 on error, 0 on success
int handle_redirection(char **args) {
    int i = 0;
    while (args[i] != NULL) {
        // Input Redirection: {filename
        if (args[i][0] == '{') {
            // Requirement: "Input redirection marked with X" (filename is +1 char)
            char *filename = args[i] + 1;
            int fd = open(filename, O_RDONLY);
            if (fd < 0) {
                perror("open input failed");
                return -1;
            }
            dup2(fd, STDIN_FILENO);
            close(fd);
            args[i] = NULL; // Remove from args passed to exec
        }
        // Output Redirection: }filename
        else if (args[i][0] == '}') {
             // Requirement: "Output redirection... create if not exists, overwrite" [cite: 15]
            char *filename = args[i] + 1;
            int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0) {
                perror("open output failed");
                return -1;
            }
            dup2(fd, STDOUT_FILENO);
            close(fd);
            args[i] = NULL;
        }
        i++;
    }
    return 0;
}

int main() {
    char line[MAX_LINE];
    char temp_line[MAX_LINE];

    while (1) {
        printf("$$ ");
        fflush(stdout);
        // Requirement: Exit on EOF [cite: 10]
        if (fgets(line, MAX_LINE, stdin) == NULL) {
            printf("\n");
            break;
        }

        // 1. Split commands by '!'
        strcpy(temp_line, line);
        char *subcmds[3];
        int cmd_count = 0;
        char *token = strtok(temp_line, "!");
        while (token != NULL && cmd_count < 3) {
            subcmds[cmd_count++] = token;
            token = strtok(NULL, "!");
        }

        if (cmd_count == 0) continue;

        int pipe1[2], pipe2[2];
        // Create pipes if necessary
        if (cmd_count > 1) pipe(pipe1);
        if (cmd_count > 2) pipe(pipe2);

        pid_t pids[3];

        for (int i = 0; i < cmd_count; i++) {
            // Parse arguments for this command
            char *args[MAX_ARGS];
            int arg_idx = 0;
            char *arg_token = strtok(subcmds[i], STR_SEP);
            while (arg_token != NULL && arg_idx < MAX_ARGS - 1) {
                args[arg_idx++] = arg_token;
                arg_token = strtok(NULL, STR_SEP);
            }
            args[arg_idx] = NULL;

            if (args[0] == NULL) continue;

            pids[i] = fork();

            if (pids[i] == 0) { // Child Process
                // --- HANDLE PIPING ---
                if (cmd_count > 1) {
                    // First Command: Output to Pipe 1
                    if (i == 0) {
                        dup2(pipe1[1], STDOUT_FILENO);
                        close(pipe1[0]); close(pipe1[1]);
                        if (cmd_count > 2) { close(pipe2[0]); close(pipe2[1]); }
                    }
                    // Second Command: Input from Pipe 1
                    else if (i == 1) {
                        dup2(pipe1[0], STDIN_FILENO);
                        close(pipe1[0]); close(pipe1[1]);
                        // If there is a 3rd command, Output to Pipe 2
                        if (cmd_count > 2) {
                            dup2(pipe2[1], STDOUT_FILENO);
                            close(pipe2[0]); close(pipe2[1]);
                        }
                    }
                    // Third Command: Input from Pipe 2
                    else if (i == 2) {
                        dup2(pipe2[0], STDIN_FILENO);
                        close(pipe1[0]); close(pipe1[1]); // Ensure pipe1 is closed
                        close(pipe2[0]); close(pipe2[1]);
                    }
                }

                // --- HANDLE REDIRECTION ---
                if (handle_redirection(args) < 0) {
                    exit(1);
                }

                execvp(args[0], args);
                perror("exec failed");
                exit(1);
            }
        }

        // Parent: Close pipes and wait
        if (cmd_count > 1) {
            close(pipe1[0]); close(pipe1[1]);
        }
        if (cmd_count > 2) {
            close(pipe2[0]); close(pipe2[1]);
        }

        // Wait for all children to finish
        for (int i = 0; i < cmd_count; i++) {
             wait(NULL);
        }
    }
    return 0;
}