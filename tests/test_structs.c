#include "rg_types.h"

#include <stdio.h>

#define CHECK_EQ(expr, expected)                                                      \
    do {                                                                              \
        size_t got_ = (size_t)(expr);                                                 \
        size_t exp_ = (size_t)(expected);                                             \
        if (got_ != exp_) {                                                           \
            fprintf(stderr, "FAIL: %s == 0x%zx (expected 0x%zx)\n", #expr, got_, exp_); \
            return 1;                                                                 \
        }                                                                             \
    } while (0)

int main(void)
{
    CHECK_EQ(sizeof(ZBucketPrimitive),      0x20);
    CHECK_EQ(sizeof(BallTrajPoint),         0x06);
    CHECK_EQ(sizeof(SceneObject3D_ABI32),   0x02EA);
    CHECK_EQ(sizeof(SpriteEntity3D_ABI32),  0x009E);
    CHECK_EQ(sizeof(PlayerListNode_ABI32),  0x14);
    CHECK_EQ(sizeof(PlayerExtra_ABI32),     0x0BCA);
    CHECK_EQ(sizeof(PlayerEntity_ABI32),    0x50F5);
    CHECK_EQ(sizeof(CamDatRecord_ABI32),    0x0068);
    CHECK_EQ(sizeof(CameraDef_ABI32),       0x00DB);
    CHECK_EQ(sizeof(MenuItemNode_ABI32),    0x48);
    CHECK_EQ(sizeof(MenuPage_ABI32),        0xF0);
    CHECK_EQ(sizeof(MenuGadget_ABI32),      0x13E);
    CHECK_EQ(sizeof(MenuCallbackBinding_ABI32), 0x2C);
    CHECK_EQ(sizeof(PlayerSlot_ABI32),      0x56);
    CHECK_EQ(sizeof(ModeJeuDisk),           0x073B);
    CHECK_EQ(sizeof(TournamentBracket),     0x5FE);
    CHECK_EQ(sizeof(SeasonPlayer),          0x76);
    CHECK_EQ(sizeof(ReplayFrame_ABI32),     0x0619);
    CHECK_EQ(sizeof(WavFmtHeader),          0x12);
    CHECK_EQ(sizeof(SFX_ABI32),             0x80);
    CHECK_EQ(sizeof(ControlKeyBind),        0x12);
    CHECK_EQ(sizeof(ControlDevice),         0x7A);
    CHECK_EQ(sizeof(PcxHeader),             0x80);
    CHECK_EQ(sizeof(BnkHeader),             0x12A);
    CHECK_EQ(sizeof(BnkSpriteHeader),       0x14);
    CHECK_EQ(sizeof(BodPartHeader),         0x34);
    CHECK_EQ(sizeof(BodVertex),             0x28);
    CHECK_EQ(sizeof(BodTriangle),           0x1C);
    CHECK_EQ(sizeof(A60Header),             0x18);
    CHECK_EQ(sizeof(A60RootFrame),          0x0C);
    CHECK_EQ(sizeof(AnimCacheNode_ABI32),   0x39);
    CHECK_EQ(sizeof(SoundBankHeader_ABI32), 0x22);
    CHECK_EQ(sizeof(SoundSampleNode_ABI32), 0x1E);
    CHECK_EQ(sizeof(PersoDatRecord_ABI32),  0x01F8);
    CHECK_EQ(sizeof(TerrainDatRecord_ABI32), 0x01D0);
    CHECK_EQ(sizeof(TournoiDatRecord_ABI32), 0x00BE);
    CHECK_EQ(sizeof(PowerGaugeNode_ABI32),  0x0408);

    CHECK_EQ(offsetof(PlayerEntity_ABI32, pos_heading), 0x007b);
    CHECK_EQ(offsetof(PlayerEntity_ABI32, anim_cur),    0x0091);
    CHECK_EQ(offsetof(PlayerEntity_ABI32, anim_frame),  0x063e);
    CHECK_EQ(offsetof(PlayerEntity_ABI32, role_flags),  0x3d39);
    CHECK_EQ(offsetof(PlayerEntity_ABI32, fn_init),     0x4e31);
    CHECK_EQ(offsetof(PlayerEntity_ABI32, mesh_obj),    0x4e40);
    CHECK_EQ(offsetof(CameraDef_ABI32, on_init),        0xb9);
    CHECK_EQ(offsetof(CameraDef_ABI32, next),           0xc5);
    CHECK_EQ(offsetof(ReplayFrame_ABI32, obj_a),        0x01a);
    CHECK_EQ(offsetof(ReplayFrame_ABI32, obj_b),        0x304);
    CHECK_EQ(offsetof(ReplayFrame_ABI32, sfx_param),    0x615);

    printf("test_structs: PASS (all 37 Watcom -zp1 struct layouts & offsets verified)\n");
    return 0;
}
