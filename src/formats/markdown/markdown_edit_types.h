#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace dockit {

// 源码位置始终表示 Godot String 的字符边界，不表示 UTF-8 字节、DOM 偏移或屏幕坐标
enum class TextPositionAffinity : uint8_t {
	BEFORE,
	AFTER,
};

struct TextEditPosition {
	// 源码字符边界；revision 用来拒绝应用到旧快照的偏移，affinity 选择插入边界的关联侧
	int64_t offset = 0;
	uint64_t revision = 0;
	TextPositionAffinity affinity = TextPositionAffinity::AFTER;

	operator int64_t() const { return offset; }
	friend bool operator==(const TextEditPosition& p_left, const TextEditPosition& p_right) {
		return p_left.offset == p_right.offset && p_left.revision == p_right.revision;
	}
	friend bool operator!=(const TextEditPosition& p_left, const TextEditPosition& p_right) {
		return !(p_left == p_right);
	}
};

struct TextEditRange {
	// 保留用户选择方向，范围的起止顺序由消费方按需归一化
	TextEditPosition anchor;
	TextEditPosition active;
};

// 输入法候选文本由操作系统维护，编辑内核只保存替换范围和排版所需的临时状态
struct TextCompositionSession {
	TextEditRange replacement;
	godot::String preedit;
	godot::Vector2i selection;
	bool active = false;
	bool awaiting_commit_event = false;
};

// 投影区段记录源码与生成文本的半开区间，零长度源码范围表示可编辑插入点
enum class TextProjectionKind : uint8_t {
	TEXT,
	DECODED_ENTITY,
	HIDDEN_SOURCE,
	PREEDIT,
	EMPTY_INSERTION_POINT,
	OBJECT,
};

struct TextProjectionSegment {
	// 源码和 HTMLLayout 纯文本的半开区间；空插入点使用相等端点
	int64_t source_start = -1;
	int64_t source_end = -1;
	int64_t projection_start = -1;
	int64_t projection_end = -1;
	// 标记普通文本、隐藏语法、IME 预编辑和无文本对象等投影类型
	TextProjectionKind kind = TextProjectionKind::TEXT;
	godot::String text;
	std::vector<int64_t> projection_sources;
	godot::String token;
};

// 变更映射把旧源码版本的字符边界转换到新版本，删除区间按端点关联方向收敛
class TextChangeMap {
public:
	struct Replacement {
		int64_t start = 0;
		int64_t removed_length = 0;
		int64_t inserted_length = 0;
	};

private:
	uint64_t from_revision = 0;
	uint64_t to_revision = 0;
	std::vector<Replacement> replacements;

public:
	TextChangeMap() = default;

	TextChangeMap(uint64_t p_from_revision, uint64_t p_to_revision, Replacement p_replacement) :
		from_revision(p_from_revision), to_revision(p_to_revision) {
		replacements.push_back(p_replacement);
	}

	bool is_valid() const { return to_revision > from_revision; }
	uint64_t get_from_revision() const { return from_revision; }
	uint64_t get_to_revision() const { return to_revision; }

	std::optional<TextEditPosition> map_position(TextEditPosition p_position) const {
		if (!is_valid() || p_position.revision != from_revision) return std::nullopt;
		int64_t offset = p_position.offset;
		for (const Replacement& replacement : replacements) {
			const int64_t start = replacement.start;
			const int64_t end = start + replacement.removed_length;
			if (offset < start) continue;
			if (offset > end || (offset == end && replacement.removed_length > 0)) {
				offset += replacement.inserted_length - replacement.removed_length;
				continue;
			}
			if (offset == start && replacement.removed_length == 0) {
				if (p_position.affinity == TextPositionAffinity::AFTER) offset += replacement.inserted_length;
				continue;
			}
			offset = start + (p_position.affinity == TextPositionAffinity::AFTER ? replacement.inserted_length : 0);
		}
		p_position.offset = offset;
		p_position.revision = to_revision;
		return p_position;
	}

	std::optional<TextEditRange> map_range(const TextEditRange& p_range) const {
		std::optional<TextEditPosition> anchor = map_position(p_range.anchor);
		std::optional<TextEditPosition> active = map_position(p_range.active);
		if (!anchor || !active) return std::nullopt;
		return TextEditRange{ *anchor, *active };
	}

	static TextChangeMap inverse(uint64_t p_from_revision, uint64_t p_to_revision,
		int64_t p_start, int64_t p_removed_length, int64_t p_inserted_length) {
		return TextChangeMap(p_from_revision, p_to_revision,
			Replacement{ p_start, p_inserted_length, p_removed_length });
	}
};

}
