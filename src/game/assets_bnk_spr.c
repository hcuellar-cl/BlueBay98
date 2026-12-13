#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint16_t rgb888_to_rgb555(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)((((uint16_t)(r >> 3)) << 10)
                    | (((uint16_t)(g >> 3)) << 5)
                    | ((uint16_t)(b >> 3)));
}

static uint16_t rgb888_to_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)((((uint16_t)(r >> 3)) << 11)
                    | (((uint16_t)(g >> 2)) << 5)
                    | ((uint16_t)(b >> 3)));
}

static int bnk_probe_format_b(const uint8_t *raw, size_t size)
{
    uint16_t count, i;
    size_t pos = 2;

    if (size < 12) {
        return 0;
    }
    count = rd_u16_le(raw);
    if (count == 0) {
        return 0;
    }
    for (i = 0; i < count; ++i) {
        uint16_t tag, w, h;
        size_t pix_bytes;
        if (pos + 10 > size) {
            return 0;
        }
        tag = rd_u16_le(raw + pos + 0);
        w   = rd_u16_le(raw + pos + 2);
        h   = rd_u16_le(raw + pos + 4);
        if (w == 0 || h == 0) {
            return 0;
        }
        if ((uint32_t)tag != (uint32_t)w * (uint32_t)h + 10U) {
            return 0;
        }
        pix_bytes = (size_t)w * (size_t)h * 3U;
        if (pos + 10 + pix_bytes > size) {
            return 0;
        }
        pos += 10 + pix_bytes;
    }
    return (pos == size) ? 1 : 0;
}

