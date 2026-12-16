#ifndef DOCKIT_HTML_LAYOUT_H
#define DOCKIT_HTML_LAYOUT_H

#include "elements/html_input_element.h"
#include "elements/html_textarea_element.h"
#include "dom/html_selection.h"
#include "formats/html/css/css_types.h"
#include "formats/html/css/html_animation.h"
#include "formats/html/layout/html_geometry.h"
#include "formats/html/text/html_font_config.h"
#include "formats/html/text/html_text_layout.h"
#include "formats/html/text/html_text_navigation.h"
#include "formats/html/text/html_text_selection.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_set>
#include <string_view>
#include <vector>

namespace godot {
	class CanvasItem;
	class InputEvent;
	class InputEventKey;
	class Node;
	class StyleBox;
	class Texture2D;
	class Tween;
}

class HTMLLayout;
class HTMLElement;
class RSTDocumentCanvas;

namespace dockit {
	struct HTMLInteractionHost;
	class HTMLFormActions;
}

namespace dockit {
	struct HTMLPointerInput;
	bool dispatch_html_pointer_event(HTMLLayout& p_layout, const godot::StringName& p_type,
		const godot::Ref<HTMLElement>& p_target, const HTMLPointerInput& p_input, bool p_cancelable,
		const godot::Ref<HTMLElement>& p_related_target);
	void dispatch_html_hover_events(HTMLLayout& p_layout, const godot::TypedArray<HTMLElement>& p_previous,
		const godot::Vector2& p_position);
	bool dispatch_html_key_event(HTMLLayout& p_layout, const godot::StringName& p_type,
		const godot::Ref<HTMLElement>& p_target, const godot::InputEventKey& p_event);
	class HTMLDOM;
	class HTMLInteractionController;
	class MarkdownLayoutDocument;
	class HTMLPaintRecorder;
	class HTMLTextControlNode;
	enum class HTMLControlIcon;
	struct HTMLTextRenderEffects;
	struct HTMLTextReplacement;

	struct HTMLTextLanguageRange {
		godot::String language;
		int64_t start = 0;
		int64_t end = 0;
	};

	struct HTMLAnchor {
		godot::Rect2 bounds;
		std::weak_ptr<const litehtml::element> element;
	};

	enum class HTMLScrollInput {
		ignored,
		forwarded,
		handled
	};

	enum class HTMLHoverUpdate {
		unchanged,
		state_changed,
		paint_only,
		layout
	};

	using HTMLHitTestResult = std::optional<std::shared_ptr<litehtml::element>>;
	
	struct HTMLViewportStyle {
		HTMLScrollbarAppearance scrollbar;
		std::array<litehtml::overflow, 2> overflow{litehtml::overflow_auto, litehtml::overflow_auto};
		std::array<litehtml::overflow, 2> root_overflow{litehtml::overflow_visible, litehtml::overflow_visible};
		litehtml::scrollbar_gutter gutter = litehtml::scrollbar_gutter::automatic;
		litehtml::color_scheme scheme = litehtml::color_scheme::light;
	};
	
	struct HTMLSelectMenuRow {
		HTMLTextLayout text;
		godot::Color color;
		godot::Color background = godot::Color(0, 0, 0, 0);
		int64_t option_index;
		bool enabled;
		godot::String value;
		bool selected = false;
		godot::Ref<HTMLElement> option;
	};
}

class HTMLCanvasElement;
class HTMLAudioElement;
class HTMLVideoElement;
class HTMLDialogElement;
class HTMLStyleSheet;
class HTMLLabel;
class HTMLLabelCanvas;
class HTMLPrintLayout;

namespace dockit { struct HTMLLayoutStatistics; }

class HTMLLayout : public godot::RefCounted {
	GDCLASS(HTMLLayout, godot::RefCounted)

	friend class dockit::HTMLInteractionController;
	friend class dockit::HTMLFormActions;
	friend bool dockit::dispatch_html_pointer_event(HTMLLayout&, const godot::StringName&,
		const godot::Ref<HTMLElement>&, const dockit::HTMLPointerInput&, bool, const godot::Ref<HTMLElement>&);
	friend void dockit::dispatch_html_hover_events(HTMLLayout&, const godot::TypedArray<HTMLElement>&,
		const godot::Vector2&);
	friend bool dockit::dispatch_html_key_event(HTMLLayout&, const godot::StringName&,
		const godot::Ref<HTMLElement>&, const godot::InputEventKey&);
	friend class HTMLElement;
	friend class HTMLNode;
	friend class HTMLWindow;
	friend class HTMLImageElement;
	friend class HTMLCanvasElement;
	friend class HTMLAudioElement;
	friend class HTMLVideoElement;
	friend class ::HTMLDialogElement;
	friend class HTMLAnchorElement;
	friend class HTMLBaseElement;
	friend class HTMLLinkElement;
	friend class HTMLStyleElement;
	friend class HTMLStyleSheet;
	
