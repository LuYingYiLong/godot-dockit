#pragma once

#include "markdown_parser.h"

#include <vector>

namespace dockit {

// 将编辑器源码状态投影为供 Markdown 布局使用的块，不修改解析器快照
class MarkdownEditProjection {
public:
	static std::vector<MarkdownBlock> build(const std::vector<MarkdownBlock>& p_blocks,
		const godot::String& p_source, const std::vector<int64_t>& p_line_starts,
		const MarkdownParseOptions& p_options, int64_t p_active_caret = -1);
};

}
