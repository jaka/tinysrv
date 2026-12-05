#ifdef USE_SSL

#include "ssl.h"
#include "utils.h"

#include <ctype.h> /* tolower() */
#include <string.h>
#include <sys/stat.h> /* struct stat */
#include <syslog.h>   /* syslog() */

/* Shared by all connections; certificates are loaded per handshake. */
static SSL_CTX *ts_ssl_context;

/*
Load the full chain and key into this connection; a renewed file is used at once. A key of
another type than the certificate loads without error, so check the pair explicitly.
*/
static int ts_ssl_loadcert(SSL *s, const char *file)
{
  if (SSL_use_certificate_chain_file(s, file) <= 0 || SSL_use_PrivateKey_file(s, file, SSL_FILETYPE_PEM) <= 0 || !SSL_check_private_key(s)) {
    syslog(LOG_ERR, "Cannot use certificate file %s: missing or mismatched certificate or key.", file);
    return SSL_TLSEXT_ERR_ALERT_FATAL;
  }
  return SSL_TLSEXT_ERR_OK;
}

static int ts_ssl_trycert(SSL *s, struct ts_ssl *ssl, char *file, int buflen, const char *name, int *found)
{
  struct stat st;

  *found = 0;
  if (ts_concatenate_path_filename(file, buflen, ssl->cert_path, name) < 0) return SSL_TLSEXT_ERR_ALERT_FATAL;

  DEBUG_PRINT("Certificate file: %s", file);
  if (stat(file, &st) || (st.st_mode & S_IFMT) != S_IFREG) return SSL_TLSEXT_ERR_OK;

  *found = 1;
  return ts_ssl_loadcert(s, file);
}

static int ts_ssl_servername_cb(SSL *s, int *ad, void *arg)
{
  struct ts_ssl *ssl;
  char file[MAX_PATH_LENGTH];
  int dot_count, found, rv;
  char *filename, *pem_filename, *p;

  (void)ad;
  (void)arg;
  ssl = (struct ts_ssl *)SSL_get_app_data(s);
  if (!ssl) return SSL_TLSEXT_ERR_ALERT_FATAL;

  /* Get servername from SSL request and save it. */
  ssl->servername = (char *)SSL_get_servername(s, TLSEXT_NAMETYPE_host_name);
  if (!ssl->servername) return SSL_TLSEXT_ERR_ALERT_FATAL;

  DEBUG_PRINT("SSL request for hostname: %s.", ssl->servername);

  /* Allocate memory for servername and transform it. */
  filename = strdup(ssl->servername);
  if (!filename) return SSL_TLSEXT_ERR_ALERT_FATAL;

  /* SNI host names are case-insensitive, so match lower-case certificate files. */
  for (p = filename; *p; p++) *p = tolower((unsigned char)*p);

  dot_count = change_dots_to_underscore(filename);
  if (dot_count < 0) {
    free(filename);
    return SSL_TLSEXT_ERR_ALERT_FATAL;
  }

  pem_filename = filename;

  /* Check certificate. */
  rv = ts_ssl_trycert(s, ssl, file, sizeof(file) - 1, pem_filename, &found);
  if (found || rv != SSL_TLSEXT_ERR_OK) goto free_all;

  /* Check wildcard certificate. */
  if (dot_count > 1 && *pem_filename != '_') {
    pem_filename++;
    while (*pem_filename && *pem_filename != '_') pem_filename++;
    *(--pem_filename) = '+';
    rv = ts_ssl_trycert(s, ssl, file, sizeof(file) - 1, pem_filename, &found);
  }

  /* No certificate for this name: fail with unrecognized_name (112), like a port without -C. */
  if (!found) rv = SSL_TLSEXT_ERR_ALERT_FATAL;

free_all:
  free(filename);
  return rv;
}

/* Call once per worker before the first session. Returns 0 or -1. */
int ts_ssl_init(void)
{
  ts_ssl_context = SSL_CTX_new(TLS_server_method());
  if (!ts_ssl_context) return -1;

  SSL_CTX_set_min_proto_version(ts_ssl_context, TLS1_2_VERSION);
  SSL_CTX_set_options(ts_ssl_context, SSL_OP_NO_COMPRESSION);
  SSL_CTX_set_tlsext_servername_callback(ts_ssl_context, ts_ssl_servername_cb);
  return 0;
}

void ts_ssl_free(void)
{
  SSL_CTX_free(ts_ssl_context);
  ts_ssl_context = NULL;
}

/*
Prepare a TLS session on a non-blocking socket. The handshake itself (SSL_accept) is driven
by the caller as the socket becomes ready. Returns 0 on success, -1 on failure.
*/
int ts_ssl_session_init(struct ts_ssl *ssl, int fd)
{
  /* On failure ssl->s is released by ts_ssl_session_close(). */
  ssl->s = SSL_new(ts_ssl_context);
  if (!ssl->s) return -1;

  /* For ts_ssl_servername_cb(). */
  SSL_set_app_data(ssl->s, ssl);
  if (!SSL_set_fd(ssl->s, fd)) return -1;

  return 0;
}

int ts_ssl_session_close(struct ts_ssl *ssl)
{
  if (!ssl) return -1;

  if (ssl->s) {
    SSL_set_shutdown(ssl->s, SSL_SENT_SHUTDOWN | SSL_RECEIVED_SHUTDOWN);
    SSL_free(ssl->s);
    ssl->s = NULL;
  }
  return 0;
}

#else
typedef int ts_ssl_unused;
#endif /* USE_SSL */
