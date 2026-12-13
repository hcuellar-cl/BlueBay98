#ifndef RG_TYPES_H
#define RG_TYPES_H

#include <stddef.h>
#include <stdint.h>

/* Portable static assertion (C11 _Static_assert on ARM64 clang, C89 fallback for Watcom) */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define RG_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#else
#define RG_SA_CAT2(a, b) a##b
#define RG_SA_CAT(a, b) RG_SA_CAT2(a, b)
#define RG_STATIC_ASSERT(cond, msg) typedef char RG_SA_CAT(rg_static_assert_, __LINE__)[(cond) ? 1 : -1]
#endif

/* 32-bit pointer slot matching Watcom 10.5 i386 ABI (-zp1) */
typedef uint32_t rg_ptr32_t;

/* Constants verified in Full CD rg983dfx.exe */
#define RG_ZBUCKET_COUNT        1600  /* 0x640 buckets in g_zbuckets[1600][256] (0x00486010) */
#define RG_ZBUCKET_SLOTS        256   /* 0x100 int16_t entries per bucket (slot 0 = byte count) */
#define RG_ZBUCKET_ACTIVE_TOP   1200  /* Glide renders 1,190 (0x4a6) buckets from 1200 down to 11 */
#define RG_ZBUCKET_ACTIVE_COUNT 1190
#define RG_ZPRIM_MAX            3125  /* g_zprims[3125] at 0x0056aec8 (100,000 B) */
#define RG_SINCOS_LUT_LEN       11520 /* 0x2d00 entries: -180..+180 deg at 1/32 deg resolution */
#define RG_SINCOS_ZERO_IDX      5760  /* 0x1680 = 0 degrees */
#define RG_DEG_LUT_LEN          360   /* 0x168 entries: -180..+179 deg at 1 deg resolution */
#define RG_GOURAUD_SQRT_LEN     50000 /* 0xc350 uint16_t entries at 0x00583568 (100,000 B) */
#define RG_INVZ_LUT_LEN         20000 /* 0x4e20 int32_t entries at 0x0066dba8 & 0x00681428 */
#define RG_BALL_TRAJ_ORIG_LEN   768   /* 0x300 steps at 0x00557150 (BUG-13: loop reads up to 960) */
#define RG_BALL_TRAJ_SAFE_LEN   960   /* Safe 960-step buffer preventing BUG-13 OOB read */
#define RG_REPLAY_FRAMES        800   /* g_replay_buf[800] at 0x00a08b70 */
#define RG_A60_BONE_COUNT       19    /* 0x13 bones in all 62 player .BOD and 92 .A60/.ANG files */
#define RG_BOD_WELD_SENTINEL    9999  /* 0x270f welded seam vertex sentinel in .BOD */
#define RG_GAME_DIR_COUNT       13    /* char g_game_dirs[13][128] at 0x00a05bf0 */
#define RG_ATP_TOURNAMENT_COUNT 16
#define RG_LOCAL_COURT_COUNT 19
#define RG_ATP_MAX_ENROLL 10 /* Manuel.pdf p.16 */
#define RG_ATP_HUMAN_SLOT 49 /* VA: 0x009df6ee (slot #49 of 50) */
#define RG_SEASON_PLAYER_COUNT  50
#define RG_MAX_SFX_CHANNELS     8
#define RG_SFX_TABLE_MAX        128
#define RG_REPLAY_SILENT UINT8_MAX

/* =========================================================================
 * 1. Exact Watcom 10.5 (-zp1) 32-bit Packed Binary & ABI Structs
 * ========================================================================= */
#pragma pack(push, 1)

/* 3.1 ZBucketPrimitive (sizeof == 0x20 = 32 B; 0x0056aec8) */
typedef struct ZBucketPrimitive {
    int16_t  x0, y0;          /* +0x00: screen v0 (or sprite pool index when mode == 8) */
    int16_t  x1, y1;          /* +0x04: screen v1 */
    int16_t  x2, y2;          /* +0x08: screen v2 */
    uint32_t tex_base;        /* +0x0c: Glide TMU texture base (aligned 0x10000/0x20000) */
    uint16_t uv0;             /* +0x10: low byte u0, high byte v0 */
    uint16_t shade0;          /* +0x12: Gouraud intensity v0 (0..127) */
    uint16_t uv1;             /* +0x14: low byte u1, high byte v1 */
    uint16_t shade1;          /* +0x16: Gouraud intensity v1 */
    uint16_t uv2;             /* +0x18: low byte u2, high byte v2 */
    uint16_t shade2;          /* +0x1a: Gouraud intensity v2 */
    uint32_t material_flags;  /* +0x1c: byte 0 = mode (0..8), byte 1 = tex page bitmask */
} ZBucketPrimitive;

/* BallTrajPoint (sizeof == 0x06 = 6 B; 0x00557150) */
typedef struct BallTrajPoint {
    int16_t x;
    int16_t y;
    int16_t z;
} BallTrajPoint;

/* 3.2 SceneObject3D_ABI32 (sizeof == 0x02EA = 746 B; 0x0042eabd) */
typedef struct SceneObject3D_ABI32 {
    int32_t    x, y, z;            /* +0x00..+0x0b */
    int32_t    rot_x, rot_y;       /* +0x0c..+0x13 */
    uint8_t    pad_14[4];          /* +0x14..+0x17 */
    int16_t    is_static;          /* +0x18..+0x19 */
    int16_t    cull_visible;       /* +0x1a..+0x1b */
    uint8_t    pad_1c[11];         /* +0x1c..+0x26 */
    rg_ptr32_t bod_payload;        /* +0x27..+0x2a */
    rg_ptr32_t a60_anim_ptr;       /* +0x2b..+0x2e */
    int32_t    pose_offsets[3];    /* +0x2f..+0x3a: angles_off, root_off, aux_off */
    uint32_t   tex_atlas_base;     /* +0x3b..+0x3e */
    uint8_t    pad_3f[4];          /* +0x3f..+0x42 */
    int32_t    bbox_minmax[4];     /* +0x43..+0x52 */
    int32_t    prev_bbox[4];       /* +0x53..+0x62 */
    int32_t    dirty_bbox[4];      /* +0x63..+0x72 */
    uint32_t   tex_size;           /* +0x73..+0x76 */
    uint32_t   aux_77;             /* +0x77..+0x7a */
    uint8_t    pad_7b[0x266];      /* +0x7b..+0x2e0 */
    uint8_t    visible;            /* +0x2e1 */
    rg_ptr32_t prev;               /* +0x2e2..+0x2e5 */
    rg_ptr32_t next;               /* +0x2e6..+0x2e9 */
} SceneObject3D_ABI32;

/* 3.3 SpriteEntity3D_ABI32 (sizeof == 0x009E = 158 B; 0x0046ca77) */
typedef struct SpriteEntity3D_ABI32 {
    int16_t    x, y, z;            /* +0x00..+0x05 */
    uint8_t    pad_06[8];          /* +0x06..+0x0d */
    int16_t    rect_x, rect_y;     /* +0x0e..+0x11 */
    int16_t    off_x, off_y;       /* +0x12..+0x15 */
    int16_t    dim_w, dim_h;       /* +0x16..+0x19 */
    int16_t    step_x, step_y;     /* +0x1a..+0x1d */
    int32_t    scale_x;            /* +0x1e..+0x21 (fixed 16.16, init 0x10000) */
    int32_t    scale_y;            /* +0x22..+0x25 (fixed 16.16, init 0x10000) */
    rg_ptr32_t cur_frame_ptr;      /* +0x26..+0x29 */
    uint8_t    flag_2a;            /* +0x2a */
    uint8_t    flag_2b;            /* +0x2b */
    uint8_t    state;              /* +0x2c: 0=init, 1=active, 2=free */
    rg_ptr32_t spr_bank_ptr;       /* +0x2d..+0x30 */
    uint8_t    pad_31[20];         /* +0x31..+0x44 */
    rg_ptr32_t owned_buf;          /* +0x45..+0x48 */
    uint8_t    is_shared;          /* +0x49 */
    uint16_t   frame_count;        /* +0x4a..+0x4b */
    uint16_t   cur_frame_idx;      /* +0x4c..+0x4d */
    uint16_t   prev_frame_idx;     /* +0x4e..+0x4f */
    float      anim_accum;         /* +0x50..+0x53 */
    uint8_t    pad_54[2];          /* +0x54..+0x55 */
    float      anim_speed;         /* +0x56..+0x59 (init 1.0f) */
    uint8_t    loop_flag;          /* +0x5a */
    uint8_t    visible;            /* +0x5b */
    uint8_t    pad_5c[46];         /* +0x5c..+0x89 */
    rg_ptr32_t fn_init;            /* +0x8a..+0x8d */
    rg_ptr32_t fn_update;          /* +0x8e..+0x91 */
    rg_ptr32_t fn_free;            /* +0x92..+0x95 */
    rg_ptr32_t prev;               /* +0x96..+0x99 */
    rg_ptr32_t next;               /* +0x9a..+0x9d */
} SpriteEntity3D_ABI32;

