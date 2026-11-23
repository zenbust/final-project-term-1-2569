#ifndef ROUTER_H
#define ROUTER_H

#include <stddef.h>
#include "http.h"

/* Looks at req->method and req->path, calls the matching handler,
 * writes the full HTTP response into out.
 * Returns bytes written, or -1 on error. */
int rounter_handle(const http_request_t *req, char *out, size_t out_size);

#endif
