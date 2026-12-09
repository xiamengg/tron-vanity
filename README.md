# tron-vanity

干净、可审计的 TRON（波场）GPU 靓号地址生成器（Windows x64 + OpenCL）。

- 支持：尾号 N 连（6A / 7A / 8A / 9A / 10A+）、顺子、前后缀、高仿、自定义匹配
- **连号模式会同时检测同长度的 Base58 升序顺子**（例如跑 7A 时也会输出 7 位顺子）
- **没有任何网络代码**：不联网、不上报、不回传私钥（可断网运行，导入表仅 UCRT + KERNEL32）
- 私钥基数来自 Windows CSPRNG（BCryptGenRandom），每次启动随机、不打印、不落盘
- **每个 GPU 候选都会在 CPU 上独立复算校验**后才写入结果，防止内核极罕见误算
- 结果按命中类型自动分文件保存，每行带生成时间
- OpenCL：NVIDIA / AMD / Intel 均可，不需要 CUDA Toolkit

> 本仓库只包含**源码和脚本**，不包含 exe、不包含任何私钥/地址结果。
> 预编译 Windows exe 请见 GitHub Releases（如有）；也可以按下方步骤自行构建。

## 快速开始

### 方式 A：使用 Release（推荐）

1. 下载 Release 里的 Windows 包并解压（例如 `tron-vanity-windows.zip`）；
2. 双击 `生成6A+地址.bat`（或 7A/8A/9A/10A/顺子/高仿/自定义脚本）；
3. 命中会自动保存到程序所在目录，按类型分文件；
4. 校验结果：先 `npm install`，再双击 `校验输出.bat`（或 `node verify_all.mjs .`）。

### 方式 B：从源码构建

要求：

