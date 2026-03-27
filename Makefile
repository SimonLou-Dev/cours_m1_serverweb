CC      = gcc
CFLAGS  = -Wall -Wextra -Werror -O2
LDFLAGS = -lpthread

TARGETS = webserver echoservfork echoservthread

all: $(TARGETS)

webserver: webserver.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

echoservfork: echoservfork.c
	$(CC) $(CFLAGS) $< -o $@

echoservthread: echoservthread.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

run-web: webserver
	./webserver

run-fork: echoservfork
	./echoservfork

run-thread: echoservthread
	./echoservthread

clean:
	rm -f $(TARGETS)

.PHONY: all run-web run-fork run-thread clean
