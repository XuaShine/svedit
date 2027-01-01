// ============================================================================
// 文件位置: src/editor/AutoCompleteController.h (新增并挂载到 EditorView)
// 作用:     持续顺滑自动补全控制器（开启后无需反复按 Ctrl+Space）
// 交互约定:
//   - 连续输入 >= 2 字符，或输入 '.' / '::' / '`' 时 80ms 去抖自动触发
//   - 行内绘制淡色 Ghost Text 预览当前首选词尾
//   - ↑ / ↓ 顺滑选词，Tab 确认上屏，Enter 默认保持换行不误抢焦点，Esc/空格/; 无感关闭
// ============================================================================

#pragma once
#include <QKeyEvent>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace svedit {

class AutoCompleteController : public QObject {
    Q_OBJECT
public:
    explicit AutoCompleteController(QObject *parent = nullptr)
        : QObject(parent) {
        m_debounce.setSingleShot(true);
        m_debounce.setInterval(80);
        connect(&m_debounce, &QTimer::timeout, this, &AutoCompleteController::refreshCandidates);
    }

    void setAlwaysOnEnabled(bool enabled) {
        m_alwaysOn = enabled;
        if (!m_alwaysOn) {
            dismiss();
        }
    }
    bool isAlwaysOnEnabled() const { return m_alwaysOn; }
    bool isPopupVisible() const { return m_visible; }

    // 绑定到 Scintilla 的 SCN_CHARADDED 回调
    void onCharAdded(int ch, const QString &prefixToken) {
        if (!m_alwaysOn) return;

        // 遇到空白、分号、括号等终结符时立刻无感关闭，不阻碍正常敲代码
        if (ch == ' ' || ch == '\t' || ch == ';' || ch == ',' || ch == ')' || ch == '\n') {
            dismiss();
            return;
        }

        const bool triggerChar = (ch == '.' || ch == ':' || ch == '`');
        if (triggerChar || prefixToken.size() >= 2) {
            m_pendingPrefix = prefixToken;
            m_debounce.start();
        } else {
            dismiss();
        }
    }

    // 在 EditorView::keyPressEvent 中优先调用；返回 true 表示已消费该键
    bool handleKeyPress(QKeyEvent *ev) {
        if (!m_visible) return false;

        switch (ev->key()) {
        case Qt::Key_Down:
            m_activeIndex = (m_activeIndex + 1) % qMax(1, m_candidates.size());
            emit selectionChanged(m_activeIndex, ghostSuffix());
            return true;
        case Qt::Key_Up:
            m_activeIndex = (m_activeIndex - 1 + qMax(1, m_candidates.size())) %
                            qMax(1, m_candidates.size());
            emit selectionChanged(m_activeIndex, ghostSuffix());
            return true;
        case Qt::Key_Tab:
            commitActiveCandidate();
            return true;
        case Qt::Key_Escape:
            dismiss();
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            // 默认不抢占 Enter 换行，顺滑关闭补全框并把回车交还给编辑器
            if (!m_commitOnEnter) {
                dismiss();
                return false;
            }
            commitActiveCandidate();
            return true;
        default:
            return false;
        }
    }

    void dismiss() {
        m_debounce.stop();
        if (!m_visible) return;
        m_visible = false;
        m_candidates.clear();
        m_activeIndex = 0;
        emit popupHidden();
    }

signals:
    void candidatesRequested(const QString &prefix);
    void popupShown(const QStringList &items, int activeIndex, const QString &ghostSuffix);
    void selectionChanged(int activeIndex, const QString &ghostSuffix);
    void candidateCommitted(const QString &prefix, const QString &fullText);
    void popupHidden();

public slots:
    void setCandidates(const QStringList &items) {
        if (!m_alwaysOn || items.isEmpty()) {
            dismiss();
            return;
        }
        m_candidates = items;
        m_activeIndex = 0;
        m_visible = true;
        emit popupShown(m_candidates, m_activeIndex, ghostSuffix());
    }

private slots:
    void refreshCandidates() {
        if (!m_alwaysOn) return;
        emit candidatesRequested(m_pendingPrefix);
    }

private:
    QString ghostSuffix() const {
        if (m_candidates.isEmpty() || m_activeIndex >= m_candidates.size()) return {};
        const QString &top = m_candidates[m_activeIndex];
        if (top.startsWith(m_pendingPrefix, Qt::CaseInsensitive)) {
            return top.mid(m_pendingPrefix.size());
        }
        return {};
    }

    void commitActiveCandidate() {
        if (m_candidates.isEmpty()) return;
        const QString chosen = m_candidates[m_activeIndex];
        const QString prefix = m_pendingPrefix;
        dismiss();
        emit candidateCommitted(prefix, chosen);
    }

    bool m_alwaysOn = true;
    bool m_commitOnEnter = false;
    bool m_visible = false;
    int m_activeIndex = 0;
    QString m_pendingPrefix;
    QStringList m_candidates;
    QTimer m_debounce;
};

} // namespace svedit
