#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define RADIUS 1

pthread_mutex_t mux = PTHREAD_MUTEX_INITIALIZER;

int valid_point = 0;
int total = 0;
int cnt = 0;
int thread_cnt = 0;

double __random()
{
    return (double)rand() / RAND_MAX;
}

void* run(void* args)
{
    thread_cnt++;
    // init
    double x, y;
    srand(time(NULL));

    // get the random point
    while (1) {
        /* critical section */
        // get mutex
        pthread_mutex_lock(&mux);
        if (cnt >= total) {
            break;
        }

        // get random
        x = __random();
        y = __random();

        // check vaild
        double len2 = x * x + y * y;
        if (len2 <= RADIUS * RADIUS) {
            valid_point++;
        }

        // unlock
        cnt++;
        pthread_mutex_unlock(&mux);
    }
    return (void*)0;
}

int main()
{
    clock_t start_time, end_time;

    printf("Input the total point number: ");
    scanf("%d", &total);
    // set thread detach
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

    start_time = clock();
    // create thread until end
    for (int i = 1;; i++) {
        pthread_t sthread;
        pthread_create(&sthread, &attr, &run, NULL);

        if (cnt >= total) {
            break;
        }
    }
    // calculate pi
    double pi = (double)valid_point / (double)total * 4;
    end_time = clock();

    printf("The program has created %d threads.\n", thread_cnt);
    printf("The vaild points num is: %d\n", valid_point);
    printf("The estimated value of PI is: %f\n", pi);
    printf("Using time is: %.4fms\n", (double)(end_time - start_time) / CLOCKS_PER_SEC * 1000);

    pthread_mutex_destroy(&mux);
    return 0;
}