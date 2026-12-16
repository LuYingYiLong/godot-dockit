#include "markdown_layout_document.h"

#include "markdown_html.h"
#include "formats/html/markup/html_markup.h"
#include "formats/html/layout/html_layout_statistics.h"
#include "nodes/markdown_label.h"
#include "utils/style_box_css_helper.h"
#include "formats/html/elements/html_element.h"
#include "formats/html/dom/html_document_fragment.h"
#include "formats/html/dom/html_dom_reconciler.h"
#include "markdown_formula_texture.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <algorithm>
#include <deque>
#include <functional>
#include <unordered_set>
#include <cmath>
#include <iterator>
#include <limits>
#include <unordered_map>

using namespace godot;

namespace dockit {
namespace {
	String escape(String p_text) {
		return p_text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;");
	}
	String css_color(const Color& p_color) { return "#" + p_color.to_html(true); }
	String font_rule(const String& p_selector, int p_size, const Color& p_color) {
		return p_selector + String("{font-size:") + String::num_int64(p_size) + "px;color:" + css_color(p_color) + ";}";
	}
	String style_rule(const String& p_selector, const Ref<StyleBox>& p_style, Dictionary& r_textures) {
		if (p_style.is_null()) return {};
		const Dictionary converted = StyleBoxCSSHelper::stylebox_to_css(p_style);
		if (int(converted.get("error", FAILED)) != OK) return {};
		r_textures.merge(converted.get("textures", Dictionary()), true);
		return p_selector + String("{") + String(converted.get("css", "")) + "}";
	}
	String task_marker_html(bool p_checked, const MarkdownThemeCache& p_theme, Dictionary& r_textures) {
		const Ref<Texture2D> icon = p_checked ? p_theme.icon.task_checked : p_theme.icon.task_unchecked;
		const int32_t size = std::max(1, p_theme.font_size.list_marker);
		if (icon.is_valid()) {
			const String key = "res://__dockit_runtime/markdown-task-" + String::num_uint64(icon->get_instance_id()) + ".png";
			r_textures[key] = icon;
			return "<img class=\"dockit-task-marker\" src=\"" + key + "\" alt=\"\" width=\"" +
				String::num_int64(size) + "\" height=\"" + String::num_int64(size) + "\">";
		}
		return String("<span class=\"dockit-task-marker dockit-task-marker-fallback\" role=\"checkbox\" aria-checked=\"") +
			(p_checked ? "true" : "false") + "\" width=\"" + String::num_int64(size) + "\" height=\"" +
			String::num_int64(size) + "\">" + (p_checked ? "✓" : String()) + "</span>";
	}
	int64_t list_item_body_offset(const String& p_source, int64_t p_start, int64_t p_end, bool p_task_list) {
		int64_t cursor = std::clamp<int64_t>(p_start, 0, p_source.length());
		p_end = std::clamp<int64_t>(p_end, cursor, p_source.length());
		while (cursor < p_end && (p_source[cursor] == ' ' || p_source[cursor] == '\t')) ++cursor;
		while (cursor < p_end && p_source[cursor] == '>') {
			++cursor;
			if (cursor < p_end && p_source[cursor] == ' ') ++cursor;
			while (cursor < p_end && (p_source[cursor] == ' ' || p_source[cursor] == '\t')) ++cursor;
		}
		if (cursor < p_end && (p_source[cursor] == '-' || p_source[cursor] == '+' || p_source[cursor] == '*')) ++cursor;
		else {
			const int64_t digits_start = cursor;
			while (cursor < p_end && p_source[cursor] >= '0' && p_source[cursor] <= '9') ++cursor;
			if (cursor > digits_start && cursor < p_end && (p_source[cursor] == '.' || p_source[cursor] == ')')) ++cursor;
		}
		while (cursor < p_end && (p_source[cursor] == ' ' || p_source[cursor] == '\t')) ++cursor;
		if (p_task_list && cursor + 2 < p_end && p_source[cursor] == '[' &&
			(p_source[cursor + 1] == ' ' || p_source[cursor + 1] == 'x' || p_source[cursor + 1] == 'X') &&
			p_source[cursor + 2] == ']' &&
			(cursor + 3 == p_end || p_source[cursor + 3] == ' ' || p_source[cursor + 3] == '\t')) {
			cursor += 3;
			while (cursor < p_end && (p_source[cursor] == ' ' || p_source[cursor] == '\t')) ++cursor;
		}
		return cursor;
	}
	int64_t source_line_content_end(const String& p_source, const std::vector<int64_t>& p_line_starts, int32_t p_line) {
		if (p_line < 0 || p_line >= static_cast<int32_t>(p_line_starts.size())) return -1;
		int64_t end = p_line + 1 < static_cast<int32_t>(p_line_starts.size())
			? p_line_starts[p_line + 1] : p_source.length();
		while (end > p_line_starts[p_line] && (p_source[end - 1] == '\n' || p_source[end - 1] == '\r')) --end;
		return end;
	}
	bool contains_list_block(const MarkdownBlock& p_block) {
		if (p_block.type == MARKDOWN_BLOCK_ORDERED_LIST || p_block.type == MARKDOWN_BLOCK_UNORDERED_LIST ||
			p_block.type == MARKDOWN_BLOCK_TASK_LIST) return true;
		for (const MarkdownBlock& child : p_block.children) {
			if (contains_list_block(child)) return true;
		}
		for (const MarkdownListItem& item : p_block.list_items) {
			for (const MarkdownBlock& child : item.children) {
				if (contains_list_block(child)) return true;
			}
		}
		return false;
	}
	bool has_connected_raw_html(const std::vector<MarkdownSourceBlock>& p_blocks) {
		static const std::unordered_set<std::string> void_tags{
			"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr",
		};
		std::vector<std::string> open_tags;
		bool connected = false;
		for (size_t index = 0; index < p_blocks.size(); ++index) {
			const std::string html = p_blocks[index].html.utf8().get_data();
			for (size_t cursor = 0; cursor < html.size();) {
				if (html[cursor] != '<') {
					++cursor;
					continue;
				}
				MarkdownHTMLTag tag;
				if (!scan_markdown_html_tag(html, cursor, tag)) {
					++cursor;
					continue;
				}
				cursor = tag.end;
				if (tag.closing) {
					const auto match = std::find(open_tags.rbegin(), open_tags.rend(), tag.name);
					if (match != open_tags.rend()) open_tags.erase(std::next(match).base(), open_tags.end());
				}
				else if (!tag.self_closing && void_tags.find(tag.name) == void_tags.end()) {
					open_tags.push_back(std::move(tag.name));
				}
			}
			if (!open_tags.empty() && (p_blocks[index].type == MARKDOWN_BLOCK_HTML || index + 1 < p_blocks.size())) {
				connected = true;
			}
		}
		return connected;
	}
	Rect2 source_bounds(const MarkdownSourceBlock& p_block) {
		Rect2 bounds;
		const auto& nodes = p_block.source_nodes.empty() ? p_block.nodes : p_block.source_nodes;
		for (const auto& node : nodes) {
			const Ref<HTMLElement> element = node;
			if (element.is_null()) continue;
			const Rect2 rect = element->get_bounding_rect();
			if (rect.has_area()) bounds = bounds.has_area() ? bounds.merge(rect) : rect;
		}
		return bounds;
	}
	int32_t source_line_at(const std::vector<int64_t>& p_starts, int64_t p_offset) {
		if (p_starts.empty()) return 0;
		const auto found = std::upper_bound(p_starts.begin(), p_starts.end(), p_offset);
		return CLAMP(static_cast<int32_t>(found - p_starts.begin()) - 1, 0, static_cast<int32_t>(p_starts.size()) - 1);
	}
	std::optional<Rect2> text_character_rect(const Ref<HTMLLayout>& p_layout, int64_t p_offset) {
		if (p_layout.is_null()) return std::nullopt;
		const TypedArray<Rect2> rects = p_layout->get_selection_rects(p_offset, p_offset + 1);
		for (int64_t i = 0; i < rects.size(); ++i) {
			const Rect2 rect = rects[i];
			if (rect.has_area()) return rect;
		}
		return std::nullopt;
	}
	bool overlaps_selection(int64_t p_from, int64_t p_to, int64_t p_start, int64_t p_end) {
		return p_from < p_end && p_to > p_start;
	}
	// 实体的多个 UTF-8 字节与解码后的字符共享同一个源码位置
	std::vector<int64_t> decoded_origins(const String& p_html, const std::vector<int64_t>& p_origins) {
		std::vector<int64_t> result;
		for (int64_t i = 0; i < p_html.length(); ++i) {
			int64_t count = 1;
			int64_t decoded_length = 1;
			if (p_html[i] == '&') {
				const int64_t end = p_html.find(";", i + 1);
				if (end >= 0 && end - i <= 40) {
					const String entity = p_html.substr(i, end - i + 1);
					const String decoded = decode_html_entities(entity);
					if (decoded != entity) { count = entity.length(); decoded_length = decoded.length(); }
				}
			}
			if (p_html[i] == '\r' && i + 1 < p_html.length() && p_html[i + 1] == '\n') count = 2;
			result.insert(result.end(), decoded_length, i < int64_t(p_origins.size()) ? p_origins[i] : -1);
			i += count - 1;
		}
		return result;
	}

