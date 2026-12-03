# 双架构极简 `early_uart` 抽离设计与实现

- **日期**：2026-12-03
- **作者**：ffbecn
- **工具**：Antigravity CLI
- **模型**：Gemini 4

## 任务说明

为后续将完整串口/控制台驱动（`uart.c` + `console.c`）迁往用户态常驻服务 `consdrvd` 做前置解耦，在保持现有内核串口与控制台驱动零改动的前提下，抽离双架构通用的极简轮询 `early_uart` 兜底模块：
1. 在双架构 HAL（`src/kernel/hal.c` 与 `src/kernel/arch/loongarch/hal.c`）提供 `hal_early_uart_base()`，LoongArch64 通过 `entry.S` 已启用的 `DMWIN1` 强序非缓存窗口（`MAT=0`）访问 `UART0`，RISC-V 在分页前后均访问 `UART0` 恒等地址；
2. 新增无锁、仅发送（TX-only）、纯轮询、零中断依赖的 `src/kernel/early_uart.c`（`early_uart_init` / `early_uart_putc` / `early_uart_puts`），遵守 `TRAP-14` 永不触碰 `RHR`/`IER`/`FCR`/`LCR`/`ISR` 的发送约束；
3. 将 `printf.c`（含 `panic()`）输出直连 `early_uart_putc()`，在 `panic()` 入口补齐 `intr_off()` 与内存屏障，并在 `main.c` 中前置 `early_uart_init()` 使开机横幅在 `consoleinit()` 之前即可独立输出。

## Prompt

~~~text
/plan 我后面要把完整的串口/控制台驱动搬到用户态，现在先在内核里把一个极简的 early_uart 抽出来，专门用来兜底开机早期的打印和 panic，现有的内核串口驱动先别动，两个架构都要适配，先规划一下

内核打印的printf直连early_uart,启动顺序按照你说的就行，简洁优雅的实现，diff要小
~~~