/* 3.4 PlayerListNode_ABI32 (0x14), PlayerExtra_ABI32 (0x0BCA), PlayerEntity_ABI32 (0x50F5) */
typedef struct PlayerListNode_ABI32 {
    rg_ptr32_t entity;             /* +0x00 */
    rg_ptr32_t aux_a;              /* +0x04 */
    rg_ptr32_t aux_b;              /* +0x08 */
    rg_ptr32_t next;               /* +0x0c */
    rg_ptr32_t prev;               /* +0x10 */
} PlayerListNode_ABI32;

typedef struct PlayerExtra_ABI32 {
    uint8_t raw[0x0BCA];
} PlayerExtra_ABI32;

typedef struct PlayerEntity_ABI32 {
    rg_ptr32_t extra;              /* +0x0000 */
    uint8_t    pad_0004[0x77];     /* +0x0004..+0x007a */
    int16_t    pos_heading[5];     /* +0x007b..+0x0084: x, y, z, heading, vel */
    uint8_t    pad_0085[0x0c];     /* +0x0085..+0x0090 */
    rg_ptr32_t anim_cur;           /* +0x0091 */
    rg_ptr32_t anim_next;          /* +0x0095 */
    uint8_t    pad_0099[0x5a5];    /* +0x0099..+0x063d */
    int32_t    anim_frame;         /* +0x063e */
    int32_t    anim_timer;         /* +0x0642 */
    uint8_t    pad_0646[0x36f3];   /* +0x0646..+0x3d38 */
    uint8_t    role_flags[8];      /* +0x3d39..+0x3d40 */
    uint8_t    pad_3d41[0x82];     /* +0x3d41..+0x3dc2 */
    rg_ptr32_t ai_level_ptr;       /* +0x3dc3 */
    uint8_t    pad_3dc7[6];        /* +0x3dc7..+0x3dcc */
    int16_t    key_scancodes[6];   /* +0x3dcd..+0x3dd8 */
    uint8_t    input_mask;         /* +0x3dd9 */
    uint8_t    score_state[6];     /* +0x3dda..+0x3ddf */
    uint8_t    pad_3de0[0x1051];   /* +0x3de0..+0x4e30 */
    rg_ptr32_t fn_init;            /* +0x4e31 */
    rg_ptr32_t fn_update;          /* +0x4e35 */
    rg_ptr32_t fn_post;            /* +0x4e39 */
    uint8_t    pad_4e3d[3];        /* +0x4e3d..+0x4e3f */
    rg_ptr32_t mesh_obj;           /* +0x4e40 */
    uint8_t    pad_4e44[0x2b0];    /* +0x4e44..+0x50f3 */
    uint8_t    tail_flag;          /* +0x50f4 */
} PlayerEntity_ABI32;

/* 3.5 CameraDef_ABI32 (0x00DB = 219 B) & CamDatRecord_ABI32 (0x0068 = 104 B) */
typedef struct CamDatRecord_ABI32 {
    char       name[30];           /* +0x00..+0x1d */
    int32_t    pos_x, pos_y, pos_z;/* +0x1e..+0x29 */
    int16_t    lens_x, lens_y;     /* +0x2a..+0x2d */
    int16_t    rot_x, rot_y;       /* +0x2e..+0x31 */
    int16_t    court_switch;       /* +0x32..+0x33 */
    uint8_t    fixed_flag;         /* +0x34 */
    int32_t    pos_type;           /* +0x35..+0x38 */
    int32_t    target_type;        /* +0x39..+0x3c */
    int32_t    target_x;           /* +0x3d..+0x40 */
    int32_t    target_y;           /* +0x41..+0x44 */
    int32_t    target_z;           /* +0x45..+0x48 */
    int16_t    smooth;             /* +0x49..+0x4a */
    float      param_f1;           /* +0x4b..+0x4e */
    float      param_f2;           /* +0x4f..+0x52 */
    float      param_f3;           /* +0x53..+0x56 */
    float      param_f4;           /* +0x57..+0x5a */
    float      ratio;              /* +0x5b..+0x5e */
    uint8_t    lock_court;         /* +0x5f */
    rg_ptr32_t next;               /* +0x60..+0x63 */
    rg_ptr32_t prev;               /* +0x64..+0x67 */
} CamDatRecord_ABI32;

typedef struct CameraDef_ABI32 {
    char       name[31];           /* +0x00..+0x1e */
    int32_t    base_x, base_y, base_z; /* +0x1f..+0x2a */
    int16_t    base_lens_x, base_lens_y; /* +0x2b..+0x2e */
    int16_t    base_rot_x, base_rot_y; /* +0x2f..+0x32 */
    uint8_t    pad_33[2];          /* +0x33..+0x34 */
    int16_t    mode_35;            /* +0x35..+0x36 */
    int16_t    court_switch;       /* +0x37..+0x38 */
    uint8_t    fixed_flag;         /* +0x39 */
    int32_t    pos_type;           /* +0x3a..+0x3d */
    int32_t    target_type;        /* +0x3e..+0x41 */
    int32_t    target_x, target_y, target_z; /* +0x42..+0x4d */
    int16_t    smooth;             /* +0x4e..+0x4f */
    float      param_f1, param_f2, param_f3, param_f4; /* +0x50..+0x5f */
    uint8_t    lock_court;         /* +0x60 */
    uint8_t    pad_61;             /* +0x61 */
    float      ratio;              /* +0x62..+0x65 */
    uint8_t    state;              /* +0x66: 1=init, 2=active, 3=switch_next */
    int32_t    cur_x, cur_y, cur_z;/* +0x67..+0x72 */
    int16_t    cur_lens_x, cur_lens_y; /* +0x73..+0x76 */
    int16_t    cur_rot_x, cur_rot_y;   /* +0x77..+0x7a */
    int16_t    aux_7b, aux_7d;     /* +0x7b..+0x7e */
    uint8_t    cur_fixed;          /* +0x7f */
    uint8_t    cur_lock_court;     /* +0x80 */
    uint8_t    pad_81[7];          /* +0x81..+0x87 */
    float      cur_ratio;          /* +0x88..+0x8b */
    uint8_t    track_player_flag;  /* +0x8c */
    rg_ptr32_t target_player_node; /* +0x8d..+0x90 */
    uint8_t    pad_91[2];          /* +0x91..+0x92 */
    int32_t    rt_pos_type;        /* +0x93..+0x96 */
    int32_t    rt_target_type;     /* +0x97..+0x9a */
    int32_t    rt_tx, rt_ty, rt_tz;/* +0x9b..+0xa6 */
    int16_t    rt_smooth;          /* +0xa7..+0xa8 */
    float      rt_f1, rt_f2, rt_f3, rt_f4; /* +0xa9..+0xb8 */
    rg_ptr32_t on_init;            /* +0xb9..+0xbc */
    rg_ptr32_t on_update;          /* +0xbd..+0xc0 */
    rg_ptr32_t on_free;            /* +0xc1..+0xc4 */
    rg_ptr32_t next;               /* +0xc5..+0xc8 */
    rg_ptr32_t prev;               /* +0xc9..+0xcc */
    uint8_t    pad_cd[14];         /* +0xcd..+0xda */
} CameraDef_ABI32;

/* 3.6 Menu Engine Structs: MenuItemNode (0x48), MenuPage (0xF0), MenuGadget (0x13E), MenuCallbackBinding (0x2C) */
typedef struct MenuItemNode_ABI32 {
    char       text[64];           /* +0x00..+0x3f */
    rg_ptr32_t next;               /* +0x40..+0x43 */
    rg_ptr32_t prev;               /* +0x44..+0x47 */
} MenuItemNode_ABI32;

typedef struct MenuPage_ABI32 {
    char       page_name[20];      /* +0x00..+0x13 */
    uint32_t   page_flags[3];      /* +0x14..+0x1f */
    char       font_bank[32];      /* +0x20..+0x3f */
    char       background_pcx[128];/* +0x40..+0xbf */
    uint32_t   num_gadgets;        /* +0xc0..+0xc3 */
    rg_ptr32_t first_gadget;       /* +0xc4..+0xc7 */
    rg_ptr32_t active_gadget;      /* +0xc8..+0xcb */
    rg_ptr32_t hover_gadget;       /* +0xcc..+0xcf */
    uint8_t    pad_d0[24];         /* +0xd0..+0xe7 */
    rg_ptr32_t next;               /* +0xe8..+0xeb */
    rg_ptr32_t prev;               /* +0xec..+0xef */
} MenuPage_ABI32;

