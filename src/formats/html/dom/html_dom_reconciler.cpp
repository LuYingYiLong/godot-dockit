#include "html_dom_reconciler.h"

#include "formats/html/elements/html_element.h"

#include <deque>
#include <unordered_set>
#include <vector>

using namespace godot;

namespace dockit {
	namespace {
		using NodeHashes = std::unordered_map<const HTMLNode*, uint64_t>;

		uint64_t node_hash(const Ref<HTMLNode>& p_node, NodeHashes& r_hashes) {
			const auto known = r_hashes.find(p_node.ptr());
			if (known != r_hashes.end()) return known->second;
			uint64_t hash = uint64_t(p_node->get_node_type());
			const auto mix = [&](uint64_t p_value) {
				hash ^= p_value + UINT64_C(0x9e3779b97f4a7c15) + (hash << 6) + (hash >> 2);
				};
			if (const Ref<HTMLElement> element = p_node; element.is_valid()) {
				mix(element->get_tag_name().hash());
				mix(element->get_attributes().hash());
			}
			else if (const Ref<HTMLTextNode> text = p_node; text.is_valid()) mix(text->get_data().hash());
			else if (const Ref<HTMLCommentNode> comment = p_node; comment.is_valid()) mix(comment->get_data().hash());
			const auto children = p_node->get_child_nodes();
			for (int64_t i = 0; i < children.size(); ++i) mix(node_hash(children[i], r_hashes));
			r_hashes[p_node.ptr()] = hash;
			return hash;
		}

		bool compatible_node(const Ref<HTMLNode>& p_old, const Ref<HTMLNode>& p_new) {
			if (p_old->get_node_type() != p_new->get_node_type()) return false;
			const Ref<HTMLElement> before = p_old;
			const Ref<HTMLElement> after = p_new;
			return before.is_null() || (before->get_tag_name() == after->get_tag_name() &&
				before->get_attribute("id") == after->get_attribute("id"));
		}

		Error reconcile_children(
			const Ref<HTMLElement>& p_parent,
			const TypedArray<HTMLNode>& p_next,
			HTMLReconciledNodeMap& r_nodes,
			NodeHashes& r_hashes,
			int32_t& r_retained,
			int32_t& r_rebuilt,
			const HTMLSourceOpenAttributes& p_source_open,
			HTMLSourceOpenAttributes& r_source_open
		) {
			const auto previous = p_parent->get_child_nodes();
			std::unordered_map<uint64_t, std::deque<int64_t>> candidates;
			for (int64_t i = 0; i < previous.size(); ++i) candidates[node_hash(previous[i], r_hashes)].push_back(i);
			std::vector<int64_t> matches(p_next.size(), -1);
			std::unordered_set<int64_t> used;
			for (int64_t i = 0; i < p_next.size(); ++i) {
				auto& equal = candidates[node_hash(p_next[i], r_hashes)];
				for (auto it = equal.begin(); it != equal.end(); ++it) {
					const Ref<HTMLNode> old = previous[*it];
					if (!old->is_equal_node(p_next[i])) continue;
					matches[i] = *it;
					used.insert(*it);
					equal.erase(it);
					break;
				}
			}
			Array children;
			bool reordered = previous.size() != p_next.size();
			for (int64_t i = 0; i < p_next.size(); ++i) {
				const Ref<HTMLNode> next = p_next[i];
				Ref<HTMLNode> chosen = next;
				if (matches[i] >= 0) {
					chosen = previous[matches[i]];
					map_equal_html_tree(next, chosen, r_nodes, r_source_open);
					++r_retained;
				}
				else if (i < previous.size() && !used.count(i) && compatible_node(previous[i], next)) {
					chosen = previous[i];
					used.insert(i);
					r_nodes[next.ptr()] = chosen;
					if (const Ref<HTMLElement> element = chosen; element.is_valid()) {
						const Ref<HTMLElement> candidate = next;
						const bool has_open_state = candidate->get_tag_name() == "details" || candidate->get_tag_name() == "dialog";
						const bool candidate_open = has_open_state && candidate->has_attribute("open");
						const auto previous_source = p_source_open.find(chosen.ptr());
						const bool keep_runtime_open = has_open_state && previous_source != p_source_open.end() &&
							previous_source->second == candidate_open;
						if (has_open_state) r_source_open[chosen.ptr()] = candidate_open;
						const auto old_names = element->get_attribute_names();
						const auto new_names = candidate->get_attribute_names();
						for (int64_t j = 0; j < old_names.size(); ++j) {
							if (keep_runtime_open && old_names[j] == "open") continue;
							if (!candidate->has_attribute(old_names[j])) element->remove_attribute(old_names[j]);
						}
						for (int64_t j = 0; j < new_names.size(); ++j) {
							const String name = new_names[j];
							if (keep_runtime_open && name == "open") continue;
							if (!element->has_attribute(name) || element->get_attribute(name) != candidate->get_attribute(name))
								element->set_attribute(name, candidate->get_attribute(name));
						}
						const Error error = reconcile_children(element, candidate->get_child_nodes(), r_nodes, r_hashes,
							r_retained, r_rebuilt, p_source_open, r_source_open);
						if (error != OK) return error;
					}
					else if (const Ref<HTMLTextNode> text = chosen; text.is_valid()) {
						const Ref<HTMLTextNode> candidate = next;
						text->set_data(candidate->get_data());
					}
					else if (const Ref<HTMLCommentNode> comment = chosen; comment.is_valid()) {
						const Ref<HTMLCommentNode> candidate = next;
						comment->set_data(candidate->get_data());
					}
					++r_rebuilt;
				}
				else {
					map_equal_html_tree(next, next, r_nodes, r_source_open);
					++r_rebuilt;
				}
				if (i >= previous.size() || Ref<HTMLNode>(previous[i]) != chosen) reordered = true;
				children.push_back(chosen);
			}
			return reordered ? p_parent->replace_children(children) : OK;
		}
	}

	void map_equal_html_tree(
		const Ref<HTMLNode>& p_new,
		const Ref<HTMLNode>& p_old,
		HTMLReconciledNodeMap& r_nodes,
		HTMLSourceOpenAttributes& r_source_open
	) {
		r_nodes[p_new.ptr()] = p_old;
		if (const Ref<HTMLElement> element = p_new; element.is_valid() &&
			(element->get_tag_name() == "details" || element->get_tag_name() == "dialog"))
			r_source_open[p_old.ptr()] = element->has_attribute("open");
		const auto before = p_old->get_child_nodes();
		const auto after = p_new->get_child_nodes();
		for (int64_t i = 0; i < after.size(); ++i) map_equal_html_tree(after[i], before[i], r_nodes, r_source_open);
	}

	Error reconcile_html_children(
		const Ref<HTMLElement>& p_parent,
		const TypedArray<HTMLNode>& p_next,
		HTMLReconciledNodeMap& r_nodes,
		int32_t& r_retained,
		int32_t& r_rebuilt,
		const HTMLSourceOpenAttributes& p_source_open,
		HTMLSourceOpenAttributes& r_source_open
	) {
		NodeHashes hashes;
		return reconcile_children(p_parent, p_next, r_nodes, hashes, r_retained, r_rebuilt,
			p_source_open, r_source_open);
	}
}
