#pragma once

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
		};
		std::vector<Edit> history;
		size_t history_position = 0;
		uint64_t last_edit_msec = 0;
		int merge_kind = 0;
	public:
		godot::String text;
		godot::String preedit;
		godot::Vector2i preedit_selection;
		int64_t anchor = 0;
		int64_t caret = 0;
		int64_t last_change_offset = 0;
		int64_t last_change_removed_length = 0;
		godot::String last_change_inserted;
		bool last_change_valid = false;

		static godot::String normalize(const godot::String& p_text); // 将换行统一为 LF
		void reset(const godot::String& p_text); // 设置外部文本并清除历史
		void select(int64_t p_anchor, int64_t p_caret); // 按源码字符偏移设置选区
		void update_last_edit_after_selection(int64_t p_anchor, int64_t p_caret); // 更新最后一次编辑的重做选区
		void break_merge() { merge_kind = 0; } // 终止连续编辑合并
		bool replace(const godot::String& p_text, int p_kind = 0, std::optional<godot::Vector2i> p_before = {}); // 替换选区并保存撤销事务
		bool move_range(int64_t p_target); // 将当前选区移动到目标位置并记录单个事务
		bool undo(); // 撤销源码修改及选区
		bool redo(); // 重做源码修改及选区
		bool has_undo() const { return history_position > 0; } // 检查撤销记录
		bool has_redo() const { return history_position < history.size(); } // 检查重做记录
		int64_t start() const { return std::min(anchor, caret); } // 获取选区起点
		int64_t end() const { return std::max(anchor, caret); } // 获取选区终点
		godot::String selected() const { return text.substr(start(), end() - start()); } // 获取源码选区文本
		godot::String display_text() const; // 获取包含临时预编辑的排版文本
		int64_t display_caret() const; // 获取预编辑中的显示光标
		int64_t display_to_source(int64_t p_offset) const; // 将显示端点映射回正式源码
	};
}