typedef struct MenuGadget_ABI32 {
    int16_t    x, y, w, h;         /* +0x00..+0x07 */
    uint32_t   type;               /* +0x08..+0x0b */
    uint8_t    pad_0c[24];         /* +0x0c..+0x23 */
    float      scale;              /* +0x24..+0x27 */
    uint8_t    pad_28[24];         /* +0x28..+0x3f */
    uint8_t    state_a, state_b;   /* +0x40..+0x41 */
    uint8_t    pad_42[0x9e];       /* +0x42..+0xdf */
    MenuItemNode_ABI32 head_item;  /* +0xe0..+0x127 */
    rg_ptr32_t selected_item;      /* +0x128..+0x12b */
    uint8_t    pad_12c[8];         /* +0x12c..+0x133 */
    rg_ptr32_t next;               /* +0x134..+0x137 */
    rg_ptr32_t prev;               /* +0x138..+0x13b */
    int16_t    sentinel_13c;       /* +0x13c..+0x13d (init -1) */
} MenuGadget_ABI32;

typedef struct MenuCallbackBinding_ABI32 {
    char       gadget_id[20];      /* +0x00..+0x13 */
    char       handler_name[20];   /* +0x14..+0x27 */
    rg_ptr32_t handler;            /* +0x28..+0x2b */
} MenuCallbackBinding_ABI32;

/* 3.7 MatchContext (MODEJEU = 0x073B = 1,851 B) & PlayerSlot (0x56 = 86 B) */
typedef struct PlayerSlot_ABI32 {
    uint8_t    is_human;           /* +0x00 */
    uint8_t    court_side;         /* +0x01 */
    uint8_t    team_id;            /* +0x02 */
    uint8_t    slot_flags[3];      /* +0x03..+0x05 */
    uint8_t    input_device;       /* +0x06 */
    char       dat_file[15];       /* +0x07..+0x15 */
    char       display_name[30];   /* +0x16..+0x33 */
    char       short_name[30];     /* +0x34..+0x51 */
    rg_ptr32_t node;               /* +0x52..+0x55 */
} PlayerSlot_ABI32;

typedef struct ModeJeuDisk {
    uint8_t          header_flags[0x1c]; /* +0x000..+0x01b */
    PlayerSlot_ABI32 slots[10];          /* +0x01c..+0x377 (10 * 0x56 = 0x35c) */
    uint8_t          mid_378[0x13];      /* +0x378..+0x38a */
    uint8_t          rules_38b[0x28];    /* +0x38b..+0x3b2 */
    uint8_t          tail_3b3[0x366];    /* +0x3b3..+0x718 */
    char             tournament_name[34];/* +0x719..+0x73a */
} ModeJeuDisk;

/* 3.8 ATP TournamentBracket (0x5FE = 1,534 B) & SeasonPlayer (0x76 = 118 B) */
typedef struct TournamentBracket {
    int32_t r16[32];               /* +0x00..+0x7f */
    int32_t r8[16];                /* +0x80..+0xbf */
    int32_t r4[8];                 /* +0xc0..+0xdf */
    int32_t r2[4];                 /* +0xe0..+0xef */
    int32_t final_pair[2];         /* +0xf0..+0xf7 */
    uint8_t match_records[0x506];  /* +0xf8..+0x5fd */
} TournamentBracket;

typedef struct SeasonPlayer {
    char     name[30];             /* +0x00..+0x1d */
    int32_t  rank;                 /* +0x1e..+0x21 */
    int32_t  atp_points;           /* +0x22..+0x25 */
    int32_t  stat_a;               /* +0x26..+0x29 */
    int32_t  stat_b;               /* +0x2a..+0x2d */
    uint32_t prize_money;          /* +0x2e..+0x31 */
    uint8_t  tournaments[0x44];    /* +0x32..+0x75 */
} SeasonPlayer;

/* 3.9 ReplayFrame_ABI32 (sizeof == 0x0619 = 1,561 B; 0x00a08b70) */
typedef struct ReplayFrame_ABI32 {
    uint8_t             cam_header[18];  /* +0x000..+0x011 */
    rg_ptr32_t          cur_obj;         /* +0x012..+0x015 */
    rg_ptr32_t          head_obj;        /* +0x016..+0x019 */
    SceneObject3D_ABI32 obj_a;           /* +0x01a..+0x303 */
    SceneObject3D_ABI32 obj_b;           /* +0x304..+0x5ed */
    uint8_t             aux_state[12];   /* +0x5ee..+0x5f9 */
    rg_ptr32_t          sprite_list;     /* +0x5fa..+0x5fd */
    int16_t             ball_x;          /* +0x5fe..+0x5ff */
    int16_t             ball_y;          /* +0x600..+0x601 */
    int16_t             ball_z;          /* +0x602..+0x603 */
    uint8_t             pad_604[15];     /* +0x604..+0x612 */
    uint8_t             sfx_trigger;     /* +0x613 */
    uint8_t             sfx_id;          /* +0x614 */
    float               sfx_param;       /* +0x615..+0x618 */
} ReplayFrame_ABI32;

/* 3.10 Audio (SOUND.H), Controls & Asset Binary Structs */
typedef struct WavFmtHeader {
    int16_t  wFormatTag;
    int16_t  wChannels;
    int32_t  dwSamplesPerSec;
    int32_t  dwAvgSample;
    int16_t  wBlockAlign;
    int16_t  wBitsPerSample;
    uint16_t wAlign;
} WavFmtHeader;

typedef struct SFX_ABI32 {
    char       name[100];          /* +0x00..+0x63 */
    rg_ptr32_t adr;                /* +0x64..+0x67 */
    int32_t    len;                /* +0x68..+0x6b */
    int32_t    freq;               /* +0x6c..+0x6f */
    int32_t    loop_count;         /* +0x70..+0x73 */
    int32_t    volume;             /* +0x74..+0x77 */
    int32_t    depth;              /* +0x78..+0x7b */
    int32_t    type;               /* +0x7c..+0x7f */
} SFX_ABI32;

typedef struct ControlKeyBind {
    int16_t scancode;              /* +0x00..+0x01 */
    char    label[16];             /* +0x02..+0x11 */
} ControlKeyBind;

typedef struct ControlDevice {
    uint8_t        type;           /* +0x00: 0=PAD1, 1=PAD2, 2=KBD1, 3=KBD2 */
    uint8_t        enabled;        /* +0x01: 0=disabled (9999), 1=enabled */
    int16_t        pad_vals[6];    /* +0x02..+0x0d: x_min, x_max, y_min, y_max, btn1, btn2 */
    ControlKeyBind kbd_left;       /* +0x0e..+0x1f */
    ControlKeyBind kbd_right;      /* +0x20..+0x31 */
    ControlKeyBind kbd_up;         /* +0x32..+0x43 */
    ControlKeyBind kbd_down;       /* +0x44..+0x55 */
    ControlKeyBind kbd_btn1;       /* +0x56..+0x67 */
    ControlKeyBind kbd_btn2;       /* +0x68..+0x79 */
} ControlDevice;

typedef struct {
    uint8_t directions; /* right, left, up, down in bits 0–3 */
    uint8_t lift;
    uint8_t slice;
} GamepadInput;

/* Asset On-Disk Binary Headers */
typedef struct PcxHeader {
    uint8_t  manufacturer;         /* 0x00: 0x0A */
    uint8_t  version;              /* 0x01: 0x05 */
    uint8_t  encoding;             /* 0x02: 0x01 (RLE) */
    uint8_t  bits_per_pixel;       /* 0x03: 8 */
    uint16_t xmin, ymin, xmax, ymax;/* 0x04..0x0b */
    uint16_t hdpi, vdpi;           /* 0x0c..0x0f */
    uint8_t  ega_palette[48];      /* 0x10..0x3f */
    uint8_t  reserved;             /* 0x40 */
    uint8_t  num_planes;           /* 0x41: 1 or 3 */
    uint16_t bytes_per_line;       /* 0x42 */
    uint16_t palette_info;         /* 0x44 */
    uint16_t h_screen_size;        /* 0x46 */
    uint16_t v_screen_size;        /* 0x48 */
    uint8_t  padding[54];          /* 0x4a..0x7f */
} PcxHeader;

