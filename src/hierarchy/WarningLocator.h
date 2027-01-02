#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

namespace svedit::hierarchy {

/// 警告文本定位：项目文件只索引一次，之后按文本里的路径/文件名 token 查表。
/// 只用于不携带结构化 file/line 的警告；避免每条警告都全量扫描项目文件。
class WarningLocator {
public:
	struct Location {
		QString file;
		int line = -1;
	};

	explicit WarningLocator(const QStringList &projectFiles);

	Location resolve(const QString &text) const;

private:
	Location resolveUncached(const QString &text) const;

	QSet<QString> m_projectPaths;
	QHash<QString, QString> m_byName;
	QSet<QString> m_ambiguousNames;
	mutable QHash<QString, Location> m_cache;
};

/// 文本里路径后紧跟的 `:行号`（输入 1 基，返回 0 基；找不到返回 -1）。
int warningLineAfter(const QString &text, const QString &path);

} // namespace svedit::hierarchy
