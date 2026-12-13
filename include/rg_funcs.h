#ifndef RG_FUNCS_H
#define RG_FUNCS_H

#include "rg_types.h"

int player_models_point_hits(void);
void audio_set_court_crowd(int enabled);
int audio_court_has_crowd(void);
int audio_point_applause(int winner, int hits);

/* =========================================================================
 * Foundation: RNG (src/game/rng.c)
 * ========================================================================= */
void     crt_srand(uint32_t seed);                                 /* Watcom srand */
int32_t  crt_rand(void);                                           /* VA: 0x0046dadd */
uint32_t crt_rand_get_seed(void);

/* =========================================================================
 * Data & Runtime LUT Generators (src/data/tables.c)
 * ========================================================================= */
double rg_round_half_up(double x);                                 /* VA: 0x00453598 */
void   gfx_build_sincos_luts(void);                                /* VA: 0x0041a104 */
void   gfx_build_gouraud_sqrt_lut(void);                           /* VA: 0x0041a22e */
void   gfx_build_aux_trig_luts(void);                              /* VA: 0x0041a28b */
void   gfx_build_invz_luts(void);                                  /* VA: 0x0041a356 */
void   gfx_build_sq_lut(void);                                     /* VA: 0x0041a402 */
void   gfx_build_abs_lut(void);                                    /* VA: 0x0041a44d */
void   gfx_build_palette_shade_lut(void);                          /* VA: 0x0045304f */
void   gfx_build_palette_luma_lut(void);                           /* VA: 0x0045337b */
void   gfx_build_all_luts(void);

/* =========================================================================
 * Controls (src/game/controls.c)
 * ========================================================================= */
int  controls_load_dat(const char *path);                          /* VA: 0x00427b39 */
ControlKeyBind *controls_keyboard_binding(ControlDevice *device, unsigned action);
int  controls_save_dat(const char *path);                          /* VA: 0x004275d6 */
void controls_init_defaults(void);
void controls_apply_native_defaults(void);
void menu_refresh_key_labels(void);

/* =========================================================================
 * Asset Loaders: .PCX (src/game/assets_pcx.c)
 * ========================================================================= */
int  asset_load_pcx(const char *path, PcxImage *out_img);          /* VA: 0x004525dc + 0x00452918 */
void asset_free_pcx(PcxImage *img);
int  asset_read_pcx_a(const char *path);                           /* VA: 0x0045341b */
int  asset_read_pcx_b(const char *path, uint8_t *dst_buf, size_t dst_cap); /* VA: 0x004534ed */

/* =========================================================================
 * Asset Loaders: .BNK / .SPR (src/game/assets_bnk_spr.c)
 * ========================================================================= */
int  asset_load_bnk(const char *path, BnkArchive *out_bnk);        /* VA: 0x0042db45 + 0x00469fc1 */
void asset_free_bnk(BnkArchive *bnk);
int  asset_load_spr(const char *path, SprArchive *out_spr);        /* VA: 0x00469def */
void asset_free_spr(SprArchive *spr);
SpriteBankNode *asset_load_spr_bank_node(const char *path);        /* VA: 0x00469def */
SpriteBankNode *asset_load_bnk16m_bank_node(const char *path);     /* VA: 0x00469fc1 */
void asset_free_sprite_bank_list(SpriteBankNode *head);
int  asset_load_match_sprites_bnk(void);                           /* VA: 0x0046a448 */

/* =========================================================================
 * Asset Loaders: .BOD / .CUP (src/game/assets_bod_cup.c)
 * ========================================================================= */
int  asset_load_bod(const char *path, BodAsset *out_bod);          /* VA: 0x0045c34d / 0x0045ba87 */
int  asset_load_cup(const char *path, BodAsset *out_cup);          /* VA: 0x0044d5ce */
void asset_free_bod(BodAsset *bod);

/* =========================================================================
 * Asset Loaders: .A60 / .ANG / .PSA (src/game/assets_a60.c)
 * ========================================================================= */
int  asset_load_a60_raw(const char *path, A60Anim *out_anim);      /* VA: 0x00446ee1 */
void asset_free_a60(A60Anim *anim);
int  asset_a60_verify_integrity(const uint8_t *buf, size_t buf_size); /* VA: 0x004626e8 / 0x004627c4 */
int  asset_a60_resample_fps(const A60Anim *src, double target_fps, A60Anim *out_dst); /* VA: 0x004620d3 */
void asset_a60_apply_root_deltas_and_height(A60Anim *anim, int convert_deltas, int16_t height_offset); /* VA: 0x00446ee1 */
int  asset_load_a60_base(void);                                    /* VA: 0x004507e5 */
int  asset_load_psa(const char *path, uint16_t *out_frames, uint16_t *out_bones);

