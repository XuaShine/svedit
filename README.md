# SVEdit

SVEdit 是一个面向 RTL / UVM 工程师的 Linux 原生代码编辑器，专注 Verilog / SystemVerilog / UVM
的日常阅读、搜索、跳转与信号追踪。它不是完整的 IDE，也不替代仿真、综合或时序分析工具。

> 有 macOS / Windows 版本需求的小伙伴，可以点击跳转查看[衍生版本](https://github.com/darphee1025/SVEdit)。

- **两种 Linux 免安装包**：CentOS 7.9 / Rocky 8.10 与 deepin 25 各自提供包含依赖的目录包，解压即运行；deepin 25 另提供使用系统 Qt 的 DEB。
- **双 Qt 基线**：Qt 5.15 基线覆盖 CentOS 7.9 与 Rocky 8.10；deepin 25 使用 Qt 6 构建。
- **为 HDL 阅读而做**：词法高亮、语义配色、模块层次、大纲、代码地图、F3 跳转与类型感知补全。
- **工程导航**：`.svedit-project` / `.f` 文件列表、文件夹项目（首次生成同名 `.svedit-project` + `-auto`，递归扫描 `.v/.sv/.vh/.svh`，按相对路径排序；监听目录结构变化自动刷新，扫描默认有文件/目录/深度/条目上限，可用 `-scan-max-*` 调整；文件可继续追加配置）、UVM 静态层次（单击创建位置、双击/Enter 类定义，路径栏可点段回创建/定义、末段 `›` 下钻子组件并在同一菜单切换多条实例路径、`进入 ▾` 同源；成员可切「仅本类 / 加用户父类 / 全部」三档，列可调可隐藏、父类来源分色）；跨模块接线从源码信号设起点、目标模块落终点，左栏「接线」页支持一始多终、路径与 diff 共用可调字号；另有驱动/负载追踪与只读模块图。
- **本地工作流**：整个项目搜索、任务/问题/Lint、文件对比（全路径标题、可切换实时编辑、可忽略空白与注释）、文件夹对比、Perforce、终端与可选外部 gvim；左栏与底栏可分别隐藏，保留页面和运行状态。
- **双平台验证**：Qt6 宿主与 Qt5/CentOS 7 基线分别构建和测试；真机桌面验收仍按验收指南执行。

## 主要功能

### 阅读与导航

- Verilog / SystemVerilog / UVM 高亮，端口方向、成对括号、语义名称与九套主题。
- Python / Tcl / Shell / YAML 词法高亮；Python 另有按缩进的代码折叠（含三引号文档字符串）与 `class`/`def` 大纲。
- YAML 键按顶层 / 二级 / 三级及更深分三种颜色（随主题推导），注释、字符串、数字、布尔/null、锚点/别名、标签、文档分隔与块标量标记分别取色；YAML 大纲只列有子项的容器键，Shell 大纲分函数/变量/引用，不展开控制流。
- 仿真日志（`.log`）分段高亮：UVM / Verilator / VCS / Questa 严重度整行上色与 xmsim 代码段告警，另按时间、`[ID]`、控制台提示符、分节线与启动参数分层着色；日志窗口与底栏日志页默认随包霞鹜文楷等宽，底栏 ⚙ 可同排设置日志字体与字号。
- 私有结构体转储（首行 `// Struct : …`）按头部注释自动识别并分列着色，顶部列号标尺对齐到每个数据列并支持右键切换 0/1 起；悬停或单击数据单元可看字段路径、位宽、数值与 union 分支，Cmdtype 撞数时可指定映射并记住。
- 超过 16 MiB 的任意文本文件（不限结构体转储）自动进入只读虚拟视图：启动只读文件头与按需索引，不把整篇文本读入内存，按可见行流式渲染、支持滚动/跳行/选行复制，关闭标签立即停止索引并关闭文件释放缓存；该标签自动关闭代码地图但不改全局设置；当前可见行按编辑器同一词法器/主题做语法高亮（Verilog/SystemVerilog/UVM、Python、Tcl、Shell、YAML、日志/配置），结构体转储仍保留分列着色、顶部列号标尺（右键切换 0/1）与字段悬停/单击释义，普通大小文件仍走原有可编辑路径。
- 项目模块树、文件视图、大纲（参数/子模块/端口/状态机/隐式/信号/函数任务分组，状态机项可单击跳 case 头、双击/F3 开状态图、右键跳当前态赋值行/分支/复制选择子）、代码地图、隐式线网标记与改动脉条。
- F3 定义跳转与 `Ctrl+单击` 点击位置定义跳转（非 ANSI 端口在端口表行与方向声明行之间循环）、工具栏「赋值」跳转（跨模块先停在模块边界）、右键「向上一级 / 进入子模块」、`Ctrl+Space` HDL/UVM 补全、UVM 字段编辑器（勾选决定是否进注册块，flags/进制按字段独立、多选批量应用改动）、代码片段、符号/数字悬停提示（对象式宏悬停额外给出常量表达式求值结果，支持链式 `` `宏 `` 引用；`define` 行上方按列显示最终值与引用宏的值，可在设置里关闭；系统任务/函数与 UVM 方法/宏悬停给出中文功能、返回值含义与详细说明）。
- 驱动/负载追踪树、信号路径图、只读模块图与可导出的 PNG。
- 文件拖入即打开：编辑区、标签栏与工具栏/状态栏等窗口空白处都接收本地文件，目录设为工作目录，已打开的文件只切换不重复。

### 编辑与工程

- case 分支跳转与状态跳转图（右键 case 列分支、大纲状态机分类、默认标签页并同步左栏「状态机」栏：上状态列表、下条件编号列表，单击状态聚焦、单击条件高亮且不清除聚焦、双击图或左栏状态/条件都跳源码、条件不再显示在图下方；简单/环路/SCC 三种布局、密集图自动 SCC、环路无共享边环对时圆环回退、SCC 兜底单列长链横向排布与侧轨/曲线避让状态框、default 目标认领、简单布局重叠线段分槽与端口分散、三种布局统一聚焦默认同时显示入线与出线并可再点状态框切换、双击图上状态框/连线或左栏状态/条件跳源码、可选「聚焦重绘」开启时只保留相连子图重新排布放大/关闭时完整布局淡化无关项、聚焦 SCC 子图同分量并排与抗交叉排序/选线、画布左键拖动平移/滚轮缩放/右键复原、同一对起止状态的多条件合并为一条线并在左栏逐条点选高亮/双击跳源码、状态值可选显示（参数表达式按声明顺序求值）、线色按源状态、条件具体/序号/智能三档）。
- verilog-mode 风格格式化（单行实例参数块空白归一、多行赋值续行对齐、续行上的跨行调用括号按实际对齐后列计算、跨行括号与拼接/字符串列表按开括号列对齐、端口声明续行名字对齐、多行 `parameter`/`localparam` 块名字与 `=` 列对齐、case 标签独占行时语句体再缩一级）、多条目剪贴板历史（左侧栏面板，滚轮/快捷键翻历史、搜索筛选、`Ctrl+P` 固定跨会话、设置按钮调整条目字体与字号并记忆、右键条目菜单、插入一步撤销，列表按实际高度铺满不留固定空白）、列编辑、代码块、Verilog AUTO 与可选 Emacs 后端。
- 标签可拖出为独立编辑窗口（带路径栏与状态行，关闭时归位或按设置关闭其中的标签）；路径条最右侧设置按钮可切换共用一栏或上下分开显示（分开时默认层次顶栏、路径底栏，可互换并隐藏模式按钮）。
- 新建模板、用户 `.tmpl` / `.snippet`、文件头与模块例化生成。
- 五页签搜索、项目搜索、任务标签（源码里加粗正体、按优先级着色并与任务面板同色）、问题面板、当前 HDL 文件实时结构与预处理诊断、非注释代码行含非英文字符的警告（注释与字符串除外，可 `lint_off` 抑制）、内置 Lint、slang/Verilator 及带 VCS/Xcelium 模板的自定义工具。
- 自然宽度标签、超长当前标签栏内省略与 `»N` 折叠搜索、文件对比（完整绝对路径标题、左右/上下分栏或单页合并视图、可切换「编辑」实时写回并刷新差异，「比较选项」里可忽略空白、忽略文件头或全部注释；大文件用公共前后缀与唯一行锚点对齐，不会因插入一段而整篇标红）、按相对路径并排的文件夹对比（单栏五列 / 双栏左右两树 + 中间差异列，逐行对齐、滚动同步；比较只读，单侧文件可双击打开对比或右键复制到另一边）、Perforce 多选添加/版本历史/提交、完整终端或行式终端、GV 三态模式与内置拼音（六套候选框主题、,/. 翻页、大小写保留，以及 HDL/UVM 注释词组、视频编解码优先词、分段/整句/简拼/纠错与本地学习）。

完整操作、项目文件语法、参数与边界见[使用指南](docs/使用指南/00-导读.md)；应用内按 **F1**
可查找同一份指南构建出的离线 HTML。

## 运行

每次发布 tag 会自动产出三类文件及各自 `.sha256`：

| 系统 | 下载文件 | 依赖方式 |
|---|---|---|
| CentOS 7.9 / Rocky 8.10 | `svedit-centos7-v*.tar.gz` | Qt5 与应用依赖随包，免安装 |
| deepin 25 / Qt6 | `svedit-deepin25-v*.tar.gz` | Qt6 与应用依赖随包，免安装 |
| deepin 25 / amd64 | `svedit-deepin25-v*.deb` | 使用系统 Qt，apt 联网解析依赖 |

目录包任选对应平台的一份：

```sh
tar -xzf svedit-centos7-v*.tar.gz   # deepin 25 改用 svedit-deepin25-v*.tar.gz
cd svedit-centos7                   # deepin 25 改用 svedit-deepin25
./check_target_ready.sh .
./svedit
```

deepin 25 也可以用 DEB 安装（需要管理员权限）：

```sh
sudo apt install ./svedit-deepin25-v*.deb
svedit
```

请通过目录内的 `./svedit` 启动，不要直接运行 `bin/svedit`。入口脚本会设置资源路径、字体目录
和转发会话下的输入法策略。首次运行只创建当前用户的配置与会话数据，不向系统目录写入内容。

## 衍生版本

有 macOS / Windows 版本需求的小伙伴，可以点击查看 **[darphee1025/SVEdit](https://github.com/darphee1025/SVEdit)**（由 [darphee](https://github.com/darphee1025) 独立维护）。

它是本项目的第一个衍生版本：除继续提供 Linux 包外，补齐了 macOS（Apple Silicon）DMG/ZIP 与 Windows x64 绿色包，并带应用内检查更新；同时扩展了面向 RTL 验证的工作区，包括整工程波形扫描（优先 `sim/` 下的 VCD/FST，FSDB 调 nWave）、PDF / 表格 / Markdown / Draw.io 阅读、时序图编辑等，默认护眼米色与 GV Normal。该仓库从本仓库 `v261213.0` 起分叉，两个仓库按需选择性合入对方的更新，不保证完全同步；具体功能、平台支持与下载以该仓库说明为准。感谢 darphee 的维护与贡献！

## 从源码构建

依赖 CMake ≥ 3.22、C++17、Qt 5.15 或 Qt 6（Widgets/Test）与 X11 开发库。Scintilla、Lexilla、
字体和词库已随仓库提供。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSVEDIT_QT_MAJOR=6
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
./build/bin/svedit
```

Qt5 与 CentOS 7 容器基线流程见[运行、构建与环境变量](docs/使用指南/37-运行构建与环境变量.md)
和 [packaging/README.md](packaging/README.md)。

## 文档

- [使用指南](docs/使用指南/00-导读.md)：按主题拆分的完整操作说明，也是 F1 的唯一内容源。
- [离线使用说明](packaging/bundle/README-离线使用.txt)：目标机启动、输入法、字体与常见问题。
- [验收指南](验收指南.md)：功能验收步骤与真实环境记录要求。
- [开发进度](docs/m1-进度.md)：里程碑、设计与逐项变更记录。
- [项目与层次](docs/项目与层次.md)：项目索引的早期设计记录；当前操作以使用指南为准。
- [语义色档位](docs/语义色档位.md)：四档状态色定义、各主题实色与推导规则。

## 致谢

SVEdit 站在这些开源项目之上：

- [Qt](https://www.qt.io/)（5.15.2 / 6.x，LGPL-3.0 / GPL-3.0 / 商业许可）——界面、文件与绘图基础设施。
- [Scintilla](https://www.scintilla.org/) 5.6.9 与 [Lexilla](https://www.scintilla.org/Lexilla.html) 5.5.4
  （HPND）——编辑内核与词法器。
- [libghostty-vt](https://lib.ghostty.org/) 1.0.1（MIT）——完整终端后端的内核，静态链接。
- [霞鹜文楷等宽（LXGW WenKai Mono）](https://github.com/lxgw/LxgwWenKai)（SIL OFL-1.1）——默认等宽字体。
- [Ubuntu Mono](https://fonts.google.com/specimen/Ubuntu+Mono)（Ubuntu Font Licence 1.0）——备用等宽字体。
- [phrase-pinyin-data](https://github.com/mozillazg/phrase-pinyin-data)、
  [pinyin-data](https://github.com/mozillazg/pinyin-data) 与 [jieba](https://github.com/fxsjy/jieba)
  （MIT）——内置拼音词库的数据来源。
- [CNB](https://cnb.cool/)——代码托管、标签构建与 Release 分发。
- 以及在 CentOS 7.9、Rocky 8.10 和 deepin 25 上试用并反馈问题的同事与朋友。

第三方组件的完整许可证文本、版本与资源哈希见
[随包许可清单](packaging/bundle/LICENSES-INDEX.md) 和包内 `share/svedit/licenses/`。
Perforce 是 Perforce Software, Inc. 的商标；本项目只调用其命令行客户端。

## 联系与赞赏

欢迎关注我的小红书：
![小红书](https://cnb.cool/linshi-2026/wavedrom-gui/-/git/raw/main/images/xhs.png)

如果觉得有用，也欢迎微信赞赏，无论是否赞赏，工具都是开源免费的，愉快的用起来！

![微信赞赏](https://cnb.cool/linshi-2026/wavedrom-gui/-/git/raw/main/images/wxzsm.png)
