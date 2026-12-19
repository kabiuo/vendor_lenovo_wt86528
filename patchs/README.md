# wt86528 OpenHarmony 7 移植补丁说明

本目录用于归档 wt86528（Lenovo K31-T3/A6010，MSM8916）适配
OpenHarmony 7（分支 `OpenHarmony_MobileOS_7.0.2`，标准设备，arm64）过程中
对官方源码的非产品目录改动。

## 基本原则

1. 尽量不修改 OpenHarmony 官方源码仓库。
2. 必须修改官方源码时，将差异归档为本目录下的 patch 文件，并在下表中说明用途。
3. 板级、SoC、产品配置、固件、prebuilt 等自身产品文件直接保留在
   `vendor/lenovo/wt86528`、`device/board/lenovo/wt86528`、
   `device/soc/qualcomm/msm8916` 中，不重复做成针对自身的补丁。
4. 每个 patch 应用前需确认目标仓库基线提交与当前工作区的改动状态；
   当前工作区已应用的改动不要重复应用。
5. 同步或更新官方源码后，按本说明重新核对并应用补丁，必要时更新补丁上下文。

## Patch 清单

| Patch 文件 | 目标路径/仓库 | 基线提交 | 主要作用 | 备注 |
| --- | --- | --- | --- | --- |
| `kernel_linux_6.6_wt86528.patch` | `kernel/linux/linux-6.6/`（内核源码根目录） | `7446266c5403d259772d4ffc69be577f039990c2` | 为 wt86528/MSM8916 增加 arm64 板级支持：wt86528/wt865x8/msm8916-modem-qdsp6 DTS、Yassy ILI9881 面板、PM8916 BMS-VM/线性充电器、VADC VBAT、MSM8916 SMP（ACC/APCS + SCM AArch64 早期调用）、QRTR/MEMSHARE、QDSP6/Q6Voice、BT QCOMSMD raw 设备、CAMSS ISPIF/VFE 修复、WLAN MAC 与音频/电池/相机相关驱动支持，并补充 `scripts/ohos-check-dir.sh` 供 XPM 配置检测使用，修正 `include/trace/events/mmflags.h` 中 XPM pageflag 名称宏为 `IF_HAVE_PG_XPM_INTEGRITY`，并将 `scripts/Makefile.clang` 的 `-Werror=unused-command-line-argument` 改为 `-Wno-unused-command-line-argument` 以兼容 HDF 编译参数。 | 基线为官方 `kernel/linux/linux-6.6`；由 `device/board/lenovo/wt86528/kernel/build_kernel.sh` 在内核临时拷贝树中应用；官方 `kernel/linux/linux-6.6` 保持干净。 |
| `third_party_libjpeg_turbo_visibility.patch` | `third_party/libjpeg-turbo/BUILD.gn` | `1ae255ac80729db977f8589353372c505aa16d6f` | 将 `//device/board/lenovo/wt86528/camera/vdi_impl/v4l2/pipeline_core:camera_pipeline_core` 加入 `turbojpeg_static` 的 visibility 列表，使 wt86528 相机 VDI 可以使用 JPEG 编解码库。 | 工作区中已应用；新同步源码后需应用该补丁。 |
| `third_party_openhitls_generic_c_arm64.patch` | `third_party/openhitls/BUILD.gn` | `46d9563c` | 新增 `openhitls_use_armv8_asm` 编译参数并默认关闭 ARMv8 密码汇编平台，使 OpenHiTLS 在 arm64 OHOS 上改用可移植 C 实现（`noasm_*` / `crypt_aes*.c` 等）。当前 MSM8916 Cortex-A53 不支持 ARMv8 AES/SHA2 等密码扩展：原汇编路径缺少运行时能力检查，导致 `accesstoken_service`（`CRYPT_SHA256x2_Compress` 的 `sha256h`）和 `softbus_server`（sqlite codec 使用 OpenHiTLS AES `SetEncryptKey256`）执行非法指令 `SIGILL` 崩溃；改用 C 路径后可避免整类非法指令崩溃。 | 工作区中已应用；新同步源码后需应用该补丁。 |
| `access_token_spm_kernel_fallback.patch` | `base/security/access_token/interfaces/innerkits/token_setproc/src/spm_setproc.c`、`interfaces/innerkits/nativetoken/src/nativetoken.c` | 当前 `OpenHarmony_MobileOS_7.0.2` 工作区 | OHOS 7 用户态假定内核不支持 SPM 时 `SpmGetVersion` ioctl 返回 `ENOTSUP`，但 msm8916-mainline 的旧 `access_tokenid` 驱动对未实现 ioctl 返回 `EINVAL(22)`，导致 `IsKernelSupportSpm()` 误判为支持 SPM；随后 `SpmGetUidRefCntWithRetry` 反复失败，BMS 预装 HAP 时 `AllocAppUid` 失败（`err=12100044/8519711`），应用无法安装、launcher 无法启动。改为仅在 `SpmGetVersion` 成功时判定支持 SPM，使不支持 SPM 的内核走用户态降级路径（`SpmGetUidRefCntWithRetry` 返回成功且 refcnt=0）。 | 工作区中已应用；新同步源码后需应用该补丁。 |
| `graphic_2d_egl_destroy_disconnect.patch` | `foundation/graphic/graphic_2d/frameworks/opengl_wrapper/src/EGL/egl_wrapper_display.cpp` | `9f14a2fb24942767dd9b41584ea73fc9347c13f0` | 移除 `EglWrapperDisplay::DestroyEglSurface()` 中新增的 `EglWrapperSurface::Disconnect(...)` 调用，恢复 2024 年官方回退（`af23f1493f`）后的行为。当前 `RSPhysicalScreenProcessor::Redraw()` 每帧重建/销毁 framebuffer EGLSurface；`DestroyEglSurface` 若调用 `NativeWindowDisconnect()`，会对共享的 framebuffer `ProducerSurface` 执行 `Disconnect()`，触发 `BufferQueue::CleanCache(false)` 清空缓冲缓存，导致 `HdiFramebufferSurface::ReleaseFramebuffer()` 每帧 `ReleaseBuffer` 失败（`41210000`）、每帧重新分配约 3.7MB GBM 缓冲并引起整屏闪烁。 | 工作区中已应用；新同步源码后需应用该补丁。 |
| `graphic_2d_bootanimation_perf.patch` | `foundation/graphic/graphic_2d/frameworks/bootanimation/src/boot_picture_player.cpp` | `9f14a2fb24942767dd9b41584ea73fc9347c13f0` | 优化开机图片序列动画性能：`BootPicturePlayer::OnDraw()` 改用线性采样并仅清除图像矩形外的黑色区域，消除每帧对 720x1280 整屏的重复全屏清黑与图像 overdraw，同时使下采样帧序列保持平滑边缘。 | 工作区已应用；新同步源码后需重新应用该补丁。产品侧配套使用下采样后的图片帧序列（`vendor/lenovo/wt86528/etc/graphic/bootpic.zip`，150 帧 360x360 JPEG），以降低启动阶段 JPEG 解码和纹理上传 CPU 占用并保证启动负载下稳定 30fps。 |
| `graphic_2d_yuv_cpu_composition.patch` | `foundation/graphic/graphic_2d/rosen/modules/render_service/core/pipeline/render_thread/rs_render_engine.cpp`、`foundation/graphic/graphic_2d/rosen/modules/render_service/composer/composer_service/external_depend/engine/rs_uni_render_engine.cpp` | `9f14a2fb24942767dd9b41584ea73fc9347c13f0` | 在 `RSRenderEngine::DrawLayers()`（当前设备使用的物理屏合成路径）和 `RSUniRenderEngine::DrawHdiLayerWithParams()`（统一渲染路径）中，对 `GRAPHIC_PIXEL_FMT_YCBCR_420_SP` / `GRAPHIC_PIXEL_FMT_YCRCB_420_SP` 缓冲设置 `params.useCPU = true`，走现有 `DrawBuffer()` 的 YUV420SP→RGBA CPU 转换。Mesa 22.2.4 OHOS 平台 `platform_ohos.c` 的 `get_fourcc()` 仅支持 RGB565/BGRA/RGBA/RGBX，不支持 NV12/YCbCr DMA-BUF，导致视频解码输出的 NV12 缓冲创建 EGLImage 返回 `EGL_BAD_PARAMETER`，引导动画（以及客户端合成的视频层）只显示黑屏。 | 工作区中已应用；新同步源码后需应用该补丁。 |
| `mesa22_platform_ohos_anativewindow_release.patch` | `third_party/mesa3d` 历史提交 `9289709c222^`（Mesa 22.2.4，OHOS 通用 DRI 平台源码）中的 `src/egl/drivers/dri2/platform_ohos.h` | `9289709c222^` | 修正 `ANativeWindow_release()` 误调用 `NativeObjectReference(window)` 的问题，改为 `NativeObjectUnreference(window)`，避免每次 EGLSurface 创建/销毁泄漏一个 `OHNativeWindow` 引用。 | 已在构建 Mesa 22.2.4 预置库的源码中应用，并重编 `device/soc/qualcomm/msm8916/hardware/gpu/prebuilts/arm64/libEGL.so.1.0.0`；预置库本身位于本地产品目录，补丁仅用于重建时参考。 |
| `kernel_msm8916_ohos7_merge.patch` | `kernel/linux/msm8916-6.6/`（内核源码根目录） | `/home/kabiuo/work/test/msm8916-6.6` 初始主线内核工作树（msm8916-mainline 提交 `038b2c46a`，含 wt86528/SMP/USB serial 初始改动） | 将 OpenHarmony 7 特性驱动合入初始 msm8916-mainline 6.6 内核：引入官方 OHOS 7 树内驱动（`drivers/accesstokenid`、`drivers/hck`、`drivers/hyperhold`、`fs/hmdfs`、`fs/epfs`、`fs/sharefs`、`drivers/staging/{blackbox,hievent,hilog,hisysevent,hungtask,zerohung}`、`include/dfx`）及 7.0 `common_modules` 驱动（`auth_ctl`、`ucollection`、`tzdriver`、`code_sign`、`dec`、`memory_security`、`xpm`、`container_escape_detection` 等），并保留 wt86528 板级显示/相机/电池/触摸等改动；同时适配主线 6.6.0 编译接口（`AT_GETATTR_NOSEC`、`sb_has_encoding`、`is_dot_dotdot`、空 enum `AUTH_FLAG_NONE`、hungtask 的 `for_each_process_thread`/`TASK_FROZEN`、`platform_trace_event.h`、`<linux/compat.h>`、clang 参数等）。当前 XPM 仍按兼容策略在 `security/xpm/Kconfig` 中关闭（`def_bool n`）。 | 已直接合入当前 `kernel/linux/msm8916-6.6` 工作树；新拉取初始主线内核后应用本补丁即可恢复。 |
| `kernel_ohos_drivers.patch` | msm8916-mainline 内核树根目录（曾用于 OHOS 5.1 的 msm8916 6.6 树） | 旧 `ohos51` msm8916-6.6 工作树 | 旧版 5.1-origin OpenHarmony 内核驱动/接口补丁：`ucollection`、HCK vendor hooks、dma-buf process info、memory security、container escape detection、code signing/fs-verity、XPM、TZ driver、auth_ctl、zram_group 等，并修改对应 Kconfig/Makefile。 | 已被 `kernel_msm8916_ohos7_merge.patch` 中合入的 OHOS 7 驱动取代；仅作为旧树/未合入源树的 fallback，当前构建会跳过。 |
| `kernel_wt86528_board.patch` | msm8916-mainline 内核树根目录 | 旧 `ohos51` msm8916-6.6 工作树 | 板级 DTS 调整：启用 EDT FT5336 触摸屏、关联 PM8916 BMS-VM 与 LBC 充电器、为 WCNSS WiFi 设置本地 MAC 地址；为触摸屏增加 `linux,keycodes = <KEY_MENU KEY_HOMEPAGE KEY_BACK>`，将屏幕下方三个电容键映射为菜单/Home/返回（`KEY_HOMEPAGE` 对应 OpenHarmony `KEYCODE_HOME`），并显式引入 `dt-bindings/input/input.h`。 | `build_kernel.sh` 在使用 `kernel/linux/msm8916-6.6` 时于临时内核树中应用。 |
| `kernel_edt_ft5x06_touch_keys.patch` | `drivers/input/touchscreen/edt-ft5x06.c`、`Documentation/devicetree/bindings/input/touchscreen/edt-ft5x06.yaml` | msm8916-mainline 6.6 初始内核树（`038b2c46a`） | 为 `edt-ft5x06` 增加坐标虚拟按键支持：解析 `linux,keycodes` 并注册独立按键输入设备；当触摸坐标 `y > touchscreen-size-y - 1` 时判定为屏幕下方按键，按 X 轴等分列映射并上报 `EV_KEY`，同时不向触摸设备上报这些按键触摸，避免误触屏幕底部；挂起时释放按键状态。wt86528 的 FT5336 将底部三键上报为 y≈1321（显示区 0~1279）的触摸点，因此需要该处理。 | `build_kernel.sh` 在使用 `kernel/linux/msm8916-6.6` 时于临时内核树中应用；`kernel/linux/msm8916-6.6` 源树保持干净。 |
| `kernel_ext4_code_sign_ioctl.patch` | `kernel/linux/msm8916-6.6/fs/ext4/ioctl.c` | 当前 `OpenHarmony_MobileOS_7.0.2` 合并后 msm8916-6.6 工作树 | 为 ext4 补上 `FS_IOC_ENABLE_CODE_SIGN` ioctl 处理（调用 `fsverity_ioctl_enable_code_sign()`，并在 compat ioctl switch 中放行）：官方 `kernel/linux/linux-6.6/fs/ext4/ioctl.c` 已有该分支，但合入主线 `msm8916-6.6` 时遗漏，导致安装带有 native 库的 HAP 时 `EnableCodeSignForFile` ioctl 返回 `-ENOTTY`（`errno=25`）、`VerifyCodeSignature` 失败 `-768`，预装/安装回滚。由于 wt86528 的 `/data` 为未开启 `verity` ro_compat 特性的 ext4，本补丁在 code-sign 路径不做 `ext4_has_feature_verity(sb)` 拦截，直接调用 `fsverity_ioctl_enable_code_sign()`；无 native 库的 HAP 不受影响。 | 已合入当前 `kernel/linux/msm8916-6.6` 源树（`build_kernel.sh` 每次拷贝该树构建）；已重编内核并更新 boot 镜像。新拉取初始主线内核后需应用本补丁。 |
| `kernel_pm8916_bms_vm_soc_smoothing.patch` | `kernel/linux/msm8916-6.6/drivers/power/supply/pm8916_bms_vm.c` | 当前 `OpenHarmony_MobileOS_7.0.2` 合并后 msm8916-6.6 工作树 | 修复 PM8916 BMS-VM 电量大幅波动：原驱动将瞬时 `voltage_now` 直接按 3.4~4.35V 线性映射为百分比，充电器插拔、负载变化或充电电流变化时端电压跳变会直接造成电量大幅跳变。改为周期 30s 对 VBAT 做指数滤波（3/4 旧值 + 1/4 新值），通过设备树 OCV 容量表 `power_supply_batinfo_ocv2cap()` 计算目标电量（无表时回退线性映射），缓存当前电量并以 1%/30s（最多 2%/分钟）限速、2% 死区逐步逼近目标；延迟工作队列在电量变化时通知 `power_supply_changed()`，挂起取消、恢复重新调度，`POWER_SUPPLY_CAPACITY` 返回稳定缓存值。 | 已合入当前 `kernel/linux/msm8916-6.6` 源树并重编内核、重打包 boot 镜像；新拉取初始主线内核后需应用本补丁。实测将充电电流由 900mA 改为 90mA 使端电压由约 4.33V 降至 4.22V 持续 25s，电量保持 95% 未跳变；正常充电时电量按 1%/30s 平滑变化（93%→95% 约 1.5 分钟）。 |
| `multimodalinput_exceptional_keys_function.patch` | `foundation/multimodalinput/input/etc/exceptional_system_keys_config.json` | 当前 `OpenHarmony_MobileOS_7.0.2` 工作区 | 在 `ExceptionalSystemKeys` 中增加无修饰键 `finalKey = 2078`（`KEYCODE_FUNCTION`，`triggerType = down`，`longPressTime = 0`）。启动器使用 `inputConsumer` 订阅 `KeyCode.KEYCODE_FUNCTION` 作为“最近任务”物理键；按键映射把左侧菜单键（Linux `KEY_MENU`=139）转为 2078 后，若该无修饰键未在 `exceptional_system_keys_config.json` 放行，`KeyShortcutManager` 会以 `Not system key` / `Register shortcut fail, error:-3` 拒绝订阅，导致菜单键无响应。 | 工作区中已应用；新同步源码后需重新应用该补丁或同步官方修复。产品侧按键映射文件位于 `vendor/lenovo/wt86528/etc/keymap/default_keymap.pro`。 |
| `startup_guard_wt86528.patch` | `developtools/integration_verification/tools/startup_guard/` | `c6cfd1d7c81f3d9157438e3c7e64bf904e598ae8` | 清理全编收尾 `startup_guard` 误报：`NO-Config-Cmds-In-Init` 白名单补充本产品启用的 start/condition/boot 服务，并允许 `load_access_token_id` 出现在 `/system/etc/init.cfg`；`NO-Plug-In_Module-Init` 白名单补充 `libmodule_update_init.z.so` 以及 `librebootmodule.z.so`/`libinittrace.z.so` 的依赖；`CONFIG_DAC_MAX_NUM` 由 200 调整为 512（当前产品共有 392 个 DAC 参数）；修正 `UserGroupModuleRule` 未返回 `passed` 导致即使无错误仍打印 `Please modify` 的问题，并修正 passwd uid/gid 不一致判断。 | 工作区已应用；新同步后需重新应用。修复后在 `out/wt86528` 上执行 `startup_guard.py` 输出 `All rules passed`；仅保留上游 `tlogcat`、`memory_collector` 两条条件服务未配置 start 命令的 `[WARNING]`（不阻断、不修改服务语义）。 |
| `bluetooth_param_comment_fix.patch` | `foundation/communication/bluetooth/` | `21a5d70e7bd8a3144a45cc4ccbd2f70fd95358e6` | 将 `services/bluetooth/etc/param/bluetooth.para` 与 `bluetooth.para.dac` 中的 C 风格 `/* ... */` 块注释改为 `#` 行注释，避免参数检查器把注释行解析成非法参数名（`Invalid param: /*`/`Copyright...`）并打印 `Invalid dac`。 | 工作区已应用；新同步后需重新应用。 |
| `device_usage_statistics_secon.patch` | `foundation/resourceschedule/device_usage_statistics/` | `5aecebb74ad79da8990ebf4c6ff28a7064ba0fb4` | 为 `init/device_usage_statistics_service.cfg` 中的 `device_usage_stats_service` 补充 `secon` 标签 `u:r:device_usage_stats_service:s0`，消除 `[NOT ALLOWED]: device_usage_stats_service 'secon' is empty`。 | 工作区已应用；新同步后需重新应用。 |
| `init_passwd_quickfix_group.patch` | `base/startup/init/` | `67fd6c97e87b506ddef971697d78960f1e61ec71` | 将 `services/etc/passwd` 中 `quickfix` 的 gid 由 `6666` 改为与 uid 一致的 `6701`，并在 `services/etc/group` 增加 `quickfix:x:6701:`，消除 `[NOT ALLOWED]: quickfix has different passwd and group values`。 | 工作区已应用；新同步后需重新应用。 |
| `kernel_mainline_ohos7_compat.patch` | msm8916-mainline 内核树根目录 | 旧 `ohos51` msm8916-6.6 工作树 | 旧 OHOS 7 + clang 15 兼容补丁：增加 HDF 需要的 `include/trace/events/platform_trace_event.h`；将 `scripts/Makefile.clang` 的 `-Werror=unused-command-line-argument` 改为 `-Wno-unused-command-line-argument`；为旧版 `security/xpm`/code sign 补充 `mm_struct` 的 `xpm_region`/`pcs_info` 字段及 `xpm_types.h` 头文件；为 `drivers/auth_ctl/auth_ctrl.c` 增加 `<linux/compat.h>` 以兼容 `CONFIG_COMPAT=y` 编译。 | 相应改动已并入 `kernel_msm8916_ohos7_merge.patch` 与当前源树；当前构建会跳过本旧补丁。 |
| `kernel_source_msm8916.patch` | msm8916-mainline 内核树根目录 | 旧 `ohos51` msm8916-6.6 工作树 | 旧 wt86528 移植在 msm8916-mainline 6.6 上的历史差异快照（含 arm32 构建、binder、CAMSS、电池、蓝牙、USB、hmdfs/epfs 等改动）。 | 旧内核树历史差异快照，已被 `kernel_msm8916_ohos7_merge.patch` 取代，仅作追溯。 |

