#define MOD_LOG_NAME L"CliffRoutePrototype.log"
#include "../GameBuild.h"
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int status_count;
static void fixture_status(const char *message, BOOL append)
{
    assert(message && append);
    ++status_count;
}

#define write_mod_status fixture_status
#include "../CliffRoutePrototype/CliffRoutePrototype.c"
#undef write_mod_status

static int calls, fail_at, live_arrays, stock_link_releases;
static void *stock_links;

static BYTE fixture_resize(const void *type, Array *a, int count, BYTE initialize)
{
    assert(initialize && !a->items && !a->length && !a->capacity);
    assert(type == vertex_type || type == edge_type || type == node_type || type == link_type);
    size_t stride;
    if (type == vertex_type) stride = sizeof(Point);
    else if (type == edge_type) stride = sizeof(Edge);
    else if (type == node_type) stride = sizeof(TreeNode);
    else stride = sizeof(uint16_t);
    void *items = malloc((size_t)count * stride);
    assert(items);
    memset(items, 0xcd, (size_t)count * stride);
    *a = (Array){count, count, items};
    ++live_arrays;
    return ++calls != fail_at;
}

static void fixture_destroy(const void *type, Array *a)
{
    if (type == edge_type)
        for (int i = 0; i < a->length; ++i)
            fixture_destroy(link_type, &((Edge *)a->items)[i].links);
    if (type == link_type && a->items && a->items == stock_links) ++stock_link_releases;
    if (a->items) --live_arrays;
    free(a->items);
    *a = (Array){0};
}

/* Check the actual spatial lookup, including both endpoints of new grips.
   A flat iteration of the tree cannot detect an edge in the wrong branch. */
static BOOL can_find(const Route *route, int index, int edge, Point p, int depth)
{
    assert(index >= 0 && index < route->node_count && depth <= route->node_count);
    const TreeNode *node = route->tree + index;
    if (edge >= node->first && edge < node->first + node->count) return TRUE;
    if (node->left == UINT16_MAX) return FALSE;
    const float coord[3] = {p.x, p.y, p.z};
    assert(node->axis < 3);
    return can_find(route, coord[node->axis] < node->split ? node->left : node->right, edge, p, depth + 1);
}

static void check_stock_lookup(const Route *route, const float *low, const float *high)
{
    Route stock = *route;
    stock.tree = route->stock_tree;
    stock.node_count = route->stock_node_count;
    for (int edge = 0; edge < route->edges; ++edge) {
        int reachable = 0;
        for (int corner = 0; corner < 8; ++corner) {
            Point p = {corner & 1 ? high[0] : low[0], corner & 2 ? high[1] : low[1],
                       corner & 4 ? high[2] : low[2]};
            if (can_find(&stock, 0, edge, p, 0)) {
                assert(can_find(route, 0, edge, p, 0));
                ++reachable;
            }
        }
        assert(reachable);
    }
}

/* Check native indices and their ordering independently, including the shared
   endpoint on the other segment. Vertical climbing moves are not rail links. */
static void check_grip_links(const Route *route, int grip, const Edge *edge)
{
    const GripLinks expected = route->links ? route->links[grip] : (GripLinks){0};
    const uint16_t ends[2] = {expected.start, expected.end};
    const int count = !!ends[0] + !!ends[1];
    assert(edge->flags == (1 | (ends[0] ? 4 : 0) | (ends[1] ? 8 : 0)));
    assert(edge->links.length == count && edge->links.capacity >= count);
    if (!count) {
        assert(!edge->links.items && !edge->links.capacity);
        return;
    }
    const uint16_t *links = edge->links.items;
    assert(links);
    int read = 0;
    for (int side = 0; side < 2; ++side) {
        if (!ends[side]) continue;
        const int neighbor = ends[side] - 1;
        assert(neighbor < route->hold_count && neighbor != grip);
        assert(links[read++] == route->edges + neighbor);
        const GripLinks back = route->links[neighbor];
        assert((back.start == grip + 1) != (back.end == grip + 1));
        const Point a = route->holds[grip][side];
        const Point b = route->holds[neighbor][back.start == grip + 1 ? 0 : 1];
        assert(fabsf(a.x-b.x) < .01f && fabsf(a.y-b.y) < .01f && fabsf(a.z-b.z) < .01f);
    }
}

/* Submit one successful stream load through the same entry point as the game.
   Relocating the staged arrays must finish before the original loader resumes. */
static const Route *streamed_route;
static Bundle *streamed_bundle;
static int loader_calls;

