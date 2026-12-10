#define MOD_LOG_NAME L"CliffRoutePrototype.log"
#include "../GameBuild.h"
#include <MinHook.h>
#include <stdint.h>
#include <stddef.h>

typedef struct { float x, y, z; } Point;
typedef struct { int length, capacity; void *items; } Array;
typedef struct {
    Point normal;
    uint16_t first;
    uint8_t tags, flags;
    Array links;
} Edge;
typedef struct {
    uint16_t first;
    uint8_t count, axis;
    float split;
    uint16_t left, right;
} TreeNode;
typedef struct {
    Array vertices, edges, nodes, tags;
    BYTE all_tags[16];
    float low[4], high[4];
} Bundle;
_Static_assert(sizeof(Point) == 12 && sizeof(Edge) == 32 && sizeof(TreeNode) == 12, "HFW primitive layout");
_Static_assert(offsetof(Bundle, low) == 80 && sizeof(Bundle) == 112, "HFW annotation bounds");

typedef struct { uint16_t start, end; } GripLinks; /* One-based new grip indices, zero for an open end. */
typedef struct {
    int group_size, instance_index, resource_index;
    BYTE instance_id[16], resource_id[16];
    int vertices, edges, anchor_index;
    BYTE anchor_tag, anchor_flags;
    Point anchor_points[2], anchor_normal;
    const TreeNode *stock_tree, *tree;
    int stock_node_count, node_count;
    const Point (*holds)[2], *normals;
    const GripLinks *links;
    int hold_count;
    BOOL extend_bounds;
    const char *added, *skipped;
} Route;

/* Local-space coordinates and stock fingerprints from Steam world data. */
#include "Route.h"
#include "WarningFilter.h"

typedef struct { int length, capacity; BYTE **objects; } Group;
#include "CoastScene.h"
static const void *vertex_type, *edge_type, *node_type, *link_type, *resource_vtable;
static BYTE (*resize_array)(const void *, Array *, int, BYTE);
static void (*destroy_array)(const void *, Array *);
static void (*finish_loading_group)(void *, BYTE *);
static SRWLOCK route_lock = SRWLOCK_INIT;

static BOOL allocated(const Array *a, int length)
{
    return a->length == length && a->capacity >= length && a->items;
}

/* Only called for a fresh, matching world resource. Prepare new buffers with
   the game's own typed Array operations. Existing edge links retain their
   indices and transfer their ownership when the finished buffers are swapped. */
static BOOL add_route(Bundle *b, const Route *route)
{
    if (!allocated(&b->vertices, route->vertices) || !allocated(&b->edges, route->edges) ||
        !allocated(&b->nodes, route->stock_node_count) || !allocated(&b->tags, 1) ||
        memcmp(b->nodes.items, route->stock_tree, route->stock_node_count * sizeof(TreeNode))) return FALSE;
    const Point *points = b->vertices.items;
    Edge *original = b->edges.items;
    const Edge template = original[route->anchor_index];
    if (template.first + 1 >= route->vertices || template.tags != route->anchor_tag ||
        template.tags >= b->tags.length || template.flags != route->anchor_flags ||
        memcmp(points + template.first, route->anchor_points, sizeof route->anchor_points) ||
        memcmp(&template.normal, &route->anchor_normal, sizeof(Point))) return FALSE;
    float low[4], high[4];
    memcpy(low, b->low, sizeof low);
    memcpy(high, b->high, sizeof high);
    for (int i = 0; i < route->hold_count; ++i) {
        for (int j = 0; j < 2; ++j) {
            Point p = route->holds[i][j];
            const float xyz[3] = {p.x, p.y, p.z};
            for (int k = 0; k < 3; ++k) {
                if (!route->extend_bounds && !(low[k] <= xyz[k] && xyz[k] <= high[k])) return FALSE;
                if (xyz[k] < low[k]) low[k] = xyz[k];
                if (xyz[k] > high[k]) high[k] = xyz[k];
            }
        }
    }

    const int rows = route->hold_count;
    Array vertices = {0}, edges = {0}, nodes = {0};
    if (!resize_array(vertex_type, &vertices, route->vertices + rows * 2, 1) ||
        !allocated(&vertices, route->vertices + rows * 2)) {
        destroy_array(vertex_type, &vertices);
        return FALSE;
    }
    if (!resize_array(edge_type, &edges, route->edges + rows, 1) ||
        !allocated(&edges, route->edges + rows) ||
        !resize_array(node_type, &nodes, route->node_count, 1) ||
        !allocated(&nodes, route->node_count)) {
        /* Fresh primitive storage can be uninitialized POD. No nested links
           have been installed in it, so discard the buffer as zero elements. */
        edges.length = 0;
        destroy_array(node_type, &nodes);
        destroy_array(edge_type, &edges);
        destroy_array(vertex_type, &vertices);
        return FALSE;
    }
    memcpy(vertices.items, points, route->vertices * sizeof(Point));
    memcpy((Point *)vertices.items + route->vertices, route->holds, rows * sizeof *route->holds);
    /* Old edges keep their links until every new edge is fully allocated. */
    memset(edges.items, 0, edges.length * sizeof(Edge));
    for (int i = 0; i < rows; ++i) {
        Edge *e = (Edge *)edges.items + route->edges + i;
        *e = (Edge){.normal = route->normals[i], .first = (uint16_t)(route->vertices + i * 2),
                    .tags = template.tags, .flags = 1};
        if (route->links) {
            GripLinks link = route->links[i];
            const int count = !!link.start + !!link.end;
            if (!count) continue;
            if (!resize_array(link_type, &e->links, count, 1) || !allocated(&e->links, count)) {
                destroy_array(node_type, &nodes);
                destroy_array(edge_type, &edges);
                destroy_array(vertex_type, &vertices);
                return FALSE;
            }
            uint16_t *out = e->links.items;
            if (link.start) {
                *out++ = (uint16_t)(route->edges + link.start - 1);
                e->flags |= 4;
            }
            if (link.end) {
                *out = (uint16_t)(route->edges + link.end - 1);
                e->flags |= 8;
            }
        }
    }
    memcpy(edges.items, original, route->edges * sizeof(Edge));
    memcpy(nodes.items, route->tree, route->node_count * sizeof(TreeNode));
    Array old_vertices = b->vertices, old_edges = b->edges, old_nodes = b->nodes;
    for (int i = 0; i < route->edges; ++i) original[i].links = (Array){0};
    b->vertices = vertices;
    b->edges = edges;
    b->nodes = nodes;
    if (route->extend_bounds) {
        low[3] = low[2];
        high[3] = high[2];
        memcpy(b->low, low, sizeof low);
        memcpy(b->high, high, sizeof high);
    }
    destroy_array(node_type, &old_nodes);
    destroy_array(edge_type, &old_edges);
    destroy_array(vertex_type, &old_vertices);
    return TRUE;
}

