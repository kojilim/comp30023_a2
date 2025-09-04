// proxy.h
#ifndef PROXY_H
#define PROXY_H

#include <sys/types.h>
#include <sys/socket.h>

#define MAX_REQUEST_SIZE (100 * 1024)
#define RESP_BUF_SIZE (100 * 1024)

/**
 * start_server - create, bind, and listen on the given port
 * @port: TCP port number to listen on
 *
 * Creates an IPv6 TCP socket on any address (::), sets SO_REUSEADDR,
 * binds to the specified port, and begins listening with backlog 10.
 *
 * Returns: the listening socket file descriptor, or -1 on error.
 */
int start_server(int port);

/**
 * handle_client - proxy a single HTTP request/response
 * @client_fd: connected client socket descriptor
 * @use_cache: non-zero to enable caching of small GET responses
 *
 * Reads an HTTP request (headers and optional small body) from the client,
 * optionally serves from the cache, forwards the request to the origin server,
 * streams the response back to the client while parsing headers for caching
 * directives, and optionally inserts the response into the cache.
 */
void handle_client(int client_fd, int use_cache);

#endif // PROXY_H
