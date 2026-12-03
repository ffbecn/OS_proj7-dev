#ifndef _KERNEL_CONS_ABI_H_
#define _KERNEL_CONS_ABI_H_

// Console driver IPC opcodes (placed in ipc_request_msg.tag).
#define CONS_OP_PING   1ULL  // Readiness handshake -> status = 0
#define CONS_OP_READ   2ULL  // data[0]=n, grant[0]=W -> status = bytes read / <0
#define CONS_OP_WRITE  3ULL  // data[0]=n, grant[0]=R -> status = bytes written / <0

// Async notification bit bound to UART0_IRQ via irq_bind().
#define CONS_IRQ_BIT   (1ULL << 0)

#endif // _KERNEL_CONS_ABI_H_
