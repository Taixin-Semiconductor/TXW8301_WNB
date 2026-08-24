# TXW8301 WNB SDK

English | [简体中文](README.zh.md)

This repository contains the Taixin Semiconductor WNB SDK source and project files for the TXW4002A CK803 target. WNB builds support wireless bridge operation and bridge plus serial transparent transmission.

## Release information

- Version: `v2.4.1.3-43933`
- SDK version: `2.4.1`
- Project type: WNB (`PROJECT_TYPE = 3`)
- Source revision: SVN `43933`
- Application version: `0`

Release history: [English changelog](CHANGELOG.md) | [简体中文更新日志](CHANGELOG.zh.md)

## Development environment

This SDK is intended to be opened and built with XuanTie CDK on Windows. Open [`project/txw4002a.cdkproj`](project/txw4002a.cdkproj) in CDK and select the available `Debug` configuration.

The project includes the WNB application sources, SDK libraries, compiler support, and packaging utilities. Generated `Obj`, `Lst`, firmware images, and temporary files are excluded by [`.gitignore`](.gitignore).

No firmware build is claimed for this source release until a CDK build is run on a configured Windows toolchain.

## Repository layout

- `project/` — WNB application, CDK project, configuration, and packaging scripts
- `sdk/` — chip SDK headers, drivers, middleware, and libraries
- `libs/` — prebuilt SDK libraries
- `csky/` — C-SKY core support and runtime components

## Production use

Review and replace demonstration credentials, private keys, certificates, and device-specific settings before shipping a product.

## Links

- [Taixin Semiconductor product website](https://taixin-semi.com)
- [XuanTie CDK and CDS development tools](https://www.xrvm.cn/soft-tools/tools/CDK)

## License

Copyright 2026 Taixin Semiconductor.

Licensed under the [Apache License 2.0](LICENSE). Third-party components retain their respective copyright and license notices.
