#ifndef SERVER_H
#define SERVER_H

#include "http.h"
#include <stddef.h>

typedef int (*server_handler_t)(const http_request_t *req, 
                                char *out, size_t out_size);

int server_start(int port);
void server_run(server_handler_t handler);
void server_stop(void);

#endif