	int64_t get_stylesheet_id(const HTMLElement& p_element);
	godot::Ref<HTMLStyleSheet> get_stylesheet(const HTMLElement& p_element);
	godot::String resolve_link_href(const godot::String& p_href, bool p_use_fallback = false) const;
	void push_modal(const std::shared_ptr<litehtml::element>& p_element);
	std::shared_ptr<litehtml::element> top_modal_node() const;
	godot::Ref<HTMLDialogElement> top_modal() const;
	godot::Ref<HTMLDialogElement> active_dialog() const;
	bool is_outside_dialog(const HTMLDialogElement& p_dialog, const godot::Vector2& p_point) const;
	godot::Vector2i modal_text_range() const;
	bool allows_modal_interaction(const litehtml::element& p_element) const;
	bool allows_modal_interaction(const godot::Ref<HTMLElement>& p_element) const;
	godot::Ref<HTMLElement> dialog_focus_target(const godot::Ref<HTMLDialogElement>& p_dialog) const;
	void rebuild_document_geometry(const godot::Vector2i& p_viewport_size, bool p_resolve_sticky = true);
	godot::TypedArray<HTMLVideoElement> video_elements() const;
	godot::PackedStringArray video_paths(const HTMLVideoElement& p_element) const;
	godot::Ref<godot::Texture2D> video_poster(const HTMLVideoElement& p_element);
	godot::Ref<godot::Texture2D> video_control_icon(dockit::HTMLControlIcon p_icon);
	void video_dimensions_changed();
	godot::PackedStringArray audio_sources(const HTMLAudioElement& p_element) const;
	godot::Ref<godot::Resource> audio_resource(const godot::String& p_path, bool p_fmod) const;
	godot::TypedArray<HTMLAudioElement> audio_elements() const;
	
	friend class HTMLInputElement;
	friend class HTMLTextAreaElement;
	friend class ::HTMLLabel;
	friend class ::HTMLLabelCanvas;
	friend class ::HTMLPrintLayout;
	friend class MarkdownLabelCanvas;
	friend class RSTDocumentCanvas;
	friend class HTMLRange;
	friend class HTMLAnimation;
	friend class dockit::HTMLDOM;
	friend class dockit::MarkdownLayoutDocument;
	
	dockit::HTMLTextLanguageRange get_text_language_range_at(int64_t p_offset, const godot::String& p_fallback) const;
	godot::Vector2i get_element_text_range(const godot::Ref<HTMLElement>& p_element) const;	// 返回元素子树在排版文本中的字符范围
	const std::vector<dockit::HTMLTextSourceRange>& get_text_source_ranges() const; // 批量读取缓存的 DOM 文本到排版字符范围
	int64_t document_text_offset(const dockit::HTMLBoundary& p_boundary, bool p_forward = true) const;
	dockit::HTMLBoundary text_boundary_at(int64_t p_offset, bool p_prefer_following = false) const;
	godot::TypedArray<godot::Rect2> range_client_rects(const HTMLRange& p_range) const;
	godot::Vector2i get_node_selection_offsets() const;
	bool set_node_selection_offsets(int64_t p_anchor, int64_t p_focus);
	void set_dom_selection_change_callback(const godot::Callable& p_callback);
	void set_element_scroll_callback(const godot::Callable& p_callback);

	struct State;
	std::unique_ptr<State> state;
	uint64_t parse_version = 0;
	bool uses_document_viewport = false;
	bool uses_owner_animation_clock = false;
	godot::ObjectID event_host_id;
	std::weak_ptr<dockit::HTMLInteractionHost> interaction_host;

