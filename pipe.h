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

struct basic_pipe create_pipe(int buffer_size);
void setup_child_pipe(struct basic_pipe* ppe, int flags);
void parent_read_pipe(struct basic_pipe* ppe);