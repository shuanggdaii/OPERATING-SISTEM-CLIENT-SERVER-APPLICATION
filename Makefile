all: client server
	
client: client.c
	gcc client.c -lpthread -g -o client
server: server.c
	gcc server.c -lpthread -g -o server
