build: 
		@cc -Wall -Wextra -o ./bin/main main.c

run:  build
	@./bin/main
