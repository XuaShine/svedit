#include "project/FolderProjectWatcher.h"

#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSet>
#include <QTimer>

#include <algorithm>

namespace svedit::project {

namespace {

// 每个目录在 Linux 上占一个 inotify watch；留出余量，超过后不假装“全部监听”。
constexpr int kMaxWatchDirectories = 8192;

QString existingPath(const QString &path, bool directory) {
	const QFileInfo info(path);
	if (directory ? !info.isDir() : !info.isFile())
		return QString();
	QString resolved = info.canonicalFilePath();
	if (resolved.isEmpty())
		resolved = info.absoluteFilePath();
	return QDir::cleanPath(resolved);
}

} // namespace

FolderProjectWatcher::FolderProjectWatcher(QObject *parent)
	: QObject(parent)
	, m_watcher(new QFileSystemWatcher(this))
	, m_timer(new QTimer(this)) {
	m_timer->setSingleShot(true);
	m_timer->setInterval(400);
	connect(m_timer, &QTimer::timeout, this, [this] {
		if (!m_active)
			return;
		emit changed();
	});
	const auto onChange = [this](const QString &) { schedule(); };
	connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, onChange);
	connect(m_watcher, &QFileSystemWatcher::fileChanged, this, onChange);
}

void FolderProjectWatcher::setPaths(const QStringList &directories, const QStringList &files)
{
	m_updating = true;
	clear();
	m_timer->stop();

	QStringList dirs;
	QSet<QString> seenDirs;
	for (const QString &directory : directories) {
		const QString resolved = existingPath(directory, true);
		if (resolved.isEmpty() || seenDirs.contains(resolved))
			continue;
		seenDirs.insert(resolved);
		dirs.append(resolved);
	}
	m_directories = dirs;
	if (dirs.size() > kMaxWatchDirectories) {
		emit warning(QStringLiteral("目录过多（%1），已关闭目录结构自动监听；仍保留项目文件监听，"
			"请用“刷新项目”更新索引").arg(dirs.size()));
	} else {
		int failed = 0;
		for (const QString &directory : dirs) {
			if (!m_watcher->addPath(directory))
				++failed;
		}
		if (failed > 0) {
			emit warning(QStringLiteral("%1 个目录无法监听，目录结构变化可能不会自动刷新；"
				"请用“刷新项目”确认。").arg(failed));
		}
	}

	int fileFailures = 0;
	QSet<QString> seenFiles;
	for (const QString &file : files) {
		const QString resolved = existingPath(file, false);
		if (resolved.isEmpty() || seenFiles.contains(resolved))
			continue;
		seenFiles.insert(resolved);
		if (!m_watcher->addPath(resolved))
			++fileFailures;
	}
	if (fileFailures > 0)
		emit warning(QStringLiteral("项目文件无法监听，编辑后请手动刷新项目。"));

	m_active = !m_watcher->directories().isEmpty() || !m_watcher->files().isEmpty();
	m_updating = false;
}

void FolderProjectWatcher::clear()
{
	const bool wasUpdating = m_updating;
	m_updating = true;
	m_timer->stop();
	if (!m_watcher->directories().isEmpty() || !m_watcher->files().isEmpty()) {
		QStringList paths = m_watcher->directories();
		paths.append(m_watcher->files());
		if (!paths.isEmpty())
			m_watcher->removePaths(paths);
	}
	m_directories.clear();
	m_active = false;
	m_updating = wasUpdating;
}

int FolderProjectWatcher::directoryCount() const
{
	return std::max(m_directories.size(), m_watcher->directories().size());
}

int FolderProjectWatcher::debounceMs() const
{
	return m_timer->interval();
}

void FolderProjectWatcher::setDebounceMs(int ms)
{
	m_timer->setInterval(std::max(0, ms));
}

void FolderProjectWatcher::schedule()
{
	if (m_active && !m_updating)
		m_timer->start();
}

} // namespace svedit::project
