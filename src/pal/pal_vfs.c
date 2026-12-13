#include "rg_pal.h"

#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

struct PalFile {
    FILE *fp;
};

static char g_vfs_root[1024] = {0};
static char g_vfs_cwd[512]   = {0};

static int vfs_is_abs(const char *p)
{
    return (p != NULL && p[0] == '/');
}

/* Normalize backslashes to '/', collapse duplicate slashes, resolve '.' and '..' */
static int vfs_normalize_rel(const char *cwd, const char *path, char *out, size_t out_cap)
{
    char combined[1536];
    char *parts[64];
    int nparts = 0;
    size_t i, len;
    char *tok_start;

    if (!path || !out || out_cap == 0) {
        return -1;
    }

    if (cwd && cwd[0] != '\0' && path[0] != '\\' && path[0] != '/' &&
        !(isalpha((unsigned char)path[0]) && path[1] == ':')) {
        snprintf(combined, sizeof(combined), "%s/%s", cwd, path);
    } else {
        snprintf(combined, sizeof(combined), "%s", path);
    }

    len = strlen(combined);
    for (i = 0; i < len; ++i) {
        if (combined[i] == '\\') {
            combined[i] = '/';
        }
    }

    /* Strip leading drive letter if present (e.g. "c:/...") */
    tok_start = combined;
    if (isalpha((unsigned char)tok_start[0]) && tok_start[1] == ':') {
        tok_start += 2;
    }

    while (*tok_start) {
        char *slash;
        while (*tok_start == '/') {
            tok_start++;
        }
        if (*tok_start == '\0') {
            break;
        }
        slash = strchr(tok_start, '/');
        if (slash) {
            *slash = '\0';
        }
        if (strcmp(tok_start, ".") == 0) {
            /* skip */
        } else if (strcmp(tok_start, "..") == 0) {
            if (nparts > 0) {
                nparts--;
            }
        } else if (nparts < 64) {
            parts[nparts++] = tok_start;
        }
        if (!slash) {
            break;
        }
        tok_start = slash + 1;
    }

    out[0] = '\0';
    for (i = 0; i < (size_t)nparts; ++i) {
        size_t cur_len = strlen(out);
        size_t seg_len = strlen(parts[i]);
        if (cur_len + seg_len + 2 > out_cap) {
            return -1;
        }
        if (cur_len > 0) {
            out[cur_len++] = '/';
            out[cur_len] = '\0';
        }
        memcpy(out + cur_len, parts[i], seg_len + 1);
    }
    return 0;
}

static int vfs_find_entry_ci(const char *dir_path, const char *target_seg,
                             char *matched_name, size_t matched_cap)
{
    DIR *dp;
    struct dirent *de;

    dp = opendir(dir_path);
    if (!dp) {
        return -1;
    }
    while ((de = readdir(dp)) != NULL) {
        if (strcasecmp(de->d_name, target_seg) == 0) {
            size_t n = strlen(de->d_name);
            if (n + 1 > matched_cap) {
                closedir(dp);
                return -1;
            }
            memcpy(matched_name, de->d_name, n + 1);
            closedir(dp);
            return 0;
        }
    }
    closedir(dp);
    return -1;
}

