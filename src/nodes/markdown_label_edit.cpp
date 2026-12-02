#include "markdown_label.h"
#include "markdown_label_canvas.h"
#include "formats/word_boundaries.h"
#include "formats/html/text/html_edit_controller.h"
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <algorithm>

using namespace godot;

namespace {
	struct MarkdownLineContext {
		int64_t start = 0;
		int64_t end = 0;
		String base_prefix;
		String continuation_prefix;
		String body;
		bool list_item = false;
		bool ordered_list = false;
		bool quote = false;
		bool task = false;
		int32_t list_number = 0;
		char32_t list_suffix = '.';
	};

	MarkdownLineContext line_context_at(const String& p_text, int64_t p_offset) {
		MarkdownLineContext result;
		result.start = std::clamp<int64_t>(p_offset, 0, p_text.length());
		while (result.start > 0 && p_text[result.start - 1] != '\n') --result.start;
		result.end = result.start;
		while (result.end < p_text.length() && p_text[result.end] != '\n') ++result.end;
		const String line = p_text.substr(result.start, result.end - result.start);
		int32_t pos = 0;
		while (pos < line.length() && (line[pos] == ' ' || line[pos] == '\t')) result.base_prefix += String::chr(line[pos++]);
		while (pos < line.length() && line[pos] == '>') {
			result.quote = true;
			result.base_prefix += ">";
			++pos;
			if (pos < line.length() && line[pos] == ' ') { result.base_prefix += " "; ++pos; }
			while (pos < line.length() && (line[pos] == ' ' || line[pos] == '\t')) result.base_prefix += String::chr(line[pos++]);
		}
		const int32_t marker_start = pos;
		if (pos < line.length() && (line[pos] == '-' || line[pos] == '+' || line[pos] == '*')) {
			++pos;
			if (pos < line.length() && (line[pos] == ' ' || line[pos] == '\t')) {
				while (pos < line.length() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
				result.list_item = true;
			}
		}
		else {
			const int32_t digit_start = pos;
			while (pos < line.length() && line[pos] >= '0' && line[pos] <= '9') ++pos;
			if (pos > digit_start && pos + 1 < line.length() && (line[pos] == '.' || line[pos] == ')') &&
				(line[pos + 1] == ' ' || line[pos + 1] == '\t')) {
				result.ordered_list = true;
				result.list_item = true;
				result.list_number = line.substr(digit_start, pos - digit_start).to_int();
				result.list_suffix = line[pos++];
				while (pos < line.length() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
			}
			else pos = marker_start;
		}
		if (result.list_item) {
			String marker_prefix = line.substr(marker_start, pos - marker_start);
			if (pos + 3 < line.length() && line[pos] == '[' && (line[pos + 1] == ' ' || line[pos + 1] == 'x' || line[pos + 1] == 'X') && line[pos + 2] == ']' && (line[pos + 3] == ' ' || line[pos + 3] == '\t')) {
				result.task = true;
				pos += 4;
				while (pos < line.length() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
				marker_prefix += "[ ] ";
			}
			result.continuation_prefix = result.base_prefix + marker_prefix;
		}
		else result.continuation_prefix = result.base_prefix;
		result.body = line.substr(pos);
		return result;
	}

	bool line_has_table_pipe(const String& p_line) {
		bool in_code = false;
		char32_t code_marker = 0;
		int32_t code_marker_count = 0;
		for (int32_t i = 0; i < p_line.length(); ++i) {
			if (p_line[i] == '\\' && i + 1 < p_line.length()) {
				++i;
				continue;
			}
			if (p_line[i] == '`') {
				int32_t count = 1;
				while (i + count < p_line.length() && p_line[i + count] == '`') ++count;
				if (!in_code) { in_code = true; code_marker = '`'; code_marker_count = count; }
				else if (code_marker == '`' && code_marker_count == count) in_code = false;
				i += count - 1;
				continue;
			}
			if (!in_code && p_line[i] == '|') return true;
		}
		return false;
	}

	bool is_table_separator_line(const String& p_line) {
		bool has_pipe = false;
		bool has_dash = false;
		for (int32_t i = 0; i < p_line.length(); ++i) {
			const char32_t character = p_line[i];
			if (character == '|') has_pipe = true;
			else if (character == '-') has_dash = true;
			else if (character != ':' && character != ' ' && character != '\t') return false;
		}
		return has_pipe && has_dash;
	}

	int32_t table_column_count(const String& p_line) {
		int32_t pipes = 0;
		for (int32_t i = 0; i < p_line.length(); ++i) {
			if (p_line[i] == '|' && (i == 0 || p_line[i - 1] != '\\')) ++pipes;
		}
		if (pipes == 0) return 0;
		const int32_t outer_pipes = int32_t(p_line.strip_edges().begins_with("|")) + int32_t(p_line.strip_edges().ends_with("|"));
		return std::max(1, pipes - outer_pipes + 1);
	}

	bool read_fence_opener(const String& p_line, String& r_fence) {
		int32_t indent = 0;
		while (indent < p_line.length() && (p_line[indent] == ' ' || p_line[indent] == '\t')) ++indent;
		if (indent >= p_line.length() || (p_line[indent] != '`' && p_line[indent] != '~')) return false;
		const char32_t marker = p_line[indent];
		int32_t count = 0;
		while (indent + count < p_line.length() && p_line[indent + count] == marker) ++count;
		if (count < 3) return false;
		r_fence = String::chr(marker).repeat(count);
		String suffix = p_line.substr(indent + count).strip_edges();
		if (marker == '`' && suffix.contains("`")) return false;
		return true;
	}

	String leading_code_indent_at(const String& p_text, int64_t p_offset) {
		int64_t start = std::clamp<int64_t>(p_offset, 0, p_text.length());
		while (start > 0 && p_text[start - 1] != '\n') --start;
		int64_t end = start;
		while (end < p_text.length() && (p_text[end] == ' ' || p_text[end] == '\t')) ++end;
		return p_text.substr(start, end - start);
	}

	struct MarkdownEmptyCodeBlockDeletion {
		int64_t source_start = -1;
		int64_t source_end = -1;
		int64_t caret = 0;
		String replacement;
	};

	bool prepare_empty_code_block_deletion(const std::vector<MarkdownBlock>& p_blocks, const String& p_text,
		const std::vector<int64_t>& p_line_starts, int64_t p_caret, MarkdownEmptyCodeBlockDeletion& r_deletion) {
		const MarkdownBlock* code_block = nullptr;
		for (const MarkdownBlock& block : p_blocks) {
			if (block.type == MARKDOWN_BLOCK_CODE && block.is_fenced_code && block.is_fenced_code_closed &&
				block.code_content_start >= 0 && block.text.is_empty() &&
				p_caret == block.code_content_start) {
				code_block = &block;
				break;
			}
		}
		if (code_block == nullptr || code_block->code_source_start < 0 ||
			code_block->code_source_end < code_block->code_source_start || p_line_starts.empty()) {
			return false;
		}

		const int32_t open_line = code_block->line - 1;
		const int32_t close_line = code_block->end_line - 1;
		if (open_line < 0 || close_line < open_line || close_line >= static_cast<int32_t>(p_line_starts.size())) return false;

		const auto line_end = [&](int32_t p_line) {
			int64_t end = p_line + 1 < static_cast<int32_t>(p_line_starts.size())
				? p_line_starts[p_line + 1]
				: p_text.length();
			if (end > p_line_starts[p_line] && p_text[end - 1] == '\n') --end;
			return end;
		};
		const auto line_is_blank = [&](int32_t p_line) {
			if (p_line < 0 || p_line >= static_cast<int32_t>(p_line_starts.size()) || p_line_starts[p_line] >= p_text.length()) return false;
			const int64_t start = p_line_starts[p_line];
			const int64_t end = line_end(p_line);
			return p_text.substr(start, end - start).strip_edges().is_empty();
		};

		int64_t remove_start = code_block->code_source_start;
		int64_t remove_end = code_block->code_source_end;
		if (remove_end < p_text.length() && p_text[remove_end] == '\n') ++remove_end;

		bool has_previous_content = false;
		int64_t previous_content_end = 0;
		for (int32_t line = open_line - 1; line >= 0; --line) {
			if (line_is_blank(line)) continue;
			has_previous_content = true;
			previous_content_end = line_end(line);
			break;
		}

		bool has_next_content = false;
		for (int32_t line = close_line + 1; line < static_cast<int32_t>(p_line_starts.size()); ++line) {
			if (line_is_blank(line)) continue;
			has_next_content = true;
			break;
		}

		if (!has_previous_content && !has_next_content) {
			remove_start = 0;
			remove_end = p_text.length();
		}
		else if (open_line > 0 && line_is_blank(open_line - 1)) {
			remove_start = p_line_starts[open_line - 1];
		}
		else {
			const int32_t following_line = close_line + 1;
			if (following_line + 1 < static_cast<int32_t>(p_line_starts.size()) && line_is_blank(following_line)) {
				remove_end = p_line_starts[following_line + 1];
			}
		}

		String replacement;
		if (has_previous_content && has_next_content) {
			int64_t newline_count = 0;
			for (int64_t i = remove_start - 1; i >= 0 && p_text[i] == '\n'; --i) ++newline_count;
			for (int64_t i = remove_end; i < p_text.length() && p_text[i] == '\n'; ++i) ++newline_count;
			while (newline_count < 2) {
				replacement += "\n";
				++newline_count;
			}
		}

		r_deletion.source_start = remove_start;
		r_deletion.source_end = remove_end;
		r_deletion.caret = has_previous_content ? previous_content_end : 0;
		r_deletion.replacement = replacement;
		return true;
	}

	struct MarkdownTableCaretContext {
		const MarkdownBlock* block = nullptr;
		int32_t row = -1;
		int32_t column = -1;
	};

	std::pair<int64_t, int64_t> markdown_block_source_range(const MarkdownBlock& p_block, size_t p_index,
		const std::vector<MarkdownBlock>& p_blocks, const std::vector<int64_t>& p_line_starts, int64_t p_text_length) {
		if (p_block.source_start >= 0 && p_block.source_end >= p_block.source_start)
			return { p_block.source_start, p_block.source_end };
		const auto source_line = [&](const MarkdownBlock& p_item) {
			return std::clamp<int32_t>(p_item.line - (p_item.type == MARKDOWN_BLOCK_FOOTNOTES ? 0 : 1),
				0, int32_t(p_line_starts.size()) - 1);
		};
		const int32_t first_line = source_line(p_block);
		int64_t start = p_index == 0 ? 0 : p_line_starts[first_line];
		int64_t end = p_index + 1 < p_blocks.size() ? p_line_starts[source_line(p_blocks[p_index + 1])] : p_text_length;
		if (p_block.type == MARKDOWN_BLOCK_FOOTNOTES && !p_block.footnotes.empty()) {
			start = p_block.footnotes.front().source_start;
			end = p_block.footnotes.front().source_end;
			for (const MarkdownFootnoteDefinition& definition : p_block.footnotes) {
				if (definition.source_start >= 0) start = std::min(start, definition.source_start);
				if (definition.source_end >= 0) end = std::max(end, definition.source_end);
			}
		}
		return { start, std::max(start, end) };
	}

	MarkdownTableCaretContext table_context_at(const std::vector<MarkdownBlock>& p_blocks, int64_t p_offset) {
		for (const MarkdownBlock& block : p_blocks) {
			if (block.type != MARKDOWN_BLOCK_TABLE) continue;
			for (int32_t row = 0; row < int32_t(block.table_cell_sources.size()); ++row) {
				for (int32_t column = 0; column < int32_t(block.table_cell_sources[row].size()); ++column) {
					const MarkdownTableCellSource& source = block.table_cell_sources[row][column];
					if (p_offset >= source.start && p_offset <= source.end) return { &block, row, column };
				}
			}
		}
		return {};
	}

	const MarkdownCodeLineSource* direct_fenced_code_line_at(const std::vector<MarkdownBlock>& p_blocks, int64_t p_line_start) {
		for (const MarkdownBlock& block : p_blocks) {
			if (block.type != MARKDOWN_BLOCK_CODE || !block.is_fenced_code || !block.code_source_offsets_absolute) continue;
			for (const MarkdownCodeLineSource& line : block.code_lines) {
				if (line.source_start == p_line_start) return &line;
			}
		}
		return nullptr;
	}

	const MarkdownBlock* direct_fenced_code_block_at(const std::vector<MarkdownBlock>& p_blocks, int64_t p_offset) {
		for (const MarkdownBlock& block : p_blocks) {
			if (block.type == MARKDOWN_BLOCK_CODE && block.is_fenced_code && block.code_source_offsets_absolute &&
				p_offset >= block.code_source_start && p_offset <= block.code_source_end) return &block;
		}
		return nullptr;
	}

	const MarkdownBlock* direct_fenced_code_block_for_range(const std::vector<MarkdownBlock>& p_blocks,
		int64_t p_start, int64_t p_end) {
		for (const MarkdownBlock& block : p_blocks) {
			if (block.type == MARKDOWN_BLOCK_CODE && block.is_fenced_code && block.code_source_offsets_absolute &&
				block.code_content_start >= 0 && block.code_content_end >= block.code_content_start &&
				p_start >= block.code_content_start && p_end <= block.code_content_end) return &block;
		}
		return nullptr;
	}

	int64_t direct_code_visible_start(const MarkdownBlock& p_block) {
		return p_block.code_lines.empty() ? p_block.code_content_start : p_block.code_lines.front().indent_end;
	}

	int64_t direct_code_visible_end(const MarkdownBlock& p_block) {
		return p_block.code_lines.empty() ? p_block.code_content_start : p_block.code_lines.back().source_end;
	}

	int64_t clamp_direct_code_caret(const MarkdownBlock& p_block, int64_t p_offset) {
		const int64_t visible_start = direct_code_visible_start(p_block);
		const int64_t visible_end = direct_code_visible_end(p_block);
		if (p_offset < visible_start && p_offset >= p_block.code_source_start) return visible_start;
		if (p_offset > visible_end && p_offset <= p_block.code_source_end) return visible_end;
		for (const MarkdownCodeLineSource& line : p_block.code_lines) {
			if (p_offset >= line.indent_start && p_offset < line.indent_end) return line.indent_end;
		}
		return p_offset;
	}

	std::vector<std::vector<String>> table_source_cells(const MarkdownBlock& p_block, const String& p_source) {
		std::vector<std::vector<String>> cells(p_block.rows.size());
		for (size_t row = 0; row < p_block.rows.size(); ++row) {
			cells[row].reserve(p_block.rows[row].size());
			for (size_t column = 0; column < p_block.rows[row].size(); ++column) {
				if (row < p_block.table_cell_sources.size() && column < p_block.table_cell_sources[row].size()) {
					const MarkdownTableCellSource& range = p_block.table_cell_sources[row][column];
					cells[row].push_back(p_source.substr(range.start, range.end - range.start));
				}
				else cells[row].push_back(p_block.rows[row][column]);
			}
		}
		return cells;
	}

	String serialize_markdown_table(const std::vector<std::vector<String>>& p_cells,
		const std::vector<int32_t>& p_alignments, std::vector<std::vector<int64_t>>* r_cell_starts = nullptr) {
		String result;
		if (r_cell_starts) r_cell_starts->clear();
		const int32_t columns = p_cells.empty() ? 0 : int32_t(p_cells.front().size());
		for (size_t row = 0; row < p_cells.size(); ++row) {
			if (row == 1) {
				for (int32_t column = 0; column < columns; ++column) {
					const int32_t alignment = column < int32_t(p_alignments.size()) ? p_alignments[column] : 0;
					result += alignment == 1 ? "| :---: " : alignment == 2 ? "| ---: " : "| --- ";
				}
				result += "|\n";
			}
			std::vector<int64_t> starts;
			result += "|";
			for (int32_t column = 0; column < columns; ++column) {
				result += " ";
				starts.push_back(result.length() + (column >= int32_t(p_cells[row].size()) || p_cells[row][column].is_empty() ? 1 : 0));
				if (column < int32_t(p_cells[row].size())) result += p_cells[row][column];
				result += " |";
			}
			if (r_cell_starts) r_cell_starts->push_back(std::move(starts));
			if (row + 1 < p_cells.size()) result += "\n";
		}
		if (p_cells.size() == 1) {
			result += "\n";
			for (int32_t column = 0; column < columns; ++column) {
				const int32_t alignment = column < int32_t(p_alignments.size()) ? p_alignments[column] : 0;
				result += alignment == 1 ? "| :---: " : alignment == 2 ? "| ---: " : "| --- ";
			}
			result += "|";
		}
		return result;
	}

	Window* ime_window_for(Viewport* p_viewport) {
		while (p_viewport) {
			Window* window = Object::cast_to<Window>(p_viewport);
			if (window && !window->is_embedded()) return window;
			Node* parent = p_viewport->get_parent();
			p_viewport = parent ? parent->get_viewport() : nullptr;
		}
		return nullptr;
	}
}

void MarkdownLabel::set_editable(bool p_enabled) {
	if (editable == p_enabled) return;
	ensure_controls();
	canvas->close_edit_ime();
	canvas->edit_dragging = false;
	canvas->edit_preferred_x.reset(); canvas->edit_caret_trailing_affinity = false; canvas->edit_caret_visual_line = -1;
	canvas->layout_document.end_edit_marker_latch();
	if (p_enabled) {
		canvas->flush_pending_layout(); canvas->rebuild_layout();
		const int64_t anchor = canvas->layout_document.source_caret_at_rendered(canvas->selection_anchor,
			canvas->edit_anchor_source_prefer_following);
		const int64_t caret = canvas->layout_document.source_caret_at_rendered(canvas->selection_caret,
			canvas->edit_caret_source_prefer_following);
		raw_text = dockit::MarkdownEditController::normalize(raw_text);
		if (canvas->editor.text != raw_text) canvas->editor.reset(raw_text);
		canvas->editor.select(anchor, caret);
		canvas->html_interaction.cancel(); canvas->html_interaction.blur();
	}
	editable = p_enabled;
	canvas->edit_parsed_options = UINT32_MAX;
	canvas->raw_text = raw_text;
	canvas->reset_source_line_starts();
	canvas->edit_active = p_enabled && canvas->has_focus();
	canvas->set_focus_mode(p_enabled ? Control::FOCUS_ALL : Control::FOCUS_CLICK);
	canvas->mark_layout_dirty();
	canvas->rebuild_layout();
	if (!p_enabled) {
		canvas->selection_anchor = canvas->layout_document.rendered_offset_at(canvas->editor.anchor,
			canvas->edit_anchor_source_prefer_following);
		canvas->selection_caret = canvas->layout_document.rendered_offset_at(canvas->editor.caret,
			canvas->edit_caret_source_prefer_following);
	}
	notify_property_list_changed();
}

bool MarkdownLabel::is_editable() const {
	return editable;
}

void MarkdownLabel::insert_text_at_caret(const String& p_text) {
	if (!editable) return;
	ensure_controls(); canvas->close_edit_ime();
	canvas->rebuild_layout();
	canvas->apply_edit(canvas->insert_edit_text(p_text));
}

void MarkdownLabel::delete_selection() {
	if (editable && canvas && canvas->editor.anchor != canvas->editor.caret) insert_text_at_caret(String());
}

void MarkdownLabel::undo() {
	if (editable && canvas) {
		canvas->close_edit_ime(); canvas->apply_edit(canvas->editor.undo());
	}
}

void MarkdownLabel::redo() {
	if (editable && canvas) {
		canvas->close_edit_ime(); canvas->apply_edit(canvas->editor.redo());
	}
}

bool MarkdownLabel::has_undo() const {
	return canvas && canvas->editor.has_undo();
}

bool MarkdownLabel::has_redo() const {
	return canvas && canvas->editor.has_redo();
}

void MarkdownLabel::select_source(int64_t p_anchor, int64_t p_caret) {
	ensure_controls();
	if (editable) {
		canvas->close_edit_ime(); canvas->edit_preferred_x.reset();
		canvas->edit_caret_trailing_affinity = false; canvas->edit_caret_visual_line = -1;
		canvas->edit_anchor_source_prefer_following = true;
		canvas->edit_caret_source_prefer_following = true;
		canvas->editor.select(p_anchor, p_caret);
		canvas->edit_active = true; canvas->sync_edit_selection();
	}
	else {
		canvas->rebuild_layout();
		canvas->selection_anchor = canvas->layout_document.rendered_offset_at(std::clamp<int64_t>(p_anchor, 0, raw_text.length()), true);
		canvas->selection_caret = canvas->layout_document.rendered_offset_at(std::clamp<int64_t>(p_caret, 0, raw_text.length()), true);
		canvas->refresh_source_reveal_selection(); canvas->queue_redraw();
	}
}

Vector2i MarkdownLabel::get_source_selection() const {
	if (!canvas) return {};
	if (editable) return Vector2i(canvas->editor.anchor, canvas->editor.caret);
	const_cast<MarkdownLabelCanvas*>(canvas)->rebuild_layout();
	return Vector2i(canvas->layout_document.source_caret_at_rendered(canvas->selection_anchor, true),
		canvas->layout_document.source_caret_at_rendered(canvas->selection_caret, true));
}

String MarkdownLabel::get_selected_source_text() const {
	const Vector2i range = get_source_selection();
	return raw_text.substr(std::min(range.x, range.y), std::abs(range.y - range.x));
}

Dictionary MarkdownLabel::get_edit_context() const {
	return canvas ? canvas->get_edit_context() : Dictionary();
}

Error MarkdownLabel::execute_edit_command(EditCommand p_command) {
	if (!editable) return ERR_UNCONFIGURED;
	ensure_controls();
	return canvas ? canvas->execute_edit_command(p_command) : ERR_UNCONFIGURED;
}

bool MarkdownLabel::can_execute_edit_command(EditCommand p_command) const {
	return editable && canvas && canvas->can_execute_edit_command(p_command);
}

Error MarkdownLabel::set_active_block_source_editing(bool p_enabled) {
	if (!editable) return ERR_UNCONFIGURED;
	ensure_controls();
	return canvas ? canvas->set_active_block_source_editing(p_enabled) : ERR_UNCONFIGURED;
}

Dictionary MarkdownLabelCanvas::get_edit_context() const {
	Dictionary result;
	if (!label || !label->is_editable()) return result;
	result["caret"] = editor.caret.offset;
	result["selection_start"] = editor.start();
	result["selection_end"] = editor.end();
	result["source_mode"] = active_source_edit_range.has_value();
	result["empty_body"] = false;
	result["nesting_depth"] = 0;
	const MarkdownTableCaretContext table = table_context_at(cached_blocks, editor.caret);
	if (table.block) {
		result["kind"] = "table_cell";
		result["block_type"] = int(table.block->type);
		result["row"] = table.row;
		result["column"] = table.column;
		result["block_start"] = table.block->source_start;
		result["block_end"] = table.block->source_end;
		const MarkdownTableCellSource& cell = table.block->table_cell_sources[table.row][table.column];
		result["cell_start"] = cell.start;
		result["cell_end"] = cell.end;
		result["body_start"] = cell.start;
		result["body_end"] = cell.end;
		result["empty_body"] = cell.start == cell.end;
		result["block_identity"] = String::num_int64(int(table.block->type)) + ":" + String::num_int64(table.block->source_start);
		return result;
	}
	result["kind"] = "source";
	const MarkdownLineContext line = line_context_at(editor.text, editor.caret);
	const int64_t body_start = line.end - line.body.length();
	result["body_start"] = body_start;
	result["body_end"] = line.end;
	result["empty_body"] = line.body.strip_edges().is_empty();
	result["nesting_depth"] = int64_t(line.quote ? String(line.base_prefix).count(">") : 0) + int64_t(line.list_item);
	for (size_t index = 0; index < cached_blocks.size(); ++index) {
		const MarkdownBlock& block = cached_blocks[index];
		const auto range = markdown_block_source_range(block, index, cached_blocks, source_line_starts, editor.text.length());
		if (editor.caret >= range.first && editor.caret <= range.second) {
			result["block_type"] = int(block.type);
			result["block_start"] = range.first;
			result["block_end"] = range.second;
			result["block_identity"] = String::num_int64(int(block.type)) + ":" + String::num_int64(range.first);
			break;
		}
	}
	return result;
}

bool MarkdownLabelCanvas::can_execute_edit_command(MarkdownLabel::EditCommand p_command) const {
	if (!label || !label->is_editable() || editor.anchor != editor.caret) return false;
	const MarkdownTableCaretContext table = table_context_at(cached_blocks, editor.caret);
	if (!table.block) return false;
	switch (p_command) {
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_ROW_ABOVE: return true;
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_ROW_BELOW: return true;
		case MarkdownLabel::EDIT_COMMAND_TABLE_DELETE_ROW: return table.block->rows.size() > 1;
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_COLUMN_LEFT:
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_COLUMN_RIGHT: return table.block->columns > 0;
		case MarkdownLabel::EDIT_COMMAND_TABLE_DELETE_COLUMN: return table.block->columns > 1;
		case MarkdownLabel::EDIT_COMMAND_TABLE_ALIGN_LEFT:
		case MarkdownLabel::EDIT_COMMAND_TABLE_ALIGN_CENTER:
		case MarkdownLabel::EDIT_COMMAND_TABLE_ALIGN_RIGHT: return table.column >= 0 && table.column < table.block->columns;
		default: return false;
	}
}

Error MarkdownLabelCanvas::execute_edit_command(MarkdownLabel::EditCommand p_command) {
	if (!can_execute_edit_command(p_command)) return ERR_INVALID_PARAMETER;
	const MarkdownTableCaretContext table = table_context_at(cached_blocks, editor.caret);
	std::vector<std::vector<String>> cells = table_source_cells(*table.block, editor.text);
	for (std::vector<String>& row : cells) while (int32_t(row.size()) < table.block->columns) row.push_back(String());
	std::vector<int32_t> alignments = table.block->column_alignments;
	while (int32_t(alignments.size()) < table.block->columns) alignments.push_back(0);
	int32_t target_row = table.row;
	int32_t target_column = table.column;
	switch (p_command) {
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_ROW_ABOVE:
			cells.insert(cells.begin() + table.row, std::vector<String>(table.block->columns));
			break;
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_ROW_BELOW:
			target_row = table.row + 1;
			cells.insert(cells.begin() + target_row, std::vector<String>(table.block->columns));
			break;
		case MarkdownLabel::EDIT_COMMAND_TABLE_DELETE_ROW:
			cells.erase(cells.begin() + table.row);
			target_row = std::min<int32_t>(table.row, int32_t(cells.size()) - 1);
			break;
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_COLUMN_LEFT:
		case MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_COLUMN_RIGHT: {
			const bool after = p_command == MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_COLUMN_RIGHT;
			const int32_t insert_at = table.column + int32_t(after);
			for (auto& row : cells) row.insert(row.begin() + insert_at, String());
			alignments.insert(alignments.begin() + insert_at, 0);
			target_column = insert_at;
			break;
		}
		case MarkdownLabel::EDIT_COMMAND_TABLE_DELETE_COLUMN:
			for (auto& row : cells) if (table.column < int32_t(row.size())) row.erase(row.begin() + table.column);
			alignments.erase(alignments.begin() + table.column);
			target_column = std::min<int32_t>(table.column, table.block->columns - 2);
			break;
		case MarkdownLabel::EDIT_COMMAND_TABLE_ALIGN_LEFT: alignments[table.column] = 0; break;
		case MarkdownLabel::EDIT_COMMAND_TABLE_ALIGN_CENTER: alignments[table.column] = 1; break;
		case MarkdownLabel::EDIT_COMMAND_TABLE_ALIGN_RIGHT: alignments[table.column] = 2; break;
		default: return ERR_INVALID_PARAMETER;
	}
	std::vector<std::vector<int64_t>> cell_starts;
	const String replacement = serialize_markdown_table(cells, alignments, &cell_starts);
	const int64_t block_start = table.block->source_start;
	const int64_t block_end = table.block->source_end;
	target_row = std::clamp<int32_t>(target_row, 0, int32_t(cell_starts.size()) - 1);
	target_column = std::clamp<int32_t>(target_column, 0, int32_t(cell_starts[target_row].size()) - 1);
	const int64_t target_caret = block_start + cell_starts[target_row][target_column];
	close_edit_ime();
	editor.break_merge();
	editor.select(block_start, block_end);
	const bool changed = editor.replace(replacement);
	if (!changed) return ERR_INVALID_DATA;
	editor.select(target_caret, target_caret);
	apply_edit(true);
	return OK;
}

Error MarkdownLabelCanvas::set_active_block_source_editing(bool p_enabled) {
	if (!label || !label->is_editable()) return ERR_UNCONFIGURED;
	if (!p_enabled) {
		active_source_edit_range.reset();
		active_source_edit_positions.reset();
		layout_document.set_source_editing_range(std::nullopt);
		sync_edit_selection();
		return OK;
	}
	for (size_t index = 0; index < cached_blocks.size(); ++index) {
		const MarkdownBlock& block = cached_blocks[index];
		const auto range = markdown_block_source_range(block, index, cached_blocks, source_line_starts, editor.text.length());
		const int64_t start = range.first;
		const int64_t end = range.second;
		if (editor.caret < start || editor.caret > end) continue;
		active_source_edit_range = std::make_pair(start, end);
		active_source_edit_positions = dockit::TextEditRange{
			dockit::TextEditPosition{ start, editor.get_revision(), dockit::TextPositionAffinity::BEFORE },
			dockit::TextEditPosition{ end, editor.get_revision(), dockit::TextPositionAffinity::AFTER },
		};
		layout_document.set_source_editing_range(active_source_edit_range);
		sync_edit_selection();
		return OK;
	}
	return ERR_DOES_NOT_EXIST;
}

bool MarkdownLabelCanvas::insert_edit_text(const String& p_text, int32_t p_merge_kind) {
	const MarkdownLineContext line = line_context_at(editor.text, editor.start());
	const String prefix = editor.text.substr(line.start, editor.start() - line.start) + p_text;
	const MarkdownLineContext candidate = line_context_at(prefix, prefix.length());
	const MarkdownBlock* code = direct_fenced_code_block_at(cached_blocks, editor.start());
	const bool inside_code = code && editor.start() >= code->code_content_start;
	// 围栏补全是一次源码事务，输入第三个标记时同时插入正文空行与闭合围栏
	if (!inside_code && !active_source_edit_range && !p_text.is_empty() && !p_text.contains("\n") &&
		editor.end() <= line.end && (candidate.body == "```" || candidate.body == "~~~")) {
		String content_prefix = candidate.base_prefix;
		if (candidate.list_item) content_prefix += String(" ").repeat(std::max<int64_t>(0,
			candidate.continuation_prefix.length() - candidate.base_prefix.length()));
		const String insertion = p_text + String("\n") + content_prefix + String("\n") + content_prefix + candidate.body +
			(editor.end() < line.end ? String("\n") : String());
		const int64_t body_start = editor.start() + p_text.length() + 1 + content_prefix.length();
		const Vector2i before(editor.anchor, editor.caret);
		editor.break_merge();
		const bool changed = editor.replace(insertion, 0, before);
		editor.select(body_start, body_start);
		editor.update_last_edit_after_selection(body_start, body_start);
		return changed;
	}
	return editor.replace(p_text, p_merge_kind);
}

void MarkdownLabelCanvas::apply_edit(bool p_changed, bool p_reveal_caret) {
	if (!p_changed || !label || !label->is_editable()) return;
	edit_preferred_x.reset(); edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
	edit_anchor_source_prefer_following = true;
	edit_caret_source_prefer_following = true;
	raw_text = editor.text;
	label->raw_text = editor.text;
	if (editor.last_change_valid) {
		pending_edit_parse_offset = pending_edit_parse_offset < 0
			? editor.last_change_offset
			: std::min(pending_edit_parse_offset, editor.last_change_offset);
		update_source_line_starts(editor.last_change_offset, editor.last_change_removed_length, editor.last_change_inserted);
		if (active_source_edit_range && active_source_edit_positions) {
			const std::optional<dockit::TextEditRange> mapped = editor.get_last_change_map().map_range(*active_source_edit_positions);
			if (mapped) {
				active_source_edit_positions = mapped;
				active_source_edit_range = std::make_pair(mapped->anchor.offset, mapped->active.offset);
			}
			else {
				active_source_edit_positions.reset();
				active_source_edit_range.reset();
			}
			layout_document.set_source_editing_range(active_source_edit_range);
		}
	}
	pending_stream_parse = false;
	search_match_start = search_match_end = -1;
	edit_active = true;
	mark_layout_dirty();
	sync_edit_selection(p_reveal_caret);
	// 回调可以替换整份文档，信号之后不再恢复旧的编辑状态
	label->emit_signal("text_changed");
	label->emit_signal("text_edited");
}

void MarkdownLabelCanvas::sync_edit_selection(bool p_reveal_caret) {
	layout_document.set_edit_composition(editor.has_preedit()
		? std::optional<dockit::TextCompositionSession>(editor.composition) : std::nullopt);
	const Rect2 before = !p_reveal_caret && !edit_dragging ? edit_caret_rect() : Rect2();
	const double old_scroll = label && label->get_v_scroll_bar() ? label->get_v_scroll_bar()->get_value() : 0.0;
	const std::optional<Vector2i> selection = label && label->is_editable() && edit_active
		? std::optional<Vector2i>(editor.has_preedit()
			? Vector2i(editor.display_caret(), editor.display_caret())
			: Vector2i(editor.anchor.offset, editor.caret.offset))
		: std::nullopt;
	const bool projection_changed = layout_document.update_edit_selection(selection);
	const bool needs_rebuild = layout_dirty || layout_document.get_layout().is_null() || projection_changed;
	if (needs_rebuild) {
		if (!layout_dirty) mark_layout_dirty();
		rebuild_layout();
	}
	else {
		selection_anchor = selection ? layout_document.rendered_offset_at(selection->x, edit_anchor_source_prefer_following) : 0;
		selection_caret = selection ? layout_document.rendered_offset_at(selection->y, edit_caret_source_prefer_following) : 0;
		selection_anchor = std::clamp<int64_t>(selection_anchor, 0, plain_text.length());
		selection_caret = std::clamp<int64_t>(selection_caret, 0, plain_text.length());
	}
	const auto& layout = layout_document.get_layout();
	Rect2 after;
	if (layout.is_valid()) {
		const int64_t source_caret = editor.display_caret();
		const dockit::HTMLCaretPosition position = layout_document.resolve_source_caret(source_caret,
			edit_caret_trailing_affinity, edit_caret_visual_line, edit_caret_source_prefer_following);
		edit_caret_visual_line = position.valid ? position.visual_line : -1;
		after = position.rect;
	}
	reset_edit_caret_blink();
	if (label && label->get_v_scroll_bar()) {
		VScrollBar* scroll = label->get_v_scroll_bar();
		if (p_reveal_caret && after.size.y > 0.0) {
			const float visible = label->get_size().y;
			if (after.position.y < scroll->get_value()) scroll->set_value(after.position.y);
			else if (after.get_end().y > scroll->get_value() + visible - 32) scroll->set_value(after.get_end().y - visible + 32);
		}
		else if (before.size.y > 0 && after.size.y > 0 && !edit_dragging) {
			scroll->set_value(old_scroll + after.position.y - before.position.y);
		}
	}
	update_edit_ime(&after); queue_redraw();
	if (has_focus()) set_process_internal(true);
}

Rect2 MarkdownLabelCanvas::edit_caret_rect() const {
	const auto& layout = layout_document.get_layout();
	if (layout.is_null()) return {};
	const int64_t source_caret = editor.display_caret();
	const dockit::HTMLCaretPosition caret = layout_document.resolve_source_caret(source_caret,
		edit_caret_trailing_affinity, edit_caret_visual_line, edit_caret_source_prefer_following);
	return caret.valid ? caret.rect : Rect2();
}

void MarkdownLabelCanvas::reset_edit_caret_blink() {
	edit_caret_visible = true;
	edit_caret_blink_elapsed = 0.0;
}

void MarkdownLabelCanvas::draw_edit_caret() {
	Ref<HTMLLayout> current_layout = layout_document.get_layout();
	if (edit_caret_overlay_layout.is_valid() && edit_caret_overlay_layout != current_layout) {
		edit_caret_overlay_layout->draw_overlay_rect(this, {}, {}, Color(0, 0, 0, 0));
	}
	if (current_layout.is_null()) {
		if (edit_caret_overlay_layout.is_valid()) edit_caret_overlay_layout->draw_overlay_rect(this, {}, {}, Color(0, 0, 0, 0));
		edit_caret_overlay_layout.unref();
		return;
	}
	edit_caret_overlay_layout = current_layout;
	const Rect2 rect = has_focus() && edit_active && edit_caret_visible ? edit_caret_rect() : Rect2();
	current_layout->draw_overlay_rect(this, rect, get_html_visible_rect(), theme_cache.color.text);
}

void MarkdownLabelCanvas::close_edit_ime() {
	if (edit_ime_window) {
		DisplayServer::get_singleton()->window_set_ime_active(false, *edit_ime_window);
		DisplayServer::get_singleton()->window_set_ime_position(Vector2i(), *edit_ime_window);
		edit_ime_window.reset();
	}
	edit_ime_position.reset();
	if (editor.has_preedit() || editor.composition.awaiting_commit_event) {
		editor.cancel_composition();
		mark_layout_dirty();
	}
}

void MarkdownLabelCanvas::update_edit_ime(const Rect2* p_caret) {
	auto* display = DisplayServer::get_singleton();
	if (!label || !label->is_editable() || !is_inside_tree() || !has_focus() || !is_visible_in_tree() || !display->has_feature(DisplayServer::FEATURE_IME)) {
		if (edit_ime_window) close_edit_ime();
		return;
	}
	Window* window = ime_window_for(get_viewport());
	if (!window || !window->has_focus()) { if (edit_ime_window) close_edit_ime(); return; }
	const int32_t id = window->get_window_id();
	if (edit_ime_window != id) {
		if (edit_ime_window) close_edit_ime();
		edit_ime_window = id; display->window_set_ime_active(true, id);
		edit_ime_position.reset();
	}
	const Rect2 caret = p_caret ? *p_caret : edit_caret_rect();
	const Vector2 point = (get_viewport()->get_screen_transform() * get_global_transform_with_canvas()).xform(caret.get_end());
	if (point.is_finite()) {
		const Vector2i position(point);
		if (!edit_ime_position || *edit_ime_position != position) {
			display->window_set_ime_position(position, id);
			edit_ime_position = position;
		}
	}
}

int64_t MarkdownLabelCanvas::edit_selection_source_at(const Vector2& p_position, int64_t p_anchor,
	bool* r_prefer_following) const {
	const int64_t rendered_anchor = layout_document.rendered_offset_at(p_anchor, edit_anchor_source_prefer_following);
	// 选区终点应贴着已选字符一侧，避免跨过未显示的 Markdown 分隔符
	bool prefer_following = true;
	const int64_t source = layout_document.source_at_point(p_position, rendered_anchor, &prefer_following);
	if (r_prefer_following) *r_prefer_following = prefer_following;
	return editor.display_to_source(source);
}

void MarkdownLabelCanvas::flush_edit_drag_selection(const Vector2& p_position) {
	if (!edit_dragging) return;
	bool prefer_following = true;
	const int64_t hit = edit_selection_source_at(p_position, editor.anchor, &prefer_following);
	if (editor.caret == hit && edit_caret_source_prefer_following == prefer_following) return;
	edit_caret_source_prefer_following = prefer_following;
	editor.select(editor.anchor, hit);
	sync_edit_selection(false);
}

void MarkdownLabelCanvas::edit_ime_updated() {
	if (!label || !label->is_editable() || !has_focus() || !edit_ime_window) return;
	auto* display = DisplayServer::get_singleton();
	const String next = display->ime_get_text();
	const Vector2i ime_selection = display->ime_get_selection();
	const bool was_active = editor.composition.active;
	const bool preedit_changed = editor.composition.preedit != next || (next.is_empty() && was_active);
	const bool selection_changed = !next.is_empty() && editor.composition.selection != ime_selection;
	if (!preedit_changed && !selection_changed) return;
	editor.update_composition(next, ime_selection);
	if (preedit_changed) mark_layout_dirty();
	if (edit_ime_sync_pending) return;
	edit_ime_sync_pending = true;
	callable_mp(this, &MarkdownLabelCanvas::flush_edit_ime_update).call_deferred();
}

void MarkdownLabelCanvas::flush_edit_ime_update() {
	edit_ime_sync_pending = false;
	if (!label || !label->is_editable() || !has_focus()) return;
	sync_edit_selection();
}

bool MarkdownLabelCanvas::process_edit_input(const Ref<InputEvent>& p_event) {
	rebuild_layout();
	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid()) {
		if (button->get_button_index() != MOUSE_BUTTON_LEFT)
			return false;
		if (button->is_pressed()) {
			bool prefer_following = true;
			const int64_t hit = button->is_shift_pressed()
				? edit_selection_source_at(button->get_position(), editor.anchor, &prefer_following)
				: editor.display_to_source(layout_document.source_at_point(button->get_position(), -1, &prefer_following));
			close_edit_ime();
			const bool selected = hit >= editor.start() && hit < editor.end();
			edit_drag_pending = label->is_drag_and_drop_selection_enabled() && selected && !button->is_shift_pressed() && !button->is_double_click();
			if (!edit_drag_pending) editor.select(button->is_shift_pressed() ? editor.anchor : hit, hit);
			if (!button->is_shift_pressed()) edit_anchor_source_prefer_following = prefer_following;
			edit_caret_source_prefer_following = prefer_following;
			if (button->is_double_click()) {
				if (const auto word = dockit::word_boundary_at(editor.text, hit, dockit::get_project_word_language(), 0, -1, label->get_word_selection_mode())) {
					editor.select(word->start, word->end);
					edit_anchor_source_prefer_following = true;
					edit_caret_source_prefer_following = true;
				}
			}
			edit_preferred_x.reset(); edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
			edit_active = true; edit_dragging = !edit_drag_pending;
			edit_drag_update_pending = false;
			edit_drag_position = button->get_position();
			if (edit_dragging) layout_document.begin_edit_marker_latch();
			if (!has_focus()) grab_focus();
			sync_edit_selection(false);
		}
		else {
			const bool was_edit_dragging = edit_dragging;
			// 源码展开会移动文字，松开鼠标不能对已经处理过的坐标再次命中
			if (was_edit_dragging && (edit_drag_update_pending || button->get_position() != edit_drag_position)) {
				flush_edit_drag_selection(button->get_position());
			}
			if (edit_drag_pending && !get_viewport()->gui_is_dragging()) {
				bool prefer_following = true;
				const int64_t hit = editor.display_to_source(layout_document.source_at_point(button->get_position(), -1, &prefer_following));
				edit_anchor_source_prefer_following = prefer_following;
				edit_caret_source_prefer_following = prefer_following;
				editor.select(hit, hit); sync_edit_selection(false);
			}
			edit_drag_pending = false; edit_dragging = false;
			if (was_edit_dragging) {
				edit_drag_update_pending = false;
				layout_document.end_edit_marker_latch();
				sync_edit_selection(false);
			}
		}
		accept_event(); return true;
	}
	
	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid()) {
		if (html_scrollbar_drag) return false;
		if (edit_dragging && motion->get_position() != edit_drag_position) {
			edit_drag_position = motion->get_position();
			edit_drag_update_pending = true;
		}
		set_default_cursor_shape(CURSOR_IBEAM); set_tooltip_text(String());
		accept_event(); return true;
	}

	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed())
		return false;

