#ifndef RG_GLOBALS_H
#define RG_GLOBALS_H

#include "rg_types.h"

/* =========================================================================
 * 1. Initialized DGROUP Tables (0x0047c000..0x00485dff) — src/data/tables.c
 * ========================================================================= */
extern const int32_t  g_atp_schedule[RG_ATP_TOURNAMENT_COUNT];     /* VA: 0x0047fb40 */
extern const uint32_t g_atp_prize_money[RG_ATP_TOURNAMENT_COUNT];  /* VA: 0x00480080 */
extern const uint16_t g_atp_surface[RG_ATP_TOURNAMENT_COUNT];      /* VA: 0x004800c0 */
extern const uint16_t g_atp_category[RG_ATP_TOURNAMENT_COUNT];     /* VA: 0x004800e0 */
extern const int16_t  g_portrait_grid[30][2];                      /* VA: 0x004801dc */
extern const float    g_dir8_lut[24];                              /* VA: 0x0048026c */
extern const char     g_atp_countries[RG_ATP_TOURNAMENT_COUNT][30];/* VA: 0x0047fea0 */

/* =========================================================================
 * 2. Runtime LUTs (.bss, built by TU08 & TU21) — src/data/tables.c
 * ========================================================================= */
extern int32_t  g_sin_q16[RG_SINCOS_LUT_LEN];                      /* VA: 0x0059cba8 */
extern int32_t  g_cos_q16[RG_SINCOS_LUT_LEN];                      /* VA: 0x0069cca8 */
extern double   g_sin_f64[RG_SINCOS_LUT_LEN];                      /* VA: 0x006a9048 */
extern double   g_cos_f64[RG_SINCOS_LUT_LEN];                      /* VA: 0x00819ce8 */
extern int32_t  g_sin_deg_q16[RG_DEG_LUT_LEN];                     /* VA: 0x005c5f68 */
extern int32_t  g_cos_deg_q16[RG_DEG_LUT_LEN];                     /* VA: 0x005c6aa8 */
extern uint16_t g_gouraud_sqrt_lut[RG_GOURAUD_SQRT_LEN];           /* VA: 0x00583568 */
extern int32_t  g_invz_x[RG_INVZ_LUT_LEN];                         /* VA: 0x0066dba8 */
extern int32_t  g_invz_y[RG_INVZ_LUT_LEN];                         /* VA: 0x00681428 */
extern int32_t  g_sq_lut_storage[511];                             /* VA: 0x005a82a8 (-255..+255) */
extern int32_t  g_abs_lut_storage[8191];                           /* VA: 0x00694ca8 (-4095..+4095) */

/* Palette & shading LUTs */
extern uint8_t  g_vga_palette_6bit[256 * 3];                       /* VA: 0x0066d8a8 */
extern uint16_t g_palette_rgb555[256];                             /* VA: 0x00558350 */
extern uint8_t  g_palette_luma[256];                               /* VA: 0x00558550 */
extern uint8_t  g_palette_shade_lut[32][256];                      /* VA: 0x00550a40 */
extern uint8_t  g_palette_shade_lut_hi[32][256];                   /* VA: 0x00552a40 */

/* =========================================================================
 * 3. Z-Buckets, 3D Pipeline & AUTO2 Scratchpad — src/game/render_3d.c
 * ========================================================================= */
extern int16_t          g_zbuckets[RG_ZBUCKET_COUNT][RG_ZBUCKET_SLOTS]; /* VA: 0x00486010 */
extern ZBucketPrimitive g_zprims[RG_ZPRIM_MAX];                         /* VA: 0x0056aec8 */
extern SpriteEntity3D  *g_zprim_sprites[RG_ZPRIM_MAX];                  /* 64-bit safe billboard ptr */
extern uint16_t         g_zprim_count;                                  /* VA: 0x00a08a9e */

