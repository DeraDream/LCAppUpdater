# LCAppUpdater 实验版

独立的 LiveContainer 宿主插件，按上游 5e25b29 编写。无需 LCGridLayout。当前仅在 Windows 跑过 JS 逻辑测试，尚未编译和实机验证。

## 构建

在装有完整 Xcode、iPhoneOS SDK 和 Python 3 的 Mac 上运行 `bash build.sh`。输出为 `build/LCAppUpdater.dylib`，arm64，最低 iOS 15，临时签名。也可以把项目放入自己的 GitHub 仓库，在 Actions 运行 LCAppUpdater 并下载同名构建产物。导入全局 Tweaks 后，先用 LiveContainer 当前证书在插件根目录点击签名，再完全退出重开。请仅通过已有的宿主插件加载功能加载，勿放到访客 App 内。测试前备份数据。停用时移除该插件并重启宿主。

## 使用和限制

- 从标准偏好 LCAltStoreSourceURLs 读取 HTTPS 源。进入源或 App 页后检查，前台约每 5 分钟刷新，离开源页时也会尝试刷新。不会拦截原生刷新按钮。请求失败或格式不兼容的源会跳过，没提示不代表全部源都成功。
- 扫描 Documents/Applications 和共享目录。按原始 Bundle ID 匹配，跳过隐藏、锁定及重复 ID。比较数字点分版本，不处理纯构建号升级或预发布版本。源内优先取首个有效 versions 项，多源取最高版本。同版本不同来源优先采用已保存源列表中靠前的源，请先核实信任的源。
- 更新提示行位于搜索栏下方。网格模式预留 34 点，搜索栏收起时移到标题下，无更新时回收。原生模式使用列表顶部内边距。点按单项可确认更新，多项可在半屏列表中逐个或全部更新。下载时显示居中磨砂弹窗，展示应用、版本、实际下载量和速度。已知总大小时显示进度条与百分比，批量任务显示当前序号。取消下载会同时停止后续队列。下载完成后通过 InstallAppNotification 交给宿主安装本地 IPA。出现同名应用时，选择现有 .app 目录覆盖，选择“安装为新 App”会创建另一份。仅在宿主完成且版本匹配后推进队列。原生终止后自动清理等待状态，若宿主版本不兼容，可在确认安装已终止后点击提示行手动清除等待。下载和安装等待上限分别为 30 分钟和 10 分钟。插件不校验 IPA 内容，不自动备份或保证保留数据。
- 源页用方块展示源图标、名称、应用数和更新数量。搜索可匹配源名、应用名或 Bundle ID。点击方块打开应用列表，点击数字仅看更新，点应用行查看版本记录。长按可刷新单源、复制地址或进入原生管理页面。右上角 ＋ 也会切回原生页面，完成添加或删除后切到 App 再返回即可恢复网格。
- 源内安装和更新只使用所选源。确认后切到 App 页复核安装状态及下载地址，无法自动切换时需在 20 秒内手动切换。卸载复用 LCGridLayout 0.0.6 的确认流程，不直接删除文件。没有兼容的网格接口时，提示通过 App 页长按卸载。共享应用须先解除共享，受限或重复 ID 的应用禁用操作。
- 仅支持四标签布局和 HTTPS 源。来源加载失败时显示重试，未提供下载链接的应用可查看详情。首次使用先检查源页是否正常显示、弹窗是否能关闭以及切换标签后能否恢复原页面。
- 验证时先用测试应用。运行 `node tests/core.js` 和 `node --test tests/regression.js`，再在手机确认同版本显示卸载提示、低版本显示更新、未安装保留安装。检查取消安装不会继续队列，更新后数据可读，卸载后恢复安装。另测多源、多应用以及有无 LCGridLayout 两种环境。

## 上游接口

- [源解析与原生按钮](https://github.com/LiveContainer/LiveContainer/blob/5e25b29/LiveContainerSwiftUI/Views/LCAltStoreSourcesView.swift)
- [安装通知接收](https://github.com/LiveContainer/LiveContainer/blob/5e25b29/LiveContainerSwiftUI/Views/AppList/LCAppListView.swift)
- [应用元数据](https://github.com/LiveContainer/LiveContainer/blob/5e25b29/LiveContainerSwiftUI/Models/LCAppInfo.m)

## App 更新角标

蓝色圆形上箭头出现在有更新的图标右上角，不拦截点击。LCGridLayout v0.0.6 的关闭按钮显示时，箭头移到左上角。原生列表按版本标签中的 Bundle ID 匹配，网格按存储位置、包标识和应用目录匹配。角标与顶部提示共用更新结果，更新完成并重新扫描后消失。仅在 LiveContainer 内显示。实机需检查快速滚动复用时是否短暂错位、切换页面和更新后是否清除。

## 网格长按更新

适配 LCGridLayout v0.0.6 的 LGGridController。检测到新版且没有更新任务时，长按网格图标会尝试追加“更新到 版本 · 下载域名”。按网格单元的完整标识匹配，改名不影响选择。点击后只排入这一项，沿用 App 页原生安装流程。若菜单打开期间更新信息改变，请关闭后重新长按。未适配原生列表菜单。实机需验证菜单显示、取消、同名应用、替换确认和升级后入口消失。


## 模块更新

打开「插件」页，点击下方的「模块更新」。在管理面板长按模块，可检查更新、查看日志、设置更新源或回退。原生长按菜单仍负责重命名和删除。首次进入会检查已绑定的模块，再次进入时最多每 30 分钟自动检查一次，也可手动刷新。检查和下载会访问相应发布者的服务器。

- 首版管理 Documents/Tweaks 根目录的独立 arm64 iOS dylib，包含停用项。不处理 TweakLoader、框架、子目录、通用二进制和超过 64 MiB 的文件。
- 兼容 LiveContainer 导入时产生的 44 和 28 字节路径记录。预置 LCAppUpdater 和 LCGridLayout 0.0.6 的已知构建 UUID。无法识别的第三方模块需填写已安装版本与 GitHub 的 owner/repo。默认匹配仓库名或自定义基础名加 .dylib，支持 _v1.2.3、-v1.2.3 和 -1.2.3 后缀。只接受最新正式版中的唯一匹配文件及 SHA-256。自己构建时，VERSION 指定 LCAppUpdater 的 Mach-O current_version。
- 自定义源可填写直接指向 .json 的 HTTPS 地址。清单包含 version、downloadURL、sha256 和可选的 body。下载地址需为 HTTPS .dylib 直链，sha256 为 64 位十六进制字符串。校验值来自同一个发布者，不能代替对发布者的信任。
- 确认后下载并检查文件摘要、架构、系统版本和构建标识，调用宿主 LCUtils 签名。签名接口返回成功后检查签名结构与 UUID，备份旧文件并用同名文件原子替换。文件名、停用后缀不变，版本以面板为准。签名结构检查不能保证设备接受签名。模块自更新同样需要完全退出后重开。
- 备份在 Library/Application Support/LCAppUpdater/Modules 下，使用文件名和内容摘要定位。更名可能导致找不到备份。回退会用当前证书重签。若新版导致宿主无法启动，面板无法执行回退，请保留独立的可用安装文件。
- 尚需真机验证模块管理入口、证书不可用时的错误提示、更新和回退后的加载结果，以及停用状态是否保留。
