#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>
#define MAX_INPUT 1024
#define MAX_ARGS 64
#define MAX_JOBS 100
#define MAX_HISTORY 100
typedef struct{
    pid_t pid;
    char cmmd[MAX_INPUT];
} History;

typedef struct{
    pid_t pid;
    char name[MAX_INPUT];
    int submission_slice;
    int completion_slice;
    int run_time_slices;
    int wait_time_slices;
} JobReport;

History history[MAX_HISTORY];
int history_c = 0;

// global flag for the signal handler.
// this special type is safe to use between a signal handler and the main program.
volatile sig_atomic_t sigint_received = 0;

//signal handler
void handle_sigint(int sig){
    sigint_received=1;
}

void sigchld_handler(int sig){
    while (waitpid(-1,NULL,WNOHANG)>0);
}

void add_to_history(const char *cmd){  // function to add a command string to the history log and initializes its metrics.
    if (history_c<MAX_HISTORY){
        strncpy(history[history_c].cmmd,cmd,MAX_INPUT);
        history[history_c].cmmd[MAX_INPUT-1]='\0';
        history[history_c].pid=-1;
        history_c++;
    }
}

void show_history(){       // Implements the `history` command by printing the command log.
    printf("Command History:\n");
    for (int i=0;i<history_c;i++){
        printf("%d:%s\n",i+1,history[i].cmmd);
    }
}

void parse_command(char *cmd,char **args){   //Parses a command string into an array of arguments for execvp().
    int argc=0;
    char *token=strtok(cmd, " ");
    while (token !=NULL && argc<MAX_ARGS-1){
        args[argc++]=token;
        token=strtok(NULL, " ");
    }
    args[argc]=NULL;      // execvp requires a NULL-terminated list
}

int split_pipeline(char *line,char **cmds){   // Splits an input line into multiple command strings based on the '|' delimiter.
    int count=0;
    char *token=strtok(line, "|");
    while (token !=NULL && count<MAX_ARGS-1){
        while (*token==' '){
            token++;
        }
        cmds[count++]=token;
        token=strtok(NULL,"|");
    }
    return count;
}

void record_execution(pid_t pid){
    history[history_c-1].pid=pid;
}

void create_process_and_run(char **args){          // Executes a single command using the fork-exec-wait pattern.
    pid_t pid=fork();
    if(pid==0){ // Child process
        execvp(args[0],args);      // Replace this process with the new command    
        if (errno==ENOENT) {
            fprintf(stderr, "myshell: command not found: %s\n", args[0]);
        } else{
            perror("myshell execvp error");
        }
        exit(EXIT_FAILURE);
    }else if(pid>0){ // Parent process
        int status;
        waitpid(pid,&status,0);       // Wait for the child process to finish
        record_execution(pid);
    }else{
        perror("fork");         // Fork failed when pid < 0
    }
}

void run_pipeline(char **cmds,int cmd_count){     //Executes a series of commands connected by pipes.
    int pipefd[2*(cmd_count-1)];        // Array to hold all pipe file descriptors
    for (int i=0;i<cmd_count-1;i++){
        if (pipe(pipefd+i*2)<0){     // Create n-1 pipes for n commands
            perror("pipe");
            exit(EXIT_FAILURE);
        }
    }
    pid_t last_pid=-1;        // initializing pid
    for (int i=0;i<cmd_count;i++){
        pid_t pid=fork();     // Fork a child for each command in the pipeline
        if (pid==0){ // Child Process
            char *args[MAX_ARGS];
            parse_command(cmds[i],args);   // Parse the command into arguments
            if (i>0){
                dup2(pipefd[(i-1)*2],STDIN_FILENO);        // defines the fd[0], fd[2], etc to be the input of the pipeline
            }
            if (i<cmd_count-1){
                dup2(pipefd[i*2+1],STDOUT_FILENO);     // defines the fd[1], fd[3], etc to be the output of the pipeline
            }
            for (int j=0;j<2*(cmd_count-1);j++){
                close(pipefd[j]);   // Close all pipe fds in the child after duplicating
            }
            execvp(args[0],args);  // Execute the command
            if(errno==ENOENT){  // execvp failed
                fprintf(stderr, "myshell: command not found: %s\n", args[0]);
            }else{
                perror("myshell execvp error");
            }
            exit(EXIT_FAILURE);
        } else if(pid<0){       //executes if the fork fails.
            perror("fork");
            exit(EXIT_FAILURE);
        }
        last_pid=pid; // Storing the last child's PID
    }

    for (int i=0; i<2*(cmd_count-1);i++){ //Parent Process
        close(pipefd[i]);    // The parent must close all its copies of the pipe ends to allow children to terminate
    }
    // MODIFIED: wait for all children in the pipeline before recording execution
    for (int i=0;i<cmd_count;i++){
        wait(NULL);     // Wait for all child processes to finish
    }
    record_execution(last_pid);
}

int parse_command_type(const char *line){   // Determines the type of command entered by the user.(submit , exit , history , normal command)
    if (strncmp(line, "submit", 6)==0)
        return 1;
    else if (strcmp(line, "exit")==0)
        return 2;
    else if (strcmp(line, "history")==0)
        return 3;
    else
        return 0; // Normal command
}

