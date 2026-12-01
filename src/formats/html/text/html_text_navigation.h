#pragma once

#include <godot_cpp/variant/rect2.hpp>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace dockit {
	struct HTMLVisualCaret {
		int64_t offset = -1;
		bool trailing_affinity = false;
		int32_t visual_line = -1;
		godot::Rect2 rect;
		bool valid = false;
	};

	struct HTMLVisualCaretLine {
		float baseline_y = 0;
		float top = 0;
		float bottom = 0;
		std::vector<HTMLVisualCaret> stops;
	};

	struct HTMLCaretLocation {
		int32_t visual_line = -1;
		size_t stop_index = 0;
		bool trailing_affinity = false;
	};

	class HTMLTextNavigation {
		std::vector<HTMLVisualCaretLine> lines;
		std::unordered_map<int64_t, std::vector<HTMLCaretLocation>> locations_by_offset;
		bool valid = false;
		uint64_t layout_version = 0;
		const HTMLCaretLocation* find_location(int64_t p_offset, bool p_trailing_affinity,
			int32_t p_visual_line_hint, bool p_require_affinity) const;

	public:
		void invalidate();
		void set_lines(std::vector<HTMLVisualCaretLine> p_lines);
		bool is_valid() const { return valid; }
		HTMLVisualCaret resolve(int64_t p_offset, bool p_trailing_affinity, int32_t p_visual_line_hint = -1) const;
		HTMLVisualCaret move_horizontal(int64_t p_offset, bool p_trailing_affinity, int p_direction,
			int32_t p_visual_line_hint = -1) const;
		HTMLVisualCaret move_vertical(int64_t p_offset, bool p_trailing_affinity, float p_target_x, int p_direction,
			int32_t p_visual_line_hint = -1, const std::function<bool(int64_t)>& p_is_navigable = {}) const;
		uint64_t get_layout_version() const { return layout_version; }
	};
}