/* VA: 0x0042db45 (Format A Banque Sprite) + VA: 0x00469fc1 (Format B *16m.bnk) */
int asset_load_bnk(const char *path, BnkArchive *out_bnk)
{
    uint8_t *raw;
    size_t size = 0;
    size_t pos;
    uint16_t i;

    if (!path || !out_bnk) {
        return -1;
    }
    memset(out_bnk, 0, sizeof(*out_bnk));

    raw = pal_fs_read_all(path, &size);
    if (!raw) {
        return -1;
    }

    if (bnk_probe_format_b(raw, size)) {
        uint16_t count = rd_u16_le(raw);
        out_bnk->format       = 2;
        out_bnk->chroma_key   = 0x001F;
        out_bnk->sprite_count = count;
        out_bnk->sprites      = (BnkSprite *)calloc(count, sizeof(BnkSprite));
        if (!out_bnk->sprites) {
            free(raw);
            return -1;
        }
        pos = 2;
        for (i = 0; i < count; ++i) {
            uint16_t w  = rd_u16_le(raw + pos + 2);
            uint16_t h  = rd_u16_le(raw + pos + 4);
            uint16_t hx = rd_u16_le(raw + pos + 6);
            uint16_t hy = rd_u16_le(raw + pos + 8);
            size_t npix = (size_t)w * (size_t)h;
            size_t p;
            uint16_t *dst = (uint16_t *)malloc(npix * sizeof(uint16_t));
            if (!dst) {
                asset_free_bnk(out_bnk);
                free(raw);
                return -1;
            }
            pos += 10;
            for (p = 0; p < npix; ++p) {
                dst[p] = rgb888_to_rgb555(raw[pos + p * 3 + 0],
                                          raw[pos + p * 3 + 1],
                                          raw[pos + p * 3 + 2]);
            }
            pos += npix * 3U;
            out_bnk->sprites[i].width         = w;
            out_bnk->sprites[i].height        = h;
            out_bnk->sprites[i].hotspot_x     = hx;
            out_bnk->sprites[i].hotspot_y     = hy;
            out_bnk->sprites[i].chroma_key    = 0x001F;
            out_bnk->sprites[i].pixels_rgb555 = dst;
        }
        free(raw);
        return 0;
    }

    /* Format A: Banque Sprite (298-byte header + sprite_count records) */
    if (size < sizeof(BnkHeader)) {
        free(raw);
        return -1;
    }
    {
        BnkHeader hdr;
        memcpy(&hdr, raw, sizeof(BnkHeader));
        if (hdr.sprite_count == 0) {
            free(raw);
            return -1;
        }
        out_bnk->format = 1;
        memcpy(out_bnk->bank_name, hdr.bank_name, sizeof(out_bnk->bank_name) - 1);
        out_bnk->bank_name[sizeof(out_bnk->bank_name) - 1] = '\0';
        out_bnk->chroma_key   = hdr.chroma_key;
        out_bnk->sprite_count = hdr.sprite_count;
        out_bnk->sprites      = (BnkSprite *)calloc(hdr.sprite_count, sizeof(BnkSprite));
        if (!out_bnk->sprites) {
            free(raw);
            return -1;
        }
        pos = sizeof(BnkHeader);
        for (i = 0; i < hdr.sprite_count; ++i) {
            BnkSpriteHeader sh;
            size_t npix;
            uint16_t *dst;
            if (pos + sizeof(BnkSpriteHeader) > size) {
                asset_free_bnk(out_bnk);
                free(raw);
                return -1;
            }
            memcpy(&sh, raw + pos, sizeof(BnkSpriteHeader));
            pos += sizeof(BnkSpriteHeader);
            if (sh.width == 0 || sh.height == 0 ||
                (uint32_t)sh.record_words != (uint32_t)sh.width * (uint32_t)sh.height + 10U) {
                asset_free_bnk(out_bnk);
                free(raw);
                return -1;
            }
            npix = (size_t)sh.width * (size_t)sh.height;
            if (pos + npix * 2U > size) {
                asset_free_bnk(out_bnk);
                free(raw);
                return -1;
            }
            dst = (uint16_t *)malloc(npix * sizeof(uint16_t));
            if (!dst) {
                asset_free_bnk(out_bnk);
                free(raw);
                return -1;
            }
            memcpy(dst, raw + pos, npix * 2U);
            pos += npix * 2U;
            out_bnk->sprites[i].width         = sh.width;
            out_bnk->sprites[i].height        = sh.height;
            out_bnk->sprites[i].hotspot_x     = sh.src_x1;
            out_bnk->sprites[i].hotspot_y     = sh.src_y1;
            out_bnk->sprites[i].chroma_key    = sh.chroma_key;
            out_bnk->sprites[i].pixels_rgb555 = dst;
        }
        if (pos != size) {
            asset_free_bnk(out_bnk);
            free(raw);
            return -1;
        }
    }

    free(raw);
    return 0;
}

void asset_free_bnk(BnkArchive *bnk)
{
    uint16_t i;
    if (!bnk) {
        return;
    }
    if (bnk->sprites) {
        for (i = 0; i < bnk->sprite_count; ++i) {
            free(bnk->sprites[i].pixels_rgb555);
        }
        free(bnk->sprites);
    }
    memset(bnk, 0, sizeof(*bnk));
}

