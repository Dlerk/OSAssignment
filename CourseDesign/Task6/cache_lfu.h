#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct table_item
{
    char* key;       // 文件名作为识别码
    void* address;   // 首地址
    int hit_fre;    // 访问频率
} table_item;

typedef struct table
{
    table_item** heap;           // 最小堆
    int length;                  // 表长
    pthread_mutex_t table_mux;   // 表级互斥量
    pthread_mutex_t heap_mux;    // 堆互斥量
} table;

typedef struct cache
{
    table* table;     // 页表
    int cache_size;   // 缓存大小
    pthread_mutex_t cache_mux;   // 缓存级互斥量
} cache;

/**
 * @brief get the content of target file
 * @param file_name the name of target file
 * @return the content of target file
 */
char* get_content(char* file_name)
{
    char* cont = (char*)malloc(strlen(file_name) + 1);
    strcpy(cont, file_name);
    strcat(cont, "#cont");
    return cont;
}

/**
 * @brief swap address of table_item pointer
 * @param a first item
 * @param b second item
 */
void swap(table_item** a, table_item** b)
{
    table_item* temp = *a;
    *a = *b;
    *b = temp;
}

/**
 * @brief get the index of parent of i
 * @param i index of node
 */
int parent(int i)
{
    return (i - 1) / 2;
}

/**
 * @brief get the index of left child of i
 * @param i index of node
 */
int leftChild(int i)
{
    return 2 * i + 1;
}

/**
 * @brief get the index of right child of i
 * @param i index of node
 */
int rightChild(int i)
{
    return 2 * i + 2;
}

/**
 * @brief move down, maintain heap properties
 * @param table the table of min-heap
 * @param index the index of node to check move down
 */
void heapifyDown(table* table, int index)
{
    int left = leftChild(index);
    int right = rightChild(index);
    int smallest = index;

    if (left < table->length && table->heap[left]->hit_fre < table->heap[smallest]->hit_fre)
    {
        smallest = left;
    }

    if (right < table->length && table->heap[right]->hit_fre < table->heap[smallest]->hit_fre)
    {
        smallest = right;
    }

    if (smallest != index)
    {
        swap(&table->heap[index], &table->heap[smallest]);
        heapifyDown(table, smallest);
    }
}

/**
 * @brief move up, maintain heap properties
 * @param table the table of min-heap
 * @param index the index of node to check move up
 */
void heapifyUp(table* table, int index)
{
    while (index > 0 && (table->heap[parent(index)]->hit_fre > table->heap[index]->hit_fre))
    {
        swap(&table->heap[parent(index)], &table->heap[index]);
        index = parent(index);
    }
}

/**
 * @brief insert a item into heap
 * @param table the table of min-hea
 * @param item the insert item
 */
void insert(cache* cache, table_item* item)
{
    pthread_mutex_lock(&cache->table->heap_mux);
    cache->table->heap[cache->table->length] = item;
    cache->table->length++;
    int i = cache->table->length - 1;
    heapifyUp(cache->table, i);
    pthread_mutex_unlock(&cache->table->heap_mux);
}

/**
 * @brief extract the least frequently use item from min-heap's top
 * @param table the table of min-hea
 * @return the top item of min-heap
 */
table_item* extractMin(table* table)
{
    pthread_mutex_lock(&table->heap_mux);
    if (table->length == 0)
    {
        pthread_mutex_unlock(&table->heap_mux);
        return NULL;   // 表示堆为空
    }

    table_item* min = table->heap[0];
    table->heap[0] = table->heap[table->length - 1];
    table->heap[table->length - 1] = NULL;
    table->length--;
    heapifyDown(table, 0);
    pthread_mutex_unlock(&table->heap_mux);
    return min;
}

/**
 * @brief show the cache
 * @param cache the cache
 */
void show_cache(struct cache* cache)
{
    pthread_mutex_lock(&cache->table->table_mux);
    printf("==============================\n");
    printf("The length of table is : %d\n", cache->table->length);
    printf("\tnum\t|\tkey\t|\tcont\t|\thit\n");
    table_item** heap = cache->table->heap;
    for (int i = 0; i < cache->cache_size; i++)
    {
        if (heap[i] == NULL)
        {
            printf("\t%d\t|\tNULL\t|\tNULL\t|\tNULL\n", i);
        }
        else
        {
            printf("\t%d\t|\t%s\t|\t%s\t|\t%d\n",
                   i,
                   heap[i]->key,
                   (char*)heap[i]->address,
                   heap[i]->hit_fre);
        }
    }
    printf("==============================\n");
    pthread_mutex_unlock(&cache->table->table_mux);
}