extern int32_t  g_screen_width;                                    /* VA: 0x00a075d8 */
extern int32_t  g_screen_height;                                   /* VA: 0x00a075d4 */
extern int32_t  g_screen_pitch;                                    /* VA: 0x00a075dc */
extern int32_t  g_half_screen_x;                                   /* VA: 0x00b4d038 */
extern int32_t  g_half_screen_y;                                   /* VA: 0x00b4d03c */
extern int32_t  g_lens_x;                                          /* VA: 0x00b399a8 */
extern int32_t  g_lens_y;                                          /* VA: 0x00b399ac */
extern int32_t  g_prev_lens_x;                                     /* VA: 0x00b399b0 */
extern int32_t  g_prev_lens_y;                                     /* VA: 0x00b399b4 */
extern int32_t  g_cam_pos_x;                                       /* VA: 0x00b399b8 */
extern int32_t  g_cam_pos_y;                                       /* VA: 0x00b399bc */
extern int32_t  g_cam_pos_z;                                       /* VA: 0x00b399c0 */
extern int32_t  g_cam_rot_y;                                       /* VA: 0x00b399cc (1/32 deg) */
extern int32_t  g_cam_rot_x;                                       /* VA: 0x00b399d0 (1/32 deg) */
extern int32_t  g_obj_rot_y;                                       /* VA: 0x00b399c4 */
extern int32_t  g_obj_rot_x;                                       /* VA: 0x00b399c8 */
extern int32_t  g_active_obj_x;                                    /* VA: 0x00a08aa0 */
extern int32_t  g_active_obj_y;                                    /* VA: 0x00a08aa4 */
extern int32_t  g_active_obj_z;                                    /* VA: 0x004801d8 (init 900) */
extern uint8_t *g_active_bod_payload;                              /* VA: 0x00a05b64 */
extern uint32_t g_active_tex_base;                                 /* VA: 0x00a05b68 */
extern uint8_t *g_active_a60_buf;                                  /* VA: 0x00a08ad4 */
extern int32_t  g_active_pose_angles_off;                          /* VA: 0x00a05b58 */
extern int32_t  g_active_pose_root_off;                            /* VA: 0x00a05b5c */
extern int32_t  g_active_pose_aux_off;                             /* VA: 0x00a05b60 */
extern int16_t  g_light_dir[3];                                    /* VA: 0x00a08a7a..0x00a08a7e */
extern int16_t  g_min_screen_y;                                    /* VA: 0x00b4d374 */
extern int16_t  g_min_screen_x;                                    /* VA: 0x00b4d378 */
extern uint16_t g_display_pixel_fmt;                               /* VA: 0x0047fad4 (0x22b=555, 0x235=565) */

/* SceneObject3D & SpriteEntity3D lists */
extern SceneObject3D  *g_scene3d_head;                             /* VA: 0x00a036fc */
extern SceneObject3D  *g_scene3d_tail;                             /* VA: 0x00a03700 */
extern SceneObject3D  *g_scene3d_cur;                              /* VA: 0x00a03704 */
extern SpriteEntity3D *g_sprite3d_cur;                             /* VA: 0x00b3b6f8 */
extern SpriteEntity3D *g_sprite3d_tail;                            /* VA: 0x00b3b6fc */
extern SpriteEntity3D *g_sprite3d_head;                            /* VA: 0x00b3b700 */
extern int32_t         g_sprite3d_count;                           /* VA: 0x00b3b704 */
extern SpriteBankNode *g_sprite_bank_head;                         /* VA: 0x00b3b6c0 */
extern SpriteBankNode *g_sprite_bank_ball;                         /* VA: 0x00b3b6e0 */
extern SpriteBankNode *g_sprite_bank_shadow;                       /* VA: 0x00b3b6ec */
extern SpriteBankNode *g_sprite_bank_viseur;                       /* VA: 0x00b3b6f0 */

