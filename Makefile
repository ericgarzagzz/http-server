SHELL = /bin/sh
CC = gcc
CFLAGS = -Wall -pedantic -Werror -Wextra -Wno-error=unused-parameter -Wno-error=unused-variable -Wno-error=unused-function -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -static-libasan
LDFLAGS =

BUILDDIR = build

SRCS = main.c header_table.c utils.c content_type.c server_response.c server_request.c server_http_context.c
OBJS = $(patsubst %.c,$(BUILDDIR)/%.o,$(filter-out main.c,$(SRCS)))
MAIN_OBJ = $(BUILDDIR)/main.o

TARGET = $(BUILDDIR)/http-server

# Pattern rule: build .o files in build/ from .c files in current directory
$(BUILDDIR)/%.o: %.c
	@mkdir -p $(BUILDDIR)
	$(CC) -c $(CFLAGS) $< -o $@

all: $(TARGET)

$(TARGET): $(OBJS) $(MAIN_OBJ)
	@echo Compiling HTTP Server
	@mkdir -p $(BUILDDIR)
	rm -f $@
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(MAIN_OBJ) $(CFLAGS)

clean:
	rm -f $(OBJS) $(MAIN_OBJ) $(TARGET)
	rm -rf $(BUILDDIR)

.PHONY: all clean
