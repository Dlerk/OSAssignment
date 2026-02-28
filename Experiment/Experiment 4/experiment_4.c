#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct cache_a_t
{
    int* table;   /* the cache table */
    int top;      /* last item */
    int size;     /* the current size */
    int capacity; /* the capacity */
} cache_a_t;

typedef struct cache_c_t
{
    int* table;   /* the cache table */
    int* ref;     /* the reference bit of table */
    int clock;    /* clock */
    int size;     /* the current size */
    int capacity; /* the capacity */
} cache_c_t;

typedef struct table_entry_t
{
    int key;
    struct table_entry_t* next;
} table_entry_t;

typedef struct cache_l_t
{
    table_entry_t* head; /* the head of table */
    table_entry_t* rare; /* the rare of table */
    int size;            /* the current size */
    int capacity;        /* the capacity */
} cache_l_t;

void __LRU(int rf[], int rf_len, int cache_size)
{
    // init cache
    cache_l_t* cache = (cache_l_t*)malloc(sizeof(cache_l_t));
    cache->size = 0;
    cache->capacity = cache_size;
    cache->head = NULL;
    cache->rare = NULL;

    int miss = 0;
    int hit = 0;
    for (int i = 0; i < rf_len; i++)
    {
        // read cache
        int tar = rf[i];
        int incahce = 0;

        table_entry_t* p = cache->head;
        table_entry_t* q = NULL;
        while (p)
        {
            if (p->key == tar)
            {
                incahce = 1;
                // p not head, set p to rare
                if (q != NULL)
                {
                    q->next = p->next;
                    p->next = NULL;

                    cache->rare->next = p;
                    cache->rare = cache->rare->next;
                }
                else   // p is head
                {
                    if (p->next != NULL)
                    {
                        cache->head = p->next;
                        p->next = NULL;

                        cache->rare->next = p;
                        cache->rare = cache->rare->next;
                    }
                }
                printf("$[INFO]: Hit:\n");
                table_entry_t* p = cache->head;
                for (int i = 0; i < cache->capacity; i++)
                {
                    if (p == NULL)
                    {
                        printf("N ");
                        continue;
                    }

                    printf("%d ", p->key);
                    p = p->next;
                }
                printf("\n");

                break;
            }
            q = p;
            p = p->next;
        }

        if (incahce)   // hit
        {
            hit++;
        }
        else   // miss
        {
            miss++;
            printf("$[INFO]: Replace occurs.The new cache:\n");
            // replace
            if (cache->size == cache->capacity)   // cache full
            {
                table_entry_t* newet = (table_entry_t*)malloc(sizeof(table_entry_t));
                newet->key = tar;
                newet->next = NULL;

                table_entry_t* t = cache->head;
                cache->head = cache->head->next;
                free(t);
                cache->rare->next = newet;
                cache->rare = cache->rare->next;
            }
            else   // cache not full
            {
                table_entry_t* newet = (table_entry_t*)malloc(sizeof(table_entry_t));
                newet->key = tar;
                newet->next = NULL;
                if (cache->head == NULL)
                {
                    cache->head = newet;
                    cache->rare = newet;
                }
                else
                {
                    cache->rare->next = newet;
                    cache->rare = cache->rare->next;
                }
                cache->size++;
            }

            table_entry_t* p = cache->head;
            for (int i = 0; i < cache->capacity; i++)
            {
                if (p == NULL)
                {
                    printf("N ");
                    continue;
                }

                printf("%d ", p->key);
                p = p->next;
            }
            printf("\n");
        }
    }

    // show cache
    printf("$[INFO]: The final cache:\n");
    table_entry_t* p = cache->head;
    for (int i = 0; i < cache->capacity; i++)
    {
        if (p == NULL)
        {
            printf("N ");
            continue;
        }

        printf("%d ", p->key);
        p = p->next;
    }
    printf("\n");

    printf("# The miss rate is %.3f, hit rate is %.3f.\n",
           miss * 1.000 / rf_len,
           hit * 1.000 / rf_len);
}

void __OPT(int rf[], int rf_len, int cache_size)
{
    // init cache
    cache_a_t* cache = (cache_a_t*)malloc(sizeof(cache_a_t));
    cache->size = 0;
    cache->capacity = cache_size;
    cache->top = 0;
    cache->table = (int*)malloc(cache_size * sizeof(int));
    memset(cache->table, -1, cache->capacity * sizeof(int));

    int miss = 0;
    int hit = 0;
    for (int i = 0; i < rf_len; i++)
    {
        // read cache
        int tar = rf[i];
        int incahce = 0;
        for (int j = 0; j < cache->size; j++)
        {
            if (cache->table[j] == tar)
            {
                incahce = 1;
                break;
            }
        }

        if (incahce)   // hit
        {
            hit++;
        }
        else   // miss
        {
            miss++;
            // replace
            printf("$[INFO]: Replace occurs.The new cache:\n");
            if (cache->size == cache->capacity)   // cache full
            {
                int rp = 0;
                int max = 0;
                // find the max not occur entry
                for (int j = 0; j < cache->size; j++)
                {
                    int cnt = 0;
                    for (int k = i + 1; k < rf_len; k++)
                    {
                        if (cache->table[j] == rf[k])
                        {
                            cnt = k - i;
                        }
                    }

                    if (cnt == 0)   // not occur after, replace it
                    {
                        rp = j;
                        break;
                    }
                    else   //  have occur
                    {
                        // replace pointer that entry
                        if (cnt > max)
                        {
                            max = cnt;
                            rp = j;
                        }
                    }
                }

                // replace that entry
                cache->table[rp] = tar;
            }
            else
            {
                cache->table[cache->size++] = tar;
            }

            for (int i = 0; i < cache->capacity; i++)
            {
                printf("%d ", cache->table[i]);
            }
            printf("\n");
        }
    }

    // show cache
    printf("$[INFO]: The final cache:\n");
    for (int i = 0; i < cache->capacity; i++)
    {
        printf("%d ", cache->table[i]);
    }
    printf("\n");

    printf("# The miss rate is %.3f, hit rate is %.3f.\n",
           miss * 1.000 / rf_len,
           hit * 1.000 / rf_len);
}