/* Ball trajectory & player list (shared with camera, sprite3d, physics, AI) */
extern BallTrajPoint   g_ball_traj[RG_BALL_TRAJ_SAFE_LEN];         /* VA: 0x00557150 */
extern int32_t         g_ball_traj_idx;                            /* VA: 0x00a08b60 (high word = step*3) */
extern int16_t         g_ball_traj_count;                          /* VA: 0x00a08b60 (low word) */
extern int16_t         g_ball_pos_x;                               /* VA: 0x00a08b00 */
extern int16_t         g_ball_pos_y;                               /* VA: 0x00a08b02 */
extern int16_t         g_ball_pos_z;                               /* VA: 0x00a08b04 */
extern int16_t         g_ball_p0_x;                                /* VA: 0x00a08b0a */
extern int16_t         g_ball_p0_y;                                /* VA: 0x00a08b0c */
extern int16_t         g_ball_p0_z;                                /* VA: 0x00a08b0e */
extern int16_t         g_ball_vel_x;                               /* VA: 0x00a08b10 */
extern int16_t         g_ball_vel_y;                               /* VA: 0x00a08b12 */
extern int16_t         g_ball_vel_z;                               /* VA: 0x00a08b14 */
extern int16_t         g_ball_acc_x;                               /* VA: 0x00a08b16 */
extern int16_t         g_ball_acc_y;                               /* VA: 0x00a08b18 */
extern int16_t         g_ball_acc_z;                               /* VA: 0x00a08b1a */
extern int16_t         g_ball_spin_x;                              /* VA: 0x00a08b24 */
extern int16_t         g_ball_spin_z;                              /* VA: 0x00a08b26 */
extern int16_t         g_ball_target_x;                            /* VA: 0x00a08b28 */
extern int16_t         g_ball_target_y;                            /* VA: 0x00a08b2a */
extern int16_t         g_ball_target_z;                            /* VA: 0x00a08b2c */
extern int16_t         g_ball_net_x;                               /* VA: 0x00a08b2e */
extern int16_t         g_ball_net_y;                               /* VA: 0x00a08b30 */
extern int16_t         g_ball_net_z;                               /* VA: 0x00a08b32 */
extern int16_t         g_ball_net_step;                            /* VA: 0x00a08b34 */
extern int16_t         g_ball_net_cross_step;                      /* VA: 0x00a08b58 lo */
extern int16_t         g_ball_net_let_step;                        /* VA: 0x00a08b58 hi (-1 if none) */
extern int16_t         g_ball_bounce_step1;                        /* VA: 0x00a08ae4 */
extern int16_t         g_ball_bounce_step2;                        /* VA: 0x00a08ae6 */
extern int16_t         g_ball_flight_steps;                        /* VA: 0x00a07610 */
extern int16_t         g_ball_speed_kmh;                           /* VA: 0x00a08afc */
extern int32_t         g_ball_spin_mag;                            /* VA: 0x00a0879c */
extern int32_t         g_ball_spin_dir;                            /* VA: 0x00a087a0 */
extern int16_t         g_ball_spin_enabled;                        /* VA: 0x00b4c1d0 hi */
extern uint8_t         g_ball_is_drop_shot;                        /* VA: 0x00a064e8 */
extern uint8_t         g_ball_hidden_flag;                         /* VA: 0x00a08af8 */
extern uint8_t         g_ball_out_of_arena;                        /* VA: 0x00a08af9 */
extern uint8_t         g_ball_air_flag;                            /* VA: 0x00a08afa */
extern uint8_t         g_ball_bounce_count;                        /* VA: 0x00a08afb */
extern uint8_t         g_ball_out_flag;                            /* VA: 0x00a08afe lo */
extern uint8_t         g_ball_let_flag;                            /* VA: 0x00a08afe hi */
extern uint8_t         g_ball_net_cord_hit;                        /* VA: 0x00a07658 */
extern uint8_t         g_ball_let_fault_flag;                      /* VA: 0x00a07657 */
extern uint8_t         g_ball_net_adjust_flag;                     /* VA: 0x00a08937 */
extern uint8_t         g_ball_fault_flag;                          /* VA: 0x00a08940 */
extern uint8_t         g_ball_foot_fault_flag;                     /* VA: 0x00a08941 */
extern uint8_t         g_ball_body_hit_flag;                       /* VA: 0x00a08942 */
extern int16_t         g_last_dist3d;                              /* VA: 0x00b3aa42 */
extern int16_t         g_prev_traj_word_idx;                       /* VA: 0x00b3a250 */
extern uint8_t         g_bounced_this_tick;                        /* VA: 0x00b3a252 */
extern uint8_t         g_is_serve_phase;                           /* VA: 0x00b3a253 */
extern uint8_t         g_point_over_flag;                          /* VA: 0x00b3a245 */
extern uint8_t         g_all_players_ready;                        /* VA: 0x00b3a246 */
extern uint8_t         g_match_over_flag;                          /* VA: 0x00b39ae8 */
extern uint8_t         g_changeover_flag;                          /* VA: 0x00b39ae9 */
extern uint8_t         g_server_switch_flag;                       /* VA: 0x00b3a254 */
extern uint8_t         g_wall_bounce_mode;                         /* VA: 0x00b39ae2 */
extern uint8_t         g_is_serve_flight;                          /* VA: 0x00b3aa3c */
extern uint8_t         g_is_doubles;                               /* VA: 0x00b39e8d hi */
extern int16_t         g_sets_to_win;                              /* VA: 0x00b39e95 hi */
extern int16_t         g_difficulty_level;                         /* VA: 0x00b39e85 hi (0=Beg, 1=Am, 2=Pro) */
extern int32_t         g_match_clock_ticks;                        /* VA: 0x00b39a78 */
extern int16_t         g_aim_reticle_x;                            /* VA: 0x00a075b6 */
extern int16_t         g_aim_reticle_z;                            /* VA: 0x00a075b8 */
extern uint8_t         g_aim_reticle_on;                           /* VA: 0x00a075b4 bounce-aid marker shown */
extern int16_t         g_shot_power_delta;                         /* VA: 0x00b4c1d8 */
extern int16_t         g_shot_resolved_speed;                      /* VA: 0x00b4c1d4 */
extern CourtBounds     g_court;                                    /* VA: 0x00b39a48..0x00b39a73 */
extern TeamScoreState  g_score_team1;                              /* VA: 0x00b3aa58 */
extern TeamScoreState  g_score_team2;                              /* VA: 0x00b3aa68 */