/* =========================================================================
 * Asset Loaders: .DAT / .MNU / .W / .SV / .WAV / .SND (src/game/assets_dat.c)
 * ========================================================================= */
void rg_init_directories(void);                                    /* VA: 0x00465367 */
int  asset_load_divers_dat(const char *path, DiversConfig *out);   /* VA: 0x00442682 */
int  asset_load_levelsia_dat(const char *path, LevelsIaConfig *out);/* VA: 0x0044278d */
int  asset_load_interf_dat(const char *path, InterfConfig *out);   /* VA: 0x0045d72c */
void asset_init_interf_defaults(InterfConfig *out);                /* Full CD INTERF.DAT defaults */
void init_control_curves(void);                                    /* VA: 0x004647a1 / 0x00464df0 */
int  asset_load_textes_dat(const char *path, TextesTable *out);    /* VA: 0x00466c8f */
int  asset_load_nbims_sv(const char *path);                        /* VA: 0x0045da6a */
int  asset_load_modejeu_w(const char *path, ModeJeuDisk *out);     /* VA: 0x00464ff5 */
int  asset_load_perso_single_dat(const char *path, PersoSummary *out); /* VA: 0x00442a50 */
int  asset_load_terrain_single_dat(const char *path, TerrainSummary *out); /* VA: 0x004435bc */
int player_roster_load(void);
const PersoSummary *player_roster_get(int index);
const PersoSummary *player_roster_find(const char *filename);
extern int g_player_roster_count;
int  asset_load_persos_index_dat(const char *path, char out_files[][32], int max_files, int *out_unlock_all);
int  asset_load_tournois_index_dat(const char *path, char out_files[][32], int max_files, int *out_unlock_all);
int  asset_load_mvts_predefs(const char *path, MvtPredefSummary *out); /* VA: 0x004472c0 */
int  asset_load_aide_dat(const char *path, int *out_pages, int *out_credits_lines);
int  asset_load_firstime_dat(const char *path, int *out_flag);
int  asset_load_tabval_dat(const char *path, int *out_rows, int *out_cols);
int  asset_load_cptsv_dat(const char *path, int *out_a, int *out_b);
int  asset_load_cams_dat_list(const char *path, CamDatRecord **out_head); /* VA: 0x00442e72/30e0/334e */
void asset_free_cams_dat_list(CamDatRecord *head);
int  asset_load_mnu_summary(const char *path, MnuSummary *out);    /* VA: 0x0042d412 */
int  audio_load_wav_sample(const char *path, SFX *out_sfx);        /* VA: 0x00469110 */
void audio_free_wav_sample(SFX *sfx);
int  audio_load_snd_raw(const char *path, int16_t **out_pcm, size_t *out_samples);

/* =========================================================================
 * 3D Pipeline, .A60 Skinning, SceneObject3D, SpriteEntity3D & Z-Buckets
 * (src/game/render_3d.c)
 * ========================================================================= */
void    asm3d_init_render_tables(void);                            /* VA: 0x00401010 */
void    asm3d_rot_x(int32_t angle_idx, double out_mat[9]);         /* VA: 0x00401040 */
void    asm3d_rot_y(int32_t angle_idx, double out_mat[9]);         /* VA: 0x0040108d */
void    asm3d_rot_z(int32_t angle_idx, double out_mat[9]);         /* VA: 0x004010da */
void    asm3d_mul_vec_mat3(const double mat[9], double *vx, double *vy, double *vz,
                           int32_t *ox, int32_t *oy, int32_t *oz); /* VA: 0x00401127 */
void    asm3d_mul_mat3(const double a[9], const double b[9], double out[9]); /* VA: 0x004011a6 */
int32_t asm3d_wrap_deg(int32_t deg);                               /* VA: 0x004017f3 */
int32_t asm3d_wrap_ang32(int32_t ang32);                           /* VA: 0x004028a7 */
void    asm3d_draw_static_object(void);                            /* VA: 0x0040181a */
void    asm3d_draw_animated_object(void);                          /* VA: 0x00401970 */
void    asm3d_skin_articulated_bod(void);                          /* VA: 0x00401c03 */
void    asm3d_transform_static_bod(void);                          /* VA: 0x004028ce */
/* The visitor receives borrowed records in draw order. Copy any data needed later.
 * A null visitor discards the active display list. Do not mutate it during a visit. */
