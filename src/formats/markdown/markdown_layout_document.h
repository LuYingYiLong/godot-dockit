#pragma once

#include "markdown_parser.h"
#include "markdown_edit_types.h"
#include "formats/html/text/html_font_config.h"
#include "formats/html/css/css_style_sheet.h"
#include <godot_cpp/classes/control.hpp>
#include <map>
#include <optional>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>

struct MarkdownThemeCache;
class MermaidRenderCache;

namespace dockit {

struct MarkdownNodeSource {
	godot::Ref<HTMLNode> node;
	std::vector<int64_t> offsets;
};

struct MarkdownSourceInlineImage {
	godot::String uri;
	int64_t source_start = -1;
	int64_t source_end = -1;
	godot::Rect2 bounds;
	godot::Ref<HTMLElement> element;
	HTMLBoundary start_boundary;
	HTMLBoundary end_boundary;
	int64_t start_rendered_offset = -1;
	int64_t end_rendered_offset = -1;
};

struct MarkdownEditRevealRule {
	enum Kind : uint8_t {
		MARKER_PAIR,
		RANGE,
		LIST_ITEM,
		LINE_PREFIX,
	};

	Kind kind = RANGE;
	int64_t first_start = -1;
	int64_t first_end = -1;
	int64_t second_start = -1;
	int64_t second_end = -1;
	int64_t group_start = -1;
	int64_t group_end = -1;
	bool include_first_end = true;
	bool include_second_end = true;
	bool include_group_end = false;
};

struct MarkdownSourceBlock {
	uint64_t id = 0;
	uint64_t content_hash = 0;
	uint64_t source_text_hash = 0;
	uint64_t edit_projection_hash = 0;
	bool source_expanded = false;
	bool direct_code_editing = false;
	bool empty_edit_placeholder = false;
	bool composition_affected = false;
	int64_t committed_source_start = 0;
	int64_t editable_source_offset = -1;
	int64_t editable_rendered_offset = -1;
	int64_t rendered_source_start = -1;
	int64_t rendered_source_end = -1;
	int32_t level = 0;
	HTMLBoundary editable_boundary;
	std::vector<TextProjectionSegment> projection_segments;
	MarkdownBlockType type = MARKDOWN_BLOCK_PARAGRAPH;
	int32_t line = 0;
	int32_t end_line = 0;
	int64_t source_start = 0;
	int64_t source_end = 0;
	godot::Rect2 bounds;
	godot::String html;
	std::vector<int64_t> html_sources;
	std::vector<MarkdownNodeSource> text_sources;
	godot::Ref<HTMLElement> element;
	std::vector<godot::Ref<HTMLNode>> nodes;
	std::vector<godot::Ref<HTMLNode>> source_nodes;
	std::vector<MarkdownFootnoteDefinition> footnotes;
	std::vector<godot::String> footnote_references;
	std::vector<MarkdownSourceInlineImage> inline_images;
	std::vector<MarkdownEditRevealRule> edit_reveal_rules;
};

struct MarkdownSourceLineMap {
	int64_t source_start = 0;
	int64_t first_source_offset = -1;
	int64_t first_rendered_offset = -1;
	int64_t last_source_offset = -1;
	int64_t last_rendered_offset = -1;
	int64_t fallback_rendered_offset = -1;
	double anchor_y = 0.0;
	bool has_geometry = false;
	bool has_text_geometry = false;
	bool has_object_bounds = false;
	godot::Rect2 object_bounds;
	std::vector<int64_t> rendered_offsets;
	std::vector<double> visual_ys;
};

struct MarkdownSourceCaretBoundary {
	int64_t preceding_source = -1;
	int64_t following_source = -1;
};

struct MarkdownSourceCaretLookup {
	int64_t source = -1;
	int64_t preceding_rendered = -1;
	int64_t following_rendered = -1;
};

class MarkdownLayoutDocument {
	struct SourceMappingContext {
		godot::String text;
		std::vector<int64_t> offsets;
		int64_t cursor = 0;
	};

	struct EditProjectionIndexEntry {
		int64_t source_start = -1;
		int64_t source_end = -1;
		size_t block_index = 0;
		size_t rule_index = 0;
		bool is_rule = false;
		bool active = false;
		uint32_t visited_generation = 0;
	};

