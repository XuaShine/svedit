# SVEdit 弹窗三档定尺寸规范、图标与核心交互改造指南

本文档涵盖全部 5 项核心改造与 6 项扩展增强（A–F），均基于纯 Qt 5.15 Widgets 软渲染，确保 CentOS 7 + VNC 环境零 OpenGL 依赖、零帧率卡顿。

## 1. 三档固定尺寸规范（杜绝切换弹窗忽大忽小）

所有高频弹窗不再依赖内容自动撑开，而是通过 `setProperty("sizeTier", ...)` 锁定统一几何尺寸：
- **标准模态框（`sizeTier = "standard"`，固定 `600×360`）**：TracePopup、UvmFieldEditorDialog、SearchWindow、SettingsDialog、NewProjectDialog。所有模态框共享同一头部高度（36px）、同一底部操作栏高度（40px）与内部滚动区，切换时视觉焦点零抖动。
- **命令面板（`sizeTier = "palette"`，固定 `540×330`）**：`Ctrl+Shift+P` 触发全局命令检索，`Ctrl+P` 触发项目文件快开，支持模糊匹配与键盘 `↑/↓/Enter` 直达。
- **轻浮层与贴边条（固定 `320px` 宽 / `42px` 高）**：HoverTooltip、右键菜单与持续自动补全下拉固定 `320px` 宽；内置拼音候选条固定 `42px` 单行贴边高度。

## 2. 统一 16px 单色矢量图标（src/app/IconFactory.h）

- 不引入 `QtSvg` 动态插件，全部图标用 Qt 原生 `QPainterPath` 在 16×16 网格上绘制并自动跟随 `theme.palette.color(QPalette::WindowText)` 变色；
- 覆盖工具栏、TracePopup 上下游方向、UVM 字段表、命令面板、导航历史前进/回退与设置分类图标，在 96 DPI VNC 下边缘锐利无模糊。

## 3. Ctrl + 左键双击跳转信号驱动（src/editor/EditorView_CtrlDblClickDriver.cpp）

- **Ctrl + 左键单击**保持原有「跳转到定义」不变；
- **Ctrl + 左键双击**拦截 Scintilla 默认选词事件，调用 `TraceService::findDrivers()` 直接跳至该信号的连续赋值、过程赋值或子模块输出端口驱动处；多驱动信号自动循环切换并在状态栏回显 `[1/N]`。

## 4. 持续顺滑自动补全（src/editor/AutoCompleteController.h）

- 开启「自动补全」总开关后，连续输入 `>= 2` 字符或输入 `.`、`::`、`` ` `` 时经 80ms 去抖自动弹出候选列表，并在光标后绘制淡色 Ghost Text；
- `↑/↓` 顺滑切换候选，`Tab` 确认上屏，`Enter` 默认直接换行不误抢焦点，`Esc` / 空格 / `;` 立即无感收起。

## 5. 编辑器与工作台增强（A–F 全量接入）

- **B. Sticky Scroll 作用域吸顶条**：在 `EditorView` 顶部挂载 24px `QFrame#sveditStickyHeader`，监听 `SCN_UPDATEUI` 更新当前 `module > always_comb > case (state)` 层级，单击即可跳回块首；
- **C. 导航历史回退/前进**：维护 `QVector<NavLocation>`（最大 50 条），提供 `Alt+←` / `Alt+→` 与工具栏下拉历史轨迹；
- **D. 底部面板一键最大化 + 可点击状态栏**：底栏标题右侧增加最大化切换按钮；状态栏的自动补全、读写着色、GV 模式与拼音中/英改为可点击 `QToolButton`；
- **F. 信号读写双色高亮**：在 Scintilla 中分配两个 Indicator（`INDIC_SIG_WRITE = 12` 暖琥珀半透明底框标识驱动/赋值，`INDIC_SIG_READ = 13` 冷蓝底框标识负载/读取），光标停在任意信号上即同步标注全模块读写分布。
