#include "../ValorSurgeSwitcher/SurgeRow.c"
#undef NDEBUG
#include <assert.h>

static Pair requested_box;
static int sizes, writes, measures;
static bool sized_before_write;

static void fixture_resize(Widget label, const Pair *box)
{
    assert(box->x == requested_box.x && box->y == requested_box.y);
    *(float *)(label + 0x20) = *(float *)(label + 0x240) = box->x;
    *(float *)(label + 0x24) = *(float *)(label + 0x244) = box->y;
    sized_before_write = true;
    ++sizes;
}

static bool fixture_write(Widget label, const char *text)
{
    assert(sized_before_write && *(int *)(ref(label, 0x28) + 0xc8) == 0);
    assert(*(float *)(label + 0x20) == requested_box.x && *(float *)(label + 0x24) == requested_box.y);
    assert(!strchr(text, '<'));
    *(const char **)(label + 0x140) = text;
    ++writes;
    return true;
}

static void fixture_font(Widget label, int size)
{
    assert(size >= 1 && size <= 128 && sized_before_write);
    *(int *)(label + 0x248) = size;
}

static Pair fixture_ink(Widget label)
{
    int font = *(int *)(label + 0x248);
    /* Even at the smallest font the simulated fallback glyph occupies 8px. */
    size_t chars = strlen((const char *)ref(label, 0x140));
    ++measures;
    return (Pair){fmaxf(8, (float)chars * font / 2), (float)font};
}

static void test_caption(void)
{
    const MarkerText native = {fixture_resize,fixture_write,fixture_font,fixture_ink};
    _Alignas(16) BYTE cfg[0xd0] = {0}, label[0x250] = {0};
    *(int *)(cfg + 0xc8) = 5; /* Seed the unsafe legacy mode. */
    init_caption(cfg);
    assert(*(int *)(cfg + 0xc8) == 0 && *(int *)(cfg + 0x50) == 96 && *(int *)(cfg + 0x54) == 20);
    *(Widget *)(label + 0x28) = cfg;
    const char *text = "In wachtrij";
    MarkerCache cache = {0};
    sizes = writes = measures = 0;
    sized_before_write = false;
    requested_box = (Pair){96,20};
    assert(paint_marker(label,text,requested_box,15,1,&cache,&native));
    assert(cache.fits && sizes == 1 && writes == 1 && measures >= 1 && measures <= 8);
    int previous = measures;
    sized_before_write = false;
    assert(paint_marker(label,text,requested_box,15,1,&cache,&native));
    assert(!sized_before_write && sizes == 1 && writes == 1 && measures == previous);
    requested_box = (Pair){40,18};
    assert(paint_marker(label,text,requested_box,128,1,&cache,&native));
    assert(cache.fits && sizes == 2 && writes == 1 && measures - previous <= 8);
    previous = measures;
    sized_before_write = false;
    requested_box = (Pair){1,1};
    const char *long_text = "Wartet auf die nächste verfügbare Aktivierung";
    assert(paint_marker(label,long_text,requested_box,128,1,&cache,&native));
    assert(!cache.fits && sizes == 3 && writes == 2 && measures - previous <= 8);
    sized_before_write = false;
    requested_box = (Pair){140,25};
    assert(paint_marker(label,text,requested_box,18,2,&cache,&native));
    assert(sized_before_write && cache.fits && sizes == 4 && writes == 3);
    assert(!paint_marker(label,"<icon name=Key_Special_Check>",requested_box,18,2,&cache,&native));
    *(int *)(cfg + 0xc8) = 5;
    assert(!paint_marker(label,text,requested_box,18,2,&cache,&native));
    assert(sizes == 4 && writes == 3);
}

static _Alignas(16) BYTE strokes[2][0x150], stroke_cfg[2][0xd0];
static BYTE stock_brush;
static int strokes_sized;

static Widget fixture_stroke(Widget group, int type, int kind, Widget texture)
{
    assert(group && type == image_type && (kind == tick_short || kind == tick_long));
    assert(texture == &stock_brush);
    int index = kind == tick_long;
    Widget stroke = strokes[index], cfg = stroke_cfg[index];
    if (!ref(stroke, 0x28)) {
        init_stroke(cfg,kind);
        *(Widget *)(stroke + 0x28) = cfg;
        assert(cfg[0xa1] == 4 && !cfg[0x60]);
        assert(*(float *)(cfg+0x98) == (index ? -41 : 44));
        assert(*(float *)(cfg+0x9c) == *(float *)(cfg+0x98));
        assert(!memcmp(cfg+0x80, (float[]){0.361f,0.521f,0.168f,1}, 4*sizeof(float)));
    }
    return stroke;
}

