#include "components/render/clip.h"

#include <assert.h>

/* Match the frame clipper with the viewer at the origin looking along +Z. */
static const mw_clip_plane planes[MW_CLIP_PLANES] = {
    {0, 0, 1, -1.01f}, {1, 0, 8, 0}, {-1, 0, 8, 0},
    {0, 1, 8, 0}, {0, -1, 8, 0}
};

static unsigned int outcode(const mw_draw_vertex *vertex)
{
    return mw_clip_outcode(planes, vertex, (1u << MW_CLIP_PLANES) - 1u);
}

static void check_polygon(const mw_draw_vertex *vertices, unsigned int count)
{
    for (unsigned int i = 0; i < count; ++i) {
        for (unsigned int j = 0; j < MW_CLIP_PLANES; ++j) {
            assert(mw_clip_distance(&planes[j], vertices[i].x,
                                    vertices[i].y, vertices[i].z) >= -0.0001f);
        }
    }
}

int main(void)
{
    mw_draw_vertex polygon[MW_CLIP_MAX_VERTICES];
    const mw_draw_vertex a = {0, 0, 0xff000000, 0, 0, 1, 0, -1, 2};
    const mw_draw_vertex b = {1, 0, 0xffffffff, 1, 0, 0, 32, -1, 2};
    const mw_draw_vertex c = {0, 1, 0xff000000, 0, 1, 0, 0, 1, 2};
    assert(outcode(&a) == 0 && outcode(&b) == (1u << 2) && outcode(&c) == 0);
    unsigned int count = mw_clip_triangle(planes, outcode(&b), &a, &b, &c, polygon);
    assert(count == 4);
    check_polygon(polygon, count);
    assert(polygon[0].x == a.x && polygon[0].y == a.y);
    assert(polygon[1].x == 16 && polygon[1].u == 0.5f && polygon[1].v == 0);
    assert(polygon[1].color == 0xff808080);
    assert(polygon[1].nx == 0.5f && polygon[1].nz == 0.5f);
    assert(polygon[2].x == 16 && polygon[2].y == 0);
    assert(polygon[3].x == c.x && polygon[3].y == c.y);

    /* Both triangles agree on the clipped shared edge even when traversed in
     * opposite directions. A seam here would show through during a pan. */
    mw_draw_vertex shared = polygon[2];
    const mw_draw_vertex d = {1, 1, 0xffffffff, 1, 1, 0, 32, 1, 2};
    count = mw_clip_triangle(planes, outcode(&d) | outcode(&b), &c, &b, &d, polygon);
    assert(count == 3);
    assert(polygon[2].x == shared.x && polygon[2].y == shared.y);
    assert(polygon[2].u == shared.u && polygon[2].v == shared.v);
    assert(polygon[2].color == shared.color);
    assert(polygon[2].nx == shared.nx && polygon[2].ny == shared.ny
        && polygon[2].nz == shared.nz);

    const mw_draw_vertex behind = {1, 1, 0, 0, 0, 0, -20, 20, -1};
    count = mw_clip_triangle(planes, outcode(&behind), &a, &c, &behind, polygon);
    assert(count >= 3);
    check_polygon(polygon, count);
    assert(mw_clip_triangle(planes, outcode(&behind), &behind, &behind,
                            &behind, polygon) == 0);

    const mw_draw_vertex on = {0, 0, 0, 0, 0, 0, 16, -1, 2};
    count = mw_clip_triangle(planes, outcode(&b), &on, &b, &c, polygon);
    assert(count == 3 && polygon[0].x == on.x && polygon[0].y == on.y);
    return 0;
}