typedef void (*ZBucketVisitor)(void *context, const ZBucketPrimitive *primitive,
                               const SpriteEntity3D *sprite);
void    pal_video_set_scene_visitor(ZBucketVisitor visit, void *context);
/* Called by pal_video_render_zbucket_scene before the buckets, like the original sky blit
 * (0x00407d0f) that precedes the z-bucket render. */
typedef void (*BackgroundDrawer)(void *context);
void    pal_video_set_background_drawer(BackgroundDrawer draw, void *context);
typedef int (*CourtAtlasLoader)(void *context, const BodAsset *body, int crowd_enabled);
void    pal_video_set_court_loader(CourtAtlasLoader loader, void *context);
int     pal_video_prepare_court(const BodAsset *body, int crowd_enabled);
/* Uploads a mesh's 256x256 PCX pages from dir at texture_base + i * 0x20000. */
typedef int (*AtlasLoader)(void *context, uint32_t texture_base, const char *dir, const BodAsset *body);
void    pal_video_set_atlas_loader(AtlasLoader loader, void *context);
int     pal_video_prepare_atlas(uint32_t texture_base, const char *dir, const BodAsset *body);
extern uint8_t g_court_net_mesh; /* 1 when the terrain net .BOD is drawn */

/* Skinned player models (player_models.c; pose sync follows 0x00460935). */
int  player_models_attach(PlayerListNode *node, const PersoSummary *profile);
void player_models_tick(void);
void player_models_point_end(int16_t winner_team);
void player_models_pose_sync(void);
void player_models_release(void);
int  player_models_clip_count(void);
int  player_models_run_threshold(void);
int  player_roster_matches_gender(int index, int gender);
int  player_roster_step(int index, int delta, int gender);
void camera_apply_player_option(void);              /* match_spawn_players 0x0045c9d6 */ /* word 0x00a075e4, 0x0045d956 */
const char *player_models_display_name(const PlayerListNode *node);
const char *player_models_clip_name(int clip);
int  player_models_clip_contact_frame(int clip);
int  player_models_clip_num_frames(int clip);
int  player_models_clip_keyframe_a(int clip);
int  player_models_clip_contact_offset(int clip, int16_t *dx, int16_t *dz, int16_t *height);
int  player_models_clip_root_delta(int clip, int frame, int16_t *dx, int16_t *dz);
void player_models_sync_shot_stats(PlayerEntity *player, int category, int clip);
int  player_models_plan_stroke(const PlayerListNode *node, int shot_type,
                               int16_t *out_clip, int16_t *out_category,
                               int16_t *out_ticks, int16_t *out_offset,
                               int16_t *out_wait, BallTrajPoint *out_ball);
int  player_models_service_clip(const PlayerEntity *player);
int  player_models_service_ball(const PlayerEntity *player, BallTrajPoint *ball);
void    zbucket_consume_scene(ZBucketVisitor visit, void *context);
void    zbucket_clear_all(void);                                   /* VA: 0x00458deb */
#define RG_PREVIEW_NET_TEXTURE UINT32_C(0xf0000000)
#define RG_PREVIEW_SHADOW UINT32_C(0xf0010000)
int32_t render_project_world(int32_t x, int32_t y, int32_t z, int32_t *sx, int32_t *sy);
void    render_rotate_camera_pitch(int32_t *y, int32_t *z);            /* VA: 0x004062af */

/* Choix Joueur 3D preview (src/game/menu_preview.c) */
int     menu_preview_render(void);                                     /* VA: 0x00450ace */
void    menu_preview_release(void);
void    menu_preview_forget(void);
int     menu_cup_show(int tournament);                                 /* VA: 0x0044d5ce */
void    menu_cup_release(void);
SceneObject3D *menu_cup_object(void);

