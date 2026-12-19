> **适配 OpenHarmony 分支**：`OpenHarmony_MobileOS_7.0.2`  
> **该分支最后提交记录（manifest）**：`b21c1592fa97449910393f232cb33e11964c0075`（2026-12-10，`init OpenHarmony_MobileOS_7.0.2`）

# Lenovo wt86528 OpenHarmony 7 产品配置

本仓库是 Lenovo K31-T3 / A6010（Wingtech WT86528，Qualcomm MSM8916）在
OpenHarmony 7（`OpenHarmony_MobileOS_7.0.2`，standard，arm64）上的产品配置目录，
对应 OpenHarmony 源码树路径：

```text
vendor/lenovo/wt86528
```

## 刷机前置：使用 TWRP 创建 vendor 分区

wt86528 原厂分区表中没有独立的 `vendor` 分区，**需使用 TWRP 卡刷
`add-Vendor-For-wt86528.zip`，从 `userdata` 分区分割出空间用来创建 `vendor` 分区**：

1. 将本仓库中的 `add-Vendor-For-wt86528.zip` 复制到手机存储或外部 SD 卡。
2. 进入 TWRP，先手动解除挂载 `data` 分区，否则分区脚本会失败。
3. 使用 TWRP 卡刷 `add-Vendor-For-wt86528.zip`，脚本会调整 `mmcblk0` 分区表，
   缩小/重建 `userdata`（p31）并创建 `vendor` 分区（p32）。
4. 刷入完成后重启 TWRP，再格式化 `data` 和 `vendor` 两个分区。
5. 完成后即可继续刷入 OpenHarmony 的 `boot_ohos.img`、`system.img`、`vendor.img`
   等镜像。

> 注意：调整分区和格式化操作会清空 `userdata` 原有数据，请提前备份。

## 仓库内容

- `config.json`、`product.gni`、`ohos.build`、`subsystem_config_overlay.json`：
  产品定义、子系统配置和产品构建入口
- `etc/`：产品参数（`product_wt86528.para`、`hardware_wt86528.para`）、
  ueventd 配置、开机动画自定义配置及 `graphic/bootpic.zip`、按键映射
  `keymap/default_keymap.pro`
- `hdf_config/`、`hals/`、`bluetooth/`、`resourceschedule/`、`window_config/`、
  `default_app_config/`、`security_config/`、`image_conf/`：HDF 外设配置、音频 ALSA
  配置、蓝牙配置、资源调度、窗口/显示配置、安全与镜像配置
- `preinstall-config/`：系统预置应用配置
  - `org.oniroproject.oniro_appstore-1.5.0.hap`：Oniro App Store 1.5.0 预置包
  - `install_list.json`、`install_list_capability.json`、
    `install_list_permissions.json`、`uninstall_list.json`
  - 预置应用说明见 `preinstall-config/README.md`
- `firmware/`：MSM8916 modem、WCNSS/WLAN、WLAN 配置等固件
- `prebuilts/`：产品预置库/二进制
- `patchs/`：对 OpenHarmony 官方源码及内核的补丁归档，含中文说明
  `patchs/README.md`
- `add-Vendor-For-wt86528.zip`：TWRP 卡刷分区调整包，从 `userdata` 分区分割空间
  创建 `vendor` 分区

## 在完整 OpenHarmony 源码树中使用

1. 将本仓库放到 OpenHarmony 源码树的 `vendor/lenovo/wt86528`。
2. 同时准备配套仓库到对应路径：

   | 仓库 | 源码树路径 |
   | --- | --- |
   | [device_board_lenovo_wt86528](https://github.com/kabiuo/device_board_lenovo_wt86528) | `device/board/lenovo/wt86528` |
   | [device_soc_qualcomm](https://github.com/kabiuo/device_soc_qualcomm) | `device/soc/qualcomm` |
   | [kernel_linux_msm8916-6.6](https://github.com/kabiuo/kernel_linux_msm8916-6.6) | `kernel/linux/msm8916-6.6` |

3. 在 OpenHarmony 根目录构建 `wt86528` 产品：

   ```sh
   ./build.sh --product-name wt86528 --target-cpu arm64 --build-type release
   ```

   需要 ccache 时可追加 `--ccache`。

4. 产物位于 `out/wt86528/packages/phone/images/`，包括 `boot_ohos.img`、
   `boot_linux.img`、`system.img`、`vendor.img` 和 `bootfiles.tar.gz`。

## 重要说明

- 同步或替换 OpenHarmony 官方源码/内核后，请对照 `patchs/README.md` 检查并重新
  应用未合入的补丁；当前仓库中的补丁说明列出了目标仓库、基线和用途。
- 修改内核相关配置或驱动时，`device/board/lenovo/wt86528/kernel/build_kernel.sh`
  会在构建时使用本产品目录下的 `patchs/` 和板级内核配置。
- 产品参数中的亮度、开机动画、按键映射、HAP 预置等均位于本仓库；重新生成镜像前
  请确认 `preinstall-config` 和 `etc/` 配置与实际需求一致。
- 固件、预置库和第三方组件请遵守各自上游/厂商许可证；对外分发镜像前请确认合规。

## 致谢

感谢所有 OpenHarmony 设备开发者的开源贡献与分享，本项目的移植和适配工作参考了
社区中公开的设备开发经验与实现，特此致谢。
