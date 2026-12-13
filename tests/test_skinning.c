#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_data_paths.h"

#define ASSERT_TRUE(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            return 1;                                                              \
        }                                                                          \
    } while (0)


static int verify_welded_seams(const BodAsset *bod)
{
    uint32_t p, vi;
    uint32_t checked = 0;
    const uint8_t *parts_base = bod->payload + 4;
    size_t part_off = 0;

    for (p = 0; p < bod->num_parts; ++p) {
        BodPartHeader ph;
        const uint8_t *part_ptr = parts_base + part_off;
        memcpy(&ph, part_ptr, sizeof(BodPartHeader));

        for (vi = 0; vi < ph.num_vertices; ++vi) {
            BodVertex v;
            memcpy(&v, part_ptr + sizeof(BodPartHeader) + (size_t)vi * sizeof(BodVertex), sizeof(BodVertex));
            if (v.x == RG_BOD_WELD_SENTINEL) {
                BodVertex target;
                memcpy(&target, parts_base + v.y, sizeof(BodVertex));
                ASSERT_TRUE(v.runtime_cam_pos[0]   == target.runtime_cam_pos[0]);
                ASSERT_TRUE(v.runtime_cam_pos[1]   == target.runtime_cam_pos[1]);
                ASSERT_TRUE(v.runtime_cam_pos[2]   == target.runtime_cam_pos[2]);
                ASSERT_TRUE(v.runtime_screen_xy[0] == target.runtime_screen_xy[0]);
                ASSERT_TRUE(v.runtime_screen_xy[1] == target.runtime_screen_xy[1]);
                ASSERT_TRUE(v.runtime_shade        == target.runtime_shade);
                checked++;
            }
        }
        if (p + 1 < bod->num_parts) {
            part_off = ph.next_part_off;
        }
    }
    ASSERT_TRUE(checked == bod->welded_vertices && checked > 0);
    return 0;
}