/* Terrain sky background (src/game/sky.c) */
int     sky_load(const char *dir, const char *file, int16_t decal);    /* VA: 0x0045ac95 */
void    sky_free(void);
int     sky_loaded(void);
int32_t sky_start_row(int32_t height);                                 /* VA: 0x00453cc5 */
int     sky_render(uint32_t *dst, int32_t width, int32_t height, int32_t pitch); /* VA: 0x00407d0f */
#define RG_PREVIEW_OUTFIT_COUNT 4
uint32_t render_preview_outfit_rgb(unsigned index);
void    render_submit_preview_players(void);
void    render_submit_preview_shadow(int32_t x, int32_t y, int32_t z, int32_t depth);
void    render_submit_preview_net(void);
void    render_submit_preview_ball(void);
void    zbucket_emit_sprite_billboard(int32_t z, SpriteEntity3D *spr); /* VA: 0x00406e5c */

SceneObject3D *scene3d_alloc_object(int32_t x, int32_t y, int32_t z,
                                    int16_t is_static, uint8_t *bod_payload,
                                    const char *name);             /* VA: 0x0042eabd */
void           scene3d_free_object(SceneObject3D *obj);            /* VA: 0x0042ec4e */
void           scene3d_free_all_objects(void);                     /* VA: 0x0042ed73 */
void           scene3d_render_all_objects(void);                   /* VA: 0x0042f24e */

SpriteEntity3D *sprite3d_alloc_node(void (*fn_init)(void), void (*fn_update)(void),
                                    void (*fn_free)(void), const char *name); /* VA: 0x0046ca77 */
void            sprite3d_tick_all(void);                           /* VA: 0x0046c860 */
void            sprite3d_free_all_nodes(void);                     /* VA: 0x0046cb6c */
void            sprite3d_ball_init(void);                          /* VA: 0x0046a805 */
void            sprite3d_ball_update(void);                        /* VA: 0x0046a91f */
void            sprite3d_ball_free(void);                          /* VA: 0x0046adee */
void            sprite3d_shadow_init(void);                        /* VA: 0x0046ae0d */
void            sprite3d_shadow_update(void);                      /* VA: 0x0046af27 */
void            sprite3d_shadow_free(void);                        /* VA: 0x0046b079 */
void            sprite3d_viseur_init(void);                        /* VA: 0x0046b098 */
void            sprite3d_viseur_update(void);                      /* VA: 0x0046b196 */
void            sprite3d_viseur_free(void);                        /* VA: 0x0046b2c7 */

/* =========================================================================
 * Camera Engine (src/game/camera.c — TU04)
 * ========================================================================= */
void camera_update_transform(PlayerEntity *p);                     /* VA: 0x0040a1b4 */
void camera_begin_court_view(int demo);
void camera_cycle_court_view(void);
int  camera_view_index(void);
int  camera_view_count(void);
void camera_compute_lookat(int32_t dx, int32_t dy, int32_t dz);    /* VA: 0x0040a40e */
void camera_cb_lock_player(void);                                  /* VA: 0x0040a67f */
void camera_cb_lock_ball(void);                                    /* VA: 0x0040a7d1 */
void camera_update_mode_a(void);                                   /* VA: 0x0040a919 */
void camera_cb_lock_persoball(void);                               /* VA: 0x0040b50c */
void camera_update_mode_b(void);                                   /* VA: 0x0040b654 */
void camera_update_showcase(void);                                 /* VA: 0x0040c2af */
void camera_cb_target_update(void);                                /* VA: 0x0040c3b0 */
void camera_cb_noop(void);                                         /* VA: 0x0040caad */
int  cams_load_tables(void);                                       /* VA: 0x0040cacc */
void camera_free_all_tables(void);
void camera_select_next(void);                                     /* VA: 0x0040d145 */
void camera_alloc_default(void);                                   /* VA: 0x0040d1f0 */

/* =========================================================================
 * Ball Physics, Trajectory Integrator & Tennis Scoring
 * (src/game/ball_physics.c — TU03 + TU22)
 * ========================================================================= */
void    court_init_default_bounds(void);
void    court_apply_surface_physics(int surface_id);
void    ball_eval_kinematic_step_asm(int32_t step_idx, int32_t t); /* VA: 0x00406c9a */
void    ball_compute_trajectory_asm(void);                         /* VA: 0x004061e8 */
void    ball_save_launch_state(void);                              /* VA: 0x0046316b */
void    ball_restore_launch_state(void);                           /* VA: 0x0046320a */
int32_t math_dist3d_i16(int16_t x1, int16_t y1, int16_t z1,
                        int16_t x2, int16_t y2, int16_t z2);       /* VA: 0x0045771a */
