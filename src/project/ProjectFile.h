// .svedit-project（EDA 文本选项）与 .f 文件列表解析。
// 只做路径/环境变量展开与结构化，不执行 shell，也不改写任何工程文件。
#pragma once

#include "project/ProjectProgress.h"

#include <QMap>
#include <QSet>
#include <QVector>
#include <QString>
#include <QStringList>

namespace svedit::project {

/// 文件夹自动扫描的默认上限（ProjectConfig 与 FolderScanOptions 共用）。
inline constexpr int kDefaultScanMaxFiles = 20000;
inline constexpr int kDefaultScanMaxDirectories = 5000;
inline constexpr int kDefaultScanMaxDepth = 64;
inline constexpr int kDefaultScanMaxEntries = 200000;

/// 展开 $VAR / ${VAR}；未定义变量保留原文并记入 warnings。
class EnvExpander {
public:
	EnvExpander(QString projectDir, QMap<QString, QString> projectEnv);

	QString expand(const QString &text);
	QStringList warnings() const { return m_warnings; }
	/// 取走累计告警：调用方需把它们归到具体文件/行（项目提示窗口才能跳转），
	/// 取走后不会再出现在后续的 warnings() 汇总里。
	QStringList takeWarnings();

	/// 文件列表局部环境（`# svedit-env NAME=VALUE`）：按嵌套深度覆盖项目级 -env，
	/// 离开当前 .f 后自动恢复；同一变量名可对不同 .f 取不同值。
	void pushScope(const QMap<QString, QString> &values);
	void popScope();
	/// 修改当前最内层作用域的值（文件列表 env 块内逐行定义用）。
	void setScopedValue(const QString &name, const QString &value);

private:
	QString lookup(const QString &name, bool *found);

	QString m_projectDir;
	QMap<QString, QString> m_projectEnv;
	QVector<QMap<QString, QString>> m_scopes;
	QMap<QString, QString> m_cache;
	QSet<QString> m_resolving;
	QStringList m_warnings;
};

/// 项目来源：文件列表（.svedit-project/.f）或文件夹递归扫描。
enum class ProjectKind {
	FileList,
	Folder,
	Auto,
};

/// 文件列表里的一条记录（保留嵌套结构，供「文件」视图按来源展开）。
enum class FileListEntryKind {
	File,
	FileList,
};

struct FileListEntry {
	FileListEntryKind kind = FileListEntryKind::File;
	QString path;   ///< 绝对路径
	QString parent; ///< 所在 .f 的绝对路径；空表示项目文件本身（-file）
	int line = 0;   ///< 0 基；条目在 parent 里的行号
	int order = 0;  ///< 同一父下的出现顺序
};

struct ProjectConfig {
	ProjectKind kind = ProjectKind::FileList;
	QString filePath;       ///< 项目文件绝对路径；文件夹模式为文件夹绝对路径
	QString projectDir;     ///< 项目文件所在目录
	QString name;
	QString baseDir;        ///< 文件列表条目的解析基准
	QString workspaceRoot;  ///< 文件树/工程搜索使用的工作目录
	QMap<QString, QString> env;
	QStringList files;      ///< 已展开、已解析为绝对路径的显式文件
	QStringList filelists;  ///< 已解析为绝对路径的 .f
	QStringList includeDirs;
	QStringList defines;
	QStringList tops;
	QString uvmHome;      ///< -uvm_home：UVM 源码根目录
	bool uvmEnabled = false; ///< -uvm：加载 uvm_home/src 下的源码
	bool autoScan = false;   ///< -auto：递归扫描 baseDir 下的 HDL 文件
	QStringList excludes;    ///< -exclude：自动扫描额外跳过的目录名
	/// 自动扫描上限；0 = 不限制。默认值用于挡住误选家目录/网络盘等超大目录。
	int scanMaxFiles = kDefaultScanMaxFiles;
	int scanMaxDirectories = kDefaultScanMaxDirectories;
	int scanMaxDepth = kDefaultScanMaxDepth;
	/// 单次扫描最多读取的目录条目数（含非 HDL 文件），防止超大单目录拖死。
	int scanMaxEntries = kDefaultScanMaxEntries;
	/// true = .f 内相对路径相对该 .f 所在目录；false = 相对 baseDir（默认，贴近仿真器按 cwd 的用法）
	bool filelistRelativeToFile = false;
	/// 顶层配置项，按项目文件里的出现顺序排列（parent 为空）。供「文件」视图按来源建树。
	QVector<FileListEntry> entries;
};

struct ResolvedProject {
	ProjectConfig config;
	QStringList files;        ///< 有序、绝对路径；可能包含不存在的条目
	QStringList missingFiles;
	QStringList includeDirs;
	QStringList defines;
	QStringList uvmFiles;     ///< -uvm 加载的 UVM 源码文件（已去重）
	/// 文件夹模式实际访问过的目录（含根）；供自动监听只挂这些目录，避免监听整个工作区。
	QStringList watchedDirs;
	/// 全部 .f 内部条目（文件与嵌套 .f），parent 指向所在 .f；与 config.entries 合起来可还原树。
	QVector<FileListEntry> fileListEntries;
	QStringList warnings;
};

/// 新建项目时写入文件开头的注释语法说明（全部为 # 注释，解析时忽略）。
QString projectFileCommentHeader();

/// 展开发挥 ${VAR} 的项目级环境（含隐式 PROJECT_DIR），供外部子进程使用。
/// 未打开项目时返回空表；文件列表局部 `# svedit-env` 不在其中。
QMap<QString, QString> resolvedProjectEnvironment(const ProjectConfig &config);

/// 读取 .svedit-project，并展开其中引用的 .f。-auto 扫描期间可回调进度/取消。
ResolvedProject loadProject(const QString &path, QString *error = nullptr,
	bool fileListConditionals = true, const ProgressCallback &scanProgress = {});

/// 直接打开 .f（没有 .svedit-project）时使用；baseDir 是相对条目的解析基准。
ResolvedProject loadFileListProject(const QString &fileListPath, const QString &baseDir,
	QString *error = nullptr, bool fileListConditionals = true);

/// 文件夹项目扫描选项；默认扫描 .v/.sv/.vh/.svh，跳过常见构建/版本目录。
/// excludedDirectories 是追加排除项，默认排除始终生效。
/// 上限用于挡住误选家目录/网络盘等超大目录；0 表示不限制，超过时明确失败而不是截断。
struct FolderScanOptions {
	QStringList extensions;
	QStringList excludedDirectories;
	int maxFiles = kDefaultScanMaxFiles;
	int maxDirectories = kDefaultScanMaxDirectories;
	int maxDepth = kDefaultScanMaxDepth;
	int maxEntries = kDefaultScanMaxEntries;
	/// 每访问若干目录/文件回调一次；返回 false 表示取消扫描。
	ProgressCallback progress;
};

/// 递归扫描文件夹，合成与文件列表项目同形的 ResolvedProject。
ResolvedProject loadFolderProject(const QString &folderPath, QString *error = nullptr,
	const FolderScanOptions &options = {}, QStringList *scanWarnings = nullptr);

/// 文件夹自动项目文件名：文件夹名 + .svedit-project（同目录）。
QString autoProjectFilePath(const QString &folderPath);

/// 首次以文件夹项目打开时生成带注释的 -auto 项目文件；已存在则不改写。
bool ensureAutoProjectFile(const QString &folderPath, QString *error = nullptr);

/// 把相对路径按 base 解析；保留绝对路径；支持 ~/。
QString resolvePath(const QString &path, const QString &base);

} // namespace svedit::project