void __FIFO(int rf[], int rf_len, int cache_size)
{
    // init cache
    cache_a_t* cache = (cache_a_t*)malloc(sizeof(cache_a_t));
    cache->size = 0;
    cache->capacity = cache_size;
    cache->top = 0;
    cache->table = (int*)malloc(cache_size * sizeof(int));
    memset(cache->table, -1, cache->capacity * sizeof(int));

    int miss = 0;
    int hit = 0;
    for (int i = 0; i < rf_len; i++)
    {
        // read cache
        int tar = rf[i];
        int incahce = 0;
        for (int j = 0; j < cache->size; j++)
        {
            if (cache->table[j] == tar)
            {
                incahce = 1;
                break;
            }
        }

        if (incahce)   // hit
        {
            hit++;
        }
        else   // miss
        {
            miss++;
            // replace
            printf("$[INFO]: Replace occurs.The new cache:\n");
            if (cache->size == cache->capacity)   // cache full
            {
                cache->table[cache->top] = tar;
                // update first pointer
                cache->top = (cache->top + 1) % cache->capacity;
            }
            else
            {
                cache->table[cache->size++] = tar;
            }

            for (int i = 0; i < cache->capacity; i++)
            {
                printf("%d ", cache->table[i]);
            }
            printf("\n");
        }
    }

    // show cache
    printf("$[INFO]: The final cache:\n");
    for (int i = 0; i < cache->capacity; i++)
    {
        printf("%d ", cache->table[i]);
    }
    printf("\n");

    printf("# The miss rate is %.3f, hit rate is %.3f.\n",
           miss * 1.000 / rf_len,
           hit * 1.000 / rf_len);
}

void __CLOCK(int rf[], int rf_len, int cache_size)
{
    // init cache
    cache_c_t* cache = (cache_c_t*)malloc(sizeof(cache_c_t));
    cache->size = 0;
    cache->capacity = cache_size;
    cache->clock = 0;
    cache->table = (int*)malloc(cache_size * sizeof(int));
    cache->ref = (int*)malloc(cache_size * sizeof(int));
    memset(cache->table, -1, cache->capacity * sizeof(int));
    memset(cache->ref, 1, cache->capacity * sizeof(int));

    int miss = 0;
    int hit = 0;
    for (int i = 0; i < rf_len; i++)
    {
        // read cache
        int tar = rf[i];
        int incahce = 0;
        for (int j = 0; j < cache->size; j++)
        {
            if (cache->table[j] == tar)
            {
                incahce = 1;
                cache->ref[j] = 1;
                break;
            }
        }

        if (incahce)   // hit
        {
            hit++;
        }
        else   // miss
        {
            miss++;
            // replace
            printf("$[INFO]: Replace occurs.The new cache:\n");
            if (cache->size == cache->capacity)   // cache full
            {
                cache->table[cache->clock] = tar;
                cache->ref[cache->clock] = 1;
                int c_flag = 1;
                while (c_flag)
                {
                    cache->clock = (cache->clock + 1) % cache->capacity;
                    if (cache->ref[cache->clock] == 0)
                    {
                        c_flag = 0;
                    }
                    else
                    {
                        cache->ref[cache->clock] = 0;
                    }
                }
            }
            else
            {
                cache->table[cache->size++] = tar;
            }

            for (int i = 0; i < cache->capacity; i++)
            {
                printf("%d ", cache->table[i]);
            }
            printf("\n");
        }
    }

    // show cache
    printf("$[INFO]: The final cache:\n");
    for (int i = 0; i < cache->capacity; i++)
    {
        printf("%d ", cache->table[i]);
    }
    printf("\n");

    printf("# The miss rate is %.3f, hit rate is %.3f.\n",
           miss * 1.000 / rf_len,
           hit * 1.000 / rf_len);
}

int main()
{
    int n, m;
    printf("Input the number of page frame: ");
    scanf("%d", &n);
    printf("Input the length of page reference: ");
    scanf("%d", &m);

    printf("The reference queue:\n");
    int rf[m];
    srand(time(NULL));
    for (int i = 0; i < m; i++)
    {
        rf[i] = rand() % 10;
        printf("%d ", rf[i]);
    }
    printf("\n");

    __FIFO(rf, m, n);
    __OPT(rf, m, n);
    __LRU(rf, m, n);
    __CLOCK(rf, m, n);

    return 0;
}