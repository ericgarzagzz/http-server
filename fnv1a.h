// fnv1a.h / fnv1a.c - 64-bit FNV-1a hash
// Source derived from Ben Hoyt's public examples (MIT-licensed).
// See: https://benhoyt.com/writings/hash-table-in-c/

#ifndef FNV1A_H
#define FNV1A_H

#include <stddef.h>
#include <stdint.h>

#define FNV_OFFSET 14695981039346656037UL
#define FNV_PRIME 1099511628211UL

// Return 64-bit FNV-1a hash for a NUL-terminated string.
static inline uint64_t
fnv1a_hash_str (const char *key)
{
  uint64_t hash = FNV_OFFSET;
  for (const unsigned char *p = (const unsigned char *)key; *p; p++)
    {
      hash ^= (uint64_t)*p;
      hash *= FNV_PRIME;
    }
  return hash;
}

// Return 64-bit FNV-1a hash for an arbitrary buffer.
static inline uint64_t
fnv1a_hash (const void *data, size_t len)
{
  const unsigned char *p = (const unsigned char *)data;
  uint64_t hash = FNV_OFFSET;
  for (size_t i = 0; i < len; i++)
    {
      hash ^= (uint64_t)p[i];
      hash *= FNV_PRIME;
    }
  return hash;
}

#endif // FNV1A_H
