#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <signal.h>
#define _POSIX_C_SOURCE 200809L
#include <string.h>
#include <netdb.h>
#include <errno.h>
#include <netinet/in.h> 
#include <arpa/inet.h>


int create_listening_socket(char* service);
void handle_request(int newsockfd);
char* read_request(int newsockfd);
char* extract_host(char* request);
char* extract_request_tail(char* request);
char* extract_request_uri(char* request);
int connect_to_server(const char* hostname);
void forward_response(int server_sockfd, int client_sockfd);

// Creat listening socket from practical 8 and koji's implem
int create_listening_socket(char* service) {
    int sockfd = socket(AF_INET6, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return -1;
    }
    
    int yes = 1;
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    
    // Allow IPv4 connections on IPv6 socket
    int no = 0;
    setsockopt(sockfd, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof(no));
    
    struct sockaddr_in6 addr = {0};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_any;  // Listen on all interfaces
    addr.sin6_port = htons(atoi(service));
    
    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(sockfd);
        return -1;
    }
    
    return sockfd;
}

void handle_request(int newsockfd){
    // Read the request
    char* request = read_request(newsockfd);
    if (!request) {
        close(newsockfd);
        return;
    }

    // Extract request tail and log it
    char* request_tail = extract_request_tail(request);
    if (!request_tail) {
        free(request);
        close(newsockfd);
        return;
    }

    // Extract host
    char* host = extract_host(request);
    if (!host) {
        free(request_tail); 
        free(request);
        close(newsockfd);
        return;
    }

    // Extract request URI
    char* request_uri = extract_request_uri(request);
    if (!request_uri) {
        free(host);
        free(request_tail);
        free(request);
        close(newsockfd);
        return;
    }

    // GETting host request-URI
    printf("GETting %s %s\n", host, request_uri);
    fflush(stdout);

    // Connect to origin server
    int server_sockfd = connect_to_server(host);
    if (server_sockfd < 0) {
        free(request_uri);
        free(host);
        free(request_tail);
        free(request);
        close(newsockfd);
        return;
    }

    // Forward the request to origin server
    int request_len = strlen(request);
    send(server_sockfd, request, request_len, 0);

    // forward response
    forward_response(server_sockfd, newsockfd);

    // 9. Cleanup
    close(server_sockfd);
    free(request_uri);
    free(host);
    free(request_tail);
    free(request);
    close(newsockfd);
}

char* read_request(int newsockfd) {
    char buffer[1024]; 
    char* request = NULL;
    int total_len = 0;
    int bytes_read;
    
    while ((bytes_read = recv(newsockfd, buffer, sizeof(buffer), 0)) > 0) {
        char* new_request = realloc(request, total_len + bytes_read + 1);
        if (!new_request) {
            free(request);
            return NULL;
        }
        request = new_request;
        
        memcpy(request + total_len, buffer, bytes_read);
        total_len += bytes_read;
        request[total_len] = '\0';
        
        if (strstr(request, "\r\n\r\n")) {
            break;
        }
    }
    // If recv returns 0, connection closed by client
    // If recv returns -1, there was an error
    if (bytes_read <= 0) {
        return (total_len > 0) ? request : NULL;
    }

    return request;
}

char* extract_host(char* request) {
    const char* host_start = strstr(request, "Host: ");
    if (!host_start) return NULL;
    
    host_start += 6; // Skip "Host: "
    const char* host_end = strstr(host_start, "\r\n");
    if (!host_end) return NULL;
    
    int len = host_end - host_start;
    char* hostname = malloc(len + 1);
    if (!hostname) {
        return NULL;
    }
    
    strncpy(hostname, host_start, len);
    hostname[len] = '\0';
    
    return hostname;
}

char* extract_request_tail(char* request) {
    char* headers_end = strstr(request, "\r\n\r\n");
    if (!headers_end) return NULL;
    
    // Go backwards to find start of last line
    char* last_line_end = headers_end;
    char* last_line_start = last_line_end;
    
    // Go backwards to find previous \r\n
    while (last_line_start > request && *(last_line_start - 1) != '\n') {
        last_line_start--;
    }
    
    // Create a copy without \r\n
    int len = last_line_end - last_line_start;
    char* last_line = malloc(len + 1);
    if (!last_line){
        return NULL;
    }
    
    strncpy(last_line, last_line_start, len);
    last_line[len] = '\0';
    
    printf("Request tail %s\n", last_line);
    fflush(stdout);

    return last_line;
}

char* extract_request_uri(char* request) {
    // Find first space (after GET)
    const char* start = strchr(request, ' ');
    if (!start) return NULL;
    start++; // Skip first space
    
    // Find second space (before HTTP/1.1)
    const char* end = strchr(start, ' ');
    if (!end) return NULL;
    
    int len = end - start;
    char* uri = malloc(len + 1);
    if (!uri){
        return NULL;
    }
    
    strncpy(uri, start, len);
    uri[len] = '\0';
    
    return uri;
}

// Connect to origin server
int connect_to_server(const char* hostname) {
    int s, server_sockfd;
    struct addrinfo hints, *res, *rp;
    
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;  
    hints.ai_socktype = SOCK_STREAM;
    
    s = getaddrinfo(hostname, "80", &hints, &res);
    if (s != 0) return -1;
    
    // Try each address until we successfully connect
    for (rp = res; rp != NULL; rp = rp->ai_next) {
        server_sockfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (server_sockfd == -1) continue;
        
        if (connect(server_sockfd, rp->ai_addr, rp->ai_addrlen) != -1)
            break;
        
        close(server_sockfd);
    }
    
    freeaddrinfo(res);
    return (rp == NULL) ? -1 : server_sockfd;
}

// Forward response from server to client and log Content-Length
void forward_response(int server_sockfd, int client_sockfd) {
    char buffer[8192];
    char* response_headers = malloc(8192);
    int headers_len = 0, headers_capacity = 8192;
    int content_length = -1;
    int headers_complete = 0;
    int body_bytes_read = 0;
    
    if (!response_headers) return;
    
    int bytes_read;
    while ((bytes_read = recv(server_sockfd, buffer, sizeof(buffer), 0)) > 0) {
        if (send(client_sockfd, buffer, bytes_read, 0) < 0) {
            break;
        }
        
        if (!headers_complete) {
            // realloc for headers if needed
            if (headers_len + bytes_read >= headers_capacity) {
                headers_capacity *= 2;
                char* new_headers = realloc(response_headers, headers_capacity);
                if (!new_headers) {
                    free(response_headers);
                    return;
                }
                response_headers = new_headers;
            }
            
            //header data
            memcpy(response_headers + headers_len, buffer, bytes_read);
            headers_len += bytes_read;
            response_headers[headers_len] = '\0';
            
            // Check if headers are complete
            char* header_end = strstr(response_headers, "\r\n\r\n");
            if (header_end) {
                headers_complete = 1;
                
                // Extract Content-Length from complete headers
                const char* cl_start = strstr(response_headers, "Content-Length: ");
                if (cl_start) {
                    content_length = atoi(cl_start + 16);
                    printf("Response body length %d\n", content_length);
                    fflush(stdout);
                }
                // how much actually read
                int header_size = (header_end + 4) - response_headers;
                body_bytes_read = headers_len - header_size;
            }
        } else {
            body_bytes_read += bytes_read;
        }
        
        // Stop reading
        if (headers_complete && content_length >= 0 && body_bytes_read >= content_length) {
            break;
        }
    }
    free(response_headers);
}