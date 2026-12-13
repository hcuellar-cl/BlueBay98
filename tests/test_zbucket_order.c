#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

typedef struct {
    const ZBucketPrimitive *primitive;
    const SpriteEntity3D *sprite;
} Draw;

typedef struct {
    Draw draws[3];
    size_t count;
} DrawList;

static void record_draw(void *context, const ZBucketPrimitive *primitive,
                        const SpriteEntity3D *sprite)
{
    DrawList *list = context;
    CHECK(list->count < sizeof(list->draws) / sizeof(list->draws[0]));
    list->draws[list->count++] = (Draw){ primitive, sprite };
}

int main(void)
{
    SpriteEntity3D sprite = {0};
    DrawList list = {0};

    zbucket_clear_all();
    zbucket_emit_sprite_billboard(11 * 8, &sprite);
    CHECK(g_zprim_count == 1);
    g_zprims[1] = (ZBucketPrimitive){ .material_flags = 1 };
    g_zprims[2] = (ZBucketPrimitive){ .material_flags = 6 };
    g_zprim_count = 3;

    g_zbuckets[1201][0] = 2;
    g_zbuckets[1201][1] = 1;
    g_zbuckets[1200][0] = 4;
    g_zbuckets[1200][1] = 2;
    g_zbuckets[1200][2] = 1;
    g_zbuckets[10][0] = 2;
    g_zbuckets[10][1] = 2;

    zbucket_consume_scene(record_draw, &list);
    CHECK(list.count == 3);
    CHECK(list.draws[0].primitive == &g_zprims[2] && !list.draws[0].sprite);
    CHECK(list.draws[1].primitive == &g_zprims[1] && !list.draws[1].sprite);
    CHECK(list.draws[2].primitive == &g_zprims[0] && list.draws[2].sprite == &sprite);

    for (int bucket = 11; bucket <= 1200; ++bucket) {
        CHECK(g_zbuckets[bucket][0] == 0);
    }
    CHECK(g_zbuckets[1201][0] == 2);
    CHECK(g_zbuckets[10][0] == 2);

    list.count = 0;
    zbucket_consume_scene(record_draw, &list);
    CHECK(list.count == 0);

    zbucket_emit_sprite_billboard(11 * 8, &sprite);
    CHECK(g_zbuckets[11][0] == 2);
    pal_video_render_zbucket_scene();
    CHECK(g_zbuckets[11][0] == 0);
    CHECK(g_zbuckets[1201][0] == 2 && g_zbuckets[10][0] == 2);
    return EXIT_SUCCESS;
}
