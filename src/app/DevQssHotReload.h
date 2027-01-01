// ============================================================================
// 文件位置: src/app/DevQssHotReload.h (新增并在 main.cpp 中挂载)
// 作用:     本地零上传 / 零重编实时调样式表热重载助手
// 用法:     SVEDIT_DEV_QSS=./resources/styles/svedit_modern_light.qss ./build/svedit
//           保存 .qss 文件后 100ms 内整个 Qt 主窗口与弹窗瞬间刷新，无需重启。
// ============================================================================

#pragma once
#include <QApplication>
#include <QFile>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

namespace svedit {

inline void installDevQssHotReload(QApplication *app) {
    const QString qssPath = qEnvironmentVariable("SVEDIT_DEV_QSS");
    if (qssPath.isEmpty() || !QFile::exists(qssPath)) {
        return;
    }

    auto *watcher = new QFileSystemWatcher(app);
    watcher->addPath(qssPath);

    auto reloadNow = [app, qssPath, watcher]() {
        QFile f(qssPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            app->setStyleSheet(QString::fromUtf8(f.readAll()));
        }
        // 某些编辑器使用原子替换保存文件，需重新注册路径监听
        if (!watcher->files().contains(qssPath) && QFile::exists(qssPath)) {
            watcher->addPath(qssPath);
        }
    };

    reloadNow();

    QObject::connect(watcher, &QFileSystemWatcher::fileChanged, app, [reloadNow]() {
        QTimer::singleShot(80, reloadNow);
    });
}

} // namespace svedit
