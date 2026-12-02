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

}

std::vector<MarkdownBlock> MarkdownEditProjection::build(const std::vector<MarkdownBlock>& p_blocks,
	const String& p_source, const std::vector<int64_t>& p_line_starts,
	const MarkdownParseOptions& p_options, int64_t p_active_caret) {
	std::vector<MarkdownBlock> result;
	const int32_t active_source_line = p_active_caret >= 0 && !p_line_starts.empty()
		? line_at(p_line_starts, p_active_caret) : -1;
	for (const MarkdownBlock& source_block : p_blocks) {
		const bool pending_fence = source_block.type == MARKDOWN_BLOCK_CODE && source_block.is_fenced_code &&
			!source_block.is_fenced_code_closed && source_block.line - 1 == active_source_line;
		if (!pending_fence) {
			result.push_back(source_block);
			continue;
		}
		const int32_t opener_line = active_source_line;
		const int64_t opener_start = p_line_starts[opener_line];
		int64_t opener_end = opener_line + 1 < static_cast<int32_t>(p_line_starts.size())
			? p_line_starts[opener_line + 1] - 1 : p_source.length();
		if (opener_end > opener_start && p_source[opener_end - 1] == '\r') --opener_end;
		MarkdownBlock opener;
		opener.type = MARKDOWN_BLOCK_PARAGRAPH;
		opener.line = opener_line + 1;
		opener.end_line = opener.line;
		opener.source_start = opener_start;
		opener.source_end = opener_end;
		opener.text = p_source.substr(opener_start, opener_end - opener_start);
		opener.text_source_offsets.reserve(opener.text.length());
		for (int64_t offset = 0; offset < opener.text.length(); ++offset)
			opener.text_source_offsets.push_back(opener_start + offset);
		result.push_back(std::move(opener));

		const int64_t tail_start = opener_line + 1 < static_cast<int32_t>(p_line_starts.size())
			? p_line_starts[opener_line + 1] : p_source.length();
		if (tail_start < p_source.length()) {
			const String tail_source = p_source.substr(tail_start);
			std::vector<int64_t> tail_offsets;
			tail_offsets.reserve(tail_source.length());
			for (int64_t offset = 0; offset < tail_source.length(); ++offset) tail_offsets.push_back(tail_start + offset);
			std::vector<MarkdownBlock> tail_blocks = parse_markdown_blocks_with_sources(tail_source, p_options, tail_offsets);
			for (MarkdownBlock& tail_block : tail_blocks) {
				tail_block.line += opener_line + 1;
				if (tail_block.end_line > 0) tail_block.end_line += opener_line + 1;
				for (MarkdownListItem& item : tail_block.list_items) {
					item.line += opener_line + 1;
					item.end_line += opener_line + 1;
				}
				result.push_back(std::move(tail_block));
			}
		}
	}
	if (p_active_caret >= 0 && !p_line_starts.empty()) {
		const int32_t active_line = line_at(p_line_starts, p_active_caret);
		const int64_t line_start = p_line_starts[active_line];
		const int64_t line_end = active_line + 1 < int32_t(p_line_starts.size())
			? p_line_starts[active_line + 1] - 1 : p_source.length();
		const String line_text = p_source.substr(line_start, std::max<int64_t>(0, line_end - line_start));
		for (MarkdownBlock& block : result) {
			if (block.line - 1 != active_line) continue;
			bool incomplete_heading = block.type == MARKDOWN_BLOCK_HEADING && block.text.is_empty();
			int64_t marker_length = 0;
			if (incomplete_heading) {
				while (marker_length < line_text.length() && line_text[marker_length] == '#') ++marker_length;
				incomplete_heading = marker_length >= 1 && marker_length <= 6 && marker_length == line_text.length();
			}
			const bool incomplete_quote = block.type == MARKDOWN_BLOCK_BLOCKQUOTE && line_text == ">";
			if (!incomplete_heading && !incomplete_quote) continue;
			block.type = MARKDOWN_BLOCK_PARAGRAPH;
			block.text = line_text;
			block.source_start = line_start;
			block.source_end = line_end;
			block.level = 0;
			block.anchor = String();
			block.children.clear();
			block.blockquote_lines.clear();
			block.text_source_offsets.resize(line_text.length());
			for (int64_t i = 0; i < line_text.length(); ++i) block.text_source_offsets[i] = line_start + i;
			break;
		}
	}

	const std::vector<int64_t>& projection_line_starts = p_line_starts;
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
			? projection_line_starts[line + 1] - 1 : p_source.length();
		blank_lines[line] = !code_lines[line] && p_source.substr(start, end - start).strip_edges().is_empty();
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
		const int64_t active_source_caret = p_active_caret;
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
			MarkdownBlock empty;
			empty.type = MARKDOWN_BLOCK_PARAGRAPH;
			empty.line = blank_line + 1;
			empty.end_line = empty.line;
			empty.source_start = projection_line_starts[blank_line];
			if (insertion_offset >= 0 && blank_line == first_placeholder) empty.source_start = insertion_offset;
			empty.source_end = blank_line + 1 < static_cast<int32_t>(projection_line_starts.size())
				? projection_line_starts[blank_line + 1] - 1 : p_source.length();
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
