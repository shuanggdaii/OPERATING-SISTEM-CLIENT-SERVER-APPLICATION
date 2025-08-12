#include<stdlib.h>
#include<stdio.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
typedef int bool;
#define true 1
#define false 0
#define MAX_FILE_NAME_LEN  1024

// Global declarations
pthread_t *thread_pool;
pthread_cond_t cond;
pthread_mutex_t mutex;
int fileSeq = 0;
char saveDir[MAX_FILE_NAME_LEN];

// Structure to hold the work information passed to the worker threads
typedef struct WorkInfoStruct{
    int fd;                       // file descriptor for socket
    char *buf;                    // data buffer
    int bufLen;                   // buffer size
    int dataLen;                  // actual data received
    int expectLen;                // expected data length
    int fileSeq;                  // file sequence number
    void (*work)(struct WorkInfoStruct *);  // pointer to work function
} WorkInfo;

// Prepare the save directory for incoming files
void PrepareFileSave(const char *prefix){

				uint64_t now = (uint64_t )time(NULL);
				getcwd(saveDir,MAX_FILE_NAME_LEN); // get current directory
				sprintf(saveDir+strlen(saveDir),"/data/"); // append /data/
				
				// Make directory command
				char buf[MAX_FILE_NAME_LEN] = "mkdir -p ";
				sprintf(buf+strlen(buf),"%s",saveDir);
				system(buf); // create directory

				sprintf(saveDir + strlen(saveDir),"%s",prefix); // append prefix
}

// append prefix
WorkInfo **ringQueue;
int ringHead;
int ringTail;
int QueueSize;
int threadCount;
bool working = true;
int dec_parall = 0;

// Adds a work item to the queue
bool queueWork(WorkInfo *work){
				pthread_mutex_lock(&mutex);

        		// Queue is full
				if(ringHead == ringTail){
								return false;
				}

				ringQueue[ringHead] = work;
				ringHead = (ringHead + 1)%QueueSize;
				pthread_mutex_unlock(&mutex);
				pthread_cond_signal(&cond); // signal one waiting thread
				return true;
}

// Thread function that runs in each worker thread
void  *worker(void *data){
				while(working){
								pthread_mutex_lock(&mutex);
								while(working && ((ringTail + 1)%QueueSize == ringHead)){
            									// Wait if queue is empty
												pthread_cond_wait(&cond,&mutex);
								}
								ringTail = (ringTail + 1)%QueueSize;
								WorkInfo *work = ringQueue[ringTail];
								ringQueue[ringTail]=NULL;
								work->fileSeq = fileSeq++;
								pthread_mutex_unlock(&mutex);
								work->work(work); // Execute the work
								close(work->fd); // Close the socket
								free(work); // Free work structure
				}
				pthread_exit(NULL);
}

// Initializes and starts the thread pool
void startPool(int poolCount){
				if(poolCount <= 0){
								poolCount = 1;
				}
				thread_pool = calloc(poolCount,sizeof(pthread_t));
				ringQueue = calloc(poolCount+1,sizeof(WorkInfo *));
				ringHead = 0;
				ringTail = poolCount ;
				threadCount = poolCount ;
				QueueSize = poolCount + 1;	
				for(int i = 0; i < threadCount; i++){
								pthread_create(&thread_pool[i],NULL,worker,NULL);
				}
}

// Stops and frees the thread pool
void closePool(){
				for(int i = 0; i < threadCount; i++){
								pthread_join(thread_pool[i],NULL);
				}
				pthread_mutex_destroy(&mutex);
				pthread_cond_destroy(&cond);
				free(thread_pool);
				free(ringQueue);
}
#define MAX_EVENTS 10

//set socket as non block mode
void setNonBlocking(int sock) {
				int flags = fcntl(sock, F_GETFL, 0);
				fcntl(sock, F_SETFL, flags | O_NONBLOCK);
}

