extends SceneTree


var _failures: Array[String]
var _snapshots: Array[Dictionary]
var _reference: bool = OS.get_environment("DOCKIT_HTML_LAYOUT_REFERENCE") == "1"


func _initialize() -> void:
	create_timer(20.0).timeout.connect(_timed_out)
	_run.call_deferred()


func _timed_out() -> void:
	push_error("HTML layout regression timed out")
	quit(1)


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _serve_images(p_server: TCPServer, p_images: Array[PackedByteArray]) -> void:
	for png: PackedByteArray in p_images:
		while not p_server.is_connection_available():
			await process_frame
		var peer: StreamPeerTCP = p_server.take_connection()
		while peer.get_available_bytes() == 0:
			peer.poll()
			await process_frame
		peer.get_data(peer.get_available_bytes())
		var response: PackedByteArray = ("HTTP/1.1 200 OK\nContent-Type: image/png\nContent-Length: %d\nConnection: close\n\n" % png.size()).to_utf8_buffer()
		response.append_array(png)
		peer.put_data(response)
		peer.disconnect_from_host()
	p_server.stop()


func _wait_for_image(p_image: HTMLImageElement, p_size: Vector2) -> void:
	for frame: int in range(120):
		await process_frame
		if p_image.get_intrinsic_size().is_equal_approx(p_size):
			return
	_check(false, "Asynchronous image dimensions did not update")


func _test_dom_query_cache() -> void:
	var cache_layout: HTMLLayout = _make_layout("<p id='cache'>Initial</p>", Vector2i(320, 120))
	var cache_element: HTMLElement = cache_layout.get_element_by_id("cache")
	_check(cache_layout.get_element_by_id("cache") == cache_element, "Repeated ID lookup returned a different node")
	_check(cache_layout.query_selector("#cache") == cache_element, "Selector query missed the cached element")
	_check(cache_layout.query_selector("#cache") == cache_element, "Repeated selector query changed its result")
	cache_element.set_attribute("id", "renamed")
	_check(cache_layout.get_element_by_id("cache") == null, "ID index retained an obsolete attribute")
	_check(cache_layout.get_element_by_id("renamed") == cache_element, "ID index missed an updated attribute")
	var text_node: HTMLTextNode = cache_element.get_first_child() as HTMLTextNode
	var rebuilds_before_text_edit: int = cache_layout.get_layout_statistics().id_index_rebuild_count
	text_node.set_data("Updated")
	_check(cache_layout.get_element_by_id("renamed") == cache_element, "Text edits invalidated the ID lookup result")
	var stats: Dictionary = cache_layout.get_layout_statistics()
	if OS.get_environment("DOCKIT_HTML_LAYOUT_REFERENCE") != "1":
		_check(stats.selector_cache_hit_count > 0 and stats.selector_cache_miss_count > 0,
			"Selector parsing did not use its bounded cache")
		_check(stats.id_index_hit_count > 0 and stats.id_index_rebuild_count > 0,
			"ID queries did not use the document index")
		_check(stats.id_index_rebuild_count == rebuilds_before_text_edit,
			"Text edits unnecessarily rebuilt the ID index")


func _make_layout(p_html: String, p_size: Vector2i) -> HTMLLayout:
	var layout: HTMLLayout = HTMLLayout.new()
	layout.set_layout_statistics_enabled(true)
	_check(layout.parse(p_html) == OK, "HTML parse failed")
	_check(layout.layout(p_size) == OK, "HTML layout failed")
	return layout