	godot::Ref<HTMLLayout> layout;
	std::vector<MarkdownSourceBlock> source_blocks;
	std::vector<MarkdownSourceLineMap> source_lines;
	std::vector<int64_t> rendered_source_offsets;
	std::vector<MarkdownSourceCaretBoundary> rendered_source_boundaries;
	std::vector<MarkdownSourceCaretLookup> source_caret_lookup;
	std::vector<EditProjectionIndexEntry> edit_projection_entries;
	std::vector<SourceMappingContext> source_mapping_contexts;
	std::vector<MarkdownBlockQuoteLineSource> active_blockquote_prefixes;
	std::unordered_set<int64_t> rendered_blockquote_prefixes;
	std::vector<int64_t> edit_projection_prefix_max_end;
	std::vector<std::pair<int64_t, int64_t>> editable_blank_lines;
	int64_t active_empty_source_line = -1;
	uint32_t edit_projection_generation = 0;
	bool edit_projection_index_valid = false;
	std::vector<uint8_t> visible_source_offsets;
	std::unordered_map<const HTMLNode*, const MarkdownNodeSource*> source_node_maps;
	std::unordered_map<int64_t, HTMLBoundary> source_special_caret_boundaries;
	std::unordered_map<int64_t, int64_t> rendered_special_caret_sources;
	std::unordered_map<const HTMLNode*, std::unordered_map<int64_t, int64_t>> special_boundary_sources;
	std::unordered_map<const HTMLNode*, std::unordered_map<int64_t, bool>> special_boundary_affinities;
	std::unordered_set<int64_t> special_rendered_caret_offsets;
	std::map<std::pair<double, int32_t>, double> visual_source_lines;
	godot::Dictionary textures;
	godot::String theme_css;
	godot::String resource_base;
	godot::String author_css;
	godot::HashMap<godot::String, int32_t> footnotes;
	uint64_t next_id = 1;
	uint64_t task_checked_icon_id = 0;
	uint64_t task_unchecked_icon_id = 0;
	int32_t rebuilt_nodes = 0;
	int32_t retained_nodes = 0;
	godot::Vector2i last_viewport_size;
	bool has_last_viewport_size = false;
	bool previous_has_connected_raw_html = false;
	bool source_map_requires_full = false;
	bool editable_mode = false;
	std::optional<TextCompositionSession> edit_composition;
	std::optional<godot::Vector2i> composition_reveal_selection;
	bool composition_inserted = false;
	int64_t composition_from = 0;
	int64_t composition_to = 0;
	int64_t composition_display_offset(int64_t p_offset, bool p_after = false) const;
	void append_composition_text(godot::String& r_html, std::vector<int64_t>& r_sources,
		const godot::String& p_text, const std::vector<int64_t>& p_sources, int64_t p_empty_offset = -1);
	std::optional<godot::Vector2i> edit_selection;
	std::optional<std::pair<int64_t, int64_t>> source_editing_range;
	bool edit_marker_latching = false;
	std::vector<std::pair<int64_t, int64_t>> edit_marker_latches;
	uint32_t previous_render_options = 0;
	bool needs_reset = false;
	godot::String mapping_source;
	int64_t mapping_cursor = 0;
	const std::vector<int64_t>* mapping_line_starts = nullptr;
	std::vector<MarkdownEditRevealRule>* collecting_edit_reveal_rules = nullptr;
	std::vector<TextProjectionSegment> generated_chunks;
	uint64_t next_projection_token = 1;
	std::vector<MarkdownSourceInlineImage> generated_inline_images;
	std::unordered_map<const HTMLNode*, bool> source_open_attributes;
	std::vector<int64_t> resolve_sources(const godot::String& p_text);
	godot::String register_projection_segment(TextProjectionSegment p_segment);
	void resolve_projection_segments(godot::String& r_html, int64_t p_default_source,
		std::vector<int64_t>& r_sources, std::vector<TextProjectionSegment>& r_segments);
	godot::String mapped_code(const godot::String& p_text,
		const std::vector<int64_t>* p_source_offsets = nullptr, int64_t p_empty_source_offset = -1);
	bool edit_reveal_rule_active(const MarkdownEditRevealRule& p_rule,
		const std::optional<godot::Vector2i>& p_selection, bool p_update_latch);
	bool block_source_expanded(const MarkdownSourceBlock& p_block, size_t p_index,
		size_t p_block_count, const std::optional<godot::Vector2i>& p_selection) const;
	void rebuild_edit_projection_index();
	int64_t active_empty_source_line_for(const std::optional<godot::Vector2i>& p_selection) const;
	bool record_edit_reveal_rule(const MarkdownEditRevealRule& p_rule);
	void append_blockquote_prefixes(godot::String& r_text, std::vector<int64_t>& r_sources, int64_t p_source_offset);
	godot::String render_blockquote_prefixes_at(int64_t p_source_offset);
	godot::String render_empty_edit_line(int64_t p_source_offset);