int32_t ball_dist_to_player_at_step(const PlayerEntity *p,
                                    int16_t traj_word_idx);        /* VA: 0x00457820 */
int32_t ball_is_inside_arena(int16_t traj_word_idx);               /* VA: 0x004556fa */
int16_t ball_check_net_and_bounds(int16_t traj_word_idx,
                                  int16_t *out_close_call);        /* VA: 0x004557b0 */
int32_t ball_is_in_service_box_z(int16_t traj_word_idx);           /* VA: 0x00455c78 */
void    ball_check_serve_landing(int16_t bx, int16_t bz);          /* VA: 0x004569aa */
void    ball_check_serve_let_landing(int16_t bx, int16_t bz);      /* VA: 0x00456bba */
void    ball_check_server_foot_fault(void);                        /* VA: 0x00456df7 */
void match_serve_x_limits(const PlayerEntity *server, int *left, int *right);
void    ball_flag_body_hit(void);                                  /* VA: 0x00456dad */
void    ball_simulate_bounce(void);                                /* VA: 0x00456fed */
void    ball_eval_trajectory_960(PlayerEntity *p);                 /* VA: 0x00457a53 (fixes BUG-13) */
int     score_award_point(int16_t winner_team);                    /* VA: 0x00455fe2, 0 = first fault */
uint8_t ball_point_winner_flag(void);                              /* VA: 0x00b3aa3a low byte */
void    ball_reset_point_flags(void);                              /* VA: 0x0045b778 */
void    score_reset_match(void);
PlayerEntity   *player_find_doubles_partner(const PlayerEntity *p);/* VA: 0x004555a0 */
PlayerListNode *player_find_doubles_partner_node(const PlayerListNode *n); /* VA: 0x0045563b */
void            players_check_all_ready(void);                     /* VA: 0x00455d0a */
uint8_t         players_all_anims_done(void);                      /* VA: 0x00455d7c */

/* =========================================================================
 * Shot Input Integration & Tennis AI (src/game/ai.c — TU10)
 * ========================================================================= */
void ai_eval_court_tactics(PlayerListNode *node);                  /* VA: 0x0041a681 */
void ai_select_active_button_stats(PlayerEntity *p);               /* VA: 0x0041c89e */
void ai_update_controller(PlayerListNode *node);                   /* VA: 0x0041ccf7 */
void ai_decide_shot_and_move(PlayerEntity *p);                     /* VA: 0x0041b330 */
void ai_reset_shot_prep(PlayerEntity *p);                          /* VA: 0x0041ddcc */
void ai_compute_tactical_input(PlayerEntity *p);

/* =========================================================================
 * Player Simulation & Stroke State Machine (src/game/player_sim.c — TU17)
 * ========================================================================= */
void player_poll_human_input(PlayerEntity *p);                     /* VA: 0x0045931e */
void sim_30hz_shot_input_tick(void);                               /* VA: 0x00458f50 */
void player_p1_human_init(PlayerListNode *node);                   /* VA: 0x0042f4a5 */
void player_p2_human_init(PlayerListNode *node);                   /* VA: 0x0042fb22 */
void player_ai_init(PlayerListNode *node);                         /* VA: 0x0043ccc3 */
void player_p1_human_update(PlayerListNode *node);                 /* VA: 0x004301f6 */
void player_p2_human_update(PlayerListNode *node);                 /* VA: 0x004315a8 */
void player_ai_update(PlayerListNode *node);                       /* VA: 0x0043d2e6 */
void player_human_post_update(PlayerListNode *node);               /* VA: 0x00431f41 */
void player_ai_post_update(PlayerListNode *node);                  /* VA: 0x0043e7c3 */
void sim_serve_toss_and_hit(PlayerListNode *node);                 /* VA: 0x00432474 */
void sim_rally_movement_dispatch(PlayerListNode *node);            /* VA: 0x0043354f */
void sim_court_position_helper(PlayerListNode *node);              /* VA: 0x00435050 */
void sim_shot_resolution_helper(PlayerListNode *node);             /* VA: 0x004366ea */
void sim_player_shot_and_state(PlayerListNode *node);              /* VA: 0x00437dad */
void sim_animation_blend_step(PlayerEntity *p);                    /* VA: 0x0043e9d1 */

/* =========================================================================
 * Audio Logic (src/game/audio_logic.c — TU25) & Net Stub (net_stub.c — TU05)
 * ========================================================================= */
