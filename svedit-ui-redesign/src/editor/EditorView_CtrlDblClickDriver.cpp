// ============================================================================
// 文件位置: src/editor/EditorView_CtrlDblClickDriver.cpp (合入 EditorView.cpp)
// 作用:     实现「Ctrl + 左键双击」直接跳转信号驱动描述处（多驱动自动循环）
// 兼容说明: 与原有「Ctrl + 左键单击跳转定义」完全共存，互不冲突。
// ============================================================================

#include "editor/EditorView.h"
#include "trace/TraceService.h"
#include <QMouseEvent>

namespace svedit {

void EditorView::mouseDoubleClickEvent(QMouseEvent *event) {
    // 仅拦截 Ctrl + 左键双击；普通双击仍交由 Scintilla 做整词选中
    if (event->button() == Qt::LeftButton &&
        (event->modifiers() & Qt::ControlModifier)) {
        const sptr_t pos = send(SCI_POSITIONFROMPOINTCLOSE,
                                static_cast<uptr_t>(event->x()),
                                static_cast<sptr_t>(event->y()));
        if (pos >= 0) {
            const QString symbol = identifierAtPosition(pos);
            if (!symbol.isEmpty()) {
                jumpToSignalDriver(symbol, static_cast<int>(send(SCI_LINEFROMPOSITION, pos)) + 1);
                event->accept();
                return;
            }
        }
    }
    ScintillaEditBase::mouseDoubleClickEvent(event);
}

void EditorView::jumpToSignalDriver(const QString &signalName, int currentLine) {
    // 通过现有 TraceService 获取当前模块内该信号的全部驱动源（assign / always / 子模块 out 端口）
    const QVector<DriverSite> drivers = m_traceService->findDriversInScope(
        currentFilePath(), currentModuleName(), signalName);

    if (drivers.isEmpty()) {
        emit statusMessage(
            tr("未在本模块找到信号 %1 的驱动描述（可能为顶层输入端口，可右键打开完整驱动追踪树）")
                .arg(signalName),
            3500);
        return;
    }

    // 同一信号连续 Ctrl+双击时按驱动列表循环切换
    int targetIdx = 0;
    if (m_lastDriverSymbol == signalName) {
        targetIdx = (m_lastDriverCycleIndex + 1) % drivers.size();
    } else {
        // 首次跳转优先避开当前光标所在行
        for (int i = 0; i < drivers.size(); ++i) {
            if (drivers[i].line != currentLine) {
                targetIdx = i;
                break;
            }
        }
    }

    m_lastDriverSymbol = signalName;
    m_lastDriverCycleIndex = targetIdx;

    const DriverSite &site = drivers[targetIdx];
    // 记录当前位置到导航历史栈，便于 Alt+← 一键回退
    emit recordNavigationPoint(currentFilePath(), currentLine, signalName);
    emit navigateToFileLine(site.filePath, site.line, site.column);
    emit statusMessage(
        tr("已跳至信号 %1 驱动处 [%2/%3]: %4 (L%5)")
            .arg(signalName)
            .arg(targetIdx + 1)
            .arg(drivers.size())
            .arg(site.summary)
            .arg(site.line),
        4000);
}

} // namespace svedit
