# LCAppUpdater

LiveContainer 的宿主插件：从已配置的 HTTPS 源检查访客 App 更新，并管理全局 Tweaks 中独立 dylib 的更新、签名和回退。自 v0.3.0 起内置 LCGridLayout v0.0.6 网格、多空间、排序、背景和原生列表切换；只需安装一个 `LCAppUpdater.dylib`。目标平台为 **iOS 15+ 真机（arm64）**；macOS 只是构建环境。

## 安装或升级

**从双插件迁移到 v0.3.0：先备份旧版文件，在宿主原生模块管理中删除独立的 `LCGridLayout*.dylib`，保留网格偏好和 `Library/Application Support/LCGridLayout/`，再更新 LCAppUpdater。** 完成签名后完全退出宿主再打开。不支持两个网格同时加载；若需回退，先恢复旧版 LCAppUpdater 再恢复独立网格。

1. 从 [最新正式版](https://github.com/DeraDream/LCAppUpdater/releases/latest) 下载 `LCAppUpdater.dylib`，或按下文自行构建。升级前保留一份可用的旧版文件。
2. 在 LiveContainer 的「模块」（部分版本称「插件」）页导入到**全局 Tweaks 根目录**。升级时替换原文件，不要同时启用两份，也不要导入访客 App 的插件目录。
3. 在模块根目录点右上角签名按钮，使用宿主当前证书签名。完成后**完全退出 LiveContainer，再重新打开**。停用或移除插件后同样需要重启宿主。

## macOS 自构建

**准备环境。** Intel Mac 和 Apple Silicon Mac 均可使用同一脚本交叉编译。安装完整版 Xcode（含 iOS 平台支持）和 Python 3，并首次打开 Xcode 完成组件安装。仅安装 Command Line Tools 不包含 iPhoneOS SDK。用终端确认工具可用：

```sh
xcodebuild -version
xcrun --sdk iphoneos --show-sdk-path
python3 --version
```

如果提示找不到 `iphoneos`，先在 Xcode 设置中确认已安装 iOS 平台；若 `xcode-select -p` 指向 `/Library/Developer/CommandLineTools`，可在当前终端运行 `export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer`（按实际安装位置调整），再重试。

**获取源码并构建：**

```sh
git clone https://github.com/DeraDream/LCAppUpdater.git
cd LCAppUpdater
# 默认构建 main；如需复现正式版，可先运行 git checkout v0.1.8（替换为所需标签）
bash build.sh
```

产物为 **`build/LCAppUpdater.dylib`**。脚本用 Python 将 `src/core.js` 嵌入插件，读取 `VERSION` 设置动态库版本，再用 iPhoneOS SDK 编译、临时签名（ad hoc）并校验签名及 arm64 架构。无需安装 npm 依赖或配置开发者证书。**构建时的临时签名不替代设备上的宿主签名**；将产物传到设备后，按上面的安装步骤操作。

**可选：运行与 CI 相同的测试。** 在仓库根目录执行；JS 测试另需支持 `node --test` 的 Node.js，C 测试使用 macOS 的 `cc`：

```sh
node tests/core.js
node --test tests/regression.js
mkdir -p build/tests
cc -Wall -Werror tests/module_commands.c -o build/tests/module_commands && build/tests/module_commands
cc -Wall -Werror tests/package_cleanup.c -o build/tests/package_cleanup && build/tests/package_cleanup
xcrun --sdk macosx clang -fobjc-arc -framework Foundation tests/module_list.m -o build/tests/module_list && build/tests/module_list
```

没有 Mac 时，可在自己的 fork 中运行 **Actions → LCAppUpdater → Run workflow**，成功后下载并解压 `LCAppUpdater` 构建产物。参见[构建脚本](build.sh)和 [macOS CI 配置](.github/workflows/build.yml)。CI 验证编译、签名结构和自动化测试，不代替设备上的加载与交互验证。

## 使用和限制

- 从标准偏好 LCAltStoreSourceURLs 读取 HTTPS 源。进入源或 App 页后检查，前台约每 5 分钟刷新，离开源页时也会尝试刷新。不会拦截原生刷新按钮。请求失败或格式不兼容的源会跳过，没提示不代表全部源都成功。
- 扫描 Documents/Applications 和共享目录。在 App 或源页检测到安装目录变化时会提前做本地扫描；安装元数据变化后通知内置网格刷新，拖动排序时延后处理，不额外请求源。按原始 Bundle ID 匹配，跳过隐藏、锁定及重复 ID。比较数字点分版本，不处理纯构建号升级或预发布版本。源内优先取首个有效 versions 项，多源取最高版本。同版本不同来源优先采用已保存源列表中靠前的源，请先核实信任的源。
- 更新提示行位于搜索栏下方。切回 App 页时先显示本次运行已有的检查结果，源刷新或本地版本比对完成后再更新；显示已有结果不会额外请求网络。网格模式预留 34 点，搜索栏收起时移到标题下，无更新时回收。原生模式使用列表顶部内边距。点按单项可确认更新，多项可在半屏列表中逐个或全部更新。下载时显示居中磨砂弹窗，展示应用、版本、实际下载量和速度。已知总大小时显示进度条与百分比，批量任务显示当前序号。取消下载会同时停止后续队列。下载完成后通过 InstallAppNotification 交给宿主安装本地 IPA。出现同名应用时，选择现有 .app 目录覆盖，选择“安装为新 App”会创建另一份。仅在宿主完成且版本匹配后推进队列。原生终止后自动清理等待状态，若宿主版本不兼容，可在确认安装已终止后点击提示行手动清除等待。下载和安装等待上限分别为 30 分钟和 10 分钟。插件不校验 IPA 内容，不自动备份或保证保留数据。
- 源页用方块展示源图标、名称、应用数和更新数量。搜索可匹配源名、应用名或 Bundle ID。点击方块打开应用列表，版本下方最多显示两行简介（优先使用源提供的副标题，其次为应用描述）；点击数字仅看更新，点应用行查看完整简介和版本记录。长按可刷新单源、复制地址或进入原生管理页面。右上角 ＋ 也会切回原生页面，完成添加或删除后切到 App 再返回即可恢复网格。
- 源内安装和更新只使用所选源。确认后切到 App 页复核安装状态及下载地址，无法自动切换时需在 20 秒内手动切换。卸载复用 LCGridLayout 0.0.6 的确认流程，不直接删除文件。没有兼容的网格接口时，提示通过 App 页长按卸载。共享应用须先解除共享，受限或重复 ID 的应用禁用操作。
- 仅支持四标签布局和 HTTPS 源。来源加载失败时显示重试，未提供下载链接的应用可查看详情。首次使用先检查源页是否正常显示、弹窗是否能关闭以及切换标签后能否恢复原页面。
- 验证时先用测试应用。运行 `node tests/core.js` 和 `node --test tests/regression.js`，再在手机确认同版本显示卸载提示、低版本显示更新、未安装保留安装。检查取消安装不会继续队列，更新后数据可读，卸载后恢复安装。另测多源、多应用以及内置网格和原生列表两种模式。

## 许可和对应源码

合并版按 [GNU AGPL-3.0](LICENSE) 分发。网格基于 [Kan9e/LCGridLayout v0.0.6](https://github.com/Kan9e/LCGridLayout/tree/7d6d4efb406acb0f17cb103fd7fdb3017c0b024a)，保留[原作者及衍生维护者声明](vendor/LCGridLayout/NOTICE.md)。2026-12-13 起本库将网格编入同一动态库，并直接接入更新提示行和长按更新菜单。每版完整对应源码与构建脚本见本仓库相应 Git 标签。

## 上游接口

- [源解析与原生按钮](https://github.com/LiveContainer/LiveContainer/blob/5e25b29/LiveContainerSwiftUI/Views/LCAltStoreSourcesView.swift)
- [安装通知接收](https://github.com/LiveContainer/LiveContainer/blob/5e25b29/LiveContainerSwiftUI/Views/AppList/LCAppListView.swift)
- [应用元数据](https://github.com/LiveContainer/LiveContainer/blob/5e25b29/LiveContainerSwiftUI/Models/LCAppInfo.m)

## App 更新角标

蓝色圆形上箭头出现在有更新的图标右上角，不拦截点击。LCGridLayout v0.0.6 的关闭按钮显示时，箭头移到左上角。原生列表按版本标签中的 Bundle ID 匹配，网格按存储位置、包标识和应用目录匹配。角标与顶部提示共用更新结果，更新完成并重新扫描后消失。仅在 LiveContainer 内显示。实机需检查快速滚动复用时是否短暂错位、切换页面和更新后是否清除。

## 增强列表的长按菜单

长按网格 App 仍显示插件自己的操作菜单。若能核对原生行的 Bundle ID 和应用目录，会将宿主提供的数据目录、启动等操作直接加入同一菜单，保留容器选择等原有子菜单。增强模块列表同样将匹配到的原生重命名、删除等操作与签名、更新等并列。无需切到原生列表或再次长按。内置 TweakLoader 保持只读；未加载的原生行、身份不唯一、受限 App 或宿主接口不兼容时，只显示可用的插件操作。

## 网格长按更新

适配 LCGridLayout v0.0.6 的 LGGridController。检测到新版且没有更新任务时，长按网格图标会尝试追加“更新到 版本 · 下载域名”。按网格单元的完整标识匹配，改名不影响选择。点击后只排入这一项，沿用 App 页原生安装流程。若菜单打开期间更新信息改变，请关闭后重新长按。未适配原生列表菜单。实机需验证菜单显示、取消、同名应用、替换确认和升级后入口消失。


## 模块更新

打开「模块」（插件）根页即可查看版本，不再需要弹出半屏面板。可管理的模块右侧保留启停开关：平时只显示开关，有新版时才额外显示「更新」。启停操作交给同名原生行处理，以同步宿主状态；若无法可靠匹配原生开关，会转入原生列表让用户手动切换，不另行改名。长按可签名、检查更新、查看日志、设置更新源或回退。首次进入会检查已绑定模块；再次进入时沿用已有结果，距上次检查满 5 分钟则自动再查，也可下拉刷新。检查和下载会访问相应发布者的服务器。

顶部保留宿主的全局签名和 ＋ 菜单。内置 TweakLoader 只读；文件夹、框架及其他无法管理的条目交给原生页面。模块根页右下角的图标表示当前模式：拼图为增强列表，三横线列表为原生列表。点按即可来回切换；在原生列表可使用宿主的文件夹导航、重命名及删除。切到其他标签再返回根页也会恢复增强列表；无法识别原生根页时不替换。

- 首版管理 Documents/Tweaks 根目录的独立 arm64 iOS dylib，包含停用项。不处理 TweakLoader、框架、子目录、通用二进制和超过 64 MiB 的文件。
- 兼容 LiveContainer 导入时产生的 44 和 28 字节路径记录。预置 LCAppUpdater 和 LCGridLayout 0.0.6 的已知构建 UUID。无法识别的第三方模块需填写已安装版本与 GitHub 的 owner/repo。默认匹配仓库名或自定义基础名加 .dylib，支持 _v1.2.3、-v1.2.3 和 -1.2.3 后缀。只接受最新正式版中的唯一匹配文件及 SHA-256。自己构建时，VERSION 指定 LCAppUpdater 的 Mach-O current_version。
- 自定义源可填写直接指向 .json 的 HTTPS 地址。清单包含 version、downloadURL、sha256 和可选的 body。下载地址需为 HTTPS .dylib 直链，sha256 为 64 位十六进制字符串。校验值来自同一个发布者，不能代替对发布者的信任。
- 确认后下载并检查文件摘要、架构、系统版本和构建标识，调用宿主 LCUtils 签名。签名接口返回成功后检查签名结构与 UUID，备份旧文件并用同名文件原子替换。文件名、停用后缀不变，版本以面板为准。签名结构检查不能保证设备接受签名。模块自更新同样需要完全退出后重开。
- 备份在 Library/Application Support/LCAppUpdater/Modules 下，使用文件名和内容摘要定位。更名可能导致找不到备份。回退会用当前证书重签。若新版导致宿主无法启动，面板无法执行回退，请保留独立的可用安装文件。
- 尚需真机验证模块管理入口、证书不可用时的错误提示、更新和回退后的加载结果，以及停用状态是否保留。

## 签名反馈与启动清理

- 在原生「插件」页点击顶部签名图标时，插件观察 LiveContainer 对 Tweaks 目录的签名回调，显示进度，并在收到回调后弹窗报告结果；已有宿主弹窗时改用横幅，避免覆盖。结果弹窗中「确定」仅关闭提示，红色「关闭 App」立即终止当前 LiveContainer 进程。若识别到原生签名按钮的点按，但 2 秒内未观察到签名开始，只提示尚未收到回调，不判定成功或失败。此点按提示依赖宿主工具栏的辅助功能标签。
- 模块行不单独显示签名按钮。需要单独签名时，长按模块选择「签名」，使用当前证书重签该模块的临时副本，检查签名结构、UUID 和原文件摘要后再原子替换。不会改变版本、启用状态和上一版本回退记录。无法识别的文件会提示原因。
- 宿主启动时只扫描 Documents/Inbox 和临时目录的第一层。仅清理启动前遗留、名称严格匹配 LCUpdater-大写UUIDv4.ipa 的普通单链接文件。不会递归删除文件夹、跟随符号链接或清理其他名称的 IPA。请勿将个人文件命名为这一保留格式。
