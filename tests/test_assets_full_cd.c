#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "test_data_paths.h"

#define ASSERT_TRUE(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            return 1;                                                              \
        }                                                                          \
    } while (0)



typedef struct CorpusStats {
    int pcx_ok, bnk_ok, spr_ok, bod_ok, cup_ok;
    int a60_ok, ang_ok, psa_ok, dat_ok, wav_ok, snd_ok;
    int mnu_ok, modejeu_ok, nbims_ok, cdda_ok;
    int failures;
} CorpusStats;

static int ends_with_ci(const char *s, const char *suffix)
{
    size_t ls = strlen(s), lf = strlen(suffix);
    if (lf > ls) return 0;
    return strcasecmp(s + ls - lf, suffix) == 0;
}

static int validate_dat_file(const char *rel_path)
{
    const char *base = strrchr(rel_path, '/');
    base = base ? base + 1 : rel_path;

    if (strcasecmp(base, "CONTROLS.DAT") == 0) {
        return controls_load_dat(rel_path);
    }
    if (strcasecmp(base, "DIVERS.DAT") == 0) {
        return asset_load_divers_dat(rel_path, &g_divers_cfg);
    }
    if (strcasecmp(base, "LEVELSIA.DAT") == 0) {
        return asset_load_levelsia_dat(rel_path, &g_levels_ia_cfg);
    }
    if (strcasecmp(base, "INTERF.DAT") == 0) {
        return asset_load_interf_dat(rel_path, &g_interf_cfg);
    }
    if (strcasecmp(base, "Textes.dat") == 0) {
        return asset_load_textes_dat(rel_path, &g_textes_table);
    }
    if (strcasecmp(base, "AIDE.DAT") == 0) {
        int pages = 0, cred = 0;
        return (asset_load_aide_dat(rel_path, &pages, &cred) == 0 && pages >= 1) ? 0 : -1;
    }
    if (strcasecmp(base, "FIRSTIME.DAT") == 0) {
        int flag = -1;
        return asset_load_firstime_dat(rel_path, &flag);
    }
    if (strcasecmp(base, "TABVAL1.DAT") == 0) {
        int r = 0, c = 0;
        return (asset_load_tabval_dat(rel_path, &r, &c) == 0 && r == 8 && c == 8) ? 0 : -1;
    }
    if (strcasecmp(base, "cptsv.dat") == 0) {
        int a = 0, b = 0;
        return asset_load_cptsv_dat(rel_path, &a, &b);
    }
    if (strcasecmp(base, "CAMS.DAT") == 0 ||
        strcasecmp(base, "CAMSRAL.DAT") == 0 ||
        strcasecmp(base, "camsdemo.dat") == 0) {
        CamDatRecord *head = NULL;
        int n = asset_load_cams_dat_list(rel_path, &head);
        asset_free_cams_dat_list(head);
        return (n > 0) ? 0 : -1;
    }
    if (strcasecmp(base, "CAMSRAL2.DAT") == 0) {
        /* Legacy unused 12-token camera file: verify readable via VFS */
        size_t sz = 0;
        uint8_t *raw = pal_fs_read_all(rel_path, &sz);
        int ok = (raw != NULL && sz > 0 && strstr((const char *)raw, "FIN_CAMERAS") != NULL);
        free(raw);
        return ok ? 0 : -1;
    }
    if (strcasecmp(base, "PERSOS.DAT") == 0) {
        char files[80][32];
        int unlock = 0;
        int n = asset_load_persos_index_dat(rel_path, files, 80, &unlock);
        return (n > 0) ? 0 : -1;
    }
    if (strcasecmp(base, "TOURNOIS.DAT") == 0) {
        char files[32][32];
        int unlock = 0;
        int n = asset_load_tournois_index_dat(rel_path, files, 32, &unlock);
        return (n > 0) ? 0 : -1;
    }
    if (strncasecmp(rel_path, "persos/", 7) == 0) {
        PersoSummary ps;
        return asset_load_perso_single_dat(rel_path, &ps);
    }
    if (strncasecmp(rel_path, "terrains/", 9) == 0) {
        TerrainSummary ts;
        return asset_load_terrain_single_dat(rel_path, &ts);
    }
    if (strncasecmp(rel_path, "mvts/", 5) == 0) {
        MvtPredefSummary ms;
        return (asset_load_mvts_predefs(rel_path, &ms) == 0 && ms.num_steps > 0) ? 0 : -1;
    }

    fprintf(stderr, "Unclassified .dat file: %s\n", rel_path);
    return -1;
}

