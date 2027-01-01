#define STACK_SIZE (1024 * 1024)
#define BUFFER_SIZE 4096

#define USE_STDOUT 1
#define USE_STDERR 2
#define USE_STDIN  4

#define PIPE_READ  0
#define PIPE_WRITE 1

#define CLONE3_FLAGS CLONE_PIDFD | CLONE_NEWPID | CLONE_NEWNET | CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWIPC | CLONE_NEWCGROUP


//bidirectional pipe 
struct basic_pipe {
  int     outp_fd[2];
  int     inp_fd[2];
  char*   outp_buffer;
  char*   inp_buffer;
  size_t  buffer_size;
  ssize_t bytes_read;
};

typedef struct basic_pipe bpipe;

typedef int nsfd;