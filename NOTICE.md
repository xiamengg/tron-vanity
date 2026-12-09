# NOTICE

## 第三方算法来源

`kernel/tron.cl` 中用于 secp256k1 的：

- 256 位大数运算（加减乘、模约减、模逆）
- 椭圆曲线点加/倍点与批量求逆
- Keccak-256 置换与 sponge 结构

在结构和写法上参考/派生自已归档开源项目：

- johguse/profanity — https://github.com/johguse/profanity

该上游仓库**没有附带明确的 LICENSE 文件**（默认保留所有权利），且已停止维护。
因此：

1. 本仓库**不对 `kernel/tron.cl` 中的派生部分主张 MIT 授权**；
2. 本项目提供的 MIT 许可仅覆盖原创部分（`src/`、构建/校验脚本、文档等）；
3. 如果你需要明确宽松许可的商用/再分发版本，建议自行重写这部分内核数学，或自行联系原项目版权方；
4. 若你是 profanity 项目的版权方且认为本仓库内容侵犯了你的权利，请通过 Issue 联系，我们会在核实后移除相关派生内容。

## 其他第三方组件

- `verify.mjs` / `verify_all.mjs` 使用 @noble/secp256k1 与 @noble/hashes（MIT License）；
- Windows 下 `*.bat` 与 `快速开始.txt` 为 GBK 编码，以适配 cmd.exe。

## 安全与免责

本软件按“原样”提供，不附带任何明示或暗示担保。使用本软件生成、保存、使用私钥及地址的风险由使用者自行承担。
