# 系统预置应用说明

本目录保存 wt86528 产品需要随 `system.img` 预置的应用与预装清单。

## Oniro App Store 1.5.0

- 预置包：`org.oniroproject.oniro_appstore-1.5.0.hap`
  - 输入路径：`/home/kabiuo/Downloads/org.oniroproject.oniro_appstore-1.5.0.hap`
  - 大小：813,248 字节
  - MD5：`0fbe7f57e1545ce966cdc710aafa32ec`
  - `bundleName=org.oniroproject.oniro_appstore`，`versionName=1.5.0`，
    `versionCode=1000017`，主 Ability 为 `EntryAbility`
  - 由 OpenHarmony SDK `6.1.0.47` 编译，`targetAPIVersion=23`，纯 ArkTS 应用
    （无 native `.so` 库），仅使用标准 `@ohos:` 模块
- 签名：包本身已使用 OpenHarmony 发布证书签名，profile 类型为 `release`、
  `app-distribution-type=os_integration`、`apl=system_core`、
  `app-feature=hos_system_app`、`issuer=pki_internal`；仓库内
  `hap-sign-tool.jar verify-app` 与 `verify-profile` 均校验通过，因此保持原始
  HAP 不变直接预置。
- 安装位置：
  - HAP 文件：`/system/app/org.oniroproject.oniro_appstore/org.oniroproject.oniro_appstore-1.5.0.hap`
  - 预装清单：`/system/etc/app/install_list.json` 中的
    `{"app_dir": "/system/app/org.oniroproject.oniro_appstore", "removable": false}`
- 产品构建目标：`BUILD.gn` 中 `ohos_prebuilt_etc("oniro_appstore")`
  （`module_install_dir = "app/org.oniroproject.oniro_appstore"`），并由
  `preinstall-config` group 依赖。
