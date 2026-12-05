# 重要声明

> **本文档由 DSH 维护。** 文档内容随开发分支更新，以上游许可证原文为准。

---

## 一、这是什么

本仓库是 **Lume Desktop**（Windows 桌面美化客户端：壁纸、桌面组件、任务栏、Dock、灵动岛、音乐等）
源码的**个人开发分支**，不是官方发布渠道。

- 上游项目：<https://github.com/HloongDev/Lumedesktop>
- 本分支基于上游 `1.1.6` 源码导出（上游源码提交 `a38f30bf86b495d70ab45ba488acd088090ac44e`，见 `SOURCE-REVISION.txt`）
- 本分支的主要目的：让 Lume 能够选择使用 **Wallpaper Engine** 的壁纸

## 二、归属与许可

1. 本项目**基于 Lume 源码开发**，著作权归上游作者所有，本分支不主张任何新的版权。
2. **开源声明、许可证与第三方组件说明一律沿用源项目**，未作修改：
   - `LICENSE` — GNU AGPL-3.0
   - `THIRD-PARTY.md` — 第三方组件与各自许可
   - `licenses/`、`native-rebuild/licenses/`、各 `*NOTICE*` / `*SOURCES*` 文件
3. 本分支作为衍生作品，同样按 **AGPL-3.0** 提供，不附加任何额外条款。
4. 仓库内不包含商业字体、付费素材或上游未提供的第三方资产；Wallpaper Engine 本体与创意工坊内容
   属于 Valve / 各作者，本仓库不分发、不打包。

## 三、使用范围与免责

1. **仅供个人使用**，不用于分发、转售、商业用途或对外提供服务。
2. **开发版未经过大规模测试**：仅在作者本机与少量环境中验证，可能存在缺陷、数据丢失或兼容性问题。
3. 不提供任何形式的保证（明示或默示），使用风险自负。
4. **与上游官方安装包无关**。基于本分支构建的程序出现问题时，请勿向上游项目报告，也不要把本分支的
   构建产物当作官方版本传播。

## 四、本分支新增的主要功能

### 可选择 Wallpaper Engine 壁纸

Lume 原本只能播放自己库里的视频/图片壁纸。本分支把本机已安装的 Wallpaper Engine（Steam 创意工坊
与本地项目）接入「我的壁纸」，作为一个独立的来源分组：

- **来源分组**：壁纸页新增「来源」下拉，可在 `Lume 渲染` 与 `WE 创意工坊 / WE 本地项目` 之间切换。
- **索引与识别**：通过注册表定位 Steam 与库目录（`libraryfolders.vdf`），读取每个项目的 `project.json`，
  得到标题、类型（视频 / 场景 / Web / 应用）、文件大小与可播放性。
- **缩略图**：把各项目的预览图复制到 Lume 自己的缓存目录，通过独立的虚拟主机
  （`lume-we.local`）提供给页面，页面不直接读取 Steam 目录。
- **切换壁纸**：点击卡片时，先停止 Lume 自身的播放，再调用 Wallpaper Engine 的命令行
  （`-control openWallpaper -file <project.json> -monitor <n>`）由引擎完成切换。
- **类型如实标注**：场景（scene）与 Web 项目无法由 Lume 自身的播放器渲染，仍会列出但标注为
  「场景壁纸 / Web 壁纸」，不伪装成视频。

### 改动范围

| 位置 | 内容 |
|---|---|
| `native-rebuild/core/wallpaper/wallpaper_engine.*` | Steam 库解析、项目扫描、安全 id、预览缓存 |
| `native-rebuild/core/wallpaper/wallpaper_engine_snapshot.*` | 发给页面的数据形状 |
| `native-rebuild/platform/windows/wallpaper_engine_locator.*` | 注册表 → Steam 库 → 引擎安装位置 |
| `native-rebuild/platform/windows/wallpaper_engine_cli.*` | 调用引擎命令行 |
| `native-rebuild/apps/shell/wallpaper_session.cpp` | 接入扫描、缩略图与切换 |
| `native-rebuild/core/ui/wallpaper_page_protocol.*` | 新增 `applyExternal` 动作 |
| `native-rebuild/ui/*` | 来源下拉、卡片分组、契约校验、CSP |
| `native-rebuild/tests/unit/wallpaper_engine*` | 对应的单元测试 |

上游代码结构、构建流程与测试保持可用；未改动的部分与上游一致。

## 五、构建与运行

构建步骤与上游一致，见 [`BUILDING.md`](BUILDING.md)。需要注意：

- 打包/运行需要 **Wallpaper Engine** 已安装且正在运行，切换命令才有效；未安装时壁纸页的该来源为空。
- 本分支的构建产物**未签名**，Windows SmartScreen 可能提示。
- 若在同一台机器上同时运行官方版与本分支构建，两者会共用同一份 WebView2 配置目录，
  请避免同时启动。

## 六、已知限制

- 场景（scene）与 Web 类型项目只能列出并交给引擎切换，Lume 自身无法渲染。
- 创意工坊项目的预览图缺失时，卡片显示为占位色块。
- 多显示器场景下目前固定由主显示器接收切换命令。
- 开发版没有自动化回归覆盖全部 UI 路径，部分边界情况可能未处理。

---

## English summary

This repository is a **personal development branch** of [Lume Desktop](https://github.com/HloongDev/Lumedesktop),
intended **for personal use only** and **not extensively tested**. Its main addition is the ability to browse and
apply **Wallpaper Engine** wallpapers (Steam Workshop and local projects) from Lume's wallpaper page.

All licensing and third-party notices are inherited unchanged from the upstream project: this branch is distributed
under **AGPL-3.0** (see `LICENSE`, `THIRD-PARTY.md`). Wallpaper Engine itself and Workshop content belong to Valve and
their respective authors; this repository neither bundles nor redistributes them.

No warranty of any kind. This is not an official release; please do not report issues caused by this branch to the
upstream project.

*This document is maintained by DSH.*
