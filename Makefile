build: 
		@cc -Wall -Wextra -g -o  ./bin/main main.c 

run:  build
	@./bin/main