### 说明

- `device/board/lenovo/wt86528/`、`device/soc/qualcomm/msm8916/`、
  `vendor/lenovo/wt86528/` 是本地产品目录，其内容不作为官方源码补丁。
- 开机提速与动画流畅度优化：
  - `device/board/lenovo/wt86528/kernel/make-android-boot.sh` 与
    `build_kernel.sh` 生成的 cmdline 在保留必须的
    `console=tty1 console=ttyGS0,115200` 等参数基础上追加
    `loglevel=0 vt.global_cursor_default=0 log_buf_len=4M`。最初使用
    `loglevel=3` 解决 115200 串口控制台被 init/kernel 日志淹没（启动约 70s
    内输出约 725KB，串口速率仅约 11.5KB/s）导致的启动阻塞和动画拖慢；为满足
    开机直接进入开机动画、屏幕不再打印日志的需求，进一步将内核控制台日志级别
    设为 `0` 并关闭 framebuffer 控制台光标。必须保留的 `console=tty1`
    参数仍在 cmdline 中，但 `console_loglevel=0` 使内核/init 日志不再输出到
    屏幕和串口控制台；全部日志仍保存在 4MiB 内核 log ring 中可用 `dmesg`
    查看，临时需要控制台详细日志可执行 `echo 8 > /proc/sys/kernel/printk`。
  - 官方补丁 `graphic_2d_bootanimation_perf.patch`（工作区已应用）：
    `BootPicturePlayer::OnDraw()` 使用线性采样，并且只绘制图像区域之外的黑色
    背景，减少每帧整屏清黑 overdraw，配合产品下采样的 360x360/150 帧
    `vendor/lenovo/wt86528/etc/graphic/bootpic.zip`（安装到
    `/vendor/etc/graphic/bootpic.zip`）将动画每帧 CPU 开销降低约一半；
    `vendor/lenovo/wt86528/etc/bootanimation_custom_config.json` 指向该帧序列。
  - 产品参数 `vendor/lenovo/wt86528/etc/param/product_wt86528.para` 增加
    `persist.graphic.bootsound.enabled=0` 关闭 5s 开机提示音，避免启动阶段
    媒体/音频服务初始化与播放占用 CPU 阻塞动画帧；关闭后启动负载下 150 帧序列
    稳定在 30fps（约 5s）。若需恢复开机提示音，将该参数改为 1 并重新评估帧率。
