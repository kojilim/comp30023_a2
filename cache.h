// cache.h
#ifndef CACHE_H
#define CACHE_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

/**
 * cache_init - initialize the cache data structures
 */
void cache_init(void);

/**
 * cache_cleanup - free all entries in the cache
 */
void cache_cleanup(void);

/**
 * cache_lookup - lookup a response by request key
 * @req: pointer to request bytes
 * @req_len: length of request in bytes
 * @resp: output pointer (allocated) for response bytes
 * @resp_len: output length of response
 * @host: host header string
 * @uri: request URI string
 *
 * Returns: 1 if hit (resp allocated), 0 if miss
 */
int cache_lookup(const uint8_t *req, size_t req_len,
                 uint8_t **resp, size_t *resp_len,
                 const char *host, const char *uri);

/**
 * cache_insert - insert a response into the cache
 * @req: pointer to request bytes
 * @req_len: length of request in bytes
 * @resp: pointer to response bytes
 * @resp_len: length of response in bytes
 * @host: host header string
 * @uri: request URI string
 * @max_age: TTL in seconds from Cache-Control (or -1 if none)
 */
void cache_insert(const uint8_t *req, size_t req_len,
                  const uint8_t *resp, size_t resp_len,
                  const char *host, const char *uri,
                  int max_age);

/**
 * cache_is_full - check if the cache has reached maximum entries
 *
 * Returns: non-zero if full, zero otherwise
 */
int cache_is_full(void);

/**
 * cache_lru_host - peek at the least-recently-used entry's host
 *
 * Returns: host string or NULL if cache is empty
 */
const char *cache_lru_host(void);

/**
 * cache_lru_uri - peek at the least-recently-used entry's URI
 *
 * Returns: URI string or NULL if cache is empty
 */
const char *cache_lru_uri(void);

/**
 * cache_evict_lru - evict the least-recently-used entry without logging
 */
void cache_evict_lru(void);

#endif // CACHE_H