void timer_cb_30hz_sim_input(void);                                /* VA: 0x00468ce0 */
void audio_apply_master_volume(int volume);
void audio_init_miles(void);                                       /* VA: 0x00468edf */
void audio_init_all(void);                                         /* VA: 0x00469c79 */
void audio_shutdown_miles(void);                                   /* VA: 0x00469050 */
int  audio_play_sfx_sample(int chan, const SFX *sfx, int vol, int pan, int loop_count); /* VA: 0x004695b7 */
int  audio_play_sound_free_chan(const SFX *sfx, int vol, int pan); /* VA: 0x00469463 */
void audio_stop_sample(int chan);                                  /* VA: 0x004696d5 */
int  audio_load_hit_serve_sfx(void);                               /* VA: 0x00469a4c + 0x00469b01 */
int  audio_compute_hit_volume_127(int16_t vx, int16_t vy, int16_t vz); /* VA: 0x00462efe */
void audio_play_racket_hit(int is_serve, int16_t vx, int16_t vy, int16_t vz); /* VA: 0x00462efe */
void audio_redbook_stop(void);                                     /* VA: 0x00469d27 */
int  audio_redbook_play_track(int track_num);                      /* VA: 0x00469d6e */
void match_poll_redbook_music(void);                               /* VA: 0x0045a407 */

int     net_dplay_init_enum(void);                                 /* VA: 0x0040dc89 */
int     net_dplay_host_session(const char *player_name);           /* VA: 0x0040d9c8 */
int     net_dplay_join_session(const char *player_name);           /* VA: 0x0040d876 */
void    net_dplay_send_sync(int16_t payload);                      /* VA: 0x0040d7da */
int16_t net_dplay_poll_sync(void);                                 /* VA: 0x0040da35 */
void    net_dplay_shutdown(void);

/* =========================================================================
 * Match Coordinator, Scoreboard & 800-Frame Replay (src/game/match.c — TU21/TU23)
 * ========================================================================= */
void replay_reset_buffer(void);
void replay_capture_frame(uint8_t sfx_id);                         /* VA: 0x004537c3 */
void replay_step_playback(int cmd);                                /* VA: 0x00453b93..0x0045475a */
void replay_toggle_speed(void);
void replay_render_frame(void);                                    /* VA: 0x00454b29 + 0x00454e47 */
int  match_spawn_players(int num_humans, int doubles, int ai_level); /* VA: 0x0045c9d6 */
int  match_load_court(int court_index);                            /* VA: 0x0045ba87 */
void match_free_players(void);
void match_handle_hotkeys(void);                                   /* VA: 0x00459645 (fixes BUG-02/06) */
void match_format_clock_hud(void);                                 /* VA: 0x0045e087 */
void match_format_serve_speed(void);                               /* VA: 0x0045e1f5 */
void match_score_and_announce(void);                               /* VA: 0x0045eef5 */
void match_clear_shot_input(void);
void match_prepare_next_point(void);
void match_update_and_render_frame(void);                          /* VA: 0x00460935 */
int  match_run_ticks(int max_ticks);                               /* VA: 0x0045a59b */

/* =========================================================================
 * ATP Season / Tournament & Binary Saves (src/game/tournament.c — TU19)
 * ========================================================================= */
void atp_season_init_new(const char *player_name, int difficulty); /* VA: 0x0044bdf0 */
int  atp_count_enrolled_tournaments(void);
int  atp_toggle_tournament_enroll(int tour_idx);                   /* VA: 0x0044c9c8 */
int  atp_player_in_tournament(int player, int t);                 /* VA: 0x0046708d */
int  atp_human_in_tournament(int t);
int  atp_confirm_schedule(void);                                   /* VA: 0x0046833d */
int  atp_find_opponent(void);                                      /* VA: 0x0044d130 */
int  atp_play_round(const uint8_t *human_games, const uint8_t *opponent_games, int sets); /* VA: 0x00467895 */
int  atp_advance_round(int human_won);                             /* native test helper */
void atp_award_tournament(int t);                                  /* VA: 0x00467ae4 */
int  atp_finish_tournament(void);                                  /* VA: 0x0044d4e5 */
void atp_recompute_rankings(void);                                 /* VA: 0x00466abc */
int  atp_get_human_rank(void);
int  save_write_svg_dab(const char *root, int slot, const MatchSaveRecord *record); /* VA: 0x004491b7 */
int  save_load_svg_dab(const char *root, int slot, MatchSaveRecord *record);        /* VA: 0x0044877a */
void score_sync_entities(void);
int  save_write_saison(const char *path);                          /* VA: 0x0044c46d */
int  save_load_saison(const char *path);                           /* VA: 0x0044c2be */
int  save_peek_saison(const char *path, char *name, size_t name_cap, int32_t *points); /* 0x0044bf77 rows */

