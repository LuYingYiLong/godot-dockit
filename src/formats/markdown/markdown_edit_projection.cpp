#include "markdown_edit_projection.h"

#include <algorithm>

using namespace godot;

namespace dockit {
namespace {

int32_t line_at(const std::vector<int64_t>& p_line_starts, int64_t p_offset) {
	const auto it = std::upper_bound(p_line_starts.begin(), p_line_starts.end(), p_offset);
	return std::clamp<int32_t>(static_cast<int32_t>(it - p_line_starts.begin()) - 1,
		0, static_cast<int32_t>(p_line_starts.size()) - 1);
}

int64_t map_source_offset(int64_t p_offset, int64_t p_removed_end, int64_t p_delta) {
	return p_offset >= p_removed_end ? p_offset + p_delta : p_offset;
}

void shift_block_offsets(MarkdownBlock& r_block, int64_t p_removed_end, int64_t p_delta, int32_t p_line_delta) {
	const auto shift = [&](int64_t& r_offset) {
		if (r_offset >= 0) r_offset = map_source_offset(r_offset, p_removed_end, p_delta);
	};
	shift(r_block.source_start);
	shift(r_block.source_end);
	shift(r_block.code_source_start);
	shift(r_block.code_source_end);
	shift(r_block.code_content_start);
	shift(r_block.code_content_end);
	shift(r_block.code_fence_open_start);
	shift(r_block.code_fence_open_end);
	shift(r_block.code_language_start);
	shift(r_block.code_language_end);
	shift(r_block.code_fence_close_start);
	shift(r_block.code_fence_close_end);
	if (r_block.line > 0) r_block.line += p_line_delta;
	if (r_block.end_line > 0) r_block.end_line += p_line_delta;
	for (MarkdownCodeLineSource& line : r_block.code_lines) {
		shift(line.source_start);
		shift(line.source_end);
		shift(line.indent_start);
		shift(line.indent_end);
		shift(line.source_indent_end);
	}
	for (int64_t& offset : r_block.code_text_source_offsets) shift(offset);
	for (auto& row : r_block.table_cell_sources) {
		for (MarkdownTableCellSource& cell : row) {
			shift(cell.start);
			shift(cell.end);
		}
	}
	for (MarkdownFootnoteDefinition& footnote : r_block.footnotes) {
		shift(footnote.source_start);
		shift(footnote.source_end);
		shift(footnote.marker_start);
		for (int64_t& offset : footnote.text_source_offsets) shift(offset);
		if (footnote.line > 0) footnote.line += p_line_delta;
		if (footnote.end_line > 0) footnote.end_line += p_line_delta;
	}
	for (MarkdownBlock& child : r_block.children) shift_block_offsets(child, p_removed_end, p_delta, p_line_delta);
	for (MarkdownListItem& item : r_block.list_items) {
		if (item.line > 0) item.line += p_line_delta;
		if (item.end_line > 0) item.end_line += p_line_delta;
		for (MarkdownBlock& child : item.children) shift_block_offsets(child, p_removed_end, p_delta, p_line_delta);
	}
}

std::vector<int64_t> make_line_starts(const String& p_source) {
	std::vector<int64_t> result{ 0 };
	for (int64_t i = 0; i < p_source.length(); ++i) {
		if (p_source[i] == '\n') result.push_back(i + 1);
	}
	return result;
}

}

std::vector<MarkdownBlock> MarkdownEditProjection::build(const std::vector<MarkdownBlock>& p_blocks,
	const String& p_source, const String& p_display_source,
	const std::vector<int64_t>& p_source_line_starts,
	const std::optional<TextCompositionSession>& p_composition, int64_t p_active_caret) {
	std::vector<MarkdownBlock> result = p_blocks;
	int64_t replaced_start = -1;
	int64_t replaced_end = -1;
	int64_t projection_start = -1;
	int64_t projection_end = -1;
	int32_t projection_first_line = -1;
	int32_t projection_last_line = -1;
	int32_t line_delta = 0;

	// IME 预编辑只替换当前源码块的显示投影，不能触发整份 Markdown 文档重新解析
	if (p_composition && p_composition->active && !p_composition->preedit.is_empty() && !p_source_line_starts.empty()) {
		const int64_t from = std::clamp<int64_t>(std::min(p_composition->replacement.anchor.offset,
			p_composition->replacement.active.offset), 0, p_source.length());
		const int64_t to = std::clamp<int64_t>(std::max(p_composition->replacement.anchor.offset,
			p_composition->replacement.active.offset), from, p_source.length());
		const int32_t first_source_line = line_at(p_source_line_starts, from);
		const int32_t last_source_line = line_at(p_source_line_starts, to);
		size_t first_block = p_blocks.size();
		size_t last_block = p_blocks.size();
		for (size_t i = 0; i < p_blocks.size(); ++i) {
			const int32_t first = std::max(0, p_blocks[i].line - 1);
			const int32_t last = std::max(first, p_blocks[i].end_line - 1);
			if (first <= last_source_line && last >= first_source_line) {
				if (first_block == p_blocks.size()) first_block = i;
				last_block = i;
			}
		}
		const std::vector<int64_t> display_line_starts = make_line_starts(p_display_source);
		const int64_t delta = p_display_source.length() - p_source.length();
		if (first_block < p_blocks.size()) {
			projection_first_line = std::max(0, p_blocks[first_block].line - 1);
			projection_last_line = std::max(projection_first_line, p_blocks[last_block].end_line - 1);
			replaced_start = p_source_line_starts[projection_first_line];
			const int32_t after_line = std::min<int32_t>(projection_last_line + 1,
				static_cast<int32_t>(p_source_line_starts.size()) - 1);
			replaced_end = projection_last_line + 1 < static_cast<int32_t>(p_source_line_starts.size())
				? p_source_line_starts[after_line] - 1 : p_source.length();
			if (replaced_end < replaced_start) replaced_end = replaced_start;
			projection_start = replaced_start;
			projection_end = replaced_end;
			const int64_t display_start = map_source_offset(projection_start, to, delta);
			const int64_t display_end = map_source_offset(projection_end, to, delta);
			const int64_t bounded_display_start = std::clamp<int64_t>(display_start, 0, p_display_source.length());
			const int64_t bounded_display_end = std::clamp<int64_t>(display_end, bounded_display_start, p_display_source.length());
			MarkdownBlock composition_block = p_blocks[first_block];
			composition_block.source_start = bounded_display_start;
			composition_block.source_end = bounded_display_end;
			composition_block.line = line_at(display_line_starts, bounded_display_start) + 1;
			composition_block.end_line = line_at(display_line_starts, bounded_display_end) + 1;
			composition_block.is_edit_composition = true;
			composition_block.is_edit_placeholder = false;
			composition_block.composition_start = from;
			composition_block.composition_end = from + p_composition->preedit.length();
			composition_block.text = p_display_source.substr(bounded_display_start, bounded_display_end - bounded_display_start);
			composition_block.code_lines.clear();
			composition_block.code_text_source_offsets.clear();
			composition_block.children.clear();
			composition_block.list_items.clear();
			composition_block.footnotes.clear();
			composition_block.rows.clear();
			composition_block.table_cell_sources.clear();
			composition_block.code_source_offsets_absolute = false;
			composition_block.is_fenced_code = false;
			composition_block.code_source_start = -1;
			composition_block.code_source_end = -1;
			composition_block.code_content_start = -1;
			composition_block.code_content_end = -1;

			std::vector<MarkdownBlock> projected;
			projected.reserve(result.size() - (last_block - first_block));
			projected.insert(projected.end(), result.begin(), result.begin() + first_block);
			projected.push_back(std::move(composition_block));
			projected.insert(projected.end(), result.begin() + last_block + 1, result.end());
			const int32_t old_line_count = projection_last_line - projection_first_line + 1;
			line_delta = (line_at(display_line_starts, bounded_display_end) - line_at(display_line_starts, bounded_display_start) + 1) - old_line_count;
			const int64_t replaced_source_end = to;
			for (size_t i = first_block + 1; i < projected.size(); ++i)
				shift_block_offsets(projected[i], replaced_source_end, delta, line_delta);
			result = std::move(projected);
		}
		else {
			// 空白源码行没有解析块时仍创建临时段，保证 IME 候选字符可见且后续块继续映射到显示源码
			projection_first_line = first_source_line;
			projection_last_line = last_source_line;
			const int32_t display_first_line = line_at(display_line_starts, from);
			const int32_t display_last_line = line_at(display_line_starts, from + p_composition->preedit.length());
			const int64_t display_start = display_line_starts[display_first_line];
			const int64_t display_end = display_last_line + 1 < static_cast<int32_t>(display_line_starts.size())
				? display_line_starts[display_last_line + 1] - 1 : p_display_source.length();
			MarkdownBlock composition_block;
			composition_block.type = MARKDOWN_BLOCK_PARAGRAPH;
			composition_block.source_start = display_start;
			composition_block.source_end = std::max(display_start, display_end);
			composition_block.line = display_first_line + 1;
			composition_block.end_line = display_last_line + 1;
			composition_block.is_edit_composition = true;
			composition_block.composition_start = from;
			composition_block.composition_end = from + p_composition->preedit.length();
			composition_block.text = p_display_source.substr(composition_block.source_start,
				composition_block.source_end - composition_block.source_start);
			const int64_t removed_source_end = to;
			const int32_t source_line_count = last_source_line - first_source_line + 1;
			const int32_t display_line_count = display_last_line - display_first_line + 1;
			line_delta = display_line_count - source_line_count;
			size_t insert_at = result.size();
			for (size_t i = 0; i < result.size(); ++i) {
				if (result[i].line > first_source_line + 1) {
					insert_at = i;
					break;
				}
			}
			result.insert(result.begin() + insert_at, std::move(composition_block));
			for (size_t i = insert_at + 1; i < result.size(); ++i)
				shift_block_offsets(result[i], removed_source_end, delta, line_delta);
		}
	}

	const std::vector<int64_t> projection_line_starts = make_line_starts(p_display_source);
	std::vector<bool> code_lines(projection_line_starts.size(), false);
	for (const MarkdownBlock& block : result) {
		if (block.type != MARKDOWN_BLOCK_CODE) continue;
		const int32_t first = std::clamp(block.line - 1, 0, static_cast<int32_t>(code_lines.size()) - 1);
		const int32_t last = std::clamp(std::max(first, block.end_line - 1), first, static_cast<int32_t>(code_lines.size()) - 1);
		for (int32_t line = first; line <= last; ++line) code_lines[line] = true;
	}
	std::vector<bool> blank_lines(projection_line_starts.size(), false);
	for (int32_t line = 0; line < static_cast<int32_t>(projection_line_starts.size()); ++line) {
		const int64_t start = projection_line_starts[line];
		const int64_t end = line + 1 < static_cast<int32_t>(projection_line_starts.size())
			? projection_line_starts[line + 1] - 1 : p_display_source.length();
		blank_lines[line] = !code_lines[line] && p_display_source.substr(start, end - start).strip_edges().is_empty();
	}
	for (int32_t line = 0; line < static_cast<int32_t>(blank_lines.size());) {
		if (!blank_lines[line]) {
			++line;
			continue;
		}
		const int32_t run_start = line;
		while (line < static_cast<int32_t>(blank_lines.size()) && blank_lines[line]) ++line;
		const int32_t run_end = line;
		const bool trailing_run = run_end == static_cast<int32_t>(blank_lines.size());
		const int64_t active_source_caret = p_composition && p_composition->active
			? std::min(p_composition->replacement.anchor.offset, p_composition->replacement.active.offset) +
				std::clamp<int64_t>(p_composition->selection.x, 0, p_composition->preedit.length())
			: p_active_caret;
		const int32_t active_line = active_source_caret >= 0 ? line_at(projection_line_starts, active_source_caret) : -1;
		const int32_t first_placeholder = trailing_run ? run_start : run_start + 1;
		int64_t insertion_offset = -1;
		for (int32_t blank_line = run_start; blank_line < run_end; ++blank_line) {
			const bool active = blank_line == active_line;
			if (active && blank_line == run_start && first_placeholder > run_start) {
				insertion_offset = active_source_caret;
				continue;
			}
			if (!active && blank_line < first_placeholder) continue;
			const bool composition_line = std::any_of(result.begin(), result.end(), [blank_line](const MarkdownBlock& block) {
				return block.is_edit_composition && blank_line >= block.line - 1 && blank_line <= block.end_line - 1;
			});
			if (composition_line) continue;
			MarkdownBlock empty;
			empty.type = MARKDOWN_BLOCK_PARAGRAPH;
			empty.line = blank_line + 1;
			empty.end_line = empty.line;
			empty.source_start = projection_line_starts[blank_line];
			if (insertion_offset >= 0 && blank_line == first_placeholder) empty.source_start = insertion_offset;
			empty.source_end = blank_line + 1 < static_cast<int32_t>(projection_line_starts.size())
				? projection_line_starts[blank_line + 1] - 1 : p_display_source.length();
			empty.is_edit_placeholder = true;
			result.push_back(std::move(empty));
		}
	}
	std::stable_sort(result.begin(), result.end(), [](const MarkdownBlock& p_left, const MarkdownBlock& p_right) {
		return p_left.line < p_right.line;
	});
	return result;
}

}
