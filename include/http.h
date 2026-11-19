#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>

#define HTTP_MAX_METHOD 8
#define HTTP_MAX_PATH 256
#define HTTP_MAX_REQUEST 8192

typedef struct {
    char method[HTTP_MAX_METHOD];
    char path[HTTP_MAX_PATH];
    size_t content_length;
    const char *body;
    size_t body_len;
} http_request_t;

typedef enum {
    HTTP_PARSE_OK,
    HTTP_PARSE_INCOMPLETE,
    HTTP_PARSE_BAD
} http_parse_results_t;

http_parse_results_t http_parse_request(const char *buf, size_t len, http_request_t *req);

int http_build_response(char *out, size_t out_size, int status,
                        const char *content_type,
                        const char *body, size_t body_len);

#endif
