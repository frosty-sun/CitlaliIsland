# CitlaliIsland

《原神》国服 `YuanShen.exe` / 国际服 `GenshinImpact.exe` 的游戏增强插件 DLL。  
通过共享内存接收宿主程序配置并调用 MinHook 修改游戏内行为，无外部运行时依赖。

## 为什么选择 C++20

- 插件需要以原生 DLL 形式注入游戏进程，直接调用 IL2CPP 生成的机器码函数和托管对象布局；
- 需要 MinHook 做内联 Hook、直接修改指令（NOP / mov 等补丁）、特征码扫描和 SEH 异常保护；
- 游戏版本更新时，主要工作是重新定位特征码与少量结构偏移，C++ 能以最小改动直接处理；
- Release 使用静态 CRT，无外部运行时依赖，单个 DLL 即可投放。

## 架构

```
src/
  main.cpp                  DLL 入口：转交 PluginApp 会话
  prelude.h                 Windows / 标准库常用头文件
  plugin.h                  项目统一先导头（所有 .cpp 首先包含）
  contract/                 共享内存 ABI（布局不可随意改动）
    Offsets.h               Slot 枚举与 45 槽位 DWORD OffsetTable
    SharedConfig.h          144 字节配置前缀 + OffsetTable，static_assert 校验
  interop/
    Managed.h               IL2CPP 字符串/List/Array/指针读取辅助与输入设备枚举
  runtime/                  平台与基础服务
    GameImage.*             游戏模块基址 / RVA 换算 / 国服国际服判断
    MemoryScanner.*         特征码编译（字节+掩码+锚点）与扫描
    BytePatch.*             固定容量指令补丁存储与启停
    RuntimeLog.*            受 DebugMode 门控的日志输出
    WindowRouter.*          替换 Unity 窗口过程，处理热键与输入设备消息
    PadDetector.*           XInput / 键鼠活动检测与输入设备切换线程
    SceneGuard.*            千星奇域场景检测、白名单与文字染色
    HookUtil.h / Call.h     MinHook 安装与函数指针调用辅助
  client/                   游戏数据与接口层
    GameData.h              UI 路径、草地前缀、白名单、颜色常量
    Signatures.*            59 条特征码
    GameBridge.*            已解析游戏函数指针与 Unity/IL2CPP 调用封装
    OffsetResolver.*        特征码扫描、衍生偏移解析、外部偏移补全
  modules/                  功能模块
    ModuleState.h           模块共享服务集合与场景门控辅助
    CameraModule.*          反角色虚化、水下马赛克、迷雾、镜头特写
    RenderModule.*          帧率、隐藏草地、伤害跳字
    InterfaceModule.*       任务横幅、玩家信息/UID 水印、时间页面加速、秘境开图、派蒙菜单折叠
    GameplayModule.*        树脂过滤、跳过对话冷却、队伍进度条、合成、凯瑟琳重定向、圣遗物锁定快捷键
    CompanionModule.*       显示派蒙
    InputModule.*           触摸模式、手柄热切换
    Engine.*                功能初始化、主 Hook 安装、逐帧分发
  app/
    PluginApp.*             会话映射、进程级编排、偏移解析、调试输出
vendor/minhook/             MinHook 1.3.4（BSD 许可，源码内置，无需 vcpkg）
```

## 构建

需要 Visual Studio 2022（MSVC v143 工具集）和 Windows 10/11 SDK：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Version 0.1.0
```

产物：

- `bin\x64\Release\CitlaliIsland.dll`
- `dist\CitlaliIsland_<Version>.dll`

`-Version` 是插件自身版本号（由根目录 `VERSION` 文件维护，省略时自动读取），当前为 `0.1.0`。  
插件版本与游戏版本解耦：当前适配游戏 7.3.0，更新插件只需发布新的插件版本，不需要修改宿主工具箱。  
如果 MSBuild 不在 PATH，可用 `-MSBuildPath <path-to-MSBuild.exe>` 指定。

## 宿主通信

- 共享内存名：`4F3E8543-40F7-4808-82DC-21E48A6037A7`
- 共享内存中只保留控制块 `SharedHeader`（`contract/SharedConfig.h`）：运行状态、`Uid`、偏移表、配置修订号 `config_revision` 以及 UTF-16 配置文件路径 `config_path`。
- 业务配置以 JSON 文件形式由宿主写入（`{"values": { ... }}`，键名与宿主插件清单一致），插件启动时读取一次，之后每帧检查 `config_revision`，变化即重新解析 `runtime/ConfigFile.cpp`，修改界面设置可在游戏运行中热生效。
- 未知配置键会被忽略、缺失键保留默认值，因此新增设置项只需宿主清单与插件解析两侧各自补一个键，无需再改动共享内存布局。

## 插件清单与发布

根目录的 `plugins.json` 是插件自带的工具箱界面清单（`island` 游戏增强 + `autopickup` 自动拾取），与工具箱内置兜底清单同构。Release 资产包含：

- `CitlaliIsland_<版本>.dll`
- `plugins.json`（新增/调整设置项时更新）

工具箱更新插件时会同时下载 DLL 与清单并写入 `{数据目录}\plugins\`，重启工具箱后按新清单渲染设置项，因此新增设置项不需要更新工具箱版本。

### 自动发布

仓库通过 GitHub Actions（`.github/workflows/release.yml`）在推送到 `main` 分支时检查 `VERSION` 是否推进：只有版本号高于推送前的版本时才会自动构建并发布 Release，未更新版本号的推送会跳过构建与发布（手动触发 `workflow_dispatch` 可强制构建）：

1. 读取 `VERSION` 文件作为版本号（标签 `v<version>`）；
2. 使用 MSBuild 执行 `build.ps1 -Configuration Release`；
3. 以最近一次 Release 之后的提交信息生成更新说明；
4. 创建或更新对应标签的 GitHub Release，并上传 DLL 与 `plugins.json`。

发布新版本时只需更新 `VERSION`（以及必要时的清单/配置键），合并到 `main` 即可。
- 默认由 `client/OffsetResolver.cpp` 按特征码解析全部偏移；若宿主把 `HostSuppliesOffsets` 置为 `TRUE`，则采用宿主在偏移表中填入的 RVA，仅对缺失的衍生偏移自行补扫。

## 功能列表

- 视野（FOV）覆盖
- 反角色虚化、移除水下马赛克、移除迷雾、隐藏草地
- 目标帧率与后台限帧（千星奇域内锁 60 帧）
- 移除队伍配置进度条、隐藏地图任务横幅、移除元素爆发镜头特写、移除伤害跳字
- 触摸模式、手柄热切换
- 树脂列表过滤（原粹/原石/脆弱/须臾/浓缩）
- 显示派蒙、隐藏玩家信息、隐藏 UID 水印
- 调整时间页面跳过动画
- 合成快捷键与合成入口重定向
- 圣遗物锁定快捷键（在圣遗物详情界面锁定/解锁当前圣遗物）
- 秘境中允许打开地图
- 移除对话跳过冷却
- 凯瑟琳每日委托入口重定向
- 派蒙菜单折叠（千星奇域商城/推荐入口）
- 自动拾取（1~4 星掉落物 / 圣遗物 / 采集物分类、三组黑名单预设）
- 千星奇域场景检测与白名单
