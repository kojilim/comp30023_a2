// cache.c
// Implements a simple LRU cache for HTTP request/response pairs
// Each entry stores the raw request bytes as the key, and the response bytes as the value.

#include "cache.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

// Maximum number of cache entries and response size cutoff (100 KiB)
#define CACHE_SIZE 10
#define CACHE_RESP_SIZE (100 * 1024)

// Doubly-linked list node for each cache entry
typedef struct CacheEntry
{
    uint8_t *req;                   // pointer to request bytes
    size_t req_len;                 // length of request in bytes
    uint8_t *resp;                  // pointer to response bytes
    size_t resp_len;                // length of response in bytes
    char *host;                     // original Host header string
    char *uri;                      // requested URI string
    time_t added;                   // timestamp when entry was inserted
    int max_age;                    // TTL from Cache-Control, -1 if not set
    struct CacheEntry *prev, *next; // LRU list pointers
} CacheEntry;

// Head = most recent; tail = least recent
static CacheEntry *head = NULL;
static CacheEntry *tail = NULL;
static int cache_count = 0;

/**
 * cache_init - clear and reset the cache
 * Frees all existing entries.
 */
void cache_init(void)
{
    CacheEntry *e = head;
    while (e)
    {
        CacheEntry *n = e->next;
        free(e->req);
        free(e->resp);
        free(e->host);
        free(e->uri);
        free(e);
        e = n;
    }
    head = tail = NULL;
    cache_count = 0;
}

/**
 * cache_cleanup - alias for cache_init
 */
void cache_cleanup(void)
{
    cache_init();
}

/**
 * move_to_head - mark an existing entry as most recently used
 */
static void move_to_head(CacheEntry *e)
{
    if (e == head)
        return; // already at head

    // unlink from current position
    if (e->prev)
        e->prev->next = e->next;
    if (e->next)
        e->next->prev = e->prev;
    if (tail == e)
        tail = e->prev;

    // insert at head
    e->prev = NULL;
    e->next = head;
    if (head)
        head->prev = e;
    head = e;
    if (!tail)
        tail = e;
}

/**
 * cache_lookup - search for a cached response matching 'req'
 * Removes stale entries when found. Returns 1 on fresh hit, 0 on miss/stale.
 */
int cache_lookup(const uint8_t *req, size_t req_len,
                 uint8_t **resp, size_t *resp_len,
                 const char *host, const char *uri)
{
    time_t now = time(NULL);
    CacheEntry *e = head;
    
    while (e)
    {
        CacheEntry *next = e->next; // Save next before potential deletion
        
        // Compare request bytes for exact match
        if (e->req_len == req_len && memcmp(e->req, req, req_len) == 0)
        {
            // Check if entry is stale
            if (e->max_age >= 0 && now - e->added >= e->max_age)
            {
                printf("Stale entry for %s %s\n", e->host, e->uri);
                fflush(stdout);
                if (e->prev)
                    e->prev->next = e->next;
                if (e->next)
                    e->next->prev = e->prev;
                if (head == e)
                    head = e->next;
                if (tail == e)
                    tail = e->prev;
                cache_count--;
                
                // Free the entry
                free(e->req);
                free(e->resp);
                free(e->host);
                free(e->uri);
                free(e);
                
                return 0; // Treat as cache miss
            }
            
            move_to_head(e);
            *resp_len = e->resp_len;
            *resp = malloc(e->resp_len);
            memcpy(*resp, e->resp, e->resp_len);
            printf("Serving %s %s from cache\n", host, uri);
            fflush(stdout);
            return 1;
        }
        e = next;
    }
    return 0;
}

/**
 * cache_insert - add a new response entry into the cache
 * Evicts LRU entry if cache is full.
 */
void cache_insert(const uint8_t *req, size_t req_len,
                  const uint8_t *resp, size_t resp_len,
                  const char *host, const char *uri,
                  int max_age)
{
    // Do not cache overly large requests or responses
    if (req_len >= 2000 || resp_len > CACHE_RESP_SIZE)
        return;

    // Evict LRU if cache at capacity
    if (cache_count >= CACHE_SIZE)
    {
        cache_evict_lru();
    }

    // Allocate and populate new entry
    CacheEntry *e = calloc(1, sizeof(CacheEntry));
    e->req_len = req_len;
    e->req = malloc(req_len);
    memcpy(e->req, req, req_len);
    e->resp_len = resp_len;
    e->resp = malloc(resp_len);
    memcpy(e->resp, resp, resp_len);
    e->host = strdup(host);
    e->uri = strdup(uri);
    e->added = time(NULL);
    e->max_age = max_age;

    // Insert at head of list
    e->next = head;
    if (head)
        head->prev = e;
    head = e;
    if (!tail)
        tail = e;
    cache_count++;
}

/**
 * cache_is_full - return non-zero when cache has no free slots
 */
int cache_is_full(void)
{
    return cache_count >= CACHE_SIZE;
}

/**
 * cache_lru_host/uri - inspect which entry is poised for eviction
 */
const char *cache_lru_host(void)
{
    return tail ? tail->host : NULL;
}
const char *cache_lru_uri(void)
{
    return tail ? tail->uri : NULL;
}

/**
 * cache_evict_lru - evict the least-recently-used entry without logging
 */
void cache_evict_lru(void)
{
    if (!tail)
        return;
    
    CacheEntry *e = tail;
    printf("Evicting %s %s from cache\n", e->host, e->uri);
    fflush(stdout);
    
    // Remove from list
    if (e->prev)
        e->prev->next = NULL;
    tail = e->prev;
    if (head == e)
        head = NULL;
    
    // Free memory
    free(e->req);
    free(e->resp);
    free(e->host);
    free(e->uri);
    free(e);
    cache_count--;
}