int main(void)
{
    BodAsset player_bod, court_bod;
    A60Anim anim_60, anim_30;
    SceneObject3D *player_obj, *court_obj;
    int shadow_tris = 0, player_tris = 0;
    uint16_t i;

    if (!rg98_test_cd_dir()) {
        printf("[SKIP] Set RG98_FULL_CD_DIR to run the skinning test\n");
        return RG98_TEST_SKIP;
    }
    ASSERT_TRUE(pal_vfs_init(rg98_test_cd_dir()) == 0);

    g_screen_width  = 640;
    g_screen_height = 480;
    g_lens_x        = 520;
    g_lens_y        = 481;
    gfx_build_all_luts();
    asm3d_init_render_tables();

    /* 1. Load real articulated player Bru1.bod + attend.a60 and test 60->30Hz resampler */
    ASSERT_TRUE(asset_load_bod("persos\\Bru1.bod", &player_bod) == 0);
    ASSERT_TRUE(player_bod.is_static == 0 && player_bod.num_parts == RG_A60_BONE_COUNT);
    ASSERT_TRUE(player_bod.welded_vertices > 0);

    ASSERT_TRUE(asset_load_a60_raw("mvts/attend.a60", &anim_60) == 0);
    ASSERT_TRUE(asset_a60_verify_integrity(anim_60.raw_buf, anim_60.raw_size) == 1);
    ASSERT_TRUE(asset_a60_resample_fps(&anim_60, 30.0, &anim_30) == 0);
    ASSERT_TRUE(asset_a60_verify_integrity(anim_30.raw_buf, anim_30.raw_size) == 1);
    ASSERT_TRUE(anim_30.num_frames < anim_60.num_frames && anim_30.num_frames > 10);

    /* 2. Run SceneObject3D + asm3d_draw_animated_object + 19-bone skinning (0x00401c03) */
    g_cam_pos_x = 0;
    g_cam_pos_y = 200;
    g_cam_pos_z = -900;
    g_cam_rot_x = 0;
    g_cam_rot_y = 0;

    zbucket_clear_all();
    {
        uint8_t *payload_copy = (uint8_t *)malloc(player_bod.payload_size);
        ASSERT_TRUE(payload_copy != NULL);
        memcpy(payload_copy, player_bod.payload, player_bod.payload_size);

        player_obj = scene3d_alloc_object(0, 0, 0, 0, payload_copy, "Bru1");
        ASSERT_TRUE(player_obj != NULL);
        player_obj->visible         = 1;
        player_obj->a60_anim_ptr    = anim_30.raw_buf;
        player_obj->pose_offsets[0] = (int32_t)anim_30.tracks_offset + 2 + 5 * 6;
        player_obj->pose_offsets[1] = 0x18 + 5 * 12;
        player_obj->pose_offsets[2] = 0x1E + 5 * 12;
        player_obj->tex_atlas_base  = 0x20000;

        scene3d_render_all_objects();

        /* Copy skinned payload back into player_bod to verify welded seams bit-for-bit */
        memcpy(player_bod.payload, player_obj->bod_payload, player_bod.payload_size);
        ASSERT_TRUE(verify_welded_seams(&player_bod) == 0);

        for (i = 0; i < g_zprim_count; ++i) {
            uint8_t mode = (uint8_t)(g_zprims[i].material_flags & 0xFFU);
            if (mode == 1) {
                shadow_tris++;
            } else {
                player_tris++;
            }
        }
        ASSERT_TRUE(player_tris > 100);
        ASSERT_TRUE(shadow_tris == player_tris); /* 1:1 projected shadow per player tri */
        scene3d_free_all_objects();
    }

    /* 3. Static stadium .BOD transform (0x004028ce) */
    ASSERT_TRUE(asset_load_bod("terrains/Rolgar.bod", &court_bod) == 0);
    ASSERT_TRUE(court_bod.is_static == 1 && court_bod.num_parts == 1);
    {
        uint8_t *court_copy = (uint8_t *)malloc(court_bod.payload_size);
        ASSERT_TRUE(court_copy != NULL);
        memcpy(court_copy, court_bod.payload, court_bod.payload_size);

        g_cam_pos_x = 0;
        g_cam_pos_y = 950;
        g_cam_pos_z = -3000;
        zbucket_clear_all();
        court_obj = scene3d_alloc_object(0, 0, 0, 1, court_copy, "Rolgar");
        ASSERT_TRUE(court_obj != NULL);
        court_obj->visible = 1;
        scene3d_render_all_objects();
        ASSERT_TRUE(g_zprim_count > 100);
        scene3d_free_all_objects();
    }

    /* 4. SpriteEntity3D (TU26) + zbucket_emit_sprite_billboard (0x00406e5c) */
    ASSERT_TRUE(asset_load_match_sprites_bnk() == 0);
    ASSERT_TRUE(g_sprite_bank_ball != NULL && g_sprite_bank_shadow != NULL && g_sprite_bank_viseur != NULL);
    {
        SpriteEntity3D *ball_s   = sprite3d_alloc_node(sprite3d_ball_init, sprite3d_ball_update, sprite3d_ball_free, "ball");
        SpriteEntity3D *shadow_s = sprite3d_alloc_node(sprite3d_shadow_init, sprite3d_shadow_update, sprite3d_shadow_free, "shadow");
        SpriteEntity3D *viseur_s = sprite3d_alloc_node(sprite3d_viseur_init, sprite3d_viseur_update, sprite3d_viseur_free, "viseur");
        uint16_t before;
        ASSERT_TRUE(ball_s && shadow_s && viseur_s && g_sprite3d_count == 3);

        g_ball_traj[0].x = 120;
        g_ball_traj[0].y = 85;
        g_ball_traj[0].z = 500;
        g_ball_traj_idx  = 0;
        g_ball_air_flag  = 1;

        sprite3d_tick_all(); /* runs on_init -> state = 1 */
        sprite3d_tick_all(); /* runs on_update -> copies g_ball_traj[0] */
        ASSERT_TRUE(ball_s->x == 120 && ball_s->y == 85 && ball_s->z == 500);
        ASSERT_TRUE(shadow_s->x == 120 && shadow_s->y == 2 && shadow_s->z == 500);

        /* Z-bucket billboard clipping edge cases (80 < z <= 8000) */
        zbucket_clear_all();
        zbucket_emit_sprite_billboard(80, ball_s);    /* rejected (<= 80) */
        zbucket_emit_sprite_billboard(8001, ball_s);  /* rejected (> 8000) */
        ASSERT_TRUE(g_zprim_count == 0);
        before = g_zprim_count;
        zbucket_emit_sprite_billboard(500, ball_s);   /* accepted -> mode 8 */
        ASSERT_TRUE(g_zprim_count == before + 1);
        ASSERT_TRUE(g_zprims[0].material_flags == 8U);
        ASSERT_TRUE(g_zprim_sprites[0] == ball_s);

        sprite3d_free_all_nodes();
        asset_free_sprite_bank_list(g_sprite_bank_head);
        g_sprite_bank_head = g_sprite_bank_ball = g_sprite_bank_shadow = g_sprite_bank_viseur = NULL;
    }

    /* 5. Camera engine TU04 (CAMS.DAT + CAMSRAL.DAT + camsdemo.dat + BUG-11 Cam 3 -103) */
    ASSERT_TRUE(cams_load_tables() == 0);
    ASSERT_TRUE(g_cam_list_head != NULL && g_cam_ral_count == 6 && g_cam_demo_count == 4);
    {
        int count = 0;
        int saw_neg103 = 0;
        CameraDef *start = g_cam_list_head;
        g_camera_state = start;
        g_ball_pos_x = 150;
        g_ball_pos_y = 60;
        g_ball_pos_z = 400;
        do {
            if (g_camera_state->pos_type == -103) {
                saw_neg103 = 1;
            }
            g_camera_state->state = 1;
            camera_select_next();
            ASSERT_TRUE(g_camera_state->state == 2);
            camera_select_next();
            g_camera_state->state = 3;
            camera_select_next();
            count++;
        } while (g_camera_state != start && count < 32);
        ASSERT_TRUE(count == 9);
        ASSERT_TRUE(saw_neg103 == 1);

        /* Zero-distance edge case in camera_compute_lookat */
        camera_compute_lookat(0, 0, 0);
        ASSERT_TRUE(g_lookat_pitch == 0 && g_lookat_yaw == 0 && g_lookat_roll == 0);

        /* Regression: camera_alloc_default at tail must not leak on camera_free_all_tables */
        g_camera_state = g_cam_list_tail;
        camera_alloc_default();
        ASSERT_TRUE(g_cam_list_tail != NULL && g_cam_list_tail->next == g_cam_list_head);

        /* Regression: exact x86 formulas for TU04 camera_update_mode_a/b, showcase & target_update */
        {
            PlayerEntity pe;
            PlayerListNode pnode;
            SceneObject3D mesh;
            CameraDef test_cam;
            double pi = 3.141592653589793;

            memset(&pe, 0, sizeof(pe));
            memset(&pnode, 0, sizeof(pnode));
            memset(&mesh, 0, sizeof(mesh));
            memset(&test_cam, 0, sizeof(test_cam));

            pe.pos_x = 200;
            pe.pos_y = 0;
            pe.pos_z = -500;
            pe.mesh_obj = &mesh;
            mesh.x = 100; mesh.y = 20; mesh.z = -400;
            pnode.entity = &pe;
            g_player_list_head = &pnode;
            g_split_cam_flag = 0;
            g_ball_pos_x = 800;
            g_ball_pos_y = 50;
            g_ball_pos_z = 2500; /* > 1700, while player |pos_z|=500 <= 1700 */

            /* Test mode_a pos_type == -103 & target_type == 101 */
            test_cam.base_x = 100; test_cam.base_y = 600; test_cam.base_z = -3000;
            test_cam.pos_type = -103;
            test_cam.target_type = 101;
            test_cam.target_x = 0; test_cam.target_y = 100; test_cam.target_z = 0;
            test_cam.smooth = 1;
            g_camera_state = &test_cam;
            camera_cb_lock_ball(); /* resets ring + calls camera_update_mode_a */
            {
                int32_t tmp_x = (800 / 8) + 100; /* 200 */
                int32_t exp_x = (int32_t)(cos(1.0 - ((double)tmp_x / 1100.0) * pi * 0.5) * (double)tmp_x);
                int32_t exp_y = 600 + (1700 - 500) / 24; /* 650 (uses player |pz|=500, NOT ball z=2500!) */
                int32_t exp_z = -3000 + (1700 - 500) / 3; /* -2600 */
                int32_t tx = (int32_t)(800.0 / 2.2);
                int32_t exp_tx = (int32_t)(cos(1.0 - ((double)abs(tx) / 1100.0) * pi * 0.5) * (double)tx);
                ASSERT_TRUE(test_cam.cur_x == exp_x);
                ASSERT_TRUE(test_cam.cur_y == exp_y);
                ASSERT_TRUE(test_cam.cur_z == exp_z);
                ASSERT_TRUE(test_cam.rt_tx == exp_tx);
            }

            /* Test mode_a pos_type == 103 & target_type == 101 with pos_type == 101 */
            test_cam.pos_type = 103;
            camera_cb_lock_ball();
            ASSERT_TRUE(test_cam.cur_y == 600 - (1700 - 500) / 8);
            ASSERT_TRUE(test_cam.cur_z == (int32_t)((1700 - 500) / 2.5 - 3000.0));

            test_cam.pos_type = 101;
            camera_cb_lock_ball();
            ASSERT_TRUE(test_cam.rt_tx == (int32_t)(800.0 / 2.5));

            /* Test mode_b elliptical orbit pos_type == 107 (rt_f1 for X, rt_f4 for Z) + target 101 ball Z */
            test_cam.pos_type = 107;
            test_cam.target_type = 101;
            test_cam.base_x = 10; test_cam.base_y = 200; test_cam.base_z = 20;
            test_cam.target_x = 5; test_cam.target_y = 50; test_cam.target_z = 100;
            test_cam.param_f1 = 500.0f; test_cam.param_f2 = 10.0f;
            test_cam.param_f3 = 500.0f; /* 500 * pi/1000 = pi/2 -> cos=0, sin=1 */
            test_cam.param_f4 = 1200.0f;
            camera_cb_lock_persoball();
            ASSERT_TRUE(test_cam.cur_x == 10);
            ASSERT_TRUE(test_cam.cur_y == 200);
            ASSERT_TRUE(test_cam.cur_z == 1220); /* 1200 (rt_f4), NOT 500 (rt_f1)! */
            ASSERT_TRUE(test_cam.rt_tx == 405);  /* 800/2 + 5 */
            ASSERT_TRUE(test_cam.rt_tz == 1100); /* 100 + 2500/2.5 */

            /* Test mode_b elliptical orbit pos_type == 108 (rt_f1 for X, rt_f4 for Y) */
            test_cam.pos_type = 108;
            test_cam.param_f3 = 500.0f;
            camera_cb_lock_persoball();
            ASSERT_TRUE(test_cam.cur_x == 10);
            ASSERT_TRUE(test_cam.cur_y == 1400); /* 200 + 1200 (rt_f4) */
            ASSERT_TRUE(test_cam.cur_z == 20);

            /* Test camera_update_showcase (0x0040c2af) position + lookat rotation vs x86 Unicorn */
            camera_update_showcase();
            ASSERT_TRUE(test_cam.cur_x == 800 && test_cam.cur_y == 350 && test_cam.cur_z == 200);
            ASSERT_TRUE(test_cam.cur_rot_x == 11109 && test_cam.cur_rot_y == 4179);
            ASSERT_TRUE(test_cam.track_player_flag == 0);
            mesh.z = 401;
            g_split_cam_flag = 1;
            camera_update_showcase();
            ASSERT_TRUE(test_cam.cur_x == 800 && test_cam.cur_y == 350 && test_cam.cur_z == -200);
            ASSERT_TRUE(test_cam.cur_rot_x == 11109 && test_cam.cur_rot_y == 1579);
            ASSERT_TRUE(test_cam.track_player_flag == 1);
            g_split_cam_flag = 0;

            /* Full CD x86 camera_compute_lookat (0x0040a40e) 4-quadrant reference samples */
            camera_compute_lookat(0, -1400, 3575);
            ASSERT_TRUE(g_lookat_pitch == 10835 && g_lookat_yaw == 0 && g_lookat_roll == 0);
            camera_compute_lookat(250, -600, 2600);
            ASSERT_TRUE(g_lookat_pitch == 11106 && g_lookat_yaw == -175 && g_lookat_roll == 0);
            camera_compute_lookat(-400, -350, -1800);
            ASSERT_TRUE(g_lookat_pitch == 11176 && g_lookat_yaw == 5359 && g_lookat_roll == 0);
            camera_compute_lookat(0, 200, -1200);
            ASSERT_TRUE(g_lookat_pitch == 302 && g_lookat_yaw == 5760 && g_lookat_roll == 0);

            /* Full CD x86 camera_update_mode_a (0x0040a919) 64-slot ring smoother reference */
            memset(&test_cam, 0, sizeof(test_cam));
            test_cam.base_x = 0; test_cam.base_y = 650; test_cam.base_z = -2400;
            test_cam.pos_type = 101; test_cam.target_type = 101;
            test_cam.target_x = 0; test_cam.target_y = 50; test_cam.target_z = 200;
            test_cam.smooth = 5;
            g_ball_pos_x = 220; g_ball_pos_y = 120; g_ball_pos_z = -400;
            g_camera_state = &test_cam;
            camera_cb_lock_ball();
            for (int t = 1; t < 10; ++t) {
                g_ball_pos_x = (int16_t)(220 + t * 45);
                g_ball_pos_z = (int16_t)(-400 + t * 80);
                camera_update_mode_a();
            }
            ASSERT_TRUE(test_cam.cur_x == 63 && test_cam.cur_y == 650 && test_cam.cur_z == -2400);
            ASSERT_TRUE(test_cam.cur_rot_x == 11104 && test_cam.cur_rot_y == -81);

    /* Test camera_cb_target_update suppress flag (0x00b399a4) */
            test_cam.track_player_flag = 1;
            test_cam.pos_type = 0;
            test_cam.cur_x = 12345;
            g_cam_target_suppress_flag = 1;
            camera_cb_target_update();
            ASSERT_TRUE(test_cam.cur_x == 12345); /* suppressed */
            g_cam_target_suppress_flag = 0;
            test_cam.target_player_node = &pnode;
            camera_cb_target_update();
            ASSERT_TRUE(test_cam.cur_x == test_cam.base_x);

            g_player_list_head = NULL;
            g_camera_state = g_cam_list_head;
        }

        camera_free_all_tables();
    }

    /* 6. Boundary tests: Z-bucket 255-slot cap, 3125 prim cap, and VFS drive-letter + CWD */
    {
        SpriteEntity3D dummy_spr;
        int k;
        memset(&dummy_spr, 0, sizeof(dummy_spr));
        zbucket_clear_all();
        /* Push 300 sprites into same Z bucket (z=500 -> bucket 62): caps cleanly at 255 */
        for (k = 0; k < 300; ++k) {
            zbucket_emit_sprite_billboard(500, &dummy_spr);
        }
        ASSERT_TRUE(g_zprim_count == 255);
        ASSERT_TRUE((uint16_t)g_zbuckets[500 >> 3][0] == 510U);
        /* Push across distinct buckets past RG_ZPRIM_MAX (3125): caps cleanly at 3125 */
        for (k = 0; k < 4000; ++k) {
            int32_t z = 100 + (k % 800) * 8;
            zbucket_emit_sprite_billboard(z, &dummy_spr);
        }
        ASSERT_TRUE(g_zprim_count == RG_ZPRIM_MAX);

        /* VFS drive-letter path while CWD is non-empty */
        ASSERT_TRUE(pal_vfs_set_cwd("mvts") == 0);
        ASSERT_TRUE(pal_vfs_exists("C:\\persos\\Bru1.bod") == 1);
        ASSERT_TRUE(pal_vfs_set_cwd("") == 0);
    }

    {
        uint32_t welded = player_bod.welded_vertices;
        asset_free_bod(&player_bod);
        asset_free_bod(&court_bod);
        asset_free_a60(&anim_60);
        asset_free_a60(&anim_30);
        pal_vfs_shutdown();

        printf("test_skinning: PASS (Bru1.bod 19-bone FK + %u welded seams, %d player+%d shadow tris, Rolgar.bod, SpriteEntity3D, TU04 cameras)\n",
               welded, player_tris, shadow_tris);
    }
    return 0;
}