static void fixture_image_size(Widget stroke, const Pair *box)
{
    assert(box->x >= 1 && box->y > box->x);
    memcpy(stroke+0x20,box,sizeof *box);
    ++strokes_sized;
}

static void fixture_show(Widget stroke, bool visible) { stroke[0x78] = visible; }

static void test_check(void)
{
    BYTE group = 0;
    memset(strokes, 0, sizeof strokes);
    strokes_sized = 0;
    Layout l = {.box={0,0,124,44},.side=36,.columns=3,.pitch=40};
    assert(paint_check(&group,&stock_brush,&l,-1,fixture_stroke,fixture_image_size,fixture_show));
    assert(!strokes[0][0x78] && !strokes[1][0x78] && !strokes_sized);
    for (int side = 36; side >= 6; side -= 2) {
        l.side = side;
        l.pitch = side + gap;
        l.box.width = inset * 2 + l.columns * l.pitch - gap;
        for (int target = 0; target < 4; ++target) {
            assert(paint_check(&group,&stock_brush,&l,target,fixture_stroke,fixture_image_size,fixture_show));
            Pair tile = cell_position(&l,target);
            assert(strokes[0][0x78] && strokes[1][0x78]);
            for (int i = 0; i < 2; ++i) {
                Widget arm = strokes[i];
                float width = *(float *)(arm+0x20), height = *(float *)(arm+0x24);
                float cx = *(float *)(arm+0xe0) + width/2, cy = *(float *)(arm+0xe4) + height/2;
                float angle = *(float *)(stroke_cfg[i]+0x98) * (3.14159265f/180);
                float half_w = (fabsf(cosf(angle))*width + fabsf(sinf(angle))*height)/2;
                float half_h = (fabsf(sinf(angle))*width + fabsf(cosf(angle))*height)/2;
                assert(cx - half_w >= tile.x && cx + half_w <= tile.x + side);
                assert(cy - half_h >= tile.y && cy + half_h <= tile.y + side);
            }
        }
    }
    assert(strokes_sized == 2 * 16 * 4);
    assert(paint_check(&group,&stock_brush,&l,-1,fixture_stroke,fixture_image_size,fixture_show));
    assert(!strokes[0][0x78] && !strokes[1][0x78]);
}

static void inside(Layout l, int count, int waiting)
{
    for (int i = 0; i < count; ++i) {
        Pair p = cell_position(&l, i);
        assert(p.x >= 0 && p.y >= 0 && p.x + l.side <= l.box.width && p.y + l.side <= l.box.height);
        if (i && i % l.columns) assert(p.x >= cell_position(&l, i - 1).x + l.side + gap);
        if (i >= l.columns) assert(p.y >= cell_position(&l, i - l.columns).y + l.side + gap);
    }
    if (waiting >= 0 && l.caption.y > 0) {
        Pair p = caption_position(&l, waiting), tile = cell_position(&l, waiting);
        assert(p.x >= 0 && p.x + l.caption.x <= l.box.width);
        assert(p.y >= 0 && p.y + l.caption.y == tile.y);
        assert(tile.x + l.side / 2 >= p.x && tile.x + l.side / 2 <= p.x + l.caption.x);
    }
}

static void same_tiles(Layout plain, Layout queued, int count)
{
    assert(plain.side == queued.side && plain.columns == queued.columns);
    for (int i = 0; i < count; ++i) {
        Pair a = cell_position(&plain,i), b = cell_position(&queued,i);
        assert(plain.box.left + a.x == queued.box.left + b.x);
        assert(plain.box.top + a.y == queued.box.top + b.y);
    }
}

