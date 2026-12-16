#ifndef LH_ELEMENT_H
#define LH_ELEMENT_H

#include <functional>
#include <memory>
#include <tuple>
#include <list>
#include "types.h"
#include "stylesheet.h"
#include "css_properties.h"

namespace litehtml
{
	class line_box;
	class dumper;
	class render_item;
	enum class element_namespace { html, svg, mathml };

	class element : public std::enable_shared_from_this<element>
	{
		friend struct dockit_editor;
		friend class line_box;
		friend class html_tag;
		friend class el_table;
		friend class document;
	public:
		enum DOMChange : unsigned { DOM_ATTRIBUTE = 1, DOM_TEXT = 2, DOM_CHILDREN = 4, DOM_STATE = 8, DOM_TREE = 16 };
		struct DOMMutationState {
			uint64_t revision = 1;
			std::function<void(element&, unsigned)> notify;
		};
		struct BlockLayoutCache {
			uint64_t revision = 0;
			uint64_t document_revision = 0;
			pixel_t x = 0;
			pixel_t y = 0;
			pixel_t width = 0;
			pixel_t render_width = 0;
			pixel_t height = 0;
			containing_block_context::cbc_value_type width_type = containing_block_context::cbc_value_type_auto;
			containing_block_context::cbc_value_type render_width_type = containing_block_context::cbc_value_type_auto;
			containing_block_context::cbc_value_type height_type = containing_block_context::cbc_value_type_auto;
			int context_idx = 0;
			uint32_t size_mode = 0;
			rendered_width result;
			position pos;
			margins margin_values;
			margins padding;
			margins borders;
			pixel_t relative_offset_x = 0;
			pixel_t relative_offset_y = 0;
			bool valid = false;
		};
		std::shared_ptr<DOMMutationState> dom_mutation;
		BlockLayoutCache m_block_layout_cache;
		uint64_t m_layout_subtree_revision = 1;
		std::shared_ptr<element> shadow_tree;
		std::weak_ptr<element> shadow_host;
		std::weak_ptr<element> assigned_slot;
		std::vector<std::weak_ptr<element>> assigned_nodes;
		std::list<std::shared_ptr<element>> assigned_render_nodes;
		std::vector<std::weak_ptr<element>> manual_nodes;
		bool is_shadow_slot = false;
		const std::list<std::shared_ptr<element>>& composed_children() const;
		std::shared_ptr<element> inheritance_parent() const {
			if (auto slot = assigned_slot.lock()) return slot;
			if (auto host = shadow_host.lock()) return host;
			return parent();
		}
		uint64_t mutation_revision() const { return dom_mutation ? dom_mutation->revision : 1; }
		uint64_t layout_subtree_revision() const { return m_layout_subtree_revision; }
		void note_dom_change(unsigned flags) {
			if (!dom_mutation) return; // Initial parsing and cloning establish a fresh baseline.
			++dom_mutation->revision;
			for (auto node = shared_from_this(); node; node = node->parent()) ++node->m_layout_subtree_revision;
			if (dom_mutation->notify) dom_mutation->notify(*this, flags);
		}
		typedef std::shared_ptr<element>		ptr;
		typedef std::shared_ptr<const element>	const_ptr;
		typedef std::weak_ptr<element>			weak_ptr;
	protected:
		std::weak_ptr<element>					m_parent;
		std::weak_ptr<document>					m_doc;
		elements_list							m_children;
		css_properties							m_css;
		std::list<std::weak_ptr<render_item>>	m_renders;
		used_selector::vector					m_used_styles;

		virtual void select_all(const css_selector& selector, elements_list& res);
		element::ptr _add_before_after(int type, const style& style);

	private:
		struct scoped_counter
		{
			const element* scope_parent;
			const element* containment_root;
			struct state
			{
				int64_t value;
				bool reversed;
			};
			std::shared_ptr<state> counter;
		};
		std::map<string_id, std::vector<scoped_counter>> m_counter_values;
		const element* m_counter_containment_root = nullptr;
		element_namespace m_namespace = element_namespace::html;

	public:
		explicit element(const std::shared_ptr<document>& doc);
		virtual ~element() = default;
		element_namespace get_namespace() const { return m_namespace; }
		void set_namespace(element_namespace value) { m_namespace = value; }
		bool is_html_namespace() const { return m_namespace == element_namespace::html; }

		const css_properties&		css() const;
		css_properties&				css_w();

		bool						in_normal_flow()			const;
		bool						is_inline()					const;	// returns true if element is inline
		bool						is_inline_box()				const;	// returns true if element is inline box (inline-table, inline-box, inline-flex)
		bool						is_block_box()				const;
		position					get_placement()				const;
		bool						is_positioned()				const;
		bool						is_float()					const;
		bool						is_block_formatting_context() const;

		pixel_t						v_scroll(pixel_t dy)		const;
		pixel_t						h_scroll(pixel_t dx)		const;

		bool						is_root() const;
		element::ptr				parent() const;
		void						parent(const element::ptr& par);
		// returns true for elements inside a table (but outside cells) that don't participate in table rendering
		bool						is_table_skip() const;

		std::shared_ptr<document>	get_document() const;
		const std::list<std::shared_ptr<element>>& children() const;

		std::shared_ptr<render_item> get_render_item();

		virtual elements_list		select_all(const string& selector);
		virtual elements_list		select_all(const css_selector& selector);

		virtual element::ptr		select_one(const string& selector);
		virtual element::ptr		select_one(const css_selector& selector);

