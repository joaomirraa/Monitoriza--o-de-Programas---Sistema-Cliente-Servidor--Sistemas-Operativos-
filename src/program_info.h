
#include <unistd.h>
#include <sys/types.h> 
#include <sys/time.h>

typedef struct {
    pid_t pid;
    char program_name[1024];
    int running;
    struct timeval start_time;
    struct timeval end_time;
    long long execution_time;
} ProgramInfo;



typedef struct {
    pid_t pid;
    struct timeval finish_time;
} childData;
