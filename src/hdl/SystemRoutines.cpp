#include "hdl/SystemRoutines.h"

#include <QHash>

namespace svedit::hdl {
namespace {

QVector<SystemRoutine> buildTable() {
	QVector<SystemRoutine> table;
	table.reserve(128);
	auto add = [&table](const char *name, const char *kind, const char *signature,
		const char *returnType, const char *summary, const char *returnNote = "",
		const char *description = "") {
		table.append({QString::fromUtf8(name), QString::fromUtf8(kind),
			QString::fromUtf8(signature), QString::fromUtf8(returnType),
			QString::fromUtf8(summary), QString::fromUtf8(returnNote),
			QString::fromUtf8(description)});
	};

	// 打印：$display / $write / $strobe / $monitor 及进制后缀。
	add("$display", "task", "$display(input string format, input ... args)", "",
		"按格式输出到标准输出，行尾自动换行。");
	add("$displayb", "task", "$displayb(input string format, input ... args)", "",
		"同 $display，整数默认按二进制打印。");
	add("$displayh", "task", "$displayh(input string format, input ... args)", "",
		"同 $display，整数默认按十六进制打印。");
	add("$displayo", "task", "$displayo(input string format, input ... args)", "",
		"同 $display，整数默认按八进制打印。");
	add("$write", "task", "$write(input string format, input ... args)", "",
		"按格式输出，不自动换行。");
	add("$writeb", "task", "$writeb(input string format, input ... args)", "",
		"同 $write，整数默认按二进制打印。");
	add("$writeh", "task", "$writeh(input string format, input ... args)", "",
		"同 $write，整数默认按十六进制打印。");
	add("$writeo", "task", "$writeo(input string format, input ... args)", "",
		"同 $write，整数默认按八进制打印。");
	add("$strobe", "task", "$strobe(input string format, input ... args)", "",
		"在当前时间步结束时输出一次，适合看稳定后的值。");
	add("$strobeb", "task", "$strobeb(input string format, input ... args)", "",
		"同 $strobe，整数默认按二进制打印。");
	add("$strobeh", "task", "$strobeh(input string format, input ... args)", "",
		"同 $strobe，整数默认按十六进制打印。");
	add("$strobeo", "task", "$strobeo(input string format, input ... args)", "",
		"同 $strobe，整数默认按八进制打印。");
	add("$monitor", "task", "$monitor(input string format, input ... args)", "",
		"信号变化时自动打印；同一时刻只保留一个 $monitor。");
	add("$monitorb", "task", "$monitorb(input string format, input ... args)", "",
		"同 $monitor，整数默认按二进制打印。");
	add("$monitorh", "task", "$monitorh(input string format, input ... args)", "",
		"同 $monitor，整数默认按十六进制打印。");
	add("$monitoro", "task", "$monitoro(input string format, input ... args)", "",
		"同 $monitor，整数默认按八进制打印。");
	add("$monitoron", "task", "$monitoron", "",
		"恢复 $monitor 的自动打印。");
	add("$monitoroff", "task", "$monitoroff", "",
		"暂停 $monitor 的自动打印。");

	// 文件 I/O。
	add("$fopen", "function", "$fopen(input string filename, input string mode = \"w\")", "int",
		"打开文件，返回文件描述符。",
		"0 = 打开失败；非 0 = 多通道描述符（bit 0 置位表示该通道有效）。");
	add("$fclose", "task", "$fclose(input int fd)", "",
		"关闭 $fopen 打开的文件描述符。");
	add("$fflush", "task", "$fflush(input int fd = 0)", "",
		"把缓冲区写入文件；fd 为 0 时刷新全部输出。");
	add("$fdisplay", "task", "$fdisplay(input int fd, input string format, input ... args)", "",
		"按格式写入文件并换行。");
	add("$fdisplayb", "task", "$fdisplayb(input int fd, input string format, input ... args)", "",
		"同 $fdisplay，整数默认按二进制写入。");
	add("$fdisplayh", "task", "$fdisplayh(input int fd, input string format, input ... args)", "",
		"同 $fdisplay，整数默认按十六进制写入。");
	add("$fdisplayo", "task", "$fdisplayo(input int fd, input string format, input ... args)", "",
		"同 $fdisplay，整数默认按八进制写入。");
	add("$fwrite", "task", "$fwrite(input int fd, input string format, input ... args)", "",
		"按格式写入文件，不自动换行。");
	add("$fwriteb", "task", "$fwriteb(input int fd, input string format, input ... args)", "",
		"同 $fwrite，整数默认按二进制写入。");
	add("$fwriteh", "task", "$fwriteh(input int fd, input string format, input ... args)", "",
		"同 $fwrite，整数默认按十六进制写入。");
	add("$fwriteo", "task", "$fwriteo(input int fd, input string format, input ... args)", "",
		"同 $fwrite，整数默认按八进制写入。");
	add("$fstrobe", "task", "$fstrobe(input int fd, input string format, input ... args)", "",
		"在当前时间步结束时写入文件一次。");
	add("$fstrobeb", "task", "$fstrobeb(input int fd, input string format, input ... args)", "",
		"同 $fstrobe，整数默认按二进制写入。");
	add("$fstrobeh", "task", "$fstrobeh(input int fd, input string format, input ... args)", "",
		"同 $fstrobe，整数默认按十六进制写入。");
	add("$fstrobeo", "task", "$fstrobeo(input int fd, input string format, input ... args)", "",
		"同 $fstrobe，整数默认按八进制写入。");
	add("$fmonitor", "task", "$fmonitor(input int fd, input string format, input ... args)", "",
		"信号变化时自动写入文件。");
	add("$fmonitorb", "task", "$fmonitorb(input int fd, input string format, input ... args)", "",
		"同 $fmonitor，整数默认按二进制写入。");
	add("$fmonitorh", "task", "$fmonitorh(input int fd, input string format, input ... args)", "",
		"同 $fmonitor，整数默认按十六进制写入。");
	add("$fmonitoro", "task", "$fmonitoro(input int fd, input string format, input ... args)", "",
		"同 $fmonitor，整数默认按八进制写入。");
	add("$fgetc", "function", "$fgetc(input int fd)", "int",
		"从文件读取一个字符。",
		"返回读到的字符；EOF（-1）= 已到文件末尾或读取失败。");
	add("$ungetc", "function", "$ungetc(input int c, input int fd)", "int",
		"把字符退回文件流。",
		"0 = 退回成功；EOF（-1）= 失败。");
	add("$fgets", "function", "$fgets(output string str, input int fd)", "int",
		"从文件读取一行到 str。",
		"返回实际读到的字符数；0 = 未读到（已到末尾）。");
	add("$feof", "function", "$feof(input int fd)", "int",
		"判断文件是否已到末尾。",
		"非 0 = 已到末尾；0 = 未到末尾。");
	add("$ferror", "function", "$ferror(input int fd, output string str)", "int",
		"把上一次文件错误写入 str。",
		"0 = 无错误；非 0 = 错误码（同时把说明写入 str）。");
	add("$fscanf", "function", "$fscanf(input int fd, input string format, output ... args)", "int",
		"按格式从文件读取并赋值给参数。",
		"返回成功匹配并赋值的参数个数；0 = 无匹配；EOF（-1）= 读取前已到文件末尾。");
	add("$sscanf", "function", "$sscanf(input string str, input string format, output ... args)", "int",
		"按格式从字符串读取并赋值给参数。",
		"返回成功匹配并赋值的参数个数；0 = 无匹配；EOF（-1）= 读取前已到字符串末尾。");
	add("$fread", "function",
		"$fread(output integral data, input int fd, input int start = 0, input int count = -1)",
		"int", "从文件读取二进制数据到变量/存储器。",
		"返回实际读到的字节数；0 = 未读到。");
	add("$fseek", "function", "$fseek(input int fd, input int offset, input int whence)", "int",
		"定位文件读写位置；whence 为 0/1/2（起始/当前/末尾）。",
		"0 = 成功；非 0 = 失败。");
	add("$ftell", "function", "$ftell(input int fd)", "int", "返回当前文件读写位置。",
		"返回相对文件开头的字节偏移；-1 = 出错。");
	add("$rewind", "task", "$rewind(input int fd)", "", "把文件读写位置移到开头。");
	add("$sformat", "task", "$sformat(output string str, input string format, input ... args)", "",
		"按格式生成字符串写入 str。");
	add("$sformatf", "function", "$sformatf(input string format, input ... args)", "string",
		"按格式生成并返回字符串。");
	add("$swrite", "task", "$swrite(output string str, input ... args)", "",
		"把参数按默认格式写入字符串 str。");
	add("$swriteb", "task", "$swriteb(output string str, input ... args)", "",
		"同 $swrite，整数默认按二进制写入。");
	add("$swriteh", "task", "$swriteh(output string str, input ... args)", "",
		"同 $swrite，整数默认按十六进制写入。");
	add("$swriteo", "task", "$swriteo(output string str, input ... args)", "",
		"同 $swrite，整数默认按八进制写入。");

	// 结束、报告与外部命令。
	add("$finish", "task", "$finish(input int finish_number = 0)", "",
		"结束仿真；0 不打印统计，1/2 打印不同详细程度的统计。");
	add("$stop", "task", "$stop(input int finish_number = 0)", "",
		"暂停仿真并进入交互调试。");
	add("$exit", "task", "$exit", "", "退出当前进程（仿真器相关）。");
	add("$fatal", "task", "$fatal(input int finish_number = 1, input string format, input ... args)",
		"", "报致命错误并结束仿真。");
	add("$error", "task", "$error(input string format, input ... args)", "",
		"报错误信息，不结束仿真。");
	add("$warning", "task", "$warning(input string format, input ... args)", "",
		"报警告信息。");
	add("$info", "task", "$info(input string format, input ... args)", "",
		"输出提示信息。");
	add("$system", "function", "$system(input string command)", "int",
		"调用外部 shell 命令。",
		"返回与 C system() 相同的状态值，不是命令自身的退出码；-1 = 无法启动 shell。");

	// 时间与时间格式。
	add("$time", "function", "$time", "time", "返回当前仿真时间（64 位整数）。");
	add("$stime", "function", "$stime", "time", "返回当前仿真时间（32 位整数）。");
	add("$realtime", "function", "$realtime", "realtime", "返回当前仿真时间（实数）。");
	add("$timeformat", "task",
		"$timeformat(input int unit_number, input int precision, input string suffix, "
		"input int min_width)", "", "设置 %t 的时间单位、精度、后缀与最小宽度。");
	add("$printtimescale", "task", "$printtimescale(input string hierarchical_name = $root)", "",
		"打印指定层次模块的时间单位与精度。");

	// 随机数与分布。
	add("$random", "function", "$random(inout int seed)", "int",
		"返回 32 位有符号随机数，seed 会被更新。");
	add("$urandom", "function", "$urandom(inout int seed)", "int",
		"返回 32 位无符号随机数。");
	add("$urandom_range", "function", "$urandom_range(input int max, input int min = 0)", "int",
		"返回 [min, max] 范围内的无符号随机数。");
	add("$dist_uniform", "function", "$dist_uniform(inout int seed, input int start, input int end)",
		"int", "均匀分布随机数。");
	add("$dist_normal", "function", "$dist_normal(inout int seed, input int mean, input int std_dev)",
		"int", "正态分布随机数。");
	add("$dist_exponential", "function", "$dist_exponential(inout int seed, input int mean)", "int",
		"指数分布随机数。");
	add("$dist_poisson", "function", "$dist_poisson(inout int seed, input int mean)", "int",
		"泊松分布随机数。");
	add("$dist_chi_square", "function",
		"$dist_chi_square(inout int seed, input int degree_of_freedom)", "int", "卡方分布随机数。");
	add("$dist_t", "function", "$dist_t(inout int seed, input int degree_of_freedom)", "int",
		"t 分布随机数。");
	add("$dist_erlang", "function",
		"$dist_erlang(inout int seed, input int k_stage, input int mean)", "int",
		"爱尔朗分布随机数。");

	// 类型转换。
	add("$bitstoreal", "function", "$bitstoreal(input bit [63:0] bits)", "real",
		"把 64 位位模式解释成实数。");
	add("$realtobits", "function", "$realtobits(input real value)", "bit [63:0]",
		"把实数转成 64 位位模式。");
	add("$shortrealtobits", "function", "$shortrealtobits(input shortreal value)", "bit [31:0]",
		"把 shortreal 转成 32 位位模式。");
	add("$bitstoshortreal", "function", "$bitstoshortreal(input bit [31:0] bits)", "shortreal",
		"把 32 位位模式解释成 shortreal。");
	add("$itor", "function", "$itor(input int value)", "real", "整数转实数。");
	add("$rtoi", "function", "$rtoi(input real value)", "int", "实数截断转整数。");
	add("$signed", "function", "$signed(input expression)", "同参数类型", "按有符号数解释参数。");
	add("$unsigned", "function", "$unsigned(input expression)", "同参数类型", "按无符号数解释参数。");
	add("$cast", "function", "$cast(output type dest, input type src)", "int",
		"类型转换/向下转型。",
		"1 = 转换成功；0 = 失败（源对象与目标类型不兼容）。");

	// 位宽与数组查询。
	add("$bits", "function", "$bits(expression)", "int", "返回表达式或类型的总位数。");
	add("$clog2", "function", "$clog2(expression)", "int", "返回以 2 为底的上取整对数。",
		"0 返回 0；其余返回不小于 log2(值) 的最小整数。");
	add("$countones", "function", "$countones(expression)", "int", "统计 1 的个数。");
	add("$onehot", "function", "$onehot(expression)", "bit", "判断是否恰好一位为 1。",
		"1 = 恰好一位为 1；0 = 其它情况。");
	add("$onehot0", "function", "$onehot0(expression)", "bit", "判断是否至多一位为 1。",
		"1 = 没有或只有一位为 1；0 = 多于一位为 1。");
	add("$countbits", "function", "$countbits(expression, input bit [3:0] control)", "int",
		"按 control 选择统计 0/1/x/z 的个数。");
	add("$isunknown", "function", "$isunknown(expression)", "bit", "判断表达式是否含未知值。",
		"1 = 含 x 或 z；0 = 不含。");
	add("$isunbounded", "function", "$isunbounded(expression)", "bit", "判断参数是否为无界队列/数组。",
		"1 = 无界；0 = 有界或定长。");
	add("$typename", "function", "$typename(expression)", "string", "返回表达式的类型名。");
	add("$size", "function", "$size(array, input int dimension = 1)", "int",
		"返回指定维度的元素个数。");
	add("$dimensions", "function", "$dimensions(array)", "int", "返回数组的总维数。");
	add("$unpacked_dimensions", "function", "$unpacked_dimensions(array)", "int",
		"返回数组的非打包维数。");
	add("$left", "function", "$left(array, input int dimension = 1)", "int", "返回维度左边界。");
	add("$right", "function", "$right(array, input int dimension = 1)", "int", "返回维度右边界。");
	add("$low", "function", "$low(array, input int dimension = 1)", "int", "返回维度下界。");
	add("$high", "function", "$high(array, input int dimension = 1)", "int", "返回维度上界。");
	add("$increment", "function", "$increment(array, input int dimension = 1)", "int",
		"返回维度方向：+1 或 -1。");
	add("$width", "task", "$width(input time reference_event, input time limit, "
		"input time threshold = 0)", "", "SDF 脉冲宽度检查。");

	// 命令行参数。
	add("$test$plusargs", "function", "$test$plusargs(input string plusarg)", "int",
		"测试命令行是否存在指定 +plusarg。",
		"1 = 找到匹配的 plusarg；0 = 没找到。");
	add("$value$plusargs", "function", "$value$plusargs(input string format, output ... args)",
		"int", "读取 +name=value 形式的命令行参数并转换类型。",
		"1 = 找到且转换成功；0 = 未找到或转换失败。");

	// 断言中的采样函数。
	add("$past", "function", "$past(expression, input int num_ticks = 1)", "同参数类型",
		"返回前 num_ticks 个采样时刻的表达式值。");
	add("$rose", "function", "$rose(expression)", "bit", "判断采样值是否出现上升沿。",
		"1 = 上一采样为 0、当前为 1；0 = 其它。");
	add("$fell", "function", "$fell(expression)", "bit", "判断采样值是否出现下降沿。",
		"1 = 上一采样为 1、当前为 0；0 = 其它。");
	add("$stable", "function", "$stable(expression)", "bit", "判断相邻采样值是否不变。",
		"1 = 不变；0 = 变化。");
	add("$changed", "function", "$changed(expression)", "bit", "判断相邻采样值是否变化。",
		"1 = 变化；0 = 不变。");
	add("$sampled", "function", "$sampled(expression)", "同参数类型", "返回当前采样时刻的值。");
	add("$assertoff", "task", "$assertoff(input int levels = 0, input ... modules)", "",
		"关闭断言检查。");
	add("$asserton", "task", "$asserton(input int levels = 0, input ... modules)", "",
		"重新打开断言检查。");
	add("$assertkill", "task", "$assertkill(input int levels = 0, input ... modules)", "",
		"终止正在执行的断言线程。");
	add("$assertcontrol", "task",
		"$assertcontrol(input int control_type, input int directive_type, input int levels = 0, "
		"input ... modules)", "", "统一控制断言/覆盖率的开关与动作。");

	// VCD 波形与存储器文件。
	add("$dumpfile", "task", "$dumpfile(input string filename)", "",
		"指定 VCD 波形文件名。");
	add("$dumpvars", "task", "$dumpvars(input int levels = 0, input ... modules)", "",
		"开始记录指定层次的波形，levels=0 表示全部。");
	add("$dumpoff", "task", "$dumpoff", "", "暂停波形记录。");
	add("$dumpon", "task", "$dumpon", "", "恢复波形记录。");
	add("$dumpall", "task", "$dumpall", "", "立即写出所有变量的当前值。");
	add("$dumpflush", "task", "$dumpflush", "", "把波形缓冲区写入文件。");
	add("$readmemb", "task",
		"$readmemb(input string filename, output memory mem, input int start = 0, "
		"input int finish = -1)", "", "把二进制文本读入存储器。");
	add("$readmemh", "task",
		"$readmemh(input string filename, output memory mem, input int start = 0, "
		"input int finish = -1)", "", "把十六进制文本读入存储器。");
	add("$writememb", "task",
		"$writememb(input string filename, input memory mem, input int start = 0, "
		"input int finish = -1)", "", "把存储器按二进制文本写出。");
	add("$writememh", "task",
		"$writememh(input string filename, input memory mem, input int start = 0, "
		"input int finish = -1)", "", "把存储器按十六进制文本写出。");

	// SDF 时序检查与回放。
	add("$setup", "task", "$setup(input time data_event, input time reference_event, "
		"input time limit)", "", "SDF 建立时间检查：数据事件早于时钟事件时报告违例。");
	add("$hold", "task", "$hold(input time reference_event, input time data_event, "
		"input time limit)", "", "SDF 保持时间检查：数据事件早于时钟事件时报告违例。");
	add("$setuphold", "task", "$setuphold(input time reference_event, input time data_event, "
		"input time setup_limit, input time hold_limit)", "",
		"同时做建立与保持时间检查。");
	add("$recovery", "task", "$recovery(input time reference_event, input time data_event, "
		"input time limit)", "", "SDF 恢复时间检查。");
	add("$removal", "task", "$removal(input time reference_event, input time data_event, "
		"input time limit)", "", "SDF 移除时间检查。");
	add("$recrem", "task", "$recrem(input time reference_event, input time data_event, "
		"input time recovery_limit, input time removal_limit)", "",
		"同时做恢复与移除时间检查。");
	add("$skew", "task", "$skew(input time reference_event, input time data_event, "
		"input time limit)", "", "SDF 偏斜检查。");
	add("$timeskew", "task", "$timeskew(input time reference_event, input time data_event, "
		"input time limit, input bit event_based = 0)", "", "SDF 时间偏斜检查。");
	add("$fullskew", "task", "$fullskew(input time reference_event, input time data_event, "
		"input time limit1, input time limit2)", "", "SDF 双向偏斜检查。");
	add("$period", "task", "$period(input time reference_event, input time limit)", "",
		"SDF 周期检查。");
	add("$nochange", "task", "$nochange(input time reference_event, input time data_event, "
		"input time start_edge_offset, input time end_edge_offset)", "",
		"SDF 电平不变检查。");
	add("$record", "task", "$record(input string filename)", "", "记录 SDF 时序信息。");
	add("$replay", "task", "$replay(input string filename)", "", "回放 SDF 时序信息。");
	add("$sdf_annotate", "task", "$sdf_annotate(input string sdf_file, input ... args)", "",
		"把 SDF 文件反标到时序检查。");

	// 数学函数（IEEE 1800 §20.8）。
	add("$ln", "function", "$ln(input real x)", "real", "自然对数。");
	add("$log10", "function", "$log10(input real x)", "real", "以 10 为底的对数。");
	add("$exp", "function", "$exp(input real x)", "real", "自然指数。");
	add("$sqrt", "function", "$sqrt(input real x)", "real", "平方根。");
	add("$pow", "function", "$pow(input real base, input real exponent)", "real",
		"幂运算 base^exponent。");
	add("$floor", "function", "$floor(input real x)", "real", "向下取整。");
	add("$ceil", "function", "$ceil(input real x)", "real", "向上取整。");
	add("$sin", "function", "$sin(input real x)", "real", "正弦（弧度）。");
	add("$cos", "function", "$cos(input real x)", "real", "余弦（弧度）。");
	add("$tan", "function", "$tan(input real x)", "real", "正切（弧度）。");
	add("$asin", "function", "$asin(input real x)", "real", "反正弦。");
	add("$acos", "function", "$acos(input real x)", "real", "反余弦。");
	add("$atan", "function", "$atan(input real x)", "real", "反正切。");
	add("$atan2", "function", "$atan2(input real y, input real x)", "real",
		"按象限返回 y/x 的反正切。");
	add("$hypot", "function", "$hypot(input real x, input real y)", "real",
		"返回 sqrt(x*x + y*y)。");
	add("$sinh", "function", "$sinh(input real x)", "real", "双曲正弦。");
	add("$cosh", "function", "$cosh(input real x)", "real", "双曲余弦。");
	add("$tanh", "function", "$tanh(input real x)", "real", "双曲正切。");
	add("$asinh", "function", "$asinh(input real x)", "real", "反双曲正弦。");
	add("$acosh", "function", "$acosh(input real x)", "real", "反双曲余弦。");
	add("$atanh", "function", "$atanh(input real x)", "real", "反双曲正切。");

	// 断言 pass/fail/vacuous 控制。
	add("$assertpasson", "task", "$assertpasson(input int levels = 0, input ... modules)", "",
		"断言成功时继续执行 pass 动作。");
	add("$assertpassoff", "task", "$assertpassoff(input int levels = 0, input ... modules)", "",
		"断言成功时不执行 pass 动作。");
	add("$assertfailon", "task", "$assertfailon(input int levels = 0, input ... modules)", "",
		"断言失败时继续执行 fail 动作。");
	add("$assertfailoff", "task", "$assertfailoff(input int levels = 0, input ... modules)", "",
		"断言失败时不执行 fail 动作。");
	add("$assertnonvacuouson", "task",
		"$assertnonvacuouson(input int levels = 0, input ... modules)", "",
		"仅非空成功（non-vacuous success）时执行 pass 动作。");
	add("$assertvacuousoff", "task",
		"$assertvacuousoff(input int levels = 0, input ... modules)", "",
		"空成功（vacuous success）时不执行 pass 动作。");

	// 覆盖率控制/查询。
	add("$coverage_control", "function",
		"$coverage_control(input int control, input int coverage_type, input int scope, "
		"input string name)", "int", "控制覆盖率采集、报告与数据库操作。");
	add("$coverage_get_max", "function",
		"$coverage_get_max(input int coverage_type, input int scope, input string name)", "int",
		"返回指定覆盖组的最大覆盖率。");
	add("$coverage_get", "function",
		"$coverage_get(input int coverage_type, input int scope, input string name)", "int",
		"返回指定覆盖组的当前覆盖率。");
	add("$coverage_merge", "function",
		"$coverage_merge(input int coverage_type, input string name)", "int",
		"合并覆盖率数据库。");
	add("$coverage_save", "function",
		"$coverage_save(input int coverage_type, input string name)", "int",
		"保存覆盖率数据库。");
	add("$get_coverage", "function", "$get_coverage()", "real",
		"返回当前所有覆盖组的总覆盖率。",
		"0–100 的百分比；没有覆盖数据时为 0。");
	add("$set_coverage_db_name", "task", "$set_coverage_db_name(input string name)", "",
		"设置覆盖率数据库文件名。");
	add("$load_coverage_db", "task", "$load_coverage_db(input string name)", "",
		"加载覆盖率数据库。");

	// 全局时钟采样函数。
	add("$future_gclk", "function", "$future_gclk(expression)", "同参数类型",
		"返回表达式在下一个全局时钟沿的采样值。");
	add("$rising_gclk", "function", "$rising_gclk(expression)", "bit",
		"表达式在全局时钟沿上升时返回 1。");
	add("$falling_gclk", "function", "$falling_gclk(expression)", "bit",
		"表达式在全局时钟沿下降时返回 1。");
	add("$steady_gclk", "function", "$steady_gclk(expression)", "bit",
		"表达式在全局时钟沿保持不变时返回 1。");
	add("$changing_gclk", "function", "$changing_gclk(expression)", "bit",
		"表达式在全局时钟沿发生变化时返回 1。");
	add("$global_clock", "function", "$global_clock()", "clocking event",
		"返回全局时钟事件。");

	// 随机队列/统计分析（Verilog-2001 继承）。
	add("$q_initialize", "function",
		"$q_initialize(input int q_id, input int q_type, input int max_length)", "int",
		"初始化随机队列。",
		"0 = 成功；非 0 = 错误码（队列已存在、参数非法、内存不足等）。");
	add("$q_add", "function", "$q_add(input int q_id, input int job_id, input int inform_id)",
		"int", "向随机队列加入一个作业。",
		"0 = 成功；非 0 = 错误码（队列已满、队列不存在等）。");
	add("$q_remove", "function",
		"$q_remove(input int q_id, input int job_id, input int inform_id)", "int",
		"从随机队列取出一个作业。",
		"0 = 成功；非 0 = 错误码（队列为空、队列不存在等）。");
	add("$q_full", "function", "$q_full(input int q_id)", "int",
		"判断随机队列是否已满。",
		"1 = 已满；0 = 未满。");
	add("$q_exam", "function",
		"$q_exam(input int q_id, input int statistic, output int value)", "int",
		"读取随机队列统计信息并写入 value。",
		"0 = 成功；非 0 = 错误码（队列或统计项不存在等）。");

	// Verilog-2001 组合逻辑建模任务（$async$* / $sync$*）。
	add("$async$and$array", "task",
		"$async$and$array(output memory out, input memory in1, input memory in2)", "",
		"异步与：逐元素 out = in1 & in2。");
	add("$async$nand$array", "task",
		"$async$nand$array(output memory out, input memory in1, input memory in2)", "",
		"异步与非：逐元素 out = ~(in1 & in2)。");
	add("$async$or$array", "task",
		"$async$or$array(output memory out, input memory in1, input memory in2)", "",
		"异步或：逐元素 out = in1 | in2。");
	add("$async$nor$array", "task",
		"$async$nor$array(output memory out, input memory in1, input memory in2)", "",
		"异步或非：逐元素 out = ~(in1 | in2)。");
	add("$async$and$plane", "task",
		"$async$and$plane(output reg out, input reg in1, input reg in2)", "",
		"异步与：按位 out = in1 & in2。");
	add("$async$nand$plane", "task",
		"$async$nand$plane(output reg out, input reg in1, input reg in2)", "",
		"异步与非：按位 out = ~(in1 & in2)。");
	add("$async$or$plane", "task",
		"$async$or$plane(output reg out, input reg in1, input reg in2)", "",
		"异步或：按位 out = in1 | in2。");
	add("$async$nor$plane", "task",
		"$async$nor$plane(output reg out, input reg in1, input reg in2)", "",
		"异步或非：按位 out = ~(in1 | in2)。");
	add("$sync$and$array", "task",
		"$sync$and$array(output memory out, input memory in1, input memory in2)", "",
		"同步与：在时钟沿逐元素 out = in1 & in2。");
	add("$sync$nand$array", "task",
		"$sync$nand$array(output memory out, input memory in1, input memory in2)", "",
		"同步与非：在时钟沿逐元素 out = ~(in1 & in2)。");
	add("$sync$or$array", "task",
		"$sync$or$array(output memory out, input memory in1, input memory in2)", "",
		"同步或：在时钟沿逐元素 out = in1 | in2。");
	add("$sync$nor$array", "task",
		"$sync$nor$array(output memory out, input memory in1, input memory in2)", "",
		"同步或非：在时钟沿逐元素 out = ~(in1 | in2)。");
	add("$sync$and$plane", "task",
		"$sync$and$plane(output reg out, input reg in1, input reg in2)", "",
		"同步与：在时钟沿按位 out = in1 & in2。");
	add("$sync$nand$plane", "task",
		"$sync$nand$plane(output reg out, input reg in1, input reg in2)", "",
		"同步与非：在时钟沿按位 out = ~(in1 & in2)。");
	add("$sync$or$plane", "task",
		"$sync$or$plane(output reg out, input reg in1, input reg in2)", "",
		"同步或：在时钟沿按位 out = in1 | in2。");
	add("$sync$nor$plane", "task",
		"$sync$nor$plane(output reg out, input reg in1, input reg in2)", "",
		"同步或非：在时钟沿按位 out = ~(in1 | in2)。");

	// VCD/EVCD 控制补充。
	add("$dumplimit", "task", "$dumplimit(input int limit)", "",
		"限制 VCD 文件最大字节数。");
	add("$dumpports", "task", "$dumpports(input string filename, input ... modules)", "",
		"记录端口电平变化（EVCD）。");
	add("$dumpportsoff", "task", "$dumpportsoff(input ... modules)", "",
		"暂停端口变化记录。");
	add("$dumpportson", "task", "$dumpportson(input ... modules)", "",
		"恢复端口变化记录。");
	add("$dumpportsall", "task", "$dumpportsall(input ... modules)", "",
		"立即写出所有端口当前值。");
	add("$dumpportsflush", "task", "$dumpportsflush", "",
		"把 EVCD 缓冲区写入文件。");
	add("$dumpportslimit", "task", "$dumpportslimit(input int limit)", "",
		"限制 EVCD 文件最大字节数。");

	// 补齐 IEEE 1800 常用但原表未列的几组。
	add("$fmonitoron", "task", "$fmonitoron", "",
		"恢复 $fmonitor 的自动写入。");
	add("$fmonitoroff", "task", "$fmonitoroff", "",
		"暂停 $fmonitor 的自动写入。");
	add("$srandom", "task", "$srandom(input int seed)", "",
		"用 seed 重置当前进程的随机数发生器，使后续 $urandom 可复现。");
	add("$get_randstate", "function", "$get_randstate()", "string",
		"把当前进程随机数发生器的内部状态编码成字符串返回，可供 $set_randstate 恢复。");
	add("$set_randstate", "task", "$set_randstate(input string state)", "",
		"恢复由 $get_randstate 保存的随机数状态。");
	add("$past_gclk", "function",
		"$past_gclk(input expr, input int gclk_event, input int number_of_ticks = 1)",
		"同 expr", "按指定全局时钟事件取若干拍前的采样值。");
	add("$rose_gclk", "function",
		"$rose_gclk(input expr, input int gclk_event, input int number_of_ticks = 1)",
		"bit", "判断 expr 相对该全局时钟上一拍是否由 0 变 1。");
	add("$fell_gclk", "function",
		"$fell_gclk(input expr, input int gclk_event, input int number_of_ticks = 1)",
		"bit", "判断 expr 相对该全局时钟上一拍是否由 1 变 0。");
	add("$stable_gclk", "function",
		"$stable_gclk(input expr, input int gclk_event, input int number_of_ticks = 1)",
		"bit", "判断 expr 相对该全局时钟上一拍是否保持不变。");
	add("$changed_gclk", "function",
		"$changed_gclk(input expr, input int gclk_event, input int number_of_ticks = 1)",
		"bit", "判断 expr 相对该全局时钟上一拍是否发生变化。");
	add("$inferred_clock", "function", "$inferred_clock", "bit",
		"在属性表达式中取隐式推断的时钟事件。");
	add("$inferred_enable", "function", "$inferred_enable", "bit",
		"在属性表达式中取隐式推断的 enable 条件。");
	add("$inferred_disable", "function", "$inferred_disable", "bit",
		"在属性表达式中取隐式推断的 disable 条件。");
	add("$timeunit", "function", "$timeunit", "time",
		"返回当前作用域的时间单位（以时间精度计数的整数值）。");
	add("$timeprecision", "function", "$timeprecision", "time",
		"返回当前作用域的时间精度。");


	const QHash<QString, QString> detailed = {
		{ QStringLiteral("$display"), QStringLiteral("按格式串把参数写到标准输出，末尾自动换行。格式支持 %d/%h/%b/%o/%s/%t/%m/%v/%p/%f/%e/%g 及宽度、精度修饰；未知位 x/z 按字面打印。") },
		{ QStringLiteral("$write"), QStringLiteral("同 $display，但末尾不自动换行。") },
		{ QStringLiteral("$strobe"), QStringLiteral("在当前时间步所有活动事件与 NBA 都结束、值稳定后输出一次，适合看稳定后的值；输出时机晚于 $display。") },
		{ QStringLiteral("$monitor"), QStringLiteral("当前时间步结束时检查参数，任一参数变化就打印一行；整个仿真同时只有一个 $monitor 生效，后调用的会替换先前的，可用 $monitoron/off 控制。") },
		{ QStringLiteral("$swrite"), QStringLiteral("按默认格式把参数写入字符串变量，不追加换行；$swriteb/h/o 分别指定默认二进制/十六进制/八进制。") },
		{ QStringLiteral("$sformat"), QStringLiteral("按格式串格式化参数并写入字符串变量；第一个参数是输出目标，第二个是格式串。") },
		{ QStringLiteral("$sformatf"), QStringLiteral("按格式串格式化参数并返回生成的字符串，可直接用于表达式。") },
		{ QStringLiteral("$fdisplay"), QStringLiteral("把格式化结果按行写入 $fopen 返回的描述符，末尾换行；b/h/o 变体只改整数默认进制。") },
		{ QStringLiteral("$fwrite"), QStringLiteral("同 $fdisplay，但末尾不自动换行。") },
		{ QStringLiteral("$fstrobe"), QStringLiteral("在当前时间步结束时向文件写入一次，看到稳定后的值。") },
		{ QStringLiteral("$fmonitor"), QStringLiteral("参数变化时向文件自动写入一行；可用 $fmonitoron/off 暂停与恢复。") },
		{ QStringLiteral("$fopen"), QStringLiteral("mode 支持 r/w/a 及 r+/w+/a+（r+ 读写、w+ 截断读写、a+ 追加读写）；只给文件名时返回多通道描述符（每次调用占一位，可一次写多个文件），带 mode 时返回普通文件描述符；返回 0 表示打开失败。") },
		{ QStringLiteral("$fclose"), QStringLiteral("关闭 $fopen 打开的描述符；对多通道描述符会关闭其中置位的所有文件。") },
		{ QStringLiteral("$fflush"), QStringLiteral("把描述符的缓冲区刷到文件；fd 为 0 时刷新当前所有输出。") },
		{ QStringLiteral("$fgetc"), QStringLiteral("从文件读一个字节并返回其无符号值；到文件尾或出错返回 EOF（-1）。") },
		{ QStringLiteral("$ungetc"), QStringLiteral("把字符 c 退回文件流，下一次读取会先读到它；0 表示成功，EOF（-1）表示失败。") },
		{ QStringLiteral("$fgets"), QStringLiteral("从文件读取一行到 str（含行尾换行），返回读入的字符数；返回 0 表示已到文件尾。") },
		{ QStringLiteral("$feof"), QStringLiteral("到达文件尾返回非 0，否则返回 0；只有真正读过文件尾后才会置位。") },
		{ QStringLiteral("$ferror"), QStringLiteral("返回上一次文件操作的错误码（0 表示无错误），并把对应的错误说明写入 str。") },
		{ QStringLiteral("$fscanf"), QStringLiteral("按 format 从文件 fd 读取并写入后续参数；参数不足时行为未定义，format 用完而参数有剩余时多余参数被忽略；format 或读到的数据含未知位 x/z 时返回 EOF（-1）。成功返回匹配并赋值的参数个数，0 表示未匹配到任何项。") },
		{ QStringLiteral("$sscanf"), QStringLiteral("按 format 从字符串 str 读取并写入后续参数。format 的每个转换说明对应一个参数；参数不足时行为未定义，format 用完而参数有剩余时多余参数被忽略；format 或 str 含未知位 x/z 时返回 EOF（-1）。成功返回匹配并赋值的参数个数，0 表示未匹配到任何项，读取第一个字符前已到末尾返回 EOF。") },
		{ QStringLiteral("$fread"), QStringLiteral("从描述符读取二进制数据到整型变量或存储器。start 是目标内起始位置，count 是字节数（-1 表示读到文件尾）；返回实际读到的字节数。") },
		{ QStringLiteral("$fseek"), QStringLiteral("设置文件读写位置：whence=0 从文件头、1 从当前位置、2 从文件尾；返回 0 成功、非 0 失败。") },
		{ QStringLiteral("$ftell"), QStringLiteral("返回当前文件读写位置相对文件头的字节偏移；-1 表示出错。") },
		{ QStringLiteral("$rewind"), QStringLiteral("把文件读写位置移到文件开头，等价于 $fseek(fd, 0, 0)。") },
		{ QStringLiteral("$finish"), QStringLiteral("结束仿真。finish_number 控制结束时的诊断输出：0 不打印，1 打印时间与位置，2 额外打印内存/CPU 统计（具体由仿真器实现）。") },
		{ QStringLiteral("$stop"), QStringLiteral("暂停仿真并进入交互模式；finish_number 的含义与 $finish 相同。") },
		{ QStringLiteral("$exit"), QStringLiteral("退出当前仿真进程（由仿真器定义具体行为）。") },
		{ QStringLiteral("$fatal"), QStringLiteral("以致命错误级别报告信息并结束仿真。finish_number 控制结束时打印的诊断级别（默认 1），format 与后续参数同 $display。") },
		{ QStringLiteral("$error"), QStringLiteral("报告一个错误级别消息并继续仿真；格式同 $display，会进入报告服务器/日志。") },
		{ QStringLiteral("$warning"), QStringLiteral("报告一个警告级别消息并继续仿真。") },
		{ QStringLiteral("$info"), QStringLiteral("报告一个提示级别消息并继续仿真。") },
		{ QStringLiteral("$system"), QStringLiteral("调用外部 shell 执行 command，返回与 C 语言 system() 相同的状态值（不是命令自身的退出码）；-1 表示无法启动 shell。") },
		{ QStringLiteral("$time"), QStringLiteral("返回当前仿真时间，按本作用域时间单位取整为 64 位整数。") },
		{ QStringLiteral("$stime"), QStringLiteral("返回当前仿真时间，按本作用域时间单位取整为 32 位整数；时间很大时会截断。") },
		{ QStringLiteral("$realtime"), QStringLiteral("返回当前仿真时间，保留时间精度的小数部分，类型为 real。") },
		{ QStringLiteral("$timeformat"), QStringLiteral("设置 %t 的显示格式：unit_number 是时间单位指数（0=s、-3=ms、-6=us、-9=ns、-12=ps 等，负数精度可用），precision 是小数位数，suffix 是单位后缀，min_width 是最小宽度。") },
		{ QStringLiteral("$printtimescale"), QStringLiteral("打印指定模块层次的时间单位与时间精度；不传参数时打印当前模块。") },
		{ QStringLiteral("$timeunit"), QStringLiteral("返回当前作用域的时间单位，数值以当前时间精度为单位；常用于在系统函数中检查时间粒度。") },
		{ QStringLiteral("$timeprecision"), QStringLiteral("返回当前作用域的时间精度。") },
		{ QStringLiteral("$test$plusargs"), QStringLiteral("检查命令行是否带有以 str 开头的 + 选项（前缀匹配、区分大小写）；有则返回非 0，没有返回 0。只判断存在性，不读取值。") },
		{ QStringLiteral("$value$plusargs"), QStringLiteral("按 format 匹配命令行 + 选项并把值读到后续变量。format 形如 \"seed=%d\" 或 \"file=%s\"；匹配成功返回 1，没有匹配返回 0，变量保持原值。") },
		{ QStringLiteral("$random"), QStringLiteral("按种子 seed 生成 32 位有符号随机数，并就地更新 seed；相同种子序列可复现。不传 seed 时使用当前进程的随机数发生器。") },
		{ QStringLiteral("$urandom"), QStringLiteral("返回当前进程的 32 位无符号随机数；可选 seed 用于重置发生器。进程级随机种子可用 $srandom 设置。") },
		{ QStringLiteral("$urandom_range"), QStringLiteral("返回 [min, max] 范围内的无符号随机整数；若 min 大于 max 会自动交换，两个参数都按无符号处理。") },
		{ QStringLiteral("$srandom"), QStringLiteral("用 seed 重设当前进程的随机数发生器；之后 $urandom/$urandom_range 的序列由该种子确定。") },
		{ QStringLiteral("$get_randstate"), QStringLiteral("把当前进程随机数发生器的内部状态编码为字符串返回，可与 $set_randstate 配合保存/恢复随机序列。") },
		{ QStringLiteral("$set_randstate"), QStringLiteral("把随机数发生器恢复到 $get_randstate 返回的状态字符串，继续产生相同序列。") },
		{ QStringLiteral("$dist_uniform"), QStringLiteral("按 [start, end] 均匀分布生成随机整数；seed 为 inout，调用后更新。") },
		{ QStringLiteral("$dist_normal"), QStringLiteral("按均值 mean、标准差 std_dev 的正态分布生成随机整数；seed 为 inout，调用后更新。") },
		{ QStringLiteral("$dist_exponential"), QStringLiteral("按均值 mean 的指数分布生成随机整数；seed 为 inout，调用后更新。") },
		{ QStringLiteral("$dist_poisson"), QStringLiteral("按均值 mean 的泊松分布生成随机整数；seed 为 inout，调用后更新。") },
		{ QStringLiteral("$dist_chi_square"), QStringLiteral("按自由度 2*mean 的卡方分布生成随机整数；seed 为 inout。") },
		{ QStringLiteral("$dist_t"), QStringLiteral("按自由度 2*mean 的 t 分布生成随机整数；seed 为 inout。") },
		{ QStringLiteral("$dist_erlang"), QStringLiteral("按 k=mean、n=3 的 Erlang 分布生成随机整数；seed 为 inout。") },
		{ QStringLiteral("$cast"), QStringLiteral("动态类型转换：dest 为变量时，src 能否转换成其类型由运行时决定，成功返回 1 并赋值，失败返回 0 且不改 dest；dest 为类型名时用于 $cast 类型检查。") },
		{ QStringLiteral("$bits"), QStringLiteral("返回表达式或数据类型占用的位数；动态数组/队列/关联数组等无固定位宽的类型返回 0，未定长类型需结合 $isunbounded 判断。") },
		{ QStringLiteral("$typename"), QStringLiteral("返回表达式或数据类型的类型名字符串，适合调试和打印；对类句柄返回实际对象类型名。") },
		{ QStringLiteral("$isunbounded"), QStringLiteral("判断数据类型是否为无界类型（动态数组、队列、关联数组等），是则返回 1，否则 0。") },
		{ QStringLiteral("$size"), QStringLiteral("返回数组指定维度的元素个数；第二维参数默认 1。对定长/动态数组、队列等均可用。") },
		{ QStringLiteral("$left"), QStringLiteral("返回数组指定维度声明的左边界（按声明方向，不一定是最小下标）。") },
		{ QStringLiteral("$right"), QStringLiteral("返回数组指定维度声明的右边界。") },
		{ QStringLiteral("$low"), QStringLiteral("返回数组指定维度的最小合法下标（升序为左边界，降序为右边界）。") },
		{ QStringLiteral("$high"), QStringLiteral("返回数组指定维度的最大合法下标（升序为右边界，降序为左边界）。") },
		{ QStringLiteral("$increment"), QStringLiteral("返回数组指定维度的遍历方向步进：升序为 1，降序为 -1。") },
		{ QStringLiteral("$dimensions"), QStringLiteral("返回数组的总维度数（含打包与未打包维度）。") },
		{ QStringLiteral("$unpacked_dimensions"), QStringLiteral("返回数组的未打包维度数。") },
		{ QStringLiteral("$countbits"), QStringLiteral("统计表达式里等于给定值（0/1/x/z）的二进制位个数；可传多个待统计的值。") },
		{ QStringLiteral("$countones"), QStringLiteral("统计表达式二进制表示中 1 的个数。") },
		{ QStringLiteral("$onehot"), QStringLiteral("判断表达式是否恰好只有一位为 1；是返回 1，否则 0。") },
		{ QStringLiteral("$onehot0"), QStringLiteral("判断表达式是否至多只有一位为 1；是返回 1，否则 0。") },
		{ QStringLiteral("$isunknown"), QStringLiteral("判断表达式是否含任意 x 或 z 位；含则返回 1，否则 0。") },
		{ QStringLiteral("$signed"), QStringLiteral("把表达式按有符号数解释返回，不改变位模式与位宽。") },
		{ QStringLiteral("$unsigned"), QStringLiteral("把表达式按无符号数解释返回，不改变位模式与位宽。") },
		{ QStringLiteral("$clog2"), QStringLiteral("返回以 2 为底、向上取整的对数；参数为 0 或 1 时返回 0（用于计算表示 N 个状态所需位宽）。") },
		{ QStringLiteral("$ln"), QStringLiteral("自然对数，参数为实数，返回 real；参数 <= 0 时按仿真器的 NaN/异常处理。") },
		{ QStringLiteral("$log10"), QStringLiteral("以 10 为底的对数，返回 real。") },
		{ QStringLiteral("$exp"), QStringLiteral("自然指数 e^x，返回 real。") },
		{ QStringLiteral("$sqrt"), QStringLiteral("平方根，返回 real；负参数按仿真器规则处理。") },
		{ QStringLiteral("$pow"), QStringLiteral("幂运算 x^y，返回 real。") },
		{ QStringLiteral("$floor"), QStringLiteral("向下取整，返回 real。") },
		{ QStringLiteral("$ceil"), QStringLiteral("向上取整，返回 real。") },
		{ QStringLiteral("$sin"), QStringLiteral("正弦（弧度），返回 real。") },
		{ QStringLiteral("$cos"), QStringLiteral("余弦（弧度），返回 real。") },
		{ QStringLiteral("$tan"), QStringLiteral("正切（弧度），返回 real。") },
		{ QStringLiteral("$asin"), QStringLiteral("反正弦，返回弧度实数。") },
		{ QStringLiteral("$acos"), QStringLiteral("反余弦，返回弧度实数。") },
		{ QStringLiteral("$atan"), QStringLiteral("反正切，返回弧度实数。") },
		{ QStringLiteral("$atan2"), QStringLiteral("两参数反正切 atan2(y, x)，返回弧度实数。") },
		{ QStringLiteral("$hypot"), QStringLiteral("斜边长度 sqrt(x^2 + y^2)，返回 real。") },
		{ QStringLiteral("$sinh"), QStringLiteral("双曲正弦，返回 real。") },
		{ QStringLiteral("$cosh"), QStringLiteral("双曲余弦，返回 real。") },
		{ QStringLiteral("$tanh"), QStringLiteral("双曲正切，返回 real。") },
		{ QStringLiteral("$asinh"), QStringLiteral("反双曲正弦，返回 real。") },
		{ QStringLiteral("$acosh"), QStringLiteral("反双曲余弦，返回 real。") },
		{ QStringLiteral("$atanh"), QStringLiteral("反双曲正切，返回 real。") },
		{ QStringLiteral("$itor"), QStringLiteral("把整数转换为 real。") },
		{ QStringLiteral("$rtoi"), QStringLiteral("把实数转换为整数，直接截断小数部分（不四舍五入）。") },
		{ QStringLiteral("$realtobits"), QStringLiteral("把 64 位 real 的 IEEE 754 位模式转换为 64 位整数，常用于把实数按位传递。") },
		{ QStringLiteral("$bitstoreal"), QStringLiteral("把 64 位位模式按 IEEE 754 双精度解释为 real，与 $realtobits 互逆。") },
		{ QStringLiteral("$shortrealtobits"), QStringLiteral("把 32 位 shortreal 的 IEEE 754 位模式转换为 32 位整数。") },
		{ QStringLiteral("$bitstoshortreal"), QStringLiteral("把 32 位位模式按 IEEE 754 单精度解释为 shortreal。") },
		{ QStringLiteral("$sampled"), QStringLiteral("断言/属性中取表达式的当前采样值（在时钟采样事件后的值），避免读到组合毛刺。") },
		{ QStringLiteral("$past"), QStringLiteral("断言/属性中取前 number_of_ticks 个时钟拍的采样值；可选 gating 表达式与 gating 时钟事件。") },
		{ QStringLiteral("$rose"), QStringLiteral("判断表达式相对上一拍是否从 0 变为 1（含 x/z 按 Verilog 真值规则）；是返回 1。") },
		{ QStringLiteral("$fell"), QStringLiteral("判断表达式相对上一拍是否从 1 变为 0；是返回 1。") },
		{ QStringLiteral("$stable"), QStringLiteral("判断表达式相对上一拍是否保持不变；是返回 1。") },
		{ QStringLiteral("$changed"), QStringLiteral("判断表达式相对上一拍是否发生变化；是返回 1。") },
		{ QStringLiteral("$past_gclk"), QStringLiteral("按指定全局时钟事件取表达式若干拍前的采样值，用于 gclk 属性的历史值。") },
		{ QStringLiteral("$rose_gclk"), QStringLiteral("按指定全局时钟事件判断表达式是否由 0 变 1。") },
		{ QStringLiteral("$fell_gclk"), QStringLiteral("按指定全局时钟事件判断表达式是否由 1 变 0。") },
		{ QStringLiteral("$stable_gclk"), QStringLiteral("按指定全局时钟事件判断表达式是否保持不变。") },
		{ QStringLiteral("$changed_gclk"), QStringLiteral("按指定全局时钟事件判断表达式是否发生变化。") },
		{ QStringLiteral("$global_clock"), QStringLiteral("在 gclk 属性中使用全局时钟事件。") },
		{ QStringLiteral("$inferred_clock"), QStringLiteral("在属性表达式中返回隐式推断的时钟事件。") },
		{ QStringLiteral("$inferred_enable"), QStringLiteral("在属性表达式中返回隐式推断的使能条件。") },
		{ QStringLiteral("$inferred_disable"), QStringLiteral("在属性表达式中返回隐式推断的禁用条件。") },
		{ QStringLiteral("$assertcontrol"), QStringLiteral("按 control_type 控制断言/覆盖/假设的执行动作（如开启、关闭、kill、pass/fail/vacuous 动作），可指定覆盖类型与模块层次范围；具体常量由仿真器提供。") },
		{ QStringLiteral("$asserton"), QStringLiteral("打开指定实例/层次的断言检查；不传参时作用于全部。") },
		{ QStringLiteral("$assertoff"), QStringLiteral("关闭指定实例/层次的断言检查；不传参时作用于全部。") },
		{ QStringLiteral("$assertkill"), QStringLiteral("强制终止指定实例/层次中正在执行的断言线程。") },
		{ QStringLiteral("$assertpasson"), QStringLiteral("打开断言成功（pass）动作块。") },
		{ QStringLiteral("$assertpassoff"), QStringLiteral("关闭断言成功（pass）动作块。") },
		{ QStringLiteral("$assertfailon"), QStringLiteral("打开断言失败（fail）动作块。") },
		{ QStringLiteral("$assertfailoff"), QStringLiteral("关闭断言失败（fail）动作块。") },
		{ QStringLiteral("$assertnonvacuouson"), QStringLiteral("打开非空成功（non-vacuous success）动作块。") },
		{ QStringLiteral("$assertvacuousoff"), QStringLiteral("关闭空成功（vacuous success）动作块。") },
		{ QStringLiteral("$coverage_control"), QStringLiteral("控制覆盖率收集：control_constant 可取 SV_COV_START/STOP/RESET/CHECK/GET 等，coverage_type 指定语句/分支/条件/FSM/翻转等，并可按层次范围限定；返回 0/1 表示是否成功。") },
		{ QStringLiteral("$coverage_get_max"), QStringLiteral("返回指定覆盖率度量在本作用域能覆盖到的最大值（通常为总数/权重）。") },
		{ QStringLiteral("$coverage_get"), QStringLiteral("返回指定覆盖率度量当前已覆盖的数值，与 $coverage_get_max 一起算百分比。") },
		{ QStringLiteral("$coverage_merge"), QStringLiteral("把指定覆盖率数据库/类型合并到当前覆盖率数据中；返回合并是否成功。") },
		{ QStringLiteral("$coverage_save"), QStringLiteral("把当前覆盖率数据保存到指定文件；返回是否成功。") },
		{ QStringLiteral("$get_coverage"), QStringLiteral("返回当前作用域/整体的覆盖率百分比（0–100，按仿真器口径）。") },
		{ QStringLiteral("$set_coverage_db_name"), QStringLiteral("设置默认覆盖率数据库文件名。") },
		{ QStringLiteral("$load_coverage_db"), QStringLiteral("载入指定覆盖率数据库文件（用于合并历史覆盖率）。") },
		{ QStringLiteral("$dumpfile"), QStringLiteral("设置 VCD 输出文件名；必须在 $dumpvars 前调用才生效。") },
		{ QStringLiteral("$dumpvars"), QStringLiteral("开始把指定模块/层次（可指定层数，0 表示全部）的变量变化写入 VCD；不传模块时覆盖整个设计。") },
		{ QStringLiteral("$dumpoff"), QStringLiteral("暂停 VCD 记录并写出当前所有变量的 x 值，直到 $dumpon 恢复。") },
		{ QStringLiteral("$dumpon"), QStringLiteral("恢复 VCD 记录（与 $dumpoff 配对）。") },
		{ QStringLiteral("$dumpall"), QStringLiteral("立即把当前所有被记录变量的值写入 VCD（不等待变化）。") },
		{ QStringLiteral("$dumplimit"), QStringLiteral("限制 VCD 文件的最大字节数，超出后停止写入。") },
		{ QStringLiteral("$dumpflush"), QStringLiteral("把 VCD 缓冲区刷到文件。") },
		{ QStringLiteral("$dumpports"), QStringLiteral("开始 EVCD（端口电平变化）记录，指定输出文件与端口层次。") },
		{ QStringLiteral("$dumpportsoff"), QStringLiteral("暂停 EVCD 端口记录。") },
		{ QStringLiteral("$dumpportson"), QStringLiteral("恢复 EVCD 端口记录。") },
		{ QStringLiteral("$dumpportsall"), QStringLiteral("立即写出所有端口的当前 EVCD 值。") },
		{ QStringLiteral("$dumpportsflush"), QStringLiteral("把 EVCD 缓冲区刷到文件。") },
		{ QStringLiteral("$dumpportslimit"), QStringLiteral("限制 EVCD 文件的最大字节数。") },
		{ QStringLiteral("$readmemh"), QStringLiteral("从文件按十六进制读取数据到存储器；可指定起始/结束地址，文件内可用 @地址 跳转。文件项数与范围不匹配时给出警告。") },
		{ QStringLiteral("$readmemb"), QStringLiteral("同 $readmemh，但文件内容按二进制解析。") },
		{ QStringLiteral("$writememh"), QStringLiteral("把存储器指定地址范围按十六进制写入文件。") },
		{ QStringLiteral("$writememb"), QStringLiteral("把存储器指定地址范围按二进制写入文件。") },
		{ QStringLiteral("$setup"), QStringLiteral("时序检查：检查数据在不早于参考时钟沿 limit 前保持稳定；违例时翻转 notifier（若给出），只在 specify 块内有效。") },
		{ QStringLiteral("$hold"), QStringLiteral("时序检查：检查数据在参考时钟沿后至少保持 limit 时间；违例时翻转 notifier。") },
		{ QStringLiteral("$setuphold"), QStringLiteral("同时检查建立与保持时间，给出各自的 limit 与 notifier；还可在同一任务中指定 delayed 信号用于负时序检查。") },
		{ QStringLiteral("$recovery"), QStringLiteral("时序检查：检查异步复位/置位释放相对时钟沿的恢复时间（release 到 clock 的间隔），违例翻转 notifier。") },
		{ QStringLiteral("$removal"), QStringLiteral("时序检查：检查异步复位/置位释放相对时钟沿的移除时间（clock 到 release 的间隔），违例翻转 notifier。") },
		{ QStringLiteral("$recrem"), QStringLiteral("同时检查 recovery 与 removal 时间并给出两个 limit/notifier。") },
		{ QStringLiteral("$skew"), QStringLiteral("时序检查：检查两个事件之间的偏斜不超过 limit；违例翻转 notifier。") },
		{ QStringLiteral("$timeskew"), QStringLiteral("带参考事件与数据事件的 skew 检查，并支持 event_based 标志。") },
		{ QStringLiteral("$fullskew"), QStringLiteral("同时检查参考事件到数据事件、数据事件到参考事件两个方向的 skew，给出两个 limit/notifier。") },
		{ QStringLiteral("$period"), QStringLiteral("时序检查：检查周期信号相邻同向沿之间的最小周期 limit；违例翻转 notifier。") },
		{ QStringLiteral("$width"), QStringLiteral("时序检查：检查脉冲宽度不小于 limit（可指定 min/max 两条边沿）；违例翻转 notifier。") },
		{ QStringLiteral("$nochange"), QStringLiteral("时序检查：在指定起始/结束事件之间检查信号不变，limit 限定窗口；违例翻转 notifier。") },
		{ QStringLiteral("$sdf_annotate"), QStringLiteral("把 SDF 文件中的时序标注到指定模块实例：sdf_file 为文件，module 为实例，config_file 为配置，log_file 为日志，mtm_spec/scale_factors/scale_type 控制最小/典型/最大延迟与缩放。") },
		{ QStringLiteral("$q_initialize"), QStringLiteral("初始化随机队列资源统计（q_type、max_length），返回状态码；0 表示成功。") },
		{ QStringLiteral("$q_add"), QStringLiteral("向队列 q_id 加入一项作业，可带 job_id 与 inform_id；返回状态码。") },
		{ QStringLiteral("$q_remove"), QStringLiteral("从队列 q_id 取出一个作业及其信息；返回状态码。") },
		{ QStringLiteral("$q_full"), QStringLiteral("查询队列 q_id 是否已满；满返回 1，否则 0。") },
		{ QStringLiteral("$q_exam"), QStringLiteral("查询队列 q_id 的统计信息（当前长度、平均长度、最大长度等），写入 code 指定类别并返回状态。") },
		{ QStringLiteral("$displayb"), QStringLiteral("同 $display，末尾换行；未显式写进制的整数默认按二进制输出，显式 %d/%h/%o 格式不受影响。") },
		{ QStringLiteral("$displayh"), QStringLiteral("同 $display，末尾换行；未显式写进制的整数默认按十六进制输出。") },
		{ QStringLiteral("$displayo"), QStringLiteral("同 $display，末尾换行；未显式写进制的整数默认按八进制输出。") },
		{ QStringLiteral("$writeb"), QStringLiteral("同 $write，不换行；未显式写进制的整数默认按二进制输出。") },
		{ QStringLiteral("$writeh"), QStringLiteral("同 $write，不换行；未显式写进制的整数默认按十六进制输出。") },
		{ QStringLiteral("$writeo"), QStringLiteral("同 $write，不换行；未显式写进制的整数默认按八进制输出。") },
		{ QStringLiteral("$strobeb"), QStringLiteral("同 $strobe，在时间步结束时输出；未显式写进制的整数默认按二进制输出。") },
		{ QStringLiteral("$strobeh"), QStringLiteral("同 $strobe，在时间步结束时输出；未显式写进制的整数默认按十六进制输出。") },
		{ QStringLiteral("$strobeo"), QStringLiteral("同 $strobe，在时间步结束时输出；未显式写进制的整数默认按八进制输出。") },
		{ QStringLiteral("$monitorb"), QStringLiteral("同 $monitor，参数变化时输出；未显式写进制的整数默认按二进制输出。") },
		{ QStringLiteral("$monitorh"), QStringLiteral("同 $monitor，参数变化时输出；未显式写进制的整数默认按十六进制输出。") },
		{ QStringLiteral("$monitoro"), QStringLiteral("同 $monitor，参数变化时输出；未显式写进制的整数默认按八进制输出。") },
		{ QStringLiteral("$monitoron"), QStringLiteral("恢复所有被 $monitoroff 暂停的 $monitor 输出；不影响已经注册的监视表达式。") },
		{ QStringLiteral("$monitoroff"), QStringLiteral("暂停所有 $monitor 输出但保留监视；$monitoron 可恢复，期间值变化不会补打。") },
		{ QStringLiteral("$fdisplayb"), QStringLiteral("同 $fdisplay，写入后换行；未显式写进制的整数默认按二进制写入。") },
		{ QStringLiteral("$fdisplayh"), QStringLiteral("同 $fdisplay，写入后换行；未显式写进制的整数默认按十六进制写入。") },
		{ QStringLiteral("$fdisplayo"), QStringLiteral("同 $fdisplay，写入后换行；未显式写进制的整数默认按八进制写入。") },
		{ QStringLiteral("$fwriteb"), QStringLiteral("同 $fwrite，不换行；未显式写进制的整数默认按二进制写入。") },
		{ QStringLiteral("$fwriteh"), QStringLiteral("同 $fwrite，不换行；未显式写进制的整数默认按十六进制写入。") },
		{ QStringLiteral("$fwriteo"), QStringLiteral("同 $fwrite，不换行；未显式写进制的整数默认按八进制写入。") },
		{ QStringLiteral("$fstrobeb"), QStringLiteral("同 $fstrobe，在时间步结束时写入；未显式写进制的整数默认按二进制写入。") },
		{ QStringLiteral("$fstrobeh"), QStringLiteral("同 $fstrobe，在时间步结束时写入；未显式写进制的整数默认按十六进制写入。") },
		{ QStringLiteral("$fstrobeo"), QStringLiteral("同 $fstrobe，在时间步结束时写入；未显式写进制的整数默认按八进制写入。") },
		{ QStringLiteral("$fmonitorb"), QStringLiteral("同 $fmonitor，参数变化时写入；未显式写进制的整数默认按二进制写入。") },
		{ QStringLiteral("$fmonitorh"), QStringLiteral("同 $fmonitor，参数变化时写入；未显式写进制的整数默认按十六进制写入。") },
		{ QStringLiteral("$fmonitoro"), QStringLiteral("同 $fmonitor，参数变化时写入；未显式写进制的整数默认按八进制写入。") },
		{ QStringLiteral("$swriteb"), QStringLiteral("同 $swrite，写入字符串；未显式写进制的整数默认按二进制格式化。") },
		{ QStringLiteral("$swriteh"), QStringLiteral("同 $swrite，写入字符串；未显式写进制的整数默认按十六进制格式化。") },
		{ QStringLiteral("$swriteo"), QStringLiteral("同 $swrite，写入字符串；未显式写进制的整数默认按八进制格式化。") },
		{ QStringLiteral("$record"), QStringLiteral("把仿真过程中 SDF 时序检查/时序信息记录到指定文件，供后续 $replay 回放；具体内容由仿真器实现。") },
		{ QStringLiteral("$replay"), QStringLiteral("从 $record 生成的文件回放 SDF 时序信息，用于重复检查时序违例路径。") },
		{ QStringLiteral("$future_gclk"), QStringLiteral("返回表达式在全局时钟（gclk）下一个时钟沿的采样值，用于在属性中检查未来时刻的值。") },
		{ QStringLiteral("$rising_gclk"), QStringLiteral("在全局时钟（gclk）上升沿时返回 1，用于属性表达式中的时钟沿判定。") },
		{ QStringLiteral("$falling_gclk"), QStringLiteral("在全局时钟（gclk）下降沿时返回 1。") },
		{ QStringLiteral("$steady_gclk"), QStringLiteral("全局时钟（gclk）稳定（没有沿变化）时返回 1。") },
		{ QStringLiteral("$changing_gclk"), QStringLiteral("全局时钟（gclk）发生变化（出现沿）时返回 1。") },
		{ QStringLiteral("$async$and$array"), QStringLiteral("UDP 数组原语：对两个输入存储器逐元素做按位与，结果写入输出存储器；用于 UDP 阵列建模。") },
		{ QStringLiteral("$async$nand$array"), QStringLiteral("UDP 数组原语：对两个输入存储器逐元素做按位与非，结果写入输出存储器。") },
		{ QStringLiteral("$async$or$array"), QStringLiteral("UDP 数组原语：对两个输入存储器逐元素做按位或，结果写入输出存储器。") },
		{ QStringLiteral("$async$nor$array"), QStringLiteral("UDP 数组原语：对两个输入存储器逐元素做按位或非，结果写入输出存储器。") },
		{ QStringLiteral("$async$and$plane"), QStringLiteral("UDP 平面原语：对两个输入平面逐位做按位与，结果写入输出平面。") },
		{ QStringLiteral("$async$nand$plane"), QStringLiteral("UDP 平面原语：对两个输入平面逐位做按位与非，结果写入输出平面。") },
		{ QStringLiteral("$async$or$plane"), QStringLiteral("UDP 平面原语：对两个输入平面逐位做按位或，结果写入输出平面。") },
		{ QStringLiteral("$async$nor$plane"), QStringLiteral("UDP 平面原语：对两个输入平面逐位做按位或非，结果写入输出平面。") },
		{ QStringLiteral("$sync$and$array"), QStringLiteral("UDP 同步数组原语：在时钟沿把两个输入存储器逐元素按位与后写入输出存储器。") },
		{ QStringLiteral("$sync$nand$array"), QStringLiteral("UDP 同步数组原语：在时钟沿把两个输入存储器逐元素按位与非后写入输出存储器。") },
		{ QStringLiteral("$sync$or$array"), QStringLiteral("UDP 同步数组原语：在时钟沿把两个输入存储器逐元素按位或后写入输出存储器。") },
		{ QStringLiteral("$sync$nor$array"), QStringLiteral("UDP 同步数组原语：在时钟沿把两个输入存储器逐元素按位或非后写入输出存储器。") },
		{ QStringLiteral("$sync$and$plane"), QStringLiteral("UDP 同步平面原语：在时钟沿把两个输入平面逐位按位与后写入输出平面。") },
		{ QStringLiteral("$sync$nand$plane"), QStringLiteral("UDP 同步平面原语：在时钟沿把两个输入平面逐位按位与非后写入输出平面。") },
		{ QStringLiteral("$sync$or$plane"), QStringLiteral("UDP 同步平面原语：在时钟沿把两个输入平面逐位按位或后写入输出平面。") },
		{ QStringLiteral("$sync$nor$plane"), QStringLiteral("UDP 同步平面原语：在时钟沿把两个输入平面逐位按位或非后写入输出平面。") },
		{ QStringLiteral("$fmonitoron"), QStringLiteral("恢复所有被 $fmonitoroff 暂停的文件 $fmonitor 输出；监视表达式保持注册。") },
		{ QStringLiteral("$fmonitoroff"), QStringLiteral("暂停所有文件 $fmonitor 输出但保留监视；$fmonitoron 可恢复。") },
	};
	for (SystemRoutine &routine : table) {
		const auto it = detailed.constFind(routine.name);
		if (it != detailed.constEnd())
			routine.description = it.value();
	}

	return table;
}

} // namespace

const QVector<SystemRoutine> &systemRoutines() {
	static const QVector<SystemRoutine> table = buildTable();
	return table;
}

const SystemRoutine *findSystemRoutine(const QString &name) {
	for (const SystemRoutine &routine : systemRoutines()) {
		if (routine.name == name)
			return &routine;
	}
	return nullptr;
}

} // namespace svedit::hdl
