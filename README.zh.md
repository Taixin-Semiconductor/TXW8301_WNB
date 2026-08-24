# TXW8301 WNB SDK

[English](README.md) | 简体中文

本仓库包含泰芯半导体 WNB SDK 源码及 TXW4002A CK803 工程文件。WNB 工程支持无线网桥，以及网桥加串口透传。

## 版本信息

- 版本：`v2.4.1.3-43933`
- SDK 版本：`2.4.1`
- 工程类型：WNB（`PROJECT_TYPE = 3`）
- 来源版本：SVN `43933`
- 应用版本：`0`

版本信息由 [`sdk/include/svn_version.h`](sdk/include/svn_version.h)、[`sdk/include/version.h`](sdk/include/version.h) 和 [`sdk/include/app_version.h`](sdk/include/app_version.h) 定义。

发布历史：[English changelog](CHANGELOG.md) | [简体中文更新日志](CHANGELOG.zh.md)

## 开发环境

本 SDK 适用于 Windows 上的玄铁 CDK。请在 CDK 中打开 [`project/txw4002a.cdkproj`](project/txw4002a.cdkproj)，并选择可用的 `Debug` 配置。

工程包含 WNB 应用源码、SDK 库、编译器支持和打包工具。生成的 `Obj`、`Lst`、固件镜像及临时文件已由 [`.gitignore`](.gitignore) 排除。

在配置好 Windows CDK 工具链并实际完成构建前，本源码发布不声明固件构建验证通过。

## 仓库结构

- `project/` — WNB 应用、CDK 工程、配置及打包脚本
- `sdk/` — 芯片 SDK 头文件、驱动、中间件及库
- `libs/` — 预编译 SDK 库
- `csky/` — C-SKY 内核支持及运行时组件

## 量产使用

产品量产前，请检查并替换演示凭据、私钥、证书以及设备专用配置。

## 相关链接

- [泰芯半导体产品官网](https://taixin-semi.com)
- [玄铁 CDK 与 CDS 开发工具](https://www.xrvm.cn/soft-tools/tools/CDK)

## 许可证

Copyright 2026 Taixin Semiconductor。

本项目采用 [Apache License 2.0](LICENSE) 许可证。第三方组件保留其各自的版权及许可证声明。
