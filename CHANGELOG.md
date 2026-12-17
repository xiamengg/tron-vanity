# Changelog

## v1.1.4 (2026-12-17)

### 变更
- 忽略大小写连号改为**独立阈值** `lianhao_ignore_case_hou=N`（0=关闭）：
  - 普通严格区分大小写连号仍由 `lianhao_hou` 控制；大小写混用的连号达到 `lianhao_ignore_case_hou` 才输出到 `NA不区分大小写字母地址.txt`
  - 例：`lianhao_hou=7` + `lianhao_ignore_case_hou=8` → 普通 7A 照常输出，忽略大小写连号需 8A 才输出
  - 旧 `lianhao_ignore_case=1` 兼容：等价于忽略大小写阈值取 `lianhao_hou`
  - 命令行新增 `--lianhao-ignore-case-hou N`；旧 `--lianhao-ignore-case` 等价于阈值取 `--hou`

## v1.1.3 (2026-12-17)

### 新增
- 配置文件新增 `lianhao_ignore_case=1`：连号忽略字母大小写（`CccccCCCC` 算 9A；数字不变）
  - 大小写混用的连号单独保存为 `NA不区分大小写字母地址.txt`；纯大写/纯小写仍在 `NA字母地址.txt`，纯数字仍在 `NA数字地址.txt`
  - 默认 0（严格区分大小写）；命令行可用 `--lianhao-ignore-case`
- `verify_all.mjs` 支持校验新的忽略大小写分类文件

### 修复
- 预计算表缺失字节值 0xFF：此前包含 0xFF 字节的随机种子（约 12%）会导致整轮命中 CPU 复核失败，其它种子也可能因 `seed.w + id` 产生 0xFF 而偶发失败；现已补齐 b=1..255，并在加载旧 precomp.bin 时校验强制重建

## v1.1.2 (2026-12-10)

### 修复
- 修复高仿匹配“前缀不生效”的严重缺陷：Base58 内部 digits 缓冲区过小（25 字节 TRON 数据需要最多 35 位），造成越界写和地址前缀被破坏；TT…XiAMENG 这类带前缀的目标之前会永远不命中
- 修复内核地址缓冲区一字节越界（addr[34] + NUL），避免偶发的 CPU 复核失败/结果错乱
- 启动信息中的中文路径改为 Unicode 控制台输出，不再显示乱码

## v1.1.1 (2026-12-10)

### 新增
- match.txt 增加 ignore_case=1：高仿匹配忽略字母大小写（大小写变体都算命中；数字和 ? 通配逻辑不变）

## v1.1.0 (2026-12-10)

### 新增
- 配置文件模式：`tron-vanity.ini`（exe 同目录，无参数启动时自动读取）
  - `lianhao_hou`：连号阈值（0=关闭，按实际命中位数分文件）
  - `shunzi_hou`：顺子阈值，**独立于连号位数**（例如 lianhao_hou=7 + shunzi_hou=8：7A+ 开跑，8 位以上顺子才输出）
  - `device` / `inverse_size` / `inverse_multiple` / `batch` / `local` / `max_hits` / `output`
- 高仿独立配置 `match.txt`（不放进主配置文件；存在即启用，支持 file/qian/hou 或 prefix/suffix）
- 同一私钥可同时写入多个分类文件（同时满足多个规则时）
- `按配置文件运行.bat`、`tron-vanity.ini`、`match.txt.example`
- 组合模式：一次 GPU 扫描同时判定 连号 + 顺子 + 高仿，性能损耗 <1%

### 修复
- 配置文件/匹配文件使用 Unicode API 读取，支持中文路径

## v1.0.1 (2026-12-09)

### 新增
- 连号模式（--mode lianhao）在检测 N 连号的同时，也会检测同长度的 Base58 升序顺子
  - 例：跑 7A 时，7 位顺子会保存到 `7位顺子地址.txt`（更高位数自动进对应文件）

## v1.0.0 (2026-12-09)

首个公开版本。

### 功能
- 连号（6A/7A/8A/9A/10A+）、顺子、前后缀/高仿/自定义匹配
- OpenCL GPU 加速，支持 NVIDIA/AMD/Intel（Windows x64）
- 结果按实际命中类型自动分文件保存，每行带生成时间
- 独立校验脚本 verify.mjs / verify_all.mjs

### 安全
- 无任何网络代码
- 私钥基数来自 Windows CSPRNG，不保存
- 每个命中在 CPU 上独立复算校验后才输出
- 写入失败自动兜底保存到 %TEMP%

### 已知限制
- 不支持断点续跑/多卡单进程
- 未签名 exe
- 内核数学派生自无明确 License 的 profanity 项目，见 NOTICE.md
