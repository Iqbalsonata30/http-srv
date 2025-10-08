build: 
	@clang -Wall -Wextra -fsanitize=address -pedantic -g -o  ./bin/main main.c 

run:  build
	@./bin/main
