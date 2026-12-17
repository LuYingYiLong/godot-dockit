#pragma once

#include <godot_cpp/classes/os.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/string.hpp>

namespace dockit {

// 统计由宿主布局持有，关闭时不读取时钟
struct HTMLLayoutStatistics {
	enum Stage { REFRESH_REQUEST, REFRESH, STYLE, RENDER_TREE, MEASUREMENT, MEASUREMENT_HIT,
		LAYOUT, GEOMETRY, PAINT, TEXT_INDEX, ANCHORS, TAB_ORDER, SCROLLBAR, INTERACTION, HOVER,
		MARKDOWN_PARSE, MARKDOWN_RETAINED_NODE, MARKDOWN_REBUILT_NODE, TEXT_OFFSET,
		TEXT_OFFSET_INDEX_HIT, TEXT_OFFSET_FALLBACK, MARKDOWN_SOURCE_MAP,
		MARKDOWN_SOURCE_MAP_REUSE, MARKDOWN_SOURCE_MAP_FALLBACK, DRAW_OVERLAY,
		PAINT_RESOURCE_REUSE, PAINT_RESOURCE_CREATE, SELECTOR_CACHE_HIT, SELECTOR_CACHE_MISS,
		ID_INDEX_HIT, ID_INDEX_REBUILD, TEXT_HIT_INDEX_HIT, TEXT_HIT_INDEX_FALLBACK, TEXT_HIT_CANDIDATE,
		LAYOUT_BLOCK_REUSE, LAYOUT_BLOCK_REFLOW, SELECTION_GEOMETRY, SELECTION_OVERLAY, SELECTION_TEXT_CANDIDATE,
		SELECTION_RECT_MERGED, SELECTION_DRAW_COMMAND, SELECTION_CACHE_HIT, SELECTION_CACHE_REBUILD, COUNT };
	// 仅调试构建提供完整计算参考路径，用于对照缓存结果
	static bool reference_mode() {
#ifdef DEBUG_ENABLED
		static const bool reference = godot::OS::get_singleton()->get_environment("DOCKIT_HTML_LAYOUT_REFERENCE") == "1";
		return reference;
#else
		return false;
#endif
	}
	bool enabled = false;
	uint64_t epoch = 0;
	std::array<uint64_t, COUNT> counts{};
	std::array<uint64_t, COUNT> usec{};
	void reset() { ++epoch; counts.fill(0); usec.fill(0); }
	void count(Stage p_stage) { if (enabled) ++counts[p_stage]; }
	void add_count(Stage p_stage, uint64_t p_count) { if (enabled) counts[p_stage] += p_count; }
	godot::Dictionary snapshot() const {
		static constexpr std::array names{ "refresh_requests", "refresh", "style", "render_tree", "measurement",
			"measurement_cache_hits", "layout", "geometry", "paint", "text_index", "anchors", "tab_order",
			"scrollbar", "interaction", "hover", "markdown_parse", "markdown_retained_node", "markdown_rebuilt_node",
			"text_offset", "text_offset_index_hit", "text_offset_fallback", "markdown_source_map",
			"markdown_source_map_reuse", "markdown_source_map_fallback", "draw_overlay", "paint_resource_reuse",
			"paint_resource_create", "selector_cache_hit", "selector_cache_miss", "id_index_hit", "id_index_rebuild",
				"text_hit_index_hit", "text_hit_index_fallback", "text_hit_candidate",
				"layout_block_reuse", "layout_block_reflow", "selection_geometry", "selection_overlay", "selection_text_candidate",
				"selection_rect_merged", "selection_draw_command", "selection_cache_hit", "selection_cache_rebuild" };
		godot::Dictionary result;
		for (size_t i = 0; i < COUNT; ++i) {
			result[godot::String(names[i]) + "_count"] = static_cast<int64_t>(counts[i]);
			result[godot::String(names[i]) + "_usec"] = static_cast<int64_t>(usec[i]);
		}
		return result;
	}
	class Scope {
		using Clock = std::chrono::steady_clock;
		HTMLLayoutStatistics* owner;
		Stage stage;
		uint64_t epoch = 0;
		Clock::time_point start;
	public:
		Scope(HTMLLayoutStatistics* p_owner, Stage p_stage) : owner(p_owner && p_owner->enabled ? p_owner : nullptr), stage(p_stage) {
			if (owner) { epoch = owner->epoch; ++owner->counts[stage]; start = Clock::now(); }
		}
		~Scope() {
			if (owner && owner->enabled && owner->epoch == epoch) owner->usec[stage] +=
				std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
		}
	};
};

} // namespace dockit