static void fixture_finish(void *manager, BYTE *task)
{
    assert(!manager && task && streamed_bundle->edges.length == streamed_route->edges + streamed_route->hold_count);
    ++loader_calls;
}

static void stream_route(Bundle *b, const Route *route)
{
    BYTE *resource = calloc(1, 0x20 + sizeof *b), *instance = calloc(1, 0xa8);
    BYTE **objects = calloc(route->group_size, sizeof *objects);
    assert(resource && instance && objects);
    memcpy(resource, &resource_vtable, sizeof resource_vtable);
    memcpy(resource + 8, route->resource_id, 16);
    memcpy(resource + 0x20, b, sizeof *b);
    memcpy(instance + 8, route->instance_id, 16);
    objects[route->resource_index] = resource;
    objects[route->instance_index] = instance;
    struct { BYTE pad[0x28]; Group group; } data = {.group = {route->group_size, route->group_size, objects}};
    struct { BYTE pad[8]; void *data; } task = {.data = &data};
    prepare_group(&data.group); /* Instance does not own the resource yet. */
    memcpy(instance + 0xa0, &resource, sizeof resource);
    resource[8] ^= 1;
    prepare_group(&data.group);
    resource[8] ^= 1;
    instance[8] ^= 1;
    prepare_group(&data.group);
    instance[8] ^= 1;
    assert(!calls);
    streamed_route = route;
    streamed_bundle = (Bundle *)(resource + 0x20);
    loader_calls = 0;
    finish_loading_group = fixture_finish;
    on_load(NULL, (BYTE *)&task);
    const int allocations = calls;
    on_load(NULL, (BYTE *)&task);
    assert(loader_calls == 2 && allocations == calls);
    memcpy(b, streamed_bundle, sizeof *b);
    free(objects);
    free(instance);
    free(resource);
}