- Windows 10/11 x64
- [Zig](https://ziglang.org/download/) 0.14.x（加入 PATH，或设置环境变量 `ZIG` 指向 `zig.exe`）
- 显卡驱动自带 OpenCL 1.2+ 运行时（NVIDIA/AMD/Intel 驱动均可）

`@powershell
set ZIG=C:\zig\zig.exe
powershell -ExecutionPolicy Bypass -File .\build.ps1
copy build\tron-vanity.exe .
`@

构建产物是 `build\tron-vanity.exe`。把它复制到仓库根目录（与 `.bat` 同级）即可双击使用。
更完整的发布打包可用 `make_release.ps1`（会生成干净的 release 目录/zip，不会带入任何结果文件）。

## 使用

`@
tron-vanity.exe --mode lianhao --hou 6
tron-vanity.exe --mode shunzi  --hou 6
tron-vanity.exe --mode match --file address.txt --qian 3 --hou 4
tron-vanity.exe --mode match --prefix TAb --suffix xyz
tron-vanity.exe --mode match --prefix "" --suffix abcde
`@

参数：

| 参数 | 说明 |
|---|---|
| `--mode lianhao / shunzi / match` | 模式：连号 / 顺子 / 前后缀匹配 |
| `--hou N` | 连号/顺子模式：尾号匹配位数；match 模式：后缀位数 |
| `--qian N` | match 模式：前缀位数 |
| `--file FILE` | match 模式：目标地址模板文件（一行一个，`?` 为通配符） |
| `--prefix STR` / `--suffix STR` | match 模式：直接指定前后缀（`?` 通配） |
| `--device N` | 选择第 N 块 GPU（默认 0） |
| `--inverse-size N` | 内核批处理参数，默认 255（一般不用改） |
| `--inverse-multiple N` | 每轮搜索点数 = inverse-size × N，默认 4096（越大越快越占显存） |
| `--local N` | OpenCL local work size，默认 64 |
| `--batch N` | 主机同步前排队轮数，默认 16 |
| `--output FILE` | 可选：让所有命中写入同一个文件（默认不指定，按类型分文件） |
| `--max-hits N` | 命中 N 条后停止（0 = 不限） |
| `--list` | 列出可用 GPU |
| `--help` | 帮助 |

### 结果文件

默认位置：`tron-vanity.exe` 所在目录；文件不存在会自动创建并追加。

| 实际命中 | 保存文件 |
|---|---|
| 6 位连号、尾字符是数字 / 字母 | `6A数字地址.txt` / `6A字母地址.txt` |
| 连号模式同时命中的 N 位顺子 | `N位顺子地址.txt`（按实际位数） |
| 7A / 8A / 9A / 10A 及以上 | 同理 `7A数字地址.txt`、`8A字母地址.txt` … 位数自动递增 |
| N 位顺子 | `N位顺子地址.txt` |
| 高仿模式（`--file`） | `高仿地址.txt` |
| 自定义前后缀 | `自定义地址.txt` |

- 分类依据是**实际命中地址**（例：跑 `--hou 6` 但出了 8A，会存到 `8A…地址.txt`）；
- **连号模式同时找顺子**：`--mode lianhao --hou 7` 既找 7A，也会检测 7 位顺子并写入 `7位顺子地址.txt`（出现 8 位顺子则写 `8位顺子地址.txt`）；顺子定义与 `--mode shunzi` 一致（Base58 字母表序号升序连续）。
- 每行格式：`Key: <64位十六进制私钥>  Address: <T 开头地址>  生成时间: YYYY-MM-DD HH:MM:SS`；
- 指定 `--output found.txt` 时恢复“全部写到一个文件”的模式；
- 旧版生成的 `found.txt` 只是历史文件，新版默认不写它；
- 每次命中会在控制台显示生成时间；程序启动/退出会显示结果目录；
- 若目标目录写入失败，会自动改存到 `%TEMP%\tron-vanity_found.txt`（并在控制台提示），不会丢命中；
- 运行期间会持续更新 `运行状态.txt`（每 5 秒记录 round / speed / hits），可用来判断程序是否真的在计算。

> ⚠️ **私钥安全**：结果文件里是明文私钥。只保存在可信/离线机器，及时加密备份，不要上传网盘、聊天软件或 Git 仓库。分享程序时只分享 Release 包或 exe，不要分享运行目录。

## 命中概率与性能

以 RTX 5070 Ti Laptop ≈200 MH/s 为例：

| 目标 | 概率 | 平均耗时 |
|---|---|---|
| 6A | 1/58^5 ≈ 1/6.6e8 | 约 3–4 秒 |
| 7A | 1/58^6 ≈ 1/3.8e10 | 约 3 分钟 |
| 8A | 1/58^7 ≈ 1/2.2e12 | 约 3 小时 |
| 9A | 1/58^8 ≈ 1/1.3e14 | 约 7 天 |
| 10A | 1/58^9 ≈ 1/7.4e15 | 约 1 年（不建议实际等待） |
| 顺子 N 位 | 约 1/58^(N-1) | 与 N 连号同量级 |

速度与 `--inverse-multiple` 相关（RTX 5070 Ti Laptop 实测）：1024 ≈100 MH/s，2048 ≈150 MH/s，4096 ≈210 MH/s，8192 ≈230 MH/s，16384 ≈230 MH/s（显存约 800 MB）。显存 4GB 以上建议 4096–8192，显存充足可用 16384。以上为参考值，不同显卡/散热/驱动差异较大。

## 支持的显卡

- NVIDIA GTX 900 及以后（Maxwell/Pascal/Turing/Ampere/Ada/Blackwell）
- AMD Radeon（GCN/RDNA，安装 AMD 驱动自带 OpenCL 运行时）
- Intel Arc / 核显（安装 Intel 驱动 OpenCL 运行时）

程序通过系统 `OpenCL.dll` 运行；`--list` 查看设备，`--device N` 选择。每次进程只使用一张 GPU；多卡可复制多份程序目录分别指定 `--device`（输出到不同目录，避免并发写同一文件）。不需要 CUDA Toolkit。

## 安全设计与自行验证

1. **无网络代码**：最终 exe 的导入表只有 UCRT + KERNEL32（OpenCL/bcrypt 通过 LoadLibrary 动态加载），没有 winsock/wininet/winhttp/libcurl；字符串中没有 http(s) 地址或上传参数。可断网运行；也可用 `dumpbin /imports tron-vanity.exe` 或 PE 工具自查。
2. **CSPRNG 随机基数**：每次启动用 BCryptGenRandom 生成 256 位基数并 reduce mod n，不打印、不保存。
3. **CPU 复核每个命中**：用独立实现的 secp256k1 + Keccak-256 + Base58Check 重新推导地址，只有完全一致且满足模式才输出。
4. **异步控制台输出**：控制台打印被阻塞（如中文 Windows 下鼠标选中文字）不会暂停 GPU 计算。
5. **心跳与兜底**：`运行状态.txt` 每 5 秒记录状态；写入失败自动改存到 `%TEMP%\tron-vanity_found.txt`。
6. **缓存说明**：首次运行会在 exe 同目录生成 `precomp.bin`（522,240 字节的 secp256k1 预计算表缓存，不含私钥），可删除，会自动重建。
7. **不做断点续跑**：每次启动使用新的随机基数，不保存基数（安全优先）。

> 说明：GPU 内核（profanity 系数学）在极罕见的输入上可能出现点运算边界错误，产生“假命中”；本工具会在 CPU 复核时丢弃并打印 `[warn] found candidate but CPU verification failed`。这是正常的保护行为，不是程序错误。如果该警告每分钟出现多次，请检查显卡是否超频/降压不稳定。

## 独立校验

`@powershell
npm install
node verify_all.mjs .
# 或针对单个文件：
node verify.mjs found.txt lianhao 6
`@

`verify_all.mjs` 会逐条用 @noble/secp256k1 重新推导地址，并检查文件名的“几A/字母数字/顺子”分类是否与地址一致。

## 仓库结构

`@
.
├─ src/                  C++ host（OpenCL 动态加载、secp256k1/Keccak/SHA256/Base58、预计算、CPU 复核）
├─ kernel/tron.cl        OpenCL 内核（点运算 + TRON 地址 + 匹配规则）
├─ *.bat                 Windows 一键脚本（GBK 编码）
├─ docs/
│  ├─ 快速开始.md
│  ├─ SECURITY.md
│  └─ RELEASE.md
├─ build.ps1             构建主程序
├─ build_selftest.ps1    密码学自检
├─ build_probe.ps1       OpenCL 设备探测
├─ make_release.ps1      生成干净的 Windows 发布包（不含结果文件）
├─ verify.mjs / verify_all.mjs   独立校验脚本
├─ package.json          校验脚本依赖
├─ LICENSE               MIT（本项目原创代码）
├─ NOTICE.md             第三方算法来源与许可说明
└─ CHANGELOG.md
`@

> `*.bat` 使用 GBK 编码（cmd 需要），在 GitHub 网页上可能显示为乱码，下载到 Windows 后正常。

## 常见问题

- **no OpenCL GPU devices / 创建上下文失败**：安装最新显卡驱动；本程序使用系统 OpenCL 运行时，不需要 CUDA Toolkit。
- **跑了很久没出地址？** 先看 `运行状态.txt` 的 `round` 是否在涨。每轮约 104 万点，`round=44944` 只代表约 3 分 40 秒的实际计算（214 MH/s）；如果 round 长时间不动，说明程序被暂停：常见原因是笔记本睡眠/合盖、在控制台里用鼠标选中文字（旧版）、按了 Ctrl+S、窗口被关闭。新版已异步输出且会阻止空闲睡眠，但合盖/手动睡眠仍会暂停。
- **`[warn] found candidate but CPU verification failed`**：见上文“安全设计”第 7 条，正常保护行为。
- **`precomp.bin` 是什么？** 预计算缓存，522,240 字节，不含私钥，可删、自动重建。
- **速度变慢/掉速**：笔记本散热或功耗限制会导致降频，插电、性能模式、散热垫可改善。
- **能找到旧版 found.txt 吗？** 只是历史遗留文件，新版默认写分类文件；如需单文件模式请显式 `--output found.txt`。

## 许可证与免责声明

- 本项目原创代码（`src/`、构建/校验脚本、文档）采用 [MIT License](LICENSE)。
- `kernel/tron.cl` 中的 secp256k1 大数/点运算、批量求逆与 Keccak 结构参考/派生自已归档项目 [johguse/profanity](https://github.com/johguse/profanity)（该仓库未附明确 License）。本仓库无意对这部分派生代码主张 MIT 授权，详见 [NOTICE.md](NOTICE.md)。**建议仅用于个人学习/研究/合法收藏，商业化或再分发前请自行评估许可风险。**
- 本工具仅用于生成自己合法拥有的钱包靓号；请勿用于地址投喂、仿冒、诈骗等违法用途。
- 生成的私钥安全由使用者自负；请只在可信、离线、无恶意软件的环境中生成和保存私钥。

## 致谢

- [johguse/profanity](https://github.com/johguse/profanity)：OpenCL 点运算/批求逆思路
- [@noble/secp256k1](https://github.com/paulmillr/noble-secp256k1) 与 [@noble/hashes](https://github.com/paulmillr/noble-hashes)：独立校验脚本使用
