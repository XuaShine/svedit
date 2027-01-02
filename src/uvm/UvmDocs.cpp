// 标准 UVM API/宏说明表（悬停提示用）。
#include "uvm/UvmDocs.h"

namespace svedit::uvm {
namespace {

QVector<DocEntry> buildDocs() {
	QVector<DocEntry> table;
	auto add = [&table](const char *owner, const char *name, const char *kind,
		const char *summary, const char *returnNote = "",
		const char *description = "") {
		DocEntry entry;
		entry.owner = QString::fromUtf8(owner);
		entry.name = QString::fromUtf8(name);
		entry.kind = QString::fromUtf8(kind);
		entry.summary = QString::fromUtf8(summary);
		entry.returnNote = QString::fromUtf8(returnNote);
		entry.description = QString::fromUtf8(description);
		table.append(entry);
	};
	add("", "uvm_info", "macro", "以 UVM_INFO 级别报告一条信息（ID、消息、冗余度）。", "无返回值；受组件/全局的 verbosity 过滤，低于当前冗余度时不输出。", "宏展开为 uvm_report_info，自动带上文件名与行号；ID 用于按消息 ID 过滤/设置动作；消息可用 UVM 宏支持的 % 格式化参数。");
	add("", "uvm_warning", "macro", "以 UVM_WARNING 级别报告警告。", "无返回值；不受冗余度过滤；默认动作是显示。", "");
	add("", "uvm_error", "macro", "以 UVM_ERROR 级别报告错误。", "无返回值；计入 max_quit_count，达到阈值时结束仿真。", "");
	add("", "uvm_fatal", "macro", "以 UVM_FATAL 级别报告致命错误并结束仿真。", "无返回值；默认动作立即退出，后续语句不再执行。", "");
	add("", "uvm_object_utils", "macro", "把对象类型注册到 UVM factory，并生成 create/type_name 等样板代码。", "宏，无返回值。", "放在类声明体开头；字段的 print/copy/compare/pack 行为由类内的 uvm_field_* 注册块决定。带 _begin/_end 的版本用于包裹多条 uvm_field_*。");
	add("", "uvm_object_param_utils", "macro", "把参数化对象类型注册到 UVM factory，并生成 create/type_name 等样板代码。", "宏，无返回值。", "放在类声明体开头；字段的 print/copy/compare/pack 行为由类内的 uvm_field_* 注册块决定。带 _begin/_end 的版本用于包裹多条 uvm_field_*。");
	add("", "uvm_component_utils", "macro", "把组件类型注册到 UVM factory，并生成 create/type_name 等样板代码。", "宏，无返回值。", "放在类声明体开头；字段的 print/copy/compare/pack 行为由类内的 uvm_field_* 注册块决定。带 _begin/_end 的版本用于包裹多条 uvm_field_*。");
	add("", "uvm_component_param_utils", "macro", "把参数化组件类型注册到 UVM factory，并生成 create/type_name 等样板代码。", "宏，无返回值。", "放在类声明体开头；字段的 print/copy/compare/pack 行为由类内的 uvm_field_* 注册块决定。带 _begin/_end 的版本用于包裹多条 uvm_field_*。");
	add("", "uvm_object_utils_begin", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_object_utils_end", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_object_param_utils_begin", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_object_param_utils_end", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_component_utils_begin", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_component_utils_end", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_component_param_utils_begin", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_component_param_utils_end", "macro", "factory 注册块的开始/结束标记，中间放 uvm_field_* 字段声明。", "宏，无返回值。", "例如 uvm_object_utils_begin(my_t) 与 uvm_object_utils_end 之间逐行写 `uvm_field_int(...)。");
	add("", "uvm_field_int", "macro", "整型/定长向量字段的自动化（print/copy/compare/pack）注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_string", "macro", "string 字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_object", "macro", "对象句柄字段的自动化（默认按引用拷贝，可用标志改深拷贝）注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_enum", "macro", "枚举字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_event", "macro", "event 字段（仅 compare/print 有意义）注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_real", "macro", "real 字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_time", "macro", "time 字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_queue_int", "macro", "int 队列字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_array_int", "macro", "int 动态数组字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_sarray_int", "macro", "int 静态数组字段的自动化注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_field_aa_int_string", "macro", "关联数组字段的自动化（键/值类型见宏名）注册宏。", "宏，无返回值。", "形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；FLAG 决定参与哪些自动化操作。");
	add("", "uvm_declare_p_sequencer", "macro", "在 sequence 中声明 p_sequencer 句柄，并在 m_set_p_sequencer 中绑定到当前 sequencer。", "宏，无返回值。", "带类型的 p_sequencer 可直接访问目标 sequencer 的资源/配置。");
	add("", "uvm_register_cb", "macro", "把回调对象/类注册到 UVM 回调机制。", "宏，无返回值。", "");
	add("", "uvm_do", "macro", "创建并启动一个 sequence item（或子 sequence）。", "宏，无返回值；失败时按状态报告错误。", "等价于创建、start_item、randomize、finish_item 的组合。");
	add("", "uvm_do_with", "macro", "创建并发送 item，同时带 with { ... } 约束随机化。", "宏，无返回值。", "");
	add("", "uvm_create", "macro", "只创建 item，不发送、不随机化。", "宏，无返回值。", "");
	add("", "uvm_send", "macro", "发送已创建的 item（不随机化）。", "宏，无返回值。", "");
	add("", "uvm_rand_send", "macro", "随机化并发送已创建的 item。", "宏，无返回值。", "");
	add("", "uvm_sequence_utils", "macro", "把 sequence 类型注册到 sequencer 的序列库（旧式 API）。", "宏，无返回值。", "UVM 1.2 中已被 factory 机制取代，仍保留兼容。");
	add("", "uvm_sequencer_utils", "macro", "注册 sequencer 的序列库支持（旧式 API）。", "宏，无返回值。", "");
	add("", "uvm_analysis_imp_decl", "macro", "为 analysis_imp 生成带后缀的写入方法名，允许一个组件连接多个 analysis imp。", "宏，无返回值；声明后需实现 write_<后缀>()。", "例如 `uvm_analysis_imp_decl(_mon) 后使用 uvm_analysis_imp_mon，并实现 write_mon()。");
	add("", "uvm_begin_tr", "macro", "开始一条 UVM transaction 记录（用于事务记录/波形查看）。", "宏，返回 transaction handle。", "");
	add("", "uvm_end_tr", "macro", "结束一条 UVM transaction 记录。", "宏，无返回值。", "");
	add("uvm_object", "new", "function", "构造对象；可传 name 作为对象实例名。", "返回 uvm_object 句柄（构造函数）。", "");
	add("uvm_object", "create", "function", "按工厂注册的类型创建对象（工厂覆盖生效）。", "返回新建的 uvm_object 句柄。", "在 uvm_object_utils 注册后由宏生成/重写；用户通常不直接调用而是 clone/create。");
	add("uvm_object", "get_name", "function", "返回对象名。", "返回 string。", "");
	add("uvm_object", "get_full_name", "function", "返回带父层次的全名。", "返回 string。", "");
	add("uvm_object", "get_parent", "function", "返回父组件句柄（顶层或无父对象时为 null）。", "返回 uvm_component 句柄或 null。", "");
	add("uvm_object", "get_type_name", "function", "返回工厂注册的类型名字符串。", "返回 string。", "");
	add("uvm_object", "get_inst_id", "function", "返回对象实例的唯一编号。", "返回 int。", "");
	add("uvm_object", "get_type", "function", "返回对象的工厂类型包装对象。", "返回 uvm_object_wrapper。", "");
	add("uvm_object", "copy", "function", "按字段自动化定义复制另一个对象的字段值。", "void。", "");
	add("uvm_object", "clone", "function", "创建同类型新对象并复制当前对象字段。", "返回新的 uvm_object 句柄。", "");
	add("uvm_object", "compare", "function", "按字段自动化比较两个对象。", "返回 bit：1 表示相等，0 表示不同。", "可传入 uvm_comparer 控制比较策略。");
	add("uvm_object", "print", "function", "按字段自动化把对象内容打印到标准输出。", "void。", "");
	add("uvm_object", "sprint", "function", "按字段自动化把对象内容格式化为字符串返回。", "返回 string。", "");
	add("uvm_object", "record", "function", "把对象字段记录到 uvm_recorder。", "void。", "");
	add("uvm_object", "pack", "function", "按字段自动化把对象打包成位流。", "void（结果写入 packer/bitstream 输出参数）。", "");
	add("uvm_object", "unpack", "function", "按字段自动化从位流解包到对象。", "返回 int 状态，0 表示成功。", "");
	add("uvm_object", "pack_bytes", "function", "把对象打包成字节流。", "void。", "");
	add("uvm_object", "unpack_bytes", "function", "从字节流解包到对象。", "返回 int 状态，0 表示成功。", "");
	add("uvm_object", "pack_ints", "function", "把对象打包成 int 数组。", "void。", "");
	add("uvm_object", "unpack_ints", "function", "从 int 数组解包到对象。", "返回 int 状态，0 表示成功。", "");
	add("uvm_object", "set_int_local", "function", "按字段名设置整型字段值。", "void。", "");
	add("uvm_object", "set_string_local", "function", "按字段名设置字符串字段值。", "void。", "");
	add("uvm_object", "set_object_local", "function", "按字段名设置对象句柄字段值。", "void。", "");
	add("uvm_component", "build_phase", "function", "构建阶段：创建子组件、获取配置，自顶向下执行。", "void。", "不要在此阶段启动耗时任务或访问尚未构建的层次。");
	add("uvm_component", "connect_phase", "function", "连接阶段：连接 TLM 端口/导出，自底向上执行。", "void。", "");
	add("uvm_component", "end_of_elaboration_phase", "function", "细化结束阶段：做最终层次/配置检查，自底向上执行。", "void。", "");
	add("uvm_component", "start_of_simulation_phase", "function", "仿真开始前阶段：初始化运行期状态。", "void。", "");
	add("uvm_component", "run_phase", "task", "运行阶段：消费仿真时间的主体逻辑，各组件并行执行。", "task，无返回值；由 objection 决定何时结束。", "");
	add("uvm_component", "extract_phase", "function", "提取阶段：从运行期状态收集数据（自底向上）。", "void。", "");
	add("uvm_component", "check_phase", "function", "检查阶段：校验结果并报告错误（自底向上）。", "void。", "");
	add("uvm_component", "report_phase", "function", "报告阶段：汇总统计信息（自底向上）。", "void。", "");
	add("uvm_component", "final_phase", "function", "最终阶段：仿真结束前的清理（自顶向下）。", "void。", "");
	add("uvm_component", "raise_objection", "function", "为指定 phase 举起 objection，阻止该 phase 结束。", "void。", "常用在 run_phase 开头；objection 未全部 drop 前仿真不会结束。");
	add("uvm_component", "drop_objection", "function", "为指定 phase 放下 objection；归零后 phase 进入结束流程。", "void。", "");
	add("uvm_component", "set_drain_time", "function", "设置 objection 全部撤销后、phase 真正结束前的等待时间。", "void。", "");
	add("uvm_component", "get_drain_time", "function", "读取当前的 drain time。", "返回 time。", "");
	add("uvm_component", "set_timeout", "function", "设置组件在该 phase 的超时时间。", "void。", "");
	add("uvm_component", "get_timeout", "function", "读取超时时间。", "返回 time。", "");
	add("uvm_component", "get_num_children", "function", "返回直接子组件数量。", "返回 int。", "");
	add("uvm_component", "get_child", "function", "按名字返回直接子组件。", "返回 uvm_component 句柄，找不到为 null。", "");
	add("uvm_component", "get_children", "function", "返回所有直接子组件数组。", "输出参数为组件数组。", "");
	add("uvm_component", "get_first_child", "function", "返回第一个子组件（用于遍历）。", "返回 uvm_component 句柄。", "");
	add("uvm_component", "get_next_child", "function", "返回下一个同级子组件（用于遍历）。", "返回 uvm_component 句柄。", "");
	add("uvm_component", "lookup", "function", "按相对层次名查找子组件。", "返回 uvm_component 句柄，找不到为 null。", "");
	add("uvm_sequence_base", "start", "task", "在指定 sequencer 上启动 sequence。", "task，无返回值。", "可传 parent_sequence、priority、call_pre_post；结束后返回。");
	add("uvm_sequence_base", "start_item", "task", "向 sequencer 申请发送 item 的许可，并等待授权。", "task，无返回值。", "拿到授权后通常 randomize(item)，再调用 finish_item。");
	add("uvm_sequence_base", "finish_item", "task", "把 item 发给 driver 并等待 driver 完成（item_done）。", "task，无返回值。", "");
	add("uvm_sequence_base", "send_request", "task", "把 item 直接发给 sequencer。", "task，无返回值。", "");
	add("uvm_sequence_base", "wait_for_item_done", "task", "等待指定 transaction 被 driver 标记完成。", "task，无返回值。", "");
	add("uvm_sequence_base", "get_sequence_state", "function", "读取 sequence 生命周期状态。", "返回 uvm_sequence_state（CREATED/STARTED/STOPPED/FINISHED）。", "");
	add("uvm_sequence_base", "set_sequence_state", "function", "设置 sequence 状态（一般由框架调用）。", "void。", "");
	add("uvm_sequence_base", "get_priority", "function", "读取 sequence 仲裁优先级。", "返回 int。", "");
	add("uvm_sequence_base", "set_priority", "function", "设置 sequence 仲裁优先级。", "void。", "");
	add("uvm_sequence_base", "get_sequencer", "function", "返回运行该 sequence 的 sequencer 句柄。", "返回 uvm_sequencer_base 句柄。", "");
	add("uvm_sequence_base", "get_parent_sequence", "function", "返回父 sequence 句柄。", "返回 uvm_sequence_base 句柄或 null。", "");
	add("uvm_sequence_base", "set_parent_sequence", "function", "设置父 sequence。", "void。", "");
	add("uvm_sequence_base", "set_automatic_phase_objection", "function", "设置 sequence 启动时自动 raise、结束时自动 drop 所在 phase 的 objection。", "void。", "默认关闭。");
	add("uvm_sequence_base", "get_starting_phase", "function", "返回 sequence 启动时绑定的 phase 句柄。", "返回 uvm_phase 句柄。", "");
	add("uvm_sequence_base", "set_starting_phase", "function", "设置 sequence 绑定的起始 phase。", "void。", "");
	add("uvm_sequence_base", "kill", "function", "终止该 sequence 及派生的子 sequence。", "void。", "");
	add("uvm_sequence_base", "put_response", "function", "把响应放入 sequence 的响应队列。", "void。", "");
	add("uvm_sequence_base", "get_response", "task", "从响应队列取一个响应；队列为空时等待。", "task，输出响应到参数。", "");
	add("uvm_config_db", "set", "function", "把配置值写入 uvm_config_db：按上下文与实例名匹配。", "static function void。", "cntxt 通常为 null 或当前组件；inst_name 可带通配符。");
	add("uvm_config_db", "get", "function", "从 uvm_config_db 读取配置值。", "static function bit：1=匹配成功并赋值，0=未找到。", "值类型必须与存储的一致；未找到时 inout value 不变。");
	add("uvm_config_db", "exists", "function", "检查是否存在匹配的配置项。", "static function bit。", "");
	add("uvm_config_db", "wait_modified", "task", "等待指定配置项被 set 修改。", "task，无返回值。", "");
	add("uvm_resource_db", "set", "function", "向 uvm_resource_db 写入资源（按 scope/name）。", "static function void。", "");
	add("uvm_resource_db", "get", "function", "按 scope/name 读取资源。", "返回资源句柄或 null。", "");
	add("uvm_resource_db", "read_by_name", "function", "按完整名字读取资源值。", "返回 bit 状态并把值写入输出参数。", "");
	add("uvm_resource_db", "write_by_name", "function", "按完整名字写入资源值。", "static function void。", "");
	add("uvm_resource_db", "exists", "function", "检查指定名字的资源是否存在。", "返回 bit。", "");
	add("uvm_factory", "create_object_by_name", "function", "按类型名创建对象（工厂覆盖生效）。", "返回 uvm_object 句柄。", "");
	add("uvm_factory", "create_component_by_name", "function", "按类型名创建组件并挂到 parent 下。", "返回 uvm_component 句柄。", "");
	add("uvm_factory", "create_object_by_type", "function", "按 wrapper 类型创建对象。", "返回 uvm_object 句柄。", "");
	add("uvm_factory", "create_component_by_type", "function", "按 wrapper 类型创建组件。", "返回 uvm_component 句柄。", "");
	add("uvm_factory", "set_type_override_by_type", "function", "为某类型设置全局类型覆盖。", "static function void。", "");
	add("uvm_factory", "set_type_override_by_name", "function", "按类型名设置全局类型覆盖。", "static function void。", "");
	add("uvm_factory", "set_inst_override_by_type", "function", "按实例路径设置类型覆盖。", "static function void。", "");
	add("uvm_factory", "set_inst_override_by_name", "function", "按实例路径名设置类型覆盖。", "static function void。", "");
	add("uvm_factory", "find_override_by_type", "function", "查找类型对应的实际覆盖类型。", "返回 uvm_object_wrapper。", "");
	add("uvm_factory", "find_override_by_name", "function", "按类型名查找实际覆盖类型。", "返回 uvm_object_wrapper。", "");
	add("uvm_factory", "print", "function", "打印 factory 当前的覆盖表。", "void。", "");
	add("uvm_factory", "dump", "function", "导出 factory 状态用于调试。", "void。", "");
	add("uvm_root", "run_test", "task", "启动 UVM 测试平台：创建 test、依次运行各 phase。", "task，无返回值。", "");
	add("uvm_root", "find", "function", "按完整层次名查找组件。", "返回 uvm_component 句柄。", "");
	add("uvm_root", "find_all", "function", "按通配名查找所有匹配组件。", "输出组件数组。", "");
	add("uvm_root", "get", "function", "返回 uvm_root 单例句柄。", "返回 uvm_root。", "");
	add("uvm_root", "get_children", "function", "返回顶层组件数组。", "输出组件数组。", "");
	add("uvm_root", "get_num_children", "function", "返回顶层组件数量。", "返回 int。", "");
	add("uvm_root", "get_child", "function", "按名字返回顶层组件。", "返回 uvm_component 句柄。", "");
	add("uvm_root", "die", "function", "立即结束仿真并返回退出码。", "void。", "");
	add("uvm_phase", "get_name", "function", "返回 phase 名。", "返回 string。", "");
	add("uvm_phase", "get_full_name", "function", "返回 phase 完整层次名。", "返回 string。", "");
	add("uvm_phase", "get_state", "function", "返回 phase 当前状态。", "返回 uvm_phase_state。", "");
	add("uvm_phase", "wait_for_state", "task", "等待 phase 到达指定状态。", "task，无返回值。", "");
	add("uvm_phase", "jump", "task", "强制跳转到指定 phase。", "task，无返回值。", "");
	add("uvm_phase", "raise_objection", "function", "在指定 phase 上举起 objection。", "void。", "");
	add("uvm_phase", "drop_objection", "function", "在指定 phase 上放下 objection。", "void。", "");
	add("uvm_phase", "get_objection", "function", "返回该 phase 的 objection 对象。", "返回 uvm_objection 句柄。", "");
	add("uvm_report_object", "uvm_report_info", "function", "以 UVM_INFO 级别报告消息（ID/message/verbosity）。", "function void。", "");
	add("uvm_report_object", "uvm_report_warning", "function", "以 UVM_WARNING 级别报告警告。", "function void。", "");
	add("uvm_report_object", "uvm_report_error", "function", "以 UVM_ERROR 级别报告错误。", "function void。", "");
	add("uvm_report_object", "uvm_report_fatal", "function", "以 UVM_FATAL 级别报告致命错误并结束仿真。", "function void。", "");
	add("uvm_report_object", "uvm_report_enabled", "function", "判断当前 verbosity/severity/id 下该消息是否会输出。", "返回 bit。", "");
	add("uvm_report_object", "set_report_verbosity_level", "function", "设置本组件的报告冗余度阈值。", "void。", "");
	add("uvm_transaction", "set_transaction_id", "function", "设置事务编号。", "void。", "");
	add("uvm_transaction", "get_transaction_id", "function", "读取事务编号。", "返回 int。", "");
	add("uvm_sequence_item", "get_sequence_id", "function", "返回 item 所属 sequence 的编号。", "返回 int。", "");
	add("uvm_sequence_item", "set_sequence_id", "function", "设置 item 所属 sequence 编号。", "void。", "");
	add("uvm_analysis_port", "write", "function", "向所有已连接的 analysis imp 广播一个事务。", "function void。", "");
	add("uvm_analysis_port", "connect", "function", "连接到一个 analysis imp/export。", "function void。", "");
	add("uvm_analysis_imp", "write", "function", "接收来自 analysis port 的事务（用户实现 write 或 write_<后缀>）。", "function void；由用户重写。", "");
	add("uvm_tlm_fifo", "put", "task", "阻塞写入一个事务，队列满时等待。", "task，无返回值。", "");
	add("uvm_tlm_fifo", "get", "task", "阻塞取出一个事务，队列空时等待。", "task，输出事务。", "");
	add("uvm_tlm_fifo", "try_put", "function", "尝试写入，队列满时不等待。", "返回 bit：1=成功。", "");
	add("uvm_tlm_fifo", "try_get", "function", "尝试取出，队列空时不等待。", "返回 bit：1=成功。", "");
	add("uvm_tlm_fifo", "peek", "task", "窥视队首事务但不移除。", "task，输出事务。", "");
	add("uvm_comparer", "compare_field", "function", "按字段名比较两个对象字段。", "返回 bit：1=相等。", "");
	add("uvm_comparer", "compare_object", "function", "比较两个对象。", "返回 bit：1=相等。", "");
	add("uvm_printer", "print_field", "function", "打印单个字段。", "void。", "");
	add("uvm_printer", "print_object", "function", "打印对象。", "void。", "");
	add("uvm_packer", "pack_field", "function", "把一个字段打包进位流。", "void。", "");
	add("uvm_packer", "unpack_field", "function", "从位流解包一个字段。", "返回 int 状态。", "");
	add("uvm_object", "set_name", "function", "设置对象/组件实例名。", "void。", "");
	add("uvm_object", "get_uvm_seeding", "function", "返回当前对象/进程是否使用 UVM 随机种子机制。", "返回 bit。", "");
	add("uvm_object", "set_uvm_seeding", "function", "打开/关闭 UVM 随机种子机制。", "void。", "");
	add("uvm_object", "reseed", "function", "用新的种子重置对象随机数发生器。", "void。", "");
	add("uvm_object", "is_uvm_object", "function", "判断是否为 uvm_object 类型对象。", "返回 bit。", "");
	add("uvm_component", "get_report_verbosity_level", "function", "读取本组件当前报告冗余度阈值。", "返回 int。", "");
	add("uvm_component", "set_report_id_action", "function", "设置某个消息 ID 的默认动作（显示/计数/退出等）。", "void。", "");
	add("uvm_component", "set_report_severity_action", "function", "设置某个严重度级别的默认动作。", "void。", "");
	add("uvm_component", "set_report_max_quit_count", "function", "设置达到多少个 UVM_ERROR/FATAL 后结束仿真。", "void。", "");
	add("uvm_component", "get_report_max_quit_count", "function", "读取最大退出计数。", "返回 int。", "");
	add("uvm_component", "get_report_server", "function", "返回全局报告服务器句柄。", "返回 uvm_report_server。", "");
	add("uvm_component", "set_report_default_file", "function", "设置本组件所有报告的默认输出文件。", "void。", "");
	add("uvm_component", "set_report_id_file", "function", "为某个 ID 设置报告输出文件。", "void。", "");
	add("uvm_component", "set_report_severity_file", "function", "为某个严重度设置报告输出文件。", "void。", "");
	add("uvm_objection", "raise", "function", "增加 objection 计数（可由组件/sequence 调用）。", "void。", "");
	add("uvm_objection", "drop", "function", "减少 objection 计数；归零时触发 all_dropped。", "void。", "");
	add("uvm_objection", "get_objection_count", "function", "返回指定对象当前持有的 objection 数。", "返回 int。", "");
	add("uvm_objection", "get_objection_total", "function", "返回该 objection 的所有持有者总数。", "返回 int。", "");
	add("uvm_objection", "wait_for", "task", "等待指定对象的 objection 数达到给定值。", "task，无返回值。", "");
	add("uvm_objection", "set_drain_time", "function", "设置 objection 归零后的 drain 等待时间。", "void。", "");
	add("uvm_objection", "get_drain_time", "function", "读取 drain 等待时间。", "返回 time。", "");
	add("uvm_objection", "clear", "function", "清空 objection 计数并复位状态。", "void。", "");
	add("uvm_objection", "all_dropped", "function", "objection 全部撤销时的回调（可重写）。", "function void；由框架调用。", "");
	add("uvm_report_server", "report_summarize", "function", "打印 UVM 报告汇总（各类消息计数）。", "void。", "");
	add("uvm_report_server", "get_severity_count", "function", "读取某严重度级别的消息计数。", "返回 int。", "");
	add("uvm_report_server", "set_severity_count", "function", "设置某严重度级别的消息计数。", "void。", "");
	add("uvm_report_server", "process_report", "function", "处理一条报告（应用动作、计数、显示）。", "void。", "");
	add("uvm_subscriber", "write", "function", "接收 analysis port 的事务；用户继承 uvm_subscriber 并重写 write。", "function void；由用户重写。", "");
	add("uvm_factory", "get", "function", "返回全局 factory 单例句柄。", "返回 uvm_factory。", "");
	add("uvm_sequencer_base", "wait_for_grant", "task", "sequence 向 sequencer 申请仲裁许可并等待。", "task，无返回值。", "");
	add("uvm_sequencer_base", "wait_for_item_done", "task", "等待 driver 完成当前 item。", "task，无返回值。", "");
	add("uvm_sequencer_base", "register_sequence", "function", "把 sequence 注册到 sequencer。", "void。", "");
	add("uvm_sequencer_base", "unregister_sequence", "function", "从 sequencer 注销 sequence。", "void。", "");
	add("uvm_sequencer_base", "get_sequence", "function", "按序号返回已注册的 sequence。", "返回 uvm_sequence_base 句柄。", "");
	add("uvm_seq_item_pull_port", "get_next_item", "task", "从 sequencer 取下一个 item（阻塞直到有 item）。", "task，输出 item 句柄。", "");
	add("uvm_seq_item_pull_port", "item_done", "function", "通知 sequencer 当前 item 已处理完（可同时返回 response）。", "function void。", "");
	add("uvm_seq_item_pull_port", "try_next_item", "task", "尝试取下一个 item，没有则立即返回（不阻塞等待 grant）。", "task，输出 item；是否取到需由调用者/端口状态判断。", "");
	add("uvm_seq_item_pull_port", "peek", "task", "查看下一个 item 但不取出。", "task，输出 item 句柄。", "");
	add("uvm_seq_item_pull_port", "put_response", "function", "把 response 返回给 sequence。", "function void。", "");
	add("uvm_reg_field", "configure", "function", "配置寄存器字段：父寄存器、位宽、LSB 位置、访问属性、复位值等。", "function void；通常在寄存器 build 中调用。", "");
	add("uvm_reg_field", "set", "function", "设置字段的镜像值/期望值。", "function void。", "");
	add("uvm_reg_field", "get", "function", "读取字段当前值。", "返回 uvm_reg_data_t。", "");
	add("uvm_reg_field", "write", "task", "通过寄存器模型向硬件写字段值，并按访问属性更新镜像。", "task，无返回值。", "");
	add("uvm_reg_field", "read", "task", "通过寄存器模型读字段值并更新镜像。", "task，输出读回值。", "");
	add("uvm_reg_field", "mirror", "task", "读取硬件值并与镜像比较。", "task；可指定 UVM_CHECK 等标志。", "");
	add("uvm_reg_field", "predict", "function", "按访问属性预测字段镜像值（不访问硬件）。", "function bit 或 void（以 UVM 版本为准）。", "");
	add("uvm_reg", "write", "task", "通过寄存器映射向硬件写值并更新镜像。", "task，无返回值。", "");
	add("uvm_reg", "read", "task", "通过寄存器映射从硬件读值并更新镜像。", "task，输出读回值。", "");
	add("uvm_reg", "mirror", "task", "读取硬件值并比较/更新镜像。", "task。", "");
	add("uvm_reg", "update", "task", "把镜像中与硬件不一致的字段写回硬件。", "task。", "");
	add("uvm_reg", "reset", "function", "把寄存器模型复位到复位值。", "void。", "");
	add("uvm_reg", "predict", "function", "按访问属性预测寄存器值（不访问硬件）。", "function void 或 bit。", "");
	add("uvm_reg", "get_name", "function", "返回寄存器名。", "返回 string。", "");
	add("uvm_reg", "get_full_name", "function", "返回寄存器带块层次的完整名。", "返回 string。", "");
	add("uvm_reg_block", "create_map", "function", "为寄存器块创建地址映射。", "返回 uvm_reg_map 句柄。", "");
	add("uvm_reg_block", "lock_model", "function", "锁定寄存器块模型（地址/字段冻结），必须在 build 结束后调用。", "void。", "");
	add("uvm_reg_block", "reset", "function", "复位块内所有寄存器的镜像值。", "void。", "");
	add("uvm_reg_block", "get_default_map", "function", "返回块的默认地址映射。", "返回 uvm_reg_map 句柄。", "");
	add("uvm_reg_map", "add_reg", "function", "把寄存器加入地址映射。", "void。", "");
	add("uvm_reg_map", "add_mem", "function", "把存储器加入地址映射。", "void。", "");
	add("uvm_reg_map", "set_sequencer", "function", "设置该映射使用的 sequencer 与适配器。", "void。", "");
	add("uvm_reg_map", "get_base_addr", "function", "返回映射基地址。", "返回 uvm_reg_addr_t。", "");
	add("uvm_reg_adapter", "reg2bus", "function", "把 UVM 寄存器事务转换为总线事务（用户实现）。", "返回 uvm_sequence_item 句柄；由用户实现。", "");
	add("uvm_reg_adapter", "bus2reg", "function", "把总线事务转换回 UVM 寄存器事务（用户实现）。", "void；由用户实现。", "");
	return table;
}

} // namespace

const QVector<DocEntry> &docs() {
	static const QVector<DocEntry> table = buildDocs();
	return table;
}

const DocEntry *findDoc(const QString &name, const QString &owner, const QString &kind) {
	if (name.isEmpty())
		return nullptr;
	if (!owner.isEmpty()) {
		// 指定了所属类时必须精确匹配，避免用户类里的同名方法（start/get/print）被套上 UVM 说明。
		for (const DocEntry &entry : docs()) {
			if (entry.name == name && entry.owner == owner
				&& (kind.isEmpty() || entry.kind == kind))
				return &entry;
		}
		return nullptr;
	}
	for (const DocEntry &entry : docs()) {
		if (entry.name == name && (kind.isEmpty() || entry.kind == kind))
			return &entry;
	}
	// 字段宏类型很多（int/object/queue/array/aa...），未逐条列出时给统一说明。
	if (name.startsWith(QLatin1String("uvm_field_"))
		&& (kind.isEmpty() || kind == QLatin1String("macro"))) {
		static const DocEntry generic{ QString(), QStringLiteral("uvm_field_*"),
			QStringLiteral("macro"),
			QStringLiteral("UVM 字段自动化注册宏（print/copy/compare/pack），具体操作由 FLAG 决定。"),
			QStringLiteral("宏，无返回值。"),
			QStringLiteral("形如 `uvm_field_int(NAME, UVM_ALL_ON) 或 UVM_COPY|UVM_COMPARE；"
				"类型变体按变量类型选择（int/object/string/enum/queue/array/sarray/aa 等）。") };
		return &generic;
	}
	return nullptr;
}

} // namespace svedit::uvm
