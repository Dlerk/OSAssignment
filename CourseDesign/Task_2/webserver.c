/* Server Code */
/* webserver.c */
/* The following main code is from https://github.com/ankushagarwal/nweb, but it is modified
 * slightly */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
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

#define SEM_NAME "sem_1st"
#define SHM_NAME "mmap_1st"

#ifndef SIGCLD
#    define SIGCLD SIGCHLD
#endif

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
                  
/* Semaphores */

sem_t* psem;
void* memPtr;

/* Functions */

/* init semaphores */
void init_semaphores()
{
    if ((psem = sem_open(SEM_NAME, O_CREAT, 0666, 1)) == SEM_FAILED) {
        perror("create semaphore error");
        exit(1);
    }
    int shm_fd;
    // 创建共享内存对象
    if ((shm_fd = shm_open(SHM_NAME, O_RDWR | O_CREAT, 0666)) < 0) {
        perror("create shared memory object error");
        exit(1);
    }
    /* 配置共享内存段大小*/
    ftruncate(shm_fd, sizeof(int));
    // 将共享内存对象映射到进程
    memPtr = mmap(NULL, sizeof(int), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (memPtr == MAP_FAILED) {
        perror("create mmap error");
        exit(1);
    }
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

void web(int fd, int hit)
{
    log_console(INFO, "A link client has been created.");

    // duration statistics
    struct timeval start_time, end_time;
    gettimeofday(&start_time, NULL);

    int j, file_fd, buflen;
    long i, ret, len;
    char* fstr;
    static char buffer[BUFSIZE + 1]; /* Set a static buffer */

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

    /* Continuously read the file content and send it to the client through the socket channel */
    while ((ret = read(file_fd, buffer, BUFSIZE)) > 0) {
        (void)write(fd, buffer, ret);
    }
    sleep(1); /* The purpose of sleep is to prevent the socket channel from closing before the
                 message is sent */
    close(fd);

    // duration statistics calculate
    gettimeofday(&end_time, NULL);
    long long execution_time =
        (end_time.tv_sec - start_time.tv_sec) * 1000000 + (end_time.tv_usec - start_time.tv_usec);

    sem_wait(psem);
    printf("\t\tChild count value: %lldmm\n", execution_time);
    (*(long long*)memPtr) += execution_time;
    sem_post(psem);
}

int main(int argc, char** argv)
{
    int i, port, listenfd, socketfd, hit;
    socklen_t length;
    static struct sockaddr_in cli_addr;  /* static = initialized to zeros */
    static struct sockaddr_in serv_addr; /* static = initialized to zeros */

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
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port = htons(port);
    if (bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0)
        logger(ERROR, "system call", "bind", 0);
    if (listen(listenfd, 64) < 0) logger(ERROR, "system call", "listen", 0);

    /* init semaphores */
    long long time_count = 0;
    *(long long*)memPtr = time_count;

    /* fork child to process the client */
    for (hit = 1;; hit++) {
        length = sizeof(cli_addr);
        if ((socketfd = accept(listenfd, (struct sockaddr*)&cli_addr, &length)) < 0)
            logger(ERROR, "system call", "accept", 0);

        printf("hit:%d\n", hit);
        pid_t pid = fork();
        // process that link in child
        if (pid == 0)   // child process
        {
            web(socketfd, hit); /* never returns */
            printf("\tMain count value: %lldmm\n", (*(long long*)memPtr));
        }
    }
}
