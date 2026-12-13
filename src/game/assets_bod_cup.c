#include "rg_funcs.h"
#include "rg_pal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* VA: 0x0045c34d (asset_load_player_bod) / VA: 0x0045ba87 (match_load_court_and_sky)
 *     / VA: 0x004454c4 (asset_load_power_bod) */
int asset_load_bod(const char *path, BodAsset *out_bod)
{
    uint8_t *raw;
    size_t size = 0;
    uint16_t ver, num_tex, t;
    size_t hdr_size, payload_size;
    uint32_t flags_and_parts, p;
    size_t part_rel_off;

    if (!path || !out_bod) {
        return -1;
    }
    memset(out_bod, 0, sizeof(*out_bod));

    raw = pal_fs_read_all(path, &size);
    if (!raw) {
        return -1;
    }
    if (size < 8) {
        free(raw);
        return -1;
    }

    ver     = rd_u16_le(raw + 0);
    num_tex = rd_u16_le(raw + 2);
    if (num_tex > 16) {
        free(raw);
        return -1;
    }
    hdr_size = 4U + 14U * (size_t)num_tex;
    if (hdr_size + 4U > size) {
        free(raw);
        return -1;
    }

    out_bod->version_or_flags = ver;
    out_bod->num_textures     = num_tex;
    for (t = 0; t < num_tex; ++t) {
        char slot[15];
        memcpy(slot, raw + 4U + (size_t)t * 14U, 14U);
        slot[14] = '\0';
        snprintf(out_bod->texture_names[t], sizeof(out_bod->texture_names[t]), "%s", slot);
    }

    payload_size = size - hdr_size;
    out_bod->payload = (uint8_t *)malloc(payload_size);
    if (!out_bod->payload) {
        free(raw);
        return -1;
    }
    memcpy(out_bod->payload, raw + hdr_size, payload_size);
    out_bod->payload_size = payload_size;
    free(raw);

    /* Validate payload header & part/vertex/triangle/welded-seam invariants */
    flags_and_parts = rd_u32_le(out_bod->payload);
    out_bod->is_static = ((flags_and_parts & 0x80000000U) != 0U) ? 1U : 0U;
    out_bod->num_parts = out_bod->is_static ? (flags_and_parts & 0x00FFFFFFU)
                                            : (flags_and_parts & 0x000000FFU);
    if (out_bod->num_parts == 0) {
        asset_free_bod(out_bod);
        return -1;
    }

    part_rel_off = 0;
    for (p = 0; p < out_bod->num_parts; ++p) {
        const uint8_t *base;
        BodPartHeader ph;
        uint32_t vi;
        size_t expected_tris_off;
        size_t part_end;

        if (4U + part_rel_off + sizeof(BodPartHeader) > payload_size) {
            asset_free_bod(out_bod);
            return -1;
        }
        base = out_bod->payload + 4U + part_rel_off;
        memcpy(&ph, base, sizeof(BodPartHeader));

        expected_tris_off = sizeof(BodPartHeader) + (size_t)ph.num_vertices * sizeof(BodVertex);
        if ((size_t)ph.triangles_off != expected_tris_off) {
            asset_free_bod(out_bod);
            return -1;
        }
        part_end = 4U + part_rel_off + (size_t)ph.triangles_off
                 + (size_t)ph.num_triangles * sizeof(BodTriangle);
        if (part_end > payload_size) {
            asset_free_bod(out_bod);
            return -1;
        }

        if (ph.parent_part_off >= 0 &&
            (size_t)ph.parent_part_off + sizeof(BodPartHeader) > part_rel_off) {
            asset_free_bod(out_bod);
            return -1;
        }
        for (uint32_t face = 0; face < ph.num_triangles; ++face) {
            const uint8_t *triangle = base + ph.triangles_off + (size_t)face * sizeof(BodTriangle);
            for (unsigned corner = 0; corner < 3; ++corner) {
                uint32_t off = rd_u32_le(triangle + 4 * corner);
                /* On disk each offset targets the vertex's camera-space scratch area. */
                if (off < 0x40 || (off - 0x40) % sizeof(BodVertex) != 0 ||
                    (off - 0x40) / sizeof(BodVertex) >= ph.num_vertices) {
                    asset_free_bod(out_bod);
                    return -1;
                }
            }
        }

        /* Verify welded seam vertices (x == 9999) point within earlier payload */
        for (vi = 0; vi < ph.num_vertices; ++vi) {
            BodVertex v;
            memcpy(&v, base + sizeof(BodPartHeader) + (size_t)vi * sizeof(BodVertex), sizeof(BodVertex));
            if (v.x == RG_BOD_WELD_SENTINEL) {
                if (v.y < 0 || 4U + (size_t)v.y + sizeof(BodVertex) > 4U + part_rel_off) {
                    asset_free_bod(out_bod);
                    return -1;
                }
                out_bod->welded_vertices++;
            }
        }

        out_bod->total_vertices  += ph.num_vertices;
        out_bod->total_triangles += ph.num_triangles;

        if (p + 1 < out_bod->num_parts) {
            if (ph.next_part_off != part_end - 4) {
                asset_free_bod(out_bod);
                return -1;
            }
            part_rel_off = (size_t)ph.next_part_off;
        } else {
            if (part_end != payload_size) {
                asset_free_bod(out_bod);
                return -1;
            }
        }
    }

    return 0;
}

/* VA: 0x0044d5ce (asset_load_cup_stadium — identical binary container to static 1-part .BOD) */
int asset_load_cup(const char *path, BodAsset *out_cup)
{
    if (asset_load_bod(path, out_cup) != 0) {
        return -1;
    }
    if (!out_cup->is_static || out_cup->num_parts != 1) {
        asset_free_bod(out_cup);
        return -1;
    }
    return 0;
}

void asset_free_bod(BodAsset *bod)
{
    if (!bod) {
        return;
    }
    free(bod->payload);
    memset(bod, 0, sizeof(*bod));
}
