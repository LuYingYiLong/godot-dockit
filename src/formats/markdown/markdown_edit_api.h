#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class MarkdownEditRequest : public godot::RefCounted {
	GDCLASS(MarkdownEditRequest, godot::RefCounted)
	friend class MarkdownLabelCanvas;
	int64_t from = 0;
	int64_t to = 0;
	uint64_t revision = 0;
	uint64_t token = 0;
	godot::String text;
	godot::String source;
	godot::Dictionary before_selection;
	bool canceled = false;
	bool frozen = false;
protected:
	static void _bind_methods();
public:
	int64_t get_from() const { return from; } // 返回替换范围的起始字符偏移
	int64_t get_to() const { return to; } // 返回替换范围的结束字符偏移
	uint64_t get_revision() const { return revision; } // 返回创建请求时的源码版本
	uint64_t get_token() const { return token; } // 返回编辑请求的唯一标识
	godot::String get_text() const { return text; } // 返回规范化换行后的替换文本
	godot::String get_source() const { return source; } // 返回编辑来源标记
	godot::Dictionary get_before_selection() const { return before_selection.duplicate(true); } // 返回编辑前的有向选区副本
	bool is_canceled() const { return canceled; } // 检查请求是否已取消
	bool is_frozen() const { return frozen; } // 检查请求是否已冻结
	void set_range(int64_t p_from, int64_t p_to); // 设置半开源码替换范围
	void set_text(const godot::String& p_text); // 设置替换文本
	void cancel(); // 取消待处理编辑
};

class MarkdownEditChange : public godot::RefCounted {
	GDCLASS(MarkdownEditChange, godot::RefCounted)
	friend class MarkdownLabelCanvas;
	godot::Dictionary data;
protected:
	static void _bind_methods();
public:
	godot::Dictionary get_data() const { return data.duplicate(true); } // 返回编辑变更数据的深拷贝
};