// Print binary representation of a buffer
void printbindata(char *p,int len){
				int off = 0;
				while(len > 0){
								for(int i = 0; i < 16 && len > 0; i++){
												unsigned char mask = 0x80;
												for(int j = 0; j < 8; j++){
																if(mask & p[off]){
																				printf("1");
																}else{
																				printf("0");
																}
																mask = mask >> 1;
												}
												printf(" ");
												len--;
												off++;
								}
								printf("\n");
				}
}

// Reads data section from the socket into the work buffer
int ReadSection(WorkInfo *work){
				if(work->expectLen == 0){
								// Read the expected length (size_t) from the socket first
								while(work->dataLen < sizeof(size_t)){
												int n = read(work->fd,work->buf+work->dataLen,sizeof(size_t)-work->dataLen);
												if(n < 0 && (errno == EINTR || errno == EAGAIN)){
																//printf("read socket %d return wait buf",work->fd);
																return 0;
												}else if(n < 0){
																printf("socket %d return %d errno:%d\n",work->fd,n,errno);
																return -1;					
												}else if(n == 0){
																return -1;
												}
												work->dataLen += n;
								}

        						// Interpret the first sizeof(size_t) bytes as expected length of incoming data
								work->expectLen = *((size_t *)work->buf);
								if(work->expectLen <= 0){
												// Invalid length
												printf("socket %d error format.\n",work->fd);
												return -1;
								}
								work->dataLen = 0; 
				}
				size_t datalen = work->expectLen;
				if(work->bufLen <= datalen){
       							 // Buffer too small, resize it
								work->buf = realloc(work->buf,datalen+1);
								work->bufLen = datalen+1;
				}
				// Read until full data is received
				while(work->dataLen < datalen ){
								int n = read(work->fd,work->buf+work->dataLen,datalen - work->dataLen);
								if(n < 0 && (errno == EINTR || errno == EAGAIN)){
												//printf("read socket %d return wait buf",work->fd);
												return 0;
								}else if(n < 0){
												printf("socket %d return %d errno:%d\n",work->fd,n,errno);
												return -1;					
								}else if(n== 0)
								{
												return -1;
								}
								work->dataLen += n;
				}
				work->buf[datalen] = '\0';
				return datalen; // return number of bytes read
}

// Sends a simple receipt acknowledgment to client
int sendReceipt(WorkInfo *work){
				char receipt[100]="Received";
				int sendByte  = 0;
				while(sendByte < strlen(receipt)){
								int n = write(work->fd,receipt+sendByte,strlen(receipt)-sendByte);
								if(n < 0 && (errno == EINTR || errno == EAGAIN)){
												//printf("read socket %d return wait buf",work->fd);
												continue;
								}else if(n < 0){
												printf("socket %d return %d errno:%d \n",work->fd,n,errno);
												return -1 ;					
								}else if(n == 0){
												return -1;
								}
								sendByte += n;
				}
				return 0;
}

// Linked list node for storing output data chunks
typedef struct OutputNode
{
				char *data;
				size_t size;
				struct OutputNode *next;
}Node;

// Allocate and initialize a new output node
Node * getNode()
{
				Node *p = malloc(sizeof(Node));
				p->data = NULL;
				p->size = 0;
				p->next = NULL;
				return p;
}

// Free a linked list node and its data buffer
void freeNode(Node *p){
				if(p->data){
								free(p->data);
				}
				free(p);
}

// Data structure for passing decryption info to threads
typedef struct 
{
		    pthread_t tid;   // thread ID
    		char *input;     // input buffer to decrypt
   			Node *output;    // output node for decrypted data
    		char *pKey;      // key buffer for XOR operation
    		size_t size;     // size of input
    		size_t keySize;  // size of key
}DecDataType;

// Free decryption data structure and its output linked list node
void freeDecData(DecDataType *p)
{
				if(p->output){
								freeNode(p->output);
				}
				free(p);
}