	godot::String render_inline(const godot::String& p_text, const MarkdownParseOptions& p_options,
		const MarkdownThemeCache& p_theme, MermaidRenderCache& p_mermaid,
		const std::vector<int64_t>* p_source_offsets = nullptr);
	godot::String render_block(const MarkdownBlock& p_block, const MarkdownParseOptions& p_options,
		const MarkdownThemeCache& p_theme, MermaidRenderCache& p_mermaid, int32_t p_source_line_offset = 0);
	void rebuild_source_map(const godot::String& p_source, const std::vector<int64_t>& p_line_starts,
		int32_t p_prefix_block_count, const MarkdownThemeCache& p_theme);

public:
	void set_edit_composition(std::optional<TextCompositionSession> p_composition); // 保存临时候选及开始输入时的语法标记状态
	void set_edit_selection(std::optional<godot::Vector2i> p_selection) { edit_selection = p_selection; edit_projection_index_valid = false; } // 设置需要展开源码的选区
	void set_source_editing_range(std::optional<std::pair<int64_t, int64_t>> p_range) { source_editing_range = p_range; edit_projection_index_valid = false; } // 设置显式切换为源码编辑的块范围
	bool update_edit_selection(std::optional<godot::Vector2i> p_selection); // 更新源码选区并检查显隐状态是否变化
	void begin_edit_marker_latch() { edit_marker_latches.clear(); edit_marker_latching = true; } // 在鼠标选区拖动期间固定已显示的语法标记
	void end_edit_marker_latch() { edit_marker_latches.clear(); edit_marker_latching = false; edit_projection_index_valid = false; } // 结束鼠标选区拖动时重新计算语法标记
	int64_t source_at_point(const godot::Vector2& p_point, int64_t p_selection_anchor_rendered = -1,
		bool* r_prefer_following = nullptr) const; // 从文本或对象命中源码端点
	godot::Error update(const std::vector<MarkdownBlock>& p_blocks, const godot::String& p_source,
		const std::vector<int64_t>& p_line_starts,
		const MarkdownParseOptions& p_options,
		const MarkdownThemeCache& p_theme, godot::Control* p_owner, MermaidRenderCache& p_mermaid,
		const godot::Vector2i& p_viewport, const godot::String& p_base, const godot::Ref<CSSStyleSheet>& p_stylesheet);
	const godot::Ref<HTMLLayout>& get_layout() const { return layout; } // 获取全文共享的 HTML 排版对象
	double source_line_to_y(double p_line, int32_t p_line_count) const; // 将源码行映射为文档纵向位置
	double y_to_source_line(double p_y, int32_t p_line_count) const; // 将文档纵向位置映射为源码行
	int64_t source_offset_at(int64_t p_rendered) const; // 将选区端点定位到原始源码
	int64_t rendered_offset_at(int64_t p_source, bool p_prefer_following = true) const; // 在新 DOM 中恢复源码端点
	HTMLCaretPosition resolve_source_caret(int64_t p_source, bool p_trailing_affinity,
		int32_t p_visual_line_hint, bool p_prefer_following) const; // 通过源码边界或通用 DOM 插入点解析光标
	int64_t source_caret_at_boundary(const HTMLBoundary& p_boundary, bool p_prefer_following) const; // 将 DOM 边界定位到源码光标
	int64_t source_caret_at_rendered(int64_t p_rendered, bool p_prefer_following) const; // 将排版光标边界映射到源码边界
	int64_t rendered_caret_at_source(int64_t p_source, bool p_prefer_following) const; // 将源码光标边界映射到排版边界
	bool is_source_character_visible(int64_t p_source) const; // 检查源码字符是否参与当前排版文本
	bool has_source_caret_at_rendered(int64_t p_rendered) const; // 检查排版光标边界是否对应源码
	bool rendered_range_for_source_range(
		int64_t p_source_from,
		int64_t p_source_to,
		int64_t& r_rendered_from,
		int64_t& r_rendered_to
	) const; // 返回源码范围内可见文本对应的排版范围
	void invalidate_theme() { needs_reset = true; } // 保留布局实例并请求重建主题配置
	void clear(); // 清除文档、布局与资源缓存
	int32_t get_rebuilt_nodes() const { return rebuilt_nodes; } // 获取最近一次更新替换的顶层节点数
	int32_t get_retained_nodes() const { return retained_nodes; } // 获取最近一次更新复用的顶层节点数
};

}