	bool initialize_document(const godot::CharString& p_html);
	godot::Ref<HTMLElement> get_title_element() const;
	bool ensure_document_for_editing();
	dockit::HTMLDOM& get_dom() const;
	bool has_current_layout() const;
	const dockit::RenderGeometry* element_geometry(const HTMLElement& p_element) const;
	std::shared_ptr<litehtml::element> image_map_area_at(const std::shared_ptr<litehtml::element>& p_image,
		const godot::Vector2& p_position) const;
	std::shared_ptr<litehtml::render_item> offset_parent_of(const litehtml::render_item& p_item) const;
	godot::Vector2 element_client_size(const HTMLElement& p_element) const;
	godot::Vector2 element_client_offset(const HTMLElement& p_element) const;
	godot::Ref<HTMLElement> element_offset_parent(const HTMLElement& p_element) const;
	godot::Rect2 element_offset_rect(const HTMLElement& p_element) const;
	godot::Vector2 element_scroll_size(const HTMLElement& p_element) const;
	godot::Vector2 element_scroll_offset(const HTMLElement& p_element) const;
	godot::Error set_element_scroll_offset(const HTMLElement& p_element, const godot::Vector2& p_offset);
	godot::Error layout_viewport(const godot::Vector2i& p_viewport_size, const godot::Vector2i& p_media_size,
		const godot::Vector2i& p_viewport_unit_size);
	godot::Error reflow(const godot::Vector2i& p_viewport_size, const godot::Vector2i& p_media_size,
		const godot::Vector2i& p_viewport_unit_size);
	void record_paint();
	void compute_document_styles(bool p_invalidate_layout_cache = true);
	void restyle_document();
	void rebuild_render_tree();
	void dom_mutated();
	void dom_text_mutated();
	godot::Error prepare_viewport_styles(const godot::Vector2i& p_media_size);
	bool can_reuse_viewport_layout(const godot::Vector2i& p_media_size) const;
	dockit::HTMLLayoutStatistics* statistics();
	bool update_auto_content_visibility(const godot::Vector2i& p_viewport_size,
		const std::unordered_set<const litehtml::element*>& p_selected,
		std::unordered_set<const litehtml::element*>& r_revealed, bool p_test_only = false);
	std::unordered_set<const litehtml::element*> selected_auto_content() const;
	void request_auto_content_update();
	bool prepare_content_focus(const godot::Ref<HTMLElement>& p_element);
	void set_content_visibility_callbacks(const godot::Callable& p_update, const godot::Callable& p_selection);
	void set_resource_layout_callback(const godot::Callable& p_callback);
	void queue_resource_layout();
	static void remote_stylesheet_completed(const godot::String& p_url, const godot::String& p_final_url,
		const godot::String& p_text, uint64_t p_id, uint64_t p_version);
	void stylesheet_resource_changed();
	static void remote_image_completed(const godot::String& p_url, const godot::Ref<godot::Texture2D>& p_texture,
		uint64_t p_id, uint64_t p_version);
	void invalidate_styles();
	void queue_reflow();
	static void reflow_after_edit(uint64_t p_id, uint64_t p_version);
	void set_edit_callback(const godot::Callable& p_callback);
	bool is_interaction_target_available(const godot::Ref<HTMLElement>& p_element, bool p_after_layout) const;
	void set_transition_callback(const godot::Callable& p_callback);
	void update_transition_subscription();
	void disconnect_transition_frames();
	void sample_transition_frame(uint64_t p_version);
	bool has_active_css_animations() const;
	void advance_css_animations(double p_delta);
	void sample_css_animations(bool p_force = false);
	void dispatch_css_animation_events();
	double animation_clock_time() const;
	godot::Ref<HTMLAnimation> animation_handle(uint64_t p_track, bool p_transition);
	std::optional<dockit::css::PlaybackInfo> animation_info(uint64_t p_track, bool p_transition) const;
	bool control_animation(uint64_t p_track, bool p_transition, dockit::css::PlaybackCommand p_command, double p_value);
	godot::TypedArray<godot::Rect2> get_element_rects(const std::shared_ptr<litehtml::element>& p_element) const;
	std::shared_ptr<litehtml::element> hit_test_element(const godot::Vector2& p_position, bool* r_scrollbar = nullptr,
		bool p_text_selection = false) const;
	godot::Ref<HTMLElement> wrap_hit_element(std::shared_ptr<litehtml::element> p_element) const;
	dockit::HTMLHoverUpdate update_hover(const std::optional<godot::Vector2>& p_position,
		const dockit::HTMLHitTestResult& p_hit_test = {});
	godot::TypedArray<HTMLElement> get_hovered_elements() const;								// 返回当前悬停链，由最内层元素向外排列
	godot::String get_activatable_link_uri(const godot::Ref<HTMLElement>& p_element) const;
	godot::Ref<HTMLElement> get_button_ancestor(const godot::Ref<HTMLElement>& p_element) const;
	bool is_enabled_button(const godot::Ref<HTMLElement>& p_element) const;
	std::vector<dockit::HTMLSelectMenuRow> suggestion_menu_rows(const godot::Ref<HTMLElement>& p_element) const;
	std::vector<dockit::HTMLSelectMenuRow> select_menu_rows(const godot::Ref<HTMLElement>& p_element) const;
	godot::Ref<godot::Texture2D> get_control_icon(dockit::HTMLControlIcon p_icon) const;
	dockit::HTMLTextLayout shape_control_text(const godot::Ref<HTMLElement>& p_element, const godot::String& p_text,
		int p_size = 0, bool p_bold = false) const;
	godot::Vector2 get_image_intrinsic_size(const HTMLElement& p_element) const;
	godot::String get_image_current_src(const HTMLElement& p_element) const;
	bool is_focusable(const godot::Ref<HTMLElement>& p_element) const;
	bool is_element_connected(const godot::Ref<HTMLElement>& p_element) const;
	godot::Ref<HTMLElement> get_focus_ancestor(const godot::Ref<HTMLElement>& p_element) const;
	std::vector<godot::Ref<HTMLElement>> get_tab_elements(bool& r_has_focusable_elements) const;
	std::optional<godot::Vector2> input_local_point(const HTMLElement& p_input, const godot::Vector2& p_point) const;
	std::optional<godot::Vector2> input_caret_point(const HTMLElement& p_input) const;
	void update_input(dockit::HTMLTextControlNode& p_input);
	std::shared_ptr<dockit::HTMLTextControlNode> text_control(const godot::Ref<HTMLElement>& p_element) const;
	std::optional<dockit::HTMLPlaneTransform> input_inverse(const HTMLElement& p_input) const;
	struct ResizeTarget {
		godot::Ref<HTMLElement> element;
		dockit::HTMLPlaneTransform inverse;
		godot::Vector2 size;
		godot::Vector2i axes;
	};
	std::optional<ResizeTarget> resize_grip_at(const godot::Vector2& p_point) const;
	bool resize_element(const godot::Ref<HTMLElement>& p_element, const godot::Vector2& p_size, const godot::Vector2i& p_axes);
	godot::Vector2 scroll_overflow(const godot::Vector2& p_position, const godot::Vector2& p_delta,
		godot::Node* p_pan_owner, const godot::Callable& p_changed);
	void refresh_overflow_paint(bool p_moved_boxes);
	void rebuild_scroll_geometry();
	std::optional<dockit::HTMLScrollTarget> scroll_element_into_view(const litehtml::element& p_element,
		std::optional<float> p_align, bool p_allow_fallback, godot::Node& p_owner, const godot::Callable& p_changed,
		const dockit::HTMLScrollOptions* p_options = nullptr);
	bool viewport_uses_smooth_scroll() const;
	godot::Vector2i viewport_snap_axes() const;
	dockit::HTMLSnapResult snap_viewport(const godot::Vector2& p_viewport, dockit::HTMLSnapRequest p_request);
	dockit::HTMLSnapResult snap_nested(const litehtml::render_item& p_container, dockit::HTMLSnapRequest p_request);
	void resnap_nested(const godot::Vector2i& p_viewport_size);
	static godot::Ref<godot::Tween> start_scroll_tween(godot::Node& p_owner, const godot::Callable& p_update);
	static godot::Ref<godot::Tween> start_snap_timer(godot::Node& p_owner, const godot::Callable& p_callback);
	void queue_nested_snap(const std::shared_ptr<litehtml::element>& p_element, const godot::Vector2i& p_axes,
		godot::Node& p_owner, const godot::Callable& p_changed);
	void cancel_nested_snap(const litehtml::element& p_element);
	static void settle_nested_pan(uint64_t p_layout_id, uint64_t p_motion_id);
	bool settle_nested_snap(const litehtml::element& p_element, const godot::Vector2i& p_axes);
	static void advance_nested_scroll(double p_fraction, uint64_t p_layout_id, uint64_t p_motion_id);
	void cancel_nested_scroll(const litehtml::element& p_element);
	godot::Rect2 viewport_scroll_region(const godot::Rect2& p_viewport) const;
	void set_viewport_scroll_offset(const godot::Vector2i& p_offset);
	void set_viewport_gutters(const godot::Vector2& p_gutters);
	void draw_viewport_background(godot::CanvasItem& p_canvas, const godot::Vector2& p_position,
		const godot::Rect2& p_clip, const godot::Vector2& p_viewport_origin);
	dockit::HTMLViewportStyle get_viewport_style() const;
	bool can_skip_hover_base_layout(const godot::Vector2i& p_media_size) const;
	void complete_hover_layout();
	litehtml::color_scheme get_element_color_scheme(const godot::Ref<HTMLElement>& p_element) const;
	dockit::HTMLTextLayout shape_element_text(const godot::Ref<HTMLElement>& p_element, const godot::String& p_text) const;
	bool update_preferred_color_scheme();
	godot::Vector2 viewport_contained_scroll(const godot::Vector2& p_delta) const;
	static godot::Vector2 scroll_input_steps(const godot::Ref<godot::InputEvent>& p_event);
	static bool forward_scroll_remainder(const godot::Ref<godot::InputEvent>& p_event, const godot::Vector2& p_remaining);
	void flush_input_paint();
	void repaint_input();
	bool set_interaction_pseudo(const godot::Ref<HTMLElement>& p_element, const char* p_name, bool p_enabled);
	void mark_styles_pending();
	void set_print_media(bool p_enabled);
	int pending_resource_count() const;
	int get_failed_remote_resource_count() const;
	const dockit::HTMLPaintRecorder* get_paint_recorder() const;
	std::string_view get_cursor_at(const godot::Vector2& p_position, bool& r_over_link, bool* r_over_selectable_text) const;
	void record_css_diagnostics();
	bool refresh_cssom();
	struct CSSOMSheet;
	std::vector<CSSOMSheet> collect_stylesheets();
	bool is_stylesheet_handle_current(const HTMLStyleSheet& p_sheet) const;
	uint64_t css_rule_revision(int64_t p_stylesheet) const;
	godot::String get_css_rule_text(int64_t p_stylesheet, const godot::PackedInt32Array& p_path);
	godot::PackedStringArray get_css_rule_children(int64_t p_stylesheet, const godot::PackedInt32Array& p_path);
	godot::Error set_css_rule_text(int64_t p_stylesheet, const godot::PackedInt32Array& p_path,
		const godot::String& p_text);
	godot::Error edit_css_rule_nested(int64_t p_stylesheet, const godot::PackedInt32Array& p_parent_path,
		int64_t p_index, const godot::String* p_text);
	godot::Error edit_css_rule(int64_t p_stylesheet, int64_t p_index, const godot::String* p_rule);
	godot::TypedArray<godot::Dictionary> get_css_diagnostics_for(const litehtml::element& p_element) const;
	godot::String get_css_diagnostic_tooltip(const godot::Vector2& p_position) const;

protected:
	static void _bind_methods();

public:
	void set_event_host_id(godot::ObjectID p_id) { event_host_id = p_id; }						// 设置事件宿主标识
	uint64_t get_event_host_id() const { return uint64_t(event_host_id); }						// 获取事件宿主标识
	void set_interaction_host(const std::shared_ptr<dockit::HTMLInteractionHost>& p_host) { interaction_host = p_host; }
	std::shared_ptr<dockit::HTMLInteractionHost> get_interaction_host() const { return interaction_host.lock(); }
	godot::TypedArray<HTMLAnimation> get_animations(
		const godot::Ref<HTMLElement>& p_element = {}
	);																							// 返回 CSS 动画、过渡和脚本动画
	godot::Ref<HTMLAnimation> animate(
		const godot::Ref<HTMLElement>& p_element,
		const godot::TypedArray<godot::Dictionary>& p_keyframes,
		const godot::Dictionary& p_options = {}
	);																							// 创建并播放脚本关键帧动画
	godot::Dictionary get_computed_style(
		const godot::Ref<HTMLElement>& p_element,
		const godot::String& p_pseudo = ""
	);																							// 返回计算样式快照
	godot::String get_computed_style_property(
		const godot::Ref<HTMLElement>& p_element,
		const godot::String& p_name,
		const godot::String& p_pseudo = ""
	);																							// 返回指定属性的计算值
	godot::TypedArray<godot::Dictionary> get_stylesheets();										// 返回作者样式表及其布局内标识
	godot::TypedArray<HTMLStyleSheet> get_stylesheet_objects(bool p_include_default = true);	// 获取当前布局使用的 CSSStyleSheet 资源
	godot::TypedArray<godot::Dictionary> get_matched_css_declarations(
		const godot::Ref<HTMLElement>& p_element,
		const godot::String& p_pseudo = ""
	);																							// 获取元素及伪类匹配到的 CSS 声明
	godot::PackedStringArray get_css_rules(int64_t p_stylesheet);								// 返回样式表顶层规则的快照
	godot::Error insert_rule(
		int64_t p_stylesheet,
		const godot::String& p_rule,
		int64_t p_index = 0
	);																							// 插入一条顶层 CSS 规则
	godot::Error delete_rule(int64_t p_stylesheet, int64_t p_index);							// 删除指定的顶层 CSS 规则
	bool supports_css(
		const godot::String& p_property_or_condition,
		const godot::String& p_value = ""
	) const;																					// 验证 CSS 属性值或支持条件
	bool supports_selector(const godot::String& p_selector) const;								// 验证 CSS 选择器是否受支持
	bool matches_media(const godot::String& p_query) const;										// 查询当前布局是否匹配媒体条件

