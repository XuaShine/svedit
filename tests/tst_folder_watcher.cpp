// 文件夹项目监听：目录新增文件/项目文件修改在防抖后只发一次 changed。
#include "project/FolderProjectWatcher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace svedit::project;

namespace {

void writeFile(const QString &path, const QString &text) {
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
	file.write(text.toUtf8());
}

} // namespace

class TestFolderWatcher : public QObject {
	Q_OBJECT

private slots:
	void directoryCreationEmitsOneDebouncedChange() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		FolderProjectWatcher watcher;
		watcher.setDebounceMs(40);
		QSignalSpy spy(&watcher, &FolderProjectWatcher::changed);
		watcher.setPaths({dir.path()});
		QVERIFY(watcher.active());
		QCOMPARE(watcher.directoryCount(), 1);

		writeFile(dir.path() + QStringLiteral("/a.sv"), QStringLiteral("module a; endmodule\n"));
		QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);
		QCOMPARE(spy.count(), 1);
		watcher.clear();
		QVERIFY(!watcher.active());
	}

	void projectFileModificationEmitsChange() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString project = dir.path() + QStringLiteral("/p.svedit-project");
		writeFile(project, QStringLiteral("-auto\n"));
		FolderProjectWatcher watcher;
		watcher.setDebounceMs(40);
		QSignalSpy spy(&watcher, &FolderProjectWatcher::changed);
		watcher.setPaths({dir.path()}, {project});
		QVERIFY(watcher.active());

		writeFile(project, QStringLiteral("-auto\n-exclude build\n"));
		QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);
		QCOMPARE(spy.count(), 1);
	}
};

QTEST_GUILESS_MAIN(TestFolderWatcher)
#include "tst_folder_watcher.moc"
