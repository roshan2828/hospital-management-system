CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -O2
LDLIBS  = -lsqlite3
TARGET  = hms

$(TARGET): src/main.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) hospital.db

.PHONY: run clean