extern PlayerListNode *g_player_list_head;                         /* VA: 0x00b399f4 */
extern PlayerListNode *g_team1_head;                               /* VA: 0x00b399fc */
extern PlayerListNode *g_team2_head;                               /* VA: 0x00b39a04 */
extern PlayerListNode *g_server_node;                              /* VA: 0x00b39a0c */
extern PlayerListNode *g_point_winner_node;                        /* VA: 0x00b39a10 */
extern PlayerListNode *g_point_loser_node;                         /* VA: 0x00b39a14 */
extern PlayerListNode *g_last_hitter_node;                         /* VA: 0x00b39a18 */
extern PlayerListNode *g_receiver_node;                            /* VA: 0x00b39a1c */
extern int16_t         g_split_cam_flag;                           /* VA: 0x00b39b14 */

/* Camera Engine globals — src/game/camera.c */
extern CamDatRecord *g_cam_dat_head;                               /* VA: 0x00b4c19c */
extern CamDatRecord *g_cam_ral_dat_head;                           /* VA: 0x00b4c1a8 */
extern CamDatRecord *g_cam_demo_dat_head;                          /* VA: 0x00b4c1b4 */
extern CameraDef    *g_cam_list_head;                              /* VA: 0x00a0876c */
extern CameraDef    *g_cam_list_tail;                              /* VA: 0x00a08770 */
extern CameraDef    *g_camera_state;                               /* VA: 0x00a08778 */
extern CameraDef    *g_cam_ral_head;                               /* VA: 0x00a0877c */
extern CameraDef    *g_cam_ral_tail;                               /* VA: 0x00a08780 */
extern int16_t       g_cam_ral_count;                              /* VA: 0x00a08784 */
extern CameraDef    *g_cam_demo_head;                              /* VA: 0x00a08788 */
extern CameraDef    *g_cam_demo_tail;                              /* VA: 0x00a0878c */
extern int16_t       g_cam_demo_count;                             /* VA: 0x00a08790 */
extern int16_t       g_lookat_pitch;                               /* VA: 0x00a08a98 */
extern int16_t       g_lookat_yaw;                                 /* VA: 0x00a08a9a */
extern int16_t       g_lookat_roll;                                /* VA: 0x00a08a9c */
extern uint8_t       g_cam_move_step;                              /* VA: 0x00b4c0ba */
extern uint8_t       g_cam_rot_step;                               /* VA: 0x00b4c0bb */
extern uint8_t       g_cam_target_suppress_flag;                   /* VA: 0x00b399a4 */

/* Controls globals — src/game/controls.c */
extern ControlDevice g_control_devices[4];                         /* VA: 0x00b4c348 (stride 0x7a) */
extern int16_t       g_player_device[4];                           /* VA: 0x00b4c338..0x00b4c33f */
extern int16_t       g_joystick_count;
/* Native: match HUD 0 = full, 1 = compact, 2 = hidden; camera view chosen with F5 (0 = broadcast). */
extern int32_t       g_hud_mode;
extern int g_fine_aim;
extern int32_t       g_camera_preset;                             /* VA: 0x00a07690 (word of 0x00a0768e) */
extern uint8_t       g_dinput_keys[256];                           /* VA: 0x00a08820 */
extern uint8_t g_dinput_pressed[256];
extern GamepadInput  g_gamepad_input[2];