// Thread worker function to XOR decrypt a portion of data
void *dec_work(void *data){

				DecDataType *decdata = (DecDataType *)data;
    			// Allocate output buffer for decrypted data
				decdata->output->data = malloc(decdata->output->size);
				for(int i = 0; i < decdata->size; i++){
								// XOR each byte of input with key cycling through key bytes
								*(decdata->output->data + i) = (*(decdata->input+i))^(*(decdata->pKey + (i%decdata->keySize)));
				}
				pthread_exit(NULL);
}

// Receives, decrypts, and saves the incoming file data
void recvFile(WorkInfo *work){
				char dstfileName[2*MAX_FILE_NAME_LEN];

    			// Pointer to key in the received buffer (last bytes)
				char *pKey = work->buf + work->dataLen - sizeof(uint64_t) - sizeof(size_t);
				
				// Pointer to actual encrypted data
				char *pdata = work->buf ;

				// Length of decrypted data to write (read from buffer)
				size_t writeLen = *((size_t *) (work->buf + work->dataLen -  sizeof(size_t)));
				
				// Number of decryption threads to use
				int dec_thread_count = dec_parall;

				// Number of blocks (64-bit uints) in data
				int blockCount = (writeLen + sizeof(uint64_t) - 1)/sizeof(uint64_t);
				
				
				// Adjust thread count if too many threads
				if(dec_thread_count > blockCount){
								dec_thread_count = blockCount;
				}

				// Setup signal mask to block signals during threading
				sigset_t mask,oldmask;
				sigemptyset(&mask);
				sigaddset(&mask, SIGINT);
				sigaddset(&mask, SIGALRM);
				sigaddset(&mask, SIGUSR1);
				sigaddset(&mask, SIGUSR1);
				sigaddset(&mask, SIGTERM);
				pthread_sigmask(SIG_SETMASK,&mask,&oldmask);

				// Calculate blocks and size per thread
				int blockPerThread = (blockCount + dec_thread_count - 1) / dec_thread_count;
				size_t sizePerThread = (size_t)(sizeof(uint64_t) * blockPerThread);
				
				// Allocate array for thread data
				DecDataType *threads = calloc(dec_thread_count,sizeof(DecDataType));
				
				// Initialize thread attributes
				pthread_attr_t  attr;
				int res = pthread_attr_init(&attr);
				if( res != 0)
				{
								return; // thread attr init failed
				}
				size_t offset = 0;
				Node *head = getNode();
				Node *pre = head;

				// Create decryption threads
				for(int i = 0; i < dec_thread_count;i++){
								DecDataType *pthread = &threads[i];
								pthread->input = pdata + offset;//sizePerThread * i;
								pthread->output = getNode();
								pre->next = pthread->output;
								pre = pthread->output;
								pthread->pKey = pKey;
								pthread->size = writeLen - offset;
								if(pthread->size > sizePerThread)
												pthread->size  = sizePerThread;
								pthread->keySize = sizeof(uint64_t);
								pre->size = pthread->size;
								int res = pthread_create(&pthread->tid,&attr,&dec_work,(void *)(pthread));
								if(res != 0){
												printf("create work thread error.\n");
												free(threads);
												return;
								}
								offset += sizePerThread;
				}

				// Destroy thread attributes after use	
				pthread_attr_destroy(&attr);

				// Wait for all decryption threads to complete
				for(int i = 0; i < dec_thread_count; i++){
								res = pthread_join(threads[i].tid,NULL);
				}


 				// Send receipt acknowledgment to client
				if(sendReceipt(work) == 0){
								// Prepare output file name
								sprintf(dstfileName,"%s_%d",saveDir,work->fileSeq);
								FILE *fp = fopen(dstfileName,"wb+");
								pre = head;
								while(pre->next){
												fwrite(pre->next->data,1,pre->next->size,fp);
												pre = pre->next;
								}
							 
								fclose(fp);
				}
				pthread_sigmask(SIG_SETMASK,&oldmask,NULL);

				// Free all thread output buffers
				for(int i = 0; i < dec_thread_count; i++){
								free(threads[i].output);

				}
				free(threads);
}

