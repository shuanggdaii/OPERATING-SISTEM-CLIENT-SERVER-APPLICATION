#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <limits.h>
#include <errno.h>
#include <signal.h>
#include <string.h>

// Global variables
int fd = -1;                  // File descriptor for the input file
char *fileBuf = NULL;         // Buffer to hold file contents
char *buff = NULL;            // Global buffer to hold encrypted data for sending
size_t blocklen = 0;          // Length of block processed by each thread
size_t totallen = 0;          // Total file size
size_t bufflen = 0;           // Total buffer length to be sent
uint64_t key = 0;             // 64-bit XOR encryption key

// Struct used to pass parameters to threads
struct thread_info{
				pthread_t tid;
				size_t offset;
};

#define LOGERR printf
//define LOGERR

// Thread function: reads and XOR encrypts a block of the file
static void *work_thread(void *arg){
				struct thread_info *tinfo = (struct thread_info *)arg;
				size_t offset = tinfo->offset;
				
				// Validate offset
				if(offset >= totallen){
								LOGERR("error data split.\n");
								return NULL;
				}
				if(offset % sizeof(key)){
								LOGERR("error block offset\n");
								return NULL;
				}

				// Determine how many bytes to read for this thread
				size_t len = totallen - (int)offset;
				if(len > blocklen){
								len = blocklen;
				}

				// Read the file safely using pread (thread-safe)
				size_t readlen = 0;
				while(readlen < len){
								int n = pread(fd,fileBuf + offset+ readlen, len - readlen, offset + readlen);
								if(n < 0){
												LOGERR("file read error.\n");
												return NULL;
								}
								readlen += n;
				}

				// XOR encrypt the read block byte by byte using the 8-byte key
				char *pkey = (char *)(&key);
				for(int i = 0; i < len; i++){
								fileBuf[offset + i] = fileBuf[offset + i]^pkey[i%8];
				}
				return NULL;
}

//Signal handler that does nothing but allows signal interruptions to be caught
void signal_func(int sig){
	return;
}

// Mask signals (SIGINT, SIGALRM, SIGUSR1, SIGTERM)
void mask_signal(sigset_t *oldmask){
				sigset_t mask;
				sigemptyset(&mask);
				sigaddset(&mask, SIGINT);
				sigaddset(&mask, SIGALRM);
				sigaddset(&mask, SIGUSR1);
				sigaddset(&mask, SIGUSR1);
				sigaddset(&mask, SIGTERM);
				pthread_sigmask(SIG_SETMASK,&mask,oldmask);
}

// Cleanup function called on quit, closes file, frees memory and resets signals
void quit(int error){
				if(fd >= 0)
								close(fd);
				if(buff){
								free(buff);
				}
				LOGERR("error quit %d\n",error);
   				// Restore default signal handlers before exit
				signal(SIGINT,SIG_DFL);
				signal(SIGALRM,SIG_DFL);
				signal(SIGUSR1,SIG_DFL);
				signal(SIGUSR1,SIG_DFL);
				signal(SIGTERM,SIG_DFL);
				exit(error);
}

// Initialize file and allocate buffer
int initFile(const char *filename){
    			// Set signal handlers
				signal(SIGINT,signal_func);
				signal(SIGALRM,signal_func);
				signal(SIGUSR1,signal_func);
				signal(SIGUSR1,signal_func);
				signal(SIGTERM,signal_func);

    			// Open file in read-only mode
				fd = open(filename,O_RDONLY );
				if(fd < 0){
								LOGERR("error open file:%d\n",errno);
								quit(-1);
				}

    			// Get file size
				lseek(fd,(size_t)0,SEEK_SET);
				int len = lseek(fd,(size_t)0,SEEK_END);
				if(len < 0){
								LOGERR("lseek error:%d\n",errno);
								quit(-1);
				}
				totallen = (size_t)len;
								
    			// Calculate buffer size padded to 8-byte blocks for XOR
				size_t filebuflen = ((totallen + sizeof(key) - 1) / sizeof(key)) * sizeof(key);
				bufflen = filebuflen + sizeof(key) + 2*sizeof(totallen);
				// Allocate buffer to hold total length prefix + encrypted data + key + original length
				buff = malloc(bufflen);

    			// Setup buffer: [length][data][key][length]
				*((size_t *)buff) = filebuflen + sizeof(key) + sizeof(totallen);
				fileBuf = buff + sizeof(totallen); 
				*((uint64_t *)(fileBuf + filebuflen)) = key;
				*((size_t *)(fileBuf + filebuflen + sizeof(key))) = totallen;
				return 0;
}