static void walk_dir(const char *abs_dir, const char *rel_prefix, CorpusStats *st)
{
    DIR *dp = opendir(abs_dir);
    struct dirent *de;

    if (!dp) {
        st->failures++;
        return;
    }
    while ((de = readdir(dp)) != NULL) {
        char abs_child[1536];
        char rel_child[1024];
        struct stat sbuf;

        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
            continue;
        }
        snprintf(abs_child, sizeof(abs_child), "%s/%s", abs_dir, de->d_name);
        if (rel_prefix[0] != '\0') {
            snprintf(rel_child, sizeof(rel_child), "%s/%s", rel_prefix, de->d_name);
        } else {
            snprintf(rel_child, sizeof(rel_child), "%s", de->d_name);
        }

        if (stat(abs_child, &sbuf) != 0) {
            continue;
        }
        if (S_ISDIR(sbuf.st_mode)) {
            walk_dir(abs_child, rel_child, st);
            continue;
        }

        if (ends_with_ci(rel_child, ".pcx")) {
            PcxImage img;
            if (asset_load_pcx(rel_child, &img) == 0) {
                st->pcx_ok++;
                asset_free_pcx(&img);
            } else {
                fprintf(stderr, "FAIL PCX: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".bnk")) {
            BnkArchive bnk;
            if (asset_load_bnk(rel_child, &bnk) == 0) {
                st->bnk_ok++;
                asset_free_bnk(&bnk);
            } else {
                fprintf(stderr, "FAIL BNK: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".spr")) {
            SprArchive spr;
            if (asset_load_spr(rel_child, &spr) == 0) {
                st->spr_ok++;
                asset_free_spr(&spr);
            } else {
                fprintf(stderr, "FAIL SPR: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".bod")) {
            BodAsset bod;
            if (asset_load_bod(rel_child, &bod) == 0) {
                st->bod_ok++;
                asset_free_bod(&bod);
            } else {
                fprintf(stderr, "FAIL BOD: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".cup")) {
            BodAsset cup;
            if (asset_load_cup(rel_child, &cup) == 0) {
                st->cup_ok++;
                asset_free_bod(&cup);
            } else {
                fprintf(stderr, "FAIL CUP: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".a60")) {
            A60Anim anim;
            if (asset_load_a60_raw(rel_child, &anim) == 0) {
                st->a60_ok++;
                asset_free_a60(&anim);
            } else {
                fprintf(stderr, "FAIL A60: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".ang")) {
            A60Anim anim;
            if (asset_load_a60_raw(rel_child, &anim) == 0) {
                st->ang_ok++;
                asset_free_a60(&anim);
            } else {
                fprintf(stderr, "FAIL ANG: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".psa")) {
            uint16_t nf = 0, nb = 0;
            if (asset_load_psa(rel_child, &nf, &nb) == 0 && nf == 159 && nb == 19) {
                st->psa_ok++;
            } else {
                fprintf(stderr, "FAIL PSA: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".dat")) {
            if (validate_dat_file(rel_child) == 0) {
                st->dat_ok++;
            } else {
                fprintf(stderr, "FAIL DAT: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".mnu")) {
            MnuSummary mnu;
            if (asset_load_mnu_summary(rel_child, &mnu) == 0 &&
                mnu.num_banks == 10 && mnu.num_pages >= 32 && mnu.total_gadgets >= 550) {
                st->mnu_ok++;
            } else {
                fprintf(stderr, "FAIL MNU: %s\n", rel_child);
                st->failures++;
            }
        } else if (strcasecmp(rel_child, "MODEJEU.W") == 0) {
            if (asset_load_modejeu_w(rel_child, &g_modejeu_disk) == 0) {
                st->modejeu_ok++;
            } else {
                fprintf(stderr, "FAIL MODEJEU.W: %s\n", rel_child);
                st->failures++;
            }
        } else if (strcasecmp(rel_child, "NBIMS.SV") == 0) {
            if (asset_load_nbims_sv(rel_child) == 0 &&
                (g_nbims_fps[0] == 28 || g_nbims_fps[0] == 30)) {
                st->nbims_ok++;
            } else {
                fprintf(stderr, "FAIL NBIMS.SV: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".wav")) {
            SFX sfx;
            if (audio_load_wav_sample(rel_child, &sfx) == 0) {
                st->wav_ok++;
                audio_free_wav_sample(&sfx);
            } else {
                fprintf(stderr, "FAIL WAV: %s\n", rel_child);
                st->failures++;
            }
        } else if (ends_with_ci(rel_child, ".snd")) {
            int16_t *pcm = NULL;
            size_t n = 0;
            if (audio_load_snd_raw(rel_child, &pcm, &n) == 0 && n > 0) {
                st->snd_ok++;
                free(pcm);
            } else {
                fprintf(stderr, "FAIL SND: %s\n", rel_child);
                st->failures++;
            }
        }
    }
    closedir(dp);
}

int main(void)
{
    const char *cd_dir = rg98_test_cd_dir();
    const char *audio_dir = rg98_test_audio_dir();
    CorpusStats st;
    int t;

    if (!cd_dir || !audio_dir) {
        printf("[SKIP] Set RG98_FULL_CD_DIR and RG98_CD_AUDIO_DIR to run the corpus test\n");
        return RG98_TEST_SKIP;
    }
    memset(&st, 0, sizeof(st));
    ASSERT_TRUE(pal_vfs_init(cd_dir) == 0);
    rg_init_directories();

    /* Case-insensitive & Windows backslash VFS checks */
    ASSERT_TRUE(pal_vfs_exists("PERSOS\\rios1.PCX") == 1);
    ASSERT_TRUE(pal_vfs_exists("persos/RIOS1.pcx") == 1);
    ASSERT_TRUE(pal_vfs_exists("does_not_exist.pcx") == 0);

    /* Base menu .A60 loader (0x004507e5) */
    ASSERT_TRUE(asset_load_a60_base() == 0);

    /* Walk 100% of Full CD installed corpus */
    walk_dir(cd_dir, "", &st);

    /* Validate all 11 Redbook CD-DA tracks (track02.wav..track12.wav) */
    for (t = 2; t <= 12; ++t) {
        char p[1536];
        SFX sfx;
        snprintf(p, sizeof(p), "%s/track%02d.wav", audio_dir, t);
        if (audio_load_wav_sample(p, &sfx) == 0 && sfx.freq == 44100 && sfx.type == 1 && sfx.depth == 16) {
            st.cdda_ok++;
            audio_free_wav_sample(&sfx);
        } else {
            fprintf(stderr, "FAIL CD-DA: %s\n", p);
            st.failures++;
        }
    }

    /* Error path checks on missing / empty inputs */
    {
        PcxImage img;
        BnkArchive bnk;
        BodAsset bod;
        A60Anim a60;
        ASSERT_TRUE(asset_load_pcx("nonexistent.pcx", &img) != 0);
        ASSERT_TRUE(asset_load_bnk("nonexistent.bnk", &bnk) != 0);
        ASSERT_TRUE(asset_load_bod("nonexistent.bod", &bod) != 0);
        ASSERT_TRUE(asset_load_a60_raw("nonexistent.a60", &a60) != 0);
    }

    pal_vfs_shutdown();

    printf("test_assets_full_cd: pcx=%d bnk=%d spr=%d bod=%d cup=%d a60=%d ang=%d psa=%d dat=%d mnu=%d modejeu=%d nbims=%d wav=%d snd=%d cdda=%d failures=%d\n",
           st.pcx_ok, st.bnk_ok, st.spr_ok, st.bod_ok, st.cup_ok,
           st.a60_ok, st.ang_ok, st.psa_ok, st.dat_ok, st.mnu_ok,
           st.modejeu_ok, st.nbims_ok, st.wav_ok, st.snd_ok, st.cdda_ok, st.failures);

    ASSERT_TRUE(st.failures == 0);
    {
        const char *edition = getenv("RG98_EDITION");
        if (edition && strcasecmp(edition, "rip") == 0) {
            ASSERT_TRUE(st.pcx_ok == 209);
            ASSERT_TRUE(st.bnk_ok == 44);
            ASSERT_TRUE(st.spr_ok == 34);
            ASSERT_TRUE(st.bod_ok == 104);
            ASSERT_TRUE(st.cup_ok == 16);
            ASSERT_TRUE(st.a60_ok == 88);
            ASSERT_TRUE(st.ang_ok == 4);
            ASSERT_TRUE(st.psa_ok == 1);
            ASSERT_TRUE(st.dat_ok == 96);
            ASSERT_TRUE(st.mnu_ok == 1);
            ASSERT_TRUE(st.modejeu_ok == 1);
            ASSERT_TRUE(st.nbims_ok == 1);
            ASSERT_TRUE(st.wav_ok == 161);
            ASSERT_TRUE(st.snd_ok == 10);
            ASSERT_TRUE(st.cdda_ok == 11);
        } else {
            ASSERT_TRUE(st.pcx_ok == 216);
            ASSERT_TRUE(st.bnk_ok == 44);
            ASSERT_TRUE(st.spr_ok == 34);
            ASSERT_TRUE(st.bod_ok == 104);
            ASSERT_TRUE(st.cup_ok == 16);
            ASSERT_TRUE(st.a60_ok == 88);
            ASSERT_TRUE(st.ang_ok == 4);
            ASSERT_TRUE(st.dat_ok == 96);
            ASSERT_TRUE(st.mnu_ok == 1);
            ASSERT_TRUE(st.modejeu_ok == 1);
            ASSERT_TRUE(st.nbims_ok == 1);
            ASSERT_TRUE(st.wav_ok == 258);
            ASSERT_TRUE(st.snd_ok == 10);
            ASSERT_TRUE(st.cdda_ok == 11);
        }
    }
    return 0;
}