static int check_route(const Route *route, int failure)
{
    Bundle b = {0};
    Point *points = calloc(route->vertices, sizeof *points);
    Edge *old = calloc(route->edges, sizeof *old);
    TreeNode *nodes = malloc(route->stock_node_count * sizeof *nodes);
    assert(points && old && nodes);
    memcpy(nodes, route->stock_tree, route->stock_node_count * sizeof *nodes);
    b.vertices = (Array){route->vertices, route->vertices, points};
    b.edges = (Array){route->edges, route->edges, old};
    b.nodes = (Array){route->stock_node_count, route->stock_node_count, nodes};
    BYTE tag_storage[16] = {0x37,0x15,0x7a,0x04};
    b.tags = (Array){1, 1, tag_storage};
    memcpy(b.all_tags, tag_storage, sizeof tag_storage);
    /* Exercise an anchor whose first vertex is not the beginning of the array. */
    const int anchor_start = route->vertices - 2;
    for (int i = 0; i < route->vertices; ++i) points[i] = route->anchor_points[i % 2];
    memcpy(points + anchor_start, route->anchor_points, sizeof route->anchor_points);
    old[route->anchor_index] = (Edge){.normal = route->anchor_normal, .first = anchor_start,
                                     .tags = route->anchor_tag, .flags = route->anchor_flags};
    uint16_t *saved_links = malloc(sizeof *saved_links);
    assert(saved_links);
    *saved_links = (uint16_t)(route->edges - 1);
    old[0].links = (Array){1, 1, saved_links};
    stock_links = saved_links;
    Point *saved_points = malloc(route->vertices * sizeof *points);
    Edge *saved_edges = malloc(route->edges * sizeof *old);
    assert(saved_points && saved_edges);
    memcpy(saved_points, points, route->vertices * sizeof *points);
    memcpy(saved_edges, old, route->edges * sizeof *old);
    /* Bounds from the stock resource in each shipping route. */
    static const float daunt_low[4] = {6.669922f,0.42001534f,494.8309f,494.8309f};
    static const float daunt_high[4] = {9.603027f,4.4382954f,497.56808f,497.56808f};
    static const float coast_low[4] = {10.79834f,2.491665f,286.23706f,286.23706f};
    static const float coast_high[4] = {16.066284f,6.434292f,288.88385f,288.88385f};
    const float *low = route == &daunt ? daunt_low : coast_low;
    const float *high = route == &daunt ? daunt_high : coast_high;
    memcpy(b.low, low, sizeof b.low);
    memcpy(b.high, high, sizeof b.high);
    calls = stock_link_releases = 0;
    live_arrays = 4;
    fail_at = failure;
    nodes[0].count ^= 1;
    assert(!add_route(&b, route) && !calls);
    nodes[0] = route->stock_tree[0];
    if (!route->extend_bounds) {
        b.high[2] = b.low[2];
        assert(!add_route(&b, route) && !calls);
        b.high[2] = high[2];
    }
    old[route->anchor_index].flags ^= 0x40;
    assert(!add_route(&b, route) && !calls);
    old[route->anchor_index].flags ^= 0x40;
    if (failure) assert(!add_route(&b, route));
    else stream_route(&b, route);
    const int attempts = calls;
    assert(!stock_link_releases);
    assert(!memcmp(b.vertices.items, saved_points, route->vertices * sizeof *points));
    assert(!memcmp(b.edges.items, saved_edges, route->edges * sizeof *old));
    assert(*saved_links == route->edges-1);
    assert(b.tags.length == 1 && b.tags.capacity == 1 && b.tags.items == tag_storage);
    assert(!memcmp(b.all_tags, tag_storage, sizeof tag_storage));
    if (failure) {
        assert(attempts == failure && live_arrays == 4);
        assert(b.vertices.items == points && b.edges.items == old && b.nodes.items == nodes);
        assert(!memcmp(nodes, route->stock_tree, route->stock_node_count * sizeof *nodes));
        assert(!memcmp(b.low, low, sizeof b.low) && !memcmp(b.high, high, sizeof b.high));
    } else {
        assert(b.vertices.length == route->vertices + 2 * route->hold_count);
        assert(b.edges.length == route->edges + route->hold_count);
        assert(b.nodes.length == route->node_count);
        assert(!memcmp(b.nodes.items, route->tree, route->node_count * sizeof *nodes));
        int *visited = calloc(b.edges.length, sizeof *visited);
        assert(visited);
        for (int i = 0; i < route->node_count; ++i) {
            const TreeNode *node = route->tree + i;
            for (int j = node->first; j < node->first + node->count; ++j) {
                assert(j >= 0 && j < b.edges.length);
                ++visited[j];
            }
        }
        for (int i = 0; i < b.edges.length; ++i) assert(visited[i] == 1);
        free(visited);
        assert(!memcmp((Point *)b.vertices.items + route->vertices, route->holds, route->hold_count * sizeof *route->holds));
        assert(((Edge *)b.edges.items)[0].links.items == saved_links);
        if (!route->extend_bounds) assert(!memcmp(b.low, low, sizeof b.low) && !memcmp(b.high, high, sizeof b.high));
        assert(b.low[3] == b.low[2] && b.high[3] == b.high[2]);
        for (int axis = 0; axis < 3; ++axis)
            assert(b.low[axis] <= low[axis] && b.high[axis] >= high[axis]);
        check_stock_lookup(route, low, high);
        for (int end = 0; end < 2; ++end)
            assert(can_find(route, 0, route->anchor_index, route->anchor_points[end], 0));
        int linked_allocations = 0, points_below_half_metre = 0, bars = 0;
        for (int i = 0; i < route->hold_count; ++i) {
            Edge e = ((Edge *)b.edges.items)[route->edges + i];
            assert(e.first == route->vertices + i * 2 && e.tags == route->anchor_tag);
            assert(!memcmp(&e.normal, route->normals + i, sizeof e.normal));
            check_grip_links(route, i, &e);
            linked_allocations += e.links.length != 0;
            const Point a = route->holds[i][0], c = route->holds[i][1];
            const float dx = c.x - a.x, dy = c.y - a.y, dz = c.z - a.z;
            const float length_squared = dx*dx + dy*dy + dz*dz;
            assert(isfinite(length_squared) && length_squared > 0);
            if (!e.links.length && length_squared < .25f) ++points_below_half_metre;
            if (length_squared >= .25f) ++bars;
            float n2 = e.normal.x*e.normal.x + e.normal.y*e.normal.y + e.normal.z*e.normal.z;
            assert(fabsf(n2 - 1) < 0.005f);
            for (int j = 0; j < 2; ++j) {
                Point p = ((Point *)b.vertices.items)[e.first + j];
                assert(can_find(route, 0, route->edges + i, p, 0));
                assert(b.low[0] <= p.x && p.x <= b.high[0] && b.low[1] <= p.y && p.y <= b.high[1]);
                assert(b.low[2] <= p.z && p.z <= b.high[2]);
            }
        }
        assert(live_arrays == 4 + linked_allocations && attempts == 3 + linked_allocations);
        if (route->extend_bounds) {
            assert(linked_allocations && points_below_half_metre && bars);
            assert(b.low[0] < low[0] || b.low[1] < low[1] || b.low[2] < low[2] ||
                   b.high[0] > high[0] || b.high[1] > high[1] || b.high[2] > high[2]);
        }
        assert(!add_route(&b, route) && calls == attempts);
    }
    fixture_destroy(node_type, &b.nodes);
    fixture_destroy(edge_type, &b.edges);
    fixture_destroy(vertex_type, &b.vertices);
    assert(!live_arrays && stock_link_releases == 1);
    stock_links = NULL;
    free(saved_edges);
    free(saved_points);
    return attempts;
}