// Create threads and encrypt file data in parallel
int getData(int maxThreadCount){
				pthread_attr_t 	attr;
				struct thread_info *threads; 
				int res = pthread_attr_init(&attr);
				if( res != 0)
				{
								LOGERR("error create pthread attr.\n");
								quit(-1);
				}
				int threadCount = maxThreadCount;
				int blockCount = (totallen + sizeof(key) - 1) / sizeof(key);
				if(threadCount > blockCount){
								threadCount = blockCount;
				}
				int blockPerThread = (blockCount + threadCount - 1) / threadCount;
				size_t sizePerThread = (size_t)(sizeof(key) * blockPerThread);
				blocklen = sizePerThread;
				threads = calloc(threadCount,sizeof(struct thread_info));
				
    			// Create threads
				size_t offset = 0;
				for(int i = 0; i < threadCount ; i++){
								pthread_t thread_id;
								//work_thread(offset);
								threads[i].offset = offset;
								res = pthread_create(&threads[i].tid,&attr,&work_thread,(void *)(threads+i));
								if(res != 0){
												LOGERR("create work thread error.\n");
												quit(-1);
								}else{
												LOGERR("work thread %ld created.\n",thread_id);
								}
								offset += sizePerThread;
				}
				pthread_attr_destroy(&attr);

				// Join all threads
				for(int i = 0; i < threadCount; i++){
								res = pthread_join(threads[i].tid,NULL);
				}
				free(threads);
}

// Helper function to print binary data in a formatted style (debugging)
void printbindata(char *p,int len){
				int off = 0;
				while(len > 0){
								for(int i = 0; i < 16 && len > 0; i++){
												unsigned char mask = 0x80;
												for(int j = 0; j < 8; j++){
																if(mask & p[off]){
																				LOGERR("1");
																}else{
																				LOGERR("0");
																}
																mask = mask >> 1;
												}
												LOGERR(" ");
												len--;
												off++;
								}
								LOGERR("\n");
				}
}

// Sends data over the socket
int SendData(int sock,const char *buf,int size){
				int sendByte = size;
				const char *sendBuf = buf;
				while(sendByte){
								int n = write(sock,sendBuf,sendByte);
								if(n < 0 && (errno == EINTR || errno == EAGAIN)){
												LOGERR("write socket %d return wait buf",sock);
												continue;
								}else if(n < 0){
												LOGERR("write socket %d return %d errno:%d\n",sock,n,errno);
												return -1;
								}else if(n == 0){
												LOGERR("socket closed by server.\n");
												return -1;
								}
								sendBuf += n;
								sendByte -= n;
				}
				return 0;
}
int main(int argc, const char *argv[]) {
				uint16_t server_port;
				int sock;
				struct sockaddr_in server;
				int res;
				int threadcount = 0;
				sigset_t origMask;

				// Validate arguments: client serveraddr serverport filename key threadcount
				if(argc < 6){
								LOGERR("Usage: client serveraddr serverport filename key threadcount\n");
								quit(-1);
				}
				threadcount = atoi(argv[5]);
				if(threadcount <= 0){
								threadcount = 1;
				}
				
    			// Parse key (as number or string)
				key = atol(argv[4]);
				if(key == 0 || key == ULONG_MAX){
								char *pkey = (char *)(&key);
								for(int i = 0; i < strlen(argv[4]) && i < sizeof(key); i++){
												pkey[i] = argv[4][i];
								}
				}
				
    			// Initialize file, allocate buffers, set up file info
				initFile(argv[3]);

    			// Mask signals before creating threads
				mask_signal(&origMask);

			    // Encrypt file using threads
				getData(threadcount);

    			// Parse and validate server port number
				server_port = (uint16_t)atoi(argv[2]);
				if(server_port == 0 || server_port >= 65535){
								LOGERR("error port number, should in [1,65535]\n");
								return -1;
				}

				// Setup server address struct for TCP connection
				server.sin_family = AF_INET;
				server.sin_port = htons(server_port);
				server.sin_addr.s_addr = inet_addr(argv[1]);
				// Create TCP socket
				if((sock = socket(AF_INET,SOCK_STREAM,0)) < 0){
								LOGERR("error coundn't create socket. \n");
								return -1;
				}
				// Connect to server
				res = connect(sock,(struct sockaddr *)&server,sizeof(server));
				if(res < 0){
								LOGERR("can't connect server.\n");
								return -1;
				}
				int bufLen = bufflen;
				char *buf = buff;

    			// Send encrypted buffer to server
				if(SendData(sock,buf,bufLen) != 0){
								LOGERR("write to server error.");
								quit(-1);
				}

    			// Restore original signal mask
				pthread_sigmask(SIG_SETMASK,&origMask,NULL);

    			// Read server acknowledgment message
				const char *receipt="Received";
				bufLen = strlen(receipt);
				int recvbyte = 0;
				while(bufLen > recvbyte){
								int n = read(sock,buff + recvbyte,100-recvbyte);
								if(n < 0){
												LOGERR("receive from server error\n");
												quit(-1);
								}else if(n == 0){
												LOGERR("read return:%d %d\n",n,recvbyte);
												break;
								}
								recvbyte += n;
				}

    			// Null-terminate and compare the response
				buff[bufLen]='\0';
				// Check if acknowledgment matches expected "Received"
				if(strcmp(receipt,buf) == 0){
								LOGERR("process success.\n");
				}else{
								LOGERR("server feedback fail.\n");
				}
				quit(0);
				return 0;
}