/* Format B legacy DOS .SPR (sprites/BALLE.SPR, sprites/OMBRE.SPR) */
static int spr_try_load_format_b(const uint8_t *raw, size_t size, SprArchive *out_spr)
{
    static const uint8_t tag[5] = {0x00, 0x01, 0x08, 0x00, 0x08};
    uint16_t off_tbl_pos;
    uint16_t first_rel;
    uint16_t count, i;
    size_t pos;

    if (size < 9 || memcmp(raw + 2, tag, 5) != 0) {
        return 0;
    }
    off_tbl_pos = rd_u16_le(raw);
    if (off_tbl_pos < 9 || (size_t)off_tbl_pos + 2U > size) {
        return 0;
    }

    /* Parse sparse 6-bit VGA palette runs until 0xFF 0xFF */
    pos = 7;
    out_spr->has_palette = 1;
    while (pos + 2 <= (size_t)off_tbl_pos) {
        uint8_t start_idx = raw[pos++];
        uint8_t run_cnt   = raw[pos++];
        if (start_idx == 0xFF && run_cnt == 0xFF) {
            break;
        }
        if (pos + (size_t)run_cnt * 3U > (size_t)off_tbl_pos ||
            (uint32_t)start_idx + (uint32_t)run_cnt > 256U) {
            return 0;
        }
        memcpy(out_spr->palette_rgb6 + (size_t)start_idx * 3U, raw + pos, (size_t)run_cnt * 3U);
        pos += (size_t)run_cnt * 3U;
    }

    first_rel = rd_u16_le(raw + off_tbl_pos);
    if (first_rel == 0 || (first_rel & 1U) != 0) {
        return 0;
    }
    count = (uint16_t)(first_rel / 2U);
    if ((size_t)off_tbl_pos + (size_t)count * 2U > size) {
        return 0;
    }

    out_spr->format       = 2;
    out_spr->sprite_count = count;
    out_spr->frames       = (SprFrame *)calloc(count, sizeof(SprFrame));
    if (!out_spr->frames) {
        return 0;
    }

    for (i = 0; i < count; ++i) {
        uint16_t rel = rd_u16_le(raw + off_tbl_pos + (size_t)i * 2U);
        size_t s_pos = (size_t)off_tbl_pos + (size_t)rel;
        uint16_t w;
        uint8_t h;
        size_t npix;
        uint8_t *pix;
        if (s_pos + 4U > size) {
            asset_free_spr(out_spr);
            return 0;
        }
        w = rd_u16_le(raw + s_pos);
        h = raw[s_pos + 2];
        npix = (size_t)w * (size_t)h;
        if (w == 0 || h == 0 || s_pos + 4U + npix > size) {
            asset_free_spr(out_spr);
            return 0;
        }
        pix = (uint8_t *)malloc(npix);
        if (!pix) {
            asset_free_spr(out_spr);
            return 0;
        }
        memcpy(pix, raw + s_pos + 4U, npix);
        out_spr->frames[i].width  = w;
        out_spr->frames[i].height = (uint16_t)h;
        out_spr->frames[i].pixels = pix;
        if (i + 1 == count && s_pos + 4U + npix != size) {
            asset_free_spr(out_spr);
            return 0;
        }
    }
    return 1;
}

/* VA: 0x00469def (spr_load_8bit_bank — Format A + Format B auto-detect) */
int asset_load_spr(const char *path, SprArchive *out_spr)
{
    uint8_t *raw;
    size_t size = 0;
    uint16_t count, i;
    size_t pos;

    if (!path || !out_spr) {
        return -1;
    }
    memset(out_spr, 0, sizeof(*out_spr));

    raw = pal_fs_read_all(path, &size);
    if (!raw) {
        return -1;
    }

    if (spr_try_load_format_b(raw, size, out_spr)) {
        free(raw);
        return 0;
    }
    memset(out_spr, 0, sizeof(*out_spr));

    if (size < 2) {
        free(raw);
        return -1;
    }
    count = rd_u16_le(raw);
    if (count == 0) {
        free(raw);
        return -1;
    }
    out_spr->format       = 1;
    out_spr->sprite_count = count;
    out_spr->frames       = (SprFrame *)calloc(count, sizeof(SprFrame));
    if (!out_spr->frames) {
        free(raw);
        return -1;
    }

    pos = 2;
    for (i = 0; i < count; ++i) {
        uint16_t rec_sz, w, h, hx, hy;
        size_t npix;
        uint8_t *pix;
        if (pos + 10 > size) {
            asset_free_spr(out_spr);
            free(raw);
            return -1;
        }
        rec_sz = rd_u16_le(raw + pos + 0);
        w      = rd_u16_le(raw + pos + 2);
        h      = rd_u16_le(raw + pos + 4);
        hx     = rd_u16_le(raw + pos + 6);
        hy     = rd_u16_le(raw + pos + 8);
        pos += 10;
        npix = (size_t)w * (size_t)h;
        if (w == 0 || h == 0 || (uint32_t)rec_sz != (uint32_t)npix + 6U || pos + npix > size) {
            asset_free_spr(out_spr);
            free(raw);
            return -1;
        }
        pix = (uint8_t *)malloc(npix);
        if (!pix) {
            asset_free_spr(out_spr);
            free(raw);
            return -1;
        }
        memcpy(pix, raw + pos, npix);
        pos += npix;
        out_spr->frames[i].width     = w;
        out_spr->frames[i].height    = h;
        out_spr->frames[i].hotspot_x = hx;
        out_spr->frames[i].hotspot_y = hy;
        out_spr->frames[i].pixels    = pix;
    }

    if (pos != size) {
        asset_free_spr(out_spr);
        free(raw);
        return -1;
    }
    free(raw);
    return 0;
}

