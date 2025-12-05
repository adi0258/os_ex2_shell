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

// Updated: Checks for multiple redirections
int handle_redirection(char **args) {
    int i = 0;
    int in_count = 0, out_count = 0;

    // First pass: Check for errors and counts
    int j = 0;
    while (args[j] != NULL) {
        if (args[j][0] == '{') in_count++;
        if (args[j][0] == '}') out_count++;
        j++;
    }

    if (in_count > 1 || out_count > 1) {
        fprintf(stderr, "Error: Multiple redirections of the same type\n");
        return -1;
    }

    // Second pass: Apply redirections
    i = 0;
    while (args[i] != NULL) {
        if (args[i][0] == '{') {
            char *filename = args[i] + 1;
            int fd = open(filename, O_RDONLY);
            if (fd < 0) {
                perror("open input failed");
                return -1;
            }
            if (dup2(fd, STDIN_FILENO) < 0) { perror("dup2 failed"); return -1; }
            close(fd);
            args[i] = NULL;
        }
        else if (args[i][0] == '}') {
            char *filename = args[i] + 1; // [cite: 12]
            // Create if not exists, overwrite if exists [cite: 15]
            int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0) {
                perror("open output failed");
                return -1;
            }
            if (dup2(fd, STDOUT_FILENO) < 0) { perror("dup2 failed"); return -1; }
            close(fd);
            args[i] = NULL;
        }
        i++;
    }
    return 0;
}

int validate_pipe_redirections(char **args, int cmd_index, int total_cmds) {
    int has_input = 0;
    int has_output = 0;
    for(int i = 0; args[i] != NULL; i++) {
        if (args[i][0] == '{') has_input = 1;
        if (args[i][0] == '}') has_output = 1;
    }

    if (total_cmds > 1) {
        if (cmd_index == 0 && has_output) {
            fprintf(stderr, "Error: First command in pipe cannot have output redirection\n");
            return -1;
        }
        if (cmd_index > 0 && cmd_index < total_cmds - 1) {
            if (has_input || has_output) {
                fprintf(stderr, "Error: Middle command in pipe cannot have redirection\n");
                return -1;
            }
        }
        if (cmd_index == total_cmds - 1 && has_input) {
            fprintf(stderr, "Error: Last command in pipe cannot have input redirection\n");
            return -1;
        }
    }
    return 0;
}

int main() {
    char line[MAX_LINE];
    char temp_line[MAX_LINE];

    while (1) {
        printf("$$ ");
        fflush(stdout);

        // Exit on EOF
        if (fgets(line, MAX_LINE, stdin) == NULL) {
            printf("\n");
            break;
        }

        // --- STEP 1: PARSING ---
        strcpy(temp_line, line);
        char *subcmds[3];
        int cmd_count = 0;
        char *token = strtok(temp_line, "!");
        while (token != NULL && cmd_count < 3) {
            subcmds[cmd_count++] = token;
            token = strtok(NULL, "!");
        }

        if (cmd_count == 0) continue;

        // Prepare parsed arguments for all commands BEFORE forking
        char *cmd_args[3][MAX_ARGS];
        int error_found = 0;

        for (int i = 0; i < cmd_count; i++) {
            int arg_idx = 0;
            // We need a fresh copy of the subcommand because strtok modifies it
            // Note: subcmds[i] is already a pointer into temp_line, safe to tokenize further
            char *arg_token = strtok(subcmds[i], STR_SEP);
            while (arg_token != NULL && arg_idx < MAX_ARGS - 1) {
                cmd_args[i][arg_idx++] = arg_token;
                arg_token = strtok(NULL, STR_SEP);
            }
            cmd_args[i][arg_idx] = NULL;

            if (cmd_args[i][0] == NULL) {
                 error_found = 1; // Empty command
                 break;
            }

            //  Validate pipe logic BEFORE execution
            if (validate_pipe_redirections(cmd_args[i], i, cmd_count) < 0) {
                error_found = 1;
                break;
            }
        }

        if (error_found) continue; // Skip the entire line if any error

        // --- STEP 2: EXECUTION ---
        int pipe1[2], pipe2[2];
        //  Check system call returns
        if (cmd_count > 1) {
            if (pipe(pipe1) < 0) { perror("pipe failed"); continue; }
        }
        if (cmd_count > 2) {
            if (pipe(pipe2) < 0) { perror("pipe failed"); close(pipe1[0]); close(pipe1[1]); continue; }
        }

        pid_t pids[3];
        for (int i = 0; i < cmd_count; i++) {
            pids[i] = fork();
            if (pids[i] < 0) {
                perror("fork failed");
                // Cleanup pipes if fork fails is complex, but minimally required:
                break;
            }

            if (pids[i] == 0) { // Child
                // --- PIPE SETUP ---
                if (cmd_count > 1) {
                    if (i == 0) {
                        dup2(pipe1[1], STDOUT_FILENO);
                        close(pipe1[0]); close(pipe1[1]);
                        if (cmd_count > 2) { close(pipe2[0]); close(pipe2[1]); }
                    }
                    else if (i == 1) {
                        dup2(pipe1[0], STDIN_FILENO);
                        close(pipe1[0]); close(pipe1[1]);
                        if (cmd_count > 2) {
                            dup2(pipe2[1], STDOUT_FILENO);
                            close(pipe2[0]); close(pipe2[1]);
                        }
                    }
                    else if (i == 2) {
                        dup2(pipe2[0], STDIN_FILENO);
                        close(pipe1[0]); close(pipe1[1]);
                        close(pipe2[0]); close(pipe2[1]);
                    }
                }

                // --- REDIRECTION & EXEC ---
                if (handle_redirection(cmd_args[i]) < 0) {
                    exit(1);
                }

                execvp(cmd_args[i][0], cmd_args[i]);
                perror("exec failed"); // [cite: 16]
                exit(1);
            }
        }

        // Parent cleanup
        if (cmd_count > 1) { close(pipe1[0]); close(pipe1[1]); }
        if (cmd_count > 2) { close(pipe2[0]); close(pipe2[1]); }

        for (int i = 0; i < cmd_count; i++) {
             wait(NULL);
        }
    }
    return 0;
}