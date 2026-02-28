#ifndef _OS_THREAD_POOL_
#define _OS_THREAD_POOL_

#include <error.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <time.h>

#define THREAD_NAME_SIZE 128
#define False 0
#define True 1

#define error(msg)   \
    {                \
        printf(msg); \
    }


/*---------- Structures ----------*/

/* queue status and conditional variable*/
typedef struct staconv
{
    pthread_mutex_t mutex;
    pthread_cond_t cond; /*⽤用于阻塞和唤醒线程池中线程*/
    int status;          /*表示任务队列列状态：false 为无任务；true 为有任务*/
} staconv;

typedef struct task
{
    struct task* next;           /* 指向下⼀一任务   */
    void (*function)(void* arg); /*  函数指针      */
    void* arg;                   /*  函数参数指针  */
} task;

/*Task Queue*/
typedef struct taskqueue
{
    pthread_mutex_t mutex; /* 用于互斥读写任务队列 */
    task* front;           /* 指向队⾸首           */
    task* rear;            /* 指向队尾           */
    staconv* has_jobs;     /* 根据状态，阻塞线程  */
    int len;               /* 队列列中任务个数     */
} taskqueue;

/* Thread */
typedef struct thread
{
    int id;                  /* 线程 id            */
    pthread_t pthread;       /* 封装的 POSIX 线程     */
    struct threadpool* pool; /* 与线程池绑定        */
} thread;

/*Thread Pool*/
typedef struct threadpool
{
    thread** threads;                /* 线程指针数组              */
    volatile int num_threads;        /* 线程池中线程数量量           */
    volatile int num_working;        /* 目前正在⼯工作的线程个数      */
    pthread_mutex_t thcount_lock;    /* 线程池锁用于修改上⾯面两个变量 */
    pthread_cond_t threads_all_idle; /* 用于销毁线程的条件变量      */
    taskqueue* queue;                 /* 任务队列                  */
    volatile int is_alive;          /* 表示线程池是否还存活        */

    long long tot_active_time;  //  线程总活跃时间
    long long tot_block_time;   // 线程总阻塞时间
    long long tot_working;   // 线程总活跃数
    int max_working;    // 最大活跃线程数
    int min_working;    // 最小活跃线程数
} threadpool;

/*---------- Functions ----------*/


taskqueue* init_taskqueue()
{
    // 初始化queue
   taskqueue*  queue = (taskqueue*)malloc(sizeof(struct taskqueue));

    queue->len = 0;
    queue->front = NULL;
    queue->rear = NULL;

    // 初始化has_jobs
    queue->has_jobs = (staconv*)malloc(sizeof(struct staconv));
    queue->has_jobs->status = False;

    pthread_mutex_init(&queue->has_jobs->mutex, NULL);
    pthread_cond_init(&queue->has_jobs->cond, NULL);

    pthread_mutex_init(&queue->mutex, NULL);
    return queue;
}

void push_taskqueue(taskqueue* queue, task* task)
{
    // 将新任务加入任务队列队尾
    pthread_mutex_lock(&queue->mutex);
    if (queue->len == 0)   // 任务队列为空，队首队尾均设为task
    {
        queue->rear = task;
        queue->front = queue->rear;
    }
    else   // 任务队列不为空，将task后缀到队尾
    {
        queue->rear->next = task;
        queue->rear = queue->rear->next;
    }
    queue->len++;
    pthread_mutex_unlock(&queue->mutex);

    // 向任务队列提交任务
    pthread_mutex_lock(&queue->has_jobs->mutex);
    queue->has_jobs->status = True;
    pthread_mutex_unlock(&queue->has_jobs->mutex);

    // 发布任务
    pthread_cond_signal(&queue->has_jobs->cond);
}

task* take_taskqueue(taskqueue* queue)
{
    // 判断队列是否为空
    pthread_mutex_lock(&queue->mutex);
    if (queue->len == 0) {
        error("![ERROR] take_taskqueue() : taskqueue is empty!\n");
        pthread_mutex_unlock(&queue->mutex);
        return NULL;
    }

    // 取队首任务
    task* curtask = queue->front;
    // 更新队列
    queue->front = queue->front->next;
    queue->len--;
    // 队列为空则更新状态
    if(queue->len == 0){
        queue->has_jobs->status = False;
    }
    pthread_mutex_unlock(&queue->mutex);

    return curtask;
}

void destory_taskqueue(taskqueue* queue)
{
    // 任务队列销毁时，所有任务应均执行完毕，任务队列为空
    // 检查是否正确调用
    pthread_mutex_lock(&queue->mutex);
    if (queue->len != 0) {
        error("![ERROR] destory_taskqueue() : taskqueue not empty!\n");
        return;
    }
    pthread_mutex_unlock(&queue->mutex);

    // 销毁任务队列
    pthread_mutex_destroy(&queue->has_jobs->mutex);
    pthread_cond_destroy(&queue->has_jobs->cond);
    free(queue->has_jobs);

    pthread_mutex_destroy(&queue->mutex);
    free(queue);
}

