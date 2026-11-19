#ifndef _TINYSRV_SSL_H
#define _TINYSRV_SSL_H

#include "project.h"

#ifdef USE_SSL

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <sys/types.h>

struct ts_ssl {
  SSL *s;
  const char *servername;
  const char *cert_path;
};

int ts_ssl_init(void);
void ts_ssl_free(void);
int ts_ssl_session_init(struct ts_ssl *, int);
int ts_ssl_session_close(struct ts_ssl *);

#else

struct ts_ssl {
  void *s;
  const char *servername;
  const char *cert_path;
};

#endif /* USE_SSL */

#endif
