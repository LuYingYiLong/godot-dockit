#pragma once

#include "markdown_label.h"

#include <utility>

class MarkdownLabelCanvas : public Control {
	GDCLASS(MarkdownLabelCanvas, Control);

	friend class MarkdownLabel;

private:
	struct SourceRevealSelection {
		String source_text;
		int64_t source_line_start = 0;
		int64_t rendered_from = 0;
		int64_t rendered_to = 0;
		int64_t source_prefix_start = 0;
		int64_t source_prefix_end = 0;
		int64_t source_trigger_from = 0;
		int64_t source_trigger_to = 0;
		int32_t heading_level = 1;
		Ref<TextLine> text_line;
		Vector2 position;
		int64_t source_selection_anchor = 0;
		int64_t source_selection_caret = 0;
		float pointer_x_offset = 0.0f;
		float pointer_alignment_x = 0.0f;
		bool pointer_aligned = false;
	};

	std::vector<SourceRevealSelection> source_reveal_selections;
	float selection_pointer_x_offset = 0.0f;
	Rect2 selection_pointer_remap_rect;
	MarkdownLabel* label = nullptr;
	dockit::MarkdownEditController editor;
	std::optional<std::pair<int64_t, int64_t>> active_source_edit_range;
	std::optional<dockit::TextEditRange> active_source_edit_positions;
	int64_t pending_edit_parse_offset = -1;
	String edit_parsed_text;
	uint32_t edit_parsed_options = UINT32_MAX;
	bool edit_active = false;
	bool edit_dragging = false;
	bool edit_drag_pending = false;
	bool edit_drag_update_pending = false;
	Vector2 edit_drag_position;
	std::optional<int32_t> edit_ime_window;
	std::optional<Vector2i> edit_ime_position;
	Ref<HTMLLayout> edit_caret_overlay_layout;
	bool edit_ime_sync_pending = false;
	std::optional<float> edit_preferred_x;
	bool edit_caret_trailing_affinity = false;
	int32_t edit_caret_visual_line = -1;
	bool edit_anchor_source_prefer_following = true;
	bool edit_caret_source_prefer_following = true;
	bool edit_caret_visible = true;
	double edit_caret_blink_elapsed = 0.0;
	bool process_edit_input(const Ref<InputEvent>& p_event);
	void apply_edit(bool p_text_changed, bool p_reveal_caret = true);
	void flush_edit_action_notifications();
	void publish_edit_state();
	bool insert_edit_text(const String& p_text, int32_t p_merge_kind = 0, const String& p_source = "typing");
	bool replace_edit_range(int64_t p_from, int64_t p_to, const String& p_text, int32_t p_merge_kind = 0,
		std::optional<Vector2i> p_before = {}, const String& p_source = "api");
	void sync_edit_selection(bool p_reveal_caret = true);
	void reset_edit_caret_blink();
	Rect2 edit_caret_rect() const;
	void update_edit_ime(const Rect2* p_caret = nullptr);
	int64_t edit_selection_source_at(const Vector2& p_position, int64_t p_anchor, bool* r_prefer_following = nullptr) const;
	void flush_edit_drag_selection(const Vector2& p_position);
	void close_edit_ime();
	void edit_ime_updated();
	void flush_edit_ime_update();
	void draw_edit_caret();
	String raw_text;
	Dictionary pending_edit_change;
	bool pending_edit_changed = false;
	String edit_action_text_before;
	Vector2i edit_action_selection_before;
	Dictionary edit_action_context_before;
	uint64_t edit_action_revision_before = 0;
	uint64_t next_edit_token = 1;
	Vector2i notified_edit_selection;
	Dictionary notified_edit_context;
	bool notified_can_undo = false;
	bool notified_can_redo = false;
	bool edit_state_notified = false;
	String plain_text;
	std::vector<MarkdownCanvasItem> items;
	std::vector<MarkdownCanvasLine> lines;
	bool layout_dirty = true;
	bool rebuilding_layout = false;
	bool dragging_selection = false;
	bool selection_dragged = false;
	bool selection_drag_attempt = false;
	bool pointer_update_queued = false;
	bool internal_processing_enabled = false;
	PopupMenu* menu = nullptr;
	int64_t selection_anchor = 0;
	int64_t selection_caret = 0;
	dockit::HTMLSelectionPoint selection_origin;
	int64_t search_match_start = -1;
	int64_t search_match_end = -1;
	Vector2 press_position;
	bool pressed_markdown = false;
	bool pressed_blank = false;
	int32_t rendered_block_count = 0;
	float content_height = 1.0f;
	float layout_width = 0.0f;
	int32_t layout_height = 0;
	int32_t layout_html_height = 0;
	struct HTMLScrollbarGesture {
		Ref<HTMLLayout> layout;
		dockit::HTMLScrollbarDrag drag;
		Vector2 origin;
	};
	std::optional<HTMLScrollbarGesture> html_scrollbar_drag;
	godot::Ref<HTMLLayout> hovered_html_scrollbar_layout;
	godot::Ref<HTMLLayout> touch_layout;
	Vector2 touch_layout_origin;
	int touch_pointer_id = -1;
	void update_html_scrollbar_hover(const godot::Ref<HTMLLayout>& p_layout, const godot::Vector2& p_point = {});
	Ref<HTMLLayout> pressed_html_layout;
	dockit::HTMLInteractionController html_interaction;
	uintptr_t pressed_html_link = 0;
	Dictionary anchor_offsets;
	struct HTMLAnchorSource {
		Ref<HTMLLayout> layout;
		float top;
	};
	HashMap<String, HTMLAnchorSource> html_anchor_sources;
	HashMap<String, float> footnote_reference_offsets;
	HashMap<String, float> footnote_definition_offsets;

