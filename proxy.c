#define _GNU_SOURCE
#include "proxy.h"
#include "cache.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>

// Maximum response size cached or buffered (100 KiB)
#define CACHE_RESP_SIZE (100 * 1024)

// Helper: ensure full send
static ssize_t send_all(int fd, const void *buf, size_t len)
{
    const uint8_t *p = buf;
    size_t left = len;
    while (left > 0)
    {
        ssize_t n = send(fd, p, left, 0);
        if (n < 0)
            return n;
        p += n;
        left -= n;
    }
    return len;
}

// Connect to origin on port 80
static int connect_origin(const char *host)
{
    struct addrinfo hints = {0}, *res, *rp;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "80", &hints, &res) != 0)
    {
        perror("getaddrinfo");
        return -1;
    }
    int fd;
    for (rp = res; rp; rp = rp->ai_next)
    {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0)
            continue;
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0)
            break;
        close(fd);
    }
    freeaddrinfo(res);
    return rp ? fd : -1;
}

int start_server(int port)
{
    int sockfd = socket(AF_INET6, SOCK_STREAM, 0);
    if (sockfd < 0)
    {
        perror("socket");
        return -1;
    }
    int yes = 1;
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in6 addr = {0};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_any;
    addr.sin6_port = htons(port);
    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        perror("bind");
        close(sockfd);
        return -1;
    }
    if (listen(sockfd, 10) < 0)
    {
        perror("listen");
        close(sockfd);
        return -1;
    }
    return sockfd;
}

void handle_client(int client_fd, int use_cache)
{
    char buffer[MAX_REQUEST_SIZE + 1];
    int total = 0, n;

    // 1) Read request headers
    while (total < MAX_REQUEST_SIZE &&
           (n = recv(client_fd, buffer + total, MAX_REQUEST_SIZE - total, 0)) > 0)
    {
        total += n;
        buffer[total] = '\0';
        if (strstr(buffer, "\r\n\r\n"))
            break;
    }
    if (total == 0)
        return;

    // 2) Find end of headers
    char *hdr_end = strstr(buffer, "\r\n\r\n");
    int header_bytes = hdr_end ? (int)(hdr_end - buffer + 4) : total;

    // 3) Read request body if any
    int body_len = 0;
    char *cl = strcasestr(buffer, "Content-Length:");
    if (cl)
        body_len = atoi(cl + strlen("Content-Length:"));
    while (body_len > 0 && total < MAX_REQUEST_SIZE)
    {
        int to_read = body_len;
        if (to_read > MAX_REQUEST_SIZE - total)
            to_read = MAX_REQUEST_SIZE - total;
        n = recv(client_fd, buffer + total, to_read, 0);
        if (n <= 0)
            break;
        total += n;
        body_len -= n;
    }

    // 4) Parse request line + Host header
    char *req_copy = strndup(buffer, header_bytes);
    char *saveptr;
    char *req_line = strtok_r(req_copy, "\r\n", &saveptr);
    char *line, *tail = NULL, *host_hdr = NULL;
    while ((line = strtok_r(NULL, "\r\n", &saveptr)))
    {
        if (*line == '\0')
            break;
        tail = line;
        if (!host_hdr && strncasecmp(line, "Host:", 5) == 0)
        {
            host_hdr = line + 5;
            while (*host_hdr == ' ' || *host_hdr == '\t')
                host_hdr++;
        }
    }
    printf("Request tail %s\n", tail ? tail : "(none)");
    fflush(stdout);
    if (!req_line || !host_hdr)
    {
        free(req_copy);
        return;
    }
    char method[16], uri[2048], ver[16];
    sscanf(req_line, "%15s %2047s %15s", method, uri, ver);
    char *host = strdup(host_hdr);
    free(req_copy);

    // 5) Cache lookup + possible eviction
    if (use_cache && total < 2000)
    {
        uint8_t *cresp;
        size_t clen;
        if (cache_lookup((uint8_t *)buffer, total, &cresp, &clen, host, uri))
        {
            send_all(client_fd, cresp, clen);
            free(cresp);
            free(host);
            return;
        }
        // if (cache_is_full())
        // {
        //     cache_evict_lru();
        // }
        
    }

    // 6) Forward request to origin
    int srv = connect_origin(host);
    if (srv < 0)
    {
        free(host);
        return;
    }
    printf("GETting %s %s\n", host, uri);
    fflush(stdout);
    send_all(srv, buffer, total);

    // 7) Relay response & handle caching directives (Stage 3 + 4)
    char resp[RESP_BUF_SIZE], hbuf[RESP_BUF_SIZE + 1];
    char *resp_copy = malloc(CACHE_RESP_SIZE);
    int htot = 0, hdr_done = 0, body_read = 0, content_len = -1;
    int skip_cache = 0;
    int parsed_max_age = -1; // default "no expiry"

    while ((n = recv(srv, resp, RESP_BUF_SIZE, 0)) > 0)
    {
        if (!hdr_done)
        {
            char *p = strstr(resp, "\r\n\r\n");
            if (p)
            {
                int part = (int)(p + 4 - resp);
                if (htot + part < RESP_BUF_SIZE)
                {
                    memcpy(hbuf + htot, resp, part);
                    htot += part;
                    hbuf[htot] = '\0';
                }
                // parse Content-Length
                char *cl2 = strcasestr(hbuf, "Content-Length:");
                if (cl2)
                    content_len = atoi(cl2 + strlen("Content-Length:"));

                printf("Response body length %d\n", content_len);
                fflush(stdout);

                // check Cache-Control for directives
                if (use_cache && total < 2000)
                {
                    char *cc = strcasestr(hbuf, "Cache-Control:");
                    if (cc)
                    {
                        // extract max-age if present
                        char *ma = strcasestr(cc, "max-age=");
                        if (ma)
                        {
                            parsed_max_age = atoi(ma + strlen("max-age="));
                            if (parsed_max_age == 0)
                                skip_cache = 1;
                        }
                        const char *bad[] = {"no-store", "no-cache", "private",
                                             "must-revalidate", "proxy-revalidate"};
                        for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
                        {
                            if (strcasestr(cc, bad[i]))
                            {
                                skip_cache = 1;
                                printf("Not caching %s %s\n", host, uri);
                                fflush(stdout);
                                break;
                            }
                        }
                    }
                }

                hdr_done = 1;
            }
        }

        // send to client
        send_all(client_fd, resp, n);

        // accumulate for caching
        if (hdr_done)
        {
            body_read += n;
            if (use_cache && total < 2000 && !skip_cache &&
                (htot + body_read) <= CACHE_RESP_SIZE)
            {
                memcpy(resp_copy + (body_read - n), resp, n);
            }
            if (content_len >= 0 && body_read >= content_len)
                break;
        }
    }

    // final cache insert
    if (use_cache && total < 2000 &&
        content_len >= 0 &&
        content_len + htot <= CACHE_RESP_SIZE &&
        !skip_cache)
    {
        cache_insert((uint8_t *)buffer, total,
                     (uint8_t *)resp_copy, content_len + htot,
                     host, uri, parsed_max_age);
    }

    close(srv);
    free(host);
    free(resp_copy);
}