/**
 * @brief init the cache with fixed cache size
 * @param cache_size the size of the cache
 * @return the pointer of new cache
 */
cache* init_cache(int cache_size)
{
    cache* cache = (struct cache*)malloc(sizeof(struct cache));
    cache->table = (struct table*)malloc(sizeof(struct table));
    cache->table->heap = (struct table_item**)malloc(cache_size * sizeof(struct table_item*));
    cache->cache_size = cache_size;
    cache->table->length = 0;
    pthread_mutex_init(&cache->table->table_mux, NULL);
    pthread_mutex_init(&cache->cache_mux, NULL);
    return cache;
}

/**
 * @brief read the cache to find target file
 * @param cache the cache
 * @param file_name the target file name
 * @return the table item of target file
 */
table_item* read_cache(cache* cache, char* file_name)
{
    /* check precondition */
    if (file_name == NULL || cache == NULL)
    {
        printf("![ERROR]: Cache or file name can't be NULL\n!");
        return NULL;
    }

    /* find target item */
    pthread_mutex_lock(&cache->table->table_mux);
    int len = cache->table->length;
    for (int i = 0; i < len; i++)
    {
        table_item* item = cache->table->heap[i];
        // hit
        if ((item != NULL) && (strcmp(item->key, file_name) == 0))
        {
            item->hit_fre++;
            heapifyDown(cache->table, i);
            pthread_mutex_unlock(&cache->table->table_mux);
            return item;
        }
    }
    pthread_mutex_unlock(&cache->table->table_mux);

    // cache miss
    printf("$[INFO]read_cache: Cache miss!Not find item %s in cache.\n", file_name);
    return NULL;
}

/**
 * @brief write target file into the cache
 * @param cache the cache
 * @param file_name the target file name
 * @param content the content of file
 * @return the table item of target file
 */
table_item* write_cache(cache* cache, char* file_name, void* content)
{
    if (cache == NULL)
    {
        printf("![ERROR]: Cache is NULL\n!");
        return NULL;
    }

    pthread_mutex_lock(&cache->table->table_mux);

    /* check cache size */
    if (cache->table->length >= cache->cache_size)
    {
        // cache full, remove the root which is the LFU
        table_item* poped = extractMin(cache->table);
        printf("![WARN]write_cache: A replace occur, %s is poped.\n", poped->key);
        free(poped);
    }

    /* create new item */
    table_item* new_item = (struct table_item*)malloc(sizeof(struct table_item));
    new_item->key = (char*)malloc(sizeof(strlen(file_name) + 1));
    strcpy(new_item->key, file_name);
    new_item->address = content;
    new_item->hit_fre = 0;

    /* write item into cache */
    insert(cache, new_item);
    pthread_mutex_unlock(&cache->table->table_mux);

    return new_item;
}

/**
 * @brief the lfu cache algorithm
 * @param cache the cache
 * @param file_name the name of target file
 * @return the item of target file in cache_size
 */
table_item* lfu(cache* cache, char* file_name)
{
    table_item* target = read_cache(cache, file_name);
    // cache miss, write the file to cache
    if (target == NULL)
    {
        printf("$[INFO]lfu: Start write the file %s to cache.\n", file_name);
        void* content = get_content(file_name);
        target = write_cache(cache, file_name, content);
    }
    return target;
}

/* int main()
{
    int size;
    printf("Input the cache size: ");
    scanf("%d", &size);

    struct cache* cache = init_cache(size);

    printf("[INFO]: Finished the cache init.\n");
    show_cache(cache);
    while (1)
    {
        printf("Input a file name: ");
        char input[100];
        scanf("%s", input);
        table_item* item = lfu(cache, input);
        printf("$[INFO]main: Successful get the file %s, the content is: %s.\n",
               item->key,
               (char*)item->address);
        show_cache(cache);
    }
    return 0;
} */