#include "html_text_navigation.h"

#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace dockit {
	void HTMLTextNavigation::invalidate() {
		valid = false;
		lines.clear();
		locations_by_offset.clear();
		++layout_version;
	}

	void HTMLTextNavigation::set_lines(std::vector<HTMLVisualCaretLine> p_lines) {
		lines = std::move(p_lines);
		locations_by_offset.clear();
		for (int32_t line = 0; line < int32_t(lines.size()); ++line) {
			for (size_t stop = 0; stop < lines[line].stops.size(); ++stop) {
				const HTMLVisualCaret& caret = lines[line].stops[stop];
				locations_by_offset[caret.offset].push_back({ line, stop, caret.trailing_affinity });
			}
		}
		valid = true;
		++layout_version;
	}

	const HTMLCaretLocation* HTMLTextNavigation::find_location(int64_t p_offset, bool p_trailing_affinity,
		int32_t p_visual_line_hint, bool p_require_affinity) const {
		const auto found = locations_by_offset.find(p_offset);
		if (found == locations_by_offset.end()) return nullptr;
		const auto& locations = found->second;
		if (p_visual_line_hint >= 0) {
			for (const HTMLCaretLocation& location : locations) {
				if (location.visual_line == p_visual_line_hint &&
					(!p_require_affinity || location.trailing_affinity == p_trailing_affinity)) return &location;
			}
		}
		for (const HTMLCaretLocation& location : locations) {
			if (!p_require_affinity || location.trailing_affinity == p_trailing_affinity) return &location;
		}
		return nullptr;
	}

	HTMLVisualCaret HTMLTextNavigation::resolve(int64_t p_offset, bool p_trailing_affinity, int32_t p_visual_line_hint) const {
		if (!valid) return {};
		const HTMLCaretLocation* location = find_location(p_offset, p_trailing_affinity, p_visual_line_hint, true);
		if (!location) location = find_location(p_offset, p_trailing_affinity, p_visual_line_hint, false);
		if (!location || location->visual_line < 0 || location->visual_line >= int32_t(lines.size()) ||
			location->stop_index >= lines[location->visual_line].stops.size()) return {};
		return lines[location->visual_line].stops[location->stop_index];
	}

	HTMLVisualCaret HTMLTextNavigation::resolve_boundary(const HTMLBoundary& p_boundary) const {
		if (!valid || p_boundary.node.is_null()) return {};
		for (const HTMLVisualCaretLine& line : lines) {
			for (const HTMLVisualCaret& caret : line.stops) {
				if (caret.has_boundary && caret.boundary.node == p_boundary.node && caret.boundary.offset == p_boundary.offset)
					return caret;
			}
		}
		return {};
	}

	HTMLVisualCaret HTMLTextNavigation::move_horizontal(int64_t p_offset, bool p_trailing_affinity, int p_direction,
		int32_t p_visual_line_hint) const {
		if (!valid || p_direction == 0) return {};
		const HTMLVisualCaret current = resolve(p_offset, p_trailing_affinity, p_visual_line_hint);
		if (!current.valid || current.visual_line < 0 || current.visual_line >= int32_t(lines.size())) return {};
		const int direction = p_direction < 0 ? -1 : 1;
		const auto& current_stops = lines[current.visual_line].stops;
		const HTMLCaretLocation* location = find_location(current.offset, current.trailing_affinity,
			current.visual_line, true);
		if (!location) location = find_location(current.offset, current.trailing_affinity, current.visual_line, false);
		if (location && location->visual_line == current.visual_line) {
			const int64_t neighbor_index = int64_t(location->stop_index) + direction;
			if (neighbor_index >= 0 && neighbor_index < int64_t(current_stops.size())) return current_stops[neighbor_index];
		}
		for (int32_t line = current.visual_line + direction; line >= 0 && line < int32_t(lines.size()); line += direction) {
			const auto& stops = lines[line].stops;
			if (!stops.empty()) return direction < 0 ? stops.back() : stops.front();
		}
		return current;
	}

	HTMLVisualCaret HTMLTextNavigation::move_vertical(int64_t p_offset, bool p_trailing_affinity, float p_target_x,
		int p_direction, int32_t p_visual_line_hint, const std::function<bool(int64_t)>& p_is_navigable) const {
		if (!valid || p_direction == 0 || !std::isfinite(p_target_x)) return {};
		const HTMLVisualCaret current = resolve(p_offset, p_trailing_affinity, p_visual_line_hint);
		return move_vertical(current, p_target_x, p_direction, p_is_navigable);
	}

	HTMLVisualCaret HTMLTextNavigation::move_vertical(const HTMLBoundary& p_boundary, float p_target_x,
		int p_direction, const std::function<bool(int64_t)>& p_is_navigable) const {
		if (!valid || p_direction == 0 || !std::isfinite(p_target_x)) return {};
		return move_vertical(resolve_boundary(p_boundary), p_target_x, p_direction, p_is_navigable);
	}

	HTMLVisualCaret HTMLTextNavigation::move_vertical(const HTMLVisualCaret& p_current, float p_target_x,
		int p_direction, const std::function<bool(int64_t)>& p_is_navigable) const {
		if (!valid || p_direction == 0 || !std::isfinite(p_target_x)) return {};
		const HTMLVisualCaret& current = p_current;
		if (!current.valid || current.visual_line < 0 || current.visual_line >= int32_t(lines.size())) return {};
		const int direction = p_direction < 0 ? -1 : 1;
		for (int32_t line = current.visual_line + direction; line >= 0 && line < int32_t(lines.size()); line += direction) {
			const HTMLVisualCaretLine& target = lines[line];
			const HTMLVisualCaret* closest = nullptr;
			float best_distance = std::numeric_limits<float>::infinity();
			for (const HTMLVisualCaret& candidate : target.stops) {
				if (p_is_navigable && !p_is_navigable(candidate.offset)) continue;
				const float distance = std::abs(candidate.rect.position.x - p_target_x);
				if (distance < best_distance || (distance == best_distance && candidate.trailing_affinity == current.trailing_affinity)) {
					closest = &candidate;
					best_distance = distance;
				}
			}
			if (closest) return *closest;
		}
		return current;
	}
}
