#include "markdown_structure_edit.h"

#include <algorithm>
#include <utility>

namespace dockit {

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
		if (!result.list_item) pos = marker_start;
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


namespace {
	int64_t line_start_at(const String& p_text, int32_t p_line) {
		int64_t offset = 0;
		for (int32_t line = 1; line < p_line && offset < p_text.length(); ++line) {
			const int64_t newline = p_text.find("\n", offset);
			offset = newline < 0 ? p_text.length() : newline + 1;
		}
		return offset;
	}

	bool setext_underline(const String& p_text) {
		const String line = p_text.strip_edges();
		if (line.is_empty() || (line[0] != '=' && line[0] != '-')) return false;
		for (int64_t i = 1; i < line.length(); ++i) if (line[i] != line[0]) return false;
		return true;
	}

	const MarkdownBlock* block_at(const std::vector<MarkdownBlock>& p_blocks, const String& p_text, int64_t p_offset) {
		for (const MarkdownBlock& block : p_blocks) {
			const int64_t start = block.source_start >= 0 ? block.source_start : line_start_at(p_text, block.line);
			int64_t end = block.source_end;
			if (end < start) end = line_context_at(p_text, line_start_at(p_text, std::max(block.line, block.end_line))).end;
			if (block.type == MARKDOWN_BLOCK_CODE && block.code_source_start >= 0) {
				if (p_offset >= block.code_source_start && p_offset <= block.code_source_end) return &block;
			}
			if (p_offset < start || p_offset > end) continue;
			if (const MarkdownBlock* child = block_at(block.children, p_text, p_offset)) return child;
			for (const MarkdownListItem& item : block.list_items) {
				if (const MarkdownBlock* child = block_at(item.children, p_text, p_offset)) return child;
			}
			return &block;
		}
		return nullptr;
	}

	// 使用解析器记录的成对标记拆分格式，转义字符和代码跨度不参与手工扫描
	std::pair<String, String> split_inline_markers(const String& p_body, int64_t p_offset, const MarkdownParseOptions& p_options) {
		const MarkdownInlineSpanParseResult parsed = parse_inline_spans(p_body, p_options);
		std::vector<MarkdownInlineSourceMarker> opens;
		std::vector<MarkdownInlineSourceMarker> closes;
		for (const MarkdownInlineSpan& span : parsed.spans) {
			for (const MarkdownInlineSourceMarker& marker : span.source_open_markers) {
				if (p_offset > marker.content_start && p_offset < marker.content_end) opens.push_back(marker);
			}
			for (const MarkdownInlineSourceMarker& marker : span.source_close_markers) {
				if (p_offset > marker.content_start && p_offset < marker.content_end) closes.push_back(marker);
			}
		}
		std::sort(opens.begin(), opens.end(), [](const auto& a, const auto& b) { return a.source_start < b.source_start; });
		std::sort(closes.begin(), closes.end(), [](const auto& a, const auto& b) { return a.source_start < b.source_start; });
		String left;
		String right;
		for (const auto& marker : closes) left += marker.text;
		for (const auto& marker : opens) right += marker.text;
		return { left, right };
	}

