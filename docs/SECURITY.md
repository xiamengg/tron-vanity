# 安全说明（SECURITY）

## 设计目标

本工具的目标是：**在没有网络、没有遥测、没有回传的前提下**，用 GPU 生成 TRON 靓号地址。

## 关键保证

1. **无网络代码**
   - 最终 exe 导入表只有 UCRT + KERNEL32；OpenCL 与 bcrypt 通过 `LoadLibraryA` 动态加载；
   - 没有 winsock / wininet / winhttp / libcurl，字符串中没有 http(s) 地址或上传参数；
   - 可以断网运行验证。
2. **随机性**
   - 每轮启动用 Windows `BCryptGenRandom` 生成 256 位基数；
   - 基数不打印、不保存、不写入任何文件；每次运行互不相关。
3. **CPU 复核**
   - 每个 GPU 候选都会用独立实现的 secp256k1/Keccak/Base58Check 重新推导地址；
   - 只有地址一致且满足目标模式才会写入结果；
   - GPU 内核极罕见误算产生的假命中会被丢弃并打印 `[warn] found candidate but CPU verification failed`。
4. **结果落盘**
   - 默认按类型写 `*地址.txt`（exe 同目录）；
   - 写入失败自动改存到 `%TEMP%	ron-vanity_found.txt`，避免丢命中；
   - 每行都带生成时间，方便追溯。

## 如何自行验证

`@powershell
# 1) 下载后核对哈希（哈希见 Release / SHA256SUMS.txt）
Get-FileHash .	ron-vanity.exe -Algorithm SHA256

# 2) 查看导入表（需 Visual Studio 或任意 PE 工具）
dumpbin /imports .	ron-vanity.exe

# 3) 断网运行
#    拔掉网线/关闭 Wi-Fi，程序仍应正常工作
`@

## 已知限制

- 不支持跨进程断点续跑（刻意不保存随机基数）；
- 未签名 exe，SmartScreen 可能提示；
- 依赖显卡厂商的 OpenCL 运行时；驱动异常可能导致错误命中（会被 CPU 复核拦截）；
- 结果文件是明文私钥，使用者需自行加密保存。

## 报告问题

如果发现安全问题，请通过 GitHub Issue 反馈，不要在 Issue 中附带任何真实私钥或地址结果。
