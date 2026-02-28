#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define MEM_POOL_ALIGNMENT 16
#define MEM_POOL_MAX_ALLOC 4095
#define mem_align_ptr(p, a) (__u_char*)(((uintptr_t)(p) + ((uintptr_t)a - 1)) & ~((uintptr_t)a - 1))

typedef struct mem_pool_large_t
{
    struct mem_pool_large_t* next;
    void* alloc;
} mem_pool_large_t;

typedef struct mem_pool_data_t
{
    __u_char* last;
    __u_char* end;
    struct mem_pool_data_t* next;
    __u_int failed;
} mem_pool_data_t;

typedef struct mem_pool_t
{
    /* data */
    mem_pool_data_t data;
    size_t max;
    struct mem_pool_data_t* current;
    mem_pool_large_t* large;
    pthread_mutex_t pool_mux;
} mem_pool_t;

/*########## functions ##########*/

/**
 * @brief Create a memory pool
 * @param size the size of first data
 * @return the pointer of created memory pool
 */
mem_pool_t* creat_pool(size_t size);

/**
 * @brief Destory the memory pool
 * @param pool the memory pool
 */
void destory_pool(mem_pool_t* pool);

/**
 * @brief Allocate memory for target size from memory pool
 * @param pool the memory pool
 * @param size the size of memory needed
 * @return the first address of allocated memory
 */
void* pool_palloc(mem_pool_t* pool, size_t size);

/**
 * @brief Allocate small memory
 * @param pool the memory pool
 * @param size the size of memory needed
 * @return the first address of allocated memory
 */
static void* mem_palloc_block(mem_pool_t* pool, size_t size);

/**
 * @brief Allocate large memory
 * @param pool the memory pool
 * @param size the size of memory needed
 * @return the first address of allocated memory
 */
static void* mem_palloc_large(mem_pool_t* pool, size_t size);

/**
 * @brief allocate target size memory and align by target alignment
 * @param alignment the alignment
 * @param size the size of memory needed
 * @return the first address of allocated memory
 */
void* mem_memalign(size_t alignment, size_t size);

/**
 * @brief allocate target size memory
 * @param size the size of memory needed
 * @return the first address of allocated memory
 */
void* mem_alloc(size_t size);

/*########## Implement ##########*/
void* mem_memalign(size_t alignment, size_t size)
{
    void* p;
    p = memalign(alignment, size);
    if (p == NULL)
    {
        return NULL;
    }
    return p;
}

void* mem_alloc(size_t size)
{
    void* p;
    p = malloc(size);
    if (p == NULL)
    {
        return NULL;
    }
    return p;
}

mem_pool_t* creat_pool(size_t size)
{
    mem_pool_t* p = mem_memalign(MEM_POOL_ALIGNMENT, size);
    if (p == NULL)
    {
        return NULL;
    }
    p->data.last = (__u_char*)p + sizeof(struct mem_pool_t);   // 设置可分配内存的起始处
    p->data.end = (__u_char*)p + size;                         // 设置可分配内存的终止处
    p->data.next = NULL;
    p->data.failed = 0;   // 内存分配失败次数
    size = size - sizeof(struct mem_pool_t);   // 设置小块内存可分配的最大值（小于 4095）
    p->max = (size < MEM_POOL_MAX_ALLOC) ? size : MEM_POOL_MAX_ALLOC;
    p->current = p;   // 设置起始分配内存池
    p->large = NULL;
    pthread_mutex_init(&p->pool_mux, NULL);
    return p;
}

void destory_pool(mem_pool_t* pool)
{
    mem_pool_t *p, *q;
    mem_pool_large_t* l;
    pthread_mutex_destroy(&pool->pool_mux);
    //释放大块内存
    for (l = pool->large; l; l = l->next)
    {
        if (l->alloc)
        {
            free(l->alloc);
        }
    }
    //释放小块内存
    for (p = pool, q = pool->data.next; /* void */; p = q, q = q->data.next)
    {
        free(p);
        if (q == NULL)
        {
            break;
        }
    }
}

static void* mem_palloc_block(mem_pool_t* pool, size_t size)
{
    __u_char* m;
    size_t psize;
    mem_pool_t *p, *current;
    mem_pool_data_t* new;

    psize = (size_t)(pool->data.end - (__u_char*)pool);
    m = mem_memalign(MEM_POOL_ALIGNMENT, psize);
    if (m == NULL)
    {
        return NULL;
    }
    new = (mem_pool_data_t*)m;
    new->end = m + psize;
    new->next = NULL;
    new->failed = 0;
    m += sizeof(struct mem_pool_data_t);
    m = mem_align_ptr(m, MEM_POOL_ALIGNMENT);
    new->last = m + size;

    current = pool->current;
    for (p = current; p->data.next; p = p->data.next)
    {
        if (p->data.failed++ > 4)
        {
            current = p->data.next;
        }
    }
    p->data.next = new;
    pool->current = current ? current : new;
    return m;
}

static void* mem_palloc_large(mem_pool_t* pool, size_t size)
{
    void* p;
    __uint32_t n;
    mem_pool_large_t* large;
    p = mem_alloc(size);
    if (p == NULL)
    {
        return NULL;
    }
    n = 0;
    for (large = pool->large; large; large = large->next)
    {
        if (large->alloc == NULL)
        {
            large->alloc = p;
            return p;
        }

        if (n++ > 3)
        {
            break;
        }
    }
    large = pool_palloc(pool, sizeof(struct mem_pool_large_t));
    if (large == NULL)
    {
        free(p);
        return NULL;
    }
    large->alloc = p;
    large->next = pool->large;
    pool->large = large;
    return p;
}

void* pool_palloc(mem_pool_t* pool, size_t size)
{
    pthread_mutex_lock(&pool->pool_mux);
    __u_char* m;
    mem_pool_t* p;
    // allocate small memory
    if (size <= pool->max)
    {
        p = pool->current;
        do {
            m = mem_align_ptr(p->data.last, MEM_POOL_ALIGNMENT);   // 对齐内存指针，加快存取速度
            if ((size_t)(p->data.end - m) >= size)
            {
                p->data.last = m + size;
                // m为分配得到的内存空间的首地址
                pthread_mutex_unlock(&pool->pool_mux);
                return m;
            }
            p = p->data.next;
        } while (p);
        pthread_mutex_unlock(&pool->pool_mux);
        return mem_palloc_block(pool, size);
    }
    pthread_mutex_unlock(&pool->pool_mux);
    return mem_palloc_large(pool, size);
}