void test_valor_row(void)
{
    test_check();
    test_caption();
    _Alignas(16) BYTE icon[0x90] = {0};
    for (int hovered = 0; hovered <= 1; ++hovered) {
        tint_icon(icon,true,hovered);
        assert(!memcmp(icon + 0x80,(float[]){0.021219019f,0.5394796f,0.17788844f,1},4*sizeof(float)));
        tint_icon(icon,false,hovered);
        assert(!memcmp(icon + 0x80,(float[]){1,0.15592644f,0.15592644f,hovered ? 1 : 0.84f},4*sizeof(float)));
    }
    Box frame = {0,0,1920,1080}, strip = {1519,103,310,40};
    Layout l;
    const int counts[] = {1,2,4,18};
    for (size_t j = 0; j < sizeof counts / sizeof *counts; ++j) {
        int n = counts[j];
        Layout plain, queued;
        assert(layout(&plain,frame,strip,strip.top,n,-1,(Pair){140,21}));
        assert(plain.side == 36 && plain.columns == n && plain.caption.y == 0);
        assert(plain.box.left + plain.box.width == strip.left + strip.width);
        assert(plain.box.top + plain.box.height == strip.top - 20 - gap);
        inside(plain,n,-1);
        for (int target = 0; target < n; ++target) {
            assert(layout(&queued,frame,strip,strip.top,n,target,(Pair){140,21}));
            assert(queued.box.top >= frame.top + 12 && queued.caption.y == 21);
            same_tiles(plain,queued,n);
            inside(queued,n,target);
        }
    }
    Box compact = {0,0,480,400}, short_strip = {25,240,280,30};
    Layout before;
    assert(layout(&before,compact,short_strip,short_strip.top,18,-1,(Pair){140,22}));
    assert(before.columns == 7 && before.side == 36);
    for (int target = 0; target < 18; ++target) {
        assert(layout(&l,compact,short_strip,short_strip.top,18,target,(Pair){140,22}));
        assert(l.caption.y == 22 && l.box.top >= 12);
        inside(l,18,target);
        same_tiles(before,l,18);
    }
    Box narrow = {33,11,320,240}, small_strip = {54,227,282,24};
    assert(layout(&l,narrow,small_strip,small_strip.top,256,91,(Pair){140,20}));
    assert(l.columns < 256 && l.box.left >= narrow.left + 12 && l.box.top >= narrow.top + 12);
    assert(l.box.top + l.box.height <= small_strip.top - 20 - gap);
    inside(l,256,91);
    /* A taller native title takes precedence. Keep the icons when only the
       caption no longer fits. Never put the row back over the prompt. */
    assert(layout(&l,frame,strip,62,4,1,(Pair){240,45}));
    assert(l.side == 36 && l.caption.y == 0 && l.box.top + l.box.height == 62 - gap);
    assert(!layout(&l,frame,strip,22,4,1,(Pair){240,45}));
    assert(!layout(&l,frame,strip,strip.top,257,-1,(Pair){0,0}));
    assert(!layout(&l,frame,(Box){NAN,0,40,40},0,1,-1,(Pair){0,0}));

    _Alignas(16) BYTE widgets[9][0x180] = {{0}};
    _Alignas(16) BYTE cfg[9][0x30] = {{0}};
    _Alignas(16) BYTE fake_hud[0x108] = {0};
    for (int i = 0; i < 9; ++i) *(Widget *)(widgets[i] + 0x28) = cfg[i];
    for (int i = 0; i < 5; ++i) *(Widget *)(widgets[i] + 0x40) = widgets[i+1];
    memcpy(cfg[0]+8, valor_id, 16);
    memcpy(cfg[3]+8, wheel_id, 16);
    memcpy(cfg[5]+8, frame_id, 16);
    memcpy(cfg[6]+8, private_prefix, sizeof private_prefix);
    cfg[6][19] = row;
    *(unsigned int *)(cfg[6]+20) = 42;
    Widget children[] = {widgets[6]};
    *(int *)(widgets[3]+0x48) = 1;
    *(Widget **)(widgets[3]+0x50) = children;
    widgets[3][0x78] = widgets[6][0x78] = 1;
    assert(wheel_for(widgets[0]) == widgets[3]); /* The stock Valor strip is hidden. */
    SurgeRowView v = {.row=widgets[6], .count=1, .generation=42};
    assert(surge_row_input_anchor(widgets[3],&v) == widgets[3]);
    --v.generation;
    assert(!surge_row_input_anchor(widgets[3],&v)); /* Allocator reused row address. */
    ++v.generation;
    v.row = (Widget)(uintptr_t)1;
    assert(!surge_row_input_anchor(widgets[3],&v)); /* Dead pointers are never dereferenced. */
    v.row = widgets[6];
    widgets[3][0x78] = 0;
    assert(!surge_row_input_anchor(widgets[3],&v));
    widgets[3][0x78] = 1;
    *(Widget *)(fake_hud+0xe8) = widgets[0];
    *(Widget *)(fake_hud+0xf0) = widgets[7];
    *(Widget *)(fake_hud+0x100) = widgets[8];
    geometry(fake_hud,&v.geometry);
    assert(!surge_row_layout_changed(fake_hud,&v));
    widgets[8][0x78] = 1;
    assert(!surge_row_layout_changed(fake_hud,&v)); /* Reactivate is below the row. */
    geometry(fake_hud,&v.geometry);
    *(float *)(widgets[5]+0x20) = 1280;
    assert(surge_row_layout_changed(fake_hud,&v));
    geometry(fake_hud,&v.geometry);
    *(float *)(widgets[7]+0x20) = 180;
    assert(surge_row_layout_changed(fake_hud,&v));
    Widget rewards[] = {widgets[0], widgets[1], widgets[2]};
    assert(index_of(rewards,3,widgets[2]) == 2);
    assert(index_of(rewards,3,NULL) == -1 && index_of(rewards,3,widgets[8]) == -1);
}
