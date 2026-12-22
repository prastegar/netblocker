#ifndef NB_HTTPS_H
#define NB_HTTPS_H
#include <curl/curl.h>
#include <stdbool.h>
#ifdef NB_BUNDLE
#include "bundle.h"
#endif
static inline bool nb_https(CURL *h) {
    if(curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L) ||
       curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,2L) ||
       curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L)) return false;
#ifdef NB_BUNDLE
    struct curl_blob roots={(void *)nb_roots,nb_roots_size,CURL_BLOB_NOCOPY};
    return curl_easy_setopt(h,CURLOPT_CAINFO_BLOB,&roots)==CURLE_OK;
#elif defined(NB_CA_FILE)
    return curl_easy_setopt(h,CURLOPT_CAINFO,NB_CA_FILE)==CURLE_OK;
#else
    return true;
#endif
}
#endif