- 息屏亮度归零修复直接位于产品目录
  `device/soc/qualcomm/msm8916/hardware/display/src/display_device/drm/drm_display.cpp`
  与 `drm_display.h`（未修改 OpenHarmony 官方源码，因此不新增补丁文件）：在
  `DrmDisplay::SetDisplayPowerStatus()` 收到 `POWER_STATUS_OFF` 时保存当前背光并将
  `/sys/class/backlight/backlight/brightness` 写为 0，非 OFF 恢复时写回保存值；
  熄屏期间 `SetDisplayBacklight()` 仅缓存新亮度，不上亮硬件。这样可绕过官方
  `BrightnessService` 熄屏不下发 0 以及 `const.display.brightness.min=50` 对 0 的
  夹取，同时避免改变主线面板驱动。详细验证记录见根目录 `PORTING_STATUS.md`
  “熄屏背光归零修复”。
- wt86528 的 arm64 内核 defconfig 保存在
  `device/board/lenovo/wt86528/kernel/config/arch/arm64_defconfig`，
  不修改官方 `kernel/linux/config`。
- 当前默认内核基线已切换为初始主线内核
  `/home/kabiuo/work/test/msm8916-6.6`（msm8916-mainline `msm8916/6.6`，
  提交 `038b2c46a`，含初始 wt86528 arm64 DTS、SMP 与 USB serial defconfig
  改动），其工作树已复制到 `kernel/linux/msm8916-6.6`，并合入
  OpenHarmony 7 特性驱动；相对于初始主线工作树的完整差异归档为
  `kernel_msm8916_ohos7_merge.patch`。板级 `build_kernel.sh` 在使用该树时于
  临时内核树中应用官方 OHOS 7 HDF patch、`kernel_wt86528_board.patch`、
  `kernel_edt_ft5x06_touch_keys.patch` 与 ashmem backport，并合并板级
  `arm64_ohos.config`（其中开启 `CONFIG_CRYPTO_LZ4=y` 使
  ZRAM/ZSMALLOC/ZRAM_GROUP 生效）。
