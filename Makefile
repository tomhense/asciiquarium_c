CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -I./src -g -fsanitize=address
LDFLAGS = -lncurses -lm -fsanitize=address

SRC = src/asciiquarium.c src/animation.c src/entity.c
OBJ = $(SRC:.c=.o)

asciiquarium: $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

clean:
	rm -f $(OBJ) asciiquarium

.PHONY: clean
