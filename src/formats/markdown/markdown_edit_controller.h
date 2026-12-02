#pragma once

#include "markdown_edit_types.h"

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2i.hpp>
#include <vector>
#include <optional>
#include <algorithm>

namespace dockit {
	// 源码为唯一内容来源，布局和 DOM 均不参与撤销记录
	class MarkdownEditController {
		struct Edit {
			int64_t offset;
			godot::String removed;
			godot::String inserted;
			godot::Vector2i before;
			godot::Vector2i after;
			int64_t transaction_offset = 0;
			godot::String transaction_removed;
			godot::String transaction_inserted;
		};
		std::vector<Edit> history;
		size_t history_position = 0;
		uint64_t last_edit_msec = 0;
		uint64_t revision = 0;
		TextChangeMap last_change_map;
		int merge_kind = 0;
		int action_depth = 0;
		size_t action_history_start = 0;
		godot::String action_text_before;
		godot::Vector2i action_selection_before;
	public:
		godot::String text;
		TextCompositionSession composition;
		TextEditPosition anchor;
		TextEditPosition caret;
		int64_t last_change_offset = 0;
		int64_t last_change_removed_length = 0;
		godot::String last_change_inserted;
		bool last_change_valid = false;

		static godot::String normalize(const godot::String& p_text); // 将换行统一为 LF
		void reset(const godot::String& p_text); // 设置外部文本并清除历史
		void select(int64_t p_anchor, int64_t p_caret); // 按源码字符偏移设置选区
		void update_composition(const godot::String& p_preedit, const godot::Vector2i& p_selection); // 更新由操作系统驱动的输入法预编辑文本
		void cancel_composition(); // 取消当前预编辑会话并清除待提交状态
		bool consume_composition_confirmation(); // 消费输入法结束时重复发出的确认键
		bool commit_composition_text(const godot::String& p_text); // 将操作系统提交的字符作为单个源码事务写入
		bool has_preedit() const { return composition.active && !composition.preedit.is_empty(); } // 检查是否正在显示输入法预编辑文本
		void update_last_edit_after_selection(int64_t p_anchor, int64_t p_caret); // 更新最后一次编辑的重做选区
		void break_merge() { merge_kind = 0; } // 终止连续编辑合并
		void begin_action(); // 开始可合并为单条撤销记录的编辑操作
		void end_action(); // 结束编辑操作并合并撤销记录
		bool replace(const godot::String& p_text, int p_kind = 0, std::optional<godot::Vector2i> p_before = {}); // 替换选区并保存撤销事务
		bool move_range(int64_t p_target); // 将当前选区移动到目标位置并记录单个事务
		bool undo(); // 撤销源码修改及选区
		bool redo(); // 重做源码修改及选区
		bool has_undo() const { return history_position > 0; } // 检查撤销记录
		bool has_redo() const { return history_position < history.size(); } // 检查重做记录
		int64_t start() const { return std::min(anchor.offset, caret.offset); } // 获取选区起点
		int64_t end() const { return std::max(anchor.offset, caret.offset); } // 获取选区终点
		godot::String selected() const { return text.substr(start(), end() - start()); } // 获取源码选区文本
		TextEditRange selection() const { return { anchor, caret }; } // 获取带源码版本的选区端点
		uint64_t get_revision() const { return revision; } // 获取当前源码版本
		const TextChangeMap& get_last_change_map() const { return last_change_map; } // 获取最近一次源码变更映射
		godot::String display_text() const; // 获取包含临时预编辑的排版文本
		int64_t display_caret() const; // 获取预编辑中的显示光标
		int64_t display_to_source(int64_t p_offset) const; // 将显示端点映射回正式源码
	};
}