void handle_submit_command(char *prog_name, int pipe_to_sched_fd) {    //Handles the submit command
    pid_t pid=fork();

    if (pid<0){
        perror("fork for submit failed");
        return;
    }

    if (pid==0){   //child process
        char *args[]={prog_name,NULL};
        execv(prog_name,args);
        perror("execv submitted job failed");
        exit(EXIT_FAILURE);
    }else{  //parent process
        printf("Job submitted: %s with PID %d\n",prog_name,pid);
        History job;
        job.pid=pid;
        strncpy(job.cmmd, prog_name, sizeof(job.cmmd)-1);
        job.cmmd[sizeof(job.cmmd)-1]='\0';
        if (write(pipe_to_sched_fd, &job, sizeof(History)) != sizeof(History)) {        // Send job info to scheduler
            perror("Shell: failed to write job info to scheduler");
        }
    }
}

void print_final_report(JobReport reports[], int count){   //Prints the final job report received from the scheduler.
    printf("FINAL JOB SUMMARY\n");
    printf("-----------------------------------------------------------------\n");
    printf("%-20s | %-7s | %-12s | %-12s | %-10s | %-10s\n", "Job Name", "PID", "Submitted", "Completed", "Run Time", "Wait Time");
    printf("-----------------------------------------------------------------\n");
    for (int i = 0; i < count; i++) {
        printf("%-20s | %-7d | TSLICE %-6d | TSLICE %-6d | %-10d | %-10d\n", reports[i].name, reports[i].pid, reports[i].submission_slice, reports[i].completion_slice, reports[i].run_time_slices, reports[i].wait_time_slices);
    }
    printf("-----------------------------------------------------------------\n");
}

int main(int argc, char *argv[]){
    if (argc != 3) {
        fprintf(stderr,"Usage: %s <NCPU> <TSLICE_ms>\n",argv[0]);
        return EXIT_FAILURE;
    }

    char *ncpu_str=argv[1];
    char *tslice_str=argv[2];

    struct sigaction sa;
    sa.sa_handler=handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags=0; // this flag ensures blocking calls like getline are interrupted.
    if (sigaction(SIGINT,&sa,NULL)==-1){
        perror("sigaction");
        return EXIT_FAILURE;
    }

    signal(SIGCHLD, sigchld_handler);

    int pipe_to_sched[2], pipe_from_sched[2];
    if (pipe(pipe_to_sched)==-1 || pipe(pipe_from_sched)==-1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid_t sched_pid=fork();
    if (sched_pid<0) {
        perror("fork scheduler");
        return EXIT_FAILURE;
    }

    if (sched_pid==0) {
        //execute the Scheduler
        close(pipe_to_sched[1]);
        close(pipe_from_sched[0]);

        char read_fd_str[10],write_fd_str[10];
        snprintf(read_fd_str,sizeof(read_fd_str),"%d",pipe_to_sched[0]);
        snprintf(write_fd_str,sizeof(write_fd_str),"%d",pipe_from_sched[1]);

        char *args[]={"./SimpleScheduler",ncpu_str,tslice_str,read_fd_str,write_fd_str,NULL};
        execv("./SimpleScheduler",args);
        perror("execv SimpleScheduler failed");
        exit(EXIT_FAILURE);
    }

    //Parent process
    close(pipe_to_sched[0]);
    close(pipe_from_sched[1]);
    printf("SimpleShell started. Scheduler PID: %d\n",sched_pid);
    char *line=NULL;
    size_t bufsize=0;

    while (!sigint_received){
        printf("giveInput> ");
        fflush(stdout);
        ssize_t nread=getline(&line, &bufsize, stdin);
        
        // this will now be -1 if Ctrl+C interrupts getline.
        if (nread==-1) { //error checking
            break;
        }
        if (line[nread-1]=='\n') {
            line[nread-1]='\0';
        }
        if (strlen(line)==0) {
            continue;
        }

        add_to_history(line);
        char line_copy[MAX_INPUT];
        strcpy(line_copy, line);

        int command_type=parse_command_type(line_copy);
        char *pipeline_cmds[MAX_ARGS];
        int cmd_count=split_pipeline(line, pipeline_cmds);

        if (cmd_count>1){
            run_pipeline(pipeline_cmds, cmd_count);
        } else if(command_type==1) {
            char *token=strtok(line_copy, " \t\n");
            while (token!=NULL){
                if (strcmp(token, "submit")==0){
                    token=strtok(NULL," \t\n"); // get the program name
                    if (token!=NULL){
                        handle_submit_command(token, pipe_to_sched[1]);
                    } else {
                        fprintf(stderr, "Usage: submit <executable>\n");
                        break;
                    }
                }
                token=strtok(NULL," \t\n");
        }
        } else if (command_type==2){ // Exit command
            break;
        } else if (command_type==3) { // History command
            show_history();
        } else{ // Normal command
            char *args[MAX_ARGS];
            parse_command(line,args);
            if (args[0]==NULL){
                continue;
            }
            create_process_and_run(args);
        }
    }
    // this is executed for both 'exit' and Ctrl+C.
    printf("\nShell: Sending shutdown signal to scheduler...\n");
    History shutdown_msg={-1, "SHUTDOWN"};
    // sent shutdown message to the scheduler.
    write(pipe_to_sched[1],&shutdown_msg,sizeof(History));
    // waiting for the scheduler to send back the final report
    int count=0;
    JobReport reports[MAX_JOBS];
    if(read(pipe_from_sched[0],&count,sizeof(int))>0){
        if(count>0){
            read(pipe_from_sched[0],reports,sizeof(JobReport)*count);
        }
    }

    waitpid(sched_pid,NULL,0); // waiting for scheduler to terminate
    printf("Scheduler terminated.\n");

    if (count>0){
        print_final_report(reports, count);
    }

    close(pipe_to_sched[1]);
    close(pipe_from_sched[0]);
    free(line);

    exit(EXIT_SUCCESS);
}