/*线程运行的逻辑函数*/
void* thread_do(void* arg)
{
    // 还原pthread
    struct thread* pthread = (struct thread*)arg;

    // 计时变量
    struct timeval start_time, end_time;
    
    // 设置线程名字
    char thread_name[THREAD_NAME_SIZE] = {0};
    sprintf(thread_name, "thread-pool-%d", pthread->id);
    prctl(PR_SET_NAME, thread_name);

    // 获取线程池
    threadpool* pool = pthread->pool;

    // 线程池初始化时，计数已创建的线程
    pthread_mutex_lock(&pool->thcount_lock);
    pool->num_threads++;
    pthread_mutex_unlock(&pool->thcount_lock);

    // 线程运行
    while (pool->is_alive) {
        // 任务队列中无任务则堵塞
        gettimeofday(&start_time, NULL);
        pthread_mutex_lock(&pool->queue->has_jobs->mutex);
        while (pool->queue->has_jobs->status == False) {
            pthread_cond_wait(&pool->queue->has_jobs->cond, &pool->queue->has_jobs->mutex);
        }
        pthread_mutex_unlock(&pool->queue->has_jobs->mutex);
        gettimeofday(&end_time, NULL);

        pthread_mutex_lock(&pool->thcount_lock);
        pool->tot_block_time += (end_time.tv_sec - start_time.tv_sec) * 1000 +
             (end_time.tv_usec - start_time.tv_usec) / 1000;
        pthread_mutex_unlock(&pool->thcount_lock);

        // 线程执行工作
        if (pool->is_alive) {
            gettimeofday(&start_time, NULL);

            // 从任务队列队首提取任务并执行
            void (*func)(void*);
            void* arg;
            task* curtask = take_taskqueue(pool->queue);
            if (curtask != NULL) {
                // 工作线程计数增加
                pthread_mutex_lock(&pool->thcount_lock);
                pool->num_working++;
                //  更新最大活跃线程数
                if(pool->num_working > pool->max_working){
                    pool->max_working = pool->num_working;
                }
                pthread_mutex_unlock(&pool->thcount_lock);


                func = curtask->function;
                arg = curtask->arg;
                // 执行任务;
                func(arg);
                // 释放任务;
                free(curtask);
                // 任务执行完毕
                gettimeofday(&end_time, NULL);
                pthread_mutex_lock(&pool->thcount_lock);
                //  更新最小活跃线程数
                if(pool->num_working < pool->min_working){
                    pool->min_working = pool->num_working;
                }
                pool->num_working--;
                pool->tot_working++;
                pool->tot_active_time += (end_time.tv_sec - start_time.tv_sec) * 1000000 +
                    (end_time.tv_usec - start_time.tv_usec);
                pthread_mutex_unlock(&pool->thcount_lock);
            }
        }
    }

    // 线程退出
    pthread_mutex_lock(&pool->thcount_lock);
    pool->num_threads--;
    pthread_mutex_unlock(&pool->thcount_lock);
    // 通知线程销毁
    pthread_cond_signal(&pool->threads_all_idle);
}

/*创建线程*/
int create_thread(struct threadpool* pool, struct thread* pthread, int id)
{
    // 为thread分配内存
    pthread = (struct thread*)malloc(sizeof(struct thread));
    if (pthread == NULL) {
        error("![ERROR] creat_thread(): Could not allocate memory for thread\n");
        return -1;
    }


    // 设置thread属性
    pthread->pool = pool;
    pthread->id = id;
    // 创建线程
    pthread_detach(pthread->pthread);
    pthread_create(&pthread->pthread, NULL, thread_do, pthread);

    return 0;
}

/*线程池初始化函数*/
struct threadpool* init_thead_pool(int num_threads)
{
    // 创建线程池空间
    threadpool* pool;
    pool = (threadpool*)malloc(sizeof(struct threadpool));

    // 初始化线程池线程属性
    pool->num_threads = 0;
    pool->num_working = 0;
    pool->is_alive = True;

    pool->tot_active_time = 0;
    pool->tot_block_time = 0;
    pool->tot_working = 0;
    pool->max_working = 0;
    pool->min_working = num_threads;

    // 初始化互斥量和条件变量
    pthread_mutex_init(&pool->thcount_lock, NULL);
    pthread_cond_init(&pool->threads_all_idle, NULL);

    // 初始化任务队列
    pool->queue = init_taskqueue();

    // 初始化线程数组
    pool->threads = (struct thread**)malloc(num_threads * sizeof(struct thread*));

    // 创建线程
    for (int i = 0; i < num_threads; i++) {
        create_thread(pool, pool->threads[i], i);
    }

    // 等待线程创建完毕
    while (pool->num_threads < num_threads) {
        // 阻塞
    }

    printf("*[INFO]: All %d threads is created.\n", pool->num_threads);

    return pool;
}

/*向线程池中添加任务*/
void add_task_to_threadpool(threadpool* pool, task* curtask)
{
    // 将任务加入任务队列
    push_taskqueue(pool->queue, curtask);
}

/*等待当前任务全部运行完*/
void wait_threadpool(threadpool* pool)
{
    pthread_mutex_lock(&pool->thcount_lock);
    while (pool->queue->len || pool->num_working) {
        pthread_cond_wait(&pool->threads_all_idle, &pool->thcount_lock);
    }
    pthread_mutex_unlock(&pool->thcount_lock);
}

/*销毁线程池*/
void destory_threadpool(threadpool* pool)
{
    // 等待任务队列中所有任务执行完毕
    pool->is_alive = False;
    wait_threadpool(pool);

    // 销毁线程数组
    free(pool->threads);
    // 销毁任务队列
    destory_taskqueue(pool->queue);
    // 销毁互斥量和条件变量
    pthread_mutex_destroy(&pool->thcount_lock);
    pthread_cond_destroy(&pool->threads_all_idle);
    // 释放线程池
    free(pool);
}

/*获得当前线程池中正在运行线程的数量*/
int get_num_of_threadworking(threadpool* pool)
{
    return pool->num_working;
}



#endif