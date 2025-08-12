# OPERATING-SISTEM-CLIENT-SERVER-APPLICATION
Develop a client-server application that allows a client process to send encrypted data to a server process. The server process must decrypt the received data and save it to a file. The client and server processes must communicate via sockets.

Client Process Specification
The client application receives as input
the name of a file (it could be a text or binary file, but a text file will be useful for testing purposes)
a 64-bit key K (represented as an unsigned long long int integer)
an integer p that determines the desired degree of parallelism in the encryption calculation
the server's IP address and the port number on which the server is listening
The client reads the input file and extracts the text F, determining its length L. It then divides it into n 64-bit blocks Bi.

F=B1B2 … Bn

The last block Bn may contain fewer than 64 bits. In this case, block Bn must be filled with a chosen character padding, such as '/0'.

For each block Bi, the client calculates the bitwise XOR with the key K, thus obtaining the encrypted block Ci = Bi XOR K.

The ciphertext C is the concatenation of the n blocks, in the order C1C2...Cn, and must be sent to the server along with the length L of the original file and the key K. Example of the message structure sent from the client to the server [C1C2...Cn, L, K]

The client process, before terminating, waits for an acknowledgement from the server.

Client Process Requirements
The client must use at most p threads to perform the encryption operations in parallel.
The client must correctly handle connection closure by the server.
The client process, when performing encryption and sending operations, must not be interrupted by (SIGINT, SIGALRM, SIGUSR1, SIGUSR2, SIGTERM).
The use of any data structures shared between threads must be designed to avoid race conditions.
Server Process Specification
The server application receives as input
an integer p that determines the desired degree of parallelism in the decryption computation
a string s that constitutes a prefix for the output file name
an integer l that indicates the number of connections that can be handled concurrently by the server.
The server process listens on a specific port and accepts connection requests from multiple client processes.
The server receives a message from the client containing a ciphertext C, the ciphertext length L, and the encryption key K (64 bits). The server extracts this information from the message, divides C into n 64-bit blocks, and, using p threads (p<=n), decrypts the message by calculating the bitwise XOR between K and each block Ci to obtain Bi = Ci XOR K.

The threads store the decrypted blocks in a shared buffer. After the message has been completely decrypted and reconstructed by concatenating the n Bi blocks, it is saved to a file whose name begins with the prefix s.

After completing the decryption operation, but before writing to the file, the process sends an acknowledgement to the client and closes the connection with the client.

Server Requirements
A server process thread decrypting a C message must not be interrupted by signals (SIGINT, SIGALRM, SIGUSR1, SIGUSR2, SIGTERM).
A server process thread writing the decrypted text to disk must not be interrupted by signals (SIGINT, SIGALRM, SIGUSR1, SIGUSR2, SIGTERM).
The shared buffer for storing the decrypted text must be dynamically allocated, managed as a linked list of blocks, and race conditions must be avoided.
General Requirements
Client and server application parameters must be passed as command-line parameters or as environment variable values.
Client and server applications must correctly handle errors in input parameters, as well as all possible function and system call errors.
Encryption Example
F=”my name is legend”

Binary Representation
01001001 01101100 00100000 01101101 01101001 01101111
00100000 01101110 01101111 01101101 01100101 00100000
01100101 00100111 00100000 01101100 01100101 01100111
01100101 01101110 01100100 01100001

L=22 bytes = 172 bits

K=”emiliano”
Binary representation
01100101 01101101 01101001 01101100 01101001 01100001 01101110 01101111

n=3 blocks, the third must be filled with 16 bits. Let's put all 0s

B1 = 01001001 01101100 00100000 01101101 01101001 01101111 00100000 01101110
B2 = 01101111 01101101 01100101 00100000 01100101 00100111 00100000 01101100
B3 = 01100101 01100111 01100101 01101110 01100100 01100001 00000000 00000000

C1 = B1 XOR K =
01001001 01101100 00100000 01101101 01101001 01101111 00100000 01101110
XOR
01100101 01101101 01101001 01101100 01101001 01100001 01101110 01101111
=
00101100 00000001 01001001 00000001 00000000 00001110 01001110 00000001

Testing
Design a series of test cases that allow you to verify the specifications and Client and server process requirements