	void set_css_diagnostics_enabled(bool p_enabled);											// 设置是否收集 CSS 声明诊断
	bool is_css_diagnostics_enabled() const;													// 返回是否收集 CSS 声明诊断
	godot::TypedArray<godot::Dictionary> get_css_diagnostics() const;							// 返回最近一轮样式计算的诊断快照

	bool advance_embedded_images(double p_delta); // 推进宿主嵌入图像动画
	void update_embedded_textures(const godot::Dictionary& p_textures); // 更新宿主嵌入对象纹理并使布局失效

	struct LinkHit {
		godot::String uri;
		uintptr_t id = 0;
	};

	void set_layout_statistics_enabled(bool p_enabled);											// 设置布局性能统计开关
	bool is_layout_statistics_enabled() const;													// 返回是否启用布局性能统计
	godot::Dictionary get_layout_statistics() const;											// 获取累计阶段计数和微秒耗时
	void reset_layout_statistics();																// 清空统计而不使布局缓存失效

	HTMLLayout();
	~HTMLLayout() override;

	godot::Error parse(const godot::String& p_html,
		const godot::String& p_root_subfolder = "res://",
		const godot::String& p_stylesheet = ""
	);																							// 解析 HTML 和附加样式，替换当前布局的文档
	godot::Error parse_source(const godot::String& p_html,
		const godot::String& p_root_subfolder,
		const godot::String& p_stylesheet,
		const godot::Dictionary& p_textures,
		const godot::String& p_source_path = {},
		bool p_fit_images = false,
		const godot::String& p_default_stylesheet = {},
		const dockit::HTMLFontConfig& p_fonts = {},
		const godot::Dictionary& p_stylesheet_resources = {},
		const godot::Dictionary& p_local_fonts = {},
		const godot::Dictionary& p_image_dpi = {},
		const godot::Dictionary& p_image_orientations = {},
		const godot::Dictionary& p_svg_clip_sources = {},
		const godot::Dictionary& p_audio_streams = {},
		const godot::Dictionary& p_video_sources = {}
	);																							// 使用指定字体、样式表和资源依赖解析 HTML 并替换当前文档
	godot::Error layout(const godot::Vector2i& p_viewport_size);								// 按给定视口尺寸排版并更新几何
	godot::Error layout_embedded_block(const godot::Vector2i& p_viewport_size);					// 为外层排版器保留完整块的几何和文字
	godot::Vector2i get_content_size() const;													// 返回最近一次成功排版的内容尺寸
	godot::String get_plain_text() const;														// 返回排版后的可复制文本
	godot::String get_accessible_text() const;													// 返回应用 CSS 替代文本后的无障碍文本
	dockit::HTMLVisualCaret get_text_caret_position(int64_t p_offset, bool p_trailing_affinity = false,
		int32_t p_visual_line_hint = -1) const;
	dockit::HTMLCaretPosition resolve_caret(int64_t p_offset, bool p_trailing_affinity = false,
		int32_t p_visual_line_hint = -1) const;
	dockit::HTMLCaretPosition resolve_caret(const dockit::HTMLBoundary& p_boundary) const;
	void set_external_caret_stops(std::vector<dockit::HTMLVisualCaret> p_stops);
	dockit::HTMLCaretPosition hit_test_caret(const godot::Vector2& p_position) const;
	dockit::HTMLCaretPosition move_caret_horizontal(int64_t p_offset, bool p_trailing_affinity, int p_direction,
		int32_t p_visual_line_hint = -1) const;
	dockit::HTMLCaretPosition move_caret_vertical(int64_t p_offset, bool p_trailing_affinity, float p_target_x, int p_direction,
		int32_t p_visual_line_hint = -1, const std::function<bool(int64_t)>& p_is_navigable = {}) const;
	dockit::HTMLCaretPosition move_caret_vertical(const dockit::HTMLBoundary& p_boundary, float p_target_x, int p_direction,
		const std::function<bool(int64_t)>& p_is_navigable = {}) const;
	dockit::HTMLVisualCaret move_text_caret_vertical(int64_t p_offset, bool p_trailing_affinity,
		float p_target_x, int p_direction, int32_t p_visual_line_hint = -1,
		const std::function<bool(int64_t)>& p_is_navigable = {}) const;
	godot::Rect2 get_text_caret_rect(int64_t p_offset) const; // 获取文本光标的排版矩形
	int64_t hit_test_text(const godot::Vector2& p_position) const;								// 返回离指定文档坐标最近的文本光标偏移
	bool hit_test_selectable_text(
		const godot::Vector2& p_position,
		bool* r_blank = nullptr
	) const;																					// 检查是否命中可选择的文字，并可选地报告空白命中
	dockit::HTMLSelectionPoint selection_point_at(const godot::Vector2& p_position) const;		// 获取指定坐标对应的文本选区边界点
	godot::String get_copyable_text(int64_t p_from, int64_t p_to) const;						// 提取指定文本范围内可复制的内容
	godot::TypedArray<godot::Rect2> get_selection_rects(
		int64_t p_from,
		int64_t p_to
	) const;																					// 返回文本范围在文档坐标中的可见选区矩形
	void draw(godot::CanvasItem* p_canvas,
		const godot::Vector2& p_position = {},
		const godot::Rect2& p_clip = {}
	);																							// 在画布绘制回调中按给定位置和裁剪区域绘制 HTML
	void draw_overlay_rect(godot::CanvasItem* p_canvas, const godot::Rect2& p_rect,
		const godot::Rect2& p_clip, const godot::Color& p_color);
	void draw_with_highlights(
		godot::CanvasItem* p_canvas,
		const godot::Vector2& p_position,
		const godot::Rect2& p_clip,
		const godot::Vector2i& p_selection,
		const godot::StyleBox* p_selection_style,
		const godot::Color& p_selection_color,
		const godot::Vector2i& p_search = {},
		const godot::StyleBox* p_search_style = nullptr,
		const godot::Vector2& p_viewport_origin = {}
	);																							// 在指定画布上绘制 HTML，并显示选区与搜索高亮
	void draw_with_text_effects(
		godot::CanvasItem* p_canvas,
		const godot::Vector2& p_position,
		const godot::Rect2& p_clip,
		const godot::Vector2i& p_selection,
		const godot::StyleBox* p_selection_style,
		const godot::Color& p_selection_color,
		const godot::Vector2i& p_search,
		const godot::StyleBox* p_search_style,
		const godot::Vector2& p_viewport_origin,
		const dockit::HTMLTextRenderEffects& p_text_effects,
		const std::vector<dockit::HTMLTextReplacement>* p_replacements = nullptr
	); // 在指定画布上使用主题文字效果绘制 HTML
	void draw_selection_drag_image(godot::CanvasItem* p_canvas, const godot::Vector2i& p_selection,
		const godot::Vector2& p_position, const godot::Rect2& p_clip);							// 绘制文本选区的拖拽预览图像
	godot::String get_link_at(const godot::Vector2& p_position) const;							// 返回指定文档坐标处链接的原始 href
	LinkHit find_link_at(
		const godot::Vector2& p_position,
		godot::Ref<HTMLElement>* r_element = nullptr
	) const;																					// 命中文档坐标处的链接，可同时写出命中的元素
	godot::Rect2 get_anchor_rect(const godot::String& p_id) const;								// 返回指定 HTML ID 的锚点矩形
	const godot::HashMap<godot::String, dockit::HTMLAnchor>& get_anchors() const;				// 提供当前布局的锚点位置及节点
	std::optional<dockit::HTMLScrollTarget> scroll_anchor_into_view(const godot::String& p_id, float p_align,
		godot::Node& p_owner, const godot::Callable& p_changed = {});							// 滚动文档使指定锚点进入可视区域
	std::optional<dockit::HTMLScrollTarget> scroll_element_into_view(const godot::Ref<HTMLElement>& p_element,
		std::optional<float> p_align, godot::Node& p_owner, const godot::Callable& p_changed,
		const dockit::HTMLScrollOptions* p_options = nullptr);									// 滚动容器使目标元素进入可视区域
	void cancel_scroll_activity();																// 取消当前滚动动画和惯性活动
	godot::Ref<HTMLElement> create_element(const godot::String& p_tag_name);					// 创建同一布局中尚未插入文档的元素
	godot::Ref<HTMLDocumentFragment> create_document_fragment();								// 创建属于当前布局的空片段
	godot::Ref<HTMLDocumentNode> get_document_node() const;										// 返回实时文档的节点句柄
	godot::Ref<HTMLRange> create_range();														// 创建关联当前文档的实时范围
	godot::Ref<HTMLSelection> get_selection() const;											// 返回文档的节点选区
	godot::Ref<HTMLElement> get_document_element() const;										// 返回文档的根元素
	godot::Ref<HTMLElement> get_head() const;													// 返回文档的 head 元素
	godot::Ref<HTMLElement> get_body() const;													// 返回文档的 body 或 frameset 元素
	godot::String get_base_uri() const;															// 返回当前文档解析相对 URL 时使用的基准
	godot::String get_title() const;															// 返回归并空白后的文档标题
	godot::Error set_title(const godot::String& p_title);										// 设置当前布局中的文档标题
	godot::TypedArray<HTMLElement> get_elements_by_tag_name(
		const godot::String& p_name
	) const;																					// 按标签名查找文档元素
	godot::TypedArray<HTMLElement> get_elements_by_class_name(
		const godot::String& p_names
	) const;																					// 按类名查找文档元素
	godot::TypedArray<HTMLElement> get_elements_by_name(const godot::String& p_name) const;		// 按 name 属性查找文档元素
	godot::Ref<HTMLTextNode> create_text_node(const godot::String& p_data);						// 创建分离文本节点
	godot::Ref<HTMLCommentNode> create_comment(const godot::String& p_data);					// 创建分离注释节点
	godot::Ref<HTMLDocumentFragment> parse_fragment_with_sources(const godot::String& p_html,
		std::vector<dockit::HTMLParsedSourceSpan>& r_sources); // 解析完整正文并记录原始 HTML 字节范围

