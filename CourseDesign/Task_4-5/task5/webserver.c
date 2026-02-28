/* Server Code */
#include "thread_pool.h"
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

#define VERSION 23
#define BUFSIZE 8096
#define ERROR 42
#define LOG 44
#define FORBIDDEN 403
#define NOTFOUND 404
#define INFO 22
#define THREAD_NUM 10
#define SEM_NAME "sem_1st"
#define SHM_NAME "mmap_1st"

#ifndef SIGCLD
#define SIGCLD SIGCHLD
#endif

/* structures */
struct
{
    char* ext;
    char* filetype;
} extensions[] = { { "gif", "image/gif" },
                   { "jpg", "image/jpg" },
                   { "jpeg", "image/jpeg" },
                   { "png", "image/png" },
                   { "ico", "image/ico" },
                   { "zip", "image/zip" },
                   { "gz", "image/gz" },
                   { "tar", "image/tar" },
                   { "htm", "text/html" },
                   { "html", "text/html" },
                   { 0, 0 } };
typedef struct
{
    int hit;
    int fd;
    long ret;
    long len;
    int file_fd;
    char* fstr;
    char buffer[BUFSIZE + 1];
} webparam;
/* Global Varibles */
threadpool* read_msg_pool;
threadpool* read_file_pool;
threadpool* send_msg_pool;

/* Functions */
/* log message at console */
void log_console(int type, char* msg)
{
    switch (type)
    {
    case INFO:
        printf("[INFO]: %s\n", msg);
        break;
    case ERROR:
        printf("[ERROR]: %s\n", msg);
        break;
    }
}

void logger(int type, char* s1, char* s2, int socket_fd)
{
    int fd;
    char logbuffer[BUFSIZE * 2];
    time_t timep;time(&timep); 
    switch (type)
    {
    case ERROR:
        (void)sprintf(logbuffer, "ERROR: %s:%s Errno=%d exiting pid=%d", s1, s2,
                      errno, getpid());
        break;
    case FORBIDDEN:
        (void)write(socket_fd,
                    "HTTP/1.1 403 Forbidden\nContent-Length: 185\nConnection: "
                    "close\nContent-Type: "
                    "text/html\n\n<html><head>\n<title>403 "
                    "Forbidden</title>\n</head><body>\n<h1>Forbidden</h1>\n "
                    "The requested URL, file type "
                    "or operation is not allowed on this simple static file "
                    "webserver.\n</body></html>\n",
                    271);
        (void)sprintf(logbuffer, "FORBIDDEN: %s:%s", s1, s2);
        break;
    case NOTFOUND:
        (void)write(socket_fd,
                    "HTTP/1.1 404 Not Found\nContent-Length: 136\nConnection: "
                    "close\nContent-Type: "
                    "text/html\n\n<html><head>\n<title>404 Not "
                    "Found</title>\n</head><body>\n<h1>Not "
                    "Found</h1>\nThe requested URL was not found on this "
                    "server.\n</body></html>\n",
                    224);
        (void)sprintf(logbuffer, "NOT FOUND: %s:%s", s1, s2);
        break;
    case LOG:
        (void)sprintf(logbuffer, "%s INFO: %s:%s:%d", ctime(&timep), s1, s2,
                      socket_fd);
        break;
    }
    if ((fd = open("webserver.log", O_CREAT | O_WRONLY | O_APPEND, 0644)) >= 0)
    {
        (void)write(fd, logbuffer, strlen(logbuffer));
        (void)write(fd, "\n", 1);
        (void)close(fd);
    }
}
/* 业务分割，前文已给出实现 */
void* send_msg(void* arg);
void* read_file(void* arg);
void* read_msg(void* arg);

