#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#define MAX_LINE 2048
#define MAX_ARGS 200
#define STR_SEP " \t\n"
#define INPUT_SEP "{"
#define OUTPUT_SEP "}"
#define CMND_SEP "!"


int main() {
    char line[MAX_LINE];
    char command[MAX_LINE];
    char inputRef[MAX_LINE];
    char outputRef[MAX_LINE];
    while (1)//recognise ctrl+D
    {
        printf("$$ ");
        fflush(stdout);
        if (fgets(line, MAX_LINE, stdin) == NULL) {
            break;
        }
        char *args[MAX_ARGS];
        int i = 0;
        char *token = strtok(line, STR_SEP);
        while (token != NULL && i < MAX_ARGS - 1) {
            args[i++] = token;
            token = strtok(NULL, STR_SEP);
        }
        i = 0;
        char *token = strtok(command, CMND_SEP);
        while (token != NULL && i < MAX_ARGS - 1) {
            args[i++] = token;
            token = strtok(NULL, STR_SEP);
        }
        args[i] = NULL;
        int run_in_background = 0;
        if (i > 0 && args[i-1] != NULL && strcmp(args[i-1], "%") == 0) {
            run_in_background = 1;
            args[i-1] = NULL;
        }
        if (args[0] != NULL) {
            pid_t pid = fork();
            if (pid < 0) {
                perror("fork failed");
            } else if (pid == 0) {
                execvp(args[0], args);
                perror("exec failed");
                return 1;
            } else {
                if (!run_in_background) {
                    int status;
                    waitpid(pid, &status, 0);
                }
            }
        }
        pid_t pid_z;
        while ((pid_z = waitpid(-1, NULL, WNOHANG)) > 0) {
            printf("%d\n", pid_z);
        }
    }
    printf("\n");//eof
    return 0;
}
