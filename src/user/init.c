// init: The initial user-level program

#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/spinlock.h"
#include "kernel/sleeplock.h"
#include "kernel/fs.h"
#include "kernel/file.h"
#include "kernel/ipc.h"
#include "kernel/cons_abi.h"
#include "user/user.h"
#include "kernel/fcntl.h"

#define CAP_CTRD   0
#define PERM_READ  (1UL << 0)

char *argv[] = { "sh", 0 };

static int
start_consdrvd(void)
{
  int ep = ipc_ep_create();
  if(ep < 0)
    return -1;

  int srv_cap = ipc_cap_mint(ep, CAP_R, 0);
  int cli_cap = ipc_cap_mint(ep, CAP_W, 0);
  if(srv_cap < 0 || cli_cap < 0){
    if(srv_cap >= 0) ipc_close(srv_cap);
    if(cli_cap >= 0) ipc_close(cli_cap);
    ipc_close(ep);
    return -1;
  }

  int pid = fork();
  if(pid < 0){
    ipc_close(srv_cap);
    ipc_close(cli_cap);
    ipc_close(ep);
    return -1;
  }
  if(pid == 0){
    ipc_close(ep);
    ipc_close(cli_cap);
    // Ensure consdrvd never inherits console FDs (prevents self-IPC deadlock).
    close(0);
    close(1);
    close(2);
    char cap_str[4];
    int n = 0;
    if(srv_cap >= 10)
      cap_str[n++] = '0' + (srv_cap / 10);
    cap_str[n++] = '0' + (srv_cap % 10);
    cap_str[n] = 0;
    char *cargv[] = { "consdrvd", cap_str, 0 };
    exec("/boot/consdrvd", cargv);
    exit(1);
  }

  ipc_close(srv_cap);
  ipc_close(ep);

  // Wait until consdrvd completes dvmmap + irq_bind + irq_enable + IER setup.
  struct ipc_request_msg req;
  struct ipc_reply_msg resp;
  memset(&req, 0, sizeof(req));
  req.tag = CONS_OP_PING;
  if(ipc_call(cli_cap, &req, &resp) != EIPC_OK || resp.status != 0){
    ipc_close(cli_cap);
    kill(pid);
    return -1;
  }

  if(dev_register(CONSOLE, cli_cap) < 0){
    ipc_close(cli_cap);
    kill(pid);
    return -1;
  }
  ipc_close(cli_cap);
  return pid;
}

static void
start_ctrd_daemon(void)
{
  int ep = ipc_ep_create();
  if(ep < 0){
    printf("init: ipc_ep_create failed\n");
    return;
  }

  // 派生只读接收能力给 ctrd 守护进程
  int srv_cap = ipc_cap_mint(ep, CAP_R, 0);
  int pid = fork();
  if(pid < 0){
    printf("init: fork ctrd failed\n");
    ipc_close(srv_cap);
    ipc_close(ep);
    return;
  }
  if(pid == 0){
    ipc_close(ep); // 守护进程不能保留全权主能力
    char cap_str[4];
    cap_str[0] = '0' + srv_cap;
    cap_str[1] = 0;
    char *dargv[] = { "ctrd", cap_str, 0 };
    exec("ctrd", dargv);
    printf("init: exec ctrd failed\n");
    exit(1);
  }
  ipc_close(srv_cap);

  // 把降权后的只读客户端能力精准落到槽位 0
  int tmp_grant = ipc_cap_mint(ep, CAP_W | CAP_GRANT, 0);
  ipc_close(ep); // 释放槽位 0，并丢弃全权主能力
  int cli_cap = ipc_cap_mint(tmp_grant, CAP_W, PERM_READ);
  ipc_close(tmp_grant);

  if(cli_cap != CAP_CTRD)
    printf("init: warning: ctrd client cap landed on %d instead of %d\n",
           cli_cap, CAP_CTRD);
}

int
main(void)
{
  int pid, wpid, cons_pid;

  cons_pid = start_consdrvd();
  if(cons_pid < 0)
    exit(1);

  if(open("console", O_RDWR) < 0){
    mknod("console", CONSOLE, 0);
    open("console", O_RDWR);
  }
  dup(0);  // stdout
  dup(0);  // stderr

  start_ctrd_daemon();

  for(;;){
    if(cons_pid < 0)
      cons_pid = start_consdrvd();
    printf("init: starting sh\n");
    pid = fork();
    if(pid < 0){
      printf("init: fork failed\n");
      exit(1);
    }
    if(pid == 0){
      exec("sh", argv);
      printf("init: exec sh failed\n");
      exit(1);
    }

    for(;;){
      // this call to wait() returns if the shell exits,
      // consdrvd exits, or a parentless process exits.
      wpid = wait((int *) 0);
      if(wpid == cons_pid){
        // Console driver exited; respawn and re-register immediately.
        cons_pid = start_consdrvd();
      } else if(wpid == pid){
        // the shell exited; restart it.
        break;
      } else if(wpid < 0){
        printf("init: wait returned an error\n");
        exit(1);
      } else {
        // it was a parentless process; do nothing.
      }
    }
  }
}
