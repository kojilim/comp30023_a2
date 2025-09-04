SRC = main.c proxy.c cache.c
EXE = htproxy
CC  = cc
CFLAGS = -Wall -std=gnu99

all: $(EXE)

$(EXE): $(SRC)
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f $(EXE)
