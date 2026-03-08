#ifndef HEADER_TABLE_H
#define HEADER_TABLE_H

#include <stddef.h>

#define HEADER_TABLE_SIZE 128

/*
 * Because headers are:
 * 1. Small set of keys (there are about 40 standard HTTP headers)
 * 2. Inserted once, read many times
 * 3. Keys are strings
 *
 * A hash table using FNV-1a to hash the string key and implementing separate
 * chaining with linked lists is a better approach. (see
 * https://thesai.org/Downloads/Volume12No9/Paper_84-Collision_Resolution_Techniques_in_Hash_Table.pdf)
 */
struct header_entry {
  char* name;
  char* value;
  struct header_entry* next;
};

struct header_table {
  struct header_entry* buckets[HEADER_TABLE_SIZE];
};

struct header_table* header_table_create();
void header_table_destroy(struct header_table* t);
void header_table_add(struct header_table* t, const char* name,
                      const char* value);
const char* header_table_get(const struct header_table* t, const char* name);
void header_table_foreach(const struct header_table* t,
                          void (*visit)(const char* name, const char* value,
                                        void* user_data),
                          void* user_data);
void header_table_print(const struct header_table* t);

#endif /* HEADER_TABLE_H */