	String theme_stylesheet(const MarkdownThemeCache& p_theme, Dictionary& r_textures) {
		String css = "html,body{margin:0;padding:0;background:transparent;} body{overflow-wrap:anywhere;} "
			"p,ul,ol,blockquote,pre,table,figure{margin:0 0 10px;} img{max-width:100%;} "
			"pre{white-space:pre;tab-size:4;overflow:auto;scrollbar-width:thin;} code{white-space:pre-wrap;tab-size:4;} "
			"pre code{font:inherit;color:inherit;white-space:inherit;background:none;border:0;padding:0;} "
			"table{width:100%;border-collapse:separate;border-spacing:0;} th,td{padding:4px 6px;text-align:left;vertical-align:top;} "
			"blockquote{margin-left:0;margin-right:0;} blockquote blockquote{margin-top:8px;} "
			"hr{border:0;height:1px;} .dockit-footnotes{list-style:none;padding-left:0;} .dockit-footnote-ref{font-size:.75em;vertical-align:super;} "
			".dockit-formula{display:inline-block;vertical-align:middle;} .dockit-display-math{text-align:center;} .dockit-display-formula{display:inline-block;vertical-align:middle;} "
			"ul.dockit-task-list{list-style:none;} ul.dockit-task-list>li{list-style:none;position:relative;}";
		css += "code{font-family:monospace;} pre,pre code{font-family:dockit-code-block;} th{font-family:dockit-table-header;} td{font-family:dockit-table-cell;} .dockit-footnotes,.dockit-footnotes>li{font-family:dockit-footnote-text;} .dockit-footnote-ref{font-family:dockit-footnote-ref;}";
		css += font_rule("html", p_theme.font_size.text, p_theme.color.text);
		css += font_rule("code", p_theme.font_size.code, p_theme.color.code_text);
		css += font_rule("pre", p_theme.font_size.code_block, p_theme.color.code_block);
		css += font_rule("th", p_theme.font_size.table_header, p_theme.color.table_header_font);
		css += font_rule("td", p_theme.font_size.table_cell, p_theme.color.table_cell_font);
		css += font_rule(".dockit-footnotes,.dockit-footnotes>li", p_theme.font_size.footnote_text, p_theme.color.footnote_text);
		css += font_rule("a.dockit-footnote-ref:link", p_theme.font_size.footnote_ref, p_theme.color.footnote_ref);
		css += font_rule("a.dockit-footnote-backref:link", p_theme.font_size.footnote_text, p_theme.color.footnote_text);
		css += "a:link{color:" + css_color(p_theme.color.link) + ";} mark{color:" + css_color(p_theme.color.highlight_font) + ";background:" + css_color(p_theme.color.highlight) + ";}";
		for (int i = 0; i < 6; ++i) {
			const String n = String::num_int64(i + 1);
			css += font_rule("h" + n, p_theme.font_size.heading[i], p_theme.color.heading[i]);
			css += "h" + n + "{font-family:dockit-heading-" + n + ";}";
		}
		css += style_rule("code", p_theme.stylebox.inline_code, r_textures);
		css += style_rule("pre", p_theme.stylebox.code_block_panel, r_textures);
		css += style_rule("blockquote", p_theme.stylebox.blockquote, r_textures);
		css += style_rule("blockquote blockquote", p_theme.stylebox.blockquote_nested, r_textures);
		css += style_rule("table", p_theme.stylebox.table_panel, r_textures);
		css += style_rule("td", p_theme.stylebox.table_cell_panel, r_textures);
		css += style_rule("th", p_theme.stylebox.table_header_panel, r_textures);
		if (p_theme.constant.table_striped) css += style_rule("tbody tr:nth-child(even) td", p_theme.stylebox.table_striped_panel, r_textures);
		css += style_rule("mark", p_theme.stylebox.highlight, r_textures);
		css += style_rule("hr", p_theme.stylebox.separator, r_textures);
		css += style_rule(".dockit-footnote-ref", p_theme.stylebox.footnote_ref, r_textures);
		const int32_t footnote_line_height = p_theme.font.footnote_text.is_valid()
			? int32_t(std::ceil(p_theme.font.footnote_text->get_height(p_theme.font_size.footnote_text))) + p_theme.constant.footnote_line_separation
			: p_theme.font_size.footnote_text + p_theme.constant.footnote_line_separation;
		css += ".dockit-footnotes{padding-top:" + String::num_int64(p_theme.constant.footnote_space_before) + "px;margin-bottom:" +
			String::num_int64(p_theme.constant.paragraph_separation) + "px;} .dockit-footnotes>li{line-height:" +
			String::num_int64(footnote_line_height) + "px;} a.dockit-footnote-backref:link{color:" + css_color(p_theme.color.footnote_text) + ";} ";
		css += "ul.dockit-task-list{list-style:none;padding-left:" + String::num_int64(p_theme.constant.list_indent) + "px;} .dockit-task-marker{position:absolute;left:-" + String::num_int64(p_theme.font_size.list_marker + p_theme.constant.list_marker_gap) +
			"px;top:0;width:" + String::num_int64(p_theme.font_size.list_marker) + "px;height:" +
			String::num_int64(p_theme.font_size.list_marker) + "px;} .dockit-task-marker-fallback{box-sizing:border-box;border:1px solid " +
			css_color(p_theme.color.list_marker) + ";text-align:center;line-height:" + String::num_int64(p_theme.font_size.list_marker - 2) + "px;}";
		css += "p,ul,ol,blockquote,pre,table{margin-bottom:" + String::num_int64(p_theme.constant.paragraph_separation) + "px;}";
		css += ".dockit-display-math{margin:0 0 " + String::num_int64(p_theme.constant.paragraph_separation) + "px;}";
		return css;
	}
}

void MarkdownLayoutDocument::set_edit_composition(std::optional<TextCompositionSession> p_composition) {
	if (p_composition && p_composition->active && !p_composition->preedit.is_empty()) {
		if (!edit_composition) composition_reveal_selection = Vector2i(
			p_composition->replacement.anchor.offset, p_composition->replacement.active.offset);
		composition_from = std::min(p_composition->replacement.anchor.offset, p_composition->replacement.active.offset);
		composition_to = std::max(p_composition->replacement.anchor.offset, p_composition->replacement.active.offset);
		edit_composition = std::move(p_composition);
	}
	else {
		edit_composition.reset();
		composition_reveal_selection.reset();
	}
}

int64_t MarkdownLayoutDocument::composition_display_offset(int64_t p_offset, bool p_after) const {
	// 候选字符暂用负数编码显示偏移，避免与尚未变更的源码位置混淆
	if (p_offset < -1) return -p_offset - 2;
	if (!edit_composition || p_offset < 0 || p_offset < composition_from) return p_offset;
	if (p_offset >= composition_to && (p_offset != composition_from || p_after))
		return p_offset + edit_composition->preedit.length() - (composition_to - composition_from);
	return composition_from;
}

void MarkdownLayoutDocument::append_composition_text(String& r_html, std::vector<int64_t>& r_sources,
	const String& p_text, const std::vector<int64_t>& p_sources, int64_t p_empty_offset) {
	const auto insert_preedit = [&](int64_t p_offset) {
		if (!edit_composition || composition_inserted || p_offset < composition_from) return;
		composition_inserted = true;
		const String opening = "<span class=\"dockit-edit-preedit\" style=\"text-decoration:underline;white-space:pre-wrap;\">";
		r_html += opening;
		r_sources.insert(r_sources.end(), opening.length(), -composition_from - 2);
		for (int64_t i = 0; i < edit_composition->preedit.length(); ++i) {
			const String encoded = escape(edit_composition->preedit.substr(i, 1));
			r_html += encoded;
			r_sources.insert(r_sources.end(), encoded.length(), -composition_from - i - 2);
		}
		r_html += "</span>";
		r_sources.insert(r_sources.end(), 7, -composition_from - edit_composition->preedit.length() - 2);
	};
	for (int64_t i = 0; i < p_text.length(); ++i) {
		const int64_t source = i < int64_t(p_sources.size()) ? p_sources[i] : p_empty_offset;
		insert_preedit(source);
		if (edit_composition && source >= composition_from && source < composition_to) continue;
		const String encoded = escape(p_text.substr(i, 1));
		r_html += encoded;
		r_sources.insert(r_sources.end(), encoded.length(), source);
	}
	if (!p_sources.empty()) insert_preedit(p_sources.back() + 1);
	else if (p_empty_offset >= 0) insert_preedit(p_empty_offset);
}

bool MarkdownLayoutDocument::edit_reveal_rule_active(const MarkdownEditRevealRule& p_rule,
	const std::optional<Vector2i>& p_selection, bool p_update_latch) {
	const auto& selection = edit_composition ? composition_reveal_selection : p_selection;
	if (!selection) return false;
	const int64_t from = std::min<int64_t>(selection->x, selection->y);
	const int64_t to = std::max<int64_t>(selection->x, selection->y);
	const auto contains_caret = [](int64_t p_position, int64_t p_start, int64_t p_end, bool p_include_end) {
		return p_position >= p_start && (p_position < p_end || (p_include_end && p_position == p_end));
	};
	bool active = false;
	if (p_rule.kind == MarkdownEditRevealRule::MARKER_PAIR) {
		if (from == to) {
			active = contains_caret(from, p_rule.first_start, p_rule.first_end, p_rule.include_first_end) ||
				contains_caret(from, p_rule.second_start, p_rule.second_end, p_rule.include_second_end) ||
				contains_caret(from, p_rule.group_start, p_rule.group_end, p_rule.include_group_end);
		}
		else {
			active = overlaps_selection(from, to, p_rule.first_start, p_rule.first_end) ||
				overlaps_selection(from, to, p_rule.second_start, p_rule.second_end) ||
				overlaps_selection(from, to, p_rule.group_start, p_rule.group_end);
		}
		if (edit_marker_latching) {
			const std::pair<int64_t, int64_t> group = { p_rule.group_start, p_rule.group_end };
			const bool latched = std::find(edit_marker_latches.begin(), edit_marker_latches.end(), group) != edit_marker_latches.end();
			if (p_update_latch && active && !latched) edit_marker_latches.push_back(group);
			active = active || latched;
		}
	}
	else if (p_rule.kind == MarkdownEditRevealRule::LIST_ITEM) {
		active = from == to
			? contains_caret(from, p_rule.first_start, p_rule.first_end, true)
			: overlaps_selection(from, to, p_rule.first_start, p_rule.second_end);
	}
	else if (p_rule.kind == MarkdownEditRevealRule::LINE_PREFIX) {
		const int64_t caret = selection->y;
		active = caret >= p_rule.first_start && caret <= p_rule.first_end;
	}
	else {
		active = from == to
			? contains_caret(from, p_rule.first_start, p_rule.first_end, p_rule.include_first_end)
			: overlaps_selection(from, to, p_rule.first_start, p_rule.first_end);
	}
	return active;
}

bool MarkdownLayoutDocument::block_source_expanded(const MarkdownSourceBlock& p_block, size_t p_index,
	size_t p_block_count, const std::optional<Vector2i>& p_selection) const {
	if (source_editing_range && p_block.source_start == source_editing_range->first &&
		p_block.source_end == source_editing_range->second) return true;
	const auto& selection = edit_composition ? composition_reveal_selection : p_selection;
	if (!selection || p_block.type == MARKDOWN_BLOCK_FOOTNOTES) return false;
	const int64_t from = std::min<int64_t>(selection->x, selection->y);
	const int64_t to = std::max<int64_t>(selection->x, selection->y);
	const bool touches = from == to
		? from >= p_block.source_start && (from < p_block.source_end || (p_index + 1 == p_block_count && from == p_block.source_end))
		: overlaps_selection(from, to, p_block.source_start, p_block.source_end);
	if (editable_mode && p_block.direct_code_editing) return false;
	return touches && p_block.type != MARKDOWN_BLOCK_PARAGRAPH && p_block.type != MARKDOWN_BLOCK_HEADING &&
		p_block.type != MARKDOWN_BLOCK_ORDERED_LIST && p_block.type != MARKDOWN_BLOCK_UNORDERED_LIST &&
		p_block.type != MARKDOWN_BLOCK_TASK_LIST && p_block.type != MARKDOWN_BLOCK_TABLE &&
		p_block.type != MARKDOWN_BLOCK_BLOCKQUOTE;
}

bool MarkdownLayoutDocument::record_edit_reveal_rule(const MarkdownEditRevealRule& p_rule) {
	if (collecting_edit_reveal_rules) collecting_edit_reveal_rules->push_back(p_rule);
	return edit_reveal_rule_active(p_rule, edit_selection, true);
}

void MarkdownLayoutDocument::append_blockquote_prefixes(String& r_text, std::vector<int64_t>& r_sources,
	int64_t p_source_offset) {
	if (editable_mode || !edit_selection || p_source_offset < 0) return;
	for (const MarkdownBlockQuoteLineSource& prefix : active_blockquote_prefixes) {
		if (prefix.prefix.is_empty() || prefix.content_start < 0 || prefix.line_end < p_source_offset ||
			prefix.content_start > p_source_offset) continue;
		if (rendered_blockquote_prefixes.find(prefix.prefix_start) != rendered_blockquote_prefixes.end()) continue;
		MarkdownEditRevealRule rule;
		rule.kind = MarkdownEditRevealRule::LINE_PREFIX;
		rule.first_start = prefix.prefix_start;
		rule.first_end = prefix.line_end;
		if (edit_selection->y < rule.first_start || edit_selection->y > rule.first_end) continue;
		rendered_blockquote_prefixes.insert(prefix.prefix_start);
		for (int64_t i = 0; i < prefix.prefix.length(); ++i) {
			const String encoded = escape(prefix.prefix.substr(i, 1));
			r_text += encoded;
			r_sources.insert(r_sources.end(), encoded.length(), prefix.prefix_start + i);
		}
	}
}

String MarkdownLayoutDocument::render_empty_edit_line(int64_t p_source_offset) {
	if (edit_composition && !composition_inserted && p_source_offset >= composition_from && p_source_offset <= composition_to) {
		TextProjectionSegment preedit;
		preedit.kind = TextProjectionKind::PREEDIT;
		append_composition_text(preedit.text, preedit.projection_sources, String(), {}, p_source_offset);
		return register_projection_segment(std::move(preedit));
	}
	String insertion_point;
	if (p_source_offset >= 0) {
		TextProjectionSegment insertion;
		insertion.source_start = p_source_offset;
		insertion.source_end = p_source_offset;
		insertion.kind = TextProjectionKind::EMPTY_INSERTION_POINT;
		insertion_point = register_projection_segment(std::move(insertion));
	}
	return "<span class=\"dockit-empty-edit-line\" aria-hidden=\"true\" style=\"display:inline-block;width:1px;height:1lh;line-height:1lh;vertical-align:top\"></span>" + insertion_point;
}

String MarkdownLayoutDocument::render_blockquote_prefixes_at(int64_t p_source_offset) {
	String text;
	std::vector<int64_t> sources;
	append_blockquote_prefixes(text, sources, p_source_offset);
	if (text.is_empty()) return text;
	TextProjectionSegment marker;
	marker.text = std::move(text);
	marker.projection_sources = std::move(sources);
	marker.kind = TextProjectionKind::HIDDEN_SOURCE;
	return register_projection_segment(std::move(marker));
}

bool MarkdownLayoutDocument::update_edit_selection(std::optional<Vector2i> p_selection) {
	if (p_selection == edit_selection && edit_projection_index_valid) return false;
	if (!edit_projection_index_valid) {
		edit_selection = p_selection;
		rebuild_edit_projection_index();
		return true;
	}
	const std::optional<Vector2i> previous_selection = edit_selection;
	const auto bounds = [](const std::optional<Vector2i>& p_value) {
		if (!p_value) return std::pair<int64_t, int64_t>{ std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max() };
		return std::pair<int64_t, int64_t>{ std::min<int64_t>(p_value->x, p_value->y), std::max<int64_t>(p_value->x, p_value->y) };
	};
	const auto previous_bounds = bounds(previous_selection);
	const auto next_bounds = bounds(p_selection);
	bool changed = active_empty_source_line != active_empty_source_line_for(p_selection);
	active_empty_source_line = active_empty_source_line_for(p_selection);
	const auto update_entry = [&](size_t p_index) {
		EditProjectionIndexEntry& entry = edit_projection_entries[p_index];
		bool active = false;
		if (entry.is_rule) {
			if (entry.block_index < source_blocks.size() && entry.rule_index < source_blocks[entry.block_index].edit_reveal_rules.size()) {
				active = edit_reveal_rule_active(source_blocks[entry.block_index].edit_reveal_rules[entry.rule_index], p_selection, false);
			}
		}
		else if (entry.block_index < source_blocks.size()) {
			active = block_source_expanded(source_blocks[entry.block_index], entry.block_index, source_blocks.size(), p_selection);
		}
		if (active != entry.active) {
			entry.active = active;
			changed = true;
		}
	};
	if (!previous_selection || !p_selection) {
		for (size_t i = 0; i < edit_projection_entries.size(); ++i) update_entry(i);
	}
	else {
		if (++edit_projection_generation == 0) {
			for (EditProjectionIndexEntry& entry : edit_projection_entries) entry.visited_generation = 0;
			edit_projection_generation = 1;
		}
		const auto visit_interval = [&](int64_t p_start, int64_t p_end) {
			const auto end = std::upper_bound(edit_projection_entries.begin(), edit_projection_entries.end(), p_end,
				[](int64_t p_value, const EditProjectionIndexEntry& p_entry) { return p_value < p_entry.source_start; });
			size_t candidate = static_cast<size_t>(end - edit_projection_entries.begin());
			while (candidate > 0 && edit_projection_prefix_max_end[candidate - 1] >= p_start) {
				--candidate;
				EditProjectionIndexEntry& entry = edit_projection_entries[candidate];
				if (entry.source_end < p_start || entry.visited_generation == edit_projection_generation) continue;
				entry.visited_generation = edit_projection_generation;
				update_entry(candidate);
			}
		};
		visit_interval(previous_bounds.first, previous_bounds.second);
		visit_interval(next_bounds.first, next_bounds.second);
	}
	edit_selection = p_selection;
	return changed;
}

void MarkdownLayoutDocument::rebuild_edit_projection_index() {
	edit_projection_entries.clear();
	for (size_t block_index = 0; block_index < source_blocks.size(); ++block_index) {
		const MarkdownSourceBlock& block = source_blocks[block_index];
		if (block.source_start >= 0 && block.source_end >= block.source_start) {
			EditProjectionIndexEntry entry;
			entry.source_start = block.source_start;
			entry.source_end = block.source_end;
			entry.block_index = block_index;
			edit_projection_entries.push_back(entry);
		}
		for (size_t rule_index = 0; rule_index < block.edit_reveal_rules.size(); ++rule_index) {
			const MarkdownEditRevealRule& rule = block.edit_reveal_rules[rule_index];
			int64_t source_start = std::numeric_limits<int64_t>::max();
			int64_t source_end = -1;
			const auto include = [&](int64_t p_start, int64_t p_end) {
				if (p_start < 0 || p_end < p_start) return;
				source_start = std::min(source_start, p_start);
				source_end = std::max(source_end, p_end);
			};
			include(rule.first_start, rule.first_end);
			if (rule.kind == MarkdownEditRevealRule::MARKER_PAIR) {
				include(rule.second_start, rule.second_end);
				include(rule.group_start, rule.group_end);
			}
			else if (rule.kind == MarkdownEditRevealRule::LIST_ITEM) include(rule.first_start, rule.second_end);
			if (source_start == std::numeric_limits<int64_t>::max() || source_end < source_start) continue;
			EditProjectionIndexEntry entry;
			entry.source_start = source_start;
			entry.source_end = source_end;
			entry.block_index = block_index;
			entry.rule_index = rule_index;
			entry.is_rule = true;
			edit_projection_entries.push_back(entry);
		}
	}
	const auto entry_less = [](const EditProjectionIndexEntry& p_left, const EditProjectionIndexEntry& p_right) {
		if (p_left.source_start != p_right.source_start) return p_left.source_start < p_right.source_start;
		return p_left.source_end < p_right.source_end;
	};
	if (!std::is_sorted(edit_projection_entries.begin(), edit_projection_entries.end(), entry_less)) {
		std::stable_sort(edit_projection_entries.begin(), edit_projection_entries.end(), entry_less);
	}
	edit_projection_prefix_max_end.resize(edit_projection_entries.size());
	int64_t max_end = std::numeric_limits<int64_t>::min();
	for (size_t i = 0; i < edit_projection_entries.size(); ++i) {
		EditProjectionIndexEntry& entry = edit_projection_entries[i];
		if (entry.is_rule) {
			entry.active = entry.block_index < source_blocks.size() &&
				entry.rule_index < source_blocks[entry.block_index].edit_reveal_rules.size() &&
				edit_reveal_rule_active(source_blocks[entry.block_index].edit_reveal_rules[entry.rule_index], edit_selection, false);
		}
		else if (entry.block_index < source_blocks.size()) {
			entry.active = block_source_expanded(source_blocks[entry.block_index], entry.block_index, source_blocks.size(), edit_selection);
		}
		max_end = std::max(max_end, entry.source_end);
		edit_projection_prefix_max_end[i] = max_end;
	}
	edit_projection_index_valid = true;
	active_empty_source_line = active_empty_source_line_for(edit_selection);
}

int64_t MarkdownLayoutDocument::active_empty_source_line_for(const std::optional<Vector2i>& p_selection) const {
	if (!editable_mode || !p_selection || editable_blank_lines.empty()) return -1;
	const int64_t caret = p_selection->y;
	const auto next = std::upper_bound(editable_blank_lines.begin(), editable_blank_lines.end(), caret,
		[](int64_t p_value, const std::pair<int64_t, int64_t>& p_line) { return p_value < p_line.first; });
	if (next == editable_blank_lines.begin()) return -1;
	const auto& line = *std::prev(next);
	return caret <= line.second ? line.first : -1;
}

std::vector<int64_t> MarkdownLayoutDocument::resolve_sources(const String& p_text) {
	std::vector<int64_t> offsets;
	offsets.reserve(p_text.length());
	if (!source_mapping_contexts.empty() && !p_text.is_empty()) {
		SourceMappingContext& context = source_mapping_contexts.back();
		int64_t exact = context.text.find(p_text, context.cursor);
		if (exact < 0) exact = context.text.find(p_text);
		if (exact >= 0 && exact + p_text.length() <= int64_t(context.offsets.size())) {
			offsets.insert(offsets.end(), context.offsets.begin() + exact,
				context.offsets.begin() + exact + p_text.length());
			context.cursor = exact + p_text.length();
			return offsets;
		}
		const int64_t initial_cursor = context.cursor;
		int64_t local = 0;
		bool mapped_all = true;
		while (local < p_text.length()) {
			const int64_t newline = p_text.find("\n", local);
			const int64_t end = newline >= 0 ? newline : p_text.length();
			const String line = p_text.substr(local, end - local);
			if (line.is_empty()) {
				if (newline >= 0) {
					const int64_t context_newline = context.text.find("\n", context.cursor);
					if (context_newline < 0 || context_newline >= int64_t(context.offsets.size())) { mapped_all = false; break; }
					offsets.push_back(context.offsets[context_newline]);
					context.cursor = context_newline + 1;
				}
			}
			else {
				const int64_t found = context.text.find(line, context.cursor);
				if (found < 0 || found + line.length() > int64_t(context.offsets.size())) { mapped_all = false; break; }
				offsets.insert(offsets.end(), context.offsets.begin() + found, context.offsets.begin() + found + line.length());
				context.cursor = found + line.length();
				if (newline >= 0) {
					const int64_t context_newline = context.text.find("\n", context.cursor);
					if (context_newline >= 0 && context_newline < int64_t(context.offsets.size())) {
						offsets.push_back(context.offsets[context_newline]);
						context.cursor = context_newline + 1;
					}
				}
			}
			local = end + 1;
		}
		if (mapped_all && offsets.size() == size_t(p_text.length())) return offsets;
		context.cursor = initial_cursor;
		offsets.clear();
	}
	const int64_t exact = mapping_source.find(p_text, mapping_cursor);
	if (exact >= 0) {
		for (int64_t i = 0; i < p_text.length(); ++i) offsets.push_back(exact + i);
		mapping_cursor = exact + p_text.length();
		return offsets;
	}
	// 去掉列表、引用或代码围栏的公共缩进后，逐行定位实际保留的内容
	int64_t start = 0;
	while (start < p_text.length()) {
		const int64_t newline = p_text.find("\n", start);
		const int64_t end = newline >= 0 ? newline : p_text.length();
		const String line = p_text.substr(start, end - start);
		const int64_t found = mapping_source.find(line, mapping_cursor);
		const int64_t origin = found >= 0 ? found : mapping_cursor;
		for (int64_t i = 0; i < line.length(); ++i) offsets.push_back(std::min(origin + i, std::max(int64_t(0), mapping_source.length() - 1)));
		mapping_cursor = origin + line.length();
		if (newline >= 0) {
			const int64_t source_newline = mapping_source.find("\n", mapping_cursor);
			if (source_newline >= 0) mapping_cursor = source_newline;
			offsets.push_back(mapping_cursor);
			if (mapping_cursor < mapping_source.length()) ++mapping_cursor;
		}
		start = end + 1;
	}
	return offsets;
}

String MarkdownLayoutDocument::mapped_code(const String& p_text, const std::vector<int64_t>* p_source_offsets,
	int64_t p_empty_source_offset) {
	if (p_text.is_empty() && p_empty_source_offset >= 0) return String();
	const std::vector<int64_t> resolved_origins = p_source_offsets == nullptr || p_source_offsets->size() != size_t(p_text.length())
		? resolve_sources(p_text) : std::vector<int64_t>();
	const std::vector<int64_t>& origins = p_source_offsets != nullptr && p_source_offsets->size() == size_t(p_text.length())
		? *p_source_offsets : resolved_origins;
	TextProjectionSegment chunk;
	chunk.kind = TextProjectionKind::TEXT;
	if (edit_composition) {
		append_composition_text(chunk.text, chunk.projection_sources, p_text, origins, p_empty_source_offset);
		return register_projection_segment(std::move(chunk));
	}
	chunk.projection_sources.reserve(p_text.length());
	for (int64_t i = 0; i < p_text.length(); ++i) {
		const int64_t source = i < int64_t(origins.size()) ? origins[i] : mapping_cursor;
		append_blockquote_prefixes(chunk.text, chunk.projection_sources, source);
		const char32_t c = p_text[i];
		const String encoded = escape(p_text.substr(i, 1));
		chunk.text += encoded;
		chunk.projection_sources.insert(chunk.projection_sources.end(), encoded.length(), source);
	}
	return register_projection_segment(std::move(chunk));
}

String MarkdownLayoutDocument::register_projection_segment(TextProjectionSegment p_segment) {
	p_segment.token = String::chr(0x1f) + "DOCKIT_PROJECTION_" + String::num_uint64(next_projection_token++) + String::chr(0x1f);
	if (p_segment.projection_sources.size() != size_t(p_segment.text.length())) {
		p_segment.projection_sources.resize(p_segment.text.length(), p_segment.source_start);
	}
	if (p_segment.source_start < 0) {
		for (const int64_t source : p_segment.projection_sources) {
			if (source < 0) continue;
			if (p_segment.source_start < 0 || source < p_segment.source_start) p_segment.source_start = source;
			p_segment.source_end = std::max(p_segment.source_end, source + 1);
		}
	}
	generated_chunks.push_back(std::move(p_segment));
	return generated_chunks.back().token;
}

void MarkdownLayoutDocument::resolve_projection_segments(String& r_html, int64_t p_default_source,
	std::vector<int64_t>& r_sources, std::vector<TextProjectionSegment>& r_segments) {
	const String templated_html = r_html;
	String resolved_html;
	r_sources.clear();	r_segments.clear();
	int64_t cursor = 0;
	while (cursor < templated_html.length()) {
		const TextProjectionSegment* next = nullptr;
		int64_t next_at = -1;
		for (const TextProjectionSegment& segment : generated_chunks) {
			const int64_t at = templated_html.find(segment.token, cursor);
			if (at >= 0 && (next_at < 0 || at < next_at)) {
				next = &segment;
				next_at = at;
			}
		}
		if (next == nullptr) {
			resolved_html += templated_html.substr(cursor);
			r_sources.insert(r_sources.end(), templated_html.length() - cursor, p_default_source);
			break;
		}
		resolved_html += templated_html.substr(cursor, next_at - cursor);
		r_sources.insert(r_sources.end(), next_at - cursor, p_default_source);
		TextProjectionSegment segment = *next;
		segment.projection_start = resolved_html.length();
		resolved_html += segment.text;
		segment.projection_end = resolved_html.length();
		if (segment.projection_sources.size() == size_t(segment.text.length())) {
			r_sources.insert(r_sources.end(), segment.projection_sources.begin(), segment.projection_sources.end());
		}
		else {
			r_sources.insert(r_sources.end(), segment.text.length(), segment.source_start >= 0 ? segment.source_start : p_default_source);
		}
		r_segments.push_back(std::move(segment));
		cursor = next_at + next->token.length();
	}
	if (templated_html.is_empty()) {
		resolved_html = templated_html;
	}
	r_html = std::move(resolved_html);
	if (r_sources.size() != size_t(r_html.length())) r_sources.resize(r_html.length(), p_default_source);
}

String MarkdownLayoutDocument::render_inline(const String& p_text, const MarkdownParseOptions& p_options,
	const MarkdownThemeCache& p_theme, MermaidRenderCache& p_mermaid,
	const std::vector<int64_t>* p_source_offsets) {
	const std::vector<int64_t> resolved_origins = p_source_offsets == nullptr ? resolve_sources(p_text) : std::vector<int64_t>();
	const std::vector<int64_t>& origins = p_source_offsets == nullptr ? resolved_origins : *p_source_offsets;
	const auto parsed = parse_inline_spans(p_text, p_options);
	TextProjectionSegment chunk;
	String& output = chunk.text;
	bool inside_html_link = false;
	const auto local_source_offset = [&](int64_t p_offset) {
		if (p_offset >= 0 && p_offset < int64_t(origins.size())) return origins[p_offset];
		return mapping_cursor;
	};
	const auto append_source_text = [&](String& r_text, std::vector<int64_t>& r_offsets, int64_t p_start, int64_t p_end) {
		r_text = String();
		r_offsets.clear();
		std::vector<int64_t> sources;
		for (int64_t i = p_start; i < p_end; ++i) {
			sources.push_back(local_source_offset(i));
		}
		append_composition_text(r_text, r_offsets, p_text.substr(p_start, p_end - p_start), sources, local_source_offset(p_start));
	};
	const auto marker_is_active = [&](const MarkdownInlineSourceMarker& p_marker,
		const MarkdownInlineSourceMarker* p_partner = nullptr) {
		if (p_marker.text.is_empty()) return false;
		const int64_t marker_start = local_source_offset(p_marker.source_start);
		const int64_t marker_end = local_source_offset(p_marker.source_start + p_marker.text.length() - 1) + 1;
		const int64_t content_start = local_source_offset(p_marker.content_start);
		const int64_t content_end = local_source_offset(p_marker.content_end);
		MarkdownEditRevealRule rule;
		rule.kind = MarkdownEditRevealRule::MARKER_PAIR;
		rule.first_start = marker_start;
		rule.first_end = marker_end;
		if (p_partner && !p_partner->text.is_empty()) {
			rule.second_start = local_source_offset(p_partner->source_start);
			rule.second_end = local_source_offset(p_partner->source_start + p_partner->text.length() - 1) + 1;
			rule.include_group_end = true;
		}
		else {
			rule.second_start = content_start;
			rule.second_end = content_end;
		}
		rule.group_start = content_start;
		rule.group_end = content_end;
		return record_edit_reveal_rule(rule);
	};
	const auto append_source_marker = [&](String& r_html, std::vector<int64_t>& r_offsets,
		const MarkdownInlineSourceMarker& p_marker, const MarkdownInlineSourceMarker* p_partner = nullptr) {
		if (!marker_is_active(p_marker, p_partner)) return;
		for (int64_t i = 0; i < p_marker.text.length(); ++i) {
			const int64_t source = local_source_offset(p_marker.source_start + i);
			if (edit_composition && source >= composition_from && source < composition_to) continue;
			const String encoded = escape(p_marker.text.substr(i, 1));
			r_html += encoded;
			for (int64_t n = 0; n < encoded.length(); ++n) r_offsets.push_back(source);
		}
	};
	for (const auto& span : parsed.spans) {
		const int64_t point = span.source_offsets.empty() || origins.empty() ? mapping_cursor
			: origins[CLAMP<int64_t>(span.source_offsets.front(), 0, origins.size() - 1)];
		append_blockquote_prefixes(output, chunk.projection_sources, point);
		const MarkdownInlineSourceMarker* footnote_marker = span.source_open_markers.empty() ? nullptr : &span.source_open_markers.front();
		const bool reveal_footnote_source = span.footnote_ref && footnote_marker != nullptr && marker_is_active(*footnote_marker);
		bool reveal_image_source = false;
		if (!span.image_uri.is_empty() && span.source_token_start >= 0 && span.source_token_end > span.source_token_start &&
			span.source_token_end <= p_text.length()) {
			const int64_t token_source_a = local_source_offset(span.source_token_start);
			const int64_t token_source_b = local_source_offset(span.source_token_end - 1);
			const int64_t token_start = std::min(token_source_a, token_source_b);
			const int64_t token_end = std::max(token_source_a, token_source_b) + 1;
			generated_inline_images.push_back({ span.image_uri, token_start, token_end, {} });
			MarkdownEditRevealRule rule;
			rule.kind = MarkdownEditRevealRule::RANGE;
			rule.first_start = token_start;
			rule.first_end = token_end;
			reveal_image_source = record_edit_reveal_rule(rule);
		}
		output += span.html_open;
		chunk.projection_sources.insert(chunk.projection_sources.end(), span.html_open.length(), point);
		if (span.html_open.to_lower().contains("<a ")) inside_html_link = true;
		String text;
		std::vector<int64_t> text_sources;
		std::vector<int64_t> character_sources;
		for (int64_t i = 0; i < span.text.length(); ++i) {
			const int64_t source = i < int64_t(span.source_offsets.size()) && !origins.empty()
				? origins[CLAMP<int64_t>(span.source_offsets[i], 0, origins.size() - 1)] : point;
			character_sources.push_back(source);
		}
		if (span.image_uri.is_empty() && !span.footnote_ref && span.latex.is_empty() && !span.soft_break && !span.hard_break)
			append_composition_text(text, text_sources, span.text, character_sources);
		else {
			text = escape(span.text);
			for (int64_t i = 0; i < span.text.length(); ++i)
				text_sources.insert(text_sources.end(), escape(span.text.substr(i, 1)).length(), character_sources[i]);
		}
		if (!span.latex.is_empty()) {
			const String key = "res://__dockit_runtime/formula-" + String::num_uint64(span.latex.hash()) + "-" +
				String::num_int64(p_theme.font_size.text) + "-" + p_theme.color.text.to_html(true) + ".png";
			if (!textures.has(key)) {
				Ref<MarkdownFormulaTexture> texture;
				texture.instantiate();
				if (texture->configure(span.latex, p_theme.font_size.text, p_theme.color.text, false) == OK) textures[key] = texture;
			}
			if (textures.has(key)) text = "<img class=\"dockit-formula\" src=\"" + key + "\" alt=\"" + escape(span.text) + "\">";
		}
		else if (!span.image_uri.is_empty()) {
			if (reveal_image_source) {
				append_source_text(text, text_sources, span.source_token_start, span.source_token_end);
			}
			else {
				text = "<img src=\"" + escape(span.image_uri) + "\" alt=\"" + escape(span.text) + "\" title=\"" + escape(span.image_title) + "\"";
				if (span.image_size.x > 0) text += " width=\"" + String::num_int64(span.image_size.x) + "\"";
				if (span.image_size.y > 0) text += " height=\"" + String::num_int64(span.image_size.y) + "\"";
				text += ">";
			}
		}
		else if (span.footnote_ref) {
			if (reveal_footnote_source) {
				append_source_text(text, text_sources, footnote_marker->source_start,
					footnote_marker->source_start + footnote_marker->text.length());
			}
			else {
				if (!footnotes.has(span.footnote_id)) footnotes[span.footnote_id] = footnotes.size() + 1;
				text = "<a class=\"dockit-footnote-ref\" id=\"dockit-ref-" + escape(span.footnote_id) + "\" href=\"#dockit-note-" +
					escape(span.footnote_id) + "\">" + String::num_int64(footnotes[span.footnote_id]) + "</a>";
			}
		}
		else if (span.soft_break || span.hard_break) {
			text = String();
			text_sources.clear();
			if (edit_composition && composition_from == point)
				append_composition_text(text, text_sources, String(), {}, point);
			if (!edit_composition || point < composition_from || point >= composition_to) {
				const String line_break = span.hard_break || p_options.soft_break_as_line_break ? "<br>" : "\n";
				text += line_break;
				text_sources.insert(text_sources.end(), line_break.length(), point);
			}
			if (edit_composition && composition_from == point + 1)
				append_composition_text(text, text_sources, String(), {}, point + 1);
		}
		if (text_sources.size() != size_t(text.length())) text_sources.assign(text.length(), point);
		String source_markers;
		std::vector<int64_t> source_marker_offsets;
		if (!reveal_image_source && !reveal_footnote_source) {
			for (const auto& marker : span.source_open_markers) {
				const auto partner = std::find_if(span.source_close_markers.begin(), span.source_close_markers.end(), [&](const MarkdownInlineSourceMarker& p_close) {
					return p_close.content_start == marker.content_start && p_close.content_end == marker.content_end;
				});
				append_source_marker(source_markers, source_marker_offsets, marker,
					partner != span.source_close_markers.end() ? &*partner : nullptr);
			}
		}
		if (!source_markers.is_empty()) {
			text = source_markers + text;
			text_sources.insert(text_sources.begin(), source_marker_offsets.begin(), source_marker_offsets.end());
		}
		source_markers = String();
		source_marker_offsets.clear();
		if (!reveal_image_source) for (const auto& marker : span.source_close_markers) {
			const auto partner = std::find_if(span.source_open_markers.begin(), span.source_open_markers.end(), [&](const MarkdownInlineSourceMarker& p_open) {
				return p_open.content_start == marker.content_start && p_open.content_end == marker.content_end;
			});
			append_source_marker(source_markers, source_marker_offsets, marker,
				partner != span.source_open_markers.end() ? &*partner : nullptr);
		}
		if (!source_markers.is_empty()) {
			text += source_markers;
			text_sources.insert(text_sources.end(), source_marker_offsets.begin(), source_marker_offsets.end());
		}
		const auto wrap = [&](const String& p_open, const String& p_close) {
			text = p_open + text + p_close;
			text_sources.insert(text_sources.begin(), p_open.length(), point);
			text_sources.insert(text_sources.end(), p_close.length(), point);
		};
		if (span.code) wrap("<code>", "</code>");
		if (span.bold) wrap("<strong>", "</strong>");
		if (span.italic) wrap("<em>", "</em>");
		if (span.strikethrough) wrap("<del>", "</del>");
		if (span.highlight) wrap("<mark>", "</mark>");
		// 原始 HTML 的 style 属性由同一 DOM 计算，不能把局部颜色再次写成覆盖继承的行内声明
		if (!span.link_uri.is_empty() && !inside_html_link && !reveal_image_source)
			wrap("<a href=\"" + escape(span.link_uri) + "\">", "</a>");
		output += text + span.html_close;
		chunk.projection_sources.insert(chunk.projection_sources.end(), text_sources.begin(), text_sources.end());
		chunk.projection_sources.insert(chunk.projection_sources.end(), span.html_close.length(), point);
		if (span.html_close.to_lower().contains("</a>")) inside_html_link = false;
	}
	return register_projection_segment(std::move(chunk));
}

String MarkdownLayoutDocument::render_block(const MarkdownBlock& p_block, const MarkdownParseOptions& p_options,
	const MarkdownThemeCache& p_theme, MermaidRenderCache& p_mermaid, int32_t p_source_line_offset) {
	if (source_mapping_contexts.empty() && active_blockquote_prefixes.empty()) rendered_blockquote_prefixes.clear();
	const auto source_offset_for_context = [&](int64_t p_local_offset) {
		if (source_mapping_contexts.empty()) return p_local_offset;
		const auto& offsets = source_mapping_contexts.back().offsets;
		return p_local_offset >= 0 && p_local_offset < int64_t(offsets.size()) ? offsets[p_local_offset] : p_local_offset;
	};
	const auto source_end_for_context = [&](int64_t p_local_end) {
		if (source_mapping_contexts.empty()) return p_local_end;
		const auto& offsets = source_mapping_contexts.back().offsets;
		return p_local_end > 0 && p_local_end - 1 < int64_t(offsets.size()) ? offsets[p_local_end - 1] + 1 : p_local_end;
	};
	const auto inline_html = [&](const String& p_text) { return render_inline(p_text, p_options, p_theme, p_mermaid); };
	const auto inline_html_with_sources = [&](const String& p_text, const std::vector<int64_t>& p_source_offsets) {
		return render_inline(p_text, p_options, p_theme, p_mermaid, &p_source_offsets);
	};
	switch (p_block.type) {
		case MARKDOWN_BLOCK_PARAGRAPH:
			if (p_block.is_blockquote_empty_line) {
				int64_t insertion_offset = p_block.source_start;
				const int32_t line = p_source_line_offset + p_block.line - 1;
				if (mapping_line_starts && line >= 0 && line < static_cast<int32_t>(mapping_line_starts->size())) {
					const int64_t line_end = source_line_content_end(mapping_source, *mapping_line_starts, line);
					insertion_offset = edit_composition && composition_from >= (*mapping_line_starts)[line] && composition_from <= line_end
						? composition_from : line_end;
				}
				return "<p class=\"dockit-empty-quote-line\" style=\"display:block;min-height:1lh;margin:0;padding:0;border:0;white-space:pre\">" +
					render_blockquote_prefixes_at(insertion_offset) +
					render_empty_edit_line(insertion_offset) + "</p>";
			}
			if (p_block.is_edit_placeholder) {
				const String body = edit_composition && composition_from == p_block.source_start
					? render_empty_edit_line(p_block.source_start) : String();
				return "<p class=\"dockit-empty-edit-paragraph\" style=\"display:block;white-space:pre;min-height:1em;margin:0;padding:0;border:0\">" + body + "</p>";
			}
			return "<p>" + inline_html(p_block.text) + "</p>";
		case MARKDOWN_BLOCK_HTML: {
			if (!p_options.parse_html) return "<div style=\"white-space:pre-wrap\">" + mapped_code(p_block.text) + "</div>";
			TextProjectionSegment html_source;
			html_source.text = p_block.text;
			html_source.kind = TextProjectionKind::TEXT;
			html_source.projection_sources = resolve_sources(p_block.text);
			if (!html_source.projection_sources.empty()) {
				html_source.source_start = *std::min_element(html_source.projection_sources.begin(), html_source.projection_sources.end());
				html_source.source_end = *std::max_element(html_source.projection_sources.begin(), html_source.projection_sources.end()) + 1;
			}
			return register_projection_segment(std::move(html_source));
		}
		case MARKDOWN_BLOCK_HEADING: {
			const String tag = "h" + String::num_int64(CLAMP(p_block.level, 1, 6));
			String opening_marker;
			String closing_marker;
			int64_t marker_source_start = -1;
			int64_t closing_source_start = -1;
			int64_t body_source_start = -1;
			int64_t body_source_end = -1;
			const int32_t source_line = p_block.line - 1 + p_source_line_offset;
			if (mapping_line_starts && source_line >= 0 && source_line < int32_t(mapping_line_starts->size())) {
				const int64_t line_start = (*mapping_line_starts)[source_line];
				const int64_t next_line = source_line + 1 < int32_t(mapping_line_starts->size())
					? (*mapping_line_starts)[source_line + 1] : mapping_source.length();
				int64_t line_end = next_line;
				while (line_end > line_start && (mapping_source[line_end - 1] == '\n' || mapping_source[line_end - 1] == '\r')) --line_end;
				const String source_line_text = mapping_source.substr(line_start, line_end - line_start);
				int64_t prefix_end = 0;
				while (prefix_end < source_line_text.length() && source_line_text[prefix_end] == '#') ++prefix_end;
				if (prefix_end == p_block.level && (prefix_end == source_line_text.length() || source_line_text[prefix_end] == ' ' || source_line_text[prefix_end] == '\t')) {
					while (prefix_end < source_line_text.length() && (source_line_text[prefix_end] == ' ' || source_line_text[prefix_end] == '\t')) ++prefix_end;
					const int64_t content_at = p_block.text.is_empty() ? prefix_end : source_line_text.find(p_block.text, prefix_end);
					body_source_start = line_start + (content_at >= 0 ? content_at : prefix_end);
					body_source_end = body_source_start + (content_at >= 0 ? p_block.text.length() : 0);
					if (body_source_end > body_source_start) {
						const Ref<TextServer> server = TextServerManager::get_singleton()->get_primary_interface();
						const PackedInt32Array breaks = server.is_valid() ? server->string_get_character_breaks(p_block.text) : PackedInt32Array();
						int64_t first_grapheme_end = 1;
						for (const int32_t boundary : breaks) {
							if (boundary > 0) { first_grapheme_end = boundary; break; }
						}
						body_source_end = body_source_start + first_grapheme_end;
					}
					opening_marker = source_line_text.substr(0, prefix_end);
					marker_source_start = line_start;
					if (content_at >= 0) {
						const int64_t suffix_at = content_at + p_block.text.length();
						const String suffix = source_line_text.substr(suffix_at);
						if (suffix.strip_edges().begins_with("#")) {
							closing_marker = suffix;
							closing_source_start = line_start + suffix_at;
						}
					}
				}
			}
			const auto markers_active = [&]() {
				if (editable_mode) return false;
				const bool has_opening = marker_source_start >= 0 && !opening_marker.is_empty();
				const bool has_closing = closing_source_start >= 0 && !closing_marker.is_empty();
				if (!has_opening && !has_closing) return false;
				MarkdownEditRevealRule rule;
				rule.kind = MarkdownEditRevealRule::MARKER_PAIR;
				rule.first_start = has_opening ? marker_source_start : closing_source_start;
				rule.first_end = rule.first_start + (has_opening ? opening_marker.length() : closing_marker.length());
				if (has_opening && has_closing) {
					rule.second_start = closing_source_start;
					rule.second_end = closing_source_start + closing_marker.length();
				}
				rule.group_start = body_source_start;
				rule.group_end = body_source_end;
				return record_edit_reveal_rule(rule);
			};
			const auto mapped_marker_html = [&](const String& p_marker, int64_t p_source_start) {
				if (p_marker.is_empty() || p_source_start < 0) return String();
				TextProjectionSegment marker_chunk;
				for (int64_t i = 0; i < p_marker.length(); ++i) {
					const String encoded = escape(p_marker.substr(i, 1));
					marker_chunk.text += encoded;
					marker_chunk.projection_sources.insert(marker_chunk.projection_sources.end(), encoded.length(), p_source_start + i);
				}
				marker_chunk.kind = TextProjectionKind::HIDDEN_SOURCE;
				return register_projection_segment(std::move(marker_chunk));
			};
			const bool show_heading_markers = markers_active();
			const String visible_opening = show_heading_markers
				? mapped_marker_html(opening_marker, marker_source_start) : String();
			const String visible_closing = show_heading_markers
				? mapped_marker_html(closing_marker, closing_source_start) : String();
			String heading_body = inline_html(p_block.text);
			if (editable_mode && p_block.text.is_empty() && body_source_start >= 0)
				heading_body = render_empty_edit_line(source_offset_for_context(body_source_start));
			return "<" + tag + " id=\"" + escape(p_block.anchor) + "\">" + visible_opening + heading_body +
				visible_closing + "</" + tag + ">";
		}
		case MARKDOWN_BLOCK_TABLE: {
			MarkdownParseOptions cell_options = p_options;
			cell_options.parse_table_line_breaks = editable_mode;
			String html = "<table>";
			for (int row = 0; row < int(p_block.rows.size()); ++row) {
				if (row == 0) html += p_block.header_rows > 0 ? "<thead>" : "<tbody>";
				if (row == p_block.header_rows && row > 0) html += "</thead><tbody>";
				html += "<tr>";
				for (int col = 0; col < p_block.columns; ++col) {
					const String tag = row < p_block.header_rows ? "th" : "td";
					const int alignment = col < int(p_block.column_alignments.size()) ? p_block.column_alignments[col] : 0;
					html += "<" + tag + " align=\"" + String(alignment == 1 ? "center" : alignment == 2 ? "right" : "left") + "\">";
					if (col < p_block.rows[row].size()) {
						std::vector<int64_t> offsets;
						if (row < int(p_block.table_cell_sources.size()) && col < int(p_block.table_cell_sources[row].size())) {
							const MarkdownTableCellSource& source = p_block.table_cell_sources[row][col];
							if (!source_mapping_contexts.empty() && source.start >= 0 && source.end <= int64_t(source_mapping_contexts.back().offsets.size())) {
								const auto& mapped = source_mapping_contexts.back().offsets;
								offsets.insert(offsets.end(), mapped.begin() + source.start, mapped.begin() + source.end);
							}
							else for (int64_t offset = source.start; offset < source.end; ++offset) offsets.push_back(offset);
						}
						if (offsets.size() == size_t(p_block.rows[row][col].length()))
							html += render_inline(p_block.rows[row][col], cell_options, p_theme, p_mermaid, &offsets);
						else html += render_inline(p_block.rows[row][col], cell_options, p_theme, p_mermaid);
					}
					html += "</" + tag + ">";
				}
				html += "</tr>";
			}
			return html + (int(p_block.rows.size()) <= p_block.header_rows ? "</thead>" : "</tbody>") + "</table>";
		}
		case MARKDOWN_BLOCK_THEMATIC_BREAK: return "<hr>";
		case MARKDOWN_BLOCK_CODE: {
			if (p_options.parse_mermaid && p_block.argument == "mermaid") {
				const auto cached = p_mermaid.get_result(p_block.text);
				if (cached && cached->texture.is_valid()) {
					const String key = "res://__dockit_runtime/mermaid-" + String::num_uint64(p_block.text.hash()) + ".png";
					cached->texture->set_meta("_dockit_copy_text", p_block.text);
					textures[key] = cached->texture;
					return "<figure><img src=\"" + key + "\" alt=\"" + escape(p_block.text) + "\"></figure>";
				}
			}
			const std::vector<int64_t>* code_offsets = p_block.code_source_offsets_absolute ? &p_block.code_text_source_offsets : nullptr;
			const bool empty_fenced_code = p_block.text.is_empty() && p_block.is_fenced_code && p_block.code_content_start >= 0;
			const int64_t empty_source_offset = empty_fenced_code && p_block.code_source_offsets_absolute
				? p_block.code_content_start : -1;
			if (empty_fenced_code) {
				if (edit_composition && composition_from == empty_source_offset)
					return "<pre><code class=\"language-" + escape(p_block.argument) + "\">" + render_empty_edit_line(empty_source_offset) + "</code></pre>";
				String insertion_point;
				if (empty_source_offset >= 0) {
					TextProjectionSegment insertion;
					insertion.source_start = empty_source_offset;
					insertion.source_end = empty_source_offset;
					insertion.kind = TextProjectionKind::EMPTY_INSERTION_POINT;
					insertion_point = register_projection_segment(std::move(insertion));
				}
				return "<pre><code class=\"language-" + escape(p_block.argument) + "\">" +
					render_blockquote_prefixes_at(empty_source_offset) +
				"<span class=\"dockit-empty-code-line\" aria-hidden=\"true\" style=\"display:inline-block;width:1px;height:1lh;line-height:1lh;vertical-align:top\"></span>" +
					insertion_point + "</code></pre>";
			}
			String code_body = mapped_code(p_block.text, code_offsets, empty_source_offset);
			// pre 末尾的换行不会自行形成可导航的空行，需要保留无字符的行框和源码插入点
			if (editable_mode && p_block.text.ends_with("\n") && code_offsets && !code_offsets->empty()) {
				code_body += render_empty_edit_line(code_offsets->back() + 1);
			}
			return "<pre><code class=\"language-" + escape(p_block.argument) + "\">" + code_body + "</code></pre>";
		}
		case MARKDOWN_BLOCK_LATEX: {
			if (p_options.literal_extensions) return "<div style=\"white-space:pre-wrap\">" + mapped_code(p_block.text) + "</div>";
			const String key = "res://__dockit_runtime/display-formula-" + String::num_uint64(p_block.argument.hash()) + ".png";
			Ref<MarkdownFormulaTexture> texture;
			texture.instantiate();
			if (texture->configure(p_block.argument, p_theme.font_size.text, p_theme.color.text, true) != OK)
				return "<pre>" + escape(p_block.text) + "</pre>";
			textures[key] = texture;
			return "<div class=\"dockit-display-math\"><img class=\"dockit-display-formula\" src=\"" + key + "\" alt=\"" + escape(p_block.text) + "\"></div>";
		}
		case MARKDOWN_BLOCK_BLOCKQUOTE: {
			String html = "<blockquote>";
			const auto children = p_block.children.empty() ? parse_markdown_document(p_block.text, nullptr, INT_MAX, p_options).blocks : p_block.children;
			const int32_t child_line_offset = p_source_line_offset + p_block.line - 1;
			const size_t prefix_count = active_blockquote_prefixes.size();
			for (const MarkdownBlockQuoteLineSource& line : p_block.blockquote_lines) {
				MarkdownEditRevealRule rule;
				rule.kind = MarkdownEditRevealRule::LINE_PREFIX;
				rule.first_start = line.prefix_start;
				rule.first_end = line.line_end;
				record_edit_reveal_rule(rule);
				active_blockquote_prefixes.push_back(line);
			}
			const bool has_source_context = p_block.text_source_offsets.size() == size_t(p_block.text.length());
			if (has_source_context) {
				source_mapping_contexts.push_back({ p_block.text, p_block.text_source_offsets, 0 });
			}
			for (const auto& child : children) html += render_block(child, p_options, p_theme, p_mermaid, child_line_offset);
			if (has_source_context) source_mapping_contexts.pop_back();
			active_blockquote_prefixes.resize(prefix_count);
			return html + "</blockquote>";
		}
		case MARKDOWN_BLOCK_ORDERED_LIST:
		case MARKDOWN_BLOCK_UNORDERED_LIST:
		case MARKDOWN_BLOCK_TASK_LIST: {
			const bool task_list = p_block.type == MARKDOWN_BLOCK_TASK_LIST;
			const String tag = p_block.type == MARKDOWN_BLOCK_ORDERED_LIST ? "ol" : "ul";
			String html = "<" + tag + (task_list ? " class=\"dockit-task-list\" style=\"padding-left:" +
				String::num_int64(std::max(1, p_block.indent + 1) * p_theme.constant.list_indent) + "px\"" : "") +
				" start=\"" + String::num_int64(p_block.list_start) + "\">";
			const auto source_item_html = [&](int32_t p_start_line, int32_t p_end_line) {
				p_start_line += p_source_line_offset;
				p_end_line += p_source_line_offset;
				if (!mapping_line_starts || p_start_line < 0 || p_start_line >= int32_t(mapping_line_starts->size())) return String();
				const int32_t last_line = std::max(p_start_line, p_end_line - 1);
				const int64_t source_start = (*mapping_line_starts)[p_start_line];
				int64_t source_coverage_end = last_line + 1 < int32_t(mapping_line_starts->size())
					? (*mapping_line_starts)[last_line + 1] : mapping_source.length();
				source_coverage_end = CLAMP<int64_t>(source_coverage_end, source_start, mapping_source.length());
				int64_t source_text_end = source_coverage_end;
				while (source_text_end > source_start && (mapping_source[source_text_end - 1] == '\n' || mapping_source[source_text_end - 1] == '\r')) --source_text_end;
				MarkdownEditRevealRule rule;
				rule.kind = MarkdownEditRevealRule::LIST_ITEM;
				rule.first_start = source_start;
				rule.first_end = source_text_end;
				rule.second_end = source_coverage_end;
				const bool active = !editable_mode && record_edit_reveal_rule(rule);
				if (!active || source_text_end <= source_start) return String();

				int64_t first_line_end = p_start_line + 1 < int32_t(mapping_line_starts->size())
					? (*mapping_line_starts)[p_start_line + 1] : mapping_source.length();
				while (first_line_end > source_start && (mapping_source[first_line_end - 1] == '\n' || mapping_source[first_line_end - 1] == '\r')) --first_line_end;
				int64_t marker_end = 0;
				while (marker_end < first_line_end - source_start &&
					(mapping_source[source_start + marker_end] == ' ' || mapping_source[source_start + marker_end] == '\t')) ++marker_end;
				if (marker_end < first_line_end - source_start &&
					(mapping_source[source_start + marker_end] == '-' || mapping_source[source_start + marker_end] == '+' || mapping_source[source_start + marker_end] == '*')) {
					++marker_end;
				}
				else {
					const int64_t digits_start = marker_end;
					while (marker_end < first_line_end - source_start && mapping_source[source_start + marker_end] >= '0' && mapping_source[source_start + marker_end] <= '9') ++marker_end;
					if (marker_end == digits_start || marker_end >= first_line_end - source_start ||
						(mapping_source[source_start + marker_end] != '.' && mapping_source[source_start + marker_end] != ')')) marker_end = 0;
					else ++marker_end;
				}
				if (marker_end > 0) {
					while (marker_end < first_line_end - source_start &&
						(mapping_source[source_start + marker_end] == ' ' || mapping_source[source_start + marker_end] == '\t')) ++marker_end;
					if (task_list && marker_end + 3 < first_line_end - source_start && mapping_source[source_start + marker_end] == '[' &&
						(mapping_source[source_start + marker_end + 1] == ' ' || mapping_source[source_start + marker_end + 1] == 'x' || mapping_source[source_start + marker_end + 1] == 'X') &&
						mapping_source[source_start + marker_end + 2] == ']' &&
						(mapping_source[source_start + marker_end + 3] == ' ' || mapping_source[source_start + marker_end + 3] == '\t')) {
						marker_end += 4;
					}
				}

				const auto mapped_source_segment = [&](int64_t p_begin, int64_t p_end, bool p_add_caret_anchor) {
					TextProjectionSegment chunk;
					for (int64_t i = p_begin; i < p_end; ++i) {
						const String encoded = escape(mapping_source.substr(i, 1));
						chunk.text += encoded;
						chunk.projection_sources.insert(chunk.projection_sources.end(), encoded.length(), i);
					}
					if (p_add_caret_anchor) {
						chunk.text += String::chr(0x200b);
						chunk.projection_sources.push_back(p_end);
					}
					chunk.source_start = p_begin;
					chunk.source_end = p_end;
					chunk.kind = TextProjectionKind::HIDDEN_SOURCE;
					return register_projection_segment(std::move(chunk));
				};
				String marker_html;
				if (marker_end > 0) {
					marker_html = "<span style=\"position:absolute;right:100%;top:0;white-space:pre;line-height:inherit;user-select:text;\">" +
						mapped_source_segment(source_start, source_start + marker_end, false) + "</span>";
				}
			const String source_text = mapped_source_segment(source_start + marker_end, source_text_end, true);
				mapping_cursor = source_coverage_end;
				return "<p>" + marker_html + "<span class=\"dockit-source-edit\" style=\"white-space:pre-wrap;overflow-wrap:anywhere;line-height:inherit;user-select:text;\">" + source_text + "</span></p>";
			};
			if (!p_block.list_items.empty()) {
				for (const auto& item : p_block.list_items) {
					const int32_t item_source_line = p_source_line_offset + item.line - 1;
					const auto nested_list = std::find_if(item.children.begin(), item.children.end(), [](const MarkdownBlock& p_child) {
						return p_child.type == MARKDOWN_BLOCK_ORDERED_LIST || p_child.type == MARKDOWN_BLOCK_UNORDERED_LIST ||
							p_child.type == MARKDOWN_BLOCK_TASK_LIST;
					});
					const bool has_nested_list = nested_list != item.children.end() && nested_list->line > 1;
					const int32_t source_end_line = has_nested_list
						? item.line - 1 + nested_list->line - 1 : item.end_line;
					const String source = source_item_html(item.line - 1, source_end_line);
					html += task_list ? "<li class=\"dockit-task-item\"" : "<li";
					if (!source.is_empty()) html += " style=\"list-style:none;position:relative;\"";
					html += ">";
					if (!source.is_empty()) {
						html += source;
						if (has_nested_list) {
							for (const auto& child : item.children) {
								if (child.line < nested_list->line) continue;
								html += render_block(child, p_options, p_theme, p_mermaid, item_source_line);
							}
						}
						html += "</li>";
						continue;
					}
					if (task_list) html += task_marker_html(item.checked, p_theme, textures);
					if (editable_mode && mapping_line_starts) {
						const int32_t line = p_source_line_offset + item.line - 1;
						if (line >= 0 && line < static_cast<int32_t>(mapping_line_starts->size())) {
							const int64_t source_start = (*mapping_line_starts)[line];
						const int64_t source_end = source_line_content_end(mapping_source, *mapping_line_starts, line);
						const int64_t body_start = list_item_body_offset(mapping_source, source_start, source_end, task_list);
						if (body_start == source_end) html += render_empty_edit_line(source_offset_for_context(body_start));
						}
					}
					for (const auto& child : item.children) html += render_block(child, p_options, p_theme, p_mermaid, item_source_line);
					html += "</li>";
				}
			}
			else {
				for (int i = 0; i < p_block.items.size(); ++i) {
					const String source = source_item_html(p_block.line - 1 + i, p_block.line + i);
					html += task_list ? "<li class=\"dockit-task-item\"" : "<li";
					if (!source.is_empty()) html += " style=\"list-style:none;position:relative;\"";
					html += ">";
					if (!source.is_empty()) {
						html += source + String("</li>");
						continue;
					}
					if (task_list) html += task_marker_html(i < int(p_block.task_checked.size()) && p_block.task_checked[i], p_theme, textures);
					if (editable_mode && p_block.items[i].is_empty() && mapping_line_starts) {
						const int32_t line = p_source_line_offset + p_block.line - 1 + i;
						if (line >= 0 && line < static_cast<int32_t>(mapping_line_starts->size())) {
							const int64_t source_start = (*mapping_line_starts)[line];
							const int64_t source_end = source_line_content_end(mapping_source, *mapping_line_starts, line);
							const int64_t body_start = list_item_body_offset(mapping_source, source_start, source_end, task_list);
							if (body_start == source_end) html += render_empty_edit_line(source_offset_for_context(body_start));
						}
					}
					else html += inline_html(p_block.items[i]);
					html += "</li>";
				}
			}
			return html + "</" + tag + ">";
		}
		case MARKDOWN_BLOCK_FOOTNOTES: {
			String html = "<ol class=\"dockit-footnotes\">";
			const auto definition_is_source_active = [&](const MarkdownFootnoteDefinition& p_definition) {
				if (p_definition.source_start < 0 || p_definition.source_end < p_definition.source_start) return false;
				MarkdownEditRevealRule rule;
				rule.kind = MarkdownEditRevealRule::RANGE;
				rule.first_start = source_offset_for_context(p_definition.source_start);
				rule.first_end = source_end_for_context(p_definition.source_end);
				return record_edit_reveal_rule(rule);
			};
			const auto append_definition = [&](const MarkdownFootnoteDefinition& p_definition, int p_number, bool p_has_reference) {
				const int64_t source_start = CLAMP<int64_t>(source_offset_for_context(p_definition.source_start), 0, mapping_source.length());
				const int64_t source_end = CLAMP<int64_t>(source_end_for_context(p_definition.source_end), source_start, mapping_source.length());
				const bool source_active = definition_is_source_active(p_definition);
				if (!p_has_reference && !source_active) return;
				html += "<li id=\"dockit-note-" + escape(p_definition.id) + "\">";
				if (source_active) {
					TextProjectionSegment source_chunk;
					std::vector<int64_t> sources;
					for (int64_t source_offset = source_start; source_offset < source_end; ++source_offset) sources.push_back(source_offset);
					append_composition_text(source_chunk.text, source_chunk.projection_sources,
						mapping_source.substr(source_start, source_end - source_start), sources, source_start);
					source_chunk.text += String::chr(0x200b);
					source_chunk.projection_sources.push_back(source_end);
					source_chunk.source_start = source_start;
					source_chunk.source_end = source_end;
					source_chunk.kind = TextProjectionKind::HIDDEN_SOURCE;
					html += "<span class=\"dockit-source-edit\" style=\"display:block;white-space:pre-wrap;overflow-wrap:anywhere;min-height:1em;line-height:inherit;user-select:text;\">" +
						register_projection_segment(std::move(source_chunk)) + "</span></li>";
					return;
				}
				if (p_has_reference) {
					TextProjectionSegment backref_chunk;
					backref_chunk.text = "<a class=\"dockit-footnote-backref\" href=\"#dockit-ref-" + escape(p_definition.id) + "\">" + String::num_int64(p_number) + ".</a> ";
					backref_chunk.source_start = p_definition.marker_start >= 0
						? source_offset_for_context(p_definition.marker_start) : source_start;
					backref_chunk.source_end = backref_chunk.source_start;
					backref_chunk.projection_sources.assign(backref_chunk.text.length(), backref_chunk.source_start);
					backref_chunk.kind = TextProjectionKind::OBJECT;
					html += register_projection_segment(std::move(backref_chunk));
				}
				mapping_cursor = source_start;
				std::vector<int64_t> definition_offsets;
				definition_offsets.reserve(p_definition.text_source_offsets.size());
				for (const int64_t offset : p_definition.text_source_offsets) definition_offsets.push_back(source_offset_for_context(offset));
				html += inline_html_with_sources(p_definition.text, definition_offsets) + "</li>";
				mapping_cursor = source_end;
			};
			for (int number = 1; number <= footnotes.size(); ++number) {
				for (const auto& definition : p_block.footnotes) {
					if (footnotes.has(definition.id) && footnotes[definition.id] == number) append_definition(definition, number, true);
				}
			}
			for (const auto& definition : p_block.footnotes) {
				if (!footnotes.has(definition.id)) append_definition(definition, 0, false);
			}
			return html + "</ol>";
		}
		case MARKDOWN_BLOCK_IMAGE:
		default: return "<p>" + inline_html(p_block.text) + "</p>";
	}
}

Error MarkdownLayoutDocument::update(const std::vector<MarkdownBlock>& p_blocks, const String& p_source,
	const std::vector<int64_t>& p_line_starts,
	const MarkdownParseOptions& p_options,
	const MarkdownThemeCache& p_theme, Control* p_owner, MermaidRenderCache& p_mermaid,
	const Vector2i& p_viewport, const String& p_base, const Ref<CSSStyleSheet>& p_stylesheet) {
	mapping_line_starts = &p_line_starts;
	mapping_source = p_source;
	composition_inserted = false;
	// 结构和语法读取已提交源码，临时显示文本只用于最终字符映射和光标定位
	String display_source = p_source;
	std::vector<int64_t> display_line_starts;
	if (edit_composition) {
		display_source = p_source.substr(0, composition_from) + edit_composition->preedit + p_source.substr(composition_to);
		display_line_starts.push_back(0);
		for (int64_t i = 0; i < display_source.length(); ++i) if (display_source[i] == '\n') display_line_starts.push_back(i + 1);
	}
	const MarkdownLabel* markdown_label = Object::cast_to<MarkdownLabel>(p_owner);
	editable_mode = markdown_label != nullptr && markdown_label->is_editable();
	editable_blank_lines.clear();
	if (editable_mode && !p_line_starts.empty()) {
		std::vector<bool> code_lines(p_line_starts.size(), false);
		for (const MarkdownBlock& block : p_blocks) {
			if (block.type != MARKDOWN_BLOCK_CODE) continue;
			const int32_t first = std::clamp(block.line - 1, 0, static_cast<int32_t>(code_lines.size()) - 1);
			const int32_t last = std::clamp(std::max(first, block.end_line - 1), first, static_cast<int32_t>(code_lines.size()) - 1);
			for (int32_t line = first; line <= last; ++line) code_lines[line] = true;
		}
		for (int32_t line = 0; line < static_cast<int32_t>(p_line_starts.size()); ++line) {
			if (code_lines[line]) continue;
			const int64_t start = p_line_starts[line];
			const int64_t end = line + 1 < static_cast<int32_t>(p_line_starts.size())
				? p_line_starts[line + 1] - 1 : p_source.length();
			if (p_source.substr(start, std::max<int64_t>(0, end - start)).strip_edges().is_empty())
				editable_blank_lines.push_back({ start, end });
		}
	}
	Dictionary theme_textures;
	String css = theme_stylesheet(p_theme, theme_textures);
	if (const auto* label = Object::cast_to<MarkdownLabel>(p_owner)) {
		if (label->get_autowrap_mode() == TextServer::AUTOWRAP_OFF) css += "body{white-space:nowrap;}";
		else if (label->get_autowrap_mode() == TextServer::AUTOWRAP_ARBITRARY) css += "body{word-break:break-all;}";
	}
	const String author = p_stylesheet.is_valid() ? p_stylesheet->get_css_text() : String();
	const String stylesheet_path = p_stylesheet.is_valid() ? p_stylesheet->get_source_path() : String();
	const uint64_t checked_icon_id = p_theme.icon.task_checked.is_valid() ? uint64_t(p_theme.icon.task_checked->get_instance_id()) : 0;
	const uint64_t unchecked_icon_id = p_theme.icon.task_unchecked.is_valid() ? uint64_t(p_theme.icon.task_unchecked->get_instance_id()) : 0;
	const bool reset = needs_reset || layout.is_null() || theme_css != css || resource_base != p_base || author_css != author ||
		task_checked_icon_id != checked_icon_id || task_unchecked_icon_id != unchecked_icon_id;
	const bool viewport_changed = !has_last_viewport_size || last_viewport_size != p_viewport;
	std::vector<MarkdownSourceBlock> previous_blocks = std::move(source_blocks);
	if (reset) { textures.clear(); previous_blocks.clear(); footnotes.clear(); source_open_attributes.clear(); }
	if (reset || viewport_changed) {
		source_lines.clear();
		visual_source_lines.clear();
	}
	textures.merge(theme_textures, true);
	const std::vector<int64_t>& line_starts = p_line_starts;
	std::vector<MarkdownSourceBlock> blocks;
	rebuilt_nodes = 0;
	retained_nodes = 0;
	const uint32_t render_options = uint32_t(p_options.parse_latex) | (uint32_t(p_options.parse_gfm) << 1) |
		(uint32_t(p_options.parse_html) << 2) | (uint32_t(p_options.parse_mermaid) << 3) | (uint32_t(p_options.soft_break_as_line_break) << 4) | (uint32_t(p_options.literal_extensions) << 5);
	std::vector<std::vector<String>> block_references(p_blocks.size());
	HashMap<String, int32_t> current_footnotes;
	if (p_source.contains("[^")) {
		for (size_t i = 0; i < p_blocks.size(); ++i) {
			auto& references = block_references[i];
			if (i < previous_blocks.size() && previous_blocks[i].content_hash == compute_block_hash(p_blocks[i]) && previous_render_options == render_options)
				references = previous_blocks[i].footnote_references;
			else {
				const auto collect_inline = [&](const String& p_text) {
					for (const auto& span : parse_inline_spans(p_text, p_options).spans)
						if (span.footnote_ref) references.push_back(span.footnote_id);
				};
				std::function<void(const MarkdownBlock&)> collect = [&](const MarkdownBlock& p_block) {
					if (p_block.type == MARKDOWN_BLOCK_CODE || p_block.type == MARKDOWN_BLOCK_LATEX ||
						p_block.type == MARKDOWN_BLOCK_HTML || p_block.type == MARKDOWN_BLOCK_FOOTNOTES) return;
					if (!p_block.rows.empty()) for (const auto& row : p_block.rows) for (const String& cell : row) collect_inline(cell);
					else if (!p_block.list_items.empty()) for (const auto& item : p_block.list_items) for (const auto& child : item.children) collect(child);
					else if (!p_block.children.empty()) for (const auto& child : p_block.children) collect(child);
					else if (!p_block.items.is_empty()) for (const String& item : p_block.items) collect_inline(item);
					else collect_inline(p_block.text);
				};
				collect(p_blocks[i]);
			}
			for (const auto& id : references) if (!current_footnotes.has(id)) current_footnotes[id] = current_footnotes.size() + 1;
		}
	}
	bool footnotes_changed = current_footnotes.size() != footnotes.size();
	for (const auto& entry : current_footnotes) {
		if (!footnotes.has(entry.key) || footnotes[entry.key] != entry.value) footnotes_changed = true;
	}
	footnotes = std::move(current_footnotes);
	for (size_t i = 0; i < p_blocks.size(); ++i) {
		MarkdownSourceBlock block;
		block.type = p_blocks[i].type;
		block.level = p_blocks[i].level;
		block.direct_code_editing = p_blocks[i].type == MARKDOWN_BLOCK_CODE && p_blocks[i].is_fenced_code &&
			p_blocks[i].code_source_offsets_absolute;
		block.empty_edit_placeholder = p_blocks[i].is_edit_placeholder;
		if (i < previous_blocks.size()) {
			block.rendered_source_start = previous_blocks[i].rendered_source_start;
			block.rendered_source_end = previous_blocks[i].rendered_source_end;
		}
		if (block.empty_edit_placeholder) {
			block.editable_source_offset = p_blocks[i].source_start;
		}
		if (block.direct_code_editing && p_blocks[i].text.is_empty()) {
			block.editable_source_offset = p_blocks[i].code_content_start;
		}
		block.line = MAX(0, p_blocks[i].line - (p_blocks[i].type == MARKDOWN_BLOCK_FOOTNOTES ? 0 : 1));
		block.footnotes = p_blocks[i].footnotes;
		block.footnote_references = std::move(block_references[i]);
		const int32_t next_source_line = i + 1 < p_blocks.size()
			? MAX(0, p_blocks[i + 1].line - (p_blocks[i + 1].type == MARKDOWN_BLOCK_FOOTNOTES ? 0 : 1))
			: static_cast<int32_t>(line_starts.size()) - 1;
		const int32_t source_end_line = i + 1 < p_blocks.size()
			? CLAMP(next_source_line, block.line, static_cast<int32_t>(line_starts.size()) - 1)
			: static_cast<int32_t>(line_starts.size()) - 1;
		block.end_line = std::max(block.line, source_end_line - 1);
		if (block.type == MARKDOWN_BLOCK_FOOTNOTES && !block.footnotes.empty()) {
			block.line = block.footnotes.front().line;
			block.end_line = block.footnotes.front().end_line;
			for (const MarkdownFootnoteDefinition& definition : block.footnotes) {
				block.line = std::min(block.line, definition.line);
				block.end_line = std::max(block.end_line, definition.end_line);
			}
		}
		const int32_t bounded_start_line = CLAMP(block.line, 0, static_cast<int32_t>(line_starts.size()) - 1);
		block.source_start = i == 0 ? 0 : line_starts[bounded_start_line];
		block.source_end = i + 1 < p_blocks.size()
			? line_starts[std::max(bounded_start_line, source_end_line)]
			: p_source.length();
		if (p_blocks[i].source_start >= 0 && p_blocks[i].source_end >= p_blocks[i].source_start) {
			block.source_start = p_blocks[i].source_start;
			block.source_end = p_blocks[i].source_end;
		}
		if (block.type == MARKDOWN_BLOCK_FOOTNOTES && !block.footnotes.empty()) {
			block.source_start = block.footnotes.front().source_start;
			block.source_end = block.footnotes.front().source_end;
			for (const MarkdownFootnoteDefinition& definition : block.footnotes) {
				if (definition.source_start >= 0) block.source_start = std::min(block.source_start, definition.source_start);
				if (definition.source_end >= 0) block.source_end = std::max(block.source_end, definition.source_end);
			}
		}
		block.content_hash = compute_block_hash(p_blocks[i]);
		// 语义相同的空列表也可能改变源码锚点，例如从 `-` 输入成 `- `
		const int64_t source_hash_start = CLAMP<int64_t>(block.source_start, 0, p_source.length());
		const int64_t source_hash_end = CLAMP<int64_t>(block.source_end, source_hash_start, p_source.length());
		block.source_text_hash = contains_list_block(p_blocks[i])
			? p_source.substr(source_hash_start, source_hash_end - source_hash_start).hash() : 0;
		block.committed_source_start = block.source_start;
		const int32_t last_block_line = std::clamp(p_blocks[i].end_line - 1, 0, static_cast<int32_t>(line_starts.size()) - 1);
		const int64_t physical_end = source_line_content_end(p_source, line_starts, last_block_line);
		block.composition_affected = edit_composition && block.source_start <= composition_to &&
			std::max(block.source_end, physical_end) >= composition_from;
		if (block.composition_affected) block.source_end = std::max(block.source_end, physical_end);
		if (block.empty_edit_placeholder) block.content_hash ^= UINT64_C(0x6d4e2a1b9c8375f0) ^ uint64_t(block.editable_source_offset);
		block.source_expanded = block_source_expanded(block, i, p_blocks.size(), edit_selection);
		if (block.source_expanded) block.content_hash ^= p_source.substr(block.source_start, block.source_end - block.source_start).hash() ^ UINT64_C(0x9f6533a714ba2291);
		const bool source_match = !block.composition_affected && !footnotes_changed && i < previous_blocks.size() && !previous_blocks[i].composition_affected &&
			previous_blocks[i].content_hash == block.content_hash && previous_blocks[i].source_expanded == block.source_expanded &&
			previous_blocks[i].source_text_hash == block.source_text_hash && previous_blocks[i].type == block.type &&
			previous_render_options == render_options;
		if (source_match) {
			block.edit_reveal_rules = std::move(previous_blocks[i].edit_reveal_rules);
			const int64_t delta = block.committed_source_start - previous_blocks[i].committed_source_start;
			if (delta != 0) {
				for (MarkdownEditRevealRule& rule : block.edit_reveal_rules) {
					if (rule.first_start >= 0) rule.first_start += delta;
					if (rule.first_end >= 0) rule.first_end += delta;
					if (rule.kind == MarkdownEditRevealRule::MARKER_PAIR) {
						if (rule.second_start >= 0) rule.second_start += delta;
						if (rule.second_end >= 0) rule.second_end += delta;
						if (rule.group_start >= 0) rule.group_start += delta;
						if (rule.group_end >= 0) rule.group_end += delta;
					}
					else if (rule.kind == MarkdownEditRevealRule::LIST_ITEM && rule.second_end >= 0) rule.second_end += delta;
				}
			}
			uint64_t projection_hash = UINT64_C(0xcbf29ce484222325);
			for (const MarkdownEditRevealRule& rule : block.edit_reveal_rules) {
				projection_hash = (projection_hash ^ uint64_t(edit_reveal_rule_active(rule, edit_selection, false))) * UINT64_C(0x100000001b3);
			}
			block.edit_projection_hash = projection_hash;
		}
		const bool reusable = source_match && previous_blocks[i].edit_projection_hash == block.edit_projection_hash &&
			!(p_options.parse_mermaid && p_blocks[i].type == MARKDOWN_BLOCK_CODE);
		if (reusable) {
			block.html = std::move(previous_blocks[i].html);
			block.html_sources = std::move(previous_blocks[i].html_sources);
			block.projection_segments = std::move(previous_blocks[i].projection_segments);
			block.inline_images = std::move(previous_blocks[i].inline_images);
			const int64_t delta = block.source_start - previous_blocks[i].source_start;
			if (delta != 0) {
				for (auto& offset : block.html_sources) if (offset >= 0) offset += delta;
				for (TextProjectionSegment& segment : block.projection_segments) {
					if (segment.source_start >= 0) segment.source_start += delta;
					if (segment.source_end >= 0) segment.source_end += delta;
					for (int64_t& offset : segment.projection_sources) if (offset >= 0) offset += delta;
				}
				for (auto& image : block.inline_images) {
					if (image.source_start >= 0) image.source_start += delta;
					if (image.source_end >= 0) image.source_end += delta;
					image.bounds = {};
				}
			}
		}
		else {
			mapping_source = p_source;
			mapping_cursor = block.source_start;
			generated_chunks.clear();
			generated_inline_images.clear();
			block.edit_reveal_rules.clear();
			if (block.source_expanded) {
				const String tag = p_blocks[i].type == MARKDOWN_BLOCK_HEADING ? "h" + String::num_int64(p_blocks[i].level) : "div";
				const String original = p_source.substr(block.source_start, block.source_end - block.source_start);
				TextProjectionSegment chunk;
				std::vector<int64_t> sources;
				for (int64_t n = 0; n < original.length(); ++n) sources.push_back(block.source_start + n);
				append_composition_text(chunk.text, chunk.projection_sources, original, sources, block.source_start);
				chunk.text += String::chr(0x200b);
				chunk.projection_sources.push_back(block.source_end);
				chunk.source_start = block.source_start;
				chunk.source_end = block.source_end;
				chunk.kind = TextProjectionKind::HIDDEN_SOURCE;
				block.html = "<" + tag + " class=\"dockit-source-edit\" style=\"white-space:pre-wrap;overflow-wrap:anywhere;min-height:1em;user-select:text;\">" +
					register_projection_segment(std::move(chunk)) + "</" + tag + ">";
			}
			else {
				collecting_edit_reveal_rules = &block.edit_reveal_rules;
				block.html = render_block(p_blocks[i], p_options, p_theme, p_mermaid);
				collecting_edit_reveal_rules = nullptr;
			}
			uint64_t projection_hash = UINT64_C(0xcbf29ce484222325);
			for (const MarkdownEditRevealRule& rule : block.edit_reveal_rules) {
				projection_hash = (projection_hash ^ uint64_t(edit_reveal_rule_active(rule, edit_selection, false))) * UINT64_C(0x100000001b3);
			}
			block.edit_projection_hash = projection_hash;
			block.inline_images = std::move(generated_inline_images);
			block.html_sources.assign(block.html.length(), block.source_start);
			resolve_projection_segments(block.html, block.source_start, block.html_sources, block.projection_segments);
			if (block.empty_edit_placeholder || (block.direct_code_editing && p_blocks[i].text.is_empty())) {
				TextProjectionSegment insertion;
				insertion.source_start = block.editable_source_offset;
				insertion.source_end = block.editable_source_offset;
				insertion.kind = TextProjectionKind::EMPTY_INSERTION_POINT;
				block.projection_segments.push_back(std::move(insertion));
			}
			for (const MarkdownSourceInlineImage& image : block.inline_images) {
				TextProjectionSegment object;
				object.source_start = image.source_start;
				object.source_end = image.source_end;
				object.kind = TextProjectionKind::OBJECT;
				block.projection_segments.push_back(std::move(object));
			}
		}
		if (reusable) {
			block.id = previous_blocks[i].id;
			block.element = std::move(previous_blocks[i].element);
			block.nodes = std::move(previous_blocks[i].nodes);
			block.source_nodes = std::move(previous_blocks[i].source_nodes);
			block.text_sources = std::move(previous_blocks[i].text_sources);
			const int64_t delta = block.source_start - previous_blocks[i].source_start;
			if (delta != 0) for (auto& text : block.text_sources) for (auto& offset : text.offsets) if (offset >= 0) offset += delta;
			block.bounds = previous_blocks[i].bounds;
		}
		else block.id = next_id++;
		if (edit_composition) {
			for (auto& offset : block.html_sources) offset = composition_display_offset(offset, true);
			for (auto& segment : block.projection_segments) {
				segment.source_start = composition_display_offset(segment.source_start);
				segment.source_end = composition_display_offset(segment.source_end, true);
				for (auto& offset : segment.projection_sources) offset = composition_display_offset(offset, true);
			}
			for (auto& text : block.text_sources) for (auto& offset : text.offsets) offset = composition_display_offset(offset, true);
			for (auto& image : block.inline_images) {
				image.source_start = composition_display_offset(image.source_start);
				image.source_end = composition_display_offset(image.source_end, true);
			}
			block.source_start = composition_display_offset(block.source_start);
			block.source_end = composition_display_offset(block.source_end, true);
			block.editable_source_offset = composition_display_offset(block.editable_source_offset);
			block.line = source_line_at(display_line_starts, block.source_start);
			block.end_line = source_line_at(display_line_starts, block.source_end);
		}
		blocks.push_back(std::move(block));
	}
	int32_t source_map_prefix_blocks = 0;
	if (!reset && !viewport_changed) {
		const size_t limit = std::min(previous_blocks.size(), blocks.size());
		while (source_map_prefix_blocks < static_cast<int32_t>(limit)) {
			const MarkdownSourceBlock& previous = previous_blocks[source_map_prefix_blocks];
			const MarkdownSourceBlock& current = blocks[source_map_prefix_blocks];
			if (previous.id != current.id || previous.content_hash != current.content_hash || previous.type != current.type || previous.line != current.line ||
				previous.end_line != current.end_line || previous.source_start != current.source_start ||
			previous.source_end != current.source_end || previous.empty_edit_placeholder != current.empty_edit_placeholder) break;
			++source_map_prefix_blocks;
		}
	}
	// 文本更新保留缓存，但只让当前文档与主题继续持有运行时纹理
	Dictionary active_textures = theme_textures.duplicate();
	for (const auto& block : blocks) {
		int64_t at = 0;
		while ((at = block.html.find("res://__dockit_runtime/", at)) >= 0) {
			const int64_t end = block.html.find("\"", at);
			if (end < 0) break;
			const String uri = block.html.substr(at, end - at);
			if (textures.has(uri)) active_textures[uri] = textures[uri];
			at = end + 1;
		}
	}
	textures = active_textures;
	// 全文 CSS 与 HTML 片段共用一个 DOM，源码标识仅保存在宿主表中
	if (reset) {
		if (layout.is_null()) layout.instantiate();
		HTMLFontConfig fonts{p_theme.font.text, p_theme.font.bold, p_theme.font.italic, p_theme.font.bold_italic, p_theme.font.code, p_theme.font.code_block};
		fonts.named_fonts["dockit-table-header"] = p_theme.font.table_header;
		fonts.named_fonts["dockit-table-cell"] = p_theme.font.table_cell;
		fonts.named_fonts["dockit-footnote-text"] = p_theme.font.footnote_text;
		fonts.named_fonts["dockit-footnote-ref"] = p_theme.font.footnote_ref;
		for (int i = 0; i < 6; ++i) fonts.named_fonts["dockit-heading-" + String::num_int64(i + 1)] = p_theme.font.heading[i];
		Dictionary stylesheet_resources;
		String author_source = author;
		if (!stylesheet_path.is_empty()) {
			stylesheet_resources[stylesheet_path] = p_stylesheet;
			author_source = "@import url(\"" + stylesheet_path.replace("\\", "\\\\").replace("\"", "\\\"") + "\");";
		}
		const Error error = layout->parse_source("<html><head></head><body></body></html>", p_base, author_source, textures, String(), true, css, fonts, stylesheet_resources);
		if (error != OK) return error;
	}
	else layout->update_embedded_textures(textures);
	layout->set_scrollbar_theme(p_theme.color.scrollbar_track, p_theme.color.scrollbar_thumb,
		p_theme.color.scrollbar_hover, p_theme.color.scrollbar_pressed);
	const auto body = layout->get_body();
	const bool has_raw_html = p_options.parse_html && p_source.contains("<");
	const bool has_connected_html = has_raw_html && has_connected_raw_html(blocks);
	const bool reference = OS::get_singleton()->get_environment("DOCKIT_MARKDOWN_FULL_BUILD") == "1";
	const bool full_tree = reset || has_connected_html || previous_has_connected_raw_html || reference;
	// DOM 构建可以局部处理自包含 HTML，但原始 HTML 的文本边界仍需完整重算
	source_map_requires_full = full_tree || has_raw_html;
	// 原始 HTML 的结束条件属于 Markdown 语法，实际嵌套由同一次 HTML 树构建处理
	struct ParsedGroup {
		String html;
		std::vector<int64_t> origins;
		std::vector<int64_t> block_starts;
		std::vector<HTMLParsedSourceSpan> spans;
		size_t first_block = 0;
	};
	std::vector<ParsedGroup> groups;
	std::vector<Ref<HTMLDocumentFragment>> fragments;
	TypedArray<HTMLNode> candidates;
	if (full_tree) {
		ParsedGroup group;
		for (const auto& block : blocks) {
			group.block_starts.push_back(group.html.length());
			group.html += block.html + String("\n");
			group.origins.insert(group.origins.end(), block.html_sources.begin(), block.html_sources.end());
			group.origins.push_back(-1);
		}
		const auto fragment = layout->parse_fragment_with_sources(group.html, group.spans);
		if (fragment.is_null()) return ERR_PARSE_ERROR;
		fragments.push_back(fragment);
		candidates = fragment->get_child_nodes();
		groups.push_back(std::move(group));
		for (auto& block : blocks) {
			block.nodes.clear();
			block.source_nodes.clear();
			block.element.unref();
			block.text_sources.clear();
		}
	}
	else {
		// 仅对不含原始 HTML 的独立正文块走局部解析，稳定前缀直接复用
		for (size_t i = 0; i < blocks.size(); ++i) {
			auto& block = blocks[i];
			if (block.nodes.empty()) {
				ParsedGroup group;
				group.first_block = i;
				group.block_starts.push_back(0);
				group.html = block.html + String("\n");
				group.origins = block.html_sources;
				group.origins.push_back(-1);
				const auto fragment = layout->parse_fragment_with_sources(group.html, group.spans);
				if (fragment.is_null()) return ERR_PARSE_ERROR;
				fragments.push_back(fragment);
				const auto nodes = fragment->get_child_nodes();
				for (int64_t j = 0; j < nodes.size(); ++j) block.nodes.push_back(nodes[j]);
				groups.push_back(std::move(group));
			}
			for (const auto& node : block.nodes) candidates.push_back(node);
		}
	}
	// 先验证完整候选，再通过同文档的 DOM 接口提交差异
	HTMLReconciledNodeMap matched;
	std::unordered_map<const HTMLNode*, bool> next_source_open;
	if (reference) {
		Array children;
		for (int64_t i = 0; i < candidates.size(); ++i) {
			const Ref<HTMLNode> node = candidates[i];
			children.push_back(node);
			map_equal_html_tree(node, node, matched, next_source_open);
		}
		const Error error = body->replace_children(children);
		if (error != OK) return error;
		rebuilt_nodes = candidates.size();
	}
	else {
		const Error error = reconcile_html_children(body, candidates, matched, retained_nodes, rebuilt_nodes,
			source_open_attributes, next_source_open);
		if (error != OK) return error;
	}
	source_open_attributes = std::move(next_source_open);
	for (const auto& group : groups) {
		const auto utf8 = group.html.utf8();
		std::vector<int64_t> byte_characters(utf8.length() + 1);
		int64_t character = 0;
		for (int64_t byte = 0; byte < utf8.length(); ++byte) {
			if ((static_cast<unsigned char>(utf8[byte]) & 0xc0) != 0x80) ++character;
			byte_characters[byte] = character - 1;
		}
		byte_characters[utf8.length()] = character;
		for (const auto& span : group.spans) {
			if (span.node.is_null() || span.byte_start < 0 || span.byte_start + span.byte_length > utf8.length()) continue;
			const auto found = matched.find(span.node.ptr());
			const Ref<HTMLNode> node = found != matched.end() ? found->second : span.node;
			const int64_t first = byte_characters[span.byte_start];
			const int64_t end = byte_characters[span.byte_start + span.byte_length];
			const auto block_at = std::upper_bound(group.block_starts.begin(), group.block_starts.end(), first);
			if (block_at == group.block_starts.begin()) continue;
			const size_t index = group.first_block + size_t(std::distance(group.block_starts.begin(), block_at) - 1);
			auto& block = blocks[index];
			if (full_tree && node->get_parent_node() == body) block.nodes.push_back(node);
			if (full_tree && (node->get_parent_node() == body ||
				(has_raw_html && node->get_node_type() == HTMLNode::ELEMENT_NODE))) {
				block.source_nodes.push_back(node);
			}
			if (block.element.is_null()) block.element = Ref<HTMLElement>(node);
			if (node->get_node_type() != HTMLNode::TEXT_NODE) continue;
			std::vector<int64_t> slice(group.origins.begin() + first, group.origins.begin() + end);
			auto decoded = decoded_origins(group.html.substr(first, end - first), slice);
			const Ref<HTMLTextNode> text = node;
			if (decoded.size() != size_t(text->get_data().length())) decoded.resize(text->get_data().length(), slice.empty() ? -1 : slice.front());
			block.text_sources.push_back({ node, std::move(decoded) });
		}
	}
	if (!full_tree) {
		for (auto& block : blocks) {
			for (auto& node : block.nodes) if (const auto found = matched.find(node.ptr()); found != matched.end()) node = found->second;
			for (auto& node : block.source_nodes) if (const auto found = matched.find(node.ptr()); found != matched.end()) node = found->second;
			for (auto& text : block.text_sources) if (const auto found = matched.find(text.node.ptr()); found != matched.end()) text.node = found->second;
			if (!block.nodes.empty()) block.element = Ref<HTMLElement>(block.nodes.front());
		}
	}
	if (auto* stats = layout->statistics(); stats && stats->enabled) {
		stats->counts[HTMLLayoutStatistics::MARKDOWN_PARSE] += groups.size();
		stats->counts[HTMLLayoutStatistics::MARKDOWN_RETAINED_NODE] += retained_nodes;
		stats->counts[HTMLLayoutStatistics::MARKDOWN_REBUILT_NODE] += rebuilt_nodes;
	}
	previous_has_connected_raw_html = has_connected_html;
	previous_render_options = render_options;
	needs_reset = false;
	mapping_source = String();
	mapping_line_starts = nullptr;
	generated_chunks.clear();
	source_blocks = std::move(blocks);
	rebuild_edit_projection_index();
	theme_css = css;
	resource_base = p_base;
	author_css = author;
	task_checked_icon_id = checked_icon_id;
	task_unchecked_icon_id = unchecked_icon_id;
	const Error layout_error = layout->layout_embedded_block(p_viewport);
	if (layout_error == OK) {
		last_viewport_size = p_viewport;
		has_last_viewport_size = true;
		rebuild_source_map(display_source, edit_composition ? display_line_starts : line_starts, source_map_prefix_blocks, p_theme);
	}
	return layout_error;
}

void MarkdownLayoutDocument::rebuild_source_map(const String& p_source, const std::vector<int64_t>& p_line_starts,
	int32_t p_prefix_block_count, const MarkdownThemeCache& p_theme) {
	if (p_line_starts.empty()) return;
	auto* layout_statistics = layout.is_valid() ? layout->statistics() : nullptr;
	HTMLLayoutStatistics::Scope source_map_timing(layout_statistics, HTMLLayoutStatistics::MARKDOWN_SOURCE_MAP);
	source_node_maps.clear();
	source_special_caret_boundaries.clear();
	rendered_special_caret_sources.clear();
	special_boundary_sources.clear();
	special_boundary_affinities.clear();
	special_rendered_caret_offsets.clear();
	const int32_t previous_line_count = static_cast<int32_t>(source_lines.size());
	for (int32_t i = 0; i < static_cast<int32_t>(source_blocks.size()); ++i) {
		MarkdownSourceBlock& block = source_blocks[i];
		block.editable_rendered_offset = -1;
		block.editable_boundary = HTMLBoundary();
		const Rect2 previous_bounds = block.bounds;
		block.bounds = source_bounds(block);
		if (block.element.is_valid() && !block.inline_images.empty()) {
			const TypedArray<HTMLElement> elements = block.element->query_selector_all("img");
			std::vector<bool> matched(elements.size(), false);
			for (MarkdownSourceInlineImage& image : block.inline_images) {
				image.bounds = {};
				image.element = Ref<HTMLElement>();
				image.start_boundary = HTMLBoundary();
				image.end_boundary = HTMLBoundary();
				image.start_rendered_offset = -1;
				image.end_rendered_offset = -1;
				for (int64_t element_index = 0; element_index < elements.size(); ++element_index) {
					if (matched[element_index]) continue;
					const Ref<HTMLElement> element = elements[element_index];
					if (element.is_null() || element->get_attribute("src") != image.uri) continue;
					image.bounds = element->get_bounding_rect();
					image.element = element;
					image.start_boundary = HTMLBoundary{ element, 0 };
					image.end_boundary = HTMLBoundary{ element, 1 };
					matched[element_index] = true;
					break;
				}
			}
		}
		if (i < p_prefix_block_count && previous_bounds != block.bounds) p_prefix_block_count = i;
	}
	bool incremental_source_map = p_prefix_block_count > 0 &&
		p_prefix_block_count < static_cast<int32_t>(source_blocks.size()) && !edit_composition &&
		!HTMLLayoutStatistics::reference_mode() && !source_map_requires_full;
	for (const MarkdownSourceBlock& block : source_blocks) {
		if (!block.footnotes.empty()) incremental_source_map = false;
	}
	if (!incremental_source_map && p_prefix_block_count > 0 &&
		p_prefix_block_count < static_cast<int32_t>(source_blocks.size())) {
		--p_prefix_block_count;
	}
	int32_t dirty_line = p_prefix_block_count == 0
		? 0
		: p_prefix_block_count < static_cast<int32_t>(source_blocks.size())
			? CLAMP(source_blocks[p_prefix_block_count].line, 0, static_cast<int32_t>(p_line_starts.size()) - 1)
			: std::min(previous_line_count, static_cast<int32_t>(p_line_starts.size()));
	if (incremental_source_map) {
		// A newly appended block also changes separator-line fallbacks before its start.
		while (dirty_line > 0) {
			const int64_t line_start = p_line_starts[dirty_line - 1];
			const int64_t line_end = dirty_line < static_cast<int32_t>(p_line_starts.size())
				? p_line_starts[dirty_line] - 1 : p_source.length();
			if (!p_source.substr(line_start, std::max<int64_t>(0, line_end - line_start)).strip_edges().is_empty()) break;
			--dirty_line;
		}
	}
	int64_t dirty_rendered_offset = 0;
	int64_t dirty_source_offset = 0;
	if (incremental_source_map) {
		const MarkdownSourceBlock& dirty_block = source_blocks[p_prefix_block_count];
		dirty_source_offset = std::clamp<int64_t>(dirty_block.source_start, 0, p_source.length());
		dirty_rendered_offset = static_cast<int64_t>(rendered_source_offsets.size());
		for (int32_t index = p_prefix_block_count; index < static_cast<int32_t>(source_blocks.size()); ++index) {
			const int64_t previous_start = source_blocks[index].rendered_source_start;
			if (previous_start < 0) continue;
			dirty_rendered_offset = previous_start;
			break;
		}
		if (dirty_rendered_offset < 0 || dirty_rendered_offset > static_cast<int64_t>(rendered_source_offsets.size()) ||
			dirty_source_offset >= static_cast<int64_t>(visible_source_offsets.size())) {
			incremental_source_map = false;
		}
	}
	for (int32_t line = dirty_line; line < previous_line_count; ++line) {
		const MarkdownSourceLineMap& previous = source_lines[line];
		for (const double y : previous.visual_ys) visual_source_lines.erase({ y, line });
	}
	source_lines.resize(p_line_starts.size());
	for (int32_t line = dirty_line; line < static_cast<int32_t>(source_lines.size()); ++line) {
		source_lines[line] = MarkdownSourceLineMap();
		source_lines[line].source_start = p_line_starts[line];
	}
	const String rendered_text = layout.is_valid() ? layout->get_plain_text() : String();
	if (incremental_source_map && dirty_rendered_offset > rendered_text.length()) incremental_source_map = false;
	if (incremental_source_map) {
		rendered_source_offsets.resize(rendered_text.length());
		std::fill(rendered_source_offsets.begin() + dirty_rendered_offset, rendered_source_offsets.end(), -1);
		visible_source_offsets.resize(p_source.length() + 1);
		std::fill(visible_source_offsets.begin() + dirty_source_offset, visible_source_offsets.end(), 0);
	}
	else {
		dirty_rendered_offset = 0;
		dirty_source_offset = 0;
		rendered_source_offsets.assign(rendered_text.length(), -1);
		visible_source_offsets.assign(p_source.length() + 1, 0);
	}
	std::unordered_map<const HTMLNode*, std::vector<const HTMLTextSourceRange*>> text_ranges;
	const auto& text_source_ranges = layout->get_text_source_ranges();
	for (const auto& range : text_source_ranges) text_ranges[range.node.ptr()].push_back(&range);
	for (int32_t block_index = 0; block_index < static_cast<int32_t>(source_blocks.size()); ++block_index) {
		auto& block = source_blocks[block_index];
		if (incremental_source_map && block_index < p_prefix_block_count) continue;
		block.rendered_source_start = -1;
		block.rendered_source_end = -1;
		bool has_visible_text = false;
		for (const auto& text : block.text_sources) {
			if (text.node.is_null() || !text.node->is_connected()) continue;
			const auto ranges = text_ranges.find(text.node.ptr());
			if (ranges == text_ranges.end()) continue;
			int32_t line_index = block.line;
			int64_t previous_source = -1;
			for (const HTMLTextSourceRange* range_pointer : ranges->second) {
				const HTMLTextSourceRange& range = *range_pointer;
				for (int64_t offset = range.node_offset; offset < std::min<int64_t>(text.offsets.size(), range.node_offset + range.to - range.from); ++offset) {
					const int64_t source = text.offsets[offset];
					if (source < 0 || source > p_source.length()) continue;
					if (previous_source < 0 || source < previous_source) line_index = source_line_at(p_line_starts, source);
					else while (line_index + 1 < static_cast<int32_t>(p_line_starts.size()) && p_line_starts[line_index + 1] <= source) ++line_index;
					previous_source = source;
					const int64_t rendered = range.from + offset - range.node_offset;
					if (rendered < 0 || rendered >= rendered_text.length()) continue;
					rendered_source_offsets[rendered] = source;
					if (block.rendered_source_start < 0 || rendered < block.rendered_source_start) block.rendered_source_start = rendered;
					block.rendered_source_end = std::max(block.rendered_source_end, rendered + 1);
					visible_source_offsets[source] = 1;
					has_visible_text = true;
					if (line_index < dirty_line) continue;
					auto& line = source_lines[line_index];
					line.rendered_offsets.push_back(rendered);
					if (line.first_source_offset < 0 || source < line.first_source_offset) {
						line.first_source_offset = source;
						line.first_rendered_offset = rendered;
					}
					if (line.last_source_offset < 0 || source >= line.last_source_offset) {
						line.last_source_offset = source;
						line.last_rendered_offset = rendered;
					}
				}
			}
		}
		if (!has_visible_text && block.bounds.has_area()) {
			for (int32_t line = block.line; line <= block.end_line && line < int32_t(source_lines.size()); ++line) {
				if (line < dirty_line || line < 0) continue;
				source_lines[line].has_object_bounds = true;
				source_lines[line].object_bounds = block.bounds;
			}
		}
	}
	for (const MarkdownSourceBlock& block : source_blocks) {
		for (const MarkdownNodeSource& source : block.text_sources) {
			if (source.node.is_valid()) source_node_maps.emplace(source.node.ptr(), &source);
		}
	}
	if (incremental_source_map) rendered_source_boundaries.resize(rendered_source_offsets.size() + 1);
	else rendered_source_boundaries.assign(rendered_source_offsets.size() + 1, MarkdownSourceCaretBoundary());
	for (int64_t boundary_index = dirty_rendered_offset; boundary_index < int64_t(rendered_source_boundaries.size()); ++boundary_index) {
		MarkdownSourceCaretBoundary& boundary = rendered_source_boundaries[boundary_index];
		boundary = MarkdownSourceCaretBoundary();
		if (boundary_index > 0) {
			const int64_t preceding = rendered_source_offsets[boundary_index - 1];
			if (preceding >= 0) boundary.preceding_source = preceding + 1;
		}
		if (boundary_index < int64_t(rendered_source_offsets.size())) {
			const int64_t following = rendered_source_offsets[boundary_index];
			if (following >= 0) boundary.following_source = following;
		}
	}
	if (incremental_source_map) {
		const auto prefix_end = std::lower_bound(source_caret_lookup.begin(), source_caret_lookup.end(), dirty_source_offset,
			[](const MarkdownSourceCaretLookup& p_lookup, int64_t p_source) { return p_lookup.source < p_source; });
		source_caret_lookup.erase(prefix_end, source_caret_lookup.end());
		std::unordered_map<int64_t, MarkdownSourceCaretLookup> suffix_lookups;
		bool suffix_is_ordered = true;
		for (int64_t boundary_index = dirty_rendered_offset; boundary_index < int64_t(rendered_source_boundaries.size()); ++boundary_index) {
			const MarkdownSourceCaretBoundary& boundary = rendered_source_boundaries[boundary_index];
			const auto record = [&](int64_t p_source_offset, bool p_preceding) {
				if (p_source_offset < 0 || p_source_offset > p_source.length()) return;
				if (p_source_offset < dirty_source_offset) {
					if (boundary_index > dirty_rendered_offset) suffix_is_ordered = false;
					return;
				}
				MarkdownSourceCaretLookup& lookup = suffix_lookups.try_emplace(p_source_offset).first->second;
				lookup.source = p_source_offset;
				int64_t& rendered = p_preceding ? lookup.preceding_rendered : lookup.following_rendered;
				if (rendered < 0) rendered = boundary_index;
			};
			record(boundary.preceding_source, true);
			record(boundary.following_source, false);
		}
		if (suffix_is_ordered) {
			std::vector<MarkdownSourceCaretLookup> suffix;
			suffix.reserve(suffix_lookups.size());
			for (auto& entry : suffix_lookups) suffix.push_back(std::move(entry.second));
			std::sort(suffix.begin(), suffix.end(), [](const auto& p_left, const auto& p_right) { return p_left.source < p_right.source; });
			source_caret_lookup.insert(source_caret_lookup.end(), suffix.begin(), suffix.end());
		}
		else incremental_source_map = false;
	}
	if (!incremental_source_map) {
		std::vector<MarkdownSourceCaretLookup> source_caret_dense(p_source.length() + 1);
		for (int64_t boundary_index = 0; boundary_index < int64_t(rendered_source_boundaries.size()); ++boundary_index) {
			const MarkdownSourceCaretBoundary& boundary = rendered_source_boundaries[boundary_index];
			if (boundary.preceding_source >= 0 && boundary.preceding_source <= p_source.length()) {
				MarkdownSourceCaretLookup& lookup = source_caret_dense[boundary.preceding_source];
				lookup.source = boundary.preceding_source;
				if (lookup.preceding_rendered < 0) lookup.preceding_rendered = boundary_index;
			}
			if (boundary.following_source >= 0 && boundary.following_source <= p_source.length()) {
				MarkdownSourceCaretLookup& lookup = source_caret_dense[boundary.following_source];
				lookup.source = boundary.following_source;
				if (lookup.following_rendered < 0) lookup.following_rendered = boundary_index;
			}
		}
		source_caret_lookup.clear();
		source_caret_lookup.reserve(source_caret_dense.size());
		for (const MarkdownSourceCaretLookup& lookup : source_caret_dense) {
			if (lookup.source >= 0) source_caret_lookup.push_back(lookup);
		}
	}
	if (layout_statistics && layout_statistics->enabled) {
		layout_statistics->count(incremental_source_map ? HTMLLayoutStatistics::MARKDOWN_SOURCE_MAP_REUSE :
			HTMLLayoutStatistics::MARKDOWN_SOURCE_MAP_FALLBACK);
	}
	for (int32_t line_index = dirty_line; line_index < static_cast<int32_t>(source_lines.size()); ++line_index) {
		MarkdownSourceLineMap& line = source_lines[line_index];
		std::sort(line.rendered_offsets.begin(), line.rendered_offsets.end());
		line.rendered_offsets.erase(std::unique(line.rendered_offsets.begin(), line.rendered_offsets.end()), line.rendered_offsets.end());
	}
	int64_t preceding_source_offset = -1;
	int64_t preceding_rendered_offset = -1;
	for (int32_t i = dirty_line - 1; i >= 0; --i) {
		if (source_lines[i].last_source_offset < 0) continue;
		preceding_source_offset = source_lines[i].last_source_offset;
		preceding_rendered_offset = source_lines[i].last_rendered_offset;
		break;
	}
	const size_t dirty_line_count = source_lines.size() - dirty_line;
	std::vector<int64_t> following_source_offsets(dirty_line_count, -1);
	std::vector<int64_t> following_rendered_offsets(dirty_line_count, -1);
	int64_t following_source_offset = -1;
	int64_t following_rendered_offset = -1;
	for (size_t i = source_lines.size(); i > static_cast<size_t>(dirty_line); --i) {
		const MarkdownSourceLineMap& line = source_lines[i - 1];
		if (line.first_source_offset >= line.source_start) {
			following_source_offset = line.first_source_offset;
			following_rendered_offset = line.first_rendered_offset;
		}
		following_source_offsets[i - 1 - dirty_line] = following_source_offset;
		following_rendered_offsets[i - 1 - dirty_line] = following_rendered_offset;
	}
	for (int32_t i = dirty_line; i < static_cast<int32_t>(source_lines.size()); ++i) {
		MarkdownSourceLineMap& line = source_lines[i];
		if (line.rendered_offsets.empty() && !line.has_object_bounds) {
			const int64_t after_source = following_source_offsets[i - dirty_line];
			const int64_t after = following_rendered_offsets[i - dirty_line];
			if (preceding_source_offset >= 0 && after_source >= 0) {
				line.fallback_rendered_offset = line.source_start - preceding_source_offset <= after_source - line.source_start
					? preceding_rendered_offset
					: after;
			}
			else line.fallback_rendered_offset = preceding_source_offset >= 0 ? preceding_rendered_offset : after;
		}
		if (line.last_source_offset >= 0) {
			preceding_source_offset = line.last_source_offset;
			preceding_rendered_offset = line.last_rendered_offset;
		}
	}

	for (int32_t line_index = dirty_line; line_index < static_cast<int32_t>(source_lines.size()); ++line_index) {
		MarkdownSourceLineMap& line = source_lines[line_index];
		if (line.has_object_bounds && line.rendered_offsets.empty()) {
			line.anchor_y = line.object_bounds.get_center().y;
			line.has_geometry = true;
			continue;
		}
		std::optional<Rect2> first_rect;
		std::optional<Rect2> last_rect;
		for (const int64_t offset : line.rendered_offsets) {
			first_rect = text_character_rect(layout, offset);
			if (first_rect.has_value()) break;
		}
		for (auto offset = line.rendered_offsets.rbegin(); offset != line.rendered_offsets.rend(); ++offset) {
			last_rect = text_character_rect(layout, *offset);
			if (last_rect.has_value()) break;
		}
		if (!first_rect.has_value() && line.fallback_rendered_offset >= 0) {
			first_rect = text_character_rect(layout, line.fallback_rendered_offset);
			last_rect = first_rect;
		}
		if (first_rect.has_value()) {
			const double first_y = first_rect->get_center().y;
			const double last_y = last_rect.has_value() ? last_rect->get_center().y : first_y;
			line.anchor_y = (first_y + last_y) * 0.5;
			line.has_geometry = true;
			line.has_text_geometry = true;
		}
		else if (line.has_object_bounds) {
			line.anchor_y = line.object_bounds.get_center().y;
			line.has_geometry = true;
		}
	}
	for (int32_t line_index = dirty_line; line_index < static_cast<int32_t>(source_lines.size()); ++line_index) {
		MarkdownSourceLineMap& line = source_lines[line_index];
		if (line.has_geometry) continue;
		for (const MarkdownSourceBlock& block : source_blocks) {
			if (line_index < block.line || line_index > block.end_line || !block.bounds.has_area()) continue;
			line.has_object_bounds = true;
			line.object_bounds = block.bounds;
			line.anchor_y = block.bounds.get_center().y;
			line.has_geometry = true;
			break;
		}
	}

	for (int32_t index = dirty_line; index < static_cast<int32_t>(source_lines.size()); ++index) {
		auto& line = source_lines[index];
		if (!line.rendered_offsets.empty()) {
			const auto rects = layout->get_selection_rects(line.rendered_offsets.front(), line.rendered_offsets.back() + 1);
			for (int64_t i = 0; i < rects.size(); ++i) {
				const Rect2 rect = rects[i];
				if (rect.has_area()) line.visual_ys.push_back(rect.get_center().y);
			}
			std::sort(line.visual_ys.begin(), line.visual_ys.end());
			line.visual_ys.erase(std::unique(line.visual_ys.begin(), line.visual_ys.end(),
				[](double p_a, double p_b) { return std::abs(p_a - p_b) < 0.5; }), line.visual_ys.end());
		}
		if (line.visual_ys.empty() && line.has_geometry) line.visual_ys.push_back(line.anchor_y);
		for (size_t row = 0; row < line.visual_ys.size(); ++row)
			visual_source_lines[{ line.visual_ys[row], index }] = double(index) + double(row) / double(line.visual_ys.size());
	}
	std::vector<HTMLVisualCaret> editable_stops;
	if (editable_mode && layout.is_valid()) {
		for (MarkdownSourceBlock& block : source_blocks) {
			if (block.editable_source_offset < 0 || block.element.is_null() || !block.bounds.has_area()) continue;
			// 空代码行在下面按内部行框注册，不能提前把带 padding 的 pre 外框作为光标
			if (block.direct_code_editing && !block.element->query_selector_all(".dockit-empty-code-line").is_empty()) {
				continue;
			}
			HTMLBoundary boundary{ block.element, 0 };
			const int64_t rendered = layout->document_text_offset(boundary);
			if (rendered < 0) continue;
			block.editable_boundary = boundary;
			block.editable_rendered_offset = rendered;
			source_special_caret_boundaries.try_emplace(block.editable_source_offset, boundary);
			rendered_special_caret_sources.try_emplace(rendered, block.editable_source_offset);
			special_rendered_caret_offsets.insert(rendered);
			special_boundary_sources[boundary.node.ptr()].try_emplace(boundary.offset, block.editable_source_offset);
			for (TextProjectionSegment& segment : block.projection_segments) {
				if (segment.kind != TextProjectionKind::EMPTY_INSERTION_POINT ||
					segment.source_start != block.editable_source_offset) continue;
				segment.projection_start = rendered;
				segment.projection_end = rendered;
			}
			HTMLVisualCaret stop;
			stop.offset = rendered;
			stop.boundary = boundary;
			stop.has_boundary = true;
			stop.trailing_affinity = true;
			stop.visual_line = -1;
			stop.rect = Rect2(block.bounds.position, Vector2(1.0f, std::max(1.0f, block.bounds.size.y)));
			stop.hit_bounds = block.bounds;
			stop.valid = true;
			editable_stops.push_back(stop);
		}
		for (MarkdownSourceBlock& block : source_blocks) {
			for (MarkdownSourceInlineImage& image : block.inline_images) {
				if (image.source_start < 0 || image.source_end <= image.source_start || image.element.is_null()) continue;
				image.start_rendered_offset = layout->document_text_offset(image.start_boundary);
				image.end_rendered_offset = layout->document_text_offset(image.end_boundary);
				if (image.source_start >= 0 && image.start_boundary.node.is_valid()) {
					source_special_caret_boundaries.try_emplace(image.source_start, image.start_boundary);
					special_boundary_sources[image.start_boundary.node.ptr()].try_emplace(image.start_boundary.offset, image.source_start);
					special_boundary_affinities[image.start_boundary.node.ptr()].try_emplace(image.start_boundary.offset, true);
				}
				if (image.source_end >= 0 && image.end_boundary.node.is_valid()) {
					source_special_caret_boundaries.try_emplace(image.source_end, image.end_boundary);
					special_boundary_sources[image.end_boundary.node.ptr()].try_emplace(image.end_boundary.offset, image.source_end);
					special_boundary_affinities[image.end_boundary.node.ptr()].try_emplace(image.end_boundary.offset, false);
				}
				if (image.start_rendered_offset >= 0 && image.source_start >= 0) {
					rendered_special_caret_sources.try_emplace(image.start_rendered_offset, image.source_start);
					special_rendered_caret_offsets.insert(image.start_rendered_offset);
				}
				if (image.end_rendered_offset >= 0 && image.source_end >= 0) {
					rendered_special_caret_sources.try_emplace(image.end_rendered_offset, image.source_end);
					special_rendered_caret_offsets.insert(image.end_rendered_offset);
				}
				for (TextProjectionSegment& segment : block.projection_segments) {
					if (segment.kind != TextProjectionKind::OBJECT || segment.source_start != image.source_start ||
					segment.source_end != image.source_end) continue;
					segment.projection_start = image.start_rendered_offset;
					segment.projection_end = image.end_rendered_offset;
				}
				if (!image.bounds.has_area()) continue;
				HTMLVisualCaret before;
				before.offset = image.start_rendered_offset;
				before.boundary = image.start_boundary;
				before.has_boundary = true;
				before.rect = Rect2(image.bounds.position, Vector2(1.0f, image.bounds.size.y));
				before.hit_bounds = image.bounds;
				before.valid = true;
				editable_stops.push_back(before);
				HTMLVisualCaret after = before;
				after.offset = image.end_rendered_offset;
				after.boundary = image.end_boundary;
				after.trailing_affinity = true;
				after.rect.position.x = image.bounds.get_end().x;
				editable_stops.push_back(after);
			}
		}
		for (MarkdownSourceBlock& block : source_blocks) {
			if (block.element.is_null()) continue;
			const TypedArray<HTMLElement> empty_code_lines = block.element->query_selector_all(".dockit-empty-code-line,.dockit-empty-edit-line");
			int64_t empty_code_index = 0;
			for (TextProjectionSegment& segment : block.projection_segments) {
				if (segment.kind != TextProjectionKind::EMPTY_INSERTION_POINT || segment.source_start < 0 ||
					empty_code_index >= empty_code_lines.size()) continue;
				Ref<HTMLElement> empty_line = empty_code_lines[empty_code_index++];
				if (empty_line.is_null()) continue;
				HTMLBoundary boundary{ empty_line, 0 };
				const int64_t rendered = layout->document_text_offset(boundary);
				if (rendered < 0) continue;
				segment.projection_start = rendered;
				segment.projection_end = rendered;
				source_special_caret_boundaries.try_emplace(segment.source_start, boundary);
				rendered_special_caret_sources.try_emplace(rendered, segment.source_start);
				special_rendered_caret_offsets.insert(rendered);
				special_boundary_sources[boundary.node.ptr()].try_emplace(boundary.offset, segment.source_start);
				Rect2 empty_line_rect = empty_line->get_bounding_rect();
				Rect2 hit_bounds = empty_line_rect;
				Ref<HTMLElement> ancestor = empty_line->get_parent();
				while (ancestor.is_valid() && block.type == MARKDOWN_BLOCK_CODE && ancestor->get_tag_name() != "pre") ancestor = ancestor->get_parent();
				if (ancestor.is_valid() && ancestor->get_bounding_rect().has_area()) {
					hit_bounds = ancestor->get_bounding_rect();
					if (!empty_line_rect.has_area()) {
						const float left = layout->get_computed_style_property(ancestor, "border-left-width").to_float() +
							layout->get_computed_style_property(ancestor, "padding-left").to_float();
						const float top = layout->get_computed_style_property(ancestor, "border-top-width").to_float() +
							layout->get_computed_style_property(ancestor, "padding-top").to_float();
						empty_line_rect.position = hit_bounds.position + Vector2(left, top);
					}
				}
				if (!hit_bounds.has_area()) continue;
				HTMLVisualCaret stop;
				stop.offset = rendered;
				stop.boundary = boundary;
				stop.has_boundary = true;
				stop.trailing_affinity = true;
				stop.visual_line = -1;
				const float line_box_height = std::max(1.0f, empty_line_rect.size.y);
				Ref<Font> caret_font = p_theme.font.text;
				int32_t caret_font_size = p_theme.font_size.text;
				if (block.type == MARKDOWN_BLOCK_CODE) {
					caret_font = p_theme.font.code_block;
					caret_font_size = p_theme.font_size.code_block;
				}
				else if (block.type == MARKDOWN_BLOCK_HEADING && block.level > 0 && block.level <= 6) {
					caret_font = p_theme.font.heading[block.level - 1];
					caret_font_size = p_theme.font_size.heading[block.level - 1];
				}
				const float font_height = caret_font.is_valid() ? caret_font->get_height(caret_font_size) : float(caret_font_size);
				const float caret_height = std::min(line_box_height, std::max(1.0f, font_height));
				const float leading = std::max(0.0f, (line_box_height - caret_height) * 0.5f);
				stop.rect = Rect2(empty_line_rect.position + Vector2(0.0f, leading), Vector2(1.0f, caret_height));
				stop.hit_bounds = hit_bounds;
				stop.valid = true;
				editable_stops.push_back(stop);
			}
		}
	}
	layout->set_external_caret_stops(std::move(editable_stops));
}

double MarkdownLayoutDocument::source_line_to_y(double p_line, int32_t p_line_count) const {
	if (layout.is_null() || source_blocks.empty() || source_lines.empty()) return 0;
	const int32_t mapped_line_count = std::min(p_line_count, static_cast<int32_t>(source_lines.size()));
	const double line_value = CLAMP(p_line, 0.0, std::max(0.0, double(mapped_line_count - 1)));
	const int32_t line_index = CLAMP(static_cast<int32_t>(line_value), 0, static_cast<int32_t>(source_lines.size()) - 1);
	const double fraction = line_value - line_index;
	const MarkdownSourceLineMap& line = source_lines[line_index];
	if (line.has_object_bounds && !line.has_text_geometry) return line.object_bounds.get_center().y;
	if (!line.rendered_offsets.empty()) {
		const size_t offset_index = static_cast<size_t>(std::round(fraction * (line.rendered_offsets.size() - 1)));
		if (const std::optional<Rect2> rect = text_character_rect(layout, line.rendered_offsets[offset_index])) return rect->get_center().y;
	}
	if (line.fallback_rendered_offset >= 0) {
		if (const std::optional<Rect2> rect = text_character_rect(layout, line.fallback_rendered_offset)) return rect->get_center().y;
	}
	if (line.has_geometry) return line.anchor_y;
	for (const auto& block : source_blocks) {
		if (line_index >= block.line && line_index <= block.end_line && block.bounds.has_area()) return block.bounds.position.y;
	}
	return 0.0;
}

double MarkdownLayoutDocument::y_to_source_line(double p_y, int32_t p_line_count) const {
	if (source_lines.empty() || visual_source_lines.empty()) return p_line_count;
	const auto clamp_source_line = [p_line_count](double p_line) {
		return CLAMP(p_line, 0.0, std::max(0.0, double(p_line_count - 1)));
	};
	const auto next = visual_source_lines.lower_bound({ p_y, std::numeric_limits<int32_t>::min() });
	if (next == visual_source_lines.begin()) return clamp_source_line(next->second);
	if (next == visual_source_lines.end()) return clamp_source_line(visual_source_lines.rbegin()->second);
	const auto previous = std::prev(next);
	const double after = next->second;
	const double before = previous->second;
	const double y_before = previous->first.first;
	const double y_after = next->first.first;
	if (y_after <= y_before) return clamp_source_line(before);
	return clamp_source_line(before + (after - before) * CLAMP((p_y - y_before) / (y_after - y_before), 0.0, 1.0));
}

