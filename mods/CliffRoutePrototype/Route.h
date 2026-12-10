/* Steam 1.5.80.0, east of Relic Ruins: The Daunt. Group 86014, an enabled
   AnnotationInstance at (3456, 320, 0.000038147) with identity rotation.
   Resource 11 has one owner. Grip tag set 0 contains the player's climbable
   tag a9d602a7-aa16-3641-955e-d7e8bb332a3c and a Focus annotation tag. */
static const TreeNode daunt_stock_tree[] = {
    {0,0,2,496.1995f,1,2}, {0,9,0,0,UINT16_MAX,UINT16_MAX}, {9,8,0,0,UINT16_MAX,UINT16_MAX}
};
static const TreeNode daunt_tree[] = {
    {17,4,2,496.1995f,1,2}, {0,9,0,0,UINT16_MAX,UINT16_MAX}, {9,8,0,0,UINT16_MAX,UINT16_MAX}
};
/* Four 80 cm edges on a line between the centers of stock edges 3 and 11.
   Each step rises 49 cm. Edge tangents are horizontal and perpendicular to
   the interpolated outward normal. The new geometry fits inside stock bounds. */
static const Point daunt_holds[][2] = {
    {{7.3666185f,2.2065706f,495.41868f},{7.7620923f,2.9019845f,495.41868f}},
    {{7.4988129f,2.1924046f,495.90853f},{7.8860504f,2.8924382f,495.90853f}},
    {{7.6315892f,2.1779893f,496.39838f},{8.0094265f,2.8831411f,496.39838f}},
    {{7.7650766f,2.1632868f,496.88823f},{8.1320916f,2.8741313f,496.88823f}}
};
static const Point daunt_normals[] = {
    {-0.7874125f,0.4477924f,0.4236313f},{-0.7531082f,0.4165967f,0.5091907f},
    {-0.7112388f,0.3810989f,0.5906801f},{-0.6629997f,0.3423123f,0.6657730f}
};
static const Route daunt = {
    .group_size = 47, .instance_index = 41, .resource_index = 11,
    .instance_id = {0xe4,0x8f,0x39,0x4c,0x60,0x46,0x45,0x06,0xb5,0xa2,0x5a,0x0a,0x66,0x3f,0xf3,0xab},
    .resource_id = {0x2c,0xa7,0xbb,0x2d,0xa9,0xf0,0x4f,0xe0,0xbc,0x92,0xb0,0x48,0x22,0x31,0x9b,0xae},
    .vertices = 27, .edges = 17, .anchor_index = 3, .anchor_tag = 0, .anchor_flags = 21,
    .anchor_points = {{7.27124f,2.3131125f,494.9035f},{7.6013184f,2.819155f,494.95416f}},
    .anchor_normal = {-0.81361556f,0.47405645f,0.33660093f},
    .stock_tree = daunt_stock_tree, .stock_node_count = ARRAYSIZE(daunt_stock_tree),
    .tree = daunt_tree, .node_count = ARRAYSIZE(daunt_tree),
    .holds = daunt_holds, .normals = daunt_normals, .hold_count = ARRAYSIZE(daunt_holds),
    .added = "Added the test handholds to the cliff.\r\n", .skipped = "Skipped the Daunt cliff: stock geometry did not match.\r\n"
};
_Static_assert(ARRAYSIZE(daunt_holds) == ARRAYSIZE(daunt_normals), "one normal per grip");

/* Group 87687 is a stock coastal climbing scene with no vegetation objects.
   Its resource 1 has one placed owner at (-1072, -2528, -0.000301361). */
#include "CoastalGeometry.h"
static const TreeNode coast_stock_tree[] = {
    {0,0,2,287.43927f,1,2}, {0,15,0,0,UINT16_MAX,UINT16_MAX}, {15,13,0,0,UINT16_MAX,UINT16_MAX}
};
static const Route coast = {
    .group_size = 8, .instance_index = 2, .resource_index = 1,
    .instance_id = {43,227,204,175,108,34,66,78,183,162,105,131,126,31,84,141},
    .resource_id = {11,255,171,155,27,104,65,90,136,139,200,74,246,201,34,245},
    .vertices = 50, .edges = 28, .anchor_index = 0, .anchor_tag = 0, .anchor_flags = 21,
    .anchor_points = {{13.871338f,5.4775047f,286.30103f},{14.130127f,5.861782f,286.29517f}},
    .anchor_normal = {-0.6152847f,0.6832578f,0.39317125f},
    .stock_tree = coast_stock_tree, .stock_node_count = ARRAYSIZE(coast_stock_tree),
    .tree = coast_tree, .node_count = ARRAYSIZE(coast_tree),
    .holds = coast_holds, .normals = coast_normals, .links = coast_links, .hold_count = ARRAYSIZE(coast_holds),
    .extend_bounds = TRUE,
    .added = "Added the coastal rock shelves and point handholds (0.2.2).\r\n",
    .skipped = "Skipped the coastal cliff: stock geometry did not match.\r\n"
};
_Static_assert(ARRAYSIZE(coast_holds) == ARRAYSIZE(coast_normals) && ARRAYSIZE(coast_holds) == ARRAYSIZE(coast_links),
               "each coastal grip has one normal and link record");
_Static_assert(50 + 2 * ARRAYSIZE(coast_holds) <= UINT16_MAX && ARRAYSIZE(coast_tree) < UINT16_MAX,
               "coastal data fits native vertex and tree indices");
static const Route *const routes[] = {&daunt, &coast};
