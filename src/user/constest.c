// SPDX-License-Identifier: BSD-2-Clause
//
// Focused verification suite for user-space console driver (consdrvd).
//
// Usage:
//   constest            - run standard I/O, concurrency, and permission tests
//   constest --f5 <pid> - test F5 crash isolation: block on read(0), kill
//                         consdrvd <pid>, verify bounded -1 return and recovery
//

#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/ipc.h"
#include "kernel/devdrv.h"
#include "user/user.h"

static void
fail(const char *msg)
{
  printf("constest: FAIL: %s\n", msg);
  exit(1);
}

static void
test_devinfo_and_security(void)
{
  struct dev_info info;
  memset(&info, 0, sizeof(info));

  if(devinfo(DEV_ID_UART0, &info) != 0)
    fail("devinfo(DEV_ID_UART0) failed");
  if(info.pa == 0 || info.size == 0 || info.irq <= 0)
    fail("devinfo(DEV_ID_UART0) returned invalid fields");
  if(devinfo(999, &info) != -1)
    fail("devinfo(invalid) should fail");
  if(devinfo(DEV_ID_UART0, (struct dev_info *)0) != -1)
    fail("devinfo(NULL) should fail");

  // Unprivileged processes must not hijack console registration, UART0_IRQ,
  // or trigger kernel procdump.
  int ep = ipc_ep_create();
  if(ep < 0)
    fail("ipc_ep_create failed");
  if(dev_register(1, ep) != -1)
    fail("unprivileged dev_register should fail");
  if(irq_bind(info.irq, ep, 1) != EIPC_BUSY)
    fail("hijacking consdrvd UART0_IRQ should return EIPC_BUSY");
  ipc_close(ep);

  if(procdump() != -1)
    fail("unprivileged procdump should fail");
}

static void
test_write_edge_cases(void)
{
  char dummy = 'x';
  if(write(1, &dummy, 0) != 0)
    fail("write(1, valid, 0) != 0");
  if(write(1, (void *)0xdeadbeef000UL, 16) != -1)
    fail("write(1, bad_va, 16) should fail");

  // Lazy sbrk page write (exercises vmfault_proc via ipc_grant_read).
  char *lazy = sbrklazy(4096);
  if(lazy == SBRK_ERROR)
    fail("sbrklazy failed");
  const char *tok = "CT_LAZY_OK\n";
  int tlen = strlen(tok);
  memmove(lazy, tok, tlen);
  if(write(1, lazy, tlen) != tlen)
    fail("lazy page console write failed");

  // Multi-chunk write exceeding consdrvd TX_BUF_SIZE (1024).
  char big[1200];
  memset(big, '.', sizeof(big));
  big[0] = '[';
  big[sizeof(big) - 2] = ']';
  big[sizeof(big) - 1] = '\n';
  if(write(1, big, sizeof(big)) != (int)sizeof(big))
    fail("large console write failed");
}

static void
test_read_edge_and_kill(void)
{
  char buf[16];
  if(read(0, buf, 0) != 0)
    fail("read(0, valid, 0) != 0");

  // Blocked reader killed by parent must exit promptly without wedging consdrvd.
  int pid = fork();
  if(pid < 0)
    fail("fork blocked reader failed");
  if(pid == 0){
    char c;
    int r = read(0, &c, 1);
    exit(r < 0 ? 0 : 2);
  }
  pause(2);
  if(kill(pid) != 0)
    fail("kill blocked reader failed");
  int st = -1;
  if(wait(&st) != pid)
    fail("wait killed reader failed");
}

static void
test_concurrent_writers(void)
{
  const int nkids = 4;
  int pids[4];
  for(int i = 0; i < nkids; i++){
    pids[i] = fork();
    if(pids[i] < 0)
      fail("fork concurrent writer failed");
    if(pids[i] == 0){
      char line[32];
      memset(line, 'A' + i, 24);
      line[24] = '\n';
      for(int j = 0; j < 8; j++){
        if(write(1, line, 25) != 25)
          exit(1);
      }
      exit(0);
    }
  }
  for(int i = 0; i < nkids; i++){
    int st = -1;
    if(wait(&st) < 0 || st != 0)
      fail("concurrent writer child failed");
  }
}

static void
test_f5_crash_recovery(int cons_pid)
{
  int pfd[2];
  if(pipe(pfd) < 0)
    fail("pipe failed");

  int reader = fork();
  if(reader < 0)
    fail("fork f5 reader failed");
  if(reader == 0){
    close(pfd[0]);
    char c;
    int r = read(0, &c, 1);
    write(pfd[1], &r, sizeof(r));
    close(pfd[1]);
    exit(0);
  }
  close(pfd[1]);

  pause(2);
  if(kill(cons_pid) != 0)
    fail("kill consdrvd failed");

  int r = 0;
  if(read(pfd[0], &r, sizeof(r)) != (int)sizeof(r))
    fail("failed to read f5 reader result");
  close(pfd[0]);
  wait(0);

  if(r != -1)
    fail("blocked read(0) did not return -1 on consdrvd exit");

  // Wait for init to respawn consdrvd and re-register console endpoint.
  const char *msg = "constest: F5_RECOVERED\n";
  int mlen = strlen(msg);
  int ok = 0;
  for(int tries = 0; tries < 50; tries++){
    if(write(1, msg, mlen) == mlen){
      ok = 1;
      break;
    }
    pause(1);
  }
  if(!ok)
    exit(2);
  exit(0);
}

int
main(int argc, char *argv[])
{
  if(argc == 3 && strcmp(argv[1], "--f5") == 0){
    test_f5_crash_recovery(atoi(argv[2]));
  }

  test_devinfo_and_security();
  test_write_edge_cases();
  test_read_edge_and_kill();
  test_concurrent_writers();

  printf("constest: ALL_OK\n");
  exit(0);
}
