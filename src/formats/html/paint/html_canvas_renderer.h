#pragma once

#include "html_paint_run.h"
#include "formats/html/layout/html_layout_statistics.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/rid.hpp>

namespace godot {
	class CanvasItem;
}

namespace dockit {
	class HTMLCanvasRenderer : public godot::RefCounted {
		GDCLASS(HTMLCanvasRenderer, godot::RefCounted)

		struct Surface {
			godot::RID viewport;
			godot::RID canvas;
		};

		struct FilterRegion {
			godot::Rect2 box;
			HTMLPlaneTransform uv_to_box;
			HTMLPlaneTransform box_to_uv;
		};

		struct CanvasDrawing {
			godot::Callable redraw;
			godot::Callable exiting;
			HTMLLayoutStatistics* statistics = nullptr;
			godot::RID overlay_item;
			godot::RID selection_background_item;
			bool selection_cache_valid = false;
			uint64_t selection_cache_generation = 0;
			godot::Vector2 selection_cache_position;
			godot::Vector2 selection_cache_viewport_origin;
			godot::Rect2 selection_cache_clip;
			godot::Color selection_cache_fallback_color;
			std::vector<godot::RID> items;
			std::vector<Surface> surfaces;
			std::vector<uint64_t> surface_bytes;
			std::vector<godot::Ref<godot::ShaderMaterial>> materials;
			int32_t run_count = 0;
			std::size_t item_count = 0;
			std::size_t surface_count = 0;
			uint64_t redraw_id = 0;
			bool submitted = false;
			bool order_passes = false;
			godot::HashMap<godot::RID, std::size_t> pass_indices;
			std::vector<godot::RID> pass_parents;
			std::vector<std::pair<godot::RID, godot::RID>> texture_dependencies;

			void clear();																		// 清除当前存储的数据
			void begin_submission(godot::RenderingServer& p_server, HTMLLayoutStatistics* p_statistics);	// 重置本帧状态并复用空闲绘制资源
			godot::RID add_item(
				godot::RenderingServer& p_server,
				const godot::RID& p_parent,
				int32_t p_draw_index
			);																					// 添加项目
			Surface add_surface(
				godot::RenderingServer& p_server,
				const godot::RID& p_parent,
				const godot::Vector2i& p_size,
				const godot::Transform2D& p_mapping,
				bool p_hdr
			);																					// 创建并注册离屏绘制图层
			void set_surface_parent(
				godot::RenderingServer& p_server,
				const godot::RID& p_surface, const godot::RID& p_parent
			);																					// 设置图层父节点
			void order_surface_passes(
				godot::RenderingServer& p_server,
				const godot::RID& p_viewport,
				std::size_t p_start
			);																					// 按绘制依赖关系排序离屏图层通道
		};

		godot::HashMap<uint64_t, CanvasDrawing> drawings;
		godot::Ref<godot::ShaderMaterial> opacity_material;
		godot::Ref<godot::Shader> filter_shader;
		godot::Ref<godot::Shader> mask_shader;
		godot::Ref<godot::Shader> projection_shader;
		godot::Ref<godot::Shader> background_blend_shader;
		godot::Ref<godot::Shader> element_blend_shader;
		uint64_t next_redraw_id = 0;

		void on_canvas_redraw(uint64_t p_canvas_id);
		static void finish_canvas_redraw(
			uint64_t p_renderer_id,
			uint64_t p_canvas_id,
			uint64_t p_redraw_id
		);
		void detach_canvas(uint64_t p_canvas_id);
		Surface filter_surface(
			godot::RenderingServer& p_server,
			CanvasDrawing& p_drawing,
			Surface p_source,
			const godot::RID& p_parent,
			const godot::Vector2i& p_size,
			const godot::Vector2& p_scale,
			const std::vector<HTMLPaintFilter>& p_filters,
			const godot::Transform2D& p_matrix,
			bool p_hdr,
			const FilterRegion* p_region = nullptr
		);

	protected:
		static void _bind_methods() {}

	public:
		~HTMLCanvasRenderer() override;

		void draw_overlay_rect(
			godot::CanvasItem& p_canvas,
			const godot::Rect2& p_rect,
			const godot::Rect2& p_clip,
			const godot::Color& p_color,
			HTMLLayoutStatistics* p_statistics
		);
		void submit(
			godot::CanvasItem& p_canvas,
			const godot::Vector2& p_position,
			const godot::Rect2& p_clip,
			const std::vector<HTMLPaintRun>& p_runs,
			const std::vector<HTMLPaintGroup>& p_groups,
			const std::vector<HTMLPaintRun>& p_diagnostics,
			const HTMLHighlight& p_selection,
			const std::vector<HTMLSelectionRegion>& p_selection_regions,
			const HTMLHighlight& p_search,
			const godot::Vector2& p_viewport_origin,
			bool p_selection_only = false,
			const HTMLTextRenderEffects& p_text_effects = {},
			const std::vector<HTMLTextReplacement>* p_replacements = nullptr,
			HTMLLayoutStatistics* p_statistics = nullptr,
			uint64_t p_paint_generation = 0
		);																						// 将绘制指令和高亮内容提交到画布
		void queue_redraws() const;																// 执行已排队的 Canvas 重绘回调
	};
}