int main(int argc,const char *argv[]) {
				int server_fd, client_fd, epoll_fd, n;
				struct sockaddr_in address;
				struct epoll_event event, events[MAX_EVENTS];
				uint16_t port = 8005;

				// Validate command line arguments
				if(argc < 5){
								printf("Usage: server port max_conn	dec_parall file_prefix\n");
								return 0;
				}
				port = (uint16_t)atoi(argv[1]);
				int poolcount = atoi(argv[2]);
				if(poolcount < 0){
								poolcount = 2;
				}
				dec_parall = atoi(argv[3]);
				if(dec_parall < 1){
								dec_parall = 1;
				}
				signal(SIGINT,SIG_IGN);
				signal(SIGALRM,SIG_IGN);
				signal(SIGUSR1,SIG_IGN);
				signal(SIGUSR2,SIG_IGN);
				signal(SIGTERM,SIG_IGN);

				// Prepare directory where files will be saved
				PrepareFileSave(argv[4]);
				startPool(poolcount);
				//create the server socket
				server_fd = socket(AF_INET, SOCK_STREAM, 0);
				if (server_fd == -1) {
								perror("Socket creation failed");
								return -1;
				}

				//setting server port and address , address set as any 0.0.0.0
				memset(&address, 0, sizeof(address));
				address.sin_family = AF_INET;
				address.sin_addr.s_addr = INADDR_ANY;
				address.sin_port = htons(port);

				//bind socket
				if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) == -1) {
								perror("Bind failed");
								close(server_fd);
								return -1;
				}

				//start listen
				if (listen(server_fd, 10) == -1) {
								perror("Listen failed");
								close(server_fd);
								return -1;
				}

				// create epoll handle.
				epoll_fd = epoll_create1(0);
				if (epoll_fd == -1) {
								perror("Epoll creation failed");
								close(server_fd);
								return -1;
				}

				// set server socket as non block.
				setNonBlocking(server_fd);

				//add server socket listen event into epoll queue.
				event.data.fd = server_fd;
				event.events = EPOLLIN;
				if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &event) == -1) {
								perror("Epoll ctl failed");
								close(server_fd);
								return -1;
				}


				while (true) {
								// wait for event.
								int event_count = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
								if (event_count == -1) {
												perror("Epoll wait failed");
												close(server_fd);
												return -1;
								}

								for (int i = 0; i < event_count; i++) {
												if (events[i].data.fd == server_fd) {
																//server socker only have accept event.
																client_fd = accept(server_fd, NULL, NULL);
																if (client_fd == -1) {
																				perror("Accept failed");
																} else {
																				WorkInfo *work = malloc(sizeof(WorkInfo));
																				work->fd = client_fd;
																				work->buf = malloc(100); // init as 100 at first. if not enough realloc.
																				work->bufLen = 100;
																				work->dataLen = 0; // no data now.
																				work->expectLen = 0;
																				work->work = &recvFile;
																				setNonBlocking(client_fd);
																				event.data.fd = client_fd;
																				event.data.ptr = (void *)work;
																				event.events = EPOLLIN | EPOLLET;
																				epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &event);
																}
												} else if (events[i].events & EPOLLIN) {
															 
																WorkInfo *work = (WorkInfo *)events[i].data.ptr;
																int ret = ReadSection(work);
																if(ret < 0){
																				printf("socker error. %d\n",errno);
																				epoll_ctl(epoll_fd,EPOLL_CTL_DEL,work->fd,NULL);
																				close(work->fd);
																}
																else if(ret > 0){//read finished remove from epoll event.
																				epoll_ctl(epoll_fd,EPOLL_CTL_DEL,work->fd,NULL);
																				if(!queueWork(work)){
																								printf("can't queue work.\n");
																								close(work->fd); 
																								// work thread pool is all busy , stop provide service.
																								// or we can enlarge the work queuesize .
																				}
																}

												}
								}
				}

				closePool();
				close(server_fd);
				return 0;
}

