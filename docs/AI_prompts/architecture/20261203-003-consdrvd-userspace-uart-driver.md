# 用户态串口/控制台驱动 `consdrvd` 迁移与中断移交

- **日期**：2026-12-03
- **作者**：ffbecn
- **工具**：Antigravity CLI
- **模型**：Gemini 4

## 任务说明

在 PR #12 抽离内核极简 `early_uart` 与 PR #11 落地用户态设备 MMIO 映射（`dvmmap`）的基础上，将原内核串口与控制台驱动（`uart.c`、`console.c`）完整迁出至用户态常驻驱动 `/boot/consdrvd`（打包进 `initramfs`），并完成双架构（RISC-V / LoongArch64）适配：
1. 在 `ipc.c` 提取纯泛型内核客户端 RPC 原语（`ipc_kcall_grant`、`ipc_cap_retain_send`）与多核 IPI 唤醒，保持 IPC 层零驱动/文件系统耦合；
2. 删除 `uart.c` 与 `console.c`，保留 `early_uart.c` 兜底早期打印与 `panic()`，放开双架构 PLIC / LS7A APIC+EXTIOI 与 `irq.c` 对 `UART0_IRQ` 的控制权交由 `consdrvd`；
3. 新增平台无关共享 ABI（`devdrv.h` / `cons_abi.h`）、`devinfo`/`dev_register`/`procdump` 系统调用与薄代理 `cons_proxy.c`，确保 `consdrvd` 与 `early_uart_putc` 并发写 `THR` 时 16 字节 TX FIFO 安全不溢出；
4. 由 `/boot/init` 通过 `fork() + exec("/boot/consdrvd")` 启动、握手注册并支持崩溃自动重启，配套 `constest` 专项验证与双架构回归测试。

## Prompt

~~~text
/plan 开始做用户态串口驱动 `consdrvd`，把原来内核的uart.c、console.c 迁出去，保留early_uart做启动和内核panic的兜底，让内核把UART0的中断处理职责交给consdrvd,先做规划

注意一下uart和early_uart并发的问题，可能同时写THR还有就是代码尽量干净优雅，diff尽量少一些，注意适配双架构，先由 /boot/init 通过 fork() + exec("/boot/consdrvd") 启动与崩溃重启
~~~
