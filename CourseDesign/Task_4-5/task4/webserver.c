/* Server Code */
/* webserver.c */
/* The following main code is from https://github.com/ankushagarwal/nweb, but it is modified
 * slightly */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "thread_pool.h"

#define VERSION 23
#define BUFSIZE 8096
#define ERROR 42
#define LOG 44
#define FORBIDDEN 403
#define NOTFOUND 404
#define INFO 22

#define THREAD_NUM 1000

#define SEM_NAME "sem_1st"
#define SHM_NAME "mmap_1st"

#ifndef SIGCLD
#    define SIGCLD SIGCHLD
#endif


/* structures */
struct
{
    char* ext;
    char* filetype;
} extensions[] = {{"gif", "image/gif"},
                  {"jpg", "image/jpg"},
                  {"jpeg", "image/jpeg"},
                  {"png", "image/png"},
                  {"ico", "image/ico"},
                  {"zip", "image/zip"},
                  {"gz", "image/gz"},
                  {"tar", "image/tar"},
                  {"htm", "text/html"},
                  {"html", "text/html"},
                  {0, 0}};

typedef struct
{
    int hit;
    int fd;
} webparam;

/* Global Varibles */

long long tot_pcr;   // 总客户端请求处理时间
long long tot_rs;    // 总读socket时间
long long tot_ws;    // 总写socket时间
long long tot_rp;    // 总读网页数据时间
long long tot_log;   // 总写log时间

sem_t psem;

/* Functions */

void* testout(void * arg){
    printf("Helloworld\n");
}

/* log message at console */
void log_console(int type, char* msg)
{
    switch (type) {
    case INFO: printf("[INFO]: %s\n", msg); break;
    case ERROR: printf("[ERROR]: %s\n", msg); break;
    }
}

/* Log function, logs informational messages during runtime to the webserver.log file */
void logger(int type, char* s1, char* s2, int socket_fd)
{

    int fd;
    char logbuffer[BUFSIZE * 2];

    time_t timep;
    time(&timep);   // get current time

    /* Depending on the message type, either store the message in the logbuffer or send it directly
     * through the socket channel to the client */
    switch (type) {
    case ERROR:
        (void)sprintf(logbuffer, "ERROR: %s:%s Errno=%d exiting pid=%d", s1, s2, errno, getpid());
        break;
    case FORBIDDEN:
        (void)write(
            socket_fd,
            "HTTP/1.1 403 Forbidden\nContent-Length: 185\nConnection: close\nContent-Type: "
            "text/html\n\n<html><head>\n<title>403 "
            "Forbidden</title>\n</head><body>\n<h1>Forbidden</h1>\n The requested URL, file type "
            "or operation is not allowed on this simple static file webserver.\n</body></html>\n",
            271);
        (void)sprintf(logbuffer, "FORBIDDEN: %s:%s", s1, s2);
        break;
    case NOTFOUND:
        (void)write(
            socket_fd,
            "HTTP/1.1 404 Not Found\nContent-Length: 136\nConnection: close\nContent-Type: "
            "text/html\n\n<html><head>\n<title>404 Not Found</title>\n</head><body>\n<h1>Not "
            "Found</h1>\nThe requested URL was not found on this server.\n</body></html>\n",
            224);
        (void)sprintf(logbuffer, "NOT FOUND: %s:%s", s1, s2);
        break;
    case LOG:
        (void)sprintf(logbuffer, "%s INFO: %s:%s:%d", ctime(&timep), s1, s2, socket_fd);
        break;
    }

    /* Store the messages from the logbuffer into the webserver.log file */
    if ((fd = open("webserver.log", O_CREAT | O_WRONLY | O_APPEND, 0644)) >= 0) {
        (void)write(fd, logbuffer, strlen(logbuffer));
        (void)write(fd, "\n", 1);
        (void)close(fd);
    }
}

/* This function implements the main functionality of the WebServer. It first parses the client's
 * request, extracts the requested file name from it, reads the file into a buffer from the local
 * file system, and generates an appropriate HTTP response message. Finally, it sends the HTTP
 * response message back to the client through the server's socket channel. */

