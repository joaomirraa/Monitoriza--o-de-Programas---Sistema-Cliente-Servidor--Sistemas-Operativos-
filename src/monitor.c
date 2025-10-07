#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "program_info.h"
#define MAIN_FIFO "../tmp/main_fifo"
#define HELPER_FIFO "../tmp/helper_fifo"
#define PIDS_FOLDER "../PIDS_FOLDER/"
#define STATS_FIFO "../tmp/stats_fifo"
#define STATUS_FIFO "../tmp/status_fifo"

#define BUFFER_SIZE 1024
#define MAX_PROGRAMS 4096



ProgramInfo* program_array[MAX_PROGRAMS];
int program_count = 0;


void convert_program_toFile(ProgramInfo *program) {
    char filename[1024];
    sprintf(filename, "%s%d.txt", PIDS_FOLDER, program->pid); 

    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd == -1) {
        perror("Unable to open file");
        return;
    }
    
    write(fd,program,sizeof(ProgramInfo));
}




void clean_program_array() {
    int i, j;
    for (i = 0, j = 0; i < program_count; i++) {
        if (program_array[i]->running) {
            program_array[j] = program_array[i];
            j++;
        } 
        else {
            convert_program_toFile(program_array[i]);
        }
    }
    program_count = j;
}


void find_and_update_program_info(childData in) {
    for(int i = 0; i < program_count;i++) {
        if (program_array[i]->pid == in.pid) {
            program_array[i]->running = 0;
            program_array[i]->end_time = in.finish_time;
            long long milliseconds = ( (in.finish_time.tv_sec - program_array[i]->start_time.tv_sec)  * 1000LL) + ( (in.finish_time.tv_usec - 
                                        program_array[i]->start_time.tv_usec) / 1000LL);
            program_array[i]->execution_time = milliseconds;
            break;
        }
    }

}

void add_program(ProgramInfo* program) {
    if (program_count < MAX_PROGRAMS) {
        program_array[program_count] = program;
        program_count++;
    } else {
        printf("Maximum number of programs reached. Cannot add more.\n");
        //clean_array();
        //program
    }
}

void pass_program_infos() {
    int fd_status = open(STATUS_FIFO, O_WRONLY);
    for (int i = 0; i < program_count; i++) {
        ProgramInfo* program = program_array[i];
        if (program->running) {
            
            write(fd_status, program, sizeof(ProgramInfo));
            //printf("PID: %d - Program Name: %s - Execution Time: %lld ms\n",
            //        program->pid, program->program_name, milliseconds);
        }
    }
    write(fd_status, "", 1); // Signal it's over - 0 byte message
    unlink(STATUS_FIFO);
}


//SERVER

void get_execution_time() {
    int stats_fd = open(STATS_FIFO, O_RDONLY);
    long long valor = 0;
    int bytes_read;
    char buffer[4096];
    while((bytes_read=read(stats_fd, buffer, BUFFER_SIZE )) > 0) {
        char *interpreter;
        char *helper = strdup(buffer);
        while (helper && strlen(helper) > 0 && (interpreter = strsep(&helper, ";"))) {
            if (*interpreter == '\0') {
                continue;  
            }
        
            pid_t pid = atoi(interpreter);
        
            for (int i = 0; i < program_count; i++) {
                if (program_array[i]->pid == pid) {
                    ProgramInfo *matchedProgram = program_array[i];
                    valor += matchedProgram->execution_time;
                    break;
                }
            }
    
        }
    }
    printf("Total execution time is: %lld ms\n", valor);



    close(stats_fd);
    unlink(STATS_FIFO);
}


pid_t store_program_info(char *pid_fifo) {
    ProgramInfo *prog = (ProgramInfo *)malloc(sizeof(ProgramInfo));
    
    int fd_fifo = open(pid_fifo, O_RDONLY);
    read(fd_fifo, prog, sizeof(ProgramInfo));
    add_program(prog);
    close(fd_fifo);  
    return prog->pid;
}


void handle_client_request(char *pid_fifo, pid_t progPid) {
    struct timeval finish;
    int fd_fifo = open(pid_fifo, O_RDONLY);
    int prog_read;
    while ((prog_read = read(fd_fifo, &finish, sizeof(struct timeval))) != sizeof(struct timeval)) { // wait for client response with finish time
        if (prog_read == -1) perror("read");
        else {
            break;
        }
    }
    int fd_helper = open(HELPER_FIFO, O_WRONLY);
    childData send;
    send.pid = progPid;
    send.finish_time = finish;
    write(fd_helper, &send, sizeof(childData));
    close(fd_helper);
    close(fd_fifo);
    unlink(pid_fifo);
}



int main(int argc, char **argv) {
    
    char* buffer = malloc(BUFFER_SIZE); //memset(buffer, 0, BUFFER_SIZE);
    mkfifo(HELPER_FIFO, 0666);
    int mkf = mkfifo(MAIN_FIFO, 0666); // Create MAIN FIFO
    if (mkf == -1){
        perror("Erro ao criar fifo");
        return -1;
    }
    
    int pid_fake;
    if ( (pid_fake = fork() ) == 0){
        int fd_fake = open(MAIN_FIFO, O_WRONLY);
        int fd_helper = open(HELPER_FIFO, O_WRONLY);
        if (fd_fake == -1){
            perror("Erro ao abrir o FAKE_FIFO");
            exit(1);
        }
        int c = 1;
        while(c > 0){
            sleep(1);
            c = write(fd_fake, "q;", 2); // Don't die server
        }
        close(fd_helper);
        close(fd_fake);
        _exit(0);
    }
    
    int fd = open(MAIN_FIFO,O_RDONLY); // Open MAIN FIFO 
    if (fd == -1) {
        perror("open fd");
    }
    

    int bytes_read=0;
    
    int pipe_fd = open(HELPER_FIFO, O_RDONLY | O_NONBLOCK);
    while((bytes_read=read(fd, buffer, BUFFER_SIZE )) > 0){
        
        childData updateInfo;
        int helpers_read = 0;
        while((helpers_read = read(pipe_fd, &updateInfo, sizeof(childData) )) > 0) {
            //clean_program_array();
            find_and_update_program_info(updateInfo);
        }
        char *interpreter;
        char *helper = strdup(buffer);
        while ( helper && strlen(helper) > 0 && strlen(interpreter = strsep(&helper, ";")) > 0 ) {
            /* Interpretar o tipo de comando que vem pelo fifo
             * Cópia do buffer para o char *helper
             * Delimitar todos os comandos separados por ;
             * i.e. "t;" = terminar execuçao do server || "s;" = status request || "q;" Impedir que o server morra sem clients
             */
            
            
            if( *interpreter == 'q'); //printf("Waking up\n"); // Wake up

            else if (*interpreter == 's') {
                //printf("Display Status here\n"); // Status
                pass_program_infos();
            }
        
            else if (*interpreter == '.') { 
                
                pid_t ongoingPid;
                ongoingPid = store_program_info(interpreter);


                if (fork() == 0) {
                    
                    handle_client_request(interpreter, ongoingPid);
                    exit(1);
                }
                
                
            }
            else if (*interpreter == 'x') {
                get_execution_time();
            }
            else if (*interpreter == 't') {
                printf("Terminating...\n");
                break;
            }
            else printf("Commands are broken\n");
                        
        }
        if (*interpreter == 't') break;
        memset(buffer, 0, strlen(buffer)); 

    }

    close(fd);
    close(pipe_fd);
    unlink(MAIN_FIFO);
    unlink(HELPER_FIFO);


}