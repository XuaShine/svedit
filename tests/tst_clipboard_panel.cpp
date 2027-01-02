// 剪贴板历史左栏面板：筛选、滚轮/翻页选择、固定、删除、设置菜单与右键条目菜单。
#include "clipboard/ClipboardHistory.h"
#include "clipboard/ClipboardPanel.h"
#include "resources/BundledFont.h"
#include "settings/AppSettings.h"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QLineEdit>
#include <QMenu>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>
#include <QtTest>

using namespace svedit;
using namespace svedit::clipboard;

class TestClipboardPanel : public QObject {
	Q_OBJECT

private:
	QTemporaryDir m_dir;
	QString m_store;
	ClipboardHistory *m_history = nullptr;
	ClipboardPanel *m_panel = nullptr;
	QLineEdit *m_search = nullptr;
	QWidget *m_list = nullptr;

	static void addThree(ClipboardHistory *history) {
		history->addText(QStringLiteral("one"));
		history->addText(QStringLiteral("two"));
		history->addText(QStringLiteral("three"));
	}

private slots:
	void initTestCase() {
		svedit::BundledFont::install();
	}

	void init() {
		QVERIFY(m_dir.isValid());
		m_store = m_dir.filePath(QStringLiteral("clipboard-pins-%1.json")
			.arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
		m_history = new ClipboardHistory(m_store);
		addThree(m_history);
		m_panel = new ClipboardPanel(m_history);
		m_panel->setSettings(AppSettings());
		m_panel->resize(360, 420);
		m_panel->show();
		QVERIFY(QTest::qWaitForWindowExposed(m_panel));
		m_search = m_panel->findChild<QLineEdit *>(QStringLiteral("clipboardSearch"));
		m_list = m_panel->findChild<QWidget *>(QStringLiteral("clipboardList"));
		QVERIFY(m_search != nullptr);
		QVERIFY(m_list != nullptr);
	}

	void cleanup() {
		delete m_panel;
		m_panel = nullptr;
		delete m_history;
		m_history = nullptr;
	}

	void enterPastesNewestFirst() {
		QSignalSpy spy(m_panel, &ClipboardPanel::pasteRequested);
		QTest::keyClick(m_search, Qt::Key_Return);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("three"));
		QCOMPARE(spy.at(0).at(1).toBool(), false);
	}