	godot::Ref<HTMLDocumentFragment> parse_fragment(
		const godot::String& p_html,
		const godot::Ref<HTMLElement>& p_context = {}
	);																							// 解析可独立插入的片段
	godot::Ref<HTMLDocumentFragment> import_fragment(
		const godot::Ref<HTMLDocumentFragment>& p_fragment
	);																							// 深复制片段到当前布局
	godot::Ref<HTMLDocumentFragment> adopt_fragment(
		const godot::Ref<HTMLDocumentFragment>& p_fragment
	);																							// 将分离片段迁到当前布局
	godot::Ref<HTMLElement> import_node(
		const godot::Ref<HTMLElement>& p_element,
		bool p_deep = false
	);																							// 在当前布局中创建分离副本，可选复制后代
	godot::Ref<HTMLElement> adopt_node(const godot::Ref<HTMLElement>& p_element);				// 将整棵子树迁到当前布局，保持分离并保留原句柄
	godot::Ref<HTMLElement> query_selector(const godot::String& p_selector) const;				// 按文档顺序返回第一个匹配元素
	godot::TypedArray<HTMLElement> query_selector_all(
		const godot::String& p_selector
	) const;																					// 按文档顺序返回所有匹配元素的去重数组
	godot::Ref<HTMLElement> get_element_by_id(const godot::String& p_id) const;					// 按区分大小写的 HTML ID 查找第一个元素
	godot::Ref<HTMLElement> get_element_at(const godot::Vector2& p_position) const;				// 返回文档坐标处考虑裁剪后的最上层元素
	godot::TypedArray<HTMLElement> get_elements_at(const godot::Vector2& p_position) const;		// 按命中顺序返回文档坐标下的元素
	std::optional<dockit::HTMLScrollbarDrag> scrollbar_at(
		const godot::Vector2& p_position
	) const;																					// 获取命中的滚动条和滑块抓取位置
	void update_scrollbar_hover(const std::optional<godot::Vector2>& p_position,
		const dockit::HTMLHitTestResult& p_hit_test = {});										// 更新滚动条的可见悬停状态
	void set_scrollbar_theme(const godot::Color& p_track, const godot::Color& p_thumb,
		const godot::Color& p_thumb_hover, const godot::Color& p_thumb_pressed);										// 设置布局滚动条的宿主主题颜色
	void set_scrollbar_pressed(const std::optional<dockit::HTMLScrollbarDrag>& p_drag);			// 更新滚动条的可见按压状态
	void drag_scrollbar(
		const dockit::HTMLScrollbarDrag& p_drag,
		const godot::Vector2& p_position
	);																							// 按文档坐标移动滑块
	void finish_scrollbar_drag(const dockit::HTMLScrollbarDrag& p_drag);						// 结束滚动条拖动并提交最终滚动位置
	dockit::HTMLScrollInput scroll_overflow_from_input(
		const godot::Vector2& p_position,
		const godot::Ref<godot::InputEvent>& p_event,
		godot::Node& p_owner,
		const godot::Callable& p_changed = {}
	);																							// 根据输入事件滚动可溢出的元素
	std::optional<godot::Rect2> get_element_scroll_bounds(
		const godot::Ref<HTMLElement>& p_element
	) const;																					// 获取同一布局中目标元素可用于滚动定位的边界
	godot::String get_render_error() const;														// 返回最近的解析或排版错误
	void clear();																				// 清空文档及排版结果并使元素句柄失效
};

#endif
