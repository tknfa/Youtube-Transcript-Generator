CC=clang
CFLAGS=-std=c11 -Wall -Wextra -O2
LDFLAGS=-lcurl

SRC=src/main.c src/yt.c src/http.c src/clip.c
BIN=ytx

all: $(BIN)

$(BIN): $(SRC)
	$(CC) $(CFLAGS) -o $(BIN) $(SRC) $(LDFLAGS)

clean:
	rm -f $(BIN)