/* Game directory paths & asset configs */
extern char           g_game_dirs[RG_GAME_DIR_COUNT][128];         /* VA: 0x00a05bf0 */
extern uint8_t        g_base_a60_bufs[3][40000];                   /* VA: 0x008d4426 */
extern double         g_target_sim_fps;                            /* VA: 0x0048462c */
extern DiversConfig   g_divers_cfg;
extern InterfConfig   g_interf_cfg;
extern int16_t        g_control_curve[4][30];                      /* VA: 0x00a08976 (stride 0x3c) */
extern LevelsIaConfig g_levels_ia_cfg;
extern TextesTable    g_textes_table;
extern ModeJeuDisk    g_modejeu_disk;                              /* VA: 0x00b39afe */
extern int32_t        g_nbims_fps[2];
extern float          g_nbims_step[2];
extern SFX            g_sfx_table[RG_SFX_TABLE_MAX];               /* VA: 0x00a01510 */

/* Audio, Net & Match/Replay globals (Phase 4B) */
extern int32_t g_audio_master_vol;                                 /* VA: 0x0048010c */
extern int32_t g_audio_sfx_vol;
extern int32_t g_audio_crowd_vol;
extern int g_audio_muted;
extern int32_t g_audio_umpire_vol;
extern int32_t g_audio_music_vol;
extern int32_t g_audio_soundcard_ok;                               /* VA: 0x009e1124 */
extern int32_t g_audio_enabled;                                    /* VA: 0x009e1122 */
extern int32_t g_audio_num_channels;                               /* VA: 0x009e1150 */
extern int32_t g_redbook_open;                                     /* VA: 0x009e111c */
extern int32_t g_redbook_cur_track;
extern int32_t g_cooldown_timers[4];                               /* VA: 0x00987cc4..0x00987cd0 */
extern int16_t g_last_scancode;                                    /* VA: 0x009d804a */
extern uint8_t g_last_hit_sfx_id;                                  /* 0x00462efe replay SFX slot */
extern float   g_last_hit_sfx_vol;                                 /* 0x00462efe speed-scaled volume (0..1) */
extern int32_t g_net_active_mode;
extern int32_t g_net_is_host;
extern uint8_t g_match_paused;
extern uint8_t g_match_exit_requested;
extern uint8_t g_replay_active;
extern uint8_t g_replay_wrapped;                                   /* VA: 0x00b399a3 */
extern uint8_t g_replay_slow_mode;                                 /* VA: 0x00b399a2 */
extern int16_t g_replay_write_idx;                                 /* VA: 0x00b39994 */
extern float   g_replay_cursor_f;                                  /* VA: 0x00b39998 */
extern float   g_replay_speed_step;                                /* VA: 0x00b3999c */
extern uint8_t g_hud_point_cue;
extern char    g_hud_clock_str[16];
extern char    g_hud_serve_speed_str[24];
extern int32_t g_match_frames_rendered;
extern int32_t g_match_points_played;

/* Menu Engine, ATP Career & Main Loop globals (Phase 4C) */
extern MenuSystem        g_menu_system;
extern MenuPage         *g_menu_active_page;                       /* VA: 0x00a03afc */
extern MenuGadget       *g_menu_active_gadget;                     /* VA: 0x00a03b08 */
extern int32_t           g_menu_tick_ready;                        /* VA: 0x009d7d24 */
extern int32_t           g_menu_frame_counter;                     /* VA: 0x00b39a80 */
extern int32_t           g_in_season_mode;                         /* VA: 0x008d3a24 */
extern int32_t           g_menu_selected_gender;                   /* 0=Men, 1=Women */
extern int32_t           g_menu_selected_camera;                   /* .mnu item order: 0=Joueur 1, 1=Joueur 2, 2=Fixe */
extern int32_t           g_menu_selected_humans;                   /* 1..4 */
extern int32_t           g_menu_selected_court_idx;
extern int32_t           g_menu_selected_player_idx;
extern int32_t           g_menu_rebound_aid;                       /* P7AideRebondYN */
extern AppState          g_app_state;
extern TournamentBracketRT g_atp_brackets[RG_ATP_TOURNAMENT_COUNT];  /* VA: 0x009d80a2 */
extern SeasonPlayerRT      g_season_players[RG_SEASON_PLAYER_COUNT]; /* VA: 0x009de058 */
extern int32_t           g_atp_ranking_order[RG_SEASON_PLAYER_COUNT]; /* VA: 0x009df764 */
extern int32_t           g_season_calendar_pos;                    /* VA: 0x009df82c */
extern int32_t           g_current_tournament_idx;                 /* g_atp_schedule[calendar pos] */
extern int32_t           g_current_round;                          /* VA: 0x009df830 */
extern int32_t           g_next_opponent_id;                       /* VA: 0x009df834 */
extern int32_t           g_season_difficulty;                      /* VA: 0x009df960 */

#endif /* RG_GLOBALS_H */