/* =========================================================================
 * Menu Engine & 84 DGROUP Callbacks (src/game/menu.c — TU15 + TU19)
 * ========================================================================= */
void      timer_cb_28hz_menu_tick(void);                           /* VA: 0x0042ea8c */
int       menu_load_mnu_file(const char *path);                    /* VA: 0x0042d412 */
void      menu_free_system(void);
MenuPage *menu_get_page_ptr_by_name(const char *name);             /* VA: 0x004595df */
int       menu_navigate_to_page(const char *name);
MenuGadget *menu_find_gadget_by_id(const MenuPage *page, const char *gadget_id);
const MenuGadget *menu_keyboard_focus(void);
const char *menu_tournament_name(unsigned index);
int menu_get_volume(const MenuGadget *gadget);
int menu_set_volume_at_x(MenuGadget *gadget, int x);
int menu_slider_knob_left(const MenuGadget *gadget);
int menu_window_preset(const MenuGadget *gadget);
const char *menu_window_preset_label(const char *original_label);
void menu_sync_window_presets(int width, int height, int display_width, int display_height, int mode);
void menu_set_controls_path(const char *path);
int menu_key_capture_active(void);
void      menu_dispatch_gadget(MenuGadget *g);                     /* VA: 0x0042cd60 */
void      menu_tick_update(int mouse_x, int mouse_y, int mouse_click, int key_scancode); /* VA: 0x0042d868 */
int       menu_get_bound_handler_count(void);
int       menu_handler_is_bound(const char *gadget_id);
int       menu_start_court_session(AppState state, int court, int humans, int doubles, int difficulty);
MenuGadget *menu_find_gadget_by_name(const MenuPage *page, const char *name); /* VA: 0x0042e17f */

int menu_start_local_match(void);

/* Pause pages over a live match (menu_pause.c, 0x0045980d, 0x00448bd0..0x004491b7) */
MenuCallbackFn menu_pause_binding(const char *handler);
int  menu_pause_binding_count(void);
void menu_pause_set_save_dir(const char *dir);
int  menu_pause_open(void);
int  menu_pause_active(void);
void menu_pause_step(int mouse_x, int mouse_y, int mouse_click, int key_scancode);
void menu_pause_close(void);
int  menu_pause_add_shortcuts(void);

/* Season pages (menu_season.c, TU19 0x0044a75c..0x0044e311) */
MenuCallbackFn menu_season_binding(const char *handler);
int       menu_season_binding_count(void);
void      menu_season_clear(void);
void      menu_season_reset(void);                 /* P0Jouer 0x0044a8d3 */
int       menu_season_setup_active(void);          /* byte 0x008d3a24 */
void      menu_season_players_chosen(void);        /* 0x0044c934 */
void      menu_season_back_to_name(void);          /* P5Back 0x0044b276 */
void      menu_season_set_save_dir(const char *dir);
int       menu_season_editing_name(void);
int       menu_season_key(int scancode);           /* 0x0044c5c4 text entry */
void      menu_season_tick(void);
int       menu_season_schedule_locked(void);
int       menu_season_next_tournament(void);
void      menu_season_play_round(void);            /* TourGo 0x0044d638 */
void      menu_season_finish_match(int completed);
int32_t   atp_round_points(int tournament, int round_reached); /* 0x0047fc84 x 0x0047fc9c */
int32_t   atp_round_prize(int tournament, int round_reached);  /* 0x00480080 x 0x0047fca8 % */

/* =========================================================================
 * Main Loop & Headless Smoke Driver (src/game/main_loop.c — TU24)
 * ========================================================================= */
void rg_startup_playintro(void);                                   /* VA: 0x00466781 (skips intro) */
int  rg_app_init(const char *data_dir);                            /* VA: 0x00466448 */
void rg_app_step_input(int mouse_x, int mouse_y, int mouse_click, int key_scancode);
void rg_app_step_frame(void);
void rg_app_shutdown(void);
int  rg_run_headless_smoke(const char *data_dir, int match_ticks);

#endif /* RG_FUNCS_H */