void* web(void* data)
{
    webparam* param = (webparam*)data;
    int fd = param->fd;
    int hit = param->hit;
    log_console(INFO, "A web thread is created.");

    // duration statistics
    struct timeval start_time, end_time;
    struct timeval pstart_time, pend_time;
    long long pcr_cnt = 0;
    long long rs_cnt = 0;
    long long ws_cnt = 0;
    long long rp_cnt = 0;
    long long log_cnt = 0;

    int j, file_fd, buflen;
    long i, ret, len;
    char* fstr;
    static char buffer[BUFSIZE + 1]; /* Set a static buffer */

    /*---------- 请求处理开始 ----------*/
    gettimeofday(&pstart_time, NULL);

    gettimeofday(&start_time, NULL);
    /*---------- 读socket开始 ----------*/
    ret = read(
        fd, buffer, BUFSIZE); /* Read the client's request message from the connection channel */
    if (ret == 0 || ret == -1) {
        logger(FORBIDDEN,
               "failed to read browser request",
               "",
               fd); /* If reading the client's message fails, send an HTTP error response message to
                       the client */
    }
    if (ret > 0 &&
        ret < BUFSIZE) /* Set the valid string, i.e., terminate the string with a null character */
        buffer[ret] = 0;
    else
        buffer[0] = 0;
    for (i = 0; i < ret; i++) /* Remove "CR" and "LF" characters from the message string */
        if (buffer[i] == '\r' || buffer[i] == '\n') buffer[i] = '*';
    logger(LOG, "request", buffer, hit);
    /*---------- 读socket结束 ----------*/
    gettimeofday(&end_time, NULL);
    rs_cnt = (end_time.tv_sec - start_time.tv_sec) * 1000 +
             (end_time.tv_usec - start_time.tv_usec) / 1000;

    /*---------- 日志写入开始 ----------*/
    gettimeofday(&start_time, NULL);
    /* Check if the client's HTTP request message is of GET type; if not, provide an appropriate
     * response message */
    if (strncmp(buffer, "GET ", 4) && strncmp(buffer, "get ", 4)) {
        logger(FORBIDDEN, "Only simple GET operation supported", buffer, fd);
    }
    for (i = 4; i < BUFSIZE;
         i++) { /* Null terminate after the second space to ignore extra information */
        if (buffer[i] == ' ') { /* The string is "GET URL " + lots of other stuff */
            buffer[i] = 0;
            break;
        }
    }
    for (j = 0; j < i - 1;
         j++) /* Check the path in the message, and disallow any occurrence of "." in the path */
        if (buffer[j] == '.' && buffer[j + 1] == '.') {
            logger(FORBIDDEN, "Parent directory (..) path names not supported", buffer, fd);
        }
    if (!strncmp(&buffer[0], "GET /\0", 6) ||
        !strncmp(&buffer[0], "get /\0", 6)) /* If the request message does not contain a valid file
                                               name, use the default file name "index.html" */
        (void)strcpy(buffer, "GET /index.html");

    /* Check if the requested file type is supported by this server based on the predefined file
     * types in the "extensions" array */
    buflen = strlen(buffer);
    fstr = (char*)0;
    for (i = 0; extensions[i].ext != 0; i++) {
        len = strlen(extensions[i].ext);
        if (!strncmp(&buffer[buflen - len], extensions[i].ext, len)) {
            fstr = extensions[i].filetype;
            break;
        }
    }
    if (fstr == 0) logger(FORBIDDEN, "file extension type not supported", buffer, fd);

    if ((file_fd = open(&buffer[5], O_RDONLY)) == -1) { /* Open the specified file name */
        logger(NOTFOUND, "failed to open file", &buffer[5], fd);
    }
    logger(LOG, "SEND", &buffer[5], hit);
    len = (long)lseek(file_fd, (off_t)0, SEEK_END); /* Get the file length using lseek */
    (void)lseek(
        file_fd, (off_t)0, SEEK_SET); /* Set the file pointer to the beginning of the file */
    (void)sprintf(buffer,
                  "HTTP/1.1 200 OK\nServer: nweb/%d.0\nContent-Length: %ld\nConnection: "
                  "close\nContent-Type: %s\n\n",
                  VERSION,
                  len,
                  fstr); /* Header + a blank line */
    logger(LOG, "Header", buffer, hit);
    (void)write(fd, buffer, strlen(buffer));

    /*---------- 日志写入结束 ----------*/
    gettimeofday(&end_time, NULL);
    log_cnt = (end_time.tv_sec - start_time.tv_sec) * 1000000 +
              (end_time.tv_usec - start_time.tv_usec);

    /*---------- 读网页数据开始 ----------*/

    printf("\t\tData: hit=%d, fd=%d, ret=%d, len=%d, file_fd=%d, fstr=%s, buffer=%s\n", hit, fd, ret,len, file_fd, fstr, buffer);

    gettimeofday(&start_time, NULL);
    /* Continuously read the file content and send it to the client through the socket channel */
    while ((ret = read(file_fd, buffer, BUFSIZE)) > 0) {
        /*---------- 读网页数据结束 ----------*/
        gettimeofday(&end_time, NULL);
        rp_cnt += (end_time.tv_sec - start_time.tv_sec) * 1000000 +
                  (end_time.tv_usec - start_time.tv_usec);
        /*---------- 写socket开始 ----------*/
        gettimeofday(&start_time, NULL);
        (void)write(fd, buffer, ret);
        /*---------- 写socket结束 ----------*/
        gettimeofday(&end_time, NULL);
        ws_cnt += (end_time.tv_sec - start_time.tv_sec) * 1000000 +
                  (end_time.tv_usec - start_time.tv_usec);
        // 下一次读文件开始时间
        gettimeofday(&start_time, NULL);
    }

    sleep(1); /* The purpose of sleep is to prevent the socket channel from closing before the
                 message is sent */

    close(fd);
    free(param);

    /*---------- 请求处理结束 ----------*/
    gettimeofday(&pend_time, NULL);
    pcr_cnt = (pend_time.tv_sec - pstart_time.tv_sec) * 1000 +
              (pend_time.tv_usec - pstart_time.tv_usec) / 1000;

    // 写回统计量
    sem_wait(&psem);
    tot_pcr += pcr_cnt;
    tot_log += log_cnt;
    tot_rp += rp_cnt;
    tot_rs += rs_cnt;
    tot_ws += ws_cnt;
    sem_post(&psem);

    // 输出消耗时间
    // long long tot_time = tot_log + tot_pcr + tot_rp + tot_rs + tot_ws;
    // printf("====================\n");
    // printf("# 成功处理%d个客户端请求，共消耗%lldms，其中:\n", hit, tot_time);
    // printf("\t平均每个客户端完成[请求处理]时间为:%lldms\n", tot_pcr / hit);
    // printf("\t平均每个客户端完成[读socket]时间为:%lldms\n", tot_rs / hit);
    // printf("\t平均每个客户端完成[写socket]时间为:%lldμs\n", tot_ws / hit);
    // printf("\t平均每个客户端完成[读网页数据]时间为:%lldμs\n", tot_rp / hit);
    // printf("\t平均每个客户端完成[请写日志数据]时间为:%lldμs\n", tot_log / hit);
    // printf("====================\n");

    // duration statistics calculate
    // gettimeofday(&end_time, NULL);
    // long long execution_time =
    // (end_time.tv_sec - start_time.tv_sec) * 1000000 + (end_time.tv_usec - start_time.tv_usec);
}

