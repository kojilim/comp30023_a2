#ifndef LONG_PROXY_H
#define LONG_PROXY_H


int create_listening_socket(char* service);
void handle_request(int newsockfd);
char* read_request(int newsockfd);
char* extract_host(char* request);
char* extract_request_tail(char* request);
char* extract_request_uri(char* request);
int connect_to_server(const char* hostname);
void forward_response(int server_sockfd, int client_sockfd);

#endif