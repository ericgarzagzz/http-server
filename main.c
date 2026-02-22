#include <stdio.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>

int main() {
	printf("Hello world!\n");

	int server_fd = socket(AF_INET, SOCK_STREAM, 0);

	// Ignore TIME_WAIT and allow to rebind immediately after exiting the server
	int optval = 1;
	if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) < 0) {
		perror("setsockopt(SO_REUSEADDR) failed");
	}

	struct sockaddr_in address;
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = inet_addr("127.0.0.1");
	address.sin_port = htons(8080);
	bind(server_fd, (struct sockaddr*)&address, sizeof(address));

	listen(server_fd, 3);

	printf("Server is running and listening on port 8080...\n");

	int addrlen = sizeof(address);
	int new_socket = accept(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen);

	if (new_socket <0) {
		perror("Failed to accept connection");
		return -1;
	}

	char buffer[1024] = {0};
	read(new_socket, buffer, 1024);

	printf("The server has received from client: %s\n", buffer);

	close(new_socket);
	printf("Connection closed.\n");

	close(server_fd);

	return 0;
}