int main(int argc, char** argv)
{
    int i, port, listenfd, socketfd, hit;
    socklen_t length;
    static struct sockaddr_in cli_addr;  /* static = initialized to zeros */
    static struct sockaddr_in serv_addr; /* static = initialized to zeros */

    sem_init(&psem, 0, 1);

    /* Parse command-line arguments */
    if (argc < 3 || argc > 3 || !strcmp(argv[1], "-?")) {
        (void)printf("hint: nweb Port-Number Top-Directory\t\tversion %d\n\n"
                     "\tnweb is a small and very safe mini web server\n"
                     "\tnweb only serves out files/web pages with extensions named below\n"
                     " and only from the named directory or its sub-directories.\n"
                     "There are no fancy features - it's safe and secure.\n\n"
                     "Example: webserver 8181 /home/nwebdir &\n\n"
                     "Only Supports:",
                     VERSION);

        for (i = 0; extensions[i].ext != 0; i++) (void)printf(" %s", extensions[i].ext);

        (void)printf("\nNot Supported: URLs including \"..\", Java, Javascript, CGI\n"
                     "Not Supported: directories / /etc /bin /lib /tmp /usr /dev /sbin \n"
                     "No warranty given or implied\nNigel Griffiths nag@uk.ibm.com\n");
        exit(0);
    }
    if (!strncmp(argv[2], "/", 2) || !strncmp(argv[2], "/etc", 5) || !strncmp(argv[2], "/bin", 5) ||
        !strncmp(argv[2], "/lib", 5) || !strncmp(argv[2], "/tmp", 5) ||
        !strncmp(argv[2], "/usr", 5) || !strncmp(argv[2], "/dev", 5) ||
        !strncmp(argv[2], "/sbin", 6)) {
        (void)printf("ERROR: Bad top directory %s, see nweb -?\n", argv[2]);
        exit(3);
    }
    if (chdir(argv[2]) == -1) {
        (void)printf("ERROR: Can't change to directory %s\n", argv[2]);
        exit(4);
    }

    /* Establish the server's listening socket */
    if ((listenfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) logger(ERROR, "system call", "socket", 0);

    port = atoi(argv[1]);
    if (port < 0 || port > 60000) logger(ERROR, "Invalid port number (try 1->60000)", argv[1], 0);

    /* init thread attribution */

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

    // 初始化线程池
    threadpool* pool=init_thead_pool(THREAD_NUM);

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port = htons(port);
    if (bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0)
        logger(ERROR, "system call", "bind", 0);
    if (listen(listenfd, 64) < 0) logger(ERROR, "system call", "listen", 0);
 
    /* fork child to process the client */
    for (hit = 1;; hit++) {
        length = sizeof(cli_addr);
       
        if ((socketfd = accept(listenfd, (struct sockaddr*)&cli_addr, &length)) < 0)
        {
            logger(ERROR, "system call", "accept", 0);
        }
 
        printf("hit:%d\n", hit);
        webparam* param = malloc(sizeof(webparam));
        param->fd = socketfd;
        param->hit = hit;

        task* new_request = (task*)malloc(sizeof(struct task));
        new_request->arg= param;
        new_request->function = &web;
        new_request->next=NULL;
   
        add_task_to_threadpool(pool, new_request);
    }
    // 销毁信号量
    sem_destroy(&psem);
    // 销毁线程池
    destory_threadpool(pool);
}