- `HAP_STORE_2.3.13.hap` 历史预置记录（**已从系统移除**）：
  - 曾将输入 HAP 重签为 OpenHarmony release/os_integration profile 后以
    `ohos_prebuilt_etc("hap_store")` 预置到 `/system/app/com.sydxky.hapkit/`，
    并在 `install_list.json` 中加入对应 `app_dir`；该 HAP 含 8 个 native `.so`，
    曾配套使用内核 ext4 `FS_IOC_ENABLE_CODE_SIGN` 修复
    （`kernel_ext4_code_sign_ioctl.patch`，该补丁仍保留在源树和补丁目录）。
  - 曾为修复启动闪退在 `preinstall-config/hms_compat/` 增加
    `@hms:hds.hdsBaseComponent`、`@hms:hds.hdsMaterial`、
    `@hms:collaboration.systemShare` 兼容 stub 并安装到
    `/system/etc/abc/hds/`、`/system/etc/abc/collaboration/`。
  - 现已按要求完全移除 HAP_STORE 系统预置：
    `vendor/lenovo/wt86528/preinstall-config/HAP_STORE_2.3.13.hap`、
    `hms_compat/` 与 `README.md` 已删除；`preinstall-config/BUILD.gn` 移除
    `hap_store` 及三个 `ohos_abc` 目标；`install_list.json` 移除
    `/system/app/com.sydxky.hapkit`；`system.img` 中不再包含
    `/system/app/com.sydxky.hapkit`、`/system/etc/abc/hds/*` 和
    `/system/etc/abc/collaboration/systemshare.abc`。
  - 历史重新签名步骤与验证过程见 `PORTING_STATUS.md` 中相关历史章节。
- 底部三电容键的 OpenHarmony 菜单键映射使用产品文件
  `vendor/lenovo/wt86528/etc/keymap/default_keymap.pro`（内容为
  `HOS_KEY_MENU 139 2078 HOS_KEY_FUNCTION`），由
  `vendor/lenovo/wt86528/etc/BUILD.gn` 的 `keymap_default` 目标安装到
  `/vendor/etc/keymap/default_keymap.pro`；配套的官方系统配置放行补丁为
  `multimodalinput_exceptional_keys_function.patch`。
  旧版 `kernel_source_msm8916.patch`、`kernel_ohos_drivers.patch` 和
  `kernel_mainline_ohos7_compat.patch` 作为历史归档/未合入源树 fallback
  保留；当前源树已包含相应 7.0 驱动，不再重复应用。
- 若回退到官方 `kernel/linux/linux-6.6` 树，则仍应用官方
  `oh_headers.patch`、`kernel_linux_6.6_wt86528.patch`、官方 HDF patch 与
  common_modules；官方树保持干净。