int pal_vfs_init(const char *data_root)
{
    struct stat st;
    size_t len;

    if (!data_root || data_root[0] == '\0') {
        return -1;
    }
    if (stat(data_root, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return -1;
    }
    len = strlen(data_root);
    if (len + 1 > sizeof(g_vfs_root)) {
        return -1;
    }
    memcpy(g_vfs_root, data_root, len + 1);
    while (len > 1 && g_vfs_root[len - 1] == '/') {
        g_vfs_root[--len] = '\0';
    }
    g_vfs_cwd[0] = '\0';
    return 0;
}

void pal_vfs_shutdown(void)
{
    g_vfs_root[0] = '\0';
    g_vfs_cwd[0]  = '\0';
}

const char *pal_vfs_get_root(void)
{
    return g_vfs_root;
}

int pal_vfs_set_cwd(const char *rel_dir)
{
    char norm[512];
    if (!rel_dir || rel_dir[0] == '\0' || strcmp(rel_dir, "/") == 0 || strcmp(rel_dir, "\\") == 0) {
        g_vfs_cwd[0] = '\0';
        return 0;
    }
    if (vfs_normalize_rel(NULL, rel_dir, norm, sizeof(norm)) != 0) {
        return -1;
    }
    snprintf(g_vfs_cwd, sizeof(g_vfs_cwd), "%s", norm);
    return 0;
}

const char *pal_vfs_get_cwd(void)
{
    return g_vfs_cwd;
}

static int vfs_resolve_at(const char *root, const char *cwd, const char *game_path,
                          char *out_path, size_t out_cap)
{
    char norm[1024];
    char cur[1536];
    char *seg;

    if (!game_path || !out_path || out_cap == 0) {
        return -1;
    }

    if (vfs_is_abs(game_path)) {
        if (strlen(game_path) + 1 > out_cap) {
            return -1;
        }
        snprintf(out_path, out_cap, "%s", game_path);
        return 0;
    }

    if (!root || root[0] == '\0' || strlen(root) >= sizeof(cur)) {
        return -1;
    }

    if (vfs_normalize_rel(cwd, game_path, norm, sizeof(norm)) != 0) {
        return -1;
    }

    snprintf(cur, sizeof(cur), "%s", root);
    seg = norm;
    while (*seg != '\0') {
        char *slash = strchr(seg, '/');
        char matched[256];
        size_t cur_len;
        size_t m_len;

        if (slash) {
            *slash = '\0';
        }

        if (vfs_find_entry_ci(cur, seg, matched, sizeof(matched)) != 0) {
            /* Fall back to literal segment name (e.g. for newly created files) */
            snprintf(matched, sizeof(matched), "%s", seg);
        }

        cur_len = strlen(cur);
        m_len   = strlen(matched);
        if (cur_len + 1 + m_len + 1 > sizeof(cur)) {
            return -1;
        }
        cur[cur_len++] = '/';
        memcpy(cur + cur_len, matched, m_len + 1);

        if (!slash) {
            break;
        }
        seg = slash + 1;
    }

    if (strlen(cur) + 1 > out_cap) {
        return -1;
    }
    snprintf(out_path, out_cap, "%s", cur);
    return 0;
}

int pal_vfs_resolve(const char *game_path, char *out_path, size_t out_cap)
{
    return vfs_resolve_at(g_vfs_root, g_vfs_cwd, game_path, out_path, out_cap);
}

int pal_vfs_resolve_at(const char *root, const char *path, char *out, size_t cap)
{
    return vfs_resolve_at(root, NULL, path, out, cap);
}

int pal_vfs_exists(const char *game_path)
{
    char resolved[1536];
    struct stat st;
    if (pal_vfs_resolve(game_path, resolved, sizeof(resolved)) != 0) {
        return 0;
    }
    return (stat(resolved, &st) == 0 && S_ISREG(st.st_mode)) ? 1 : 0;
}

static PalFile *vfs_open_read_resolved(const char *resolved)
{
    FILE *fp;
    PalFile *pf;

    fp = fopen(resolved, "rb");
    if (!fp) {
        return NULL;
    }
    pf = (PalFile *)malloc(sizeof(PalFile));
    if (!pf) {
        fclose(fp);
        return NULL;
    }
    pf->fp = fp;
    return pf;
}

PalFile *pal_fs_open_read(const char *game_path)
{
    char resolved[1536];
    if (pal_vfs_resolve(game_path, resolved, sizeof(resolved)) != 0) {
        return NULL;
    }
    return vfs_open_read_resolved(resolved);
}

PalFile *pal_fs_open_write(const char *game_path)
{
    char resolved[1536];
    FILE *fp;
    PalFile *pf;

    if (pal_vfs_resolve(game_path, resolved, sizeof(resolved)) != 0) {
        return NULL;
    }
    fp = fopen(resolved, "wb");
    if (!fp) {
        return NULL;
    }
    pf = (PalFile *)malloc(sizeof(PalFile));
    if (!pf) {
        fclose(fp);
        return NULL;
    }
    pf->fp = fp;
    return pf;
}

static int vfs_write_all_atomic(const char *resolved, const void *data, size_t size)
{
    char temporary[1536 + sizeof(".tmp.XXXXXX")];
    if (!data) return -1;
    snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", resolved);
    int fd = mkstemp(temporary);
    if (fd < 0) return -1;

    FILE *file = fdopen(fd, "wb");
    int ready = 0;
    if (file) {
        ready = fwrite(data, 1, size, file) == size && fflush(file) == 0 && fsync(fd) == 0;
        if (fclose(file) != 0) ready = 0;
    } else {
        close(fd);
    }
    if (ready && rename(temporary, resolved) == 0) return 0;
    unlink(temporary);
    return -1;
}

int pal_fs_write_all_atomic(const char *game_path, const void *data, size_t size)
{
    char resolved[1536];
    if (pal_vfs_resolve(game_path, resolved, sizeof(resolved)) != 0) return -1;
    return vfs_write_all_atomic(resolved, data, size);
}

int pal_fs_write_all_atomic_at(const char *root, const char *path, const void *data, size_t size)
{
    char resolved[1536];
    if (pal_vfs_resolve_at(root, path, resolved, sizeof(resolved)) != 0) return -1;
    return vfs_write_all_atomic(resolved, data, size);
}

void pal_fs_close(PalFile *f)
{
    if (!f) {
        return;
    }
    if (f->fp) {
        fclose(f->fp);
    }
    free(f);
}

size_t pal_fs_read(void *dst, size_t elem_size, size_t count, PalFile *f)
{
    if (!f || !f->fp || !dst) {
        return 0;
    }
    return fread(dst, elem_size, count, f->fp);
}

size_t pal_fs_write(const void *src, size_t elem_size, size_t count, PalFile *f)
{
    if (!f || !f->fp || !src) {
        return 0;
    }
    return fwrite(src, elem_size, count, f->fp);
}

int pal_fs_seek(PalFile *f, long offset, int whence)
{
    if (!f || !f->fp) {
        return -1;
    }
    return fseek(f->fp, offset, whence);
}

long pal_fs_tell(PalFile *f)
{
    if (!f || !f->fp) {
        return -1L;
    }
    return ftell(f->fp);
}

long pal_fs_size(PalFile *f)
{
    long cur, end;
    if (!f || !f->fp) {
        return -1L;
    }
    cur = ftell(f->fp);
    if (cur < 0) {
        return -1L;
    }
    if (fseek(f->fp, 0L, SEEK_END) != 0) {
        return -1L;
    }
    end = ftell(f->fp);
    (void)fseek(f->fp, cur, SEEK_SET);
    return end;
}

int pal_fs_getc(PalFile *f)
{
    if (!f || !f->fp) {
        return EOF;
    }
    return fgetc(f->fp);
}

int pal_fs_eof(PalFile *f)
{
    if (!f || !f->fp) {
        return 1;
    }
    return feof(f->fp);
}

int pal_fs_printf(PalFile *f, const char *fmt, ...)
{
    va_list ap;
    int r;
    if (!f || !f->fp || !fmt) {
        return -1;
    }
    va_start(ap, fmt);
    r = vfprintf(f->fp, fmt, ap);
    va_end(ap);
    return r;
}

static uint8_t *vfs_read_all(PalFile *f, size_t *out_size)
{
    long sz;
    uint8_t *buf;
    size_t got;

    if (out_size) {
        *out_size = 0;
    }
    if (!f) {
        return NULL;
    }
    sz = pal_fs_size(f);
    if (sz < 0) {
        pal_fs_close(f);
        return NULL;
    }
    buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) {
        pal_fs_close(f);
        return NULL;
    }
    got = (sz > 0) ? pal_fs_read(buf, 1, (size_t)sz, f) : 0;
    pal_fs_close(f);
    if (got != (size_t)sz) {
        free(buf);
        return NULL;
    }
    buf[sz] = 0;
    if (out_size) {
        *out_size = (size_t)sz;
    }
    return buf;
}

uint8_t *pal_fs_read_all(const char *game_path, size_t *out_size)
{
    return vfs_read_all(pal_fs_open_read(game_path), out_size);
}

uint8_t *pal_fs_read_all_at(const char *root, const char *path, size_t *out_size)
{
    char resolved[1536];
    PalFile *file = vfs_resolve_at(root, NULL, path, resolved, sizeof(resolved)) == 0
        ? vfs_open_read_resolved(resolved) : NULL;
    return vfs_read_all(file, out_size);
}
