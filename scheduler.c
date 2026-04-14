// SIMPLE SCHEDULER 
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h> 

#define MAX_JOBS 100
// the struct that the shell sends
typedef struct {
    pid_t pid;
    char cmmd[1024]; 
} History;

typedef struct {
    pid_t pid;
    char name[1024];   // struct for storing info of all processes (PCB)
    int run_s;
    int wait_s;
    int submission_s;
    int finished;
} Job;
typedef struct {
    pid_t pid;
    char name[1024];
    int submission_s;
    int completion_s;  // struct for the final report sent back to the shell.
    int runtime_S;
    int waittime_s;
} JobReport;

Job readyjob_q[MAX_JOBS];
JobReport finishjob_q[MAX_JOBS];
int job_count=0;
int f_count=0;

void add_job(History new_j,int current_s) {
    if (job_count>=MAX_JOBS) {
        return;
    }
    readyjob_q[job_count].pid=new_j.pid;
    strncpy(readyjob_q[job_count].name,new_j.cmmd,1023);  // Function for adding a new job in queue
    readyjob_q[job_count].run_s=0;
    readyjob_q[job_count].wait_s=0;
    readyjob_q[job_count].submission_s=current_s;
    readyjob_q[job_count].finished=0;
    job_count++;
    printf("Scheduler: Added job %s (PID %d) at slice %d.\n", new_j.cmmd, new_j.pid, current_s);
}
int main(int argc,char*argv[]) {
    if (argc != 5) {
        fprintf(stderr, "Scheduler:incorrect arguments.\n");
        return EXIT_FAILURE;
    }
    signal(SIGINT,SIG_IGN);
    int ncpu, tslice, readPipe, writePipe;
    sscanf(argv[1],"%d",&ncpu);
    sscanf(argv[2],"%d",&tslice);
    sscanf(argv[3],"%d",&readPipe);
    sscanf(argv[4],"%d",&writePipe);
    fcntl(readPipe, F_SETFL, O_NONBLOCK);
    printf("Scheduler starting. NCPU=%d, TSLICE=%dms\n",ncpu,tslice);
    int timeDone_s=0;
    int pls_shutdown=0;
    while (1) {
        //Checking for finished processes
        for (int i = 0; i < job_count; i++) {
            if (!readyjob_q[i].finished) {
                if (kill(readyjob_q[i].pid, 0) == -1 && errno == ESRCH) {
                    readyjob_q[i].finished = 1;
                    finishjob_q[f_count].pid = readyjob_q[i].pid;
                    strncpy(finishjob_q[f_count].name,readyjob_q[i].name,1023);
                    finishjob_q[f_count].submission_s=readyjob_q[i].submission_s;
                    finishjob_q[f_count].completion_s=timeDone_s; 
                    finishjob_q[f_count].runtime_S=readyjob_q[i].run_s;
                    finishjob_q[f_count].waittime_s=readyjob_q[i].wait_s;
                    f_count++;
                    printf("Scheduler: Job %s (PID %d) detected as finished at slice %d.\n", readyjob_q[i].name, readyjob_q[i].pid, timeDone_s);
                }
            }
        }
        //Remove finished jobs from the ready queue
        Job alive_j[MAX_JOBS];
        int alive_count=0;
        for (int i=0;i<job_count;i++) {
            if (!readyjob_q[i].finished) {
                alive_j[alive_count++]=readyjob_q[i];
            }
        }
        job_count=alive_count;
        memcpy(readyjob_q,alive_j,sizeof(Job)*job_count);
        // Checking for new jobs from the shell
        History shellSent;
        while (read(readPipe,&shellSent,sizeof(History))>0) {
            if (shellSent.pid==-1) {
                pls_shutdown=1;
                printf("Scheduler: Shutdown signal received.\n");
            } else {
                add_job(shellSent, timeDone_s);
            }
        }
       // Exit Condition 
        if(pls_shutdown && job_count==0) {
            break;
        }
        if (job_count==0) {
            usleep(tslice*1000);
            timeDone_s++;
            continue;
        }
        // Selecting jobs to run 
        int jobs_to_run[ncpu];
        int procsRun =0;
        for (int i = 0;i<job_count && procsRun<ncpu; i++) {
            jobs_to_run[procsRun++]=i;
        }
        for (int i=0;i<job_count; i++) {
            int yesRunning = 0;
            for (int j=0;j<procsRun; j++) {
                if (i==jobs_to_run[j]) {
                    yesRunning=1;
                    break;
                }
            }
            if(yesRunning) {
                readyjob_q[i].run_s++;
            }
            else {
                readyjob_q[i].wait_s++;
                }    
            
        }
        
        for (int i=0;i<procsRun; i++) {
            kill(readyjob_q[jobs_to_run[i]].pid,SIGCONT);
        }
        usleep(tslice*1000);
        for (int i=0;i<procsRun;i++) {
            if (kill(readyjob_q[jobs_to_run[i]].pid, 0)==0) {
                 kill(readyjob_q[jobs_to_run[i]].pid,SIGSTOP);
            }
        }
        timeDone_s++;
        Job ran_jobs[ncpu];
        for (int i = 0;i<procsRun; i++){
            ran_jobs[i] = readyjob_q[jobs_to_run[i]];
        }
        Job wait_j[MAX_JOBS];
        int num_waiting =job_count-procsRun;
        if (num_waiting>0) {
            memcpy(wait_j, &readyjob_q[procsRun],sizeof(Job)*num_waiting);
        }
        
        memcpy(&readyjob_q[0],wait_j, sizeof(Job)*num_waiting);
        memcpy(&readyjob_q[num_waiting],ran_jobs, sizeof(Job)*procsRun);
    }
    printf("Scheduler: All jobs finished.Final report:\n");
    write(writePipe,&f_count, sizeof(int));
    if (f_count>0) {
        write(writePipe,finishjob_q, sizeof(JobReport)*f_count);
    }
    
    close(readPipe);
    close(writePipe);
    printf("Scheduler exiting.\n");
    return EXIT_SUCCESS;
}