	MarkdownThemeCache theme_cache;
	MermaidRenderCache mermaid_cache;

	MarkdownParserState parser_state;
	dockit::MarkdownLayoutDocument layout_document;
	std::vector<MarkdownBlock> cached_blocks;
	std::vector<int64_t> source_line_starts{ 0 };
	bool source_line_starts_match_editor_text = true;
	int32_t parsed_source_line_count = 0;
	bool streaming_enabled = false;
	bool deferred_layout_enabled = true;
	bool pending_stream_parse = false;
	int32_t max_unstable_lines = 32;
	int32_t layout_flush_interval_msec = 33;
	double pending_layout_elapsed_msec = 0.0;

	void mark_layout_dirty();
	void refresh_source_reveal_selection(int64_t p_preserve_source_line = -1);
	void update_source_reveal_visibility(int64_t p_active_source_line = -1);
	String get_selected_copy_text();
	void reset_source_line_starts();
	void update_source_line_starts(int64_t p_offset, int64_t p_removed_length, const godot::String& p_inserted);
	void append_source_line_starts(int64_t p_previous_length);
	MarkdownParseOptions get_parse_options() const;
	void parse_current_text_incremental();
	void build_theme_cache();
	void _generate_context_menu();
	void _update_context_menu();
	Key _get_menu_action_accelerator(const String& p_action);
	void rebuild_layout();
	double get_offset_for_source_line(double p_line, int32_t p_line_count);
	double get_source_line_at_offset(double p_offset, int32_t p_line_count);
	Rect2 get_visible_content_rect() const;
	Rect2 get_html_visible_rect() const;
	bool is_rect_visible(const Rect2& p_rect, const Rect2& p_visible_rect) const;
	Ref<HTMLLayout> html_at_position(const Vector2& p_position, Vector2& r_local_position, int64_t* r_offset = nullptr) const;
	dockit::HTMLSelectionPoint selection_point_at(const Vector2& p_position) const;
	void extend_document_selection(const Vector2& p_position);
	void scroll_html_input(const Vector2& p_position, const Ref<InputEvent>& p_event);
	void on_margin_gui_input(const Ref<InputEvent>& p_event);
	void update_pointer(const Vector2& p_position);
	bool source_reveal_contains_point(const Vector2& p_position) const;
	SourceRevealSelection* source_reveal_at_point(const Vector2& p_position);
	const SourceRevealSelection* source_reveal_at_point(const Vector2& p_position) const;
	int64_t source_reveal_hit_test(const SourceRevealSelection& p_reveal, const Vector2& p_position) const;
	void align_source_reveal_pointer(SourceRevealSelection& p_reveal, const Vector2& p_position);
	void queue_pointer_update();
	void refresh_pointer();
	static void refresh_after_html_edit(uint64_t p_canvas);
	int64_t hit_test_document(const Vector2& p_position) const;
	String link_uri_at_position(const Vector2& p_position) const;
	String link_uri_at_character(int64_t p_character) const;
	String image_tooltip_at_position(const Vector2& p_position) const;
	float footnote_target_at_position(const Vector2& p_position) const;
	String footnote_id_at_character(int64_t p_character, bool p_reference) const;
	int64_t line_column_to_offset(int32_t p_line, int32_t p_column) const;
	Vector2i offset_to_line_column(int64_t p_offset) const;
	bool has_selection() const;
	bool is_character_selected(int64_t p_character) const;
	bool is_position_inside_selection(const Vector2& p_position);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	MarkdownLabelCanvas();
	~MarkdownLabelCanvas();

