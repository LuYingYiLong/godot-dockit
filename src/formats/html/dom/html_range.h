#pragma once

#include "html_node.h"

#include <godot_cpp/variant/rect2.hpp>

namespace dockit {
	// DOM 文本边界使用 UTF-16 单元偏移，元素边界使用子节点偏移
	struct HTMLBoundary {
		godot::Ref<HTMLNode> node;
		int64_t offset = 0;
	};

	int64_t html_utf16_length(const godot::String& p_text);										// 获取文本的 UTF-16 代码单元长度
	int64_t html_utf16_to_character_index(const godot::String& p_text, int64_t p_offset,
		bool p_trailing = false);																// 将 UTF-16 偏移转换为 Godot 字符偏移
	int64_t html_character_to_utf16_offset(const godot::String& p_text, int64_t p_offset);		// 将 Godot 字符偏移转换为 UTF-16 偏移
	godot::String html_utf16_substr(
		const godot::String& p_text,
		int64_t p_offset,
		int64_t p_count = -1
	);																							// 按 UTF-16 代码单元截取文本
	godot::String html_utf16_replace(
		const godot::String& p_text,
		int64_t p_offset,
		int64_t p_count,
		const godot::String& p_replacement
	);																							// 按 UTF-16 代码单元替换文本
	int compare_html_boundaries(const HTMLBoundary& p_left, const HTMLBoundary& p_right);		// 比较HTML边界
	int64_t html_node_length(const HTMLNode& p_node);											// 获取 HTML 节点对应的文本长度
}

class HTMLSelection;
class HTMLRange;

class HTMLStaticRange : public godot::RefCounted {
	GDCLASS(HTMLStaticRange, godot::RefCounted)

	friend class HTMLRange;
	godot::Ref<HTMLNode> start_container;
	godot::Ref<HTMLNode> end_container;
	int64_t start_offset = 0;
	int64_t end_offset = 0;

protected:
	static void _bind_methods();

public:
	static godot::Ref<HTMLStaticRange> from_range(const godot::Ref<HTMLRange>& p_range);		// 创建实时范围的端点快照
	bool is_valid() const;																		// 检查快照端点是否仍可用
	bool is_collapsed() const {
		return start_container == end_container && start_offset == end_offset;
	}																							// 检查快照端点是否重合
	godot::Ref<HTMLNode> get_start_container() const { return start_container; }				// 返回快照起点的容器节点
	int64_t get_start_offset() const { return start_offset; }									// 返回快照起点的偏移
	godot::Ref<HTMLNode> get_end_container() const { return end_container; }					// 返回快照终点的容器节点
	int64_t get_end_offset() const { return end_offset; }										// 返回快照终点的偏移
};

class HTMLRange : public godot::RefCounted {
	GDCLASS(HTMLRange, godot::RefCounted)

	friend class dockit::HTMLDOM;
	friend class HTMLLayout;
	friend class HTMLSelection;

	std::weak_ptr<dockit::HTMLDOM> owner;
	uint64_t version = 0;
	dockit::HTMLBoundary start;
	dockit::HTMLBoundary end;

	static void _bind_methods();
	bool accepts(const dockit::HTMLBoundary& p_boundary) const;
	void set_boundaries(dockit::HTMLBoundary p_start, dockit::HTMLBoundary p_end);
	enum class Contents { CLONE, EXTRACT, DELETE };
	godot::Ref<HTMLDocumentFragment> process_contents(Contents p_action);

public:
	bool is_valid() const;																		// 检查范围是否仍属于当前布局
	bool is_collapsed() const;																	// 检查范围的端点是否重合

	godot::Ref<HTMLNode> get_start_container() const;											// 返回起点所在的节点
	godot::Ref<HTMLNode> get_end_container() const;												// 返回终点所在的节点
	int64_t get_start_offset() const;															// 返回起点的字符或子节点偏移
	int64_t get_end_offset() const;																// 返回终点的字符或子节点偏移
	godot::Error set_start(const godot::Ref<HTMLNode>& p_node, int64_t p_offset);				// 设置起点
	godot::Error set_end(const godot::Ref<HTMLNode>& p_node, int64_t p_offset);					// 设置终点
	godot::Error collapse(bool p_to_start = false);												// 将范围折叠到指定端点
	godot::Error select_node(const godot::Ref<HTMLNode>& p_node);								// 选择节点本身
	godot::Error select_node_contents(const godot::Ref<HTMLNode>& p_node);						// 选择节点的内容
	godot::String get_text() const;																// 返回范围中的源文本
	godot::TypedArray<godot::Rect2> get_client_rects() const;									// 返回可见文本片段的文档坐标矩形
	godot::Ref<HTMLDocumentFragment> clone_contents();											// 深复制范围中的内容
	godot::Ref<HTMLDocumentFragment> extract_contents();										// 提取内容并保留完整移出节点的句柄
	godot::Error delete_contents();																// 删除范围中的内容
	godot::Error insert_node(const godot::Ref<HTMLNode>& p_node);								// 在起点插入节点或片段
	godot::Error surround_contents(const godot::Ref<HTMLElement>& p_element);					// 用元素包裹范围内的内容
};
