#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "constants.h"
#include "pipe.h"

struct basic_pipe create_pipe(int buffer_size) {
  struct basic_pipe ppe = {0};
  ppe.buffer_size = buffer_size;
  if(pipe2(ppe.outp_fd, O_CLOEXEC) < 0) { 
    perror("pipe2 outp"); 
    _exit(EXIT_FAILURE); 
  }
  
  if (pipe2(ppe.inp_fd, O_CLOEXEC) < 0) {
    perror("pipe2 inp");
    _exit(EXIT_FAILURE); 
  }
  
  ppe.outp_buffer = (char*) malloc(ppe.buffer_size);
  if(!ppe.outp_buffer) {
    perror("outpipe malloc");
    _exit(EXIT_FAILURE); 
  }
  
  ppe.inp_buffer = (char*) malloc(ppe.buffer_size);
  if(!ppe.inp_buffer) {
    perror("inpipe malloc");
    _exit(EXIT_FAILURE); 
  }
  
  return ppe;
}

void setup_child_pipe(struct basic_pipe* ppe, int flags) {
  if((flags & USE_STDOUT) == 1) {
    if(dup2(ppe->outp_fd[PIPE_WRITE], STDOUT_FILENO) == -1) {
      perror("dup2 stdout");
      _exit(EXIT_FAILURE);
    }
  }
  
  if((flags & USE_STDERR) == 1) {
    if (dup2(ppe->outp_fd[PIPE_WRITE], STDERR_FILENO) == -1) {
      perror("dup2 stderr");
      _exit(EXIT_FAILURE);
    }
  }
  
  if ((flags & USE_STDIN) == 1) {
    if(dup2(ppe->inp_fd[PIPE_READ], STDIN_FILENO) == -1) {
      perror("dup2 stdin");
      _exit(EXIT_FAILURE);
    }
  }

  //child doesn't need these. This only closes them on the child side.
  close(ppe->outp_fd[PIPE_READ]);
  close(ppe->outp_fd[PIPE_WRITE]);
  close(ppe->inp_fd[PIPE_WRITE]);
}

void parent_read_pipe(struct basic_pipe* ppe) {
  while(1) {
    ppe->bytes_read = read(ppe->outp_fd[PIPE_READ], ppe->outp_buffer, ppe->buffer_size-1);
    
    if (ppe->bytes_read < 0) {
      if(errno == EINTR || errno == EAGAIN) {
        continue;
      } else {
        perror("parent read");
        exit(-1);
      }
    } else if (ppe->bytes_read == 0) {
      break;
    } else {
      ppe->outp_buffer[ppe->bytes_read] = '\0';
      printf("Parent received output from child: %s\n", ppe->outp_buffer);
    }
  }
  close(ppe->outp_fd[PIPE_READ]);
}