typedef struct BnkHeader {
    char     bank_name[32];        /* 0x000..0x01f */
    char     source_path[256];     /* 0x020..0x11f */
    uint16_t flags;                /* 0x120..0x121 */
    uint16_t chroma_key;           /* 0x122..0x123 */
    uint16_t sheet_width;          /* 0x124..0x125 */
    uint16_t sheet_height;         /* 0x126..0x127 */
    uint16_t sprite_count;         /* 0x128..0x129 */
} BnkHeader;

typedef struct BnkSpriteHeader {
    uint16_t record_words;         /* +0x00: width * height + 10 */
    uint16_t src_x1, src_y1;       /* +0x02..+0x05 */
    uint16_t src_x2, src_y2;       /* +0x06..+0x09 */
    uint16_t width, height;        /* +0x0a..+0x0d */
    uint16_t scale_x, scale_y;     /* +0x0e..+0x11 */
    uint16_t chroma_key;           /* +0x12..+0x13 */
} BnkSpriteHeader;

typedef struct BodPartHeader {
    uint32_t next_part_off;        /* +0x00 */
    int32_t  parent_part_off;      /* +0x04 (-1 for root) */
    int32_t  pivot_x;              /* +0x08 */
    int32_t  pivot_y;              /* +0x0c */
    int32_t  pivot_z;              /* +0x10 */
    int32_t  runtime_world_pos[3]; /* +0x14..+0x1f */
    int32_t  runtime_screen_pos[2];/* +0x20..+0x27 */
    uint32_t num_vertices;         /* +0x28 */
    uint32_t num_triangles;        /* +0x2c */
    uint32_t triangles_off;        /* +0x30 */
} BodPartHeader;

typedef struct BodVertex {
    int32_t  x, y, z;              /* +0x00..+0x0b (x == 9999 => welded seam) */
    int32_t  runtime_cam_pos[3];   /* +0x0c..+0x17 */
    int32_t  runtime_screen_xy[2]; /* +0x18..+0x1f */
    uint8_t  pad0;                 /* +0x20 */
    int8_t   nz, ny, nx;           /* +0x21..+0x23 */
    int16_t  runtime_shade;        /* +0x24..+0x25 */
    uint16_t pad1;                 /* +0x26..+0x27 */
} BodVertex;

typedef struct BodTriangle {
    int32_t  v0_off;               /* +0x00 */
    int32_t  v1_off;               /* +0x04 */
    int32_t  v2_off;               /* +0x08 */
    uint32_t uv0;                  /* +0x0c */
    uint32_t uv1;                  /* +0x10 */
    uint32_t uv2;                  /* +0x14 */
    uint32_t material_flags;       /* +0x18 */
} BodTriangle;

typedef struct A60Header {
    int16_t num_frames;            /* 0x00 */
    int16_t tracks_offset;         /* 0x02: num_frames * 12 + 22 */
    int16_t keyframe_a;            /* 0x04 */
    int16_t keyframe_b;            /* 0x06 */
    int16_t keyframe_c;            /* 0x08 */
    int16_t root_y_ref;            /* 0x0a */
    int16_t meta_params[6];        /* 0x0c..0x17 */
} A60Header;

typedef struct A60RootFrame {
    int16_t root_x;                /* +0x00 */
    int16_t root_y;                /* +0x02 */
    int16_t root_z;                /* +0x04 */
    int16_t aux[3];                /* +0x06..+0x0b */
} A60RootFrame;

typedef struct AnimCacheNode_ABI32 {
    rg_ptr32_t data_ptr;           /* +0x00 */
    int16_t    num_frames;         /* +0x04 */
    int16_t    keyframe_a;         /* +0x06 */
    int16_t    keyframe_b;         /* +0x08 */
    uint8_t    pad_0a[4];          /* +0x0a..+0x0d */
    int16_t    keyframe_c;         /* +0x0e */
    int16_t    root_y_ref;         /* +0x10 */
    uint8_t    pad_12[0x21];       /* +0x12..+0x32 */
    int16_t    slot_idx;           /* +0x33..+0x34 */
    uint8_t    pad_35[4];          /* +0x35..+0x38 */
} AnimCacheNode_ABI32;

typedef struct SoundBankHeader_ABI32 {
    char       name[20];           /* +0x00..+0x13 */
    rg_ptr32_t first_sprite;       /* +0x14..+0x17 */
    uint16_t   sprite_count;       /* +0x18..+0x19 */
    rg_ptr32_t next;               /* +0x1a..+0x1d */
    rg_ptr32_t prev;               /* +0x1e..+0x21 */
} SoundBankHeader_ABI32;

typedef struct SoundSampleNode_ABI32 {
    uint16_t   width;              /* +0x00 */
    uint16_t   height;             /* +0x02 */
    uint16_t   hotspot_x;          /* +0x04 */
    uint16_t   hotspot_y;          /* +0x06 */
    rg_ptr32_t pixels;             /* +0x08 */
    rg_ptr32_t next;               /* +0x0c */
    rg_ptr32_t prev;               /* +0x10 */
    uint8_t    pad_14[10];         /* +0x14..+0x1d */
} SoundSampleNode_ABI32;

typedef struct PersoDatRecord_ABI32 { uint8_t raw[0x01F8]; } PersoDatRecord_ABI32;
typedef struct TerrainDatRecord_ABI32 { uint8_t raw[0x01D0]; } TerrainDatRecord_ABI32;
typedef struct TournoiDatRecord_ABI32 { uint8_t raw[0x00BE]; } TournoiDatRecord_ABI32;
typedef struct PowerGaugeNode_ABI32 { uint8_t raw[0x0408]; } PowerGaugeNode_ABI32;

#pragma pack(pop)

/* =========================================================================
 * 2. Compile-Time Structural Invariants (_Static_assert)
 * ========================================================================= */
RG_STATIC_ASSERT(sizeof(ZBucketPrimitive) == 0x20, "ZBucketPrimitive must be 32 bytes");
RG_STATIC_ASSERT(offsetof(ZBucketPrimitive, tex_base) == 0x0c, "ZBucketPrimitive.tex_base offset");
RG_STATIC_ASSERT(offsetof(ZBucketPrimitive, uv0) == 0x10, "ZBucketPrimitive.uv0 offset");
RG_STATIC_ASSERT(offsetof(ZBucketPrimitive, shade0) == 0x12, "ZBucketPrimitive.shade0 offset");
RG_STATIC_ASSERT(offsetof(ZBucketPrimitive, material_flags) == 0x1c, "ZBucketPrimitive.material_flags offset");

RG_STATIC_ASSERT(sizeof(BallTrajPoint) == 0x06, "BallTrajPoint must be 6 bytes");

RG_STATIC_ASSERT(sizeof(SceneObject3D_ABI32) == 0x02EA, "SceneObject3D must be 746 bytes");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, is_static) == 0x18, "SceneObject3D.is_static offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, bod_payload) == 0x27, "SceneObject3D.bod_payload offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, a60_anim_ptr) == 0x2b, "SceneObject3D.a60_anim_ptr offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, pose_offsets) == 0x2f, "SceneObject3D.pose_offsets offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, tex_atlas_base) == 0x3b, "SceneObject3D.tex_atlas_base offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, bbox_minmax) == 0x43, "SceneObject3D.bbox_minmax offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, visible) == 0x2e1, "SceneObject3D.visible offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, prev) == 0x2e2, "SceneObject3D.prev offset");
RG_STATIC_ASSERT(offsetof(SceneObject3D_ABI32, next) == 0x2e6, "SceneObject3D.next offset");

RG_STATIC_ASSERT(sizeof(SpriteEntity3D_ABI32) == 0x009E, "SpriteEntity3D must be 158 bytes");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, scale_x) == 0x1e, "SpriteEntity3D.scale_x offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, spr_bank_ptr) == 0x2d, "SpriteEntity3D.spr_bank_ptr offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, owned_buf) == 0x45, "SpriteEntity3D.owned_buf offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, frame_count) == 0x4a, "SpriteEntity3D.frame_count offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, anim_speed) == 0x56, "SpriteEntity3D.anim_speed offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, fn_init) == 0x8a, "SpriteEntity3D.fn_init offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, fn_update) == 0x8e, "SpriteEntity3D.fn_update offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, fn_free) == 0x92, "SpriteEntity3D.fn_free offset");
RG_STATIC_ASSERT(offsetof(SpriteEntity3D_ABI32, prev) == 0x96, "SpriteEntity3D.prev offset");

