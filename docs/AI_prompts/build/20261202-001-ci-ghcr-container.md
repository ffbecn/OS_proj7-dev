# GitHub Actions CI 迁移至 GHCR 预构建容器镜像

- **日期**：2026-12-02
- **作者**：ffbecn
- **工具**：Antigravity CLI
- **模型**：Gemini 4 Neon（High）

## 任务说明

将 `Dockerfile` 改造为 `toolchain` / `dev` 多阶段构建，新增 `.github/workflows/ci-image.yml` 自动构建并推送双架构工具链与 QEMU 镜像至 GHCR，改造 `ci.yml` 与 `full-regression.yml` 直接通过 `container:` 运行 QEMU 测试，彻底消除每次 CI 执行 `apt-get` 或 APT 缓存恢复失败的问题，并移除废弃的 `.github/actions/setup-xv6-toolchain`。

## Prompt

~~~text
优化 GitHub Actions CI 流水线：将交叉编译工具链与 QEMU 等测试依赖预构建为自定义 Docker 镜像并托管至 GHCR，改造现有测试 workflow 直接通过 container 运行，解决每次 CI 执行 `apt-get` 拉包卡死导致 15 分的问题
~~~
