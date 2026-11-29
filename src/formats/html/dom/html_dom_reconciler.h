#pragma once

#include "html_node.h"

#include <godot_cpp/variant/typed_array.hpp>

#include <unordered_map>

class HTMLElement;

namespace dockit {
	using HTMLReconciledNodeMap = std::unordered_map<const HTMLNode*, godot::Ref<HTMLNode>>;
	using HTMLSourceOpenAttributes = std::unordered_map<const HTMLNode*, bool>;
	
	void map_equal_html_tree(
		const godot::Ref<HTMLNode>& p_new,
		const godot::Ref<HTMLNode>& p_old,
		HTMLReconciledNodeMap& r_nodes,
		HTMLSourceOpenAttributes& r_source_open
	);																							// 将相同子树映射到旧节点并记录源码中的 open 属性
	godot::Error reconcile_html_children(
		const godot::Ref<HTMLElement>& p_parent,
		const godot::TypedArray<HTMLNode>& p_next,
		HTMLReconciledNodeMap& r_nodes,
		int32_t& r_retained,
		int32_t& r_rebuilt,
		const HTMLSourceOpenAttributes& p_source_open,
		HTMLSourceOpenAttributes& r_source_open
	);																							// 将候选子节点与同父节点的现有节点对账并保留交互状态
}