	void _gui_input(const Ref<InputEvent>& p_event) override;									// 处理控件收到的 GUI 输入事件
	void _draw() override;																		// 绘制文档内容
	bool _can_drop_data(const Vector2& p_position, const Variant& p_data) const override;		// 检查可编辑文本拖放
	void _drop_data(const Vector2& p_position, const Variant& p_data) override;					// 插入或移动拖放源码
	Variant _get_drag_data(const Vector2& p_at_position) override;								// 根据当前位置构造拖动数据
	Vector2 _get_minimum_size() const override;													// 返回控件所需的最小尺寸

	void set_label(MarkdownLabel* p_label);														// 将画布绑定到所属的 Markdown 标签控件
	void focus_modal_dialog();
	void set_markdown_text(const String& p_text);												// 设置要显示的 Markdown 文本
	String resolve_image_uri(const String& p_uri, bool p_html) const;							// 将 Markdown 或 HTML 图像 URI 解析为资源路径
	int32_t get_layout_height() const;															// 返回画布当前内容的排版高度
	void append_text_incremental(const String& p_delta);										// 将增量文本追加到当前 Markdown 文档
	void finish_stream();																		// 结束当前流式输入并刷新待处理排版
	void clear_document();																		// 清除当前文档内容及其渲染状态
	void set_streaming_enabled(bool p_enabled);													// 设置流式渲染功能
	void set_max_unstable_lines(int32_t p_lines);												// 设置流式解析的不稳定行数上限
	void set_deferred_layout_enabled(bool p_enabled);											// 设置延迟排版功能
	bool is_deferred_layout_enabled() const;													// 返回是否启用延迟排版功能
	void set_layout_flush_interval_msec(int32_t p_msec);										// 设置排版刷新间隔
	int32_t get_layout_flush_interval_msec() const;												// 返回排版刷新间隔
	bool flush_pending_layout();																// 立即处理等待中的排版更新
	void request_local_image(const String& p_uri);												// 请求加载指定的本地图片
	void refresh_image_content();																// 刷新文档中图片的加载与显示状态
	static void remote_image_completed(
		const String& p_url,
		const Ref<Texture2D>& p_texture,
		uint64_t p_canvas
	);																							// 处理远程图片加载完成后的画布更新
	static void refresh_after_html_resource(uint64_t p_canvas);									// 处理 HTML 资源加载完成后的画布更新
	void update_internal_processing();															// 根据待处理资源更新内部处理状态
	bool process_pending_local_images();														// 处理等待加载的本地图片并返回是否有变化
	bool update_gif_animations(double p_delta);													// 按时间增量更新 GIF 动画并返回是否有变化
	void select_all();																			// 选中当前文档中的全部可选文本
	Dictionary get_edit_context() const;														// 返回当前编辑上下文与表格单元格源码范围
	Error execute_edit_command(MarkdownLabel::EditCommand p_command);							// 执行表格结构编辑命令
	bool can_execute_edit_command(MarkdownLabel::EditCommand p_command) const;					// 检查表格结构编辑命令是否可执行
	Error set_active_block_source_editing(bool p_enabled);										// 切换当前块的完整源码显示
	void select_between_points(const Vector2& p_from, const Vector2& p_to);						// 按两个画布坐标设置文本选区
	String get_link_uri_at_point(const Vector2& p_position);									// 返回指定坐标处链接的 URI
	void clear_selection();																		// 清除当前文本选区
	Vector2i search(
		const String& p_text,
		int32_t p_flags,
		int32_t p_from_line,
		int32_t p_from_column
	);																							// 从指定行列开始查找符合条件的文本
	String get_selected_text() const;															// 返回当前选区中的文本
	int32_t get_rendered_block_count();															// 返回当前文档中已渲染的块数量
	Ref<HTMLLayout> get_html_layout();															// 返回控件当前使用的内部 HTML 排版对象
	String get_rendered_html();																	// 返回当前排版 DOM 中 body 的 HTML 内容
	float get_content_height();																	// 返回当前文档内容的总高度
	bool has_anchor(const String& p_anchor) const;												// 检查文档中是否存在指定锚点
	PackedStringArray get_anchors() const;														// 返回文档中所有锚点标识
	float get_anchor_offset(const String& p_anchor) const;										// 返回指定锚点在文档中的纵向偏移
	std::optional<float> scroll_to_html_anchor(const String& p_anchor, float p_align);			// 将 HTML 锚点滚动到视口中的对齐位置
	float get_search_result_y() const;															// 返回当前搜索结果的纵向位置
	float get_bottom_position() const;															// 返回文档内容底部的纵向位置
	PopupMenu* get_menu();																		// 返回控件的上下文菜单
	bool is_menu_visible() const;																// 返回上下文菜单当前是否可见
	void menu_option(int p_option);																// 执行指定的上下文菜单选项
};
