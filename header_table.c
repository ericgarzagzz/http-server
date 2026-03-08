#include "header_table.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv1a.h"

struct header_table* header_table_create() {
  struct header_table* t = malloc(sizeof(struct header_table));
  memset(t, 0, sizeof(struct header_table));
  return t;
}

void header_table_destroy(struct header_table* t) {
  if (t == NULL) return;

  for (int i = 0; i < HEADER_TABLE_SIZE; i++) {
    struct header_entry* entry = t->buckets[i];
    while (entry != NULL) {
      struct header_entry* next =
          entry->next;  // Save to avoid loosing the pointer
      free(entry->name);
      free(entry->value);
      free(entry);
      entry = next;
    }
  }

  free(t);
}

void header_table_add(struct header_table* t, const char* name,
                      const char* value) {
  assert(name != NULL);
  assert(value != NULL);

  uint64_t hash = fnv1a_hash_str(name);
  int idx = hash % HEADER_TABLE_SIZE;

  if (t->buckets[idx] == NULL) {
    struct header_entry* entry = malloc(sizeof(struct header_entry));
    memset(entry, 0, sizeof(struct header_entry));
    entry->name = strdup(name);
    entry->value = strdup(value);

    t->buckets[idx] = entry;
  } else {
    struct header_entry* current = t->buckets[idx];
    struct header_entry* last = NULL;

    while (current != NULL) {
      if (strcmp(current->name, name) == 0)  // Duplicate key (see RFC 7230)
      {
        char* combined = malloc(strlen(current->value) + 2 + strlen(value) + 1);
        sprintf(combined, "%s, %s", current->value, value);
        free(current->value);
        current->value = combined;
        return;
      }

      last = current;
      current = current->next;
    }

    struct header_entry* entry = malloc(sizeof(struct header_entry));
    memset(entry, 0, sizeof(struct header_entry));
    entry->name = strdup(name);
    entry->value = strdup(value);

    last->next = entry;
  }
}

const char* header_table_get(const struct header_table* t, const char* name) {
  assert(name != NULL);

  uint64_t hash = fnv1a_hash_str(name);
  int idx = hash % HEADER_TABLE_SIZE;

  struct header_entry* entry = t->buckets[idx];

  if (entry == NULL) {
    return NULL;  // Key does not exists inside hash table
  }

  while (strcmp(entry->name, name) != 0) {
    if (entry->next == NULL) {
      return NULL;  // Key does not exists inside hash table
    }
    entry = entry->next;
  }

  return entry->value;
}

void header_table_foreach(const struct header_table* t,
                          void (*visit)(const char* name, const char* value,
                                        void* user_data),
                          void* user_data) {
  if (t == NULL || visit == NULL) return;

  for (int i = 0; i < HEADER_TABLE_SIZE; i++) {
    struct header_entry* entry = t->buckets[i];
    while (entry != NULL) {
      visit(entry->name, entry->value, user_data);
      entry = entry->next;
    }
  }
}

void header_table_print(const struct header_table* t) {
  if (t == NULL) {
    printf("[header_table] NULL\n");
    return;
  }

  printf("[header_table]\n");
  for (int i = 0; i < HEADER_TABLE_SIZE; i++) {
    if (t->buckets[i] == NULL) continue;

    printf("  [%3d]", i);
    struct header_entry* entry = t->buckets[i];
    while (entry != NULL) {
      printf(" -> <%s: %s>", entry->name, entry->value);
      entry = entry->next;
    }
    printf("\n");
  }
}