	void ctrlEnterCopiesOnly() {
		QSignalSpy spy(m_panel, &ClipboardPanel::pasteRequested);
		QTest::keyClick(m_search, Qt::Key_Return, Qt::ControlModifier);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(1).toBool(), true);
	}

	void wheelMovesSelectionAndKeepsItVisible() {
		QSignalSpy spy(m_panel, &ClipboardPanel::pasteRequested);
		QWheelEvent wheel(QPoint(60, 60), m_list->mapToGlobal(QPoint(60, 60)),
			QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
			false);
		QApplication::sendEvent(m_list, &wheel);
		QTest::keyClick(m_search, Qt::Key_Return);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("two"));
	}

	void pageDownJumpsByViewport() {
		for (int i = 0; i < 10; ++i)
			m_history->addText(QStringLiteral("extra %1").arg(i));
		m_panel->refreshFromHistory();
		QTest::keyClick(m_search, Qt::Key_Home);
		const int page = std::min(m_panel->visibleRowCount(),
			int(m_history->entries().size()) - 1);
		QVERIFY(page > 1);
		const QString expected = m_history->entries().at(page).text;
		QSignalSpy spy(m_panel, &ClipboardPanel::pasteRequested);
		QTest::keyClick(m_search, Qt::Key_PageDown);
		QTest::keyClick(m_search, Qt::Key_Return);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toString(), expected);
	}

	void ctrlPPinsAndPersists() {
		QTest::keyClick(m_search, Qt::Key_P, Qt::ControlModifier);
		QCOMPARE(m_history->pinnedCount(), 1);
		QCOMPARE(m_history->entries().first().text, QStringLiteral("three"));
		QVERIFY(QFile::exists(m_store));
		ClipboardHistory restored(m_store);
		restored.load();
		QCOMPARE(restored.pinnedCount(), 1);
		QCOMPARE(restored.entries().first().text, QStringLiteral("three"));
	}

	void f2TogglesPin() {
		QTest::keyClick(m_search, Qt::Key_F2);
		QCOMPARE(m_history->pinnedCount(), 1);
		QVERIFY(m_history->entries().first().pinned);
		QVERIFY(QFile::exists(m_store));
		QTest::keyClick(m_search, Qt::Key_F2);
		QCOMPARE(m_history->pinnedCount(), 0);
	}

	void deleteRemovesSelected() {
		const int before = m_history->entries().size();
		QTest::keyClick(m_search, Qt::Key_Delete);
		QCOMPARE(m_history->entries().size(), before - 1);
		QVERIFY(!m_history->entries().isEmpty());
		QCOMPARE(m_history->entries().first().text, QStringLiteral("two"));
	}

	void filterNarrowsAndEnterPastesMatch() {
		m_search->setText(QStringLiteral("one"));
		QSignalSpy spy(m_panel, &ClipboardPanel::pasteRequested);
		QTest::keyClick(m_search, Qt::Key_Return);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("one"));
	}

	void escapeClearsFilterThenRequestsClose() {
		QSignalSpy closeSpy(m_panel, &ClipboardPanel::closeRequested);
		m_search->setText(QStringLiteral("one"));
		QTest::keyClick(m_search, Qt::Key_Escape);
		QVERIFY(m_search->text().isEmpty());
		QCOMPARE(closeSpy.count(), 0);
		QTest::keyClick(m_search, Qt::Key_Escape);
		QCOMPARE(closeSpy.count(), 1);
	}

	void settingsButtonSetsEntryFontAndSize() {
		auto *button = m_panel->findChild<QToolButton *>(
			QStringLiteral("clipboardSettingsButton"));
		QVERIFY(button != nullptr);
		QVERIFY(button->isVisible());
		QSignalSpy spy(m_panel, &ClipboardPanel::fontSettingsChanged);
		bool sawMenu = false;
		bool triggered = false;
		QTimer::singleShot(50, [&] {
			for (QWidget *widget : QApplication::topLevelWidgets()) {
				auto *menu = qobject_cast<QMenu *>(widget);
				if (!menu || !menu->isVisible())
					continue;
				sawMenu = true;
				for (QAction *action : menu->actions()) {
					if (action->text() != QStringLiteral("条目字号") || !action->menu())
						continue;
					for (QAction *choice : action->menu()->actions()) {
						if (choice->text() == QStringLiteral("20 磅")) {
							choice->trigger();
							triggered = true;
						}
					}
				}
				menu->close();
			}
		});
		QTest::mouseClick(button, Qt::LeftButton);
		QVERIFY(sawMenu && triggered);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("svedit-bundled-mono"));
		QCOMPARE(spy.at(0).at(1).toInt(), 20);

		QTimer::singleShot(50, [&] {
			for (QWidget *widget : QApplication::topLevelWidgets()) {
				auto *menu = qobject_cast<QMenu *>(widget);
				if (!menu || !menu->isVisible())
					continue;
				for (QAction *action : menu->actions()) {
					if (action->text() != QStringLiteral("条目字体") || !action->menu())
						continue;
					for (QAction *choice : action->menu()->actions()) {
						if (choice->text() == QStringLiteral("跟随系统等宽"))
							choice->trigger();
					}
				}
				menu->close();
			}
		});
		QTest::mouseClick(button, Qt::LeftButton);
		QCOMPARE(spy.count(), 2);
		QCOMPARE(spy.at(1).at(0).toString(), QString());
		QCOMPARE(spy.at(1).at(1).toInt(), 20);
	}

	void rightClickEntryOpensContextMenu() {
		bool sawMenu = false;
		QTimer::singleShot(50, [&] {
			for (QWidget *widget : QApplication::topLevelWidgets()) {
				auto *menu = qobject_cast<QMenu *>(widget);
				if (!menu || !menu->isVisible())
					continue;
				sawMenu = true;
				menu->close();
			}
		});
		QTest::mouseClick(m_list, Qt::RightButton, Qt::NoModifier, QPoint(60, 20));
		QVERIFY(sawMenu);
		QVERIFY(m_panel->isVisible());
	}

	// 条目下方没有固定预留的空白：列表区填满面板，条目多时底部最后一行仍可点选。
	void listUsesFullHeightWithoutFooterGap() {
		for (int i = 0; i < 30; ++i)
			m_history->addText(QStringLiteral("entry %1").arg(i));
		m_panel->refreshFromHistory();
		QCoreApplication::processEvents();
		const int bottomY = std::max(1, m_list->height() - 4);
		QTest::mouseClick(m_list, Qt::LeftButton, Qt::NoModifier,
			QPoint(40, bottomY));
		QVERIFY2(m_panel->selectedHistoryIndex() > 0,
			"点击列表底部应能选中可见条目，而不是落在预留空白里");
	}
};

QTEST_MAIN(TestClipboardPanel)
#include "tst_clipboard_panel.moc"
