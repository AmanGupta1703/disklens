#include "lens.h"
#ifdef _WIN32
#include <bcrypt.h>
struct Digest {
    BCRYPT_ALG_HANDLE provider;
    BCRYPT_HASH_HANDLE hash;
};
Digest *hash_begin(void) {
    Digest *d = alloc(1, sizeof *d);
    if (BCryptOpenAlgorithmProvider(&d->provider, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0) {
        if (BCryptCreateHash(d->provider, &d->hash, NULL, 0, NULL, 0, 0) >= 0)
            return d;
        BCryptCloseAlgorithmProvider(d->provider, 0);
    }
    free(d);
    return NULL;
}
bool hash_update(Digest *d, const void *p, unsigned n) {
    return BCryptHashData(d->hash, (PUCHAR)p, n, 0) >= 0;
}
bool hash_end(Digest *d, unsigned char out[32]) {
    bool ok = BCryptFinishHash(d->hash, out, 32, 0) >= 0;
    BCryptDestroyHash(d->hash);
    BCryptCloseAlgorithmProvider(d->provider, 0);
    free(d);
    return ok;
}
#else
#include <openssl/evp.h>
struct Digest {
    EVP_MD_CTX *ctx;
};
Digest *hash_begin(void) {
    Digest *d = alloc(1, sizeof *d);
    d->ctx = EVP_MD_CTX_new();
    if (d->ctx && EVP_DigestInit_ex(d->ctx, EVP_sha256(), NULL))
        return d;
    EVP_MD_CTX_free(d->ctx);
    free(d);
    return NULL;
}
bool hash_update(Digest *d, const void *p, unsigned n) {
    return EVP_DigestUpdate(d->ctx, p, n) == 1;
}
bool hash_end(Digest *d, unsigned char out[32]) {
    bool ok = EVP_DigestFinal_ex(d->ctx, out, NULL) == 1;
    EVP_MD_CTX_free(d->ctx);
    free(d);
    return ok;
}
#endif
