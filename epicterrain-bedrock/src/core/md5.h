#ifndef ETN_MD5_H
#define ETN_MD5_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* MD5 digest of bytes; out must be 16 bytes. */
void etn_md5(const void *data, size_t len, uint8_t out[16]);
/* Java reads the 16-byte MD5 digest as two BIG-endian 64-bit longs
   (matches cubiomes constants and real Minecraft noise seeding). */
void etn_md5_name_longs(const char *name, uint64_t *lo, uint64_t *hi);
#ifdef __cplusplus
}
#endif
#endif