func _compare(p_layout: HTMLLayout, p_html: String, p_size: Vector2i, p_ids: PackedStringArray) -> void:
	var reference: HTMLLayout = _make_layout(p_html, p_size)
	_check(p_layout.get_content_size() == reference.get_content_size(), "Fresh layout content size differs")
	_check(p_layout.get_plain_text() == reference.get_plain_text(), "Fresh layout text differs")
	_check(p_layout.get_accessible_text() == reference.get_accessible_text(), "Fresh accessible text differs")
	for element_id: String in p_ids:
		var actual: HTMLElement = p_layout.get_element_by_id(element_id)
		var expected: HTMLElement = reference.get_element_by_id(element_id)
		_check(actual.get_bounding_rect().is_equal_approx(expected.get_bounding_rect()), "Fresh element geometry differs: " + element_id)
		var point: Vector2 = expected.get_bounding_rect().get_center()
		var hit: HTMLElement = p_layout.get_element_at(point)
		var reference_hit: HTMLElement = reference.get_element_at(point)
		_check((hit == null) == (reference_hit == null), "Fresh hit availability differs")
		if hit != null and reference_hit != null:
			_check(hit.get_attribute("id") == reference_hit.get_attribute("id"), "Fresh hit target differs")
	var rectangles: Array[Rect2]
	for element_id: String in p_ids:
		rectangles.append(p_layout.get_element_by_id(element_id).get_bounding_rect())
	_snapshots.append({"size": p_layout.get_content_size(), "text": p_layout.get_plain_text(), "rectangles": rectangles,})
	var count: int = p_layout.get_plain_text().length()
	_check(p_layout.get_selection_rects(0, count) == reference.get_selection_rects(0, count), "Fresh selection geometry differs")


func _check_embedded_object_selection() -> void:
	var image: Image = Image.create(16, 16, false, Image.FORMAT_RGBA8)
	image.fill(Color.GREEN)
	var inline_formula: ImageTexture = ImageTexture.create_from_image(image)
	inline_formula.set_meta("_dockit_copy_text", "$E = mc^2$")
	var display_formula: ImageTexture = ImageTexture.create_from_image(image)
	display_formula.set_meta("_dockit_copy_text", "$$\\int_0^\\infty e^{-x^2} dx$$")
	var mermaid: ImageTexture = ImageTexture.create_from_image(image)
	mermaid.set_meta("_dockit_copy_text", "flowchart LR\nA --> B\nB --> C")
	var textures: Dictionary = {
		"res://__dockit_test/inline.png": inline_formula,
		"res://__dockit_test/display.png": display_formula,
		"res://__dockit_test/mermaid.png": mermaid,
	}
	var document: HTMLDocument = HTMLDocument.new()
	document.text = "<p>Inline math: <img src='res://__dockit_test/inline.png'> and <img src='res://__dockit_test/inline.png'>.</p>"
	document.text += "<p>A second display formula:</p><div style='text-align:center'><img src='res://__dockit_test/display.png'></div>"
	document.text += "<h2>Mermaid</h2><figure><img src='res://__dockit_test/mermaid.png'></figure>"
	document.text += "<h2>Code</h2><pre><code>func greet(name: String) -&gt; void:\n\tprint(\"Hello\", name)</code></pre>"
	document.text += "<h2>HTML in Markdown</h2><details open><summary>HTML block inside the preview</summary><div><strong>Embedded HTML</strong><br><span>This content is rendered by the HTML layout.</span></div></details>"
	document.text += "<p>The paragraph after this block is Markdown again.</p><h2>Links and footnotes</h2><p>Keep editing to try different Markdown, LaTeX, and Mermaid syntax.</p>"
	document.set("_textures", textures)
	var embedded_layout: HTMLLayout = document.create_layout()
	_check(embedded_layout.layout(Vector2i(800, 600)) == OK, "Embedded object HTML layout failed")
	var plain_text: String = embedded_layout.get_plain_text()
	for needle: String in ["and", "A second display formula:", "Mermaid", "Code", "func greet", "HTML in Markdown", "The paragraph after", "Keep editing",]:
		var offset: int = plain_text.find(needle)
		var rects: Array[Rect2] = embedded_layout.get_selection_rects(offset, offset + needle.length())
		_check(offset >= 0 and not rects.is_empty(), "Embedded object lost selection geometry for: " + needle)