	int64_t MarkdownLayoutDocument::source_at_point(const Vector2& p_point, int64_t p_selection_anchor_rendered,
		bool* r_prefer_following) const {
	if (layout.is_null()) return 0;
	if (!layout->hit_test_selectable_text(p_point)) {
		for (const auto& block : source_blocks) {
			if (!block.source_expanded && block.type == MARKDOWN_BLOCK_IMAGE && block.bounds.has_point(p_point)) return block.source_start;
		}
	}
	const HTMLCaretPosition hit = layout->hit_test_caret(p_point);
	const int64_t rendered_hit = hit.valid ? hit.text_offset : layout->hit_test_text(p_point);
	bool prefer_following = p_selection_anchor_rendered < 0 || rendered_hit <= p_selection_anchor_rendered;
	if (hit.valid) {
		const auto affinities = special_boundary_affinities.find(hit.boundary.node.ptr());
		if (affinities != special_boundary_affinities.end()) {
			const auto affinity = affinities->second.find(hit.boundary.offset);
			if (affinity != affinities->second.end()) prefer_following = affinity->second;
		}
	}
	if (r_prefer_following) *r_prefer_following = prefer_following;
	if (hit.valid) {
		const auto special_node = special_boundary_sources.find(hit.boundary.node.ptr());
		if (special_node != special_boundary_sources.end()) {
			const auto special = special_node->second.find(hit.boundary.offset);
			if (special != special_node->second.end()) return special->second;
		}
	}
	return source_caret_at_rendered(rendered_hit, prefer_following);
}

int64_t MarkdownLayoutDocument::source_offset_at(int64_t p_rendered) const {
	if (rendered_source_offsets.empty()) return 0;
	const int64_t last = rendered_source_offsets.size() - 1;
	for (int64_t i = CLAMP(p_rendered, int64_t(0), last); i >= 0; --i) {
		if (rendered_source_offsets[i] >= 0) return rendered_source_offsets[i] + (p_rendered > last ? 1 : 0);
	}
	return 0;
}

int64_t MarkdownLayoutDocument::rendered_offset_at(int64_t p_source, bool p_prefer_following) const {
	return rendered_caret_at_source(p_source, p_prefer_following);
}

HTMLCaretPosition MarkdownLayoutDocument::resolve_source_caret(int64_t p_source, bool p_trailing_affinity,
	int32_t p_visual_line_hint, bool p_prefer_following) const {
	if (!editable_mode || layout.is_null()) return {};
	const auto special = source_special_caret_boundaries.find(p_source);
	if (special != source_special_caret_boundaries.end() && special->second.node.is_valid()) return layout->resolve_caret(special->second);
	return layout->resolve_caret(rendered_caret_at_source(p_source, p_prefer_following), p_trailing_affinity, p_visual_line_hint);
}

int64_t MarkdownLayoutDocument::source_caret_at_rendered(int64_t p_rendered, bool p_prefer_following) const {
	const auto special = rendered_special_caret_sources.find(p_rendered);
	if (special != rendered_special_caret_sources.end()) return special->second;
	if (rendered_source_boundaries.empty()) return source_offset_at(p_rendered);
	const int64_t rendered = CLAMP<int64_t>(p_rendered, 0, int64_t(rendered_source_boundaries.size()) - 1);
	const MarkdownSourceCaretBoundary& boundary = rendered_source_boundaries[rendered];
	if (p_prefer_following) {
		if (boundary.following_source >= 0) return boundary.following_source;
		if (boundary.preceding_source >= 0) return boundary.preceding_source;
	}
	else {
		if (boundary.preceding_source >= 0) return boundary.preceding_source;
		if (boundary.following_source >= 0) return boundary.following_source;
	}

	int64_t preceding = -1;
	int64_t following = -1;
	for (int64_t index = rendered - 1; index >= 0; --index) {
		if (rendered_source_offsets[index] >= 0) {
			preceding = rendered_source_offsets[index] + 1;
			break;
		}
	}
	for (int64_t index = rendered; index < int64_t(rendered_source_offsets.size()); ++index) {
		if (rendered_source_offsets[index] >= 0) {
			following = rendered_source_offsets[index];
			break;
		}
	}
	if (p_prefer_following) {
		if (following >= 0) return following;
		if (preceding >= 0) return preceding;
	}
	else {
		if (preceding >= 0) return preceding;
		if (following >= 0) return following;
	}
	return 0;
}

int64_t MarkdownLayoutDocument::source_caret_at_boundary(const HTMLBoundary& p_boundary, bool p_prefer_following) const {
	if (p_boundary.node.is_null()) return -1;
	const auto special_node = special_boundary_sources.find(p_boundary.node.ptr());
	if (special_node != special_boundary_sources.end()) {
		const auto special = special_node->second.find(p_boundary.offset);
		if (special != special_node->second.end()) return special->second;
	}
	const auto found = source_node_maps.find(p_boundary.node.ptr());
	if (found == source_node_maps.end() || found->second == nullptr || found->second->offsets.empty()) return -1;
	const std::vector<int64_t>& offsets = found->second->offsets;
	const int64_t offset = CLAMP<int64_t>(p_boundary.offset, 0, int64_t(offsets.size()));
	const int64_t preceding = offset > 0 && offsets[offset - 1] >= 0 ? offsets[offset - 1] + 1 : -1;
	const int64_t following = offset < int64_t(offsets.size()) ? offsets[offset] : -1;
	if (p_prefer_following) return following >= 0 ? following : preceding;
	return preceding >= 0 ? preceding : following;
}

bool MarkdownLayoutDocument::has_source_caret_at_rendered(int64_t p_rendered) const {
	if (special_rendered_caret_offsets.find(p_rendered) != special_rendered_caret_offsets.end()) return true;
	if (rendered_source_boundaries.empty()) return false;
	const int64_t rendered = CLAMP<int64_t>(p_rendered, 0, int64_t(rendered_source_boundaries.size()) - 1);
	const MarkdownSourceCaretBoundary& boundary = rendered_source_boundaries[rendered];
	return boundary.preceding_source >= 0 || boundary.following_source >= 0;
}

int64_t MarkdownLayoutDocument::rendered_caret_at_source(int64_t p_source, bool p_prefer_following) const {
	if (rendered_source_boundaries.empty()) {
		int64_t closest = 0;
		int64_t distance = std::numeric_limits<int64_t>::max();
		for (int64_t index = 0; index < int64_t(rendered_source_offsets.size()); ++index) {
			const int64_t source = rendered_source_offsets[index];
			if (source < 0) continue;
			const int64_t candidate = std::abs(source - p_source);
			if (candidate < distance) {
				closest = index;
				distance = candidate;
			}
		}
		if (!rendered_source_offsets.empty() && p_source > rendered_source_offsets.back()) return rendered_source_offsets.size();
		return closest;
	}
	const auto next = std::lower_bound(source_caret_lookup.begin(), source_caret_lookup.end(), p_source,
		[](const MarkdownSourceCaretLookup& p_entry, int64_t p_value) { return p_entry.source < p_value; });
	if (next != source_caret_lookup.end() && next->source == p_source) {
		const int64_t preferred = p_prefer_following ? next->following_rendered : next->preceding_rendered;
		if (preferred >= 0) return preferred;
		const int64_t alternate = p_prefer_following ? next->preceding_rendered : next->following_rendered;
		if (alternate >= 0) return alternate;
	}
	if (source_caret_lookup.empty()) return 0;
	const MarkdownSourceCaretLookup* before = next == source_caret_lookup.begin() ? nullptr : &*std::prev(next);
	const MarkdownSourceCaretLookup* after = next == source_caret_lookup.end() ? nullptr : &*next;
	if (!before) after = &source_caret_lookup.front();
	if (!after) before = &source_caret_lookup.back();
	const int64_t before_distance = before ? std::abs(before->source - p_source) : std::numeric_limits<int64_t>::max();
	const int64_t after_distance = after ? std::abs(after->source - p_source) : std::numeric_limits<int64_t>::max();
	const auto resolve_candidate = [p_prefer_following](const MarkdownSourceCaretLookup* p_entry) {
		if (!p_entry) return std::pair<int64_t, bool>{ -1, false };
		const int64_t preferred = p_prefer_following ? p_entry->following_rendered : p_entry->preceding_rendered;
		if (preferred >= 0) return std::pair<int64_t, bool>{ preferred, true };
		return std::pair<int64_t, bool>{ p_prefer_following ? p_entry->preceding_rendered : p_entry->following_rendered, false };
	};
	const auto before_candidate = resolve_candidate(before);
	const auto after_candidate = resolve_candidate(after);
	if (before_distance < after_distance) return before_candidate.first >= 0 ? before_candidate.first : 0;
	if (before_distance > after_distance) return after_candidate.first >= 0 ? after_candidate.first : 0;
	if (before_candidate.second != after_candidate.second)
		return before_candidate.second ? before_candidate.first : after_candidate.first;
	if (before_candidate.first < 0) return std::max<int64_t>(0, after_candidate.first);
	if (after_candidate.first < 0) return before_candidate.first;
	return std::min(before_candidate.first, after_candidate.first);
}

bool MarkdownLayoutDocument::is_source_character_visible(int64_t p_source) const {
	return p_source >= 0 && p_source < static_cast<int64_t>(visible_source_offsets.size()) && visible_source_offsets[p_source] != 0;
}

bool MarkdownLayoutDocument::rendered_range_for_source_range(int64_t p_source_from, int64_t p_source_to,
	int64_t& r_rendered_from, int64_t& r_rendered_to) const {
	r_rendered_from = 0;
	r_rendered_to = 0;
	if (p_source_to <= p_source_from) return false;
	int64_t first = -1;
	int64_t last = -1;
	for (int64_t rendered = 0; rendered < int64_t(rendered_source_offsets.size()); ++rendered) {
		const int64_t source = rendered_source_offsets[rendered];
		if (source < p_source_from || source >= p_source_to) continue;
		if (first < 0) first = rendered;
		last = rendered;
	}
	if (first < 0) return false;
	r_rendered_from = first;
	r_rendered_to = last + 1;
	return true;
}

void MarkdownLayoutDocument::clear() {
	layout.unref(); source_blocks.clear(); source_lines.clear(); rendered_source_offsets.clear(); rendered_source_boundaries.clear(); source_caret_lookup.clear(); visible_source_offsets.clear(); source_node_maps.clear(); source_special_caret_boundaries.clear(); rendered_special_caret_sources.clear(); special_boundary_sources.clear(); special_boundary_affinities.clear(); special_rendered_caret_offsets.clear(); visual_source_lines.clear(); textures.clear(); theme_css = String(); author_css = String(); footnotes.clear();
	edit_projection_entries.clear(); edit_projection_prefix_max_end.clear(); edit_projection_index_valid = false;
	source_open_attributes.clear();
	task_checked_icon_id = 0; task_unchecked_icon_id = 0;
	has_last_viewport_size = false;
	previous_has_connected_raw_html = false;
	source_map_requires_full = false;
	edit_selection.reset();
	set_edit_composition(std::nullopt);
	source_editing_range.reset();
	end_edit_marker_latch();
	mapping_source = String();
	mapping_line_starts = nullptr;
	generated_chunks.clear();
}

}