	MarkdownParagraphEdit prepare_collapsed(const String& p_text, int64_t p_caret,
		const std::vector<MarkdownBlock>& p_blocks, bool p_soft_break, bool p_source_mode, const MarkdownParseOptions& p_options) {
		MarkdownParagraphEdit edit{ p_caret, p_caret, "\n", p_caret + 1 };
		if (p_source_mode) return edit;
		const MarkdownLineContext line = line_context_at(p_text, p_caret);
		const auto insert = [&](const String& p_insertion) {
			return MarkdownParagraphEdit{ p_caret, p_caret, p_insertion, p_caret + p_insertion.length() };
		};
		const MarkdownBlock* block = block_at(p_blocks, p_text, p_caret);
		// 代码正文中的 Enter 始终是代码换行，包括 Shift+Enter 和空正文
		if (block && block->type == MARKDOWN_BLOCK_CODE) {
			if (block->is_fenced_code && p_caret >= block->code_content_start && p_caret <= block->code_content_end) {
				if (block->code_content_start == block->code_content_end && block->is_fenced_code_closed)
					return { p_caret, p_caret, "\n\n", p_caret + 1 };
				return insert(String("\n") + leading_code_indent_at(p_text, p_caret));
			}
			if (!block->is_fenced_code) return insert(String("\n") + leading_code_indent_at(p_text, p_caret));
		}
		// 尚在输入语言标记的围栏在 Enter 时补全，已有闭合围栏只进入正文
		String fence;
		const MarkdownLineContext opener = line_context_at(p_text.substr(0, p_caret), p_caret);
		if (read_fence_opener(opener.body, fence)) {
			if (block && block->type == MARKDOWN_BLOCK_CODE && block->is_fenced_code_closed &&
				block->code_fence_open_start >= line.start && block->code_fence_open_start <= line.end)
				return { p_caret, p_caret, String(), block->code_content_start };
			String prefix = line.base_prefix;
			if (line.list_item) prefix += String(" ").repeat(std::max<int64_t>(0, line.continuation_prefix.length() - prefix.length()));
			const String insertion = String("\n") + prefix + String("\n") + prefix + fence + (p_caret < line.end ? String("\n") : String());
			return { p_caret, p_caret, insertion, p_caret + 1 + prefix.length() };
		}
		// ATX 标题不能表达内部软换行，使用相同的结构拆分以免遗留空标题标记
		if (p_soft_break && !(block && block->type == MARKDOWN_BLOCK_HEADING)) {
			// 表格单元格不能写入裸换行，HTML 换行仍属于同一单元格
			if (block && block->type == MARKDOWN_BLOCK_TABLE) return insert("<br />");
			String prefix = line.base_prefix;
			if (line.list_item) prefix += String(" ").repeat(std::max<int64_t>(0, line.continuation_prefix.length() - prefix.length()));
			return insert(String("  \n") + prefix);
		}
		for (const MarkdownBlock& candidate : p_blocks) {
			for (const MarkdownFootnoteDefinition& note : candidate.footnotes) {
				const bool empty_continuation = p_caret > note.source_end && line.start >= note.source_end &&
					line.base_prefix.length() >= 4 && line.body.strip_edges().is_empty() &&
					p_text.substr(note.source_end, line.start - note.source_end).strip_edges().is_empty();
				if (p_caret < note.source_start || (p_caret > note.source_end && !empty_continuation)) continue;
				if (line.body.strip_edges().is_empty() && line.base_prefix.length() >= 4)
					return { line.start, line.end, "\n", line.start + 1 };
				return insert("\n    ");
			}
		}
		// 可见正文的首尾插入点要越过隐藏的成对标记，不能把开闭标记拆成孤片
		const auto boundaries = parse_inline_spans(line.body, p_options);
		const int64_t inline_start = line.end - line.body.length();
		bool mapped_boundary = true;
		while (mapped_boundary) {
			mapped_boundary = false;
			for (const MarkdownInlineSpan& span : boundaries.spans) {
				for (const auto& marker : span.source_open_markers) {
					if (p_caret == inline_start + marker.content_start && marker.source_start < marker.content_start) {
						p_caret = inline_start + marker.source_start;
						mapped_boundary = true;
					}
				}
				for (const auto& marker : span.source_close_markers) {
					if (p_caret == inline_start + marker.content_end && marker.source_start + marker.text.length() > marker.content_end) {
						p_caret = inline_start + marker.source_start + marker.text.length();
						mapped_boundary = true;
					}
				}
			}
		}
		edit = { p_caret, p_caret, "\n", p_caret + 1 };
		if (line.list_item || line.quote) {
			const int64_t body_start = line.end - line.body.length();
			if (line.body.strip_edges().is_empty()) {
				String prefix = line.base_prefix;
				if (line.list_item && !line.quote && !prefix.is_empty()) {
					// 嵌套空项一次退一级，保留当前标记而不留下无法落光标的缩进孤行
					const int64_t remove = prefix.ends_with("\t") ? 1 : std::min<int64_t>(2, prefix.length());
					prefix = prefix.substr(0, prefix.length() - remove) + line.continuation_prefix.substr(line.base_prefix.length());
				}
				else if (line.quote && !line.list_item) {
					const int64_t last = prefix.rfind(">");
					if (last >= 0) prefix = prefix.substr(0, last);
				}
				return { line.start, line.end, prefix, line.start + prefix.length() };
			}
			if (p_caret <= body_start) {
				// 在正文开头创建前置空项，原项及其子列表留在后方
				String prefix = p_text.substr(line.start, body_start - line.start);
				if (line.task) prefix = line.continuation_prefix;
				return { line.start, line.start, prefix + String("\n"), line.start + prefix.length() };
			}
			String continuation = line.continuation_prefix;
			if (line.ordered_list) {
				continuation = line.base_prefix + String::num_int64(int64_t(line.list_number) + 1) + String::chr(line.list_suffix) + String(" ");
				if (line.task) continuation += "[ ] ";
			}
			const auto markers = split_inline_markers(line.body, p_caret - body_start, p_options);
			return { p_caret, p_caret, markers.first + String("\n") + continuation + markers.second,
				p_caret + markers.first.length() + 1 + continuation.length() + markers.second.length() };
		}
		if (block && block->type == MARKDOWN_BLOCK_HEADING) {
			const MarkdownLineContext following = line_context_at(p_text, std::min<int64_t>(p_text.length(), line.end + 1));
			const bool setext = line.end < p_text.length() && setext_underline(p_text.substr(following.start, following.end - following.start));
			int64_t body_start = line.start;
			int64_t body_end = line.end;
			if (!block->text_source_offsets.empty()) {
				body_start = block->text_source_offsets.front();
				body_end = block->text_source_offsets.back() + 1;
			}
			else {
				while (body_start < line.end && (p_text[body_start] == ' ' || p_text[body_start] == '#')) ++body_start;
				if (!block->text.is_empty()) {
					const int64_t at = p_text.find(block->text, body_start);
					if (at >= body_start && at + block->text.length() <= line.end) {
						body_start = at;
						body_end = at + block->text.length();
					}
				}
			}
			const int64_t heading_end = setext ? following.end : line.end;
			if (block->text.is_empty()) return { line.start, heading_end, String(), line.start };
			if (p_caret <= body_start) return { line.start, line.start, "\n\n", line.start };
			if (p_caret >= body_end) {
				const bool has_separator = heading_end + 1 < p_text.length() &&
					p_text[heading_end] == '\n' && p_text[heading_end + 1] == '\n';
				const String insertion = heading_end == p_text.length() || has_separator ? "\n" : "\n\n";
				return { heading_end, heading_end, insertion, heading_end + 1 };
			}
			const String body = p_text.substr(body_start, body_end - body_start);
			const auto markers = split_inline_markers(body, p_caret - body_start, p_options);
			if (setext) {
				const String left = p_text.substr(body_start, p_caret - body_start) + markers.first;
				const String right = markers.second + p_text.substr(p_caret, body_end - p_caret);
				const String prefix = String("#").repeat(block->level) + String(" ");
				return { line.start, heading_end, prefix + left + String("\n\n") + right,
					line.start + prefix.length() + left.length() + 2 + markers.second.length() };
			}
			// ATX 的可选结尾标记仍属于前半段标题，不流入新段落
			const String closing = p_text.substr(body_end, line.end - body_end);
			const String right = markers.second + p_text.substr(p_caret, body_end - p_caret);
			return { p_caret, line.end, markers.first + closing + String("\n\n") + right,
				p_caret + markers.first.length() + closing.length() + 2 + markers.second.length() };
		}
		if (block && (block->type == MARKDOWN_BLOCK_IMAGE || block->type == MARKDOWN_BLOCK_THEMATIC_BREAK)) {
			const bool before = p_caret <= line.start;
			const int64_t at = before ? line.start : line.end;
			return { at, at, "\n\n", before ? at : at + 2 };
		}
		const auto inline_content = parse_inline_spans(line.body, p_options);
		if (inline_content.spans.size() == 1 && !inline_content.spans.front().image_uri.is_empty()) {
			const bool before = p_caret <= line.start;
			const int64_t at = before ? line.start : line.end;
			return { at, at, "\n\n", before ? at : at + 2 };
		}
		// 表格草稿只插入单个源码换行，避免表头与分隔行被空段落拆开
		if (line_has_table_pipe(p_text.substr(line.start, line.end - line.start))) return edit;
		const auto markers = split_inline_markers(line.body, p_caret - (line.end - line.body.length()), p_options);
		return insert(markers.first + String("\n\n") + markers.second);
	}
}

MarkdownParagraphEdit prepare_markdown_paragraph_edit(const String& p_text, int64_t p_anchor,
	int64_t p_caret, const std::vector<MarkdownBlock>& p_blocks, bool p_soft_break, bool p_source_mode, const MarkdownParseOptions& p_options) {
	const int64_t from = std::clamp<int64_t>(std::min(p_anchor, p_caret), 0, p_text.length());
	const int64_t to = std::clamp<int64_t>(std::max(p_anchor, p_caret), from, p_text.length());
	if (from == to) return prepare_collapsed(p_text, from, p_blocks, p_soft_break, p_source_mode, p_options);
	// 跨块选区删除后重新识别结构，只对有选区的命令建立临时源码快照
	const String collapsed = p_text.substr(0, from) + p_text.substr(to);
	const auto blocks = parse_markdown_blocks(collapsed, nullptr, INT_MAX, p_options);
	const MarkdownParagraphEdit inner = prepare_collapsed(collapsed, from, blocks, p_soft_break, p_source_mode, p_options);
	const String result = collapsed.substr(0, inner.from) + inner.text + collapsed.substr(inner.to);
	int64_t prefix = 0;
	while (prefix < p_text.length() && prefix < result.length() && p_text[prefix] == result[prefix]) ++prefix;
	int64_t suffix = 0;
	while (suffix < p_text.length() - prefix && suffix < result.length() - prefix &&
		p_text[p_text.length() - suffix - 1] == result[result.length() - suffix - 1]) ++suffix;
	return { prefix, p_text.length() - suffix, result.substr(prefix, result.length() - prefix - suffix), inner.caret };
}

}
