#include "terminal/TerminalSpawn.h"

#include <pthread.h>
#include <signal.h>
#include <unistd.h>

#include <utility>

namespace svedit {

TerminalSpawn TerminalSpawn::prepare(const QString &program, const QString &directory,
	const QProcessEnvironment &environment)
{
	TerminalSpawn spawn;

	QByteArray buffer;
	QVector<int> argvOffsets;
	QVector<int> envOffsets;
	const auto append = [&buffer](const QByteArray &text) {
		const int offset = buffer.size();
		buffer.append(text);
		buffer.append('\0');
		return offset;
	};

	argvOffsets.append(append(program.toLocal8Bit()));
	argvOffsets.append(append(QByteArrayLiteral("-i")));
	spawn.m_programOffset = argvOffsets.first();
	spawn.m_directoryOffset = append(directory.toLocal8Bit());

	// 环境变量按 KEY=VALUE 拼好，交给 execve 的 envp；子进程不必再 setenv。
	const QStringList keys = environment.keys();
	for (const QString &key : keys) {
		QByteArray entry = key.toLocal8Bit();
		entry.append('=');
		entry.append(environment.value(key).toLocal8Bit());
		envOffsets.append(append(entry));
	}

	spawn.m_buffer = std::move(buffer);
	// 缓冲区定稿后才取指针：此后只读，不再 append，指针一直有效。
	char *base = spawn.m_buffer.data();
	spawn.m_argv.reserve(argvOffsets.size() + 1);
	for (int offset : argvOffsets)
		spawn.m_argv.append(base + offset);
	spawn.m_argv.append(nullptr);
	spawn.m_envp.reserve(envOffsets.size() + 1);
	for (int offset : envOffsets)
		spawn.m_envp.append(base + offset);
	spawn.m_envp.append(nullptr);
	return spawn;
}

sigset_t TerminalSpawn::blockSignalsForFork()
{
	sigset_t blocked;
	sigemptyset(&blocked);
	sigaddset(&blocked, SIGHUP);
	sigaddset(&blocked, SIGINT);
	sigaddset(&blocked, SIGQUIT);
	sigaddset(&blocked, SIGTERM);
	sigset_t previous;
	sigemptyset(&previous);
	::pthread_sigmask(SIG_BLOCK, &blocked, &previous);
	return previous;
}

void TerminalSpawn::restoreSignalMask(const sigset_t &mask)
{
	::pthread_sigmask(SIG_SETMASK, &mask, nullptr);
}

void TerminalSpawn::exec(const sigset_t &restoreMask) const
{
	// fork 之后、execve 之前不能进入从父进程继承的信号处理器：Qt/测试框架的信号处理器
	// 会做分配、格式化、system() 等非 async-signal-safe 操作，在刚 fork 的多线程进程子里
	// 容易撞上其他线程持有的锁而卡死；而且此时 stderr 可能还是父进程的测试管道。
	// 先把非忽略的信号处理全部还原为默认（与 execve 本身对已捕获信号的语义一致），
	// 再恢复信号掩码；若父进程已发来挂起的 SIGHUP，会按默认动作直接终止子进程。
#ifdef NSIG
	constexpr int kSignalLimit = NSIG;
#else
	constexpr int kSignalLimit = 65;
#endif
	for (int sig = 1; sig < kSignalLimit; ++sig) {
		if (sig == SIGKILL || sig == SIGSTOP)
			continue;
		struct sigaction current;
		if (::sigaction(sig, nullptr, &current) != 0)
			continue;
		if (current.sa_handler == SIG_IGN || current.sa_handler == SIG_DFL)
			continue;
		struct sigaction defaults;
		defaults.sa_handler = SIG_DFL;
		sigemptyset(&defaults.sa_mask);
		defaults.sa_flags = 0;
		::sigaction(sig, &defaults, nullptr);
	}
	::sigprocmask(SIG_SETMASK, &restoreMask, nullptr);
	if (::chdir(directory()) != 0)
		::chdir("/");
	::execve(program(), m_argv.constData(), m_envp.constData());
	::_exit(127);
}

} // namespace svedit
