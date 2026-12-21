/****************************************************************************
 *  wiiu_net.c
 *
 *  Wii U: HTTPS downloads (libcurl, mbedTLS) for the cover download. The
 *  console connects with its own network settings (nn::ac); the server
 *  certificates are checked against cacert.pem (the Mozilla CA list, as
 *  shipped by Debian's ca-certificates), built into the app.
 ****************************************************************************/

#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include <nn/ac.h>
#include "wiiu_bridge.h"
#include "cacert_pem.h"

static int net_state; /* 0: not tried, 1: ready, -1: no network */
static char net_error[160]; /* why the last download failed */

const char *wiiu_net_error(void)
{
  return net_error;
}

int wiiu_net_init(void)
{
  if (net_state == 0)
  {
    net_state = -1;
    ACInitialize();
    if (NNResult_IsSuccess(ACConnect()) && (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK))
      net_state = 1;
    wiiu_log("network: %s", (net_state == 1) ? "connected" : "not available");
  }
  return net_state == 1;
}

void wiiu_net_exit(void)
{
  if (net_state == 1)
  {
    curl_global_cleanup();
    ACClose();
    ACFinalize();
  }
  net_state = 0;
}

typedef struct
{
  unsigned char *data;
  size_t len, max;
  int too_big;
} net_buf;

/* a function that says when to give up: libcurl asks it about every second
   during a transfer, and the transfer stops when it answers 1 */
static int (*net_cancel)(void);

void wiiu_net_set_cancel(int (*cancel)(void))
{
  net_cancel = cancel;
}

static int on_progress(void *user, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow)
{
  (void)user; (void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
  return (net_cancel && net_cancel()) ? 1 : 0;
}

static size_t on_data(char *ptr, size_t size, size_t nmemb, void *user)
{
  net_buf *b = (net_buf *)user;
  size_t n = size * nmemb;
  if (b->len + n > b->max)
  {
    b->too_big = 1;
    return 0; /* stops the transfer */
  }
  {
    unsigned char *p = (unsigned char *)realloc(b->data, b->len + n + 1);
    if (!p) return 0;
    b->data = p;
  }
  memcpy(b->data + b->len, ptr, n);
  b->len += n;
  b->data[b->len] = 0; /* text answers end with 0 */
  return n;
}

/* a GET (post NULL) or a POST of post (application/x-www-form-urlencoded),
   with the user agent ua (NULL: the one of the cover download); any_code:
   the answer is kept whatever its HTTP status, else only with 200 */
static int net_request(const char *url, const char *post, const char *ua, int any_code,
                       unsigned char **data, size_t *len, size_t max)
{
  CURL *c;
  CURLcode res;
  long code = 0;
  struct curl_blob ca;
  char errbuf[CURL_ERROR_SIZE];
  net_buf b = {NULL, 0, max, 0};

  *data = NULL;
  *len = 0;
  net_error[0] = 0;
  if (!wiiu_net_init())
  {
    strcpy(net_error, "no network connection");
    return -1;
  }

  c = curl_easy_init();
  if (!c)
  {
    strcpy(net_error, "curl_easy_init failed");
    return -1;
  }

  ca.data = (void *)cacert_pem;
  ca.len = cacert_pem_size;
  ca.flags = CURL_BLOB_NOCOPY;

  curl_easy_setopt(c, CURLOPT_URL, url);
  curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &ca);
  /* the libcurl of the Wii U also reads, by default, the certificates of
     the system (/vol/storage_mlc01/sys/title/0005001b/10054000/content/scerts),
     a folder the app cannot read: curl then fails with "Error reading ca cert
     path" before trying cacert.pem. Only the certificates built in are used. */
  curl_easy_setopt(c, CURLOPT_CAPATH, NULL);
  curl_easy_setopt(c, CURLOPT_CAINFO, NULL);
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(c, CURLOPT_TIMEOUT, 60L);
  curl_easy_setopt(c, CURLOPT_USERAGENT, ua ? ua : "GenesisPlusGX-WiiU");
  if (post)
  {
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, post);
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)strlen(post));
  }
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  if (net_cancel)
  {
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, NULL);
  }
  curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
  errbuf[0] = 0;

  res = curl_easy_perform(c);
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_cleanup(c);

  if ((res != CURLE_OK) || ((code != 200) && !any_code))
  {
    if (res == CURLE_ABORTED_BY_CALLBACK)
      snprintf(net_error, sizeof(net_error), "cancelled");
    else if (res != CURLE_OK)
      snprintf(net_error, sizeof(net_error), "curl %d: %s", (int)res, errbuf[0] ? errbuf : curl_easy_strerror(res));
    else
      snprintf(net_error, sizeof(net_error), "HTTP %ld", code);
    wiiu_log("%s: %s: %s", post ? "post" : "download", url, net_error);
    free(b.data);
    /* the HTTP status (404: no such file), or -1 for a network error */
    return (res == CURLE_OK) ? (int)code : -1;
  }
  if (code != 200)
    snprintf(net_error, sizeof(net_error), "HTTP %ld", code);
  *data = b.data;
  *len = b.len;
  return (int)code;
}

int wiiu_net_get(const char *url, unsigned char **data, size_t *len, size_t max)
{
  return net_request(url, NULL, NULL, 0, data, len, max);
}

int wiiu_net_post(const char *url, const char *post, const char *ua,
                  unsigned char **data, size_t *len, size_t max)
{
  return net_request(url, post, ua, 1, data, len, max);
}