RG_STATIC_ASSERT(sizeof(PlayerListNode_ABI32) == 0x14, "PlayerListNode must be 20 bytes");
RG_STATIC_ASSERT(sizeof(PlayerExtra_ABI32) == 0x0BCA, "PlayerExtra must be 3018 bytes");
RG_STATIC_ASSERT(sizeof(PlayerEntity_ABI32) == 0x50F5, "PlayerEntity must be 20725 bytes");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, pos_heading) == 0x007b, "PlayerEntity.pos_heading offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, anim_cur) == 0x0091, "PlayerEntity.anim_cur offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, anim_frame) == 0x063e, "PlayerEntity.anim_frame offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, role_flags) == 0x3d39, "PlayerEntity.role_flags offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, ai_level_ptr) == 0x3dc3, "PlayerEntity.ai_level_ptr offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, key_scancodes) == 0x3dcd, "PlayerEntity.key_scancodes offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, score_state) == 0x3dda, "PlayerEntity.score_state offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, fn_init) == 0x4e31, "PlayerEntity.fn_init offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, fn_update) == 0x4e35, "PlayerEntity.fn_update offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, fn_post) == 0x4e39, "PlayerEntity.fn_post offset");
RG_STATIC_ASSERT(offsetof(PlayerEntity_ABI32, mesh_obj) == 0x4e40, "PlayerEntity.mesh_obj offset");

RG_STATIC_ASSERT(sizeof(CamDatRecord_ABI32) == 0x0068, "CamDatRecord must be 104 bytes");
RG_STATIC_ASSERT(sizeof(CameraDef_ABI32) == 0x00DB, "CameraDef must be 219 bytes");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, base_x) == 0x1f, "CameraDef.base_x offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, state) == 0x66, "CameraDef.state offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, cur_x) == 0x67, "CameraDef.cur_x offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, target_player_node) == 0x8d, "CameraDef.target_player_node offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, on_init) == 0xb9, "CameraDef.on_init offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, on_update) == 0xbd, "CameraDef.on_update offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, on_free) == 0xc1, "CameraDef.on_free offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, next) == 0xc5, "CameraDef.next offset");
RG_STATIC_ASSERT(offsetof(CameraDef_ABI32, prev) == 0xc9, "CameraDef.prev offset");

RG_STATIC_ASSERT(sizeof(MenuItemNode_ABI32) == 0x48, "MenuItemNode must be 72 bytes");
RG_STATIC_ASSERT(sizeof(MenuPage_ABI32) == 0xF0, "MenuPage must be 240 bytes");
RG_STATIC_ASSERT(offsetof(MenuPage_ABI32, first_gadget) == 0xc4, "MenuPage.first_gadget offset");
RG_STATIC_ASSERT(offsetof(MenuPage_ABI32, next) == 0xe8, "MenuPage.next offset");
RG_STATIC_ASSERT(sizeof(MenuGadget_ABI32) == 0x13E, "MenuGadget must be 318 bytes");
RG_STATIC_ASSERT(offsetof(MenuGadget_ABI32, scale) == 0x24, "MenuGadget.scale offset");
RG_STATIC_ASSERT(offsetof(MenuGadget_ABI32, head_item) == 0xe0, "MenuGadget.head_item offset");
RG_STATIC_ASSERT(offsetof(MenuGadget_ABI32, next) == 0x134, "MenuGadget.next offset");
RG_STATIC_ASSERT(sizeof(MenuCallbackBinding_ABI32) == 0x2C, "MenuCallbackBinding must be 44 bytes");

RG_STATIC_ASSERT(sizeof(PlayerSlot_ABI32) == 0x56, "PlayerSlot must be 86 bytes");
RG_STATIC_ASSERT(sizeof(ModeJeuDisk) == 0x073B, "ModeJeuDisk must be 1851 bytes");
RG_STATIC_ASSERT(sizeof(TournamentBracket) == 0x5FE, "TournamentBracket must be 1534 bytes");
RG_STATIC_ASSERT(sizeof(SeasonPlayer) == 0x76, "SeasonPlayer must be 118 bytes");

RG_STATIC_ASSERT(sizeof(ReplayFrame_ABI32) == 0x0619, "ReplayFrame must be 1561 bytes");
RG_STATIC_ASSERT(offsetof(ReplayFrame_ABI32, obj_a) == 0x01a, "ReplayFrame.obj_a offset");
RG_STATIC_ASSERT(offsetof(ReplayFrame_ABI32, obj_b) == 0x304, "ReplayFrame.obj_b offset");
RG_STATIC_ASSERT(offsetof(ReplayFrame_ABI32, sprite_list) == 0x5fa, "ReplayFrame.sprite_list offset");
RG_STATIC_ASSERT(offsetof(ReplayFrame_ABI32, ball_x) == 0x5fe, "ReplayFrame.ball_x offset");
RG_STATIC_ASSERT(offsetof(ReplayFrame_ABI32, sfx_trigger) == 0x613, "ReplayFrame.sfx_trigger offset");
RG_STATIC_ASSERT(offsetof(ReplayFrame_ABI32, sfx_param) == 0x615, "ReplayFrame.sfx_param offset");

RG_STATIC_ASSERT(sizeof(WavFmtHeader) == 0x12, "WavFmtHeader must be 18 bytes");
RG_STATIC_ASSERT(sizeof(SFX_ABI32) == 0x80, "SFX must be 128 bytes");
RG_STATIC_ASSERT(sizeof(ControlKeyBind) == 0x12, "ControlKeyBind must be 18 bytes");
RG_STATIC_ASSERT(sizeof(ControlDevice) == 0x7A, "ControlDevice must be 122 bytes");
RG_STATIC_ASSERT(offsetof(ControlDevice, kbd_left) == 0x0e, "ControlDevice.kbd_left offset");
RG_STATIC_ASSERT(offsetof(ControlDevice, kbd_up) == 0x32, "ControlDevice.kbd_up offset");
RG_STATIC_ASSERT(offsetof(ControlDevice, kbd_btn2) == 0x68, "ControlDevice.kbd_btn2 offset");

RG_STATIC_ASSERT(sizeof(PcxHeader) == 0x80, "PcxHeader must be 128 bytes");
RG_STATIC_ASSERT(sizeof(BnkHeader) == 0x12A, "BnkHeader must be 298 bytes");
RG_STATIC_ASSERT(sizeof(BnkSpriteHeader) == 0x14, "BnkSpriteHeader must be 20 bytes");
RG_STATIC_ASSERT(sizeof(BodPartHeader) == 0x34, "BodPartHeader must be 52 bytes");
RG_STATIC_ASSERT(sizeof(BodVertex) == 0x28, "BodVertex must be 40 bytes");
RG_STATIC_ASSERT(sizeof(BodTriangle) == 0x1C, "BodTriangle must be 28 bytes");
RG_STATIC_ASSERT(sizeof(A60Header) == 0x18, "A60Header must be 24 bytes");
RG_STATIC_ASSERT(sizeof(A60RootFrame) == 0x0C, "A60RootFrame must be 12 bytes");
RG_STATIC_ASSERT(sizeof(AnimCacheNode_ABI32) == 0x39, "AnimCacheNode must be 57 bytes");
RG_STATIC_ASSERT(sizeof(SoundBankHeader_ABI32) == 0x22, "SoundBankHeader must be 34 bytes");
RG_STATIC_ASSERT(sizeof(SoundSampleNode_ABI32) == 0x1E, "SoundSampleNode must be 30 bytes");
RG_STATIC_ASSERT(sizeof(PersoDatRecord_ABI32) == 0x01F8, "PersoDatRecord must be 504 bytes");
RG_STATIC_ASSERT(sizeof(TerrainDatRecord_ABI32) == 0x01D0, "TerrainDatRecord must be 464 bytes");
RG_STATIC_ASSERT(sizeof(TournoiDatRecord_ABI32) == 0x00BE, "TournoiDatRecord must be 190 bytes");
RG_STATIC_ASSERT(sizeof(PowerGaugeNode_ABI32) == 0x0408, "PowerGaugeNode must be 1032 bytes");

/* =========================================================================
 * 3. Native-Pointer 64-bit-Safe Runtime Structs (exact behavioral 1:1)
 * ========================================================================= */

typedef struct SceneObject3D SceneObject3D;
struct SceneObject3D {
    int32_t        x, y, z;
    int32_t        rot_x, rot_y;
    int16_t        is_static;
    int16_t        cull_visible;
    uint8_t       *bod_payload;
    size_t         bod_payload_size;
    uint8_t       *a60_anim_ptr;
    int32_t        pose_offsets[3];
    uint32_t       tex_atlas_base;
    void          *tex_atlas_mem;
    uint32_t       tex_size;
    int32_t        bbox_minmax[4];
    int32_t        prev_bbox[4];
    int32_t        dirty_bbox[4];
    char           name[64];
    uint8_t        visible;
    SceneObject3D *prev;
    SceneObject3D *next;
};

