# SVEdit 主窗口布局重构接入指南（CentOS 7 Qt 5.15 兼容）

当前选定布局预设：**紧凑双栏阅读模式（左层次/大纲 + 双分栏 RTL 对照 + 折叠底栏）**

## 1. 接入阶段一：全局现代 QSS（约 30 分钟，零布局风险）

1. 将本补丁包中的 `src/app/ModernStyleSheet.h` 复制到你的 SVEdit 源码目录 `src/app/` 下。
2. 打开 `src/app/MainWindow.cpp`，引入头文件：
   ```cpp
   #include "app/ModernStyleSheet.h"
   #include <QApplication>
   ```
3. 打开 `src/app/MainWindow.cpp`，找到 `MainWindow::applySettings()` 中（约第 12871–12879 行）原版写死的 `qApp->setStyleSheet(...)` 与 `setStyleSheet(mainWindowStyleSheet(palette));`，**注意必须替换它们**（原版这两行会覆盖外部 `-stylesheet` 参数）：
   ```cpp
   // 替换原版写死的 QToolTip 样式和 mainWindowStyleSheet(palette)
   qApp->setStyleSheet(svedit::buildModernStyleSheet(uiTheme));
   setStyleSheet(QString());
   ```
4. 重要护栏：`Theme.cpp` 中的 `semanticColor()` 与 `semanticMarkColor()` 保持不动，确保 `tst_theme_semantic` 全部 9 套主题三面 ≥ 4.5:1 对比度检查通过。

## 2. 接入阶段二：44px Activity Bar 替换左侧拥挤 QTabWidget（已启用）

在 `MainWindow.cpp` 初始化左侧停靠区时，用如下结构替换原有的多行 `QTabWidget`：

```cpp
auto *leftShell = new QWidget(this);
auto *shellLayout = new QHBoxLayout(leftShell);
shellLayout->setContentsMargins(0, 0, 0, 0);
shellLayout->setSpacing(0);

auto *activityBar = new QWidget(leftShell);
activityBar->setObjectName(QStringLiteral("sveditActivityBar"));
auto *railLayout = new QVBoxLayout(activityBar);
railLayout->setContentsMargins(0, 6, 0, 6);
railLayout->setSpacing(4);

auto *panelStack = new QStackedWidget(leftShell);
panelStack->addWidget(m_hierarchy);      // 0: 项目层次
panelStack->addWidget(m_fileTree);       // 1: 文件视图
panelStack->addWidget(m_outline);        // 2: 大纲
panelStack->addWidget(m_uvmHierarchy);   // 3: UVM 层次
panelStack->addWidget(m_stateMachine);   // 4: 状态机
panelStack->addWidget(m_clipboardPanel); // 5: 剪贴板历史

auto *railGroup = new QButtonGroup(activityBar);
railGroup->setExclusive(true);

const QStringList labels = { "层", "文", "纲", "U", "态", "剪" };
const QStringList tips   = { "项目层次", "文件视图", "当前大纲", "UVM 层次", "状态机", "剪贴板历史" };

for (int i = 0; i < labels.size(); ++i) {
    auto *btn = new QToolButton(activityBar);
    btn->setText(labels[i]);
    btn->setToolTip(tips[i]);
    btn->setCheckable(true);
    btn->setChecked(i == 0);
    railGroup->addButton(btn, i);
    railLayout->addWidget(btn);

    connect(btn, &QToolButton::clicked, this, [panelStack, i]() {
        if (panelStack->isVisible() && panelStack->currentIndex() == i) {
            panelStack->hide(); // 再点一次当前图标即折叠抽屉
        } else {
            panelStack->setCurrentIndex(i);
            panelStack->show();
        }
    });
}
railLayout->addStretch();

shellLayout->addWidget(activityBar);
shellLayout->addWidget(panelStack, 1);
```

## 3. 接入阶段三：Scintilla 编辑视口呼吸感微调（严守补丁 P02）

在 `src/editor/EditorView.cpp` 应用主题函数中添加：
```cpp
// 给正文左侧留出 10px 呼吸空白，不触碰补丁 P02 的 Window::GetClientPosition()
send(SCI_SETMARGINLEFT, 0, 10);
send(SCI_SETEXTRAASCENT, 1, 0);
send(SCI_SETEXTRADESCENT, 1, 0);
```

> 切记不要修改 `third_party/scintilla/qt/ScintillaEditBase/PlatQt.cpp` 中的补丁 P02，
> 修改完成后务必运行 `tst_editor_view::dumpRulerDoesNotClipTopVisibleLine` 确认结构体标尺不裁切首行。
