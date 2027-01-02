// 解析器基准：只测 hdl::parseHdl，不启动窗口。
// 默认跳过；用 SVEDIT_HDL_BENCH_FILES 指定文件（分号分隔），SVEDIT_HDL_BENCH_ITERS 指定次数。
// 输出格式固定，便于前后版本逐行对比。
#include "hdl/HdlStructure.h"

#include <QElapsedTimer>
#include <QFile>
#include <QProcessEnvironment>
#include <QTest>

#include <algorithm>
#include <cstdio>

namespace {

qint64 rssBytes()
{
	QFile file(QStringLiteral("/proc/self/statm"));
	if (!file.open(QIODevice::ReadOnly))
		return -1;
	const QList<QByteArray> fields = file.readAll().simplified().split(' ');
	bool ok = false;
	const qint64 pages = fields.value(1).toLongLong(&ok);
	return ok ? pages * 4096 : -1;
}

} // namespace

class TstHdlParseBench : public QObject {
	Q_OBJECT

private slots:
	void parseFiles();
};

void TstHdlParseBench::parseFiles()
{
	const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const QStringList files = env.value(QStringLiteral("SVEDIT_HDL_BENCH_FILES"))
		.split(QLatin1Char(';'), Qt::SkipEmptyParts);
	if (files.isEmpty())
		QSKIP("未设置 SVEDIT_HDL_BENCH_FILES，跳过解析器基准");
	bool ok = false;
	const int iterations = std::max(1,
		env.value(QStringLiteral("SVEDIT_HDL_BENCH_ITERS"), QStringLiteral("3"))
			.toInt(&ok));
	Q_UNUSED(ok);
	for (const QString &path : files) {
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) {
			qWarning("BENCH skip file=%s reason=open-failed", qPrintable(path));
			continue;
		}
		const QByteArray bytes = file.readAll();
		const QString text = QString::fromUtf8(bytes);
		qint64 totalMs = 0;
		qint64 units = 0;
		const qint64 rss0 = rssBytes();
		for (int i = 0; i < iterations; ++i) {
			QElapsedTimer timer;
			timer.start();
			const svedit::hdl::HdlDocument document = svedit::hdl::parseHdl(text);
			totalMs += timer.elapsed();
			units = document.units.size();
		}
		const qint64 rss1 = rssBytes();
		fprintf(stderr,
			"BENCH file=%s bytes=%lld iters=%d total_ms=%lld units=%lld rss_delta_mb=%.1f\n",
			qPrintable(path), static_cast<long long>(bytes.size()), iterations,
			static_cast<long long>(totalMs), static_cast<long long>(units),
			(rss1 - rss0) / 1048576.0);
		fflush(stderr);
	}
}

QTEST_GUILESS_MAIN(TstHdlParseBench)
#include "tst_hdl_parse_bench.moc"
