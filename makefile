main.out: build/driver.o build/lexer.o build/parser.o build/utils.o
	gcc build/driver.o build/lexer.o build/parser.o build/utils.o -o main.out

build/driver.o: driver.c | build
	gcc -c driver.c -o build/driver.o
build/lexer.o: lexer.c | build
	gcc -c lexer.c -o build/lexer.o
build/parser.o: parser.c | build
	gcc -c parser.c -o build/parser.o
build/utils.o: utils.c | build
	gcc -c utils.c -o build/utils.o

build:
	mkdir -p build

clean:
	rm -r build

run: main.out
	./main.out $(args)