static void check_scene_range(void)
{
    const BYTE id[16] = {0x79,0x95,0x39,0x69,0x58,0xdc,0x49,0xbf,0x8b,0xfd,0xe1,0x5f,0xba,0xf1,0x8d,0x79};
    Group g = {.length = 84610, .capacity = 84610};
    g.objects = calloc(g.length, sizeof *g.objects);
    BYTE *scene = calloc(1, 0x2e0);
    assert(g.objects && scene);
    const uintptr_t type = (uintptr_t)GetModuleHandleW(NULL) + 0x18c6cf8;
    memcpy(scene, &type, sizeof type);
    memcpy(scene + 8, id, sizeof id);
    memcpy(scene + 0x168, id, sizeof id);
    float *encounter = (float *)(scene + 0x2bc), *activation = (float *)(scene + 0x2c0);
    *encounter = 20; *activation = 30;
    g.objects[49817] = scene;
    status_count = 0;
    --g.length;
    prepare_group(&g);
    ++g.length;
    scene[0] ^= 1;
    prepare_group(&g);
    scene[0] ^= 1;
    scene[8] ^= 1;
    prepare_group(&g);
    scene[8] ^= 1;
    scene[0x168] ^= 1;
    prepare_group(&g);
    scene[0x168] ^= 1;
    assert(*encounter == 20 && *activation == 30);
    *activation = 31;
    prepare_group(&g);
    assert(*encounter == 20 && *activation == 31);
    *activation = 30;
    prepare_group(&g);
    assert(*encounter == 110 && *activation == 125);
    const int applied_messages = status_count;
    prepare_group(&g);
    assert(*encounter == 110 && *activation == 125 && status_count == applied_messages);
    free(scene);
    free(g.objects);
}

static void check_warning_delta(void)
{
    const BYTE stock[] = {12, 13, 14, 15};
    BYTE output[4] = {0};
    BYTE commands[] = {2,0,0,128, 1,0,0,0, 2,0,0,0, 22,23};
    WarningProgram p = {.old_size = 4, .new_size = 4, .delta = commands, .delta_size = sizeof commands};
    assert(expand_pixel(&p, stock, output) && !memcmp(output, (BYTE[]){13,14,22,23}, 4));
    commands[4] = 3;
    assert(!expand_pixel(&p, stock, output));
    commands[4] = 1;
    --p.delta_size;
    assert(!expand_pixel(&p, stock, output));
    ++p.delta_size;
    p.new_size = 3;
    assert(!expand_pixel(&p, stock, output));
}

typedef struct {
    const void *const *ops;
    BYTE padding[16];
    BYTE *reader;
} TestShaderStream;

static const WarningProgram *expected_program;
static const BYTE *expected_source;
static BOOL expect_revised, reject_replacement;
static int shader_loads;

static BOOLEAN test_skip(void *stream, int n)
{
    ((ShaderMemoryStream *)stream)->cursor += n;
    return TRUE;
}

static BOOLEAN test_chunk_read(void *stream, void *dst, size_t n)
{
    BYTE *reader = ((TestShaderStream *)stream)->reader;
    assert(n == expected_program->packet_size);
    memcpy(dst, expected_source, n);
    *(uintptr_t *)(reader + 0x38) = (uintptr_t)expected_source + n;
    return TRUE;
}

static void *test_shader_loader(void *context, void *stream, const BYTE *key, DWORD size,
                                uintptr_t arg5, uintptr_t arg6, const BYTE *uuid)
{
    const WarningProgram *p = expected_program;
    ShaderMemoryStream *source = stream;
    assert(context == p && arg5 == 7 && arg6 == 8 && uuid == p->uuid);
    assert(source->ops == memory_stream_ops && source->mode == 2);
    const BYTE *body = source->cursor;
    assert((size_t)(source->end - body) == size);
    if (expect_revised) {
        DWORD off = p->pixel_offset;
        BYTE digest[32], stage[20];
        assert(size == p->packet_size - p->old_size + p->new_size);
        assert(shader_digest(L"SHA256", body, size, digest, 32) && !memcmp(digest, key, 16));
        assert(memcmp(key, p->stock_key, 16));
        assert(shader_digest(L"SHA1", body + off, p->new_size, stage, 20));
        assert(!memcmp(body + off - 24, stage, 20) && packet_word(body + off - 4) == p->new_size);
        assert(!memcmp(body, expected_source, off - 24));
        assert(shader_crc32(body + off, p->new_size) == p->new_crc);
        assert(!memcmp(body + off + p->new_size, expected_source + off + p->old_size,
                       p->packet_size - off - p->old_size));
    } else {
        assert(size == p->packet_size && !memcmp(body, expected_source, size));
        assert(!memcmp(key, p->stock_key, 16));
    }
    source->cursor += size;
    ++shader_loads;
    if (reject_replacement) {
        assert(expect_revised);
        reject_replacement = expect_revised = FALSE;
        return NULL;
    }
    return context;
}

