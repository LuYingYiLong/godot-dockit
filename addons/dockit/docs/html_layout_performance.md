# HTML layout performance

`HTMLLabel` and `HTMLLayout` expose optional cumulative statistics:

```gdscript
html_label.set_layout_statistics_enabled(true)
html_label.reset_layout_statistics()
# Perform the operation to measure and wait for its deferred refresh
await get_tree().process_frame
await get_tree().process_frame
var statistics: Dictionary = html_label.get_layout_statistics()
print(statistics.layout_count, " layouts, ", statistics.layout_usec, " us")
```

Statistics are disabled by default. Switching them off retains existing counters;
`reset_layout_statistics()` clears them without invalidating the document. Reading
statistics does not flush queued work. Parsing and clearing a document retain the
statistics switch and counters.

Each phase has a `_count` and `_usec` entry. Times are cumulative microseconds;
nested phases overlap, so adding their times does not give a total frame time.

| Phase | Meaning |
| --- | --- |
| `refresh_requests` | Host refresh requests before deferred coalescing; count only |
| `refresh` | Actual HTMLLabel refresh calls |
| `style` | Style preparation, recomputation, or hover style checks |
| `render_tree` | Explicit render tree reconstruction, including restyling |
| `measurement` | Intrinsic inline size cache misses |
| `measurement_cache_hits` | Reused intrinsic inline sizes; count only |
| `layout` | Calls to litehtml document layout, including convergence passes |
| `geometry` | Visual geometry index reconstruction |
| `paint` | Full drawing command recording |
| `text_index` | Logical text, accessibility text, and selection range indexing |
| `anchors` | Anchor collection |
| `tab_order` | Focus navigation collection |
| `scrollbar` | Host scrollbar convergence iterations |
| `interaction` | Host interaction updates |
| `hover` | Hover chain and dependent style updates |
| `text_offset` | DOM boundary to laid-out text offset conversions |
| `text_offset_index_hit` | Conversions served by the cached text-node index; count only |
| `text_offset_fallback` | Element or uncached boundary conversions using the general path; count only |
| `markdown_source_map` | Markdown rendered-to-source map maintenance |
| `markdown_source_map_reuse` | Updates that retain the unchanged mapping prefix; count only |
| `markdown_source_map_fallback` | Full source-map rebuilds, including composition, raw HTML, footnotes, or non-monotonic maps; count only |
| `draw_overlay` | Caret and other overlay submission |
| `paint_resource_reuse` | Reused canvas items, surfaces, and overlay items; count only |
| `paint_resource_create` | Newly created canvas items, surfaces, and overlay items; count only |
| `selector_cache_hit` / `selector_cache_miss` | Parsed selector lists reused or newly parsed for DOM queries; count only |
| `id_index_hit` / `id_index_rebuild` | ID lookup served by the document index or rebuilt after DOM mutation; count only |
| `text_hit_index_hit` / `text_hit_index_fallback` | Text hit test narrowed to visual rows or used the complete scan; count only |
| `text_hit_candidate` | Text runs inspected after visual row lookup |
| `layout_block_reuse` / `layout_block_reflow` | Eligible block formatting contexts restored from a stable subtree cache or recalculated |

Host phases remain zero for standalone HTMLLayout. Parsing is not a separately
timed phase. Use a warm document when measuring layout rather than initial loading.

Unchanged layouts reuse their viewport results. When layout inputs change,
automatic scrollbars converge from unconditional gutters again, allowing bars to
disappear when content shrinks. Ordinary HTMLLabel documents prepare viewport
styles before measuring content; container queries and active layout-affecting
CSS animation/transition values keep the complete layout path. Paint-only values
such as color and opacity update drawing without rebuilding layout geometry.

Stylesheet application reuses per-tag candidate lists, preserving the cascade
order while skipping rules whose rightmost selector targets a different tag.
DOM selector queries cache parsed selectors, ID lookups use a lazy document
index, and text hit tests narrow candidates by visual row. DOM or text edits
invalidate only the indexes that depend on the changed data.

DOM edits conservatively invalidate styles and layout. Intrinsic measurements can
survive convergence passes when their content/style generation and constraints
match. Pure drawing changes reuse geometry and anchors. Logical text indexes also
reuse their cached ranges when the recorded text commands still match; embedded
objects and ellipsized content use complete text indexing.

Layout still traverses the document, but stable ordinary block formatting contexts
can restore their prior geometry and rendered width when their subtree revision
and containing-block inputs are unchanged. This cache excludes positioned, floated,
scrollable, intrinsic-size, grid-measurement, and second-pass layouts. DOM/style
edits invalidate affected entries; size-changing animations and asynchronous image
dimension changes conservatively invalidate the document cache epoch. The current
incremental source-map path avoids rebuilding the unchanged prefix for ordinary
edits when the source mapping is monotonic. Composition, connected multi-block raw
HTML, footnotes, reference calculation, and ambiguous mappings use the full map
path. Self-contained raw HTML can use local reconciliation. Canvas drawing retains
up to 256 idle canvas items and at most 16 MiB of estimated idle offscreen surface
memory per canvas; larger idle surface pools are released on the next submission.
Canvas drawing still records commands for the full document after a paint invalidation.

Self-contained raw HTML uses local DOM reconciliation, while its source map still
uses the full rebuild path because inline HTML nodes can make source boundaries
ambiguous. This keeps local DOM updates safe without claiming incremental mapping
for mixed Markdown/HTML content.

Run `tests/markdown_pipeline/html_layout.gd` for geometry/text/hit-test comparisons
against fresh layouts and counter assertions. `tests/markdown_pipeline/run.gd`
covers the shared Markdown layout pipeline and streaming source mapping.

Debug builds also accept `DOCKIT_HTML_LAYOUT_REFERENCE=1` at process startup to
exercise the complete calculation path. The same regression script emits a layout
signature for comparison. This switch is ignored in release builds.

Counter comparisons for the 320 × 180 regression fixtures:

| Operation | Complete calculation reference | Cached path |
| --- | --- | --- |
| Stable overflowing document, one coalesced refresh: layouts | 2 | 0 |
| Automatic scrollbar convergence: intrinsic measurements | 2 | 1 |
| Reserved scrollbar gutter, initial layouts | 2 | 1 |
| Color hover: logical text index rebuilds | 1 | 0 |
| Color hover: anchor collections | 1 | 0 |
| Paint-only color transition: layout/geometry rebuilds per sample | 1 / 1 | 0 / 0 |

These counts describe the fixtures, not a speedup guarantee for other documents.