int main(int argc, char** argv)
{
    int i, port, listenfd, socketfd, hit;
    socklen_t length;
    static struct sockaddr_in cli_addr;
    static struct sockaddr_in serv_addr;
    if (argc < 3 || argc > 3 || !strcmp(argv[1], "-?"))
    {
        (void)printf(
            "hint: nweb Port-Number Top-Directory\t\tversion %d\n\n"
            "\tnweb is a small and very safe mini web server\n"
            "\tnweb only serves out files/web pages with extensions named "
            "below\n"
            " and only from the named directory or its sub-directories.\n"
            "There are no fancy features - it's safe and secure.\n\n"
            "Example: webserver 8181 /home/nwebdir &\n\n"
            "Only Supports:",
            VERSION);

        for (i = 0; extensions[i].ext != 0; i++)
            (void)printf(" %s", extensions[i].ext);

        (void)printf(
            "\nNot Supported: URLs including \"..\", Java, Javascript, CGI\n"
            "Not Supported: directories / /etc /bin /lib /tmp /usr /dev /sbin "
            "\n"
            "No warranty given or implied\nNigel Griffiths nag@uk.ibm.com\n");
        exit(0);
    }
    if (!strncmp(argv[2], "/", 2) || !strncmp(argv[2], "/etc", 5)
        || !strncmp(argv[2], "/bin", 5) || !strncmp(argv[2], "/lib", 5)
        || !strncmp(argv[2], "/tmp", 5) || !strncmp(argv[2], "/usr", 5)
        || !strncmp(argv[2], "/dev", 5) || !strncmp(argv[2], "/sbin", 6))
    {
        (void)printf("ERROR: Bad top directory %s, see nweb -?\n", argv[2]);
        exit(3);
    }
    if (chdir(argv[2]) == -1)
    {
        (void)printf("ERROR: Can't change to directory %s\n", argv[2]);
        exit(4);
    }

    /* Establish the server's listening socket */
    if ((listenfd = socket(AF_INET, SOCK_STREAM, 0)) < 0)
        logger(ERROR, "system call", "socket", 0);
    port = atoi(argv[1]);
    if (port < 0 || port > 60000)
        logger(ERROR, "Invalid port number (try 1->60000)", argv[1], 0);
    /* init thread attribution */
    read_msg_pool = init_thead_pool(THREAD_NUM);
    read_file_pool = init_thead_pool(THREAD_NUM);
    send_msg_pool = init_thead_pool(THREAD_NUM);
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port = htons(port);
    if (bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0)
        logger(ERROR, "system call", "bind", 0);
    if (listen(listenfd, 64) < 0)
        logger(ERROR, "system call", "listen", 0);

    /* fork child to process the client */
    for (hit = 1;; hit++)
    {
        length = sizeof(cli_addr);
        if ((socketfd = accept(listenfd, (struct sockaddr*)&cli_addr, &length))
            < 0)
        {
            logger(ERROR, "system call", "accept", 0);
        }
        printf("hit:%d\n", hit);
        webparam* param = (webparam*)malloc(sizeof(webparam));
        param->fd = socketfd;
        param->hit = hit;
        task* new_request = (task*)malloc(sizeof(struct task));
        new_request->arg = param;
        new_request->function = &read_msg;
        new_request->next = NULL;
        add_task_to_threadpool(read_msg_pool, new_request);

        printf("########## 统计数据 ##########\n");
        printf("---------- read_msg_pool ----------\n");
        pthread_mutex_lock(&read_msg_pool->thcount_lock);
        printf("\t线程平均活跃时间:%dμs\n\t线程平均阻塞时间:%d"
               "ms\n\t最大活跃线程数:%d\n\t最小活跃线程数:%d"
               "\n\t平均活跃线程数：%d\n",
               read_msg_pool->tot_active_time / hit,
               read_msg_pool->tot_block_time / hit, read_msg_pool->max_working,
               read_msg_pool->min_working, read_msg_pool->tot_working / hit);
        pthread_mutex_unlock(&read_msg_pool->thcount_lock);
        printf("---------- read_file_pool ----------\n");
        pthread_mutex_lock(&read_file_pool->thcount_lock);
        printf("\t线程平均活跃时间:%dμs\n\t线程平均阻塞时间:%d"
               "ms\n\t最大活跃线程数:%d\n\t最小活跃线程数:%d"
               "\n\t平均活跃线程数：%d\n",
               read_file_pool->tot_active_time / hit,
               read_file_pool->tot_block_time / hit,
               read_file_pool->max_working, read_file_pool->min_working,
               read_file_pool->tot_working / hit);
        pthread_mutex_unlock(&read_file_pool->thcount_lock);
        printf("---------- send_msg_pool ----------\n");
        pthread_mutex_lock(&send_msg_pool->thcount_lock);
        printf("\t线程平均活跃时间:%dμs\n\t线程平均阻塞时间:%d"
               "ms\n\t最大活跃线程数:%d\n\t最小活跃线程数:%d"
               "\n\t平均活跃线程数：%d\n",
               send_msg_pool->tot_active_time / hit,
               send_msg_pool->tot_block_time / hit, send_msg_pool->max_working,
               send_msg_pool->min_working, send_msg_pool->tot_working / hit);

        pthread_mutex_unlock(&send_msg_pool->thcount_lock);
        printf("#############################\n");
    }
    // 销毁线程池
    destory_threadpool(read_msg_pool);
    destory_threadpool(read_file_pool);
    destory_threadpool(send_msg_pool);
}
