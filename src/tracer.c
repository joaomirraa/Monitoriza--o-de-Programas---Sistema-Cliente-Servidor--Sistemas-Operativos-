#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include "program_info.h"

#define BUFFER_SIZE 1024 // subject to change
#define MAIN_FIFO "../tmp/main_fifo" // FIFO aberto pelo servidor
#define STATS_FIFO "../tmp/stats_fifo"
#define STATUS_FIFO "../tmp/status_fifo"

ProgramInfo * init_prog(const char *prog_name, pid_t pid) {
    ProgramInfo *prog = (ProgramInfo *)malloc(sizeof(ProgramInfo));
    prog->pid = pid;
    strcpy(prog->program_name, prog_name);
    prog->running = 1;
    return prog;
}

void write_pids_to_fifo(int argc, char** argv) {
    int fifo_fd = open(STATS_FIFO, O_WRONLY);
    

    char pid_string[4096];
    pid_string[0] = '\0'; // For concat purposes

    for (int i = 2; i < argc; i++) {
        strcat(pid_string, argv[i]);
        strcat(pid_string, ";");
    }

    if (write(fifo_fd, pid_string, strlen(pid_string)) == -1) {
        printf("Failed to write PIDs to stats FIFO");
    }

    close(fifo_fd);
}


int execute_commands(int argc, char **argv) {
    ProgramInfo *prog = NULL;
    struct timeval finish_time;
    int pipefd[2];
    pipe(pipefd); // Pipe for communicating child PID to Parent process.

    /* Fill cmd_args with program arguments */
    char **cmd_args = (char **)malloc((argc - 3) * sizeof(char *));
    if (cmd_args == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    for (int i = 0; i < argc - 3; i++) {
        cmd_args[i] = argv[i + 3];
    }
    cmd_args[argc - 3] = NULL;

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    } else if (pid == 0) { // Child process
        close(pipefd[0]); // Close reading inside child process

        printf("Running PID %d\n", getpid());
        char *pipo_pid = malloc(BUFFER_SIZE);
        snprintf(pipo_pid, BUFFER_SIZE, "../tmp/p%d", getpid()); // FIFO name allocation
        char *formatted_pipo_pid = malloc(BUFFER_SIZE);
        sprintf(formatted_pipo_pid, "../tmp/p%d;", getpid()); // String for MAIN FIFO

        mkfifo(pipo_pid, 0666); // Open pid fifo

        prog = init_prog(cmd_args[0], getpid()); // Create ProgramInfo struct to be passed to PID fifo

        int fd = open(MAIN_FIFO, O_WRONLY); // Open MAIN FIFO

        write(fd, formatted_pipo_pid, strlen(formatted_pipo_pid)); // Communicate child PID to MAIN FIFO
        close(fd); // Close MAIN FIFO

        int fd_pid = open(pipo_pid, O_WRONLY); // Open PID FIFO
        gettimeofday(&(prog->start_time), NULL); // Fill start time before execution
        write(pipefd[1], prog, sizeof(ProgramInfo)); // Communicate full struct to parent process
        close(pipefd[1]);
        write(fd_pid, prog, sizeof(ProgramInfo)); // Write stream to child FIFO


        execvp(cmd_args[0], cmd_args); // Execute program
        perror("execvp"); // execvp failed
        exit(EXIT_FAILURE);
    } else { // Parent process
        close(pipefd[1]); // Close writing from parent process.
        ProgramInfo * progT = malloc(sizeof(ProgramInfo));
        char *pipo_pid = malloc(BUFFER_SIZE);
        snprintf(pipo_pid, BUFFER_SIZE, "../tmp/p%d", pid); // FIFO name allocation
        read(pipefd[0], progT, sizeof(ProgramInfo));
        close(pipefd[0]);
        int status;
        wait(&status);
        
        gettimeofday(&finish_time, NULL); // Get time of finished execution
        

        int fd_pid = open(pipo_pid, O_WRONLY);
        write(fd_pid, &finish_time, sizeof(struct timeval)); // Write it to child fifo
        close(fd_pid);
        long long milliseconds = ( (finish_time.tv_sec - progT->start_time.tv_sec)  * 1000LL) + ( (finish_time.tv_usec - progT->start_time.tv_usec) / 1000LL);
        
        printf("Ended in %lld ms.\n", milliseconds);
        free(pipo_pid);
    

        if (WIFEXITED(status)) {
            return 1;
        } else {
            printf("Child process terminated abnormally\n");
            return 0;
        }
    }
}


void get_status() {
    int fd_status = open(STATUS_FIFO, O_RDONLY);
    int bytes_read;
    ProgramInfo *program;
    while(bytes_read = read(fd_status, program, sizeof(ProgramInfo)) > 1) {
        struct timeval rightNow;
        gettimeofday(&(rightNow), NULL);
        long long milliseconds = ( (rightNow.tv_sec - program->start_time.tv_sec)  * 1000LL) + ( (rightNow.tv_usec - 
                                        program->start_time.tv_usec) / 1000LL);
        printf("PID: %d - Program Name: %s - Execution Time: %lld ms\n",
               program->pid, program->program_name, milliseconds);
    }
}




void tracer(int argc, char **argv) {
    
    
    
    int fd = open(MAIN_FIFO, O_WRONLY);
    
    if (strcmp(argv[1], "status") == 0) {
        mkfifo(STATUS_FIFO,0666);
        write(fd,"s;", 2);
        get_status();
        
        
    }

    /*else if (strcmp(argv[1], "stats-time") == 0 && argc > 2) {
        mkdir(STATS_FIFO, 0666 );
        write(fd,"x;", 2);
        write_pids_to_fifo(argc, argv);

    }*/
    
    else if (strcmp(argv[1], "execute") == 0 && strcmp(argv[2], "-u") == 0 && argc > 3) {
            execute_commands(argc, argv);
            
    }
    else if (strcmp(argv[1], "t") == 0) write(fd, "t;", 2);
    else {
        write(1, "Invalid input\n", 15);
    }
    
}

int main(int argc, char **argv) {
    if (argc == 1 ) printf("Commands:\n - status: Display currently running programs;\n - execute -u 'linux command';\n");
    else tracer(argc,argv);
    return 0;
}