	const Key code = key->get_keycode();
	const bool shortcut = key->is_ctrl_pressed() || key->is_meta_pressed();
	const bool extend = key->is_shift_pressed();
	if (!active_source_edit_range && !editor.has_preedit() && editor.anchor == editor.caret) {
		if (const MarkdownBlock* code_block = direct_fenced_code_block_at(cached_blocks, editor.caret)) {
			// 尚未闭合的起始围栏仍在源码输入阶段，不能把光标强制夹到代码正文
			const MarkdownLineContext caret_line = line_context_at(editor.text, editor.caret);
			const int64_t visible_caret = !code_block->is_fenced_code_closed &&
				code_block->code_fence_open_start >= caret_line.start && code_block->code_fence_open_start <= caret_line.end
				? editor.caret.offset : clamp_direct_code_caret(*code_block, editor.caret);
			if (visible_caret != editor.caret) {
				editor.select(visible_caret, visible_caret);
				sync_edit_selection(false);
			}
		}
	}
	if ((code == KEY_TAB || code == KEY_ENTER || code == KEY_KP_ENTER) && editor.anchor == editor.caret) {
		const MarkdownTableCaretContext table = table_context_at(cached_blocks, editor.caret);
		if ((code == KEY_ENTER || code == KEY_KP_ENTER) && table.block == nullptr) {
			const MarkdownLineContext line = line_context_at(editor.text, editor.caret);
			const String current_line = editor.text.substr(line.start, line.end - line.start);
			if (editor.caret == line.end && is_table_separator_line(current_line) && line.start > 0) {
				const MarkdownLineContext previous_line = line_context_at(editor.text, line.start - 1);
				const String header_line = editor.text.substr(previous_line.start, previous_line.end - previous_line.start);
				const int32_t columns = line_has_table_pipe(header_line) ? table_column_count(header_line) : 0;
				if (columns > 0) {
					String new_row;
					for (int32_t column = 0; column < columns; ++column) new_row += "|  ";
					new_row += "|";
					const String insertion = "\n" + new_row;
					const Vector2i before(editor.anchor, editor.caret);
					editor.break_merge();
					const bool changed = editor.replace(insertion, 0, before);
					const int64_t cell_caret = line.end + 1 + 2;
					editor.select(cell_caret, cell_caret);
					editor.update_last_edit_after_selection(cell_caret, cell_caret);
					apply_edit(changed);
					accept_event(); return true;
				}
			}
		}
		if (table.block && code == KEY_TAB) {
			const int direction = extend ? -1 : 1;
			int next_row = table.row;
			int next_column = table.column + direction;
			if (next_column < 0) {
				if (table.row > 0) { next_row = table.row - 1; next_column = int(table.block->table_cell_sources[next_row].size()) - 1; }
				else { editor.select(table.block->source_start, table.block->source_start); sync_edit_selection(); accept_event(); return true; }
			}
			else if (next_column >= int(table.block->table_cell_sources[table.row].size())) {
				if (table.row + 1 < int(table.block->table_cell_sources.size())) { next_row = table.row + 1; next_column = 0; }
				else {
					if (execute_edit_command(MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_ROW_BELOW) == OK) {
						const MarkdownTableCaretContext inserted = table_context_at(cached_blocks, editor.caret);
						if (inserted.block && !inserted.block->table_cell_sources.empty() && !inserted.block->table_cell_sources.back().empty()) {
							const MarkdownTableCellSource& first = inserted.block->table_cell_sources.back().front();
							editor.select(first.start, first.start); sync_edit_selection();
						}
					}
					accept_event(); return true;
				}
			}
			if (next_row < int(table.block->table_cell_sources.size()) && next_column >= 0 &&
				next_column < int(table.block->table_cell_sources[next_row].size())) {
				const int64_t target = table.block->table_cell_sources[next_row][next_column].start;
				editor.select(target, target); edit_preferred_x.reset(); sync_edit_selection();
			}
			accept_event(); return true;
		}
		if (table.block && (code == KEY_ENTER || code == KEY_KP_ENTER)) {
			const int target_row = table.row + 1;
			if (target_row < int(table.block->table_cell_sources.size())) {
				const int target_column = std::min<int>(table.column, int(table.block->table_cell_sources[target_row].size()) - 1);
				const int64_t target = table.block->table_cell_sources[target_row][target_column].start;
				editor.select(target, target); edit_preferred_x.reset(); sync_edit_selection();
			}
			else if (execute_edit_command(MarkdownLabel::EDIT_COMMAND_TABLE_INSERT_ROW_BELOW) == OK) {
				const MarkdownTableCaretContext inserted = table_context_at(cached_blocks, editor.caret);
				if (inserted.block && !inserted.block->table_cell_sources.empty()) {
					const auto& row = inserted.block->table_cell_sources.back();
					if (table.column < int(row.size())) { editor.select(row[table.column].start, row[table.column].start); sync_edit_selection(); }
				}
			}
			accept_event(); return true;
		}
	}
	if (code == KEY_TAB) {
		if (!active_source_edit_range) {
			const int64_t selection_start = editor.start();
			const int64_t selection_end = editor.end();
			if (const MarkdownBlock* code_block = direct_fenced_code_block_for_range(cached_blocks, selection_start, selection_end)) {
				std::vector<const MarkdownCodeLineSource*> selected_lines;
				for (const MarkdownCodeLineSource& line : code_block->code_lines) {
					if (selection_start >= line.source_start && selection_start <= line.source_end) {
						selected_lines.push_back(&line);
						break;
					}
				}
				for (const MarkdownCodeLineSource& line : code_block->code_lines) {
					if (selection_end >= line.source_start && selection_end <= line.source_end) {
						if (selection_end == line.source_start && selection_end > selection_start && !selected_lines.empty()) break;
						if (selected_lines.empty() || selected_lines.back() != &line) selected_lines.push_back(&line);
						break;
					}
					if (!selected_lines.empty() && line.source_start > selection_start && line.source_start < selection_end) {
						selected_lines.push_back(&line);
					}
				}
				if (!selected_lines.empty()) {
					std::sort(selected_lines.begin(), selected_lines.end(), [](const auto* p_left, const auto* p_right) {
						return p_left->source_start < p_right->source_start;
					});
					selected_lines.erase(std::unique(selected_lines.begin(), selected_lines.end()), selected_lines.end());
					const int64_t edit_start = selected_lines.front()->source_start;
					const int64_t edit_end = selected_lines.back()->source_end;
					struct IndentChange { int64_t offset; int32_t removed; String inserted; };
					std::vector<IndentChange> changes;
					for (const MarkdownCodeLineSource* line : selected_lines) {
						const int64_t prefix = line->indent_end;
						if (!extend) {
							changes.push_back({ prefix, 0, "  " });
							continue;
						}
						int32_t remove_count = 0;
						while (remove_count < 2 && prefix + remove_count < line->source_end &&
							editor.text[prefix + remove_count] == ' ') ++remove_count;
						if (remove_count == 0 && prefix < line->source_end && editor.text[prefix] == '\t') remove_count = 1;
						if (remove_count > 0) changes.push_back({ prefix, remove_count, String() });
					}
					if (changes.empty()) { accept_event(); return true; }
					String replacement;
					int64_t source_cursor = edit_start;
					for (const IndentChange& change : changes) {
						replacement += editor.text.substr(source_cursor, change.offset - source_cursor);
						replacement += change.inserted;
						source_cursor = change.offset + change.removed;
					}
					replacement += editor.text.substr(source_cursor, edit_end - source_cursor);
					const Vector2i before(editor.anchor, editor.caret);
					const auto map_selection_offset = [&](int64_t p_offset) {
						int64_t mapped = p_offset;
						for (const IndentChange& change : changes) {
							if (p_offset < change.offset) break;
							if (change.removed > 0 && p_offset < change.offset + change.removed)
								return change.offset + mapped - p_offset + change.inserted.length();
							mapped += change.inserted.length() - change.removed;
						}
						return mapped;
					};
					editor.select(edit_start, edit_end);
					const bool changed = editor.replace(replacement, 0, before);
					const int64_t next_anchor = map_selection_offset(before.x);
					const int64_t next_caret = map_selection_offset(before.y);
					editor.select(next_anchor, next_caret);
					editor.update_last_edit_after_selection(next_anchor, next_caret);
					apply_edit(changed);
					accept_event(); return true;
			}
		}
		}
		if (editor.anchor != editor.caret) return false;
		const MarkdownLineContext line = line_context_at(editor.text, editor.caret);
		if (extend) {
			int32_t remove_count = 0;
			while (remove_count < 2 && line.start + remove_count < line.end && editor.text[line.start + remove_count] == ' ') ++remove_count;
			if (remove_count == 0 && line.start < line.end && editor.text[line.start] == '\t') remove_count = 1;
			if (remove_count == 0) return false;
			const int64_t old_caret = editor.caret;
			editor.select(line.start, line.start + remove_count);
			const bool changed = editor.replace(String());
			const int64_t target = std::max<int64_t>(line.start, old_caret - remove_count);
			editor.select(target, target);
			apply_edit(changed);
		}
		else {
			const int64_t old_caret = editor.caret;
			editor.select(line.start, line.start);
			const bool changed = editor.replace("  ");
			editor.select(old_caret + 2, old_caret + 2);
			apply_edit(changed);
		}
		accept_event(); return true;
	}
	
	if (label->is_shortcut_keys_enabled()) {
		if (key->is_action("ui_text_select_all", true)) { select_all(); accept_event(); return true; }
		if (key->is_action("ui_copy", true) || key->is_action("ui_cut", true)) {
			if (editor.anchor != editor.caret) DisplayServer::get_singleton()->clipboard_set(editor.selected());
			if (key->is_action("ui_cut", true)) apply_edit(editor.replace(String()));
			accept_event(); return true;
		}
		if (key->is_action("ui_paste", true)) { close_edit_ime(); apply_edit(editor.replace(DisplayServer::get_singleton()->clipboard_get())); accept_event(); return true; }
		if (key->is_action("ui_undo", true)) { label->undo(); accept_event(); return true; }
		if (key->is_action("ui_redo", true)) { label->redo(); accept_event(); return true; }
	}

	const char32_t unicode = key->get_unicode();
	const bool text_input = unicode >= 0x20 && unicode != 0x7f && !shortcut;
	if (editor.has_preedit() && !text_input) {
		if (code == KEY_ESCAPE) { close_edit_ime(); sync_edit_selection(); }
		return true;
	}
	if (text_input) {
		const String inserted = String::chr(unicode);
		const bool composition_commit = editor.has_preedit() || editor.composition.awaiting_commit_event;
		const bool changed = composition_commit ? editor.commit_composition_text(inserted) : insert_edit_text(inserted, 1);
		apply_edit(changed); edit_preferred_x.reset();
		accept_event(); return true;
	}
	if ((code == KEY_ENTER || code == KEY_KP_ENTER) && editor.consume_composition_confirmation()) {
		accept_event(); return true;
	}
	if (editor.composition.awaiting_commit_event) editor.cancel_composition();
	int64_t next = editor.caret;
	if (code == KEY_LEFT || code == KEY_RIGHT || code == KEY_BACKSPACE || code == KEY_DELETE) {
		const int direction = code == KEY_LEFT || code == KEY_BACKSPACE ? -1 : 1;
		// Markdown 左右导航按源码 grapheme 移动，避免隐藏源码边界映射到同一 DOM 边界后回跳
		next = dockit::HTMLEditController::adjacent_grapheme(editor.text, editor.caret, direction,
			dockit::get_project_word_language());
		if (shortcut) {
			const int64_t at = direction < 0 ? std::max<int64_t>(0, editor.caret - 1) : editor.caret;
			if (const auto word = dockit::word_boundary_at(editor.text, at, dockit::get_project_word_language(), 0, -1, label->get_word_selection_mode())) next = direction < 0 ? word->start : word->end;
		}
		if (!active_source_edit_range && editor.anchor == editor.caret) {
			if (const MarkdownBlock* code_block = direct_fenced_code_block_at(cached_blocks, next))
				next = clamp_direct_code_caret(*code_block, next);
		}
		if (code == KEY_BACKSPACE || code == KEY_DELETE) {
			if (code == KEY_BACKSPACE && !shortcut && editor.anchor == editor.caret &&
				editor.caret == editor.text.length() && editor.text.ends_with("\n")) {
				bool inside_code = false;
				for (const MarkdownBlock& block : cached_blocks) {
					if (block.type == MARKDOWN_BLOCK_CODE && block.code_source_start >= 0 &&
						editor.caret >= block.code_source_start && editor.caret <= block.code_source_end) {
						inside_code = true;
						break;
					}
				}
				if (!inside_code) {
					const int64_t newline_count = editor.text.ends_with("\n\n") ? 2 : 1;
					const Vector2i before(editor.anchor, editor.caret);
					editor.select(editor.caret - newline_count, editor.caret);
					const bool changed = editor.replace(String(), 2, before);
					apply_edit(changed);
					accept_event();
					return true;
				}
			}
			if (code == KEY_BACKSPACE && !shortcut && editor.anchor == editor.caret) {
				MarkdownEmptyCodeBlockDeletion deletion;
				if (prepare_empty_code_block_deletion(cached_blocks, editor.text, source_line_starts, editor.caret, deletion)) {
					const Vector2i before(editor.anchor, editor.caret);
					close_edit_ime();
					editor.break_merge();
					editor.select(deletion.source_start, deletion.source_end);
					const bool changed = editor.replace(deletion.replacement, 0, before);
					if (changed) {
						editor.select(deletion.caret, deletion.caret);
						editor.update_last_edit_after_selection(deletion.caret, deletion.caret);
						apply_edit(true);
					}
					edit_preferred_x.reset();
					accept_event();
					return true;
				}
			}
			if (code == KEY_BACKSPACE && !shortcut && editor.anchor == editor.caret) {
				const MarkdownLineContext line = line_context_at(editor.text, editor.caret);
				const int64_t body_start = line.end - line.body.length();
				if (line.list_item && editor.caret == body_start) {
					if (line.body.strip_edges().is_empty()) {
						editor.select(line.start, body_start);
						apply_edit(editor.replace(line.base_prefix));
						edit_preferred_x.reset(); accept_event(); return true;
					}
					if (line.start > 0) {
						const MarkdownLineContext previous = line_context_at(editor.text, line.start - 1);
						if (previous.list_item && previous.base_prefix == line.base_prefix &&
							previous.ordered_list == line.ordered_list && previous.task == line.task) {
							editor.select(line.start - 1, body_start);
							apply_edit(editor.replace(" "));
							edit_preferred_x.reset(); accept_event(); return true;
						}
					}
					editor.select(line.start, body_start);
					apply_edit(editor.replace(line.base_prefix));
					edit_preferred_x.reset(); accept_event(); return true;
				}
				if (line.quote && !line.list_item && line.body.strip_edges().is_empty()) {
					const int64_t last_quote = line.base_prefix.rfind(">");
					if (last_quote >= 0) {
						const String reduced_prefix = line.base_prefix.substr(0, last_quote);
						editor.select(line.start, line.start + line.base_prefix.length());
						apply_edit(editor.replace(reduced_prefix));
						edit_preferred_x.reset(); accept_event(); return true;
					}
				}
			}
			const Vector2i before(editor.anchor, editor.caret);
			if (editor.start() == editor.end()) {
				editor.anchor = dockit::TextEditPosition{ editor.caret.offset, editor.get_revision(), dockit::TextPositionAffinity::BEFORE };
				editor.caret = dockit::TextEditPosition{ next, editor.get_revision(), dockit::TextPositionAffinity::AFTER };
			}
			apply_edit(editor.replace(String(), code == KEY_BACKSPACE ? 2 : 3, before));
			edit_preferred_x.reset(); accept_event(); return true;
		}
		if (!extend && editor.anchor != editor.caret) {
			next = direction < 0 ? editor.start() : editor.end();
		}
		edit_caret_source_prefer_following = direction > 0;
		edit_preferred_x.reset();
		edit_caret_trailing_affinity = false;
		edit_caret_visual_line = -1;
	}
	else if (code == KEY_HOME || code == KEY_END) {
		if (shortcut) {
			next = code == KEY_HOME ? 0 : editor.text.length();
			edit_caret_source_prefer_following = true;
		}
		else {
			const Rect2 caret = edit_caret_rect();
			next = layout_document.source_at_point(Vector2(code == KEY_HOME ? 0 : get_size().x + 1, caret.get_center().y),
				-1, &edit_caret_source_prefer_following);
		}
		edit_preferred_x.reset(); edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
	}
	else if (code == KEY_UP || code == KEY_DOWN) {
		const Rect2 caret = edit_caret_rect();
		if (!edit_preferred_x) edit_preferred_x = caret.position.x;
		const auto& layout = layout_document.get_layout();
		const int direction = code == KEY_UP ? -1 : 1;
		const dockit::HTMLCaretPosition current = layout_document.resolve_source_caret(editor.display_caret(),
			edit_caret_trailing_affinity, edit_caret_visual_line, edit_caret_source_prefer_following);
		const dockit::HTMLCaretPosition external_current = layout.is_valid() && current.valid
			? layout->resolve_caret(current.boundary) : dockit::HTMLCaretPosition();
		const auto is_navigable = [&](int64_t p_rendered) {
			return layout_document.has_source_caret_at_rendered(p_rendered);
		};
		const dockit::HTMLCaretPosition moved = layout.is_valid()
			? (external_current.valid ? layout->move_caret_vertical(external_current.boundary, *edit_preferred_x, direction, is_navigable)
				: layout->move_caret_vertical(layout_document.rendered_offset_at(editor.display_caret(), edit_caret_source_prefer_following),
					edit_caret_trailing_affinity, *edit_preferred_x, direction, edit_caret_visual_line, is_navigable))
			: dockit::HTMLCaretPosition();
		if (moved.valid) {
			next = layout_document.source_caret_at_boundary(moved.boundary, direction > 0);
			if (next < 0) next = layout_document.source_caret_at_rendered(moved.text_offset, direction > 0);
			edit_caret_trailing_affinity = moved.trailing_affinity;
			edit_caret_visual_line = moved.visual_line;
			edit_caret_source_prefer_following = direction > 0;
		}
		else {
			next = layout_document.source_at_point(Vector2(*edit_preferred_x,
				code == KEY_UP ? caret.position.y - 1 : caret.get_end().y + 1), -1, &edit_caret_source_prefer_following);
			edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
		}
	}
	else if (code == KEY_ENTER || code == KEY_KP_ENTER) {
		const MarkdownLineContext line = line_context_at(editor.text, editor.caret);
		int32_t current_line = 0;
		if (!source_line_starts.empty()) {
			const auto line_it = std::upper_bound(source_line_starts.begin(), source_line_starts.end(), editor.caret);
			current_line = std::max(0, int32_t(std::distance(source_line_starts.begin(), line_it)) - 1);
		}
		if (editor.anchor == editor.caret) {
			if (!active_source_edit_range) {
				String fence;
				const MarkdownLineContext opener = line_context_at(editor.text.substr(0, editor.caret), editor.caret);
				const MarkdownBlock* current_code = direct_fenced_code_block_at(cached_blocks, editor.caret);
				const bool on_opening_line = current_code && current_code->code_fence_open_start >= line.start &&
					current_code->code_fence_open_start <= line.end;
				if ((!current_code || on_opening_line) && read_fence_opener(opener.body, fence)) {
					String content_prefix = line.base_prefix;
					if (line.list_item) content_prefix += String(" ").repeat(std::max<int64_t>(0,
						line.continuation_prefix.length() - line.base_prefix.length()));
					int64_t scan = line.end < editor.text.length() && editor.text[line.end] == '\n' ? line.end + 1 : line.end;
					bool has_closing_fence = false;
					while (scan < editor.text.length()) {
						int64_t end = scan;
						while (end < editor.text.length() && editor.text[end] != '\n') ++end;
						String candidate = editor.text.substr(scan, end - scan);
						if (candidate.begins_with(content_prefix)) candidate = candidate.substr(content_prefix.length());
						candidate = candidate.strip_edges();
						int32_t marker_count = 0;
						while (marker_count < candidate.length() && candidate[marker_count] == fence[0]) ++marker_count;
						if (marker_count >= fence.length() && candidate.substr(marker_count).strip_edges().is_empty()) {
							has_closing_fence = true;
							break;
						}
					if (end == editor.text.length()) break;
					scan = end + 1;
				}
				if (has_closing_fence) {
					const int64_t body_start = std::min<int64_t>(editor.text.length(), line.end + 1 + content_prefix.length());
					editor.select(body_start, body_start);
					sync_edit_selection();
					edit_preferred_x.reset(); accept_event(); return true;
				}
				const String insertion = "\n" + content_prefix + "\n" + content_prefix + fence +
					(editor.caret < line.end ? String("\n") : String());
				const Vector2i before(editor.anchor, editor.caret);
				editor.break_merge();
				const bool changed = editor.replace(insertion, 0, before);
				const int64_t body_start = before.y + 1 + content_prefix.length();
				editor.select(body_start, body_start);
				editor.update_last_edit_after_selection(body_start, body_start);
				apply_edit(changed);
				edit_preferred_x.reset(); accept_event(); return true;
			}
			}
			if (!active_source_edit_range) {
				if (const MarkdownBlock* code_block = direct_fenced_code_block_at(cached_blocks, editor.caret)) {
					if (editor.caret >= code_block->code_content_start && editor.caret <= code_block->code_content_end) {
						if (code_block->code_content_start == code_block->code_content_end && code_block->is_fenced_code_closed &&
							editor.caret == code_block->code_content_start) {
							const int64_t body_start = code_block->code_content_start;
							const Vector2i before(editor.anchor, editor.caret);
							editor.break_merge();
							// 零正文源码仍显示一条空行，Enter 要增加第二条可编辑行
							const bool changed = editor.replace("\n\n", 0, before);
							editor.select(body_start + 1, body_start + 1);
							editor.update_last_edit_after_selection(body_start + 1, body_start + 1);
							apply_edit(changed);
							edit_preferred_x.reset(); accept_event(); return true;
						}
						const MarkdownLineContext code_line = line_context_at(editor.text, editor.caret);
						if (direct_fenced_code_line_at(cached_blocks, code_line.start)) {
							apply_edit(editor.replace("\n" + leading_code_indent_at(editor.text, editor.caret)));
							edit_preferred_x.reset(); accept_event(); return true;
						}
					}
				}
			}
			bool in_footnote = false;
			for (const MarkdownBlock& block : cached_blocks) {
				if (block.type != MARKDOWN_BLOCK_FOOTNOTES) continue;
				for (const MarkdownFootnoteDefinition& definition : block.footnotes) {
					if (editor.caret >= definition.source_start && editor.caret <= definition.source_end) { in_footnote = true; break; }
				}
				if (in_footnote) break;
			}
			if (in_footnote) {
				apply_edit(editor.replace("\n    "));
				edit_preferred_x.reset(); accept_event(); return true;
			}
			if ((line.list_item || line.quote) && line.body.strip_edges().is_empty()) {
				String replacement = line.base_prefix;
				if (line.quote && !line.list_item) {
					const int64_t last_quote = replacement.rfind(">");
					if (last_quote >= 0) replacement = replacement.substr(0, last_quote);
				}
				editor.select(line.start, line.end);
				apply_edit(editor.replace(replacement));
				edit_preferred_x.reset(); accept_event(); return true;
			}
			if (line.list_item || line.quote) {
				String continuation = line.continuation_prefix;
				if (line.ordered_list) {
					continuation = line.base_prefix + String::num_int64(line.list_number + 1) + String::chr(line.list_suffix) + " ";
					if (line.task) continuation += "[ ] ";
				}
				apply_edit(editor.replace("\n" + continuation));
				edit_preferred_x.reset(); accept_event(); return true;
			}
			bool inside_code = false;
			for (const MarkdownBlock& block : cached_blocks) {
				if (block.type != MARKDOWN_BLOCK_CODE) continue;
				const int32_t line_one_based = current_line + 1;
				if (line_one_based > block.line && (block.end_line == 0 || line_one_based < block.end_line)) { inside_code = true; break; }
			}
			if (inside_code) {
				apply_edit(editor.replace("\n" + line.base_prefix));
				edit_preferred_x.reset(); accept_event(); return true;
			}
		}
		if (active_source_edit_range) {
			apply_edit(editor.replace("\n"));
			edit_preferred_x.reset(); accept_event(); return true;
		}
		if (extend) {
			apply_edit(editor.replace("  \n"));
			edit_preferred_x.reset(); accept_event(); return true;
		}
		const String source_line = editor.text.substr(line.start, line.end - line.start);
		if (line_has_table_pipe(source_line)) {
			apply_edit(editor.replace("\n")); edit_preferred_x.reset(); accept_event(); return true;
		}
		const int32_t source_line_index = current_line;
		const MarkdownBlock* heading = nullptr;
		for (const MarkdownBlock& block : cached_blocks) {
			if (block.type == MARKDOWN_BLOCK_HEADING && block.line - 1 == source_line_index) {
				heading = &block;
				break;
			}
		}
		const String insertion = heading != nullptr && editor.caret >= line.end ? "\n" : "\n\n";
		apply_edit(editor.replace(insertion)); edit_preferred_x.reset(); accept_event(); return true;
	}
	else
		return false;
	if (!extend) edit_anchor_source_prefer_following = edit_caret_source_prefer_following;
	editor.select(extend ? editor.anchor : next, next); edit_active = true; sync_edit_selection();
	accept_event(); return true;
}

bool MarkdownLabelCanvas::_can_drop_data(const Vector2& p_position, const Variant& p_data) const {
	return label && label->is_editable() && label->is_drag_and_drop_selection_enabled() && p_data.get_type() == Variant::STRING;
}

void MarkdownLabelCanvas::_drop_data(const Vector2& p_position, const Variant& p_data) {
	if (!_can_drop_data(p_position, p_data)) return;
	rebuild_layout();
	const int64_t target = layout_document.source_at_point(p_position);
	const bool moving = get_viewport()->gui_get_drag_data() == p_data && edit_drag_pending;
	if (moving) apply_edit(editor.move_range(target));
	else { editor.select(target, target); apply_edit(editor.replace(String(p_data))); }
	edit_drag_pending = false; edit_dragging = false; edit_drag_update_pending = false;
	grab_focus();
}
