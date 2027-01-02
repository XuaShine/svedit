// 文件夹项目的目录结构监听：只挂扫描过的目录和项目文件，变化后防抖通知一次。
// 不监听普通源文件内容；新增/删除/改名 HDL 文件会触发目录事件，交由主窗口按需重扫。
#pragma once

#include <QObject>
#include <QStringList>

class QFileSystemWatcher;
class QTimer;

namespace svedit::project {

class FolderProjectWatcher : public QObject {
	Q_OBJECT

public:
	explicit FolderProjectWatcher(QObject *parent = nullptr);

	/// 目录与项目文件都应为绝对路径。目录过多/后端拒绝时发 warning，并尽量保留能挂上的路径。
	void setPaths(const QStringList &directories, const QStringList &files = {});
	void clear();

	bool active() const { return m_active; }
	int directoryCount() const;

	int debounceMs() const;
	void setDebounceMs(int ms);

signals:
	/// 防抖后的合并通知；调用方应重新检查文件列表，没有变化就不要重建索引。
	void changed();
	/// 监听能力受限（目录过多、inotify 上限）或项目文件无法监听。
	void warning(const QString &message);

private:
	void schedule();

	QFileSystemWatcher *m_watcher = nullptr;
	QTimer *m_timer = nullptr;
	QStringList m_directories;
	bool m_active = false;
	bool m_updating = false;
};

} // namespace svedit::project