func _check_space_selection() -> void:
	for source: String in ["<p>A B</p>", "<p>A   B</p>", "<p>A\nB</p>",]:
		var layout: HTMLLayout = _make_layout(source, Vector2i(320, 120))
		var plain_text: String = layout.get_plain_text()
		_check(plain_text == "A B", "Collapsed whitespace changed plain text: " + source)
		_check(layout.get_accessible_text() == "A B", "Collapsed whitespace changed accessible text: " + source)
		if plain_text == "A B":
			var rects: Array[Rect2] = layout.get_selection_rects(1, 2)
			_check(not rects.is_empty() and rects[0].size.x > 0.0,
				"Selected word separator has no highlight geometry: " + source)
	var split_layout: HTMLLayout = _make_layout("<p>A<strong>B</strong>C</p>", Vector2i(320, 120))
	var split_rects: Array[Rect2] = split_layout.get_selection_rects(0, 3)
	_check(split_rects.size() >= 1, "Selection across inline style fragments lost its DOM range geometry")


func _run() -> void:
	get_root().size = Vector2i(800, 600)
	_check_embedded_object_selection()
	_check_space_selection()
	var unicode_layout: HTMLLayout = _make_layout("<p id='unicode'>A😀中B</p>", Vector2i(320, 120))
	unicode_layout.set_layout_statistics_enabled(true)
	var id_element: HTMLElement = unicode_layout.get_element_by_id("unicode")
	_check(id_element == unicode_layout.get_element_by_id("unicode"), "Repeated ID lookup returned a different node")
	_check(unicode_layout.query_selector("#unicode") == id_element, "Selector query failed to find an indexed element")
	_check(unicode_layout.query_selector("#unicode") == id_element, "Repeated selector query changed its result")
	var query_stats: Dictionary = unicode_layout.get_layout_statistics()
	if OS.get_environment("DOCKIT_HTML_LAYOUT_REFERENCE") != "1":
		_check(query_stats.selector_cache_hit_count > 0 and query_stats.selector_cache_miss_count > 0,
			"Selector parsing did not use its bounded cache")
		_check(query_stats.id_index_hit_count > 0 and query_stats.id_index_rebuild_count > 0,
			"ID queries did not use the document index")
	var unicode_text: HTMLTextNode = id_element.get_first_child() as HTMLTextNode
	var unicode_range: HTMLRange = unicode_layout.create_range()
	_check(unicode_range.set_start(unicode_text, 1) == OK, "DOM Range rejected the UTF-16 offset before a surrogate pair")
	_check(unicode_range.set_end(unicode_text, 3) == OK, "DOM Range rejected the UTF-16 offset after a surrogate pair")
	_check(unicode_range.get_text() == "😀", "DOM Range did not measure emoji as two UTF-16 code units")
	var unicode_rects: Array[Rect2] = unicode_range.get_client_rects()
	_check(not unicode_rects.is_empty(), "UTF-16 text range lost its rendered geometry")
	if not unicode_rects.is_empty():
		var hit_offset: int = unicode_layout.hit_test_text(unicode_rects[0].get_center())
		_check(hit_offset >= 1 and hit_offset <= 3, "Visual text index returned an offset outside the hit range")
	var unicode_stats: Dictionary = unicode_layout.get_layout_statistics()
	if OS.get_environment("DOCKIT_HTML_LAYOUT_REFERENCE") != "1":
		_check(unicode_stats.text_offset_index_hit_count >= 2, "Text-node offsets did not use the cached index")
		_check(unicode_stats.text_hit_index_hit_count > 0 and unicode_stats.text_hit_candidate_count < unicode_stats.text_hit_index_hit_count * 4,
			"Text hit testing did not narrow the candidate set")
	var element_range: HTMLRange = unicode_layout.create_range()
	var unicode_parent: HTMLElement = unicode_layout.get_element_by_id("unicode")
	_check(element_range.set_start(unicode_parent, 0) == OK, "Element boundary start was rejected")
	_check(element_range.set_end(unicode_parent, 1) == OK, "Element boundary end was rejected")
	_check(not element_range.get_client_rects().is_empty(), "Element-boundary fallback lost its rendered geometry")
	_check(unicode_layout.get_layout_statistics().text_offset_fallback_count > 0, "Element boundaries did not use the fallback path")
	var unicode_static_range: HTMLStaticRange = HTMLStaticRange.from_range(unicode_range)
	_check(unicode_static_range.get_start_offset() == 1 and unicode_static_range.get_end_offset() == 3,
		"StaticRange did not snapshot UTF-16 endpoints")
	unicode_range.collapse()
	_check(unicode_static_range.get_start_offset() == 1 and unicode_static_range.get_end_offset() == 3,
		"StaticRange endpoints changed with the live Range")
	unicode_range.set_start(unicode_text, 1)
	unicode_range.set_end(unicode_text, 3)
	_check(unicode_range.delete_contents() == OK, "DOM Range could not delete a UTF-16 surrogate pair")
	_check(unicode_text.get_data() == "A中B", "Deleting an emoji corrupted adjacent Unicode text")
	_test_dom_query_cache()
	var viewport_size: Vector2i = Vector2i(320, 180)
	var source: String = "<style>body{margin:0}.row{display:flex}.cell{width:max-content;max-width:160px}table{border-collapse:collapse}</style><div class='row'><div id='a' class='cell'>中文 alpha beta</div><div id='b'>Right</div></div><table><tr><td>One</td><td id='c'>Two</td></tr></table>"
	var layout: HTMLLayout = _make_layout(source, viewport_size)
	layout.reset_layout_statistics()
	for index: int in range(12):
		_check(layout.layout(viewport_size) == OK, "Repeated layout failed")
	var stats: Dictionary = layout.get_layout_statistics()
	_check(stats.layout_count == 0 and stats.style_count == 0 and stats.geometry_count == 0 and stats.paint_count == 0, "Unchanged layout performed work")
	layout.get_element_by_id("b").set_text_content("Changed content wraps across the available width")
	_check(layout.layout(viewport_size) == OK, "Mutated layout failed")
	_compare(layout, source.replace("Right", "Changed content wraps across the available width"), viewport_size, ["a", "b", "c",])
	layout.set_layout_statistics_enabled(false)
	stats = layout.get_layout_statistics()
	layout.layout(Vector2i(300, 180))
	_check(layout.get_layout_statistics() == stats, "Disabled statistics changed counters")
	layout.reset_layout_statistics()
	_check(layout.get_layout_statistics().layout_count == 0, "Reset did not clear counters")
	layout.set_layout_statistics_enabled(true)
	layout.clear()
	_check(layout.is_layout_statistics_enabled(), "Clear disabled statistics")
	_check(layout.layout(viewport_size) != OK, "Layout before parse succeeded")

	var block_cache: HTMLLayout = _make_layout(
		"<style>body{margin:0}.cached{display:flow-root}</style><div id='first' class='cached'>Alpha</div><div id='second' class='cached'>Bravo</div>",
		viewport_size)
	var cached_sibling: HTMLElement = block_cache.get_element_by_id("second")
	var cached_sibling_rect: Rect2 = cached_sibling.get_bounding_rect()
	block_cache.reset_layout_statistics()
	var first_text: HTMLTextNode = block_cache.get_element_by_id("first").get_first_child() as HTMLTextNode
	first_text.set_data("Delta")
	_check(block_cache.layout(viewport_size) == OK, "Block-cache mutation layout failed")
	stats = block_cache.get_layout_statistics()
	if not _reference:
		_check(stats.layout_block_reuse_count > 0, "Unchanged flow-root sibling did not reuse its block layout")
	_check(cached_sibling.get_bounding_rect().is_equal_approx(cached_sibling_rect), "Block-cache reuse moved an unchanged sibling")
	_compare(block_cache, "<style>body{margin:0}.cached{display:flow-root}</style><div id='first' class='cached'>Delta</div><div id='second' class='cached'>Bravo</div>", viewport_size, ["first", "second",])

	var fixtures: PackedStringArray = [
		"<style>body{margin:0}#a{width:50vw;height:20vh}#b{display:grid;grid-template-columns:min-content 1fr}</style><div id='a'>Viewport</div><div id='b'><span>Grid min content</span><span>Cell</span></div>",
		"<style>#a{container-type:inline-size;width:220px}@container(min-width:200px){#b{font-size:28px}}</style><div id='a'><div id='b'>Container query</div></div>",
		"<style>#a{display:grid;grid-template-columns:1fr 1fr}#b{display:flex}</style><div id='a'><span>Grid</span><div id='b'>Flex content</div></div>",
		"<style>#a{height:60px;overflow:auto}#b{position:sticky;top:0;transform:translateX(3px)}</style><div id='a'><div id='b'>Sticky</div><div style='height:300px'>Scroll</div></div>",
	]
	for fixture: String in fixtures:
		var resized: HTMLLayout = _make_layout(fixture, viewport_size)
		resized.layout(Vector2i(260, 160))
		_compare(resized, fixture, Vector2i(260, 160), ["a", "b",])
		resized.layout(viewport_size)
		_compare(resized, fixture, viewport_size, ["a", "b",])

	var label: HTMLLabel = HTMLLabel.new()
	label.size = Vector2(viewport_size)
	label.set_layout_statistics_enabled(true)
	get_root().add_child(label)
	label.text = "<style>body{margin:0}#measure{width:max-content}#hover{transition:color 0.08s linear}#hover:hover{color:red}</style><div id='measure'>Intrinsic measurement</div><div id='hover'>Hover text</div><div id='tall' style='height:900px'>Tail</div>"
	await process_frame
	await process_frame
	stats = label.get_layout_statistics()
	print("HTML initial overflow statistics: ", stats)
	_check(stats.layout_count <= 2, "Initial automatic scrollbar used an extra base layout")
	if not _reference:
		_check(stats.measurement_cache_hits_count > 0, "Scrollbar convergence did not reuse intrinsic measurement")
	var selection_cache_label: HTMLLabel = HTMLLabel.new()
	selection_cache_label.size = Vector2(viewport_size)
	selection_cache_label.set_layout_statistics_enabled(true)
	get_root().add_child(selection_cache_label)
	selection_cache_label.text = "<style>body{margin:0;color:white}::selection{color:white}</style>Alpha beta gamma"
	await process_frame
	await process_frame
	selection_cache_label.set_selection_range(0, 5)
	RenderingServer.force_draw()
	await process_frame
	selection_cache_label.reset_layout_statistics()
	selection_cache_label.set_selection_range(1, 4)
	RenderingServer.force_draw()
	await process_frame
	stats = selection_cache_label.get_layout_statistics()
	if not _reference:
		_check(stats.selection_cache_hit_count > 0, "Selection movement repainted the static text layer")
	selection_cache_label.queue_free()
	var selection_merge_label: HTMLLabel = HTMLLabel.new()
	selection_merge_label.size = Vector2(viewport_size)
	selection_merge_label.set_layout_statistics_enabled(true)
	selection_merge_label.text = "<style>body{margin:0;color:white}::selection{color:white}.accent{color:red}</style>Alpha <span class='accent'>beta</span> gamma"
	get_root().add_child(selection_merge_label)
	await process_frame
	await process_frame
	selection_merge_label.reset_layout_statistics()
	selection_merge_label.set_selection_range(0, 16)
	RenderingServer.force_draw()
	await process_frame
	stats = selection_merge_label.get_layout_statistics()
	if not _reference:
		_check(stats.selection_rect_merged_count > 0, "Selection gaps across styled text fragments were not merged")
		_check(stats.selection_overlay_count > 0, "Merged selection background was not drawn through the overlay")
	selection_merge_label.queue_free()
	var viewport_reuse_label: HTMLLabel = HTMLLabel.new()
	viewport_reuse_label.size = Vector2(viewport_size)
	viewport_reuse_label.text = "<style>body{margin:0}.filtered{opacity:0.5}</style><div class='filtered'><span>Repeated</span><strong> offscreen render</strong></div><div style='height:900px'>Scroll content</div>"
	get_root().add_child(viewport_reuse_label)
	await process_frame
	await process_frame
	for step: int in range(4):
		var scroll_y: int = (step + 1) * 16
		viewport_reuse_label.set_scroll_offset(Vector2i(0, scroll_y))
		viewport_reuse_label.set_selection_range(step, step + 10)
		RenderingServer.force_draw()
		await process_frame
	_check(viewport_reuse_label.get_scroll_offset().y > 0, "Filtered HTML viewport did not scroll")
	viewport_reuse_label.queue_free()
	label.reset_layout_statistics()
	for index: int in range(8):
		label.notification(Control.NOTIFICATION_RESIZED)
	await process_frame
	await process_frame
	stats = label.get_layout_statistics()
	print("HTML repeated refresh statistics: ", stats)
	if not _reference:
		_check(stats.layout_count == 0 and stats.style_count == 0 and stats.geometry_count == 0, "Stable host refresh did not reuse its final viewport")
	var overflow_width: float = label.get_element_by_id("tall").get_bounding_rect().size.x
	label.get_element_by_id("tall").set_style_property("height", "20px")
	await process_frame
	await process_frame
	var no_overflow_width: float = label.get_element_by_id("tall").get_bounding_rect().size.x
	_check(no_overflow_width > overflow_width, "Scrollbar stayed after shrinking content")
	label.select_all()
	var selected: String = label.get_selected_text()
	var exit_motion: InputEventMouseMotion = InputEventMouseMotion.new()
	exit_motion.position = Vector2(700.0, 500.0)
	exit_motion.global_position = exit_motion.position
	get_root().push_input(exit_motion, true)
	await process_frame
	label.reset_layout_statistics()
	var motion: InputEventMouseMotion = InputEventMouseMotion.new()
	motion.position = label.get_element_by_id("hover").get_bounding_rect().get_center()
	motion.global_position = motion.position
	motion.relative = Vector2(1.0, 1.0)
	get_root().push_input(motion, true)
	await process_frame
	await process_frame
	await create_timer(0.16).timeout
	RenderingServer.force_draw()
	stats = label.get_layout_statistics()
	_check(label.get_computed_style_property(label.get_element_by_id("hover"), "color") == "rgb(255, 0, 0)", "Color hover did not run")
	_check(stats.paint_count > 0, "Hover did not repaint")
	_check(stats.layout_count == 0 and stats.geometry_count == 0, "Color hover caused layout or geometry rebuild")
	_check(stats.layout_block_reuse_count == 0, "Paint-only hover unnecessarily visited block layout")
	if not _reference:
		_check(stats.text_index_count == 0 and stats.anchors_count == 0, "Color hover rebuilt text or anchors")
		_check(stats.paint_resource_reuse_count > 0, "Redraw did not reuse canvas drawing resources")
	_check(label.get_selected_text() == selected, "Hover changed selection text")
	print("HTML paint-only statistics: ", stats)
	label.get_element_by_id("hover").set_style_property("font-size", "24px")
	await process_frame
	await process_frame
	_check(label.get_layout_statistics().layout_count > 0, "Font change did not invalidate layout")
	label.text = "<style>body{margin:0}</style><input id='range' type='range' min='0' max='100' value='20'><dialog id='dialog'><button id='confirm'>Confirm</button></dialog>"
	await process_frame
	await process_frame
	var range_input: HTMLInputElement = label.get_element_by_id("range") as HTMLInputElement
	var original_input_rect: Rect2 = range_input.get_bounding_rect()
	for value: int in [35, 60, 85,]:
		range_input.value = str(value)
		await process_frame
		_check(range_input.value == str(value), "Range state was lost")
		_check(range_input.get_bounding_rect().is_equal_approx(original_input_rect), "Range value changed layout bounds")
	var dialog: HTMLDialogElement = label.get_element_by_id("dialog") as HTMLDialogElement
	_check(dialog.show_modal() == OK, "Dialog did not open")
	await process_frame
	await process_frame
	var confirm: HTMLElement = label.get_element_by_id("confirm")
	_check(confirm.get_bounding_rect().has_area(), "Dialog child has no geometry")
	_check(label.get_element_at(confirm.get_bounding_rect().get_center()) == confirm, "Dialog hit target differs")
	_check(dialog.close() == OK, "Dialog did not close")
	await process_frame
	await process_frame
	_check(not dialog.is_modal(), "Closed dialog remained in top layer")
	label.text = "<style>@keyframes expand{from{width:30px}to{width:70px}}#animated{height:20px;animation:expand 0.03s forwards}</style><div id='animated'>Animation</div>"
	await create_timer(0.15).timeout
	_check(is_equal_approx(label.get_element_by_id("animated").get_bounding_rect().size.x, 70.0), "Animation did not reach its final layout")
	var server: TCPServer = TCPServer.new()
	var listening: Error = server.listen(0, "127.0.0.1")
	_check(listening == OK, "Local image server did not start")
	if listening == OK:
		var small_image: Image = Image.create(40, 24, false, Image.FORMAT_RGBA8)
		small_image.fill(Color.GREEN)
		var large_image: Image = Image.create(80, 32, false, Image.FORMAT_RGBA8)
		large_image.fill(Color.BLUE)
		_serve_images(server, [small_image.save_png_to_buffer(), large_image.save_png_to_buffer(),])
		var origin: String = "http://127.0.0.1:%d/" % server.get_local_port()
		label.text = "<style>body{margin:0}</style><img id='remote' src='%ssmall.png'>" % origin
		await process_frame
		var remote_image: HTMLImageElement = label.get_element_by_id("remote") as HTMLImageElement
		await _wait_for_image(remote_image, Vector2(40.0, 24.0))
		remote_image.src = origin + "large.png"
		await _wait_for_image(remote_image, Vector2(80.0, 32.0))
		_check(remote_image.get_bounding_rect().size.is_equal_approx(Vector2(80.0, 32.0)), "New image dimensions did not invalidate layout")
	label.queue_free()
	await process_frame
	var shadow_layout: HTMLLayout = _make_layout("<div id='host'><span id='assigned'>Assigned text</span></div>", viewport_size)
	var shadow_root: HTMLShadowRoot = shadow_layout.get_element_by_id("host").attach_shadow()
	_check(shadow_root != null, "Shadow root attachment failed")
	if shadow_root != null:
		shadow_root.replace_children([shadow_layout.parse_fragment("<div><slot>Fallback text</slot></div>"),])
		shadow_layout.layout(viewport_size)
		_check(shadow_layout.get_plain_text().contains("Assigned text"), "Slot lost assigned text")
		shadow_layout.get_element_by_id("host").set_inner_html("")
		shadow_layout.layout(viewport_size)
		_check(shadow_layout.get_plain_text().contains("Fallback text"), "Slot fallback did not invalidate layout")
	var reserved: HTMLLabel = HTMLLabel.new()
	reserved.size = Vector2(viewport_size)
	reserved.set_layout_statistics_enabled(true)
	get_root().add_child(reserved)
	reserved.text = "<style>html{overflow-y:scroll;scrollbar-gutter:stable}body{margin:0}</style><p>Reserved gutter</p>"
	await process_frame
	await process_frame
	print("HTML reserved gutter statistics: ", reserved.get_layout_statistics())
	if not _reference:
		_check(reserved.get_layout_statistics().layout_count == 1, "Reserved gutter performed an unnecessary base layout")
	reserved.queue_free()
	var printable: HTMLDocument = HTMLDocument.new()
	printable.text = "<style>@media print {p{font-size:24px}} @page {size:300px 200px;margin:10px}</style><p>Print layout</p>"
	var screen_layout: HTMLLayout = printable.create_layout()
	screen_layout.layout(viewport_size)
	var screen_size: Vector2i = screen_layout.get_content_size()
	var print_layout: HTMLPrintLayout = printable.create_print_layout()
	_check(print_layout.get_error() == OK and print_layout.get_page_count() > 0, "Print layout failed")
	_check(screen_layout.get_content_size() == screen_size, "Print layout changed screen geometry")
	await process_frame
	print("HTML layout signature: ", JSON.stringify(_snapshots))
	print("HTML layout regression: %d failures" % _failures.size())
	quit(0 if _failures.is_empty() else 1)