typedef struct SpriteFrameNode SpriteFrameNode;
struct SpriteFrameNode {
    uint16_t         width;
    uint16_t         height;
    uint16_t         hotspot_x;
    uint16_t         hotspot_y;
    uint8_t          is_16bit;
    void            *pixels;       /* uint8_t* for 8-bit .SPR, uint16_t* for 16-bit *16m.bnk */
    SpriteFrameNode *next;
    SpriteFrameNode *prev;
};

typedef struct SpriteBankNode SpriteBankNode;
struct SpriteBankNode {
    char             name[32];
    SpriteFrameNode *first_sprite;
    uint16_t         sprite_count;
    SpriteBankNode  *next;
    SpriteBankNode  *prev;
};

typedef struct SpriteEntity3D SpriteEntity3D;
struct SpriteEntity3D {
    int16_t          x, y, z;
    int16_t          rect_x, rect_y;
    int16_t          off_x, off_y;
    int16_t          dim_w, dim_h;
    int16_t          step_x, step_y;
    int32_t          scale_x;
    int32_t          scale_y;
    SpriteFrameNode *cur_frame;
    uint8_t          flag_2a;
    uint8_t          flag_2b;
    uint8_t          state;         /* 0=init, 1=active, 2=teardown */
    SpriteBankNode  *spr_bank;
    int16_t         *owned_buf;
    uint8_t          is_shared;
    uint16_t         frame_count;
    uint16_t         cur_frame_idx;
    uint16_t         prev_frame_idx;
    float            anim_accum;
    float            anim_speed;
    uint8_t          loop_flag;
    uint8_t          visible;
    char             name[32];
    void           (*fn_init)(void);
    void           (*fn_update)(void);
    void           (*fn_free)(void);
    SpriteEntity3D  *prev;
    SpriteEntity3D  *next;
};

typedef struct PlayerEntity PlayerEntity;
typedef struct PlayerListNode PlayerListNode;

typedef struct TeamScoreState {
    uint8_t sets_won;          /* +0x00 (0x00b3aa58 / 0x00b3aa68) */
    uint8_t games_won;         /* +0x01 */
    uint8_t points;            /* +0x02 (0=0, 1=15, 2=30, 3=40, or tiebreak pts) */
    uint8_t set_scores[5];     /* +0x03..+0x07 */
    uint8_t set_idx;           /* +0x08 */
    uint8_t in_tiebreak;       /* +0x09 (1 during 6-6 tiebreak) */
} TeamScoreState;

/* Native match checkpoint stored in SVG%d.dab (Page 16 Sauver/Charger). The 1998 file holds the
 * whole match state read by 0x00421be0; BlueBay98 keeps the setup and the score and restarts the
 * match from the next point. */
typedef struct MatchSaveRecord {
    char           label[64];      /* row text on Page 25 ("%s%d", 0x004491b7) */
    int32_t        court, humans, doubles, difficulty, sets_to_win;
    int32_t        gender, player_idx, rebound_aid;
    int32_t        server_index;   /* position of the server in g_player_list_head */
    int32_t        clock_ticks, points_played;
    TeamScoreState team[2];
} MatchSaveRecord;

typedef struct ShotStatBlock {
    int16_t min_speed;         /* +0x18 (cm per 1/64-s physics step, from PERSOS .dat) */
    int16_t base_speed;        /* +0x1a */
    int16_t max_speed;         /* +0x1c */
    int16_t spin_rpm;          /* +0x1e */
    int16_t control_idx;       /* +0x20 (0..3 index into g_control_curve[4][30]) */
} ShotStatBlock;

typedef struct CourtBounds {
    int16_t singles_x_min;     /* 0x00b39a48 lo */
    int16_t singles_x_max;     /* 0x00b39a48 hi */
    int16_t service_x_min;     /* 0x00b39a4c */
    int16_t service_x_max;     /* 0x00b39a4e lo */
    int16_t doubles_x_min;     /* 0x00b39a4e hi */
    int16_t doubles_x_max;     /* 0x00b39a52 lo */
    int16_t baseline_z_min;    /* 0x00b39a52 hi */
    int16_t baseline_z_max;    /* 0x00b39a56 */
    int16_t service_z_min;     /* 0x00b39a58 (negative half) */
    int16_t service_z_max;     /* 0x00b39a5a (positive half) */
    int16_t net_z_center;      /* 0x00b39a5e hi (0) */
    int16_t net_height;        /* 0x00b39a60 hi (88..91) */
    int16_t net_clear_hi;      /* 0x00b39a62 (110) */
    int16_t arena_x_min;       /* 0x00b39a64 */
    int16_t arena_x_max;       /* 0x00b39a66 */
    int16_t arena_y_min;       /* 0x00b39a68 */
    int16_t arena_y_max;       /* 0x00b39a6a */
    int16_t arena_z_min;       /* 0x00b39a6c */
    int16_t arena_z_max;       /* 0x00b39a6e */
    int16_t restitution_xz;    /* 0x00b39a70 (surface speed multiplier) */
    int16_t restitution_y;     /* 0x00b39a72 (surface bounce height multiplier) */
} CourtBounds;