void asset_free_spr(SprArchive *spr)
{
    uint16_t i;
    if (!spr) {
        return;
    }
    if (spr->frames) {
        for (i = 0; i < spr->sprite_count; ++i) {
            free(spr->frames[i].pixels);
        }
        free(spr->frames);
    }
    memset(spr, 0, sizeof(*spr));
}

/* VA: 0x00469def — Runtime linked-list loader for 8-bit match .SPR banks */
SpriteBankNode *asset_load_spr_bank_node(const char *path)
{
    SprArchive arc;
    SpriteBankNode *bank;
    SpriteFrameNode *prev = NULL;
    uint16_t i;

    if (asset_load_spr(path, &arc) != 0) {
        return NULL;
    }
    bank = (SpriteBankNode *)calloc(1, sizeof(SpriteBankNode));
    if (!bank) {
        asset_free_spr(&arc);
        return NULL;
    }
    strncpy(bank->name, path, sizeof(bank->name) - 1);
    bank->sprite_count = arc.sprite_count;

    for (i = 0; i < arc.sprite_count; ++i) {
        SpriteFrameNode *fn = (SpriteFrameNode *)calloc(1, sizeof(SpriteFrameNode));
        if (!fn) {
            asset_free_spr(&arc);
            asset_free_sprite_bank_list(bank);
            return NULL;
        }
        fn->width     = arc.frames[i].width;
        fn->height    = arc.frames[i].height;
        fn->hotspot_x = arc.frames[i].hotspot_x;
        fn->hotspot_y = arc.frames[i].hotspot_y;
        fn->is_16bit  = 0;
        fn->pixels    = arc.frames[i].pixels;
        arc.frames[i].pixels = NULL;
        fn->prev = prev;
        if (prev) {
            prev->next = fn;
        } else {
            bank->first_sprite = fn;
        }
        prev = fn;
    }
    asset_free_spr(&arc);
    return bank;
}

/* VA: 0x00469fc1 — Runtime linked-list loader for 24-bit *16m.bnk -> RGB555/RGB565 */
SpriteBankNode *asset_load_bnk16m_bank_node(const char *path)
{
    uint8_t *raw;
    size_t size = 0;
    uint16_t count, i;
    size_t pos;
    SpriteBankNode *bank;
    SpriteFrameNode *prev = NULL;

    raw = pal_fs_read_all(path, &size);
    if (!raw || !bnk_probe_format_b(raw, size)) {
        free(raw);
        return NULL;
    }
    count = rd_u16_le(raw);
    bank = (SpriteBankNode *)calloc(1, sizeof(SpriteBankNode));
    if (!bank) {
        free(raw);
        return NULL;
    }
    strncpy(bank->name, path, sizeof(bank->name) - 1);
    bank->sprite_count = count;

    pos = 2;
    for (i = 0; i < count; ++i) {
        SpriteFrameNode *fn = (SpriteFrameNode *)calloc(1, sizeof(SpriteFrameNode));
        uint16_t w  = rd_u16_le(raw + pos + 2);
        uint16_t h  = rd_u16_le(raw + pos + 4);
        uint16_t hx = rd_u16_le(raw + pos + 6);
        uint16_t hy = rd_u16_le(raw + pos + 8);
        size_t npix = (size_t)w * (size_t)h;
        size_t p;
        uint16_t *dst;
        if (!fn) {
            free(raw);
            asset_free_sprite_bank_list(bank);
            return NULL;
        }
        dst = (uint16_t *)malloc(npix * sizeof(uint16_t));
        if (!dst) {
            free(fn);
            free(raw);
            asset_free_sprite_bank_list(bank);
            return NULL;
        }
        pos += 10;
        for (p = 0; p < npix; ++p) {
            uint8_t r = raw[pos + p * 3 + 0];
            uint8_t g = raw[pos + p * 3 + 1];
            uint8_t b = raw[pos + p * 3 + 2];
            dst[p] = (g_display_pixel_fmt == 0x22B) ? rgb888_to_rgb555(r, g, b)
                                                    : rgb888_to_rgb565(r, g, b);
        }
        pos += npix * 3U;
        fn->width     = w;
        fn->height    = h;
        fn->hotspot_x = hx;
        fn->hotspot_y = hy;
        fn->is_16bit  = 1;
        fn->pixels    = dst;
        fn->prev      = prev;
        if (prev) {
            prev->next = fn;
        } else {
            bank->first_sprite = fn;
        }
        prev = fn;
    }
    free(raw);
    return bank;
}