/* Optional local stock ShaderResource packets, including the 20-byte disk prefix.
   The normal fixture requires no game installation. */
static void check_warning_packet(const WarningProgram *p, const char *path)
{
    FILE *file = fopen(path, "rb");
    BYTE *data = malloc(p->packet_size);
    BYTE header[20];
    assert(file && data && fread(header, 1, sizeof header, file) == sizeof header);
    assert(packet_word(header) == p->packet_size && !memcmp(header + 4, p->stock_key, 16));
    assert(fread(data, 1, p->packet_size, file) == p->packet_size && fgetc(file) == EOF);
    fclose(file);
    const void *fixed_ops[5] = {NULL, NULL, NULL, NULL, test_skip};
    const void *chunk_ops[5] = {NULL, NULL, NULL, test_chunk_read, NULL};
    memory_stream_ops = fixed_ops;
    message_stream_ops = chunk_ops;
    load_shader = test_shader_loader;
    expected_source = data;
    expected_program = p;
    shader_loads = 0;
    for (int changed = 0; changed < 2; ++changed) {
        expect_revised = !changed;
        ShaderMemoryStream fixed = {.ops = fixed_ops, .mode = 2, .begin = data,
                                    .cursor = data, .end = data + p->packet_size};
        assert(read_warning_shader((void *)p, &fixed, p->stock_key, p->packet_size, 7, 8, p->uuid) == p);
        assert(fixed.cursor == fixed.end);
        uintptr_t storage[10] = {0};
        BYTE *reader = (BYTE *)storage;
        *(uintptr_t *)(reader + 0x28) = p->packet_size - 64;
        *(uintptr_t *)(reader + 0x38) = (uintptr_t)data;
        *(uintptr_t *)(reader + 0x40) = (uintptr_t)data + 64;
        TestShaderStream chunked = {.ops = chunk_ops, .reader = reader};
        assert(read_warning_shader((void *)p, &chunked, p->stock_key, p->packet_size, 7, 8, p->uuid) == p);
        assert(*(uintptr_t *)(reader + 0x38) == (uintptr_t)data + p->packet_size);
        data[0] ^= 1;
    }
    for (int fragmented = 0; fragmented < 2; ++fragmented) {
        expect_revised = reject_replacement = TRUE;
        uintptr_t storage[10] = {0};
        BYTE *reader = (BYTE *)storage;
        *(uintptr_t *)(reader + 0x28) = p->packet_size - 1;
        *(uintptr_t *)(reader + 0x38) = (uintptr_t)data;
        *(uintptr_t *)(reader + 0x40) = (uintptr_t)data + 1;
        TestShaderStream chunked = {.ops = chunk_ops, .reader = reader};
        ShaderMemoryStream fixed = {.ops = fixed_ops, .mode = 2, .begin = data,
                                    .cursor = data, .end = data + p->packet_size};
        assert(read_warning_shader((void *)p, fragmented ? (void *)&chunked : (void *)&fixed,
                                   p->stock_key, p->packet_size, 7, 8, p->uuid) == p);
        assert(!reject_replacement && !expect_revised);
    }
    assert(shader_loads == 8);
    free(data);
}

int main(int argc, char **argv)
{
    vertex_type = "Vertex";
    edge_type = "Edge";
    node_type = "TreeNode";
    link_type = "Link";
    resource_vtable = "AnnotationResource";
    resize_array = fixture_resize;
    destroy_array = fixture_destroy;
    for (size_t i = 0; i < ARRAYSIZE(routes); ++i) {
        const int allocations = check_route(routes[i], 0);
        for (int failure = 1; failure <= allocations; ++failure)
            check_route(routes[i], failure);
    }
    check_scene_range();
    check_warning_delta();
    assert(argc == 1 || argc == 3);
    if (argc == 3) {
        check_warning_packet(&warning_programs[0], argv[1]);
        check_warning_packet(&warning_programs[1], argv[2]);
    }
    return 0;
}