struct PlayerEntity {
    int16_t        pos_x, pos_y, pos_z;   /* +0x7d, +0x7f, +0x81 */
    int16_t        heading;               /* +0x83 */
    int16_t        velocity;              /* +0x85 */
    uint8_t        is_human;              /* +0x3d3a (1=Human, 0=AI) */
    uint8_t        court_side;            /* +0x3d3c (1=south/near z<0, 2=north/far z>0) */
    uint8_t        side_flag_3d3b;        /* +0x3d3b (1=P1 side, 0=P2 side) */
    uint8_t        team_id;               /* +0x3d3f */
    uint8_t        input_device;          /* +0x3d3d (0=KBD1, 1=KBD2, 2=PAD1, 3=PAD2) */
    int16_t        btn_a_state;           /* +0x3dd3 / active btn A index (1..4) */
    int16_t        btn_b_state;           /* +0x3dd5 / active btn B index (1..4) */
    uint8_t        dir_mask;              /* +0x3dd9 (bit0=R, bit1=L, bit2=U, bit3=D) */
    uint8_t        ai_btn_a_press;        /* +0x3dcb */
    uint8_t        ai_btn_b_press;        /* +0x3dc9 */
    uint8_t        shot_type;             /* +0x3dc8 (0=none, 1=topspin A, 2=slice B) */
    uint8_t        fault_count;           /* +0x3dc7 */
    uint8_t        let_count;             /* +0x5092 */
    uint8_t        shot_depth_byte;       /* +0x3d33 (1..255) */
    uint8_t        score_pts;             /* +0x3d5b / +0x3d5c */
    uint8_t        score_games;           /* +0x3d5d */
    uint8_t        score_sets;            /* +0x3d5e */
    uint8_t        ready_flag;            /* +0x3d6f */
    uint8_t        anim_done_flag;        /* +0x50d2 */
    uint8_t        match_won_flag;        /* +0x4e3d */
    uint8_t        is_ai_ctrl;            /* +0x4df8 (1=AI scripted input, 0=human) */
    uint8_t        shot_ready_flag;       /* +0x4e3f */
    int16_t        ai_level_idx;          /* 0..5 index into g_levels_ia_cfg */
    int16_t        stroke_state;          /* 0=idle, 1=move, 2=prep, 3=swing, 4=serve_wait, 5=serve_toss */
    int16_t        serve_phase;           /* 0=ready, 1=tossing, 2=striking, 3=followthrough */
    int16_t        serve_timer;
    uint8_t        shot_window;
    uint8_t        contact_bounces;
    int16_t        contact_x, contact_y;
    int16_t        target_x, target_z;
    int16_t        move_speed;            /* +0x3d43 (current run speed, fatigued from base_run_speed) */
    int16_t        start_speed;           /* +0x3d45 (SPEED_DEMARRAGE, first 6 ticks) */
    int16_t        base_run_speed;        /* +0x3d49 (SPEED_COURSE, unfatigued max run speed) */
    int16_t        endurance_stat;        /* PERSOS ENDURANCE (fatigue ring threshold) */
    int16_t        anim_frame;
    int16_t        anim_len;
    int16_t        stamina;
    int16_t        return_flag_50ca;      /* +0x50ca */
    /* Movement stamina ring (+0x4fe1) & 2-speed step state (0x00432474) */
    uint8_t        move_ring[80];         /* +0x4fe1 (1 = moving on tick, 0 = idle) */
    uint8_t        move_ring_idx;
    uint8_t        move_step_ticks;       /* +0x3d5a (consecutive ticks in current direction) */
    uint8_t        move_prev_dir;
    /* Shot lock-on (+0x4e3f) & precomputed .A60 stroke path (+0x3913, 0x0043354f) */
    uint8_t        shot_prep_active;      /* +0x4e3f (1 = 30 Hz input recorder + reticle active) */
    uint8_t        skip_root_motion;      /* +0x50db (1 = pin pose_offsets[1] to 0x18) */
    uint8_t        skip_root_once;        /* +0x50f4 (1 = pin pose_offsets[1] for 1 tick) */
    BallTrajPoint  stroke_path[180];      /* +0x3913 precomputed per-tick player positions */
    int16_t        stroke_path_len;
    int16_t        stroke_path_idx;
    int16_t        stroke_contact_idx;    /* sVar7: exact path index triggering ball strike */
    int16_t        stroke_clip;           /* locked .A60 clip index (-1 = none) */
    int16_t        stroke_category;       /* locked Category enum (-1 = none) */
    int16_t        stroke_clip_start_frame; /* .A60 start frame offset */
    int16_t        stroke_wait_ticks;     /* +0x3d70 stationary wait ticks before swing */
    int16_t        stroke_heading;        /* facing heading during locked swing */
    int16_t        ai_react_timer;        /* +0x3d82 reaction countdown ticks */
    int16_t        ai_react_base;         /* PERSOS TPS REACTION */
    int16_t        ai_react_net;          /* PERSOS TPS REACTION FILET */
    int16_t        ai_planned_hit_id;     /* s_point_hits id last reacted to */
    int16_t        reaction_state;        /* 0=none, 5/6=point reaction, 7/8=blasted */
    /* Match stats (+0x50ab..+0x50c7) */
    int16_t        stat_breaks_won;       /* +0x50ab */
    int16_t        stat_bp_chances;       /* +0x50ad */
    int16_t        stat_bp_converted;     /* +0x50af */
    int16_t        stat_breaks_lost;      /* +0x50b1 */
    int16_t        stat_bp_faced;         /* +0x50b3 */
    int16_t        stat_bp_lost;          /* +0x50b5 */
    int16_t        stat_last_game_res;    /* +0x50b7 (+1/-1) */
    int16_t        stat_last_break_res;   /* +0x50b9 (+1/-1) */
    int16_t        stat_last_set_res;     /* +0x50bb (+1/-1) */
    int16_t        stat_streak_lost_srv;  /* +0x50bd */
    int16_t        stat_streak_won_srv;   /* +0x50bf */
    int16_t        stat_streak_won;       /* +0x50c1 */
    int16_t        stat_streak_lost;      /* +0x50c3 */
    int16_t        stat_bp_margin_won;    /* +0x50c5 */
    int16_t        stat_bp_margin_lost;   /* +0x50c7 */
    /* Shot preparation 500-tick input history (TU10: +0x3de0..+0x4e14) */
    uint8_t        hist_up[500];          /* +0x3de0 */
    uint8_t        hist_down[500];        /* +0x3fd4 */
    uint8_t        hist_left[500];        /* +0x41c8 */
    uint8_t        hist_right[500];       /* +0x43bc */
    uint8_t        hist_btn[4][500];      /* +0x45b0, +0x47a4, +0x4998, +0x4b8c */
    int32_t        hist_len;              /* +0x4e11 */
    int32_t        cnt_left;              /* +0x4d88 */
    int32_t        cnt_right;             /* +0x4d8c */
    int32_t        cnt_up;                /* +0x4d90 */
    int32_t        cnt_down;              /* +0x4d94 */
    int32_t        btn_hold[4];           /* +0x4d98, +0x4da8, +0x4db8, +0x4dc8 */
    int32_t        btn_rel[4];            /* +0x4d9c, +0x4dac, +0x4dbc, +0x4dcc */
    int32_t        btn_press_edges[4];    /* +0x4da0, +0x4db0, +0x4dc0, +0x4dd0 */
    int32_t        btn_rel_edges[4];      /* +0x4da4, +0x4db4, +0x4dc4, +0x4dd4 */
    int32_t        a_hold, a_rel, a_press_edges, a_rel_edges; /* +0x4dd8..+0x4de4 */
    int32_t        b_hold, b_rel, b_press_edges, b_rel_edges; /* +0x4de8..+0x4df4 */
    ShotStatBlock  shot_stats;            /* +0x99 -> {min, base, max, spin_rpm} */
    SceneObject3D *mesh_obj;              /* +0x4e40 */
    /* Native skinned-model state (see player_models.c); replaces the +0x91/+0x63e pointers. */
    uint8_t        model_slot;            /* 1..4 when a profile mesh is attached, 0 = none */
    int16_t        model_clip;            /* clip cache index, -1 = none */
    int16_t        model_frame;
    int16_t        model_category;
    int16_t        model_heading;         /* degrees, 0 = facing +Z */
    void         (*on_init)(PlayerListNode *node);
    void         (*on_update)(PlayerListNode *node);
    void         (*on_post_update)(PlayerListNode *node);
};

struct PlayerListNode {
    PlayerEntity   *entity;
    PlayerListNode *next;
    PlayerListNode *prev;
};

typedef struct CamDatRecord CamDatRecord;
struct CamDatRecord {
    char          name[32];
    int32_t       pos_x, pos_y, pos_z;
    int16_t       lens_x, lens_y;
    int16_t       rot_x, rot_y;
    int16_t       court_switch;
    uint8_t       fixed_flag;
    int32_t       pos_type;
    int32_t       target_type;
    int32_t       target_x, target_y, target_z;
    int16_t       smooth;
    float         param_f1, param_f2, param_f3, param_f4;
    float         ratio;
    uint8_t       lock_court;
    CamDatRecord *next;
    CamDatRecord *prev;
};

typedef struct CameraDef CameraDef;
struct CameraDef {
    char            name[32];
    int32_t         base_x, base_y, base_z;
    int16_t         base_lens_x, base_lens_y;
    int16_t         base_rot_x, base_rot_y;
    int16_t         mode_35;
    int16_t         court_switch;
    uint8_t         fixed_flag;
    int32_t         pos_type;
    int32_t         target_type;
    int32_t         target_x, target_y, target_z;
    int16_t         smooth;
    float           param_f1, param_f2, param_f3, param_f4;
    uint8_t         lock_court;
    float           ratio;
    uint8_t         state;
    int32_t         cur_x, cur_y, cur_z;
    int16_t         cur_lens_x, cur_lens_y;
    int16_t         cur_rot_x, cur_rot_y;
    int16_t         aux_7b, aux_7d;
    uint8_t         cur_fixed;
    uint8_t         cur_lock_court;
    float           cur_ratio;
    uint8_t         track_player_flag;
    PlayerListNode *target_player_node;
    int32_t         rt_pos_type;
    int32_t         rt_target_type;
    int32_t         rt_tx, rt_ty, rt_tz;
    int16_t         rt_smooth;
    float           rt_f1, rt_f2, rt_f3, rt_f4;
    void          (*on_init)(void);
    void          (*on_update)(void);
    void          (*on_free)(void);
    CameraDef      *next;
    CameraDef      *prev;
};

typedef struct SFX {
    char    name[100];
    void   *adr;
    int32_t len;
    int32_t freq;
    int32_t loop_count;
    int32_t volume;
    int32_t depth;
    int32_t type;
} SFX;

/* Decoded asset containers for clean C loaders & tests */
typedef struct PcxImage {
    uint16_t width;
    uint16_t height;
    uint8_t  num_planes;       /* 1 = 8-bit indexed, 3 = 24-bit planar RGB */
    uint16_t bytes_per_line;
    uint8_t  has_palette;
    uint8_t  is_header_only;
    uint8_t  palette_rgb[256 * 3];
    uint8_t *pixels;           /* num_planes * bytes_per_line * height */
    size_t   pixels_size;
} PcxImage;

typedef struct BnkSprite {
    uint16_t  width;
    uint16_t  height;
    uint16_t  hotspot_x;
    uint16_t  hotspot_y;
    uint16_t  chroma_key;
    uint16_t *pixels_rgb555;   /* width * height */
} BnkSprite;

typedef struct BnkArchive {
    uint8_t    format;         /* 1 = Format A (Banque Sprite), 2 = Format B (*16m.bnk) */
    char       bank_name[32];
    uint16_t   chroma_key;
    uint16_t   sprite_count;
    BnkSprite *sprites;
} BnkArchive;

