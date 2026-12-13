#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdlib.h>
#include <string.h>

uint8_t g_base_a60_bufs[3][40000];
double  g_target_sim_fps = 30.0;

static int16_t rd_i16_le(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void wr_i16_le(uint8_t *p, int16_t v)
{
    uint16_t u = (uint16_t)v;
    p[0] = (uint8_t)(u & 0xFFU);
    p[1] = (uint8_t)((u >> 8) & 0xFFU);
}

static void wr_u16_le(uint8_t *p, uint16_t u)
{
    p[0] = (uint8_t)(u & 0xFFU);
    p[1] = (uint8_t)((u >> 8) & 0xFFU);
}

/* VA: 0x004626e8 / VA: 0x004627c4 (asset_a60_verify_integrity) */
int asset_a60_verify_integrity(const uint8_t *buf, size_t buf_size)
{
    int16_t n_frames;
    int16_t tracks_off;
    int16_t expected_tracks_off;
    uint16_t expected_track_len;
    size_t expected_min_size;
    int bone;

    if (!buf || buf_size < sizeof(A60Header) + 2U) {
        return 0;
    }
    n_frames   = rd_i16_le(buf + 0);
    tracks_off = rd_i16_le(buf + 2);
    if (n_frames <= 0) {
        return 0;
    }

    expected_tracks_off = (int16_t)(n_frames * 12 + 22);
    if (tracks_off != expected_tracks_off) {
        return 0;
    }

    expected_track_len = (uint16_t)(n_frames * 6 + 2);
    expected_min_size = 24U + (size_t)n_frames * 12U
                      + (size_t)RG_A60_BONE_COUNT * (size_t)expected_track_len;
    if (buf_size < expected_min_size) {
        return 0;
    }

    for (bone = 0; bone < RG_A60_BONE_COUNT; ++bone) {
        size_t track_off = (size_t)tracks_off + 2U + (size_t)bone * (size_t)expected_track_len;
        uint16_t th;
        uint16_t order;
        if (track_off + 2U > buf_size) {
            return 0;
        }
        th    = rd_u16_le(buf + track_off);
        order = (uint16_t)(th >> 14);
        if ((th & 0x3FFFU) != expected_track_len) {
            return 0;
        }
        if (order < 1 || order > 3) {
            return 0;
        }
    }
    return 1;
}

/* VA: 0x00446ee1 (asset_load_a60_file — raw disk loader + validation) */
int asset_load_a60_raw(const char *path, A60Anim *out_anim)
{
    uint8_t *raw;
    size_t size = 0;
    A60Header hdr;
    size_t exact_size;

    if (!path || !out_anim) {
        return -1;
    }
    memset(out_anim, 0, sizeof(*out_anim));

    raw = pal_fs_read_all(path, &size);
    if (!raw) {
        return -1;
    }
    if (!asset_a60_verify_integrity(raw, size)) {
        free(raw);
        return -1;
    }
    memcpy(&hdr, raw, sizeof(A60Header));
    exact_size = 64U + 126U * (size_t)hdr.num_frames;
    if (size != exact_size) {
        free(raw);
        return -1;
    }

    out_anim->raw_buf       = raw;
    out_anim->raw_size      = size;
    out_anim->num_frames    = hdr.num_frames;
    out_anim->tracks_offset = hdr.tracks_offset;
    out_anim->keyframe_a    = hdr.keyframe_a;
    out_anim->keyframe_b    = hdr.keyframe_b;
    out_anim->keyframe_c    = hdr.keyframe_c;
    out_anim->root_y_ref    = hdr.root_y_ref;
    out_anim->source_fps    = rd_u16_le(raw + size - 2U);
    return 0;
}

void asset_free_a60(A60Anim *anim)
{
    if (!anim) {
        return;
    }
    free(anim->raw_buf);
    memset(anim, 0, sizeof(*anim));
}

/* VA: 0x004620d3 (asset_a60_resample_fps — exact keyframe-preserving resampler) */
int asset_a60_resample_fps(const A60Anim *src, double target_fps, A60Anim *out_dst)
{
    double step;
    double accum;
    int16_t n_src, f, n_dst;
    uint8_t *dst_buf;
    size_t dst_size;
    int bone;
    int16_t new_ka, new_kb, new_kc;
    size_t dst_w, src_w;

    if (!src || !src->raw_buf || !out_dst || target_fps <= 0.0) {
        return -1;
    }
    memset(out_dst, 0, sizeof(*out_dst));

    n_src = src->num_frames;
    step  = (src->source_fps > 0) ? ((double)src->source_fps / target_fps) : 1.0;
    if (step <= 0.0) {
        step = 1.0;
    }

    /* Pass 1: count kept frames using exact rg_round_half_up(accum) + preserved keyframes */
    accum  = 0.0;
    n_dst  = 0;
    new_ka = 0;
    new_kb = 0;
    new_kc = 0;
    for (f = 0; f < n_src; ++f) {
        int16_t target_f = (int16_t)rg_round_half_up(accum);
        if (target_f == f || f == src->keyframe_c || f == src->keyframe_a || f == src->keyframe_b) {
            if (target_f == f) {
                accum += step;
            }
            if (f == src->keyframe_a) new_ka = n_dst;
            if (f == src->keyframe_b) new_kb = n_dst;
            if (f == src->keyframe_c) new_kc = n_dst;
            n_dst++;
        }
    }
    if (n_dst <= 0) {
        return -1;
    }

    dst_size = 64U + 126U * (size_t)n_dst;
    dst_buf  = (uint8_t *)calloc(1, dst_size);
    if (!dst_buf) {
        return -1;
    }

    /* Copy header & update counts/offsets/keyframes */
    memcpy(dst_buf, src->raw_buf, sizeof(A60Header));
    wr_i16_le(dst_buf + 0, n_dst);
    wr_i16_le(dst_buf + 2, (int16_t)(n_dst * 12 + 22));
    wr_i16_le(dst_buf + 4, new_ka);
    wr_i16_le(dst_buf + 6, new_kb);
    wr_i16_le(dst_buf + 8, new_kc);

    /* Resample root motion frames (12 bytes each starting at 0x18) */
    accum = 0.0;
    dst_w = 0x18;
    src_w = 0x18;
    for (f = 0; f < n_src; ++f) {
        int16_t target_f = (int16_t)rg_round_half_up(accum);
        if (target_f == f || f == src->keyframe_c || f == src->keyframe_a || f == src->keyframe_b) {
            memcpy(dst_buf + dst_w, src->raw_buf + src_w, 12U);
            dst_w += 12U;
            if (target_f == f) {
                accum += step;
            }
        }
        src_w += 12U;
    }

    /* Resample all 19 bone rotation tracks */
    for (bone = 0; bone < RG_A60_BONE_COUNT; ++bone) {
        uint16_t src_th = rd_u16_le(src->raw_buf + src_w);
        uint16_t dst_th = (uint16_t)((src_th & 0xC000U) | (uint16_t)(n_dst * 6 + 2));
        wr_u16_le(dst_buf + dst_w, dst_th);
        dst_w += 2U;
        src_w += 2U;

        accum = 0.0;
        for (f = 0; f < n_src; ++f) {
            int16_t target_f = (int16_t)rg_round_half_up(accum);
            if (target_f == f || f == src->keyframe_c || f == src->keyframe_a || f == src->keyframe_b) {
                memcpy(dst_buf + dst_w, src->raw_buf + src_w, 6U);
                dst_w += 6U;
                if (target_f == f) {
                    accum += step;
                }
            }
            src_w += 6U;
        }
    }

    /* Trailer target FPS */
    wr_u16_le(dst_buf + dst_size - 2U, (uint16_t)target_fps);

    out_dst->raw_buf       = dst_buf;
    out_dst->raw_size      = dst_size;
    out_dst->num_frames    = n_dst;
    out_dst->tracks_offset = (int16_t)(n_dst * 12 + 22);
    out_dst->keyframe_a    = new_ka;
    out_dst->keyframe_b    = new_kb;
    out_dst->keyframe_c    = new_kc;
    out_dst->root_y_ref    = src->root_y_ref;
    out_dst->source_fps    = (uint16_t)target_fps;
    return 0;
}

/* VA: 0x00446ee1 (root delta & player height adjustment tail) */
void asset_a60_apply_root_deltas_and_height(A60Anim *anim, int convert_deltas, int16_t height_offset)
{
    int16_t prev_x, prev_z, f;
    uint8_t *base;

    if (!anim || !anim->raw_buf || anim->num_frames <= 0) {
        return;
    }
    base = anim->raw_buf + 0x18;
    wr_i16_le(base + 2, (int16_t)(rd_i16_le(base + 2) + height_offset));
    prev_x = rd_i16_le(base + 0);
    prev_z = rd_i16_le(base + 4);

    for (f = 1; f < anim->num_frames; ++f) {
        uint8_t *rf = base + (size_t)f * 12U;
        if (convert_deltas) {
            int16_t cur_x = rd_i16_le(rf + 0);
            int16_t cur_z = rd_i16_le(rf + 4);
            wr_i16_le(rf + 0, (int16_t)(cur_x - prev_x));
            wr_i16_le(rf + 4, (int16_t)(cur_z - prev_z));
            prev_x = cur_x;
            prev_z = cur_z;
        }
        wr_i16_le(rf + 2, (int16_t)(rd_i16_le(rf + 2) + height_offset));
    }
    anim->root_y_ref = (int16_t)(anim->root_y_ref + height_offset);
}

/* VA: 0x004507e5 (asset_load_a60_base — loads 3 menu preview animations into g_base_a60_bufs) */
int asset_load_a60_base(void)
{
    static const char *const base_names[3] = {
        "mvts/tapesem.a60",
        "mvts/sautille.a60",
        "mvts/attend.a60"
    };
    int i;

    for (i = 0; i < 3; ++i) {
        A60Anim anim;
        if (asset_load_a60_raw(base_names[i], &anim) != 0) {
            return -1;
        }
        if (anim.raw_size > sizeof(g_base_a60_bufs[i])) {
            asset_free_a60(&anim);
            return -1;
        }
        memcpy(g_base_a60_bufs[i], anim.raw_buf, anim.raw_size);
        asset_free_a60(&anim);
    }
    return 0;
}

/* Legacy .PSA validator (mvts/ATTEND.PSA: 20 + N * (16 + 4 * B)) */
int asset_load_psa(const char *path, uint16_t *out_frames, uint16_t *out_bones)
{
    uint8_t *raw;
    size_t size = 0;
    uint16_t n_frames, n_bones, declared_sz;
    size_t expected;

    raw = pal_fs_read_all(path, &size);
    if (!raw) {
        return -1;
    }
    if (size < 20) {
        free(raw);
        return -1;
    }
    n_frames    = rd_u16_le(raw + 0);
    n_bones     = rd_u16_le(raw + 2);
    declared_sz = rd_u16_le(raw + 18);
    expected    = 20U + (size_t)n_frames * (16U + 4U * (size_t)n_bones);
    free(raw);
    if (size != expected || (size_t)declared_sz != size) {
        return -1;
    }
    if (out_frames) *out_frames = n_frames;
    if (out_bones)  *out_bones  = n_bones;
    return 0;
}