		virtual bool				appendChild(const ptr &el);
		virtual bool				removeChild(const ptr &el);
		virtual void				clearRecursive();

		virtual string_id			id() const;
		virtual string_id			tag() const;
		virtual const char*			get_tagName() const;
		virtual void				set_tagName(const char* tag);
		virtual void				set_data(const char* data);

		virtual void				set_attr(const char* name, const char* val);
		virtual const char*			get_attr(const char* name, const char* def = nullptr) const;
		virtual void				apply_stylesheet(const litehtml::css& stylesheet);
		virtual void				refresh_styles();
		virtual bool				is_white_space() const;
		virtual bool				is_space() const;
		virtual bool				is_comment() const;
		virtual bool				is_body() const;
		virtual bool				is_break() const;
		virtual bool				is_text() const;
		virtual bool is_preserved_tab() const { return false; }
		virtual bool is_other_space_separator() const { return false; }
		virtual bool is_glue_space() const { return false; }

		virtual bool				on_mouse_over();
		virtual bool				on_mouse_leave();
		virtual bool				on_lbutton_down();
		virtual bool				on_lbutton_up(bool is_click = true);
		virtual void				on_click();
		virtual bool				set_pseudo_class(string_id cls, bool add);
		virtual bool				set_class(const char* pclass, bool add);
		virtual bool				is_replaced() const;
		virtual void				compute_styles(bool recursive = true);
		virtual void				draw(uint_ptr hdc, pixel_t x, pixel_t y, const position *clip, const std::shared_ptr<render_item>& ri);
		virtual void				draw_background(uint_ptr hdc, pixel_t x, pixel_t y, const position *clip, const std::shared_ptr<render_item> &ri);

		virtual void				get_text(string& text) const;
		virtual void				parse_attributes();
		virtual int					select(const css_selector::vector& selector_list, bool apply_pseudo = true);
		virtual int					select(const string& selector);
		virtual int					select(const css_selector& selector, bool apply_pseudo = true);
		virtual bool				is_ancestor(const ptr &el) const;
		virtual void				get_content_size(size& sz, pixel_t max_width);
		virtual void				add_style(const style& style);
		virtual const background*	get_background(bool own_only = false);

		virtual string				dump_get_name();
		virtual std::vector<std::tuple<string, string>> dump_get_attrs();
		void						dump(litehtml::dumper& cout);

		std::tuple<element::ptr, element::ptr, element::ptr> split_inlines();
		virtual std::shared_ptr<render_item> create_render_item(const std::shared_ptr<render_item>& parent_ri);
		void append_render_items(const std::shared_ptr<render_item>& parent_ri);
		bool requires_styles_update(bool* r_layout_required = nullptr, bool* r_viewport_style_required = nullptr);
		void add_render(const std::shared_ptr<render_item>& ri);
		bool find_styles_changes(position::vector& redraw_boxes, bool* r_layout_required = nullptr,
			bool* r_viewport_style_required = nullptr);
		element::ptr add_pseudo_before(const style& style)
		{
			return _add_before_after(0, style);
		}
		element::ptr add_pseudo_after(const style& style)
		{
			return _add_before_after(1, style);
		}

		void inherit_counters(const element* preceding_sibling);
		int get_counter_value(string_id name);
		std::vector<int> get_counter_values(string_id name);
		void increment_counter(string_id name, int increment);
		void reset_counter(string_id name, int value);
		void set_counter(string_id name, int value);
		void reset_list_counter(string_id name, int start, bool reversed);
		void increment_list_counter(string_id name);

		void				run_on_renderers(const std::function<bool(const std::shared_ptr<render_item>&)>& func);

	private:
		scoped_counter::state& get_counter(string_id name, bool for_change = false);
		void reset_counter_state(string_id name, int64_t value, bool reversed);
	};

	//////////////////////////////////////////////////////////////////////////
	//							INLINE FUNCTIONS							//
	//////////////////////////////////////////////////////////////////////////

	inline bool litehtml::element::in_normal_flow() const
	{
		if(css().get_position() != element_position_absolute &&
		   css().get_display() != display_none &&
		   css().get_position() != element_position_fixed)
		{
			return true;
		}
		return false;
	}

	inline bool litehtml::element::is_root() const
	{
		return m_parent.expired();
	}

	inline element::ptr litehtml::element::parent() const
	{
		return m_parent.lock();
	}

	inline void litehtml::element::parent(const element::ptr& par)
	{
		m_parent = par;
	}

	inline bool litehtml::element::is_positioned()	const
	{
		return (css().get_position() > element_position_static);
	}

	inline bool litehtml::element::is_float()	const
	{
		return (css().get_float() != float_none);
	}

	inline std::shared_ptr<document> element::get_document() const
	{
		return m_doc.lock();
	}

	inline const css_properties& element::css() const
	{
		return m_css;
	}

	inline css_properties& element::css_w()
	{
		return m_css;
	}

	inline bool element::is_block_box() const
	{
		if (css().get_display() == display_block ||
			css().get_display() == display_flex ||
			css().get_display() == display_grid ||
			css().get_display() == display_table ||
			css().get_display() == display_list_item)
		{
			return true;
		}
		return false;
	}

	inline const std::list<std::shared_ptr<element>>& element::children() const
	{
		return m_children;
	}

	inline std::shared_ptr<render_item> element::get_render_item()
	{
		if(m_renders.empty())
		{
			return nullptr;
		}
		return m_renders.front().lock();
	}
}

#endif  // LH_ELEMENT_H
