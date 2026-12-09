# 发布打包说明（RELEASE）

本仓库只包含源码；Windows 可执行文件建议通过 GitHub Releases 分发。

## 一键生成干净的发布包

`@powershell
# 1. 安装依赖（供校验脚本使用，可选）
npm install

# 2. 构建并打包
powershell -ExecutionPolicy Bypass -File .\make_release.ps1
`@

会生成：

- `release	ron-vanity-windows`：可运行目录（exe + bat + 文档 + 校验脚本 + SHA256SUMS）
- `release	ron-vanity-windows.zip`

打包脚本会**断言**发布目录中不存在 `*地址.txt` / `found.txt` / `运行状态.txt` / `precomp.bin`，防止把私钥结果带进发布包。

## 手动发布步骤（不使用脚本时）

1. `powershell -ExecutionPolicy Bypass -File .uild.ps1`
2. 新建空目录 `release	ron-vanity-windows`；
3. 复制 `build	ron-vanity.exe`、仓库根目录的 `*.bat`、`README.md`、`address.txt`、`diy.txt`、`verify*.mjs`、`package.json`、`docs快速开始.md`、`LICENSE`、`NOTICE.md`；
4. 如希望离线校验，运行 `npm install` 并把 `node_modules` 复制进去（仓库本身不要提交 node_modules）；
5. **绝对不要**复制 `*地址.txt` / `found.txt` / `运行状态.txt` / `precomp.bin`；
6. 生成 SHA256SUMS 并压缩为 zip；
7. 在 GitHub 建 Release（如 `v1.0.0`），上传 zip 和 exe，并附 SHA256。

## GitHub Release 文案要点

- 系统要求：Windows 10/11 x64 + OpenCL 1.2+ 驱动；
- 强调程序无网络代码、可断网运行；
- 声明 exe 未签名，SmartScreen 可能提示，请核对 SHA256；
- 提醒结果文件含明文私钥，不要上传。
