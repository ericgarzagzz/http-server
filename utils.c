#include "utils.h"

#include <assert.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define REALLOC_RATIO 2
#define BUFFER_SIZE 1024

char* read_entire_file(const char* path, size_t* out_size) {
  assert(path != NULL);
  assert(out_size != NULL);

  *out_size = 0;

  int fd = open(path, O_RDONLY);
  if (fd == -1) return NULL;

  char* contents_buffer = NULL;
  size_t contents_buffer_capacity = 0;
  size_t contents_buffer_size = 0;
  char buff[BUFFER_SIZE];

  ssize_t bytes_read;
  while ((bytes_read = read(fd, buff, BUFFER_SIZE)) > 0) {
    size_t needed_size = contents_buffer_size + (size_t)bytes_read;

    if (contents_buffer_capacity < needed_size) {
      size_t new_capacity =
          contents_buffer_capacity ? contents_buffer_capacity : BUFFER_SIZE;
      while (new_capacity < needed_size) new_capacity *= REALLOC_RATIO;

      void* tmp = realloc(contents_buffer, new_capacity);
      if (!tmp) goto error;
      contents_buffer = tmp;
      contents_buffer_capacity = new_capacity;
    }

    memcpy(contents_buffer + contents_buffer_size, buff, (size_t)bytes_read);
    contents_buffer_size += (size_t)bytes_read;
  }

  if (bytes_read < 0) goto error;

  // Empty file
  if (contents_buffer == NULL) {
    contents_buffer = malloc(1);
    if (!contents_buffer) goto error;
  }

  close(fd);
  *out_size = contents_buffer_size;
  return contents_buffer;

error:
  free(contents_buffer);
  close(fd);
  return NULL;
}
