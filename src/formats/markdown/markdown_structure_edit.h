#pragma once

#include "markdown_parser.h"

namespace dockit {

struct MarkdownLineContext {
	int64_t start = 0;
	int64_t end = 0;
	String base_prefix;
	String continuation_prefix;
	String body;
	bool list_item = false;
	bool ordered_list = false;
	bool quote = false;
	bool task = false;
	int32_t list_number = 0;
	char32_t list_suffix = '.';
};

MarkdownLineContext line_context_at(const String& p_text, int64_t p_offset); // 读取当前行的容器前缀和正文
bool line_has_table_pipe(const String& p_line); // 检查代码跨度以外的表格分隔符
bool is_table_separator_line(const String& p_line); // 检查表格分隔行
int32_t table_column_count(const String& p_line); // 读取表格行列数
bool read_fence_opener(const String& p_line, String& r_fence); // 读取代码起始围栏
String leading_code_indent_at(const String& p_text, int64_t p_offset); // 读取代码行缩进

// 结构命令只描述源码事务，不访问 DOM、控件或撤销栈
struct MarkdownParagraphEdit {
	int64_t from = 0;
	int64_t to = 0;
	String text;
	int64_t caret = 0;
};

// 返回一次换段的源码替换和明确的新插入点，光标不能由可见字符数量推算
MarkdownParagraphEdit prepare_markdown_paragraph_edit(const String& p_text, int64_t p_anchor,
	int64_t p_caret, const std::vector<MarkdownBlock>& p_blocks, bool p_soft_break, bool p_source_mode, const MarkdownParseOptions& p_options);

}