static void prepare_group(const Group *g)
{
    if (!g || !g->objects || g->capacity < g->length) return;
    prepare_coast_scene(g);
    for (size_t index = 0; index < ARRAYSIZE(routes); ++index) {
        const Route *route = routes[index];
        if (g->length != route->group_size) continue;
        BYTE *resource = g->objects[route->resource_index];
        BYTE *instance = g->objects[route->instance_index];
        if (resource && instance && *(const void **)resource == resource_vtable &&
            !memcmp(resource + 8, route->resource_id, 16) && !memcmp(instance + 8, route->instance_id, 16) &&
            *(BYTE **)(instance + 0xa0) == resource) {
            AcquireSRWLockExclusive(&route_lock);
            Bundle *b = (Bundle *)(resource + 0x20);
            if (b->edges.length != route->edges + route->hold_count) {
                BOOL applied = add_route(b, route);
                write_mod_status(applied ? route->added : route->skipped, TRUE);
            }
            ReleaseSRWLockExclusive(&route_lock);
        }
    }
}

/* In Steam 1.5.80.0 this task owns the deserialized object array. The stock
   function next runs the pre-init observers, sends MsgInit, and publishes
   the objects. Existing streaming observers keep their own slots. */
static void on_load(void *manager, BYTE *task)
{
    BYTE *data = *(BYTE **)(task + 8);
    if (data) prepare_group((const Group *)(data + 0x28));
    finish_loading_group(manager, task);
}

static void start(void)
{
    BYTE *game = supported_image();
    if (!game) return;
    const void *const *ops = (const void *const *)(game + 0x1ca9900);
    vertex_type = game + 0x1d0d7c0;
    edge_type = game + 0x1e4e4a8;
    node_type = game + 0x1e4d550;
    link_type = game + 0x1d10f80;
    resource_vtable = game + 0x188de20;
    resize_array = (void *)ops[4];
    destroy_array = (void *)ops[3];
    if (ops[4] != game + 0xe6980 || ops[3] != game + 0xe6830 ||
        ((const void *const *)node_type)[2] != ops || ((const void *const *)link_type)[2] != ops ||
        memcmp(game + 0x69e350, "\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18", 10) ||
        memcmp(game + 0x69e432, "\x48\x8b\x0f\x48\x83\xc1\x28", 7) ||
        memcmp(game + 0x69e43e, "\xe8\x5d\x28\xc3\xff", 5) ||
        MH_Initialize() != MH_OK) {
        report("Skipped: Steam world loader or Array operations did not match.\r\n");
        return;
    }
    if (MH_CreateHook(game + 0x69e350, on_load, (void **)&finish_loading_group) != MH_OK ||
        MH_EnableHook(game + 0x69e350) != MH_OK) {
        MH_Uninitialize();
        report("Skipped: could not observe world loading.\r\n");
        return;
    }
    report("Ready. Waiting for the climbing scenes to stream in.\r\n");
    if (!start_warning_filter(game))
        write_mod_status("Could not observe the coastal red warning shader loader.\r\n", TRUE);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