void asset_free_sprite_bank_list(SpriteBankNode *head)
{
    while (head) {
        SpriteBankNode *next_b = head->next;
        SpriteFrameNode *f = head->first_sprite;
        while (f) {
            SpriteFrameNode *next_f = f->next;
            free(f->pixels);
            free(f);
            f = next_f;
        }
        free(head);
        head = next_b;
    }
}

static void bank_append(SpriteBankNode **head, SpriteBankNode **tail, SpriteBankNode *node)
{
    if (!node) {
        return;
    }
    node->prev = *tail;
    node->next = NULL;
    if (*tail) {
        (*tail)->next = node;
    } else {
        *head = node;
    }
    *tail = node;
}

/* VA: 0x0046a448 (asset_load_match_sprites_bnk) */
int asset_load_match_sprites_bnk(void)
{
    SpriteBankNode *tail = NULL;
    SpriteBankNode *n;

    if (g_sprite_bank_head) {
        asset_free_sprite_bank_list(g_sprite_bank_head);
        g_sprite_bank_head   = NULL;
        g_sprite_bank_ball   = NULL;
        g_sprite_bank_shadow = NULL;
        g_sprite_bank_viseur = NULL;
    }

    n = asset_load_spr_bank_node("sprites/rayonT.spr");
    bank_append(&g_sprite_bank_head, &tail, n);
    n = asset_load_spr_bank_node("sprites/rayon.spr");
    bank_append(&g_sprite_bank_head, &tail, n);
    n = asset_load_spr_bank_node("sprites/atomes.spr");
    bank_append(&g_sprite_bank_head, &tail, n);
    n = asset_load_spr_bank_node("sprites/grenade.spr");
    bank_append(&g_sprite_bank_head, &tail, n);
    n = asset_load_spr_bank_node("sprites/explog.spr");
    bank_append(&g_sprite_bank_head, &tail, n);

    g_sprite_bank_ball = asset_load_bnk16m_bank_node("sprites/balle16m.bnk");
    bank_append(&g_sprite_bank_head, &tail, g_sprite_bank_ball);

    g_sprite_bank_shadow = asset_load_bnk16m_bank_node("sprites/ombre16m.bnk");
    bank_append(&g_sprite_bank_head, &tail, g_sprite_bank_shadow);

    g_sprite_bank_viseur = asset_load_bnk16m_bank_node("sprites/viseur16m.bnk");
    bank_append(&g_sprite_bank_head, &tail, g_sprite_bank_viseur);

    n = asset_load_spr_bank_node("sprites/balleT.spr");
    bank_append(&g_sprite_bank_head, &tail, n);

    return (g_sprite_bank_ball && g_sprite_bank_shadow && g_sprite_bank_viseur) ? 0 : -1;
}