typedef struct SprFrame {
    uint16_t width;
    uint16_t height;
    uint16_t hotspot_x;
    uint16_t hotspot_y;
    uint8_t *pixels;           /* width * height 8-bit indexed */
} SprFrame;

typedef struct SprArchive {
    uint8_t   format;          /* 1 = Format A (standard 8-bit), 2 = Format B (legacy DOS) */
    uint16_t  sprite_count;
    uint8_t   has_palette;
    uint8_t   palette_rgb6[256 * 3];
    SprFrame *frames;
} SprArchive;

typedef struct BodAsset {
    uint16_t  version_or_flags;
    uint16_t  num_textures;
    char      texture_names[16][16];
    uint8_t  *payload;
    size_t    payload_size;
    uint8_t   is_static;
    uint32_t  num_parts;
    uint32_t  total_vertices;
    uint32_t  total_triangles;
    uint32_t  welded_vertices;
} BodAsset;

typedef struct A60Anim {
    uint8_t  *raw_buf;         /* Exact on-disk / resampled layout (used directly by 0x401c03) */
    size_t    raw_size;
    int16_t   num_frames;
    int16_t   tracks_offset;
    int16_t   keyframe_a;
    int16_t   keyframe_b;
    int16_t   keyframe_c;
    int16_t   root_y_ref;
    uint16_t  source_fps;
} A60Anim;

typedef struct DiversConfig {
    int16_t param_0;
    float   param_1;
    int16_t max_angle_deg;
    int16_t n1;
    int16_t n2;
    int16_t offset_d;
} DiversConfig;

typedef struct InterfConfig {
    int16_t i_vals[16];
    float   f_vals[11];
} InterfConfig;

typedef struct LevelsIaConfig {
    int16_t tiers[6][8];
} LevelsIaConfig;

typedef struct TextesTable {
    char rounds[6][64];
    char categories[3][64];
    char surfaces[4][64];
    char tournaments[16][64];
    char countries[16][64];
} TextesTable;

/* Profile movement table (persos .dat MOUVEMENTS block, parsed by 0x00442a50). */
enum { RG_PERSO_MAX_CATEGORIES = 32, RG_PERSO_MAX_CLIPS = 12 };
typedef struct PersoClip {
    char    file[16];          /* mvts/ clip, e.g. "COURSE2.A60" */
    int16_t params[5];         /* SpdMin, SpdMoy, SpdMax, IndLiftSlice, IndControle (999 = unused) */
} PersoClip;
typedef struct PersoCategory {
    char      name[24];        /* ATTENTE, DEP_DROITE, COUP_DROIT_L, SERVICE... */
    int16_t   params[5];
    int       num_clips;
    PersoClip clips[RG_PERSO_MAX_CLIPS];
} PersoCategory;

typedef struct PersoSummary {
    char    filename[32];
    int16_t run_speed;         /* SPEED_COURSE (attr 4) */
    int16_t start_speed;       /* SPEED_DEMARRAGE (attr 3) */
    int16_t auto_speed;        /* SPEED_AUTODEP (attr 5) */
    int16_t endurance;         /* ENDURANCE (attr 2) */
    int16_t react_ticks;       /* TPS REACTION (attr 6) */
    int16_t react_net_ticks;   /* TPS REACTION FILET (attr 7) */
    int16_t defense;           /* Qualites defensives (attr 8) */
    int16_t precision;         /* Precision (attr 11) */
    char    last_name[64];
    char    first_name[64];
    int16_t age;
    int16_t height_cm;
    int16_t weight_kg;
    char    sex[8];
    char    nat1[32];
    char    nat2[32];
    char    body_file[32];
    char    maps[8][32];
    int     num_maps;
    char    ia_file[32];
    char    interf_file[32];
    int     num_categories;
    int     num_anims;
    int16_t shot_stats[6];
    PersoCategory categories[RG_PERSO_MAX_CATEGORIES];
} PersoSummary;

typedef struct TerrainSummary {
    int16_t tournament_id;
    char    name[64];
    char    location[64];
    char    body_file[32];
    char    net_file[32];
    char    sky_file[32];
    int16_t sky_offset;
    int16_t geom[23];
    char    powers_allowed[16];
    int16_t crowd_enabled;
    int     num_male_opp;
    int     num_female_opp;
} TerrainSummary;

typedef struct MnuSummary {
    uint32_t num_banks;
    char     bank_names[16][32];
    uint32_t num_pages;
    uint32_t total_gadgets;
    size_t   bytes_consumed;
} MnuSummary;

typedef struct MvtPredefSummary {
    char    title[64];
    int16_t cut_condition;
    int     num_steps;
    int     num_keypoints;
} MvtPredefSummary;

/* =========================================================================
 * 4. Runtime Menu Engine (rg98221.mnu) & ATP Season Structs (Phase 4C)
 * ========================================================================= */
typedef struct MenuGadget MenuGadget;
typedef struct MenuPage   MenuPage;

typedef void (*MenuCallbackFn)(MenuGadget *gadget);

struct MenuGadget {
    uint16_t       x, y, width, height;
    uint32_t       gadget_type;
    int32_t        vis_bank[3];
    int16_t        vis_sprite[3];
    int32_t        font_bank;      /* +0x42: bank index of the label font (-1 = none) */
    char           gadget_name[24];/* +0x46: name searched by menu_find_gadget_by_id 0x0042e17f */
    char           gadget_id[24];  /* +0x5a: callback binding name */
    uint16_t       num_items;
    uint16_t       selected_index;
    int16_t        link_page;      /* page index opened when type bit 0 is set (+0x13c) */
    char         (*items)[64];
    MenuCallbackFn callback;
    uint8_t        hovered;
    uint8_t        enabled;
    /* Native: width of the vis[2] knob sprite (+0x68), filled in by the renderer. Sliders
     * (type 0x200) use it for the travel (0x0042c9c2) and the knob position (0x00450435). */
    uint16_t       knob_width;
    int16_t        slider_pos;       /* +0x34 knob centre offset after a drag */
    uint8_t        slider_pos_valid; /* 0: derive the position from the value */
};

struct MenuPage {
    char        page_name[24];
    uint32_t    page_flags[3];
    char        font_bank[32];
    char        background_pcx[128];
    uint32_t    num_gadgets;
    MenuGadget *gadgets;
};

typedef struct MenuSystem {
    uint32_t  num_banks;
    char      bank_names[16][32];
    uint32_t  num_pages;
    MenuPage *pages;
} MenuSystem;

/* Season player record (0x009de058, stride 0x76). */
typedef struct SeasonPlayerRT {
    char    name[32];          /* +0x00 */
    char    dat_file[24];      /* native: profile used for matches */
    int32_t atp_points;        /* +0x22 total = tournament + bonus points */
    int32_t prize_money;       /* +0x2e */
    int16_t wins;              /* native statistics */
    int16_t losses;
    int16_t titles;
    uint8_t is_human;
    uint8_t slot_taken;        /* +0x32[slot]: entered in a tournament of this slot (slot is always 0) */
    int32_t rank;              /* +0x1e, 0 until the first ranking pass (0x00466abc) */
    int32_t trn_points;        /* +0x26 */
    int32_t bonus_points;      /* +0x2a */
    int32_t entries;           /* +0x72 tournaments entered (AI limit 10) */
} SeasonPlayerRT;

/* Tournament record (0x009d8078, stride 0x5fe). */
typedef struct TournamentBracketRT {
    uint8_t enrolled;           /* human enrolment, word 0x009d8050 + 2 * t */
    uint8_t completed;          /* native: champion decided */
    uint8_t current_round;      /* native copy of the round counter, 0..5 */
    int16_t draw_r16[32];       /* +0x2a entrants sorted by rank, seeded in place at 32 (0x004670ff) */
    int16_t draw_r8[16];        /* +0xaa */
    int16_t draw_qf[8];         /* +0xea */
    int16_t draw_sf[4];         /* +0x10a */
    int16_t draw_final[2];      /* +0x11a */
    int16_t champion_id;        /* +0x122 */
    int16_t entrant_count;      /* +0x26 */
    int8_t  scores[31][2][5];   /* +0x126 games per set; match index = pair + round base 0/16/24/28/30 */
} TournamentBracketRT;

typedef enum AppState {
    APP_STATE_MENU  = 0,
    APP_STATE_MATCH = 1,
    APP_STATE_DEMO  = 2,
    APP_STATE_QUIT  = 3
} AppState;

#endif /* RG_TYPES_H */
