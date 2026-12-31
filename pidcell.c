#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h> //definition of O_ constants
#include <linux/sched.h>
#include <linux/types.h>
#include <linux/limits.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <string.h>
#include <unistd.h>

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
	int outp_fd[2];
	int inp_fd[2];
	char* outp_buffer;
	char* inp_buffer;
	size_t buffer_size;
	ssize_t bytes_read;
};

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

void add_nonblocking_to_fd(int fd) {
  //add non-blocking to the fd. first one reads the existing flags, second line adds O_NONBLOCK
  int flags = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int setup_epoll(int read_fd, int pidfd) {
  int epoll_fd;
  //create epoll event filter for the pipe
  struct epoll_event evt = {0};
  evt.events = EPOLLIN ;
  evt.data.fd = read_fd;

  epoll_fd = epoll_create1(EPOLL_CLOEXEC);
  if(epoll_ctl(epoll_fd, EPOLL_CTL_ADD, read_fd, &evt) == -1) {
    perror("epoll_ctl: add");
    exit(-1);
  }

  evt.data.fd = pidfd;

  if(epoll_ctl(epoll_fd, EPOLL_CTL_ADD, pidfd, &evt) == -1) {
    perror("epoll_ctl: add");
    exit(-1);
  }
  return epoll_fd;
}

int child_proc(void) {
  printf("Hello world from the child\n");

  sleep(2);
  return 0;
}

int main(int argc, char *argv[]) {
  pid_t child_pid;
  int status;
  pid_t arg_pid = 0;

  struct basic_pipe ppe = create_pipe(BUFFER_SIZE);
 
  struct clone_args args = {
	  .flags = CLONE3_FLAGS,
	  .exit_signal = SIGCHLD,
	  .pidfd = (__u64)&arg_pid
  };

  child_pid = syscall(SYS_clone3, &args, sizeof(args));

  //need to use dup2? and pipes to communicate between child and parent process.
  if (child_pid == -1) {
    perror("clone3 failed");
    return 1;
  } else if (child_pid == 0) {
	
    //child process time
	setup_child_pipe(&ppe, USE_STDOUT | USE_STDERR);
    int rc = child_proc();
    exit(rc);
  } else {
    //parent trap time
    printf("Parent pid is %d\n", getpid());
    printf("child pid is %d\n", child_pid);
	printf("child arg_pid is %d\n", arg_pid);
	
	close(ppe.outp_fd[PIPE_WRITE]);

    if((*(pid_t*)args.pidfd) > 0) {
      //docs say to use epoll or something here
      printf("waiting time\n");
	  
	  add_nonblocking_to_fd(ppe.outp_fd[PIPE_READ]);
	  
      int epoll_fd = setup_epoll(ppe.outp_fd[PIPE_READ], arg_pid);
	  
      struct epoll_event events[2];
      bool child_ready = false;
      while(child_ready == false) {
        int n = epoll_wait(epoll_fd, events, 2, -1);
		printf("events: %d\n", n);
        for(int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
			if (fd == ppe.outp_fd[PIPE_READ]) {
				parent_read_pipe(&ppe);
			} else {
				siginfo_t info = {0};
				child_ready = true;
				if(waitid(P_PIDFD, arg_pid, &info, WEXITED) == -1) {
					perror("waitid");
				} else { 
					printf("Child exited with status %d\n", info.si_status);
				}
				epoll_ctl(epoll_fd, EPOLL_CTL_DEL, arg_pid, NULL);
				close(arg_pid);
			}
        }
      }
	  

    }
  }
  return 0;
}
