#include "proxy.h"
#include "cache.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <signal.h>

static int listen_fd = -1;

// SIGINT handler cleans up cache and exits
static void handle_sigint(int sig)
{
    (void)sig;
    if (listen_fd >= 0)
        close(listen_fd);
    cache_cleanup();
    exit(EXIT_SUCCESS);
}

int main(int argc, char *argv[])
{
    int opt, port = 0, use_cache = 0;

    // Install SIGINT handler
    struct sigaction sa = {0};
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT, &sa, NULL);

    while ((opt = getopt(argc, argv, "p:c")) != -1)
    {
        if (opt == 'p')
            port = atoi(optarg);
        else if (opt == 'c')
            use_cache = 1;
    }
    if (!port)
    {
        fprintf(stderr, "Usage: %s -p port [-c]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (use_cache)
        cache_init();

    listen_fd = start_server(port);
    if (listen_fd < 0)
        return EXIT_FAILURE;

    while (1)
    {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0)
        {
            perror("accept");
            continue;
        }

        printf("Accepted\n");
        fflush(stdout);

        handle_client(client_fd, use_cache);
        close(client_fd);
    }

    return EXIT_SUCCESS;
}