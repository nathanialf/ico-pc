#include "ee_view.h"
#include "enemy.h"
#include "enemy_act.h"
#include "isys.h"
#include <assert.h>
#include "camera-editor.h"
#include "ebrain.h"

/* prototypes: their order is the inline tail's emission order (gcc emits every
   inline at the end of the object in first-declaration order). They precede
   commonact.h, whose alphabetical list would otherwise fix that order. */
void ACTAcceptMail(GObj *self, int mail);
inline int _ACTMotDirSmzDirect(GObj *self, float *dir);
void WithMailFunc_Idling(GObj *self);
void WithMailFunc_BossDamaged(GObj *self);
void WithMailFunc_FallDead(GObj *self);
void actCommonRevive(GObj *volatile self);
void actCommonReviveAir(GObj *volatile self);
void actCommonPlay(GObj *volatile self);
void actCommonOne(GObj *volatile self);
void actCommonDelete(GObj *volatile self);
void actCommonStoneDead(GObj *volatile self);
void actCommonSofa(GObj *volatile self);
void actCommonCatchFire(GObj *volatile self);
void actCommonCatchFireBomb(GObj *volatile self);
void actCommonPutFire(GObj *volatile self);
void actCommonBoxReverbe(GObj *volatile self);
void actCommonItem(GObj *volatile self);
void actCommonClimb(GObj *volatile self);
void actCommonCliffdown(GObj *volatile self);
void actCommonLadderBellow(GObj *volatile self);
void actCommonLadderBellowHang(GObj *volatile self);
void actCommonEdge(GObj *volatile self);
void actCommonEdgeHang(GObj *volatile self);
void actCommonDodge(GObj *volatile self);
void actCommonDodgeJump(GObj *volatile self);
void actCommonGuard(GObj *volatile self);
void actCommonFallDamage(GObj *volatile self);
void actCommonDamage(GObj *volatile self);
void actCommonDown(GObj *volatile self);
void actCommonShoal(GObj *volatile self);
void actCommonSwim(GObj *volatile self);
void actCommonTruckLever(GObj *volatile self);
void actCommonLever2(GObj *volatile self);
void actCommonRopeTouchWall(GObj *volatile self);
void actCommonRopeSwing(GObj *volatile self);
void actCommonRopeTurn(GObj *volatile self);
void actCommonRopeDownEnd(GObj *volatile self);
void actCommonRopeJump(GObj *volatile self);
void actCommonRopeJumpBefore(GObj *volatile self);
void actCommonRopeTurnSpecial(GObj *volatile self);
void actCommonRopeClimbEnd2(GObj *volatile self);
void actCommonCornered(GObj *volatile self);
void actCommonLookaround(GObj *volatile self);
void actCommonTurn(GObj *volatile self);
void actCommonTurnWarn(GObj *volatile self);
void actCommonTurnStrict(GObj *volatile self);
void actCommonPPipe(GObj *volatile self);
void actCommonHandrail(GObj *volatile self);
void actCommonOneWall(GObj *volatile self);
void motCommonNull(GObj *volatile self);
void motCommonBoxPush(GObj *volatile self);
void motCommonBoxPull(GObj *volatile self);
void motCommonBarPush(GObj *volatile self);
void motCommonBarPull(GObj *volatile self);
void motCommonLadderUp(GObj *volatile self);
void motCommonLadderDown(GObj *volatile self);
void motCommonSlip(GObj *volatile self);
void motCommonRopejumpDircorrect(GObj *volatile self);
void motCommonHangNone(GObj *volatile self);
void motCommonHangWall(GObj *volatile self);
void motCommonHangCliff(GObj *volatile self);
void motCommonRopeTurnSpecialR(GObj *volatile self);
void motCommonRopeTurnSpecialL(GObj *volatile self);
void motCommonTruckLeverLoop(GObj *volatile self);
void motCommonTruckLeverPull(GObj *volatile self);
void motCommonTruckLeverPush(GObj *volatile self);
void funcCommonRopeBefore(GObj *self, int mail, GObj *chain);
void afterCommonRope(GObj *volatile self);
void extraCommonNull(GObj *volatile self);
void extraCommonCall(GObj *volatile self);
void funcCommonWayOn(GObj *self);
void funcCommonSofaWakeup(GObj *self);
int _ACTMotReqResult(GObj *self, int mot);
inline float *test_CURRENTORIENT(GObj *self);
inline float *test_CURRENTROOT(GObj *self);
void StartCorrectPosition(GObj *self, float *pos, float *dir, int mode, float t);
int IsCorrectPosition(GObj *self);
void ControlMotionOrient(int id, int mot);
int FloorIsTruck(GObj *self);
void _ACTMotDir_V(void *self, void *dir);
void ACTMotDirToWall(GObj *self);
void SetCorrectOrientOfChain(void *self);
void actAfterForceRope(GObj *volatile self);
inline void actAfterForceRopeSwing(GObj *volatile self);
static inline void actAfterRopeJump(GObj *volatile self);
static inline void afterCommonRopeCliff(GObj *self);
static inline void afterCommonRopeTurnSpecial(GObj *volatile self);
inline void actAfterDown(GObj *volatile self);
void afterCommonCling(ICO_WORD_PTR(GObj *) volatile self);
void actAfterSlip(int x);
inline void afterCommonRevive(ICO_WORD_PTR(GObj *) volatile self);
inline void afterCommonStone(GObj *volatile self);
inline void afterCommonBox(GObj *volatile self);
void afterCommonBar(GObj *volatile self);
static inline void actAfterJump(GObj *volatile self);
inline void actAfterFall(GObj *volatile self);
inline void actAfterFly(GObj *volatile self);
static inline void ClipCollisionWithField(ClipWork *work);
inline void afterCommonOneWall(int x);
int ACTCheckFlagAttack(GObj *self);
static inline void afterCommonBecarry(GObj *volatile self);
inline void afterCommonTruckLever(GObj *volatile self);

#include "commonact.h"
#include "debug.h"
#include "gobj.h"
#include "obj_manager.h"
#include "act-env.h"
#include "act.h"
#include "boyact.h"
#include "girl_act.h"
#include "brain.h"
#include "mail-add-data.h"
#include "gflag.h"
#include "Matrix.h"
#include "Primitive.h"
#include "boy.h"
#include "cage.h"
#include "darkVolume.h"
#include "lineManager.h"
#include "motionOrientManager.h"
#include "rotObject.h"
#include "torch.h"
#include <libvu0.h>
#include "geometryManager.h"
#include "typedef.h"
#include "act-game.h"
#include "matrixDrive.h"
#include "sugiCommon.h"
#include "layout_action.h"
#include "script.h"
#include "motionFileManager.h"
#include "GifPacket.h"
#include "st25a.h"
#include <string.h>
#include "gamesys.h"
#include "ico_gamestate.h" /* port: achievement signals */
#include "generator.h"
#include "debug_exception.h"
#include "gv.h"
#include "box.h"
#include "quaternion.h"
#include "main.h"
#include "fieldCollision.h"
#include "chain.h"
#include "motionManager2.h"
#include "weapon.h"
#include "act-way.h"
#include "pad.h"
#include "s_init.h"
#include "clipCollisionManager.h"
#include "layout_texture.h"
#include "flyManager.h"
#include "tableSin.h"

/* PC port: the climb mail hands the enemy's climb wall over as an orient
   target, copying a MotOriTarget out of ClimbCol (wallSrc, wall: the
   target's WallCfg); the host layouts must agree (tools/template_audit.py) */
ICO_LAYOUT_SIZE(MotOriTarget, ClimbCol);

ICO_LAYOUT_AT(MotOriTarget, wall.o, ClimbCol, wallSrc);

ICO_LAYOUT_AT(MotOriTarget, wall.elem, ClimbCol, wall);

static void DamageFunc(GObj *self);
static void TestCageUpDown(GObj *cage, GObj *gobj);

typedef struct { /* field names derived */
    int a, b, c;
} Blob12; /* derived name */

typedef struct { /* field names derived */
    int w[6];
} SlowrunRec; /* derived name */

void ACTSetPositionWithFitting(void *self, float *pos)
{
    SetDirectRootPosition(self, pos);
}

static void ACTSetPositionNoFitting(void *self, float *pos)
{
    SetDirectRootPositionNoFitting(self, pos);
}

void ACTSetPositionNodeWithFitting(void *self, int node, float *pos, float t)
{
    SetDirectRootPositionWithNodePoint(self, node, pos, t);
}

static int ChangeMailInLadder_ntsc(GObj *self, int mail)
{
    float p[4];
    float q[4];
    int ret = mail;
    int flag = 0;

    if (boyGObj != 0 && girlGObj != 0) {
        if (self == boyGObj) {
            if (GOBJ_ACT(self)->actMode == 38) {
                flag = (GOBJ_ACT(girlGObj)->actMode == 38);
            }
        }
        if (self == girlGObj) {
            if (GOBJ_ACT(self)->actMode == 38) {
                flag = 1;
            }
        }
        if (flag != 0 &&
            _DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT(girlGObj)) < 3600.0f) {
            if (self == boyGObj) {
                p[0] = test_CURRENTROOT(self)[0];
                p[1] = test_CURRENTROOT(boyGObj)[1];
                p[2] = test_CURRENTROOT(boyGObj)[2];
                q[0] = test_CURRENTROOT(girlGObj)[0];
                q[1] = test_CURRENTROOT(girlGObj)[1];
                q[2] = test_CURRENTROOT(girlGObj)[2];
            } else {
                p[0] = test_CURRENTROOT(girlGObj)[0];
                p[1] = test_CURRENTROOT(girlGObj)[1];
                p[2] = test_CURRENTROOT(girlGObj)[2];
                q[0] = test_CURRENTROOT(boyGObj)[0];
                q[1] = test_CURRENTROOT(boyGObj)[1];
                q[2] = test_CURRENTROOT(boyGObj)[2];
            }
            switch (mail) {
            case 308:
                if (q[1] < p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < 200.0f) {
                    ret = 314;
                }
                break;
            case 309:
                if (q[1] > p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < 200.0f) {
                    ret = 314;
                }
                break;
            }
        }
    }
    return ret;
}

static int ChangeMailInLadder_jun26(GObj *self, int mail)
{
    float p[4];
    float q[4];
    int ret = mail;
    int flag = 0;

    if (boyGObj != 0 && girlGObj != 0) {
        if (self == boyGObj) {
            if (GOBJ_ACT(self)->actMode == 38) {
                flag = (GOBJ_ACT(girlGObj)->actMode == 38);
            }
        }
        if (self == girlGObj) {
            if (GOBJ_ACT(self)->actMode == 38) {
                flag = 1;
            }
        }
        if (flag != 0 &&
            _DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT(girlGObj)) < 3600.0f) {
            if (self == boyGObj) {
                p[0] = test_CURRENTROOT(self)[0];
                p[1] = test_CURRENTROOT(boyGObj)[1];
                p[2] = test_CURRENTROOT(boyGObj)[2];
                q[0] = test_CURRENTROOT(girlGObj)[0];
                q[1] = test_CURRENTROOT(girlGObj)[1];
                q[2] = test_CURRENTROOT(girlGObj)[2];
            } else {
                p[0] = test_CURRENTROOT(girlGObj)[0];
                p[1] = test_CURRENTROOT(girlGObj)[1];
                p[2] = test_CURRENTROOT(girlGObj)[2];
                q[0] = test_CURRENTROOT(boyGObj)[0];
                q[1] = test_CURRENTROOT(boyGObj)[1];
                q[2] = test_CURRENTROOT(boyGObj)[2];
            }
            switch (mail) {
            case 295:
                if (q[1] < p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < 200.0f) {
                    ret = 301;
                }
                break;
            case 296:
                if (q[1] > p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < 200.0f) {
                    ret = 301;
                }
                break;
            }
        }
    }
    return ret;
}

static int ChangeMailInLadder_aug6(GObj *self, int mail)
{
    float p[4];
    float q[4];
    int ret = mail;
    int flag = 0;

    if (boyGObj != 0 && girlGObj != 0) {
        if (self == boyGObj) {
            if (GOBJ_ACT(self)->actMode == 38) {
                flag = (GOBJ_ACT(girlGObj)->actMode == 38);
            }
        }
        if (self == girlGObj) {
            if (GOBJ_ACT(self)->actMode == 38) {
                flag = 1;
            }
        }
        if (flag != 0 &&
            _DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT(girlGObj)) < 3600.0f) {
            if (self == boyGObj) {
                p[0] = test_CURRENTROOT(self)[0];
                p[1] = test_CURRENTROOT(boyGObj)[1];
                p[2] = test_CURRENTROOT(boyGObj)[2];
                q[0] = test_CURRENTROOT(girlGObj)[0];
                q[1] = test_CURRENTROOT(girlGObj)[1];
                q[2] = test_CURRENTROOT(girlGObj)[2];
            } else {
                p[0] = test_CURRENTROOT(girlGObj)[0];
                p[1] = test_CURRENTROOT(girlGObj)[1];
                p[2] = test_CURRENTROOT(girlGObj)[2];
                q[0] = test_CURRENTROOT(boyGObj)[0];
                q[1] = test_CURRENTROOT(boyGObj)[1];
                q[2] = test_CURRENTROOT(boyGObj)[2];
            }
            switch (mail) {
            case 304:
                if (q[1] < p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < 200.0f) {
                    ret = 310;
                }
                break;
            case 305:
                if (q[1] > p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < 200.0f) {
                    ret = 310;
                }
                break;
            }
        }
    }
    return ret;
}

static int ChangeMailInLadder(GObj *self, int mail)
{
    if (ICO_JUN26) {
        return ChangeMailInLadder_jun26(self, mail);
    }
    if (ICO_NTSC) {
        return ChangeMailInLadder_ntsc(self, mail);
    }
    if (ICO_AUG6) {
        return ChangeMailInLadder_aug6(self, mail);
    }
    float p[4];
    float q[4];
    Act *s = GOBJ_ACT(self);
    int ret = mail;
    int flag = 0;
    float lim1;
    float lim2;

    if (boyGObj != 0 && girlGObj != 0) {
        if (self == boyGObj) {
            if (s->actMode == 38) {
                flag = (GOBJ_ACT(girlGObj)->actMode == 38);
            }
        }
        if (self == girlGObj) {
            if (s->actMode == 38) {
                flag = 1;
            }
        }
        if (flag != 0 &&
            _DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT(girlGObj)) < 3600.0f) {
            lim1 = self == boyGObj ? 175.0f : 225.0f;
            lim2 = self == boyGObj ? 175.0f : 210.0f;
            if (self == boyGObj) {
                p[0] = test_CURRENTROOT(self)[0];
                p[1] = test_CURRENTROOT(boyGObj)[1];
                p[2] = test_CURRENTROOT(boyGObj)[2];
                q[0] = test_CURRENTROOT(girlGObj)[0];
                q[1] = test_CURRENTROOT(girlGObj)[1];
                q[2] = test_CURRENTROOT(girlGObj)[2];
            } else {
                p[0] = test_CURRENTROOT(girlGObj)[0];
                p[1] = test_CURRENTROOT(girlGObj)[1];
                p[2] = test_CURRENTROOT(girlGObj)[2];
                q[0] = test_CURRENTROOT(boyGObj)[0];
                q[1] = test_CURRENTROOT(boyGObj)[1];
                q[2] = test_CURRENTROOT(boyGObj)[2];
            }
            switch (mail) {
            case 0x14A:
                if (q[1] < p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < lim2) {
                    s->flags18.ll |= (1ULL << 36);
                    ret = 0x150;
                }
                break;
            case 0x14B:
                if (q[1] > p[1] && (q[1] - p[1] < 0.0f ? -(q[1] - p[1]) : q[1] - p[1]) < lim1) {
                    s->flags18.ll |= (1ULL << 37);
                    ret = 0x150;
                }
                break;
            }
        }
    }
    return ret;
}

/* PC port: port/game/options.c: [gameplay] shadow_speed, the factor 0.75 to 1.5 */
extern float ico_opt_shadow_speed_factor(void);
extern float ico_opt_shadow_turn_limit(int kind, int motion, float s);
/* motionOrientManager.h declares none of the motion tables */
extern MotionDef motionKind[];

/* a static inline used only by _ACTCorrectMsg */
static inline int GetHitDirIdx(GObj *self) /* derived name */
{
    float *p = GOBJ_ACT(self)->attackDir;
    int a = _RotyGV(test_CURRENTORIENT(self), p);

    if (-45 <= a && a <= 45) {
        return 0;
    }
    if (a < -134 || 134 < a) {
        return 1;
    }
    if (46 <= a && a <= 134) {
        return 2;
    }
    if (-134 <= a) {
        if (a <= -46) {
            return 3;
        }
    }
    return 0;
}

/* PC port: port/game/variants.h: Automatic guard (0: a hit from the front on Ico
   lands as a hit from behind does; the guard rule of every other actor is the
   game's) */
extern int ico_variant_auto_guard(void);

static int _ACTCorrectMsg_jun26(GObj *self, int msg, void *param)
{
    float pos[4];
    Act *sk = GOBJ_ACT(self);
    int fast = _ACTGame_GetParamF(1) < GOBJ_SUB(self)->ctrl.groundHeight;

    switch (msg) {
    case 295:
    case 296:
        msg = ChangeMailInLadder(self, msg);
        break;
    case 216:
        if ((int)sk->flags20.ll & 1) {
            msg = 215;
        }
        break;
    case 207:
        if ((int)sk->flags20.ll & 1) {
            msg = 209;
        }
        break;
    case 208:
        if ((int)sk->flags20.ll & 1) {
            msg = 210;
        }
        break;
    case 307:
    case 308:
    case 309:
        if (gameover_flag != 0) {
            msg = 368;
        }
        break;
    case 183:
        if (sk->msgBlockTimer != 0) {
            msg = 368;
        }
        break;
    case 156:
        if (fast) {
            msg = 368;
        }
        break;
    case 26:
        if (GOBJ_SUB(self)->ctrl.waterDepth < 135.0f) {
            msg = 368;
        }
        /* fallthrough */
    case 195:
        if (self->kind == 4) {
            msg = 199;
        }
        break;
    case 21:
        if (sk->actMode == 62 && param == sk->lastChain) {
            msg = 368;
        }
        if (fast) {
            msg = 368;
        }
        break;
    case 7:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->modeBits.word >> 19) & 7) {
            if (sk->heldItem.i != 0) {
                msg = 284;
            }
        }
        break;
    case 10: {
        int iv = (int)GOBJ_SUB(self)->ctrl.fallHeight;
        int flagA = 0;
        int flagB = 0;

        if (!(((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 25) & 1)) {
            msg = 368;
            break;
        }
        if (iv < 130) {
            iosOmSendMail(self, 55, param);
        }
        if (self == girlGObj && ACTGame_FLAG_TETSUNAGI()) {
            iosOmSendMail(self, 54, param);
            if (iv < 130) {
                iosOmSendMail(self, 53, param);
            }
        }
        if (_ACTGame_GetParamF(1) < (float)iv) {
            flagA = 1;
        } else if (_ACTGame_GetParamF(0) < (float)iv) {
            flagB = 1;
        }
        switch (sk->actMode) {
        case 91:
            flagB = 1;
            break;
        case 92:
            flagA = 1;
            break;
        }
        if (flagA) {
            msg = 42;
        } else if (flagB) {
            msg = 41;
        }
        break;
    }
    case 14:
        debug_StdPrintfDummy("critical hit to boss!!!");
        if (GOBJ_ACT(self)->enemy->bossLife <= 1) {
            msg = 265;
        } else if (GOBJ_SUB(self)->ctrl.motion == 977) {
            msg = 259;
        } else {
            msg = 258;
        }
        break;
    case 13: {
        float d = sk->life - (float)GOBJ_ACT(self)->damage;

        if (self == boyGObj) {
            d = sk->life = 100.0f;
        }
        if (GOBJ_ACT(self)->unguardable != 0) {
            debug_StdPrintfDummy("!!! unable guard flag get\n");
        }
        if (stage_no == 83 || debug_use_new_queen_battle != 0) {
            if (GOBJ_ACT(self)->stoneHit != 0) {
                if (ACTGame_NoWeapon(self) != 0 && sk->actMode != 14) {
                    msg = 101;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    BoySekikaTexScroll();
                    GOBJ_ACT(self)->enemy->stoneHitNoWeapon += 1;
                    break;
                } else {
                    msg = 256;
                    GOBJ_ACT(self)->enemy->stoneHitWeapon += 1;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    break;
                }
            }
        }
        if (_AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir) < 60 &&
            (self != boyGObj || ico_variant_auto_guard()) && sk->actMode != 15 &&
            sk->actMode != 20 && GOBJ_ACT(self)->unguardable == 0 &&
            !((int)(sk->flags18.ll >> 45) & 1)) {
            iosOmSendMail(self, 256, param);
            debug_StdPrintfDummy("guard mail\n");
        } else {
            debug_StdPrintfDummy("guard error=[%d][%d][%d][%d]\n",
                                 _AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir),
                                 sk->actMode, 15, 20);
        }
        if (GOBJ_ACT(self)->stoneHit != 0) {
            GOBJ_ACT(self)->enemy->stoneLevel += 1;
            GOBJ_ACT(self)->enemy->liftLevel = 10;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3) {
            if (GOBJ_ACT(self)->enemy->slowTimer <= 0) {
                DamageFunc(self);
                iosPadActRequest(boyPad, 2);
                pos[0] = test_CURRENTROOT(self)[0];
                pos[1] = test_CURRENTROOT(self)[1];
                pos[2] = test_CURRENTROOT(self)[2];
                soundSeDefPlay(382, 0, pos, 1);
            }
            msg = 368;
            GOBJ_ACT(self)->enemy->slowTimer = 60;
            break;
        }
        if (self->kind == 4 && sk->actMode == 16 &&
            (char *)GOBJ_ACT(self)->enemy->clingTarget == (char *)girlGObj) {
            msg = 192;
            break;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind != 3 &&
            EnemyGetNSafeParts(self) < 8) {
            msg = 265;
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (d < 0.0f) {
            msg = 265;
            if (self == boyGObj) {
                msg = 264;
                sk->life = 100.0f;
            }
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (GOBJ_ACT(self)->downHit != 0 || _ACTCharStatus_Check(self, 12) != 0) {
            msg = 264;
            debug_StdPrintfDummy("down!!!!!!!!!!!\n");
            break;
        }
        {
            int dir = GetHitDirIdx(self);

            msg = dir + 260;
            debug_StdPrintfDummy("damage!!!!!!!!!!!  %d\n", dir);
        }
        break;
    }
    }
    return msg;
}

static int _ACTCorrectMsg_aug6(GObj *self, int msg, void *param)
{
    float pos[4];
    Act *sk = GOBJ_ACT(self);
    int fast = _ACTGame_GetParamF(2) < GOBJ_SUB(self)->ctrl.groundHeight;

    switch (msg) {
    case 240:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 9) & 1) {
            msg = 384;
            debug_StdPrintfDummy("ignore");
        }
        break;
    case 278:
        if (sk->actMode == 5 && ((int *)GOBJ_WORK(self)->modeHist)[0] == 26) {
            msg = 384;
        }
        break;
    case 277:
        if (sk->actMode == 1 && ((long long *)GOBJ_WORK(self)->modeHist)[0] == 0x1A00000005LL) {
            msg = 384;
        }
        break;
    case 304:
    case 305:
        msg = ChangeMailInLadder(self, msg);
        break;
    case 221:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 5) & 1) {
            msg = 384;
        } else if ((int)(sk->flags20.ll >> 2) & 1) {
            msg = 220;
        }
        break;
    case 222:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 5) & 1) {
            msg = 384;
        }
        break;
    case 212:
        if (GOBJ_WORK(self)->turnTimer != 0) {
            msg = 384;
        } else if ((int)(sk->flags20.ll >> 2) & 1) {
            msg = 214;
        }
        break;
    case 213:
        if (GOBJ_WORK(self)->turnTimer2 != 0) {
            msg = 384;
        } else if ((int)(sk->flags20.ll >> 2) & 1) {
            msg = 215;
        }
        break;
    case 316:
    case 317:
    case 318:
        if (gameover_flag != 0) {
            msg = 384;
        }
        break;
    case 186:
        if (sk->msgBlockTimer != 0) {
            msg = 384;
        }
        break;
    case 159:
        if (fast) {
            msg = 384;
        }
        break;
    case 26:
        if (GOBJ_SUB(self)->ctrl.waterDepth < (self == boyGObj ? 110.0f : 135.0f)) {
            msg = 384;
        }
        /* fallthrough */
    case 199:
        if (self->kind == 4) {
            msg = 204;
            if (self->labelId == 3415) {
                msg = 384;
            }
        }
        break;
    case 200:
        if (self->kind == 4) {
            msg = 204;
            if (self->labelId == 3415) {
                msg = 384;
                if (13 <= sk->frame) {
                    msg = 30;
                    iosOmSendMail(self, 29, param);
                }
            }
        }
        break;
    case 21:
        if (sk->actMode == 62 && param == sk->lastChain) {
            msg = 384;
        }
        if (fast) {
            msg = 384;
        }
        if (IsAbleChainHang(param) == 0) {
            msg = 384;
        }
        break;
    case 20:
        if (IsAbleChainHang(param) == 0) {
            msg = 384;
        }
        break;
    case 7:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->modeBits.word >> 19) & 7) {
            if (sk->heldItem.i != 0) {
                msg = 293;
            }
        }
        break;
    case 10: {
        int iv = ps2_ftoi(GOBJ_SUB(self)->ctrl.fallHeight); /* EE cvt.w.s saturates */
        int flagA = 0;
        int flagB = 0;

        if (120.0f < GOBJ_SUB(self)->ctrl.fallHeight) {
            ACTWay_SetBeginPositionIllegal(self);
            /* disabled in retail: the way-begin-position (WBP) report of the
               landing */
            if (0) {
                debug_StdPrintfDummy("WBP set [landing]\n");
            }
        }
        if (!(((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 25) & 1)) {
            msg = 384;
            break;
        }
        if (iv < 130) {
            iosOmSendMail(self, 56, param);
        }
        if (self == girlGObj && ACTGame_FLAG_TETSUNAGI()) {
            iosOmSendMail(self, 55, param);
            if (iv < 130) {
                iosOmSendMail(self, 54, param);
            }
        }
        if (_ACTGame_GetParamF(2) < (float)iv) {
            flagA = 1;
        } else if (_ACTGame_GetParamF(1) < (float)iv) {
            flagB = 1;
        }
        switch (sk->actMode) {
        case 92:
            flagB = 1;
            break;
        case 93:
            flagA = 1;
            break;
        }
        if (flagA) {
            msg = 43;
        } else if (flagB) {
            msg = 42;
        }
        break;
    }
    case 14:
        debug_StdPrintfDummy("critical hit to boss!!!");
        if (GOBJ_ACT(self)->enemy->bossLife <= 1) {
            msg = 273;
        } else {
            msg = 266;
        }
        break;
    case 13: {
        float d = sk->life - (float)GOBJ_ACT(self)->damage;

        if (self == boyGObj) {
            d = sk->life = 100.0f;
        }
        if (GOBJ_ACT(self)->unguardable != 0) {
            debug_StdPrintfDummy("!!! unable guard flag get\n");
        }
        if (stage_no == 83 || debug_use_new_queen_battle != 0) {
            if (GOBJ_ACT(self)->stoneHit != 0) {
                if (ACTGame_NoWeapon(self) != 0 && sk->actMode != 14) {
                    msg = 102;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    BoySekikaTexScroll();
                    GOBJ_ACT(self)->enemy->stoneHitNoWeapon += 1;
                    break;
                } else {
                    msg = 263;
                    GOBJ_ACT(self)->enemy->stoneHitWeapon += 1;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    break;
                }
            }
        }
        if (_AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir) < 60 &&
            (self != boyGObj || ico_variant_auto_guard()) && sk->actMode != 15 &&
            sk->actMode != 20 && GOBJ_ACT(self)->unguardable == 0 &&
            !((int)(sk->flags18.ll >> 46) & 1)) {
            iosOmSendMail(self, 264, param);
            debug_StdPrintfDummy("guard mail\n");
        } else {
            debug_StdPrintfDummy("guard error=[%d][%d][%d][%d]\n",
                                 _AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir),
                                 sk->actMode, 15, 20);
        }
        if (GOBJ_ACT(self)->stoneHit != 0) {
            GOBJ_ACT(self)->enemy->stoneLevel += 1;
            GOBJ_ACT(self)->enemy->liftLevel = 10;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3) {
            if (GOBJ_ACT(self)->enemy->slowTimer <= 0) {
                DamageFunc(self);
                iosPadActRequest(boyPad, 2);
                pos[0] = test_CURRENTROOT(self)[0];
                pos[1] = test_CURRENTROOT(self)[1];
                pos[2] = test_CURRENTROOT(self)[2];
                soundSeDefPlay(382, 0, pos, 1);
            }
            msg = 384;
            GOBJ_ACT(self)->enemy->slowTimer = 60;
            break;
        }
        if (self == boyGObj && ((struct GObj *)param)->kind == 17) {
            msg = 384;
            break;
        }
        if (self->kind == 4 && sk->actMode == 16 &&
            (char *)GOBJ_ACT(self)->enemy->clingTarget == (char *)girlGObj) {
            msg = 196;
            break;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind != 3 &&
            EnemyGetNSafeParts(self) < 8) {
            msg = 273;
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (d < 0.0f) {
            msg = 273;
            if (self == boyGObj) {
                msg = 272;
                sk->life = 100.0f;
            }
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (GOBJ_ACT(self)->downHit != 0 || _ACTCharStatus_Check(self, 14) != 0) {
            msg = 272;
            debug_StdPrintfDummy("down!!!!!!!!!!!\n");
            break;
        }
        {
            int dir = GetHitDirIdx(self);

            msg = dir + 268;
            debug_StdPrintfDummy("damage!!!!!!!!!!!  %d\n", dir);
        }
        break;
    }
    }
    return msg;
}

static int _ACTCorrectMsg_ntsc(GObj *self, int msg, void *param)
{
    float pos[4];
    Act *sk = GOBJ_ACT(self);
    int fast = _ACTGame_GetParamF(2) < GOBJ_SUB(self)->ctrl.groundHeight;

    switch (msg) {
    case 42:
        if (!(((int)(sk->flags18.ll >> 48) & 1) &&
              GOBJ_WORK(self)->fallDamageHeight < GOBJ_SUB(self)->ctrl.groundHeight)) {
            msg = 388;
        }
        break;
    case 243:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 9) & 1) {
            msg = 388;
            debug_StdPrintfDummy("ignore");
        }
        break;
    case 281:
        if (sk->actMode == 5 && ((int *)GOBJ_WORK(self)->modeHist)[0] == 26) {
            msg = 388;
        }
        break;
    case 280:
        if (sk->actMode == 1 && ((long long *)GOBJ_WORK(self)->modeHist)[0] == 0x1A00000005LL) {
            msg = 388;
        }
        break;
    case 308:
    case 309:
        msg = ChangeMailInLadder(self, msg);
        break;
    case 224:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 5) & 1) {
            msg = 388;
        } else if ((int)(sk->flags20.ll >> 4) & 1) {
            msg = 223;
        }
        break;
    case 225:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 5) & 1) {
            msg = 388;
        }
        break;
    case 215:
        if (GOBJ_WORK(self)->turnTimer != 0) {
            msg = 388;
        } else if ((int)(sk->flags20.ll >> 4) & 1) {
            msg = 217;
        }
        break;
    case 216:
        if (GOBJ_WORK(self)->turnTimer2 != 0) {
            msg = 388;
        } else if ((int)(sk->flags20.ll >> 4) & 1) {
            msg = 218;
        }
        break;
    case 320:
    case 321:
    case 322:
        if (gameover_flag != 0) {
            msg = 388;
        }
        break;
    case 189:
        if (sk->msgBlockTimer != 0) {
            msg = 388;
        }
        break;
    case 161:
        if (fast) {
            msg = 388;
        }
        if (((int)(sk->flags18.ll >> 48) & 1) &&
            GOBJ_SUB(self)->ctrl.groundHeight < GOBJ_WORK(self)->fallDamageHeight) {
            msg = 388;
        }
        break;
    case 26:
        if (GOBJ_SUB(self)->ctrl.waterDepth < (self == boyGObj ? 110.0f : 135.0f)) {
            msg = 388;
        }
        /* fallthrough */
    case 202:
        if (self->kind == 4) {
            msg = 207;
            if ((int)(sk->flags20.ll >> 17) & 1) {
                msg = 388;
            }
        }
        break;
    case 203:
        if (self->kind == 4) {
            msg = 207;
            if ((int)(sk->flags20.ll >> 17) & 1) {
                msg = 388;
                if (13 <= sk->frame) {
                    msg = 30;
                    iosOmSendMail(self, 29, param);
                }
            }
        }
        break;
    case 21:
        if (sk->actMode == 62 && param == sk->lastChain) {
            msg = 388;
        }
        if (fast) {
            msg = 388;
        }
        if (IsAbleChainHang(param) == 0) {
            msg = 388;
        }
        if (((int)(sk->flags18.ll >> 48) & 1) &&
            GOBJ_SUB(self)->ctrl.groundHeight < GOBJ_WORK(self)->fallDamageHeight) {
            msg = 388;
        }
        break;
    case 20:
        if (IsAbleChainHang(param) == 0) {
            msg = 388;
        }
        if (((int)(sk->flags18.ll >> 48) & 1) &&
            GOBJ_SUB(self)->ctrl.groundHeight < GOBJ_WORK(self)->fallDamageHeight) {
            msg = 388;
        }
        break;
    case 7:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->modeBits.word >> 19) & 7) {
            if (sk->heldItem.i != 0) {
                msg = 296;
            }
        }
        break;
    case 10: {
        int iv = ps2_ftoi(GOBJ_SUB(self)->ctrl.fallHeight); /* EE cvt.w.s saturates */
        int flagA = 0;
        int flagB = 0;

        if (120.0f < GOBJ_SUB(self)->ctrl.fallHeight) {
            ACTWay_SetBeginPositionIllegal(self);
            /* disabled in retail: the way-begin-position (WBP) report of the
               landing */
            if (0) {
                debug_StdPrintfDummy("WBP set [landing]\n");
            }
        }
        if (!(((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 25) & 1)) {
            msg = 388;
            break;
        }
        if (iv < 130) {
            iosOmSendMail(self, 57, param);
        }
        if (self == girlGObj && ACTGame_FLAG_TETSUNAGI()) {
            iosOmSendMail(self, 56, param);
            if (iv < 130) {
                iosOmSendMail(self, 55, param);
            }
        }
        if (_ACTGame_GetParamF(2) < (float)iv) {
            flagA = 1;
        } else if (_ACTGame_GetParamF(1) < (float)iv) {
            flagB = 1;
        }
        switch (sk->actMode) {
        case 92:
            flagB = 1;
            break;
        case 93:
            flagA = 1;
            break;
        }
        if (flagA) {
            msg = 44;
        } else if (flagB) {
            msg = 43;
        }
        break;
    }
    case 14:
        debug_StdPrintfDummy("critical hit to boss!!!");
        if (GOBJ_ACT(self)->enemy->bossLife <= 1) {
            msg = 276;
        } else {
            msg = 269;
        }
        break;
    case 13: {
        float d = sk->life - (float)GOBJ_ACT(self)->damage;

        if (self == boyGObj) {
            d = sk->life = 100.0f;
        }
        if (GOBJ_ACT(self)->unguardable != 0) {
            debug_StdPrintfDummy("!!! unable guard flag get\n");
        }
        if (stage_no == 83 || debug_use_new_queen_battle != 0) {
            if (GOBJ_ACT(self)->stoneHit != 0) {
                if (ACTGame_NoWeapon(self) != 0 && sk->actMode != 14) {
                    msg = 103;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    BoySekikaTexScroll();
                    GOBJ_ACT(self)->enemy->stoneHitNoWeapon += 1;
                    break;
                } else {
                    msg = 266;
                    GOBJ_ACT(self)->enemy->stoneHitWeapon += 1;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    break;
                }
            }
        }
        if (_AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir) < 60 &&
            (self != boyGObj || ico_variant_auto_guard()) && sk->actMode != 15 &&
            sk->actMode != 20 && GOBJ_ACT(self)->unguardable == 0 &&
            !((int)(sk->flags18.ll >> 46) & 1)) {
            iosOmSendMail(self, 267, param);
            debug_StdPrintfDummy("guard mail\n");
        } else {
            debug_StdPrintfDummy("guard error=[%d][%d][%d][%d]\n",
                                 _AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir),
                                 sk->actMode, 15, 20);
        }
        if (GOBJ_ACT(self)->stoneHit != 0) {
            GOBJ_ACT(self)->enemy->stoneLevel += 1;
            GOBJ_ACT(self)->enemy->liftLevel = 10;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3) {
            if (GOBJ_ACT(self)->enemy->slowTimer <= 0) {
                DamageFunc(self);
                iosPadActRequest(boyPad, 2);
                pos[0] = test_CURRENTROOT(self)[0];
                pos[1] = test_CURRENTROOT(self)[1];
                pos[2] = test_CURRENTROOT(self)[2];
                soundSeDefPlay(382, 0, pos, 1);
            }
            msg = 388;
            GOBJ_ACT(self)->enemy->slowTimer = 60;
            break;
        }
        if (self == boyGObj && ((struct GObj *)param)->kind == 17) {
            msg = 388;
            break;
        }
        if (self->kind == 4 && sk->actMode == 16 &&
            (char *)GOBJ_ACT(self)->enemy->clingTarget == (char *)girlGObj) {
            msg = 199;
            break;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind != 3 &&
            EnemyGetNSafeParts(self) < 8) {
            msg = 276;
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (d < 0.0f) {
            msg = 276;
            if (self == boyGObj) {
                msg = 275;
                sk->life = 100.0f;
            }
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (GOBJ_ACT(self)->downHit != 0 || _ACTCharStatus_Check(self, 14) != 0) {
            msg = 275;
            debug_StdPrintfDummy("down!!!!!!!!!!!\n");
            break;
        }
        {
            int dir = GetHitDirIdx(self);

            msg = dir + 271;
            debug_StdPrintfDummy("damage!!!!!!!!!!!  %d\n", dir);
        }
        break;
    }
    }
    return msg;
}

int _ACTCorrectMsg(GObj *self, int msg, void *param)
{
    if (ICO_JUN26) {
        return _ACTCorrectMsg_jun26(self, msg, param);
    }
    if (ICO_NTSC) {
        return _ACTCorrectMsg_ntsc(self, msg, param);
    }
    if (ICO_AUG6) {
        return _ACTCorrectMsg_aug6(self, msg, param);
    }
    float pos[4];
    Act *sk = GOBJ_ACT(self);
    int fast = _ACTGame_GetParamF(2) < GOBJ_SUB(self)->ctrl.groundHeight;

    switch (msg) {
    case 309:
        if (!(((int)(sk->flags18.ll >> 53) & 1) &&
              GOBJ_WORK(self)->fallDamageHeight < GOBJ_SUB(self)->ctrl.groundHeight)) {
            msg = 418;
        }
        break;
    case 42:
        if (!(((int)(sk->flags18.ll >> 53) & 1) &&
              GOBJ_WORK(self)->fallDamageHeight < GOBJ_SUB(self)->ctrl.groundHeight)) {
            msg = 418;
        }
        break;
    case 259:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 9) & 1) {
            msg = 418;
        }
        break;
    case 298:
        if (sk->actMode == 5 && ((int *)GOBJ_WORK(self)->modeHist)[0] == 26) {
            msg = 418;
        }
        break;
    case 297:
        if (sk->actMode == 1 && ((long long *)GOBJ_WORK(self)->modeHist)[0] == 0x1A00000005LL) {
            msg = 418;
        }
        break;
    case 330:
    case 331:
        msg = ChangeMailInLadder(self, msg);
        break;
    case 240:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 5) & 1) {
            msg = 418;
        } else if ((int)(sk->flags20.ll >> 14) & 1) {
            msg = 239;
        }
        break;
    case 241:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 5) & 1) {
            msg = 418;
        }
        break;
    case 231:
        if (GOBJ_WORK(self)->turnTimer != 0) {
            msg = 418;
        } else if ((int)(sk->flags20.ll >> 14) & 1) {
            msg = 233;
        }
        break;
    case 232:
        if (GOBJ_WORK(self)->turnTimer2 != 0) {
            msg = 418;
        } else if ((int)(sk->flags20.ll >> 14) & 1) {
            msg = 234;
        }
        break;
    case 348:
    case 349:
    case 350:
        if (gameover_flag != 0) {
            msg = 418;
        }
        break;
    case 205:
        if (sk->msgBlockTimer != 0) {
            msg = 418;
        }
        break;
    case 174:
        if (fast) {
            msg = 418;
        }
        if (((int)(sk->flags18.ll >> 53) & 1) &&
            GOBJ_SUB(self)->ctrl.groundHeight < GOBJ_WORK(self)->fallDamageHeight) {
            msg = 418;
        }
        break;
    case 26:
        if (GOBJ_SUB(self)->ctrl.waterDepth < (self == boyGObj ? 110.0f : 135.0f)) {
            msg = 418;
        }
        /* fallthrough */
    case 218:
        if (self->kind == 4) {
            msg = 223;
            if ((int)(sk->flags20.ll >> 30) & 1) {
                msg = 418;
            }
        }
        break;
    case 219:
        if (self->kind == 4) {
            msg = 223;
            if ((int)(sk->flags20.ll >> 30) & 1) {
                msg = 418;
                if (13 <= sk->frame) {
                    msg = 30;
                    iosOmSendMail(self, 29, param);
                }
            }
        }
        break;
    case 21:
        if (sk->actMode == 62 && param == sk->lastChain) {
            msg = 418;
        }
        if (fast) {
            msg = 418;
        }
        if (IsAbleChainHang(param) == 0) {
            msg = 418;
        }
        if (((int)(sk->flags18.ll >> 53) & 1) &&
            GOBJ_SUB(self)->ctrl.groundHeight < GOBJ_WORK(self)->fallDamageHeight) {
            msg = 418;
        }
        break;
    case 20:
        if (IsAbleChainHang(param) == 0) {
            msg = 418;
        }
        if (((int)(sk->flags18.ll >> 53) & 1) &&
            GOBJ_SUB(self)->ctrl.groundHeight < GOBJ_WORK(self)->fallDamageHeight) {
            msg = 418;
        }
        break;
    case 7:
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->modeBits.word >> 19) & 7) {
            if (sk->heldItem.i != 0) {
                msg = 315;
            }
        }
        break;
    case 10: {
        int iv = ps2_ftoi(GOBJ_SUB(self)->ctrl.fallHeight); /* EE cvt.w.s saturates */
        int flagA = 0;
        int flagB = 0;

        if (120.0f < GOBJ_SUB(self)->ctrl.fallHeight) {
            ACTWay_SetBeginPositionIllegal(self);
            /* disabled in retail: the way-begin-position (WBP) report of the
               landing */
            if (0) {
                debug_StdPrintfDummy("WBP set [landing]\n");
            }
        }
        if (!(((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 25) & 1)) {
            msg = 418;
            break;
        }
        if (iv < 130) {
            iosOmSendMail(self, 59, param);
        }
        if (self == girlGObj && ACTGame_FLAG_TETSUNAGI()) {
            iosOmSendMail(self, 58, param);
            if (iv < 130) {
                iosOmSendMail(self, 57, param);
            }
        }
        if (((int *)GOBJ_WORK(self)->modeHist)[0] == 38) {
            iosOmSendMail(self, 60, self);
        }
        if (_ACTGame_GetParamF(2) < (float)iv) {
            flagA = 1;
        } else if (_ACTGame_GetParamF(1) < (float)iv) {
            flagB = 1;
        }
        switch (sk->actMode) {
        case 95:
            flagB = 1;
            break;
        case 96:
            flagA = 1;
            break;
        }
        if (flagA) {
            msg = 44;
        } else if (flagB) {
            msg = 43;
        }
        if (((int *)GOBJ_WORK(self)->modeHist)[0] == 21) {
            iosOmSendMail(self, 56, param);
            if (msg == 43) {
                iosOmSendMail(self, 55, param);
            }
        }
        break;
    }
    case 14:
        debug_StdPrintfDummy("critical hit to boss!!!");
        if (GOBJ_ACT(self)->enemy->bossLife <= 1) {
            msg = 293;
        } else {
            msg = 285;
        }
        break;
    case 13: {
        float d = sk->life - (float)GOBJ_ACT(self)->damage;

        if (self == boyGObj || self == girlGObj) {
            d = sk->life = 100.0f;
        }
        if (GOBJ_ACT(self)->unguardable != 0) {
            debug_StdPrintfDummy("!!! unable guard flag get\n");
        }
        if (stage_no == PAL_JPNKORCNCHN(85, 83) || debug_use_new_queen_battle != 0) {
            if (GOBJ_ACT(self)->stoneHit != 0) {
                if (ACTGame_NoWeapon(self) != 0 && sk->actMode != 14) {
                    msg = 110;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    BoySekikaTexScroll();
                    GOBJ_ACT(self)->enemy->stoneHitNoWeapon += 1;
                    break;
                } else {
                    msg = 282;
                    GOBJ_ACT(self)->enemy->stoneHitWeapon += 1;
                    GOBJ_ACT(self)->enemy->liftLevel = 10;
                    break;
                }
            }
        }
        if (_AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir) < 60 &&
            (self != boyGObj || ico_variant_auto_guard()) && sk->actMode != 15 &&
            sk->actMode != 20 && GOBJ_ACT(self)->unguardable == 0 &&
            !((int)(sk->flags18.ll >> 51) & 1)) {
            iosOmSendMail(self, 283, param);
            debug_StdPrintfDummy("guard mail\n");
        } else {
            debug_StdPrintfDummy("guard error=[%d][%d][%d][%d]\n",
                                 _AbsRotyGV(test_CURRENTORIENT(self), GOBJ_ACT(self)->attackDir),
                                 sk->actMode, 15, 20);
        }
        if (GOBJ_ACT(self)->stoneHit != 0) {
            GOBJ_ACT(self)->enemy->stoneLevel += 1;
            GOBJ_ACT(self)->enemy->liftLevel = 10;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3) {
            if (GOBJ_ACT(self)->enemy->slowTimer <= 0) {
                DamageFunc(self);
                iosPadActRequest(boyPad, 2);
                pos[0] = test_CURRENTROOT(self)[0];
                pos[1] = test_CURRENTROOT(self)[1];
                pos[2] = test_CURRENTROOT(self)[2];
                soundSeDefPlay(382, 0, pos, 1);
            }
            msg = 418;
            GOBJ_ACT(self)->enemy->slowTimer = 60;
            break;
        }
        if (self == boyGObj && ((struct GObj *)param)->kind == 17) {
            msg = 418;
            break;
        }
        if (self->kind == 4 && sk->actMode == 16 &&
            (char *)GOBJ_ACT(self)->enemy->clingTarget == (char *)girlGObj) {
            msg = 215;
            break;
        }
        if (self->kind == 4 && GOBJ_ACT(self)->enemy->liftKind != 3 &&
            EnemyGetNSafeParts(self) < 8) {
            msg = 293;
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (d < 0.0f) {
            msg = 293;
            if (self == boyGObj) {
                msg = 291;
                sk->life = 100.0f;
            }
            debug_StdPrintfDummy("die!!!!!!!!!!!\n");
            break;
        }
        if (GOBJ_ACT(self)->downHit != 0 || _ACTCharStatus_Check(self, 16) != 0) {
            msg = 291;
            debug_StdPrintfDummy("down!!!!!!!!!!!\n");
            break;
        }
        {
            int dir = GetHitDirIdx(self);

            msg = dir + 287;
            debug_StdPrintfDummy("damage!!!!!!!!!!!  %d\n", dir);
        }
        break;
    }
    }
    return msg;
}

/* the motion each interrupt kind requests, indexed by the kind */
static int intrMotion_pal[432] = {
    0,   0,   0,   0,   0,   0,   117, 117, 61,  0,   1,   0,   0,   0,   0,   222, 223, 0,   0,
    0,   84,  85,  0,   164, 119, 168, 172, 1,   20,  22,  23,  0,   0,   0,   136, 0,   -1,  -1,
    148, 270, -1,  126, 125, 165, 166, 0,   0,   0,   121, 120, 152, 153, 154, 266, 267, 149, 149,
    4,   1,   4,   5,   0,   0,   0,   0,   63,  64,  65,  0,   0,   0,   1,   0,   1,   0,   114,
    13,  8,   1,   105, 1,   0,   104, 115, 116, 16,  14,  1,   112, 113, 94,  101, 1,   0,   0,
    0,   1,   1,   0,   0,   0,   1,   1,   0,   0,   0,   1,   0,   0,   21,  136, 137, 138, 0,
    68,  69,  70,  1,   87,  88,  87,  167, 167, 71,  72,  73,  74,  75,  77,  76,  78,  79,  79,
    81,  80,  127, 128, 129, 130, 126, 123, 124, 131, 117, 126, 155, 155, 85,  203, 204, 205, 206,
    207, 158, 157, 129, 130, 208, 210, 209, 212, 211, 201, 164, 202, 213, 214, 215, 83,  82,  0,
    0,   164, 0,   84,  213, 207, 216, 0,   6,   7,   8,   9,   10,  14,  15,  13,  16,  19,  24,
    25,  27,  27,  26,  28,  29,  30,  186, 1,   1,   2,   40,  41,  12,  1,   43,  43,  44,  51,
    50,  50,  52,  49,  48,  118, 148, 174, 8,   0,   172, 1,   173, 174, 166, 57,  58,  118, 200,
    89,  260, 53,  223, 222, 225, 224, 225, 224, 223, 222, 13,  8,   226, 223, 222, 226, 226, 0,
    66,  67,  1,   13,  1,   0,   261, 118, 0,   0,   0,   270, 270, 263, 31,  270, 11,  12,  11,
    1,   8,   1,   0,   218, 219, 220, 221, 32,  33,  34,  35,  36,  37,  38,  39,  139, 139, 140,
    150, 151, 141, 142, 143, 144, 146, 147, 148, 0,   61,  59,  54,  55,  56,  62,  155, 156, 131,
    169, 170, 61,  61,  132, 133, 134, 135, 61,  117, 117, 122, 118, 94,  95,  96,  95,  97,  98,
    99,  90,  59,  60,  91,  92,  93,  158, 159, 160, 161, 162, 163, 164, 0,   0,   0,   271, 272,
    245, 246, 243, 192, 193, 194, 195, 198, 198, 197, 196, 199, 227, 236, 237, 228, 229, 230, 231,
    232, 233, 229, 240, 8,   1,   241, 247, 248, 248, 249, 250, 251, 252, 253, 255, 256, 175, 176,
    177, 175, 176, 177, 178, 179, 179, 180, 180, 0,   0,   181, 182, 183, 184, 185, 105, 187, 1,
    188, 189, 190, 191, 189, 118, 1,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   17,  18,  262, 0,   0,   0}; /* derived name */

static int intrMotion_ntsc[392] = {
    0,   0,   0,   0,   0,   0,   105, 105, 55,  0,   1,   0,   0,   0,   0,   196, 197, 0,   0,
    0,   77,  78,  0,   145, 107, 149, 153, 1,   17,  19,  20,  0,   0,   0,   120, 0,   -1,  -1,
    131, 238, -1,  112, 111, 146, 147, 0,   0,   0,   109, 108, 134, 135, 136, 234, 235, 4,   1,
    4,   0,   0,   0,   57,  58,  59,  0,   0,   0,   1,   0,   1,   0,   102, 12,  7,   1,   95,
    1,   0,   103, 104, 15,  13,  1,   85,  92,  1,   0,   0,   0,   1,   1,   0,   0,   0,   1,
    1,   0,   0,   0,   1,   0,   0,   18,  120, 121, 122, 0,   62,  63,  64,  1,   80,  81,  80,
    148, 148, 65,  66,  67,  68,  70,  69,  71,  72,  72,  74,  73,  113, 114, 115, 116, 112, 117,
    105, 112, 137, 137, 78,  177, 178, 179, 180, 181, 139, 115, 116, 182, 184, 183, 186, 185, 176,
    145, 187, 188, 189, 76,  75,  0,   0,   0,   77,  187, 181, 190, 0,   5,   6,   7,   8,   9,
    13,  14,  12,  15,  16,  21,  22,  24,  24,  23,  25,  1,   1,   2,   35,  36,  11,  1,   38,
    38,  39,  46,  45,  45,  47,  44,  43,  106, 131, 155, 7,   0,   153, 1,   154, 155, 147, 52,
    53,  106, 175, 82,  229, 48,  197, 196, 199, 198, 199, 198, 197, 196, 12,  7,   200, 197, 196,
    200, 200, 0,   60,  61,  1,   12,  1,   0,   230, 106, 0,   0,   0,   238, 238, 231, 26,  238,
    10,  11,  10,  1,   7,   1,   0,   192, 193, 194, 195, 27,  28,  29,  30,  31,  32,  33,  34,
    123, 123, 124, 132, 133, 125, 126, 127, 128, 130, 131, 0,   55,  54,  49,  50,  51,  56,  137,
    138, 117, 150, 151, 55,  55,  118, 119, 55,  105, 105, 110, 106, 85,  86,  87,  86,  88,  89,
    90,  83,  54,  84,  139, 140, 141, 142, 143, 144, 145, 0,   0,   0,   239, 240, 170, 173, 173,
    172, 171, 174, 201, 210, 211, 202, 203, 204, 205, 206, 207, 203, 214, 7,   1,   215, 216, 217,
    217, 218, 219, 220, 221, 222, 224, 225, 156, 157, 158, 156, 157, 158, 159, 160, 160, 161, 161,
    0,   0,   162, 163, 164, 95,  165, 1,   166, 167, 168, 169, 167, 106, 1,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0}; /* derived name */

static int intrMotion_aug6[388] = {
    0,   0,   0,   0,   0,   0,   104, 104, 54,  0,   1,   0,   0,   0,   0,   194, 195, 0,   0,
    0,   76,  77,  0,   143, 106, 147, 151, 1,   17,  19,  20,  0,   0,   0,   118, 0,   -1,  -1,
    129, 236, -1,  110, 144, 145, 0,   0,   0,   108, 107, 132, 133, 134, 232, 233, 4,   1,   4,
    0,   0,   0,   56,  57,  58,  0,   0,   0,   1,   0,   1,   0,   101, 12,  7,   1,   94,  1,
    0,   102, 103, 15,  13,  1,   84,  91,  1,   0,   0,   0,   1,   1,   0,   0,   0,   1,   1,
    0,   0,   0,   1,   0,   0,   18,  118, 119, 120, 0,   61,  62,  63,  1,   79,  80,  79,  146,
    146, 64,  65,  66,  67,  69,  68,  70,  71,  71,  73,  72,  111, 112, 113, 114, 110, 115, 110,
    135, 135, 77,  175, 176, 177, 178, 179, 137, 113, 114, 180, 182, 181, 184, 183, 174, 143, 185,
    186, 187, 75,  74,  0,   0,   0,   76,  185, 179, 188, 0,   5,   6,   7,   8,   9,   13,  14,
    12,  15,  16,  21,  23,  23,  22,  24,  1,   1,   2,   34,  35,  11,  1,   37,  37,  38,  45,
    44,  44,  46,  43,  42,  105, 129, 153, 7,   0,   151, 1,   152, 153, 145, 51,  52,  105, 173,
    81,  227, 47,  195, 194, 197, 196, 197, 196, 195, 194, 12,  7,   198, 195, 194, 198, 198, 0,
    59,  60,  1,   12,  1,   0,   228, 105, 0,   0,   0,   236, 236, 229, 25,  236, 10,  11,  10,
    1,   7,   1,   0,   190, 191, 192, 193, 26,  27,  28,  29,  30,  31,  32,  33,  121, 121, 122,
    130, 131, 123, 124, 125, 126, 128, 129, 0,   54,  53,  48,  49,  50,  55,  135, 136, 115, 148,
    149, 54,  54,  116, 117, 54,  104, 104, 109, 84,  85,  86,  85,  87,  88,  89,  82,  53,  83,
    137, 138, 139, 140, 141, 142, 143, 0,   0,   0,   237, 238, 168, 171, 171, 170, 169, 172, 199,
    208, 209, 200, 201, 202, 203, 204, 205, 201, 212, 7,   1,   213, 214, 215, 215, 216, 217, 218,
    219, 220, 222, 223, 154, 155, 156, 154, 155, 156, 157, 158, 158, 159, 159, 0,   0,   160, 161,
    162, 94,  163, 1,   164, 165, 166, 167, 165, 105, 1,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0}; /* derived name */

static int intrMotion_jun26[372] = {
    0,   0,   0,   0,   0,   0,   101, 101, 52,  0,   1,   0,   0,   0,   0,   188, 189, 0,   0,
    0,   73,  74,  0,   139, 103, 143, 147, 1,   17,  19,  20,  0,   0,   0,   0,   -1,  -1,  125,
    225, -1,  107, 140, 141, 0,   0,   0,   105, 104, 128, 129, 130, 221, 222, 4,   1,   4,   0,
    0,   0,   54,  55,  56,  0,   0,   0,   1,   0,   1,   0,   98,  12,  7,   1,   91,  1,   0,
    99,  100, 15,  13,  1,   81,  88,  1,   0,   0,   0,   1,   1,   0,   0,   0,   1,   1,   0,
    0,   0,   1,   0,   0,   18,  114, 115, 116, 0,   59,  60,  61,  1,   76,  77,  76,  142, 142,
    62,  63,  64,  65,  67,  66,  68,  69,  69,  71,  70,  108, 109, 110, 107, 111, 107, 131, 131,
    74,  169, 170, 171, 172, 173, 133, 109, 110, 174, 176, 175, 178, 177, 168, 139, 179, 180, 181,
    72,  0,   0,   0,   73,  179, 173, 182, 0,   5,   6,   7,   8,   9,   13,  14,  12,  15,  16,
    21,  23,  23,  22,  24,  1,   1,   2,   34,  35,  11,  1,   37,  37,  38,  44,  43,  43,  45,
    42,  102, 125, 149, 7,   147, 1,   148, 149, 141, 49,  50,  102, 167, 78,  217, 46,  189, 188,
    191, 190, 191, 190, 189, 188, 12,  7,   192, 189, 188, 192, 192, 0,   57,  58,  1,   12,  1,
    0,   218, 102, 0,   0,   0,   225, 219, 25,  225, 10,  11,  1,   7,   1,   0,   184, 185, 186,
    187, 26,  27,  28,  29,  30,  31,  32,  33,  117, 118, 126, 127, 119, 120, 121, 122, 124, 125,
    0,   52,  51,  47,  48,  53,  131, 132, 111, 144, 145, 52,  52,  112, 113, 52,  101, 101, 106,
    81,  82,  83,  82,  84,  85,  86,  79,  51,  80,  133, 134, 135, 136, 137, 138, 139, 0,   0,
    0,   226, 227, 164, 165, 165, 166, 193, 198, 199, 194, 195, 202, 7,   1,   203, 204, 205, 205,
    206, 207, 208, 209, 210, 212, 213, 150, 151, 152, 150, 151, 152, 153, 154, 154, 155, 155, 0,
    0,   156, 157, 158, 91,  159, 1,   160, 161, 162, 163, 161, 102, 1,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0}; /* derived name */

#define intrMotion                                                                                 \
    PAL_NTSC_AUG6_JUN26(intrMotion_pal, intrMotion_ntsc, intrMotion_aug6, intrMotion_jun26)

static int ACTGetOrientFromIntrK_ntsc(GObj *self, int k, MotOriReq *out, int arg)
{
    Act *s = GOBJ_ACT(self);
    MotOriTarget tmp;
    int ret = intrMotion[k];

    *out = s->env.motOriReq;
    switch (k) {
    case 288:
        out->a = GOBJ_WORK(self)->cliffReq.a;
        break;
    case 281:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->b = s->env.motOriReq.b = tmp;
        break;
    case 54:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->a = out->b = s->env.motOriReq.a = s->env.motOriReq.b = tmp;
        s->env.sofaObj.obj = tmp.obj;
        GetSofaPosition(self, s->env.sofaObj.obj);
        break;
    case 135:
        out->a = GOBJ_WORK(self)->bellowWall3000;
        break;
    case 134:
        out->a = GOBJ_WORK(self)->bellowWall400;
        break;
    case 107:
    case 108:
    case 109:
    case 110:
        out->b = s->env.motOriReq.a;
        break;
    case 45:
        return GOBJ_ACT(self)->enemy->jumpOrient;
    case 60:
        if (s->actMode == 74) {
            ret = 240;
        }
        break;
    case 350:
    case 351:
    case 352:
        out->b = out->a = s->env.cliffContact.b;
        break;
    case 353:
        *out = s->env.cliffContact = GOBJ_ACT(boyGObj)->env.cliffContact;
        break;
    case 354:
    case 355:
    case 356:
        *out = s->env.cliffContact;
        break;
    case 357:
    case 358:
        *out = s->env.supportReq;
        s->env.motOriReq = *out;
        break;
    case 189:
    case 190:
    case 191:
        if (self == boyGObj) {
            if (ACTGame_NoWeapon(self)) {
                ret = 37;
            } else {
                ret = ACTGame_GetMotOrientFromWeapon(s->weapon);
            }
        }
        break;
    case 68:
    case 70:
    case 316:
        ret = s->orientMot;
        break;
    case 77:
        ret = s->orientMot;
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 369:
    case 373:
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 386:
        if (s->soundMot != 0) {
            ret = s->soundMot;
            s->soundMot = 0;
        } else {
            ret = 0;
        }
        break;
    case 142:
    case 144:
    case 145:
        out->a = *(MotOriTarget *)&GOBJ_ACT(self)->enemy->climbCol;
        break;
    default:
        ret = intrMotion[k];
        break;
    }
    return ret;
}

static int ACTGetOrientFromIntrK_jun26(GObj *self, int k, MotOriReq *out, int arg)
{
    Act *s = GOBJ_ACT(self);
    MotOriTarget tmp;
    int ret = intrMotion[k];

    *out = s->env.motOriReq;
    switch (k) {
    case 276:
        out->a = GOBJ_WORK(self)->cliffReq.a;
        break;
    case 270:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->b = s->env.motOriReq.b = tmp;
        break;
    case 52:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->a = out->b = s->env.motOriReq.a = s->env.motOriReq.b = tmp;
        s->env.sofaObj.obj = tmp.obj;
        GetSofaPosition(self, s->env.sofaObj.obj);
        break;
    case 131:
        out->a = GOBJ_WORK(self)->bellowWall3000;
        break;
    case 130:
        out->a = GOBJ_WORK(self)->bellowWall400;
        break;
    case 105:
    case 106:
    case 107:
    case 108:
        out->b = s->env.motOriReq.a;
        break;
    case 43:
        return GOBJ_ACT(self)->enemy->jumpOrient;
    case 58:
        if (s->actMode == 73) {
            ret = 227;
        }
        break;
    case 330:
    case 331:
    case 332:
        out->b = out->a = s->env.cliffContact.b;
        break;
    case 333:
        *out = s->env.cliffContact = GOBJ_ACT(boyGObj)->env.cliffContact;
        break;
    case 334:
    case 335:
    case 336:
        *out = s->env.cliffContact;
        break;
    case 337:
    case 338:
        *out = s->env.supportReq;
        s->env.motOriReq = *out;
        break;
    case 183:
    case 184:
    case 185:
        if (self == boyGObj) {
            if (ACTGame_NoWeapon(self)) {
                ret = 36;
            } else {
                ret = ACTGame_GetMotOrientFromWeapon(s->weapon);
            }
        }
        break;
    case 66:
    case 68:
    case 303:
        ret = s->orientMot;
        break;
    case 75:
        ret = s->orientMot;
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 349:
    case 353:
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 366:
        if (s->soundMot != 0) {
            ret = s->soundMot;
            s->soundMot = 0;
        } else {
            ret = 0;
        }
        break;
    case 138:
    case 140:
    case 141:
        out->a = *(MotOriTarget *)&GOBJ_ACT(self)->enemy->climbCol;
        break;
    default:
        ret = intrMotion[k];
        break;
    }
    return ret;
}

static int ACTGetOrientFromIntrK_aug6(GObj *self, int k, MotOriReq *out, int arg)
{
    Act *s = GOBJ_ACT(self);
    MotOriTarget tmp;
    int ret = intrMotion[k];

    *out = s->env.motOriReq;
    switch (k) {
    case 285:
        out->a = GOBJ_WORK(self)->cliffReq.a;
        break;
    case 278:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->b = s->env.motOriReq.b = tmp;
        break;
    case 53:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->a = out->b = s->env.motOriReq.a = s->env.motOriReq.b = tmp;
        s->env.sofaObj.obj = tmp.obj;
        GetSofaPosition(self, s->env.sofaObj.obj);
        break;
    case 133:
        out->a = GOBJ_WORK(self)->bellowWall3000;
        break;
    case 132:
        out->a = GOBJ_WORK(self)->bellowWall400;
        break;
    case 106:
    case 107:
    case 108:
    case 109:
        out->b = s->env.motOriReq.a;
        break;
    case 44:
        return GOBJ_ACT(self)->enemy->jumpOrient;
    case 59:
        if (s->actMode == 74) {
            ret = 238;
        }
        break;
    case 346:
    case 347:
    case 348:
        out->b = out->a = s->env.cliffContact.b;
        break;
    case 349:
        *out = s->env.cliffContact = GOBJ_ACT(boyGObj)->env.cliffContact;
        break;
    case 350:
    case 351:
    case 352:
        *out = s->env.cliffContact;
        break;
    case 353:
    case 354:
        *out = s->env.supportReq;
        s->env.motOriReq = *out;
        break;
    case 186:
    case 187:
    case 188:
        if (self == boyGObj) {
            if (ACTGame_NoWeapon(self)) {
                ret = 36;
            } else {
                ret = ACTGame_GetMotOrientFromWeapon(s->weapon);
            }
        }
        break;
    case 67:
    case 69:
    case 312:
        ret = s->orientMot;
        break;
    case 76:
        ret = s->orientMot;
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 365:
    case 369:
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 382:
        if (s->soundMot != 0) {
            ret = s->soundMot;
            s->soundMot = 0;
        } else {
            ret = 0;
        }
        break;
    case 140:
    case 142:
    case 143:
        out->a = *(MotOriTarget *)&GOBJ_ACT(self)->enemy->climbCol;
        break;
    default:
        ret = intrMotion[k];
        break;
    }
    return ret;
}

int ACTGetOrientFromIntrK(GObj *self, int k, MotOriReq *out, int arg)
{
    if (ICO_JUN26) {
        return ACTGetOrientFromIntrK_jun26(self, k, out, arg);
    }
    if (ICO_NTSC) {
        return ACTGetOrientFromIntrK_ntsc(self, k, out, arg);
    }
    if (ICO_AUG6) {
        return ACTGetOrientFromIntrK_aug6(self, k, out, arg);
    }
    Act *s = GOBJ_ACT(self);
    MotOriTarget tmp;
    int ret = intrMotion[k];

    *out = s->env.motOriReq;
    switch (k) {
    case 140:
        out->b = GOBJ_WORK(self)->cliffReq.b;
        break;
    case 305:
        out->a = GOBJ_WORK(self)->cliffReq.a;
        break;
    case 298:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->b = s->env.motOriReq.b = tmp;
        break;
    case 54:
        s->intrData = GetMailAdditionalData(self, arg);
        tmp = *(MotOriTarget *)(GOBJ_ACT(self)->intrData);
        out->a = out->b = s->env.motOriReq.a = s->env.motOriReq.b = tmp;
        s->env.sofaObj.obj = tmp.obj;
        GetSofaPosition(self, s->env.sofaObj.obj);
        break;
    case 145:
        out->a = GOBJ_WORK(self)->bellowWall3000;
        break;
    case 144:
        out->a = GOBJ_WORK(self)->bellowWall400;
        break;
    case 114:
    case 115:
    case 116:
    case 117:
        out->b = s->env.motOriReq.a;
        break;
    case 45:
        return GOBJ_ACT(self)->enemy->jumpOrient;
    case 63:
        if (s->actMode == 74) {
            ret = 272;
        }
        break;
    case 378:
    case 379:
    case 380:
        out->b = out->a = s->env.cliffContact.b;
        break;
    case 381:
        *out = s->env.cliffContact = GOBJ_ACT(boyGObj)->env.cliffContact;
        break;
    case 382:
    case 383:
    case 384:
        *out = s->env.cliffContact;
        break;
    case 385:
    case 386:
        *out = s->env.supportReq;
        s->env.motOriReq = *out;
        break;
    case 205:
    case 206:
    case 207:
        if (self == boyGObj) {
            if (ACTGame_NoWeapon(self)) {
                ret = 42;
            } else {
                ret = ACTGame_GetMotOrientFromWeapon(s->weapon);
            }
        }
        break;
    case 72:
    case 74:
    case 338:
        ret = s->orientMot;
        break;
    case 81:
        ret = s->orientMot;
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 89:
    case 399:
    case 403:
        out->a = GOBJ_ACT(boyGObj)->env.motOriReq.b;
        s->env.motOriReq = *out;
        break;
    case 416:
        ret = 0;
        if (s->soundMot != 0 && !((int)(s->flags20.ll >> 13) & 1)) {
            ret = s->soundMot;
            s->soundMot = 0;
        }
        break;
    case 152:
    case 155:
    case 156:
        out->a = *(MotOriTarget *)&GOBJ_ACT(self)->enemy->climbCol;
        break;
    default:
        ret = intrMotion[k];
        break;
    }
    return ret;
}

static inline void setIntrFlags(IntrMail *intr) /* derived name */
{
    IntrMail *p;

    for (p = intr; p != 0 && (short)p->kind != PAL_NTSC_AUG6_JUN26(429, 396, 392, 376); p++) {
        p->flags |= 0x40000;
    }
}

static inline void correctIntrList(IntrMail *intr, IntrMail *corr) /* derived name */
{
    IntrMail *ip;
    IntrMail *q;

    for (q = corr; q != 0 && (short)q->kind != PAL_NTSC_AUG6_JUN26(429, 396, 392, 376); q++) {
        if (q->mode == -1) {
            for (ip = intr; ip != 0 && (short)ip->kind != PAL_NTSC_AUG6_JUN26(429, 396, 392, 376);
                 ip++) {
                if (ip->kind == q->kind) {
                    ip->flags &= ~0x40000;
                    debug_StdPrintfDummy("off!!\n");
                }
            }
        }
    }
}

static void ACTRunIntrCorrect_ntsc(GObj *self, IntrMail *intr, IntrMail *corr)
{
    Act *s = GOBJ_ACT(self);
    char *rec;

    setIntrFlags(intr);
    correctIntrList(intr, corr);
    rec = (char *)&motionKind[GOBJ_SUB(self)->ctrl.motion];
    if (rec[399] & 1) {
        actIntrList[10].flags |= 0x40000;
    } else {
        actIntrList[10].flags &= ~0x40000;
    }
    if (s->actMode == 26) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 3) {
            actIntrList[350].flags |= 0x40000;
        } else {
            actIntrList[350].flags &= ~0x40000;
        }
    }
}

static void ACTRunIntrCorrect_aug6jun26(GObj *self, IntrMail *intr, IntrMail *corr)
{
    Act *s = GOBJ_ACT(self);
    char *rec;

    setIntrFlags(intr);
    correctIntrList(intr, corr);
    rec = (char *)&motionKind[GOBJ_SUB(self)->ctrl.motion];
    if (rec[399] & 1) {
        actIntrList[10].flags |= 0x40000;
    } else {
        actIntrList[10].flags &= ~0x40000;
    }
    if (s->actMode == 26) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 3) {
            actIntrList[PAL_JUN26(348, 340)].flags |= 0x40000;
        } else {
            actIntrList[PAL_JUN26(348, 340)].flags &= ~0x40000;
        }
    }
}

void ACTRunIntrCorrect(GObj *self, IntrMail *intr, IntrMail *corr)
{
    if (ICO_NTSC) {
        ACTRunIntrCorrect_ntsc(self, intr, corr);
        return;
    }
    if (ICO_AUG6JUN26) {
        ACTRunIntrCorrect_aug6jun26(self, intr, corr);
        return;
    }
    char *rec;
    Act *s = GOBJ_ACT(self);

    setIntrFlags(intr);
    correctIntrList(intr, corr);
    rec = (char *)&motionKind[GOBJ_SUB(self)->ctrl.motion];
    if (rec[399] & 1) {
        actIntrList[10].flags |= 0x40000;
    } else {
        actIntrList[10].flags &= ~0x40000;
    }
    if (s->actMode == 26) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 3) {
            actIntrList[371].flags |= 0x40000;
        } else {
            actIntrList[371].flags &= ~0x40000;
        }
    }
}

void WithMailFunc_WayBeginPosError(void *self)
{
    /* disabled in retail: the way-begin-position (WBP) report */
    if (0) {
        debug_StdPrintfDummy("WBP set [with mail]\n");
    }
    ACTWay_SetBeginPositionIllegal(self);
}

void WithMailFunc_AttackFail(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    char *p = (char *)s->intrData;
    int v = p != 0 ? *(int *)p : s->env.wallWord;
    if (self == boyGObj) {
        GObj *t = s->weapon;
        if (t != 0) {
            GOBJ_SUB(t)->ctrl.wallAttr = v;
            ExecWeaponHitReaction(t);
        }
    }
}

static void WithMailFunc_AttackRejectInQueen_ntscaug6jun26(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    GObj *w = s->weapon;
    if (w != 0) {
        ReleaseWeaponWithFumbleSequential(w);
        s->weapon = 0;
    }
    if (stage_no == 83 || debug_use_new_queen_battle != 0) {
        void *e = isysGObjSearchFromObjKindID_begin(53);
        if (e != 0) {
            iosOmSendMail(e, 13, self);
        }
    }
}

void WithMailFunc_AttackRejectInQueen(GObj *self)
{
    if (ICO_NTSCAUG6JUN26) {
        WithMailFunc_AttackRejectInQueen_ntscaug6jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    GObj *w = s->weapon;
    if (w != 0) {
        ReleaseWeaponWithFumbleSequential(w);
        s->weapon = 0;
    }
    if (stage_no == PAL_JPNKORCNCHN(85, 83) || debug_use_new_queen_battle != 0) {
        void *e = isysGObjSearchFromObjKindID_begin(54);
        if (e != 0) {
            iosOmSendMail(e, 0xD, self);
        }
    }
}

void GetCorrectOrientOfChain(void *buf, void *obj)
{
    float q[4];
    int deg;

    if (GetChainDirCorrectVal(GOBJ_ACT(obj)->chain, &deg) != 0) {
        memset(q, 0, 16);
        q[2] = 1.0f;
        _ApplyRyGV(q, (float)RoundDegGV(
                          deg + AlignDegGV(RoundDegGV((int)(_GetDirection(test_CURRENTORIENT(obj)) /
                                                            3.1415927f * 180.0f) -
                                                      deg))) *
                          3.1415927f / 180.0f);
        ((float *)buf)[0] = q[0];
        ((float *)buf)[1] = q[1];
        ((float *)buf)[2] = q[2];
    } else {
        ((float *)buf)[0] = *(float *)((char *)test_CURRENTORIENT(obj) + 0);
        ((float *)buf)[1] = *(float *)((char *)test_CURRENTORIENT(obj) + 4);
        ((float *)buf)[2] = *(float *)((char *)test_CURRENTORIENT(obj) + 8);
    }
}

/* whether p is a box (kind 0x11), as a char */
static inline char ropeWallIsBox(char *p) /* derived name */
{
    if (p != 0 && ((struct GObj *)p)->kind == 0x11) {
        return 1;
    }
    return 0;
}

static int CollisCheckInRope(void *self, GObj *chain)
{
    ClipWork work;
    float mid[4];
    float p[4];
    float dir[4];
    float tmp[4];
    float n51[4];
    float n47[4];
    int rv = 0;

    sceVu0ScaleVector(dir, test_CURRENTORIENT(self), 15.0f);
    GetSkeltonPosition(n51, self, 51);
    GetSkeltonPosition(n47, self, 47);
    sceVu0AddVector(mid, n51, n47);
    sceVu0ScaleVector(mid, mid, 0.5f);
    p[0] = mid[0];
    p[2] = mid[2];
    p[1] = mid[1] + 10.0f;
    sceVu0ScaleVector(tmp, dir, -1.0f);
    sceVu0AddVector(work.pt[0], p, tmp);
    sceVu0ScaleVector(tmp, dir, 1.0f);
    sceVu0AddVector(work.pt[1], p, tmp);
    work.radius = 10.0f;
    ClipWall(&work);
    if (work.wall.elem != 0) {
        if (ropeWallIsBox((char *)work.wall.o.obj))
            rv = 2;
        else
            rv = 1;
    } else {
        SwapGV(work.pt[0], work.pt[1]);
        ClipWall(&work);
        if (work.wall.elem != 0) {
            if (ropeWallIsBox((char *)work.wall.o.obj))
                rv = 2;
            else
                rv = 1;
        }
    }
    return rv;
}

static inline int chainFloorHit(GObj *self, ClipWork *w) /* derived name */
{
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 4) & 1) {
        GetSkeltonPosition(w->pt[0], self, 44);
        GetSkeltonPosition(w->pt[1], self, 51);
        w->pt[1][1] -= 5.0f;
        ClipFloor(w);
        if (w->floor.elem != 0) {
            return 1;
        }
    }
    return 0;
}

inline void afterCommonRope(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    debug_StdPrintfDummy("common rope after func\n");
    ReleaseChain(s->chain, self);
    {
        GObj *g = self;
        ICO_RAW(int, (int)s, 0x194, s->lastChain) = s->chain;
        GOBJ_SUB(g)->root.ropeState = 0;
    }
}

inline void actAfterForceRope(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    if (s->chain == 0) {
        debug_assert("src/commonact.c", LN(1531, 1531, 1531, 1455, 1427, 1267, 1531, 1531));
        __assert("src/commonact.c", LN(1531, 1531, 1531, 1455, 1427, 1267, 1531, 1531),
                 "ROPE_GOBJ!=NULL");
    }
    UnLockChainGeo(s->chain);
}

static void actCommonRope_jun26(GObj *volatile self)
{
    Act *s;
    float dir[4];
    float ori[4];
    float hand[4];
    float rot[4];
    int step;
    int nsteps;
    int total;
    int roty;

    nsteps = ((60 - systemStatus[0] * 10) / systemStatus[1]) / 3;
    total = nsteps;
    step = -1;
    s = GOBJ_ACT(self);
    GetCorrectOrientOfChain(dir, (void *)self);
    ori[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
    ori[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
    ori[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
    roty = _RotyGV(dir, ori);
    if (s->after == 0) {
        GetRootPositionHandExtra(self, hand);
        step = 0;
        HoldChain(s->chain, self, hand);
    }
    s->after = afterCommonRope;
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterForceRope;
    LockChainGeo(s->chain);
    _ACTWait(1);
    debug_StdPrintfDummy("enter actCommonRope\n");
    while (1) {
        UnLockChainGeo(s->chain);
        ChainGeo(s->chain);
        LockChainGeo(s->chain);
        switch (CollisCheckInRope((void *)self, s->chain)) {
        case 1:
            ACTSendMailCorrect(self, 152);
            break;
        case 2:
            ACTSendMailCorrect(self, 151);
            break;
        }
        if (step >= 0) {
            if (step == nsteps) {
                SetMotionDirection(self, dir);
            } else if (step < nsteps) {
                rot[0] = ori[0];
                rot[1] = ori[1];
                rot[2] = ori[2];
                _ApplyRyGV(rot, (float)(roty * step / total) * 3.1415927f / 180.0f);
                SetMotionDirection(self, rot);
            }
            step++;
        }
        if (CheckChainClimbablePos(s->chain)) {
            GetChainClimbOrient(GOBJ_ACT(self)->enemy->climbOrient, s->chain);
            GetRootPosition(GOBJ_ACT(self)->enemy->climbPos, (void *)s->chain);
            GetChainClimbCollision(&GOBJ_ACT(self)->enemy->climbCol, s->chain);
            GOBJ_ACT(self)->enemy->climbObj = s->chain;
            ActSendMail_WithAdditionalData(self, 138, (void *)self,
                                           GOBJ_ACT(self)->enemy->climbOrient);
        }
        _ACTWait(1);
    }
}

void actCommonRope(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonRope_jun26(self);
        return;
    }
    Act *s;
    float dir[4];
    float ori[4];
    float hand[4];
    ClipWork work;
    int step;
    int nsteps;
    int total;
    int roty;

    nsteps = ((60 - systemStatus[0] * 10) / systemStatus[1]) / 3;
    total = nsteps;
    step = -1;
    s = GOBJ_ACT(self);
    GetCorrectOrientOfChain(dir, (void *)self);
    ori[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
    ori[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
    ori[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
    roty = _RotyGV(dir, ori);
    if (s->after == 0) {
        GetRootPositionHandExtra(self, hand);
        step = 0;
        HoldChain(s->chain, self, hand);
    }
    s->after = afterCommonRope;
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterForceRope;
    LockChainGeo(s->chain);
    _ACTWait(1);
    debug_StdPrintfDummy("enter actCommonRope\n");
    while (1) {
        UnLockChainGeo(s->chain);
        ChainGeo(s->chain);
        LockChainGeo(s->chain);
        switch (CollisCheckInRope((void *)self, s->chain)) {
        case 1:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xA8, 156, 154));
            break;
        case 2:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xA7, 155, 153));
            break;
        }
        if (chainFloorHit(self, &work)) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xA9, 157, 155));
        }
        if (step >= 0) {
            if (step == nsteps) {
                SetMotionDirection(self, dir);
            } else if (step < nsteps) {
                work.pt[0][0] = ori[0];
                work.pt[0][1] = ori[1];
                work.pt[0][2] = ori[2];
                _ApplyRyGV(work.pt[0], (float)(roty * step / total) * 3.1415927f / 180.0f);
                SetMotionDirection(self, work.pt[0]);
            }
            step++;
        }
        if (CheckChainClimbablePos(s->chain)) {
            GetChainClimbOrient(GOBJ_ACT(self)->enemy->climbOrient, s->chain);
            GetRootPosition(GOBJ_ACT(self)->enemy->climbPos, (void *)s->chain);
            GetChainClimbCollision(&GOBJ_ACT(self)->enemy->climbCol, s->chain);
            GOBJ_ACT(self)->enemy->climbObj = s->chain;
            if (ICO_NTSC) {
                ActSendMail_WithAdditionalData(self, 142, (void *)self,
                                               GOBJ_ACT(self)->enemy->climbOrient);
            } else if (ICO_AUG6JUN26) {
                ActSendMail_WithAdditionalData(self, 140, (void *)self,
                                               GOBJ_ACT(self)->enemy->climbOrient);
            } else {
                ActSendMail_WithAdditionalData(self, 0x98, (void *)self,
                                               (char *)GOBJ_ACT(self)->enemy->climbOrient);
            }
        }
        _ACTWait(1);
    }
}

/* the turn to the chain's corrected orient, which SetCorrectOrientOfChain
   and the rope turns inline */
static inline void setCorrectOrientOfChain(void *self) /* derived name */
{
    float local[4];
    GetCorrectOrientOfChain(local, self);
    SetMotionDirection(self, local);
}

static void motCommonRopeTurnR_jun26(GObj *volatile self)
{
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        i++;
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base + deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        deg += 5;
        if (i % wait == 0 && !(0.1f < s->stick.mag)) {
            setCorrectOrientOfChain((void *)self);
            ACTSendMailCorrect(self, 301);
        }
        _ACTWait(1);
    }
}

void motCommonRopeTurnR(GObj *volatile self)
{
    if (ICO_JUN26) {
        motCommonRopeTurnR_jun26(self);
        return;
    }
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        i++;
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base + deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        deg += 5;
        if (i % wait == 0) {
            setCorrectOrientOfChain((void *)self);
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0x150, 314, 310));
        }
        _ACTWait(1);
    }
}

static void motCommonRopeTurnL_jun26(GObj *volatile self)
{
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        i++;
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base - deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        deg += 5;
        if (i % wait == 0 && !(0.1f < s->stick.mag)) {
            setCorrectOrientOfChain((void *)self);
            ACTSendMailCorrect(self, 301);
        }
        _ACTWait(1);
    }
}

void motCommonRopeTurnL(GObj *volatile self)
{
    if (ICO_JUN26) {
        motCommonRopeTurnL_jun26(self);
        return;
    }
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        i++;
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base - deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        deg += 5;
        if (i % wait == 0) {
            setCorrectOrientOfChain((void *)self);
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0x150, 314, 310));
        }
        _ACTWait(1);
    }
}

typedef union { /* field names derived */
    float f[4];
    long long ll[2];
} ClimbVec4; /* derived name */

typedef struct { /* field names derived */
    sceVu0FVECTOR v0;
    float v1[4];
    ClimbCol climbCol; /* the wall the climb held */
    GObj *obj;         /* the chain or cage climbed */
} ClimbEndRec;         /* derived name */

/* PC port: the climb mail's data is &enemy->climbOrient, read here whole as
   a ClimbEndRec; the host layouts must agree from there, and the vectors are
   copied as quadwords (tools/template_audit.py) */
ICO_LAYOUT_AT_FROM(ClimbEndRec, v1, EnemyBattleWork, climbOrient, climbPos);

ICO_LAYOUT_AT_FROM(ClimbEndRec, climbCol, EnemyBattleWork, climbOrient, climbCol);

ICO_LAYOUT_AT_FROM(ClimbEndRec, obj, EnemyBattleWork, climbOrient, climbObj);

_Static_assert(__builtin_offsetof(EnemyBattleWork, climbOrient) % 16 == 0,
               "EnemyBattleWork.climbOrient is not on a quadword on the host");

static void actCommonRopeClimbEnd1_ntsc(GObj *volatile self)
{
    ClimbEndRec c;
    ClimbVec4 dir;
    float pos[4];
    float ori[4];
    float hand[4];
    float foot[4];
    float base[4];
    int step = 5;
    int i;
    long long back;
    int n;
    int r;

    c = *(ClimbEndRec *)(char *)GOBJ_ACT(self)->intrData;
    GOBJ_SUB(boyGObj)->root.ropeState = 0;
    back = -5;
    while (GOBJ_SUB(self)->ctrl.motion != 116) {
        _ACTWait(1);
    }
    i = 0;
    GetSkeltonPosition(pos, self, 22);
    GOBJ_SUB(boyGObj)->root.holdPoint[0] = pos[0];
    GOBJ_SUB(boyGObj)->root.holdPoint[1] = pos[1];
    GOBJ_SUB(boyGObj)->root.holdPoint[2] = pos[2];
    GOBJ_SUB(boyGObj)->root.ropeState = 1;
    dir.f[0] = c.v0[0];
    dir.f[1] = c.v0[1];
    dir.f[2] = c.v0[2];
    sceVu0ScaleVector(&dir, &dir, -1.0f);
    r = _RotyGV(dir.f, test_CURRENTORIENT(self));
    step = (r > -1) ? step : back;
    n = r / step;
    n = (n < 0) ? -n : n;
    while (i < n) {
        i++;
        ori[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
        ori[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
        ori[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
        _ApplyRyGV(ori, (float)step * 3.1415927f / 180.0f);
        SetMotionDirection(self, ori);
        _ACTWait(1);
    }
    SetMotionDirection(self, dir.f);
    while (1) {
        ACTSendMailCorrect(self, 143);
        GetSkeltonPosition(hand, self, 22);
        GetSkeltonPosition(foot, self, 6);
        base[0] = c.v1[0];
        base[1] = c.v1[1];
        base[2] = c.v1[2];
        if (c.obj->kind == 43) {
            TestCageUpDown(c.obj, (void *)self);
        }
        GOBJ_ACT(self)->enemy->climbCol = c.climbCol;
        if (hand[1] - base[1] < 10.0f) {
            ACTSendMailCorrect(self, 144);
        }
        if (foot[1] - base[1] < 10.0f) {
            ACTSendMailCorrect(self, 145);
        }
        _ACTWait(1);
    }
}

static void actCommonRopeClimbEnd1_aug6jun26(GObj *volatile self)
{
    ClimbEndRec c;
    ClimbVec4 dir;
    float pos[4];
    float ori[4];
    float hand[4];
    float foot[4];
    float base[4];
    int step = 5;
    int i;
    long long back;
    int n;
    int r;

    c = *(ClimbEndRec *)(char *)GOBJ_ACT(self)->intrData;
    GOBJ_SUB(boyGObj)->root.ropeState = 0;
    back = -5;
    while (GOBJ_SUB(self)->ctrl.motion != PAL_JUN26(116, 125)) {
        _ACTWait(1);
    }
    i = 0;
    GetSkeltonPosition(pos, self, 22);
    GOBJ_SUB(boyGObj)->root.holdPoint[0] = pos[0];
    GOBJ_SUB(boyGObj)->root.holdPoint[1] = pos[1];
    GOBJ_SUB(boyGObj)->root.holdPoint[2] = pos[2];
    GOBJ_SUB(boyGObj)->root.ropeState = 1;
    dir.f[0] = c.v0[0];
    dir.f[1] = c.v0[1];
    dir.f[2] = c.v0[2];
    sceVu0ScaleVector(&dir, &dir, -1.0f);
    r = _RotyGV(dir.f, test_CURRENTORIENT(self));
    step = (r > -1) ? step : back;
    n = r / step;
    n = (n < 0) ? -n : n;
    while (i < n) {
        i++;
        ori[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
        ori[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
        ori[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
        _ApplyRyGV(ori, (float)step * 3.1415927f / 180.0f);
        SetMotionDirection(self, ori);
        _ACTWait(1);
    }
    SetMotionDirection(self, dir.f);
    while (1) {
        ACTSendMailCorrect(self, PAL_JUN26(141, 139));
        GetSkeltonPosition(hand, self, 22);
        GetSkeltonPosition(foot, self, 6);
        base[0] = c.v1[0];
        base[1] = c.v1[1];
        base[2] = c.v1[2];
        if (c.obj->kind == PAL_JUN26(43, 42)) {
            TestCageUpDown(c.obj, (void *)self);
        }
        GOBJ_ACT(self)->enemy->climbCol = c.climbCol;
        if (hand[1] - base[1] < 10.0f) {
            ACTSendMailCorrect(self, PAL_JUN26(142, 140));
        }
        if (foot[1] - base[1] < 10.0f) {
            ACTSendMailCorrect(self, PAL_JUN26(143, 141));
        }
        _ACTWait(1);
    }
}

void actCommonRopeClimbEnd1(GObj *volatile self)
{
    if (ICO_NTSC) {
        actCommonRopeClimbEnd1_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actCommonRopeClimbEnd1_aug6jun26(self);
        return;
    }
    ClimbEndRec c;
    ClimbVec4 dir;
    float pos[4];
    float ori[4];
    float hand[4];
    float foot[4];
    float base[4];
    int flag;
    int step = 5;
    int isCage;
    int i;
    long long back;
    int n;
    int r;

    c = *(ClimbEndRec *)(char *)GOBJ_ACT(self)->intrData;
    isCage = c.obj->kind == 44;
    flag = 0;
    GOBJ_SUB(boyGObj)->root.ropeState = 0;
    dir.f[0] = c.v0[0];
    dir.f[1] = c.v0[1];
    dir.f[2] = c.v0[2];
    sceVu0ScaleVector(&dir, &dir, -1.0f);
    if (_AbsRotyGV(&dir, test_CURRENTORIENT(self)) < 10) {
        flag = 1;
    } else {
        back = -5;
        while (1) {
            if (isCage) {
                TestCageUpDown(c.obj, (void *)self);
            }
            if (GOBJ_SUB(self)->ctrl.motion == 118) {
                break;
            }
            _ACTWait(1);
        }
        i = 0;
        r = _RotyGV(dir.f, test_CURRENTORIENT(self));
        step = (r > -1) ? step : back;
        n = r / step;
        n = (n < 0) ? -n : n;
        GetSkeltonPosition(pos, self, 22);
        pos[0] = c.v1[0];
        pos[2] = c.v1[2];
        while (i < n) {
            i++;
            ori[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
            ori[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
            ori[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
            _ApplyRyGV(ori, (float)step * 3.1415927f / 180.0f);
            SetMotionDirection(self, ori);
            if (0 < step) {
                ACTSendMailCorrect(self, 0xA0);
            } else {
                ACTSendMailCorrect(self, 0xA1);
            }
            SetChainRootUpdateMode(self, 3, pos);
            _ACTWait(1);
        }
        if (GOBJ_SUB(self)->ctrl.motion != 118) {
            do {
                ACTSendMailCorrect(self, 0x150);
                _ACTWait(1);
            } while (GOBJ_SUB(self)->ctrl.motion != 118);
        }
    }
    SetMotionDirection(self, dir.f);
    while (1) {
        ACTSendMailCorrect(self, 0x99);
        if (flag) {
            ACTSendMailCorrect(self, 0x9A);
        }
        GetSkeltonPosition(hand, self, 22);
        GetSkeltonPosition(foot, self, 6);
        base[0] = c.v1[0];
        base[1] = c.v1[1];
        base[2] = c.v1[2];
        if (isCage) {
            TestCageUpDown(c.obj, (void *)self);
        }
        GOBJ_ACT(self)->enemy->climbCol = c.climbCol;
        if (hand[1] - base[1] < 10.0f) {
            ACTSendMailCorrect(self, 0x9B);
        }
        if (foot[1] - base[1] < 10.0f) {
            ACTSendMailCorrect(self, 0x9C);
        }
        _ACTWait(1);
    }
}

typedef union { /* field names derived */
    char *p;
    float *f;
} CagePtr; /* derived name */

static void actCommonRopeCliff_ntsc(GObj *volatile self)
{
    float dst[4];
    float root[4];
    float cur[4];
    float p[4];
    int n = ((60 - systemStatus[0] * 10) / systemStatus[1]) / 2;
    int i = 0;

    ((CagePtr *)&GOBJ_SUB(boyGObj)->root.ropeState)->p = 0;
    dst[0] = GOBJ_ACT(self)->enemy->ropeCliffX;
    dst[1] = GOBJ_ACT(self)->enemy->ropeCliffY;
    dst[2] = GOBJ_ACT(self)->enemy->ropeCliffZ;
    GetRootPosition(root, (void *)self);
    while (1) {
        i++;
        if (i <= n) {
            _InterGV(cur, root, dst, (float)i, (float)(n - i));
            SetDirectRootPositionNoFitting((void *)self, cur);
        }
        if (GOBJ_SUB(self)->ctrl.motion == 116) {
            p[0] = test_CURRENTROOT((void *)self)[0];
            p[1] = test_CURRENTROOT((void *)self)[1];
            p[2] = test_CURRENTROOT((void *)self)[2];
            p[1] = p[1] + 5.0f;
            SetDirectRootPositionNoFitting((void *)self, p);
        }
        _ACTWait(1);
    }
}

static void actCommonRopeCliff_aug6jun26(GObj *volatile self)
{
    float dst[4];
    float root[4];
    float cur[4];
    float p[4];
    int n = ((60 - systemStatus[0] * 10) / systemStatus[1]) / 10;
    int i = 0;

    ((CagePtr *)&GOBJ_SUB(boyGObj)->root.ropeState)->p = 0;
    dst[0] = GOBJ_ACT(self)->enemy->ropeCliffX;
    dst[1] = GOBJ_ACT(self)->enemy->ropeCliffY;
    dst[2] = GOBJ_ACT(self)->enemy->ropeCliffZ;
    GetRootPosition(root, (void *)self);
    while (1) {
        if (i++ <= n) {
            _InterGV(cur, root, dst, (float)i, (float)(n - i));
            if (ICO_JUN26) {
                SetDirectRootPosition((void *)self, cur);
            } else {
                SetDirectRootPositionNoFitting((void *)self, cur);
            }
        }
        if (GOBJ_SUB(self)->ctrl.motion == PAL_JUN26(116, 125)) {
            p[0] = test_CURRENTROOT((void *)self)[0];
            p[1] = test_CURRENTROOT((void *)self)[1];
            p[2] = test_CURRENTROOT((void *)self)[2];
            p[1] = p[1] + 5.0f;
            if (ICO_JUN26) {
                SetDirectRootPosition((void *)self, p);
            } else {
                SetDirectRootPositionNoFitting((void *)self, p);
            }
        }
        _ACTWait(1);
    }
}

void actCommonRopeCliff(GObj *volatile self)
{
    if (ICO_NTSC) {
        actCommonRopeCliff_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actCommonRopeCliff_aug6jun26(self);
        return;
    }
    float dst[4];
    float root[4];
    float cur[4];
    float p[4];
    Act *s = GOBJ_ACT(self);
    int n = ((60 - systemStatus[0] * 10) / systemStatus[1]) / 2;
    float y;
    int i = 0;

    ACT_AFTER_PROC(s) = (void (*)(GObj *))afterCommonRopeCliff;
    ((CagePtr *)&GOBJ_SUB(boyGObj)->root.ropeState)->p = 0;
    dst[0] = GOBJ_ACT(self)->enemy->ropeCliffX;
    dst[1] = GOBJ_ACT(self)->enemy->ropeCliffY;
    dst[2] = GOBJ_ACT(self)->enemy->ropeCliffZ;
    GetRootPosition(root, (void *)self);
    while (1) {
        i++;
        if (i <= n) {
            _InterGV(cur, root, dst, (float)i, (float)(n - i));
            SetDirectRootPositionNoFitting((void *)self, cur);
        }
        if (GOBJ_SUB(self)->ctrl.motion == 118) {
            y = test_CURRENTROOT((void *)self)[1];
            SetChainRootUpdateMode(boyGObj, 3, (float *)&GOBJ_ACT(self)->enemy->frontPosX);
            p[0] = test_CURRENTROOT((void *)self)[0];
            p[1] = test_CURRENTROOT((void *)self)[1];
            p[2] = test_CURRENTROOT((void *)self)[2];
            p[1] = y + 5.0f;
            SetDirectRootPositionNoFitting((void *)self, p);
        }
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    float a[4];
    float b[4];
    int cnt;
    int lim;
    int last;
} CageUD; /* derived name */

/* the cage up-down interpolation record TestCageUpDown keeps between frames
   (start, goal, frame count, limit, last motion) */
static CageUD cageUpDown = {
    {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, 0, 0, -1}; /* derived name */

static inline void initCage(GObj *o) /* derived name */
{
    int n;

    cageUpDown.cnt = 0;
    cageUpDown.lim = (float)*motionTable[GOBJ_SUB(o)->ctrl.motion];
    n = GetSkeltonFocusNode(o, 35);
    cageUpDown.a[0] =
        *(float *)(ICO_RAW(char *, ((CagePtr *)&o->dobj)->p, 0xC, *(char **)&GOBJ_SUB(o)->nodeMtx) +
                   n * 0x40 + 0x30);
    cageUpDown.a[1] =
        *(float *)(ICO_RAW(char *, ((CagePtr *)&o->dobj)->p, 0xC, *(char **)&GOBJ_SUB(o)->nodeMtx) +
                   n * 0x40 + 0x34);
    cageUpDown.a[2] =
        *(float *)(ICO_RAW(char *, ((CagePtr *)&o->dobj)->p, 0xC, *(char **)&GOBJ_SUB(o)->nodeMtx) +
                   n * 0x40 + 0x38);
    cageUpDown.b[0] = cageUpDown.a[0];
    cageUpDown.b[2] = cageUpDown.a[2];
    cageUpDown.b[1] = cageUpDown.a[1] + 200.0f;
}

static inline void cageMove(GObj *cage, GObj *o, float *dst, float *lo, float *hi, float *res,
                            float x, float y, float z) /* derived name */
{
    dst[0] = x;
    dst[1] = y;
    dst[2] = z;
    GetCageChainPoint(lo, hi, cage);
    _InterGV(dst, lo, hi, dst[1] - lo[1], hi[1] - dst[1]);
    sceVu0ScaleVector(res, test_CURRENTORIENT(o), -20.0f);
    sceVu0AddVector(res, dst, res);
    ACTSetPositionNodeWithFitting(o, 0x23, res, 1.0f);
}

static inline void putRoot(GObj *gobj, float *pos, float *lo, float *hi,
                           int clamp) /* derived name */
{
    float lim;
    float low;
    float d;

    lim = 50.0f;
    if (stage_no == 8) {
        lim = 80.0f;
    }
    pos[0] = test_CURRENTROOT(gobj)[0];
    pos[1] = test_CURRENTROOT(gobj)[1];
    pos[2] = test_CURRENTROOT(gobj)[2];
    low = lo[1] + lim;
    /* float 81 of the sub record, EE 0x144: root.step[1] */
    d = GOBJ_SUB(gobj)->root.step[1];
    pos[1] = pos[1] + d;
    if (clamp) {
        pos[1] = pos[1] < low ? low : (hi[1] < pos[1] ? hi[1] : pos[1]);
    }
    SetDirectRootPositionNoFitting(boyGObj, pos);
}

static inline void chainUpdate(GObj *gobj, float *sk, float *out, float *lo,
                               float *hi) /* derived name */
{
    GetSkeltonPosition(sk, gobj, 22);
    _InterGV(out, lo, hi, sk[1] - lo[1], hi[1] - sk[1]);
    SetChainRootUpdateMode(gobj, 2, out);
}

/* the 2001 builds' cage helpers (GNU nested functions there): the move goes down 100 as well
   as up 200, and the boy hangs 15 (not 20) before the chain */
static inline void initCage_ntscaug6jun26(GObj *o, int down) /* derived name */
{
    initCage(o);
    if (down) {
        cageUpDown.b[1] = cageUpDown.a[1] - 100.0f;
    }
}

static inline void cageMove_ntscaug6jun26(GObj *cage, GObj *o, float *dst, float *lo, float *hi,
                                          float *res, float x, float y, float z) /* derived name */
{
    dst[0] = x;
    dst[1] = y;
    dst[2] = z;
    GetCageChainPoint(lo, hi, cage);
    if (ICO_JUN26) {
        dst[0] = lo[0];
        dst[2] = lo[2];
    } else {
        _InterGV(dst, lo, hi, dst[1] - lo[1], hi[1] - dst[1]);
    }
    sceVu0ScaleVector(res, test_CURRENTORIENT(o), -15.0f);
    sceVu0AddVector(res, dst, res);
    if (ICO_JUN26) {
        SetDirectRootPositionNoFittingWithNodePoint(o, 35, res, 1.0f);
    } else {
        ACTSetPositionNodeWithFitting(o, 0x23, res, 1.0f);
    }
}

static void TestCageUpDown_jun26(GObj *cage, GObj *gobj)
{
    float vA[4];
    float vB[4];
    float vC[4];
    float vD[4];
    float vE[4];
    float vF[4];
    float vG[4];
    float vH[4];
    int mot = GOBJ_SUB(gobj)->ctrl.motion;
    int n;

    GetCageChainPoint(vB, vC, cage);
    GOBJ_SUB(boyGObj)->root.ropeState = 0;
    switch (mot) {
    case 127:
        break;
    case 126:
        if (GOBJ_ACT(gobj)->actMode == 63) {
            if (cageUpDown.last != mot) {
                initCage_ntscaug6jun26(gobj, 1);
            }
            _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                     (float)(cageUpDown.lim - cageUpDown.cnt));
            cageMove_ntscaug6jun26(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
            cageUpDown.cnt = cageUpDown.cnt + 1;
        } else {
            if (cageUpDown.last != mot) {
                initCage_ntscaug6jun26(gobj, 1);
            }
            _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                     (float)(cageUpDown.lim - cageUpDown.cnt));
            vA[1] = vA[1] < vB[1] ? vB[1] : (vC[1] < vA[1] ? vC[1] : vA[1]);
            cageMove_ntscaug6jun26(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
            cageUpDown.cnt = cageUpDown.cnt + 1;
        }
        break;
    case 128:
    case 129:
        if (cageUpDown.last != mot) {
            initCage_ntscaug6jun26(gobj, 0);
        }
        _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                 (float)(cageUpDown.lim - cageUpDown.cnt));
        vA[1] = vA[1] < vB[1] ? vB[1] : (vC[1] < vA[1] ? vC[1] : vA[1]);
        cageMove_ntscaug6jun26(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
        cageUpDown.cnt = cageUpDown.cnt + 1;
        break;
    default:
        GetSkeltonPosition(vA, boyGObj, 22);
        vA[0] = vB[0];
        vA[2] = vB[2];
        GOBJ_SUB(boyGObj)->root.holdPoint[0] = vA[0];
        GOBJ_SUB(boyGObj)->root.holdPoint[1] = vA[1];
        GOBJ_SUB(boyGObj)->root.holdPoint[2] = vA[2];
        GOBJ_SUB(boyGObj)->root.ropeState = 1;
        break;
    }
    cageUpDown.last = mot;
}

static void TestCageUpDown_ntscaug6(GObj *cage, GObj *gobj)
{
    float vA[4];
    float vB[4];
    float vC[4];
    float vD[4];
    float vE[4];
    float vF[4];
    float vG[4];
    float vH[4];
    int mot = GOBJ_SUB(gobj)->ctrl.motion;
    int n;

    GetCageChainPoint(vB, vC, cage);
    GOBJ_SUB(boyGObj)->root.ropeState = 0;
    switch (mot) {
    case 118:
        break;
    case 117:
        if (GOBJ_ACT(gobj)->actMode == 63) {
            if (cageUpDown.last != mot) {
                initCage_ntscaug6jun26(gobj, 1);
            }
            _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                     (float)(cageUpDown.lim - cageUpDown.cnt));
            cageMove_ntscaug6jun26(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
            cageUpDown.cnt = cageUpDown.cnt + 1;
        } else {
            if (cageUpDown.last != mot) {
                initCage_ntscaug6jun26(gobj, 1);
            }
            _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                     (float)(cageUpDown.lim - cageUpDown.cnt));
            vA[1] = vA[1] < vB[1] ? vB[1] : (vC[1] < vA[1] ? vC[1] : vA[1]);
            cageMove_ntscaug6jun26(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
            cageUpDown.cnt = cageUpDown.cnt + 1;
        }
        break;
    case 119:
    case 120:
        if (cageUpDown.last != mot) {
            initCage_ntscaug6jun26(gobj, 0);
        }
        _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                 (float)(cageUpDown.lim - cageUpDown.cnt));
        vA[1] = vA[1] < vB[1] ? vB[1] : (vC[1] < vA[1] ? vC[1] : vA[1]);
        cageMove_ntscaug6jun26(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
        cageUpDown.cnt = cageUpDown.cnt + 1;
        break;
    default:
        GetSkeltonPosition(vA, boyGObj, 22);
        _InterGV(vA, vB, vC, vA[1] - vB[1], vC[1] - vA[1]);
        GOBJ_SUB(boyGObj)->root.holdPoint[0] = vA[0];
        GOBJ_SUB(boyGObj)->root.holdPoint[1] = vA[1];
        GOBJ_SUB(boyGObj)->root.holdPoint[2] = vA[2];
        GOBJ_SUB(boyGObj)->root.ropeState = 1;
        break;
    }
    cageUpDown.last = mot;
}

static void TestCageUpDown(GObj *cage, GObj *gobj)
{
    if (ICO_JUN26) {
        TestCageUpDown_jun26(cage, gobj);
        return;
    }
    if (ICO_NTSCAUG6) {
        TestCageUpDown_ntscaug6(cage, gobj);
        return;
    }
    float vA[4];
    float vB[4];
    float vC[4];
    float vD[4];
    float vE[4];
    float vF[4];
    float vG[4];
    float vH[4];
    int mot = GOBJ_SUB(gobj)->ctrl.motion;

    GetCageChainPoint(vB, vC, cage);
    GOBJ_SUB(boyGObj)->root.ropeState = 0;
    switch (mot) {
    case 0x78:
        putRoot(gobj, vE, vB, vC, 1);
        chainUpdate(gobj, vG, vH, vB, vC);
        break;
    case 0x77:
        if (GOBJ_ACT(gobj)->actMode == 63) {
            putRoot(gobj, vE, vB, vC, 0);
            chainUpdate(gobj, vE, vF, vB, vC);
        } else {
            putRoot(gobj, vE, vB, vC, 1);
            chainUpdate(gobj, vE, vF, vB, vC);
        }
        break;
    case 0x79:
    case 0x7A:
        if (cageUpDown.last != mot) {
            initCage(gobj);
        }
        _InterGV(vA, cageUpDown.a, cageUpDown.b, (float)cageUpDown.cnt,
                 (float)(cageUpDown.lim - cageUpDown.cnt));
        vA[1] = vA[1] < vB[1] ? vB[1] : (vC[1] < vA[1] ? vC[1] : vA[1]);
        cageMove(cage, gobj, vF, vG, vH, vE, vA[0], vA[1], vA[2]);
        cageUpDown.cnt = cageUpDown.cnt + 1;
        chainUpdate(gobj, vE, vF, vB, vC);
        break;
    default:
        if (cageUpDown.last != mot) {
            GetSkeltonPosition((float *)&GOBJ_WORK(gobj)->handPosX, gobj, 22);
        }
        _InterGV(vD, vB, vC, GOBJ_WORK(gobj)->handPosY - vB[1], vC[1] - GOBJ_WORK(gobj)->handPosY);
        SetChainRootUpdateMode(gobj, 3, vD);
        break;
    }
    cageUpDown.last = mot;
}

typedef union { /* field names derived */
    float f[4];
    long long ll[2];
} RsVec4; /* derived name */

static inline unsigned char ropeSpecialWallHit(RsVec4 *p1, ClimbCol *hit) /* derived name */
{
    sceVu0FVECTOR va = {0.0f, 0.0f, -20.0f, 1.0f};
    sceVu0FVECTOR vb = {0.0f, 0.0f, 20.0f, 1.0f};
    ClipWork work;
    int i;

    /* the original sets only the two points; ClipWall reads the radius
       from the stack word: zero here */
    memset(&work, 0, sizeof(work));
    for (i = 0; i < 4; i++) {
        sceVu0UnitMatrix((void *)MatrixDrive_GetMatrix());
        MatrixDrive_TransMatrix(p1->f[0], p1->f[1] + 0.0f, p1->f[2]);
        MatrixDrive_RotMatrixY((short)(int)((float)i * 0.7853982f * 32768.0f / 3.1415927f));
        sceVu0ApplyMatrix(work.pt[0], (void *)MatrixDrive_GetMatrix(), va);
        sceVu0ApplyMatrix(work.pt[1], (void *)MatrixDrive_GetMatrix(), vb);
        ClipWall(&work);
        if (work.wall.elem != 0) {
            hit->wallSrc = work.wall.o;
            hit->wall = work.wall.elem;
            return 1;
        }
    }
    return 0;
}

static void actCommonRopeSpecial_jun26(GObj *volatile self)
{
    Act *s;
    ClimbCol hit;
    RsVec4 p1;
    RsVec4 p2;
    RsVec4 pos;
    GObj *cage;
    unsigned char found;

    s = GOBJ_ACT(self);
    cage = s->env.cageObj.obj;
    GetCageChainPoint(p1.f, p2.f, cage);
    found = ropeSpecialWallHit(&p1, &hit);
    GOBJ_SUB(self)->root.ropeState = 0;
    while (1) {
        if (GOBJ_SUB(self)->ctrl.motion == 125) {
            s->flags18.ll &= ~(1ULL << 63);
        }
        GetSkeltonPosition(pos.f, self, 35);
        GetCageChainPoint(p1.f, p2.f, cage);
        if (debug_font_flag & 1) {
            debug_Printf(10, 120, 0xFFFFFFF, "%d, %d\n",
                         (int)*(float *)((char *)test_CURRENTROOT((void *)self) + 4), (int)p2.f[1]);
        }
        if (*(float *)((char *)test_CURRENTROOT((void *)self) + 4) > p2.f[1] - 30.0f) {
            ACTSendMailCorrect(self, 177);
        }
        if (found && pos.f[1] < p1.f[1] + 10.0f) {
            GOBJ_ACT(self)->enemy->climbObj = cage;
            GetOrientOfWall((char *)GOBJ_ACT(self)->enemy->climbOrient, hit.wall, &hit.wallSrc);
            GOBJ_ACT(self)->enemy->climbPos[0] = p1.f[0];
            GOBJ_ACT(self)->enemy->climbPos[1] = p1.f[1];
            GOBJ_ACT(self)->enemy->climbPos[2] = p1.f[2];
            GOBJ_ACT(self)->enemy->climbPos[1] -= 100.0f;
            GOBJ_ACT(self)->enemy->climbCol = hit;
            ActSendMail_WithAdditionalData(self, 158, (void *)self,
                                           GOBJ_ACT(self)->enemy->climbOrient);
        }
        TestCageUpDown(cage, (void *)self);
        _ACTWait(1);
    }
}

void actCommonRopeSpecial(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonRopeSpecial_jun26(self);
        return;
    }
    Act *s;
    ClimbCol hit;
    RsVec4 p1;
    RsVec4 p2;
    RsVec4 pos;
    GObj *cage;
    unsigned char found;

    s = GOBJ_ACT(self);
    cage = s->env.cageObj.obj;
    if (!ICO_NTSCAUG6JUN26) {
        if (cage != 0) {
            GOBJ_WORK(self)->ropeCage = cage;
        } else {
            cage = GOBJ_WORK(self)->ropeCage;
        }
        if (((int *)GOBJ_WORK(self)->modeHist)[0] == 4 ||
            ((int *)GOBJ_WORK(self)->modeHist)[0] == 5) {
            GetSkeltonPosition((float *)&GOBJ_WORK(self)->handPosX, self, 35);
        } else {
            GetSkeltonPosition((float *)&GOBJ_WORK(self)->handPosX, self, 22);
        }
    }
    GetCageChainPoint(p1.f, p2.f, cage);
    found = ropeSpecialWallHit(&p1, &hit);
    GOBJ_SUB(self)->root.ropeState = 0;
    while (1) {
        if (GOBJ_SUB(self)->ctrl.motion == PAL_NTSCAUG6JUN26(118, 116)) {
            s->flags20.ll &= ~(PAL_NTSC_AUG6(1ULL << 11, 1ULL << 2, 1ULL << 1));
        }
        GetSkeltonPosition(pos.f, self, 35);
        GetCageChainPoint(p1.f, p2.f, cage);
        if (debug_font_flag & 1) {
            debug_Printf(10, 120, 0xFFFFFFF, "%d, %d\n",
                         (int)*(float *)((char *)test_CURRENTROOT((void *)self) + 4), (int)p2.f[1]);
        }
        if (*(float *)((char *)test_CURRENTROOT((void *)self) + 4) > p2.f[1] - 30.0f) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        }
        if (found && pos.f[1] < p1.f[1] + PAL_NTSCAUG6JUN26(60.0f, 10.0f)) {
            GOBJ_ACT(self)->enemy->climbObj = cage;
            GetOrientOfWall((char *)GOBJ_ACT(self)->enemy->climbOrient, hit.wall, &hit.wallSrc);
            GOBJ_ACT(self)->enemy->climbPos[0] = p1.f[0];
            GOBJ_ACT(self)->enemy->climbPos[1] = p1.f[1];
            GOBJ_ACT(self)->enemy->climbPos[2] = p1.f[2];
            GOBJ_ACT(self)->enemy->climbPos[1] -= 100.0f;
            GOBJ_ACT(self)->enemy->climbCol = hit;
            ActSendMail_WithAdditionalData(self, PAL_NTSC_AUG6JUN26(0xB0, 163, 161), (void *)self,
                                           GOBJ_ACT(self)->enemy->climbOrient);
        }
        TestCageUpDown(cage, (void *)self);
        _ACTWait(1);
    }
}

static void lever_nego1(GObj *self, GObj *lev)
{
    int m = lev->kind;
    if (m < 22) {
        return;
    }
    if (m < 24) {
        goto lever;
    }
    if (m >= 26) {
        return;
    }
    SetWallLeverWithNodePoint(lev, self, 0x16);
    return;
lever:
    SetFloorLeverWithNodePoint(lev, self, 0x16);
}

static void SetDirectRootPositionXZ(void *self, void *pos)
{
    void *ret = test_CURRENTROOT(self);
    *(float *)((char *)pos + 4) = *(float *)((char *)ret + 4);
    if (ICO_JUN26) {
        SetDirectRootPosition(self, pos); /* this build's call (PAL's skips the fitting) */
    } else {
        SetDirectRootPositionNoFitting(self, pos);
    }
}

/* the turn away from the wall, which ACTMotDirToWall and the lever, box,
   bar and truck functions inline */
static inline void actMotDirToWall(GObj *self) /* derived name */
{
    float local[4];
    sceVu0ScaleVector(local,
                      ICO_RAWP(char *, ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act),
                               0x4B0, (char *)&GOBJ_ACT(self)->env),
                      -1.0f);
    SetMotionDirection(self, local);
}

static inline void correctLeverHoldPoint_jun26(GObj *self, GObj *lev) /* derived name */
{
    float w[4];
    if (lev->kind >= 22) {
        if (lev->kind < 24) {
            GetFloorLeverGlobalHoldPoint(w, lev);
        } else if (lev->kind < 26) {
            GetWallLeverGlobalHoldPoint(w, lev);
        }
    }
    SetDirectRootPositionWithNodePoint(self, 22, w,
                                       0.2f); /* this build has no ...NoFittingWithNodePointXZ */
}

static inline void correctLeverHoldPoint(GObj *self, GObj *lev) /* derived name */
{
    if (ICO_JUN26) {
        correctLeverHoldPoint_jun26(self, lev);
        return;
    }
    float w[4];
    if (lev->kind >= 22) {
        if (lev->kind < 24) {
            GetFloorLeverGlobalHoldPoint(w, lev);
        } else if (lev->kind < 26) {
            GetWallLeverGlobalHoldPoint(w, lev);
            if (!ICO_NTSCAUG6JUN26) {
                debug_StdPrintfDummy("%f, %f, %f\n", w[0], w[1], w[2]);
            }
        }
    }
    if (ICO_AUG6JUN26) {
        /* this build has no ...NoFittingWithNodePointXZ (0x1561B0 jal 0x102A10) */
        SetDirectRootPositionNoFittingWithNodePoint(self, 22, w, 0.2f);
    } else {
        SetDirectRootPositionNoFittingWithNodePointXZ(self, 0x16, w, 0.2f);
    }
}

/* the truck lever's hold point: as correctLeverHoldPoint, without the fitting */
static inline void correctTruckLeverHoldPoint(GObj *self, GObj *lev) /* derived name */
{
    float w[4];
    if (lev->kind >= 22) {
        if (lev->kind < 24) {
            GetFloorLeverGlobalHoldPoint(w, lev);
        } else if (lev->kind < 26) {
            GetWallLeverGlobalHoldPoint(w, lev);
        }
    }
    SetDirectRootPositionNoFittingWithNodePoint(self, 22, w, 0.2f);
}

static void actCommonLever_jun26(GObj *volatile self)
{
    float p[4];
    Act *s = GOBJ_ACT(self);
    GObj *lev = s->env.pullObj;

    p[0] = s->env.pullPos[0];
    p[1] = s->env.pullPos[1];
    p[2] = s->env.pullPos[2];
    p[1] = test_CURRENTROOT((void *)self)[1];
    SetDirectRootPositionNoFitting((void *)self, s->env.pullPos);
    actMotDirToWall(self);
    while (1) {
        if (lev != 0) {
            if (GOBJ_SUB(self)->ctrl.frameFlag2 != 0) {
                correctLeverHoldPoint((void *)self, lev);
            }
            if (GOBJ_SUB(self)->ctrl.frameFlag1 != 0) {
                lever_nego1((void *)self, lev);
            }
        }
        _ACTWait(1);
    }
}

void actCommonLever(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonLever_jun26(self);
        return;
    }
    float p[4];
    Act *s = GOBJ_ACT(self);
    GObj *lev = s->env.pullObj;

    GOBJ_WORK(self)->leverTimer = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 5;
    p[0] = s->env.pullPos[0];
    p[1] = s->env.pullPos[1];
    p[2] = s->env.pullPos[2];
    p[1] = test_CURRENTROOT((void *)self)[1];
    if (ICO_NTSCAUG6JUN26) {
        SetDirectRootPositionNoFitting((void *)self, s->env.pullPos);
    } else {
        SetDirectRootPositionNoFittingWithNodePointXZ((void *)self, 0x2C, s->env.pullPos, 1.0f);
    }
    actMotDirToWall(self);
    while (1) {
        if (lev != 0) {
            if (GOBJ_SUB(self)->ctrl.frameFlag2 != 0) {
                correctLeverHoldPoint((void *)self, lev);
            }
            if (GOBJ_SUB(self)->ctrl.frameFlag1 != 0) {
                lever_nego1((void *)self, lev);
            }
        }
        _ACTWait(1);
    }
}

static void EBRAIN_SEND_MES(void *enemy, int mes)
{
    if (enemy && ((struct GObj *)enemy)->kind == 4)
        eBrainSendMes(enemy, mes);
}

inline void actCommonPlay(GObj *volatile self)
{
    debug_StdPrintfDummy("enter actCommonPlay\n");
    _ACTWait(0);
}

static void DamageFunc(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    debug_StdPrintfDummy("damage\n");
    if (self != girlGObj) {
        s->life -= (float)GOBJ_ACT(self)->damage;
    }
    if (self->kind == 4) {
        EnemyBattleWork *b;
        EBRAIN_SEND_MES(self, 5);
        b = GOBJ_ACT(self)->enemy;
        EnemyDeleteParticle(self, b->hitDir, b->hitNodes);
    }
}

static void DownFunc(GObj *self)
{
    DamageFunc(self);
    if (self->kind == 1) {
        EBRAIN_SEND_MES((void *)GOBJ_ACT(self)->attacker, 6);
    }
}

inline void actCommonDamage(GObj *volatile self)
{
    debug_StdPrintfDummy("enter actCommonDamage\n");
    SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    DamageFunc(self);
    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
        _ACTWait(360);
    }
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

/* PC port: port/game/variants.h: whether the down action keeps the actor
   invincible (the game's `hit` flag, set every frame he lies).  Ico keeps it
   only while Shadows wait while Ico is down is On; every other actor always. */
extern int ico_variant_down_keeps_hit(int is_boy);

/* PC port: port/game/difficulty.h's knock-down limit (the journey's
   difficulty, Rules > Knock-down limit).  Every copy of actCommonDown asks
   ico_gs_knockdown (port/game/gamestate.c) at its entry whether this fall is
   the one that reaches the limit.  A fall counts when the boy was put down
   by a hit (Act.attacker, which AttackMail sets with the hit's mail and
   ACTGame_BeforeFunc clears while he stands), not when he lands from a fall
   the down act began (the European body's mails 55 and 56, which skip its
   DownFunc) nor when he loses his footing at a ledge (CLIFF_HESITATE's mail
   into this act, boyact.c).  At the limit the copy runs actDownGameOver
   after its own DownFunc instead of its loop: he lies as the game's own
   death lies (actCommonDie: the game over after
   ((60 - systemStatus[0] * 10) / systemStatus[1]) * 2 frames, 2 s at 50 and
   60 Hz alike) and is unhittable (hit set every frame, whatever Shadows wait
   while Ico is down is).  No get-up mail is sent, so only a mail from
   outside can take him out of the act; actAfterDown then asks for the game
   over at once, so the limit's game over never goes missing. */
static void actDownGameOverNow(int why)
{
    if (!ico_gs_knock_game_over_take(why)) {
        return; /* asked for already, or the game over came another way */
    }
    if (ICO_JUN26) {
        /* the demo's death paths: InitSceneObjects_jun26 never clears
           gameover_layout_flag, so ACT_LAYOUT_GAMEOVER works once a session
           there */
        ico_gs_signal_game_over_once();
        lt_switch_layout(PAL_JPNKORCNCHN_NTSCAUG6JUN26(62, 59, 58));
        return;
    }
    ACT_LAYOUT_GAMEOVER();
}

static void actDownGameOver(GObj *volatile self)
{
    int cnt;

    for (cnt = 0; cnt <= ((60 - systemStatus[0] * 10) / systemStatus[1]) * 2; cnt++) {
        GOBJ_ACT(self)->hit = 1;
        _ACTWait(1);
    }
    actDownGameOverNow(ICO_GS_KNOCK_LAY_END);
    while (1) {
        GOBJ_ACT(self)->hit = 1;
        _ACTWait(1);
    }
}

/* PC port: port/game/gamestate.c's live sampler (the knock-down limit's
   in-fall latch): the actor's get-up timer, which actAfterDown sets when the
   down act is left and ACTGame_BeforeFunc counts down */
int ico_gs_game_down_timer(GObj *self)
{
    return GOBJ_ACT(self)->work != 0 ? GOBJ_WORK(self)->downTimer : 0;
}

static void actCommonDown_ntsc(GObj *volatile self)
{
    float v[4];
    Act *s = GOBJ_ACT(self);
    int over;

    debug_StdPrintfDummy("enter actCommonDown\n");
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterDown;
    /* PC port: the knock-down limit (actDownGameOver, above); this disc has
       no landing re-entry */
    over = ico_gs_knockdown(self == boyGObj, 0, GOBJ_ACT(self)->attacker != 0,
                            ico_gs_game_down_timer(self), s->intrKind);
    if (self == boyGObj) {
        brainAddLevelGirl(1000.0f);
    }
    if (self == girlGObj) {
        sceVu0ScaleVector(v, GOBJ_ACT(self)->attackDir, -1.0f);
        SetMotionDirection(self, v);
    } else {
        SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    }
    DownFunc(self);
    if (over) {
        actDownGameOver(self); /* PC port: never returns */
    }
    while (1) {
        if (self->kind != 4 && ico_variant_down_keeps_hit(self == boyGObj)) {
            GOBJ_ACT(self)->hit = 1;
        }
        ACTSendMailCorrect(self, 183);
        _ACTWait(1);
    }
}

inline static void actCommonDown_jun26(GObj *volatile self)
{
    float v[4];
    Act *s = GOBJ_ACT(self);
    int over;

    debug_StdPrintfDummy("enter actCommonDown\n");
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterDown;
    /* PC port: the knock-down limit (actDownGameOver, above); this disc has
       no landing re-entry */
    over = ico_gs_knockdown(self == boyGObj, 0, GOBJ_ACT(self)->attacker != 0,
                            ico_gs_game_down_timer(self), s->intrKind);
    if (self == girlGObj) {
        sceVu0ScaleVector(v, GOBJ_ACT(self)->attackDir, -1.0f);
        SetMotionDirection(self, v);
    } else {
        SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    }
    DownFunc(self);
    if (over) {
        actDownGameOver(self); /* PC port: never returns */
    }
    while (1) {
        if (self->kind != 4 && ico_variant_down_keeps_hit(self == boyGObj)) {
            GOBJ_ACT(self)->hit = 1;
        }
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

static void actCommonDown_aug6(GObj *volatile self)
{
    float v[4];
    Act *s = GOBJ_ACT(self);
    int over;

    debug_StdPrintfDummy("enter actCommonDown\n");
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterDown;
    /* PC port: the knock-down limit (actDownGameOver, above); this disc has
       no landing re-entry */
    over = ico_gs_knockdown(self == boyGObj, 0, GOBJ_ACT(self)->attacker != 0,
                            ico_gs_game_down_timer(self), s->intrKind);
    if (self == boyGObj) {
        brainAddLevelGirl(1000.0f);
    }
    if (self == girlGObj) {
        sceVu0ScaleVector(v, GOBJ_ACT(self)->attackDir, -1.0f);
        SetMotionDirection(self, v);
    } else {
        SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    }
    DownFunc(self);
    if (over) {
        actDownGameOver(self); /* PC port: never returns */
    }
    while (1) {
        if (self->kind != 4 && ico_variant_down_keeps_hit(self == boyGObj)) {
            GOBJ_ACT(self)->hit = 1;
        }
        ACTSendMailCorrect(self, 180);
        _ACTWait(1);
    }
}

void actCommonDown(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonDown_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actCommonDown_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actCommonDown_aug6(self);
        return;
    }
    float v[4];
    Act *s = GOBJ_ACT(self);
    int notDamage = s->intrKind != 55 && s->intrKind != 56;
    int over;

    debug_StdPrintfDummy("enter actCommonDown\n");
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterDown;
    /* PC port: the knock-down limit (actDownGameOver, above); mails 55 and
       56 are the landing of a fall this act began */
    over = ico_gs_knockdown(self == boyGObj, !notDamage, GOBJ_ACT(self)->attacker != 0,
                            ico_gs_game_down_timer(self), s->intrKind);
    if (notDamage) {
        if (self == boyGObj) {
            brainAddLevelGirl(1000.0f);
        }
        if (self == girlGObj) {
            sceVu0ScaleVector(v, GOBJ_ACT(self)->attackDir, -1.0f);
            SetMotionDirection(self, v);
        } else {
            SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
        }
        DownFunc(self);
    }
    GOBJ_ACT(self)->enemy->liftLevel = 16;
    if (over) {
        actDownGameOver(self); /* PC port: never returns */
    }
    while (1) {
        if (self->kind != 4 && ico_variant_down_keeps_hit(self == boyGObj)) {
            GOBJ_ACT(self)->hit = 1;
        }
        ACTSendMailCorrect(self, 0xC7);
        if (GOBJ_ACT(self)->enemy->liftLevel <= 0) {
            ACTSendMailCorrect(self, 0x124);
        }
        _ACTWait(1);
    }
}

static inline void dieNotifyObjects(GObj *self) /* derived name */
{
    void *g;

    if (self->labelId == PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(3757, 3734, 3453, 3415, 3246)) {
        gamesysObjInfoCls(4, PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(0xEAD, 3734, 3453, 3415, 3246));
        gamesysObjInfoCls(PAL_JPNKORCNCHN(0x21, 33),
                          PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(0xEAE, 3735, 3454, 3416, 3247));
    }
    g = isysGObjSearchFromObjKindID_begin(PAL_NTSCAUG6_JUN26(0x2F, 46, 45));
    if (g == 0) {
        g = isysGObjSearchFromObjKindID_begin(PAL_NTSC_AUG6_JUN26(0x41, 64, 63, 62));
    }
    if (self->kind == 4 && g != 0) {
        iosOmSendMail(g, 0x12, self);
    }
}

static void actCommonDie_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int cnt = 0;
    float t;

    debug_StdPrintfDummy("enter actCommonDie\n");
    SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    DownFunc(self);
    GOBJ_ACT(self)->hit = 1;
    dieNotifyObjects(self);
    while (1) {
        if (self->kind == 4) {
            _ACTWait(1);
            enemySetParticleDie(test_CURRENTROOT((void *)self), GOBJ_ACT(self)->attackDir);
            EnemySetfDisappearAll(self);
            actEnemyFlagOnDead(self);
            ico_gs_signal(ICO_GS_EV_ENEMY_KILLED, self->labelId);
            ACTGame_DeleteActorInformation(self);
            for (t = 0.0f; t < (float)(((60 - systemStatus[0] * 10) / systemStatus[1]) * 6);
                 t += GOBJ_WORK(self)->disappearSpeed) {
                float d = (t + t - (float)(((60 - systemStatus[0] * 10) / systemStatus[1]) * 6)) /
                          (float)(((60 - systemStatus[0] * 10) / systemStatus[1]) * 6);
                if (d < 0.01f) {
                    d = 0.01f;
                }
                SetEnemyDissolve(self, d);
                if ((int)((long long)s->flags20.ll >> 6) & 1) {
                    t += 10.0f;
                }
                _ACTWait(1);
            }
            actEnemyHyde(self);
            _ACTWait(0);
        }
        if (self == boyGObj || self == girlGObj) {
            if (((60 - systemStatus[0] * 10) / systemStatus[1]) * 2 < cnt) {
                ico_gs_signal_game_over_once(); /* PC port: this death path skips ACT_LAYOUT_GAMEOVER */
                lt_switch_layout(58);
                _ACTWait(0);
            }
        }
        cnt++;
        _ACTWait(1);
    }
}

void actCommonDie(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonDie_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    int cnt = 0;
    float t;
    int corpse;

    if (s->intrKind == PAL_AUG6JUN26(44, 43)) {
        corpse = 1;
    } else {
        corpse = 0;
    }
    debug_StdPrintfDummy("enter actCommonDie\n");
    SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    DownFunc(self);
    GOBJ_ACT(self)->hit = 1;
    dieNotifyObjects(self);
    if (ICO_NTSC) {
        if (self->labelId == 3453) {
            ResetReviveCountEnemy(self);
        }
    } else if (ICO_AUG6JUN26) {
    } else {
        if (self->labelId == PAL_JPNKORCNCHN(3757, 3734)) {
            ResetReviveCountEnemy(self);
        }
    }
    while (1) {
        if (corpse) {
            ACTSetPositionWithFitting((void *)self, test_CURRENTROOT((void *)self));
        }
        if (self->kind == 4) {
            _ACTWait(1);
            enemySetParticleDie(test_CURRENTROOT((void *)self), GOBJ_ACT(self)->attackDir);
            EnemySetfDisappearAll(self);
            actEnemyFlagOnDead(self);
            ico_gs_signal(ICO_GS_EV_ENEMY_KILLED, self->labelId);
            ACTGame_DeleteActorInformation(self);
            for (t = 0.0f; t < (float)(((60 - systemStatus[0] * 10) / systemStatus[1]) * 6);
                 t += GOBJ_WORK(self)->disappearSpeed) {
                float d = (t + t - (float)(((60 - systemStatus[0] * 10) / systemStatus[1]) * 6)) /
                          (float)(((60 - systemStatus[0] * 10) / systemStatus[1]) * 6);
                if (d < 0.01f) {
                    d = 0.01f;
                }
                SetEnemyDissolve(self, d);
                if ((s->flags20.ll & (PAL_NTSC_AUG6(1LL << 22, 1LL << 11, 1LL << 8))) != 0) {
                    t += 10.0f;
                }
                _ACTWait(1);
            }
            actEnemyHyde(self);
            _ACTWait(0);
        }
        if (self == boyGObj || self == girlGObj) {
            if (((60 - systemStatus[0] * 10) / systemStatus[1]) * 2 < cnt) {
                ACT_LAYOUT_GAMEOVER();
                _ACTWait(0);
            }
        }
        cnt++;
        _ACTWait(1);
    }
}

static int Cling(GObj *self, int idx, ICO_WORD_PTR(GObj *) target)
{
    float q[4];
    ClingRec *r;
    int i;
    int v;

    r = &clingData[idx];
    memset(q, 0, 16);
    q[3] = 1.0f;
    if (!((unsigned int)idx < 15)) {
        debug_assert("src/commonact.c", 2733);
        __assert("src/commonact.c", 2733,
                 "index>=ClingDataID_cling_start && index<ClingDataID_cling_end");
    }
    for (i = 0; i < 3; i++) {
        v = (r->rot[i] << 15) / 180;
        if (v != 0) {
            switch (i) {
            case 0:
                RotQuaternionX(q, v);
                break;
            case 1:
                RotQuaternionY(q, v);
                break;
            case 2:
                RotQuaternionZ(q, v);
                break;
            }
        }
    }
    SetMotionNodeFixModeParameter((void *)self, (void *)target, r->mode, r->node, q, r->pos[0],
                                  r->pos[1], r->pos[2], 1.0f);
    return r->motion;
}

void actCommonCling(GObj *volatile self)
{
    int no;
    ICO_WORD_PTR(GObj *) tgt;

    no = (int)(_GetRandom() * 10.0f) % 15;
    tgt = GOBJ_ACT(self)->enemy->clingReq;

    GOBJ_ACT(self)->enemy->clingTarget = tgt;
    ACTGameCollisionOff((volatile int *)self);
    Cling(self, no, tgt);
    _ACTWait(0);
}

void actCommonSlip(GObj *volatile self)
{
    float dir[4];
    float v2[4];
    float v3[4];

    if (ICO_RAW(unsigned char, GOBJ_ACT(self)->enemy, 0x280, GOBJ_ACT(self)->enemy->slipFront) ==
        0) {
        dir[0] = GOBJ_ACT(self)->enemy->slipDirX;
        dir[1] = GOBJ_ACT(self)->enemy->slipDirY;
        dir[2] = GOBJ_ACT(self)->enemy->slipDirZ;
    } else {
        sceVu0ScaleVector(dir, (float *)&GOBJ_ACT(self)->enemy->slipDirX, -1.0f);
    }
    v2[0] = GOBJ_ACT(self)->enemy->slipDirX;
    v2[1] = GOBJ_ACT(self)->enemy->slipDirY;
    v2[2] = GOBJ_ACT(self)->enemy->slipDirZ;
    sceVu0ScaleVector(v3, (float *)&GOBJ_ACT(self)->enemy->slipDirX, 30.0f);
    v3[1] = -20.0f;
    while (1) {
        SetMotionDirectionSmooze(self, dir, 3.0f);
        _ACTWait(1);
    }
}

static inline void actCommonStoneDead_jun26(GObj *volatile self)
{
    SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    _ACTWait(600);
    ico_gs_signal_game_over_once(); /* PC port: this death path skips ACT_LAYOUT_GAMEOVER */
    lt_switch_layout(58);
    _ACTWait(0);
}

void actCommonStoneDead(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonStoneDead_jun26(self);
        return;
    }
    float center[4];
    float dir[4];
    Act *s = GOBJ_ACT(self);

    if (s->intrKind == 34) {
        SetBoyStonizedVisual(self);
        GetGameOverEffectCenterPosition(center);
        _OrientXZGV(dir, center, test_CURRENTROOT((void *)self));
        SetMotionDirection(self, dir);
    } else {
        ACTSetPositionWithFitting((void *)self, test_CURRENTROOT((void *)self));
        SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
        self->drawMask = 0;
    }
    enable_game_pause = 0;
    scpBoyControlReadDisable = 1;
    _ACTWait(300);
    ACT_LAYOUT_GAMEOVER();
    _ACTWait(0);
}

typedef struct { /* field names derived */
    char pad0[20];
    int f14;
} ReviveSub; /* derived name */

static inline void actCommonRevive_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    debug_StdPrintfDummy("enter actCommonRevive\n");
    ACTGameCollisionOff((volatile int *)self);
    s->after = (void *)afterCommonRevive;
    SetDirectRootPosition((void *)self, &s->restartPosX);
    EnemySetfAppearAll((void *)self);
    for (;;) {
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

inline void actCommonRevive(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonRevive_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    debug_StdPrintfDummy("enter actCommonRevive\n");
    ACTGameCollisionOff((volatile int *)self);
    s->after = (void *)afterCommonRevive;
    SetDirectRootPositionNoFitting((void *)self, &s->restartPosX);
    EnemySetfAppearAll((void *)self);
    for (;;) {
        ResetEnemyPositionInfo((void *)self);
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    char pad0[20];
    int f14;
    char pad18[52];
    int f4C;
} StoneSub; /* derived name */

static void actCommonStone_jun26(GObj *volatile self)
{
    StoneSub *s = (StoneSub *)(char *)GOBJ_ACT(self);

    ((Act *)s)->after = (void *)afterCommonStone;
    ICO_RAW(int,
            ICO_RAW(char *, ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act), 0x680,
                    (char *)GOBJ_ACT(self)->enemy),
            0x2A0, GOBJ_ACT(self)->enemy->stonePair) = 0;
    while (1) {
        if (debug_font_flag & 1) {
            debug_Printf(10, 170, 0xFFFFFFF, "count =(%d)\n", GOBJ_ACT(self)->enemy->liftLevel);
        }
        if (debug_font_flag & 1) {
            debug_Printf(10, 180, 0xFFFFFFF, "level =(%d)\n", GOBJ_ACT(self)->enemy->stoneLevel);
        }
        switch (GOBJ_ACT(self)->enemy->stoneLevel) {
        case 0:
        case 1:
            break;
        case 2:
            _ACTParaStatus_Set(self, 33);
            break;
        default:
            _ACTParaStatus_Set(self, 34);
            break;
        }
        if (GOBJ_ACT(self)->enemy->liftLevel < 0) {
            ACTSendMailCorrect(self, 177);
            GOBJ_ACT(self)->enemy->stoneLevel = 0;
        }
        if (ICO_RAW(int, s, 0x4C, GOBJ_ACT(self)->modeFrame) >= 0x3D &&
            GOBJ_ACT(self)->enemy->stoneLevel >= 3) {
            ico_gs_signal_game_over_once(); /* PC port: this death path skips ACT_LAYOUT_GAMEOVER */
            lt_switch_layout(58);
        }
        ACTSendMailCorrect(self, 103);
        _ACTWait(1);
    }
}

void actCommonStone(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonStone_jun26(self);
        return;
    }
    StoneSub *s = (StoneSub *)(char *)GOBJ_ACT(self);

    ((Act *)s)->after = (void *)afterCommonStone;
    ICO_RAW(int,
            ICO_RAW(char *, ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act), 0x680,
                    (char *)GOBJ_ACT(self)->enemy),
            0x2A0, GOBJ_ACT(self)->enemy->stonePair) = 0;
    while (1) {
        if (debug_font_flag & 1) {
            debug_Printf(10, 170, 0xFFFFFFF, "count =(%d)\n", GOBJ_ACT(self)->enemy->liftLevel);
        }
        if (debug_font_flag & 1) {
            debug_Printf(10, 180, 0xFFFFFFF, "level =(%d)\n", GOBJ_ACT(self)->enemy->stoneLevel);
        }
        switch (GOBJ_ACT(self)->enemy->stoneLevel) {
        case 0:
        case 1:
            break;
        case 2:
            _ACTParaStatus_Set(self, PAL_NTSCAUG6JUN26(0x26, 33));
            break;
        default:
            _ACTParaStatus_Set(self, PAL_NTSCAUG6JUN26(0x27, 34));
            break;
        }
        if (GOBJ_ACT(self)->enemy->liftLevel < 0) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
            GOBJ_ACT(self)->enemy->stoneLevel = 0;
        }
        if (ICO_RAW(int, s, 0x4C, GOBJ_ACT(self)->modeFrame) >= 0x3D &&
            GOBJ_ACT(self)->enemy->stoneLevel >= 3) {
            ACT_LAYOUT_GAMEOVER();
            _ACTWait(0);
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0x70, 105, 104));
        _ACTWait(1);
    }
}

static inline void actCommonSofa_ntsc(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    SetDirectRootPositionNoFitting((void *)self, s->env.sofaPos);
    GOBJ_ACT(self)->enemy->sofaWake = 0;
    GOBJ_ACT(self)->enemy->dirSmoothFrames = 0;
    GOBJ_ACT(self)->enemy->dirSmoothFrames2 = 0;
    s->sofa = *(void **)&s->env.sofaObj;
    while (1) {
        GOBJ_WORK(self)->sofaTimer = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 3;
        if (GOBJ_ACT(self)->enemy->sofaWake > GOBJ_ACT(self)->enemy->sofaWakeTime) {
            ACTSendMailCorrect(self, 108);
        }
        GOBJ_ACT(self)->enemy->sofaWake += 1;
        _ACTWait(1);
    }
}

static inline void actCommonSofa_aug6jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    if (ICO_JUN26) {
        SetDirectRootPosition((void *)self, s->env.sofaPos);
    } else {
        SetDirectRootPositionNoFitting((void *)self, s->env.sofaPos);
    }
    GOBJ_ACT(self)->enemy->sofaWake = 0;
    GOBJ_ACT(self)->enemy->dirSmoothFrames = 0;
    GOBJ_ACT(self)->enemy->dirSmoothFrames2 = 0;
    s->sofa = *(void **)&s->env.sofaObj;
    while (1) {
        if (GOBJ_ACT(self)->enemy->sofaWake > GOBJ_ACT(self)->enemy->sofaWakeTime) {
            ACTSendMailCorrect(self, PAL_JUN26(107, 106));
        }
        GOBJ_ACT(self)->enemy->sofaWake += 1;
        _ACTWait(1);
    }
}

void actCommonSofa(GObj *volatile self)
{
    if (ICO_NTSC) {
        actCommonSofa_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actCommonSofa_aug6jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    SetDirectRootPositionNoFitting((void *)self, s->env.sofaPos);
    GOBJ_ACT(self)->enemy->sofaWake = 0;
    GOBJ_ACT(self)->enemy->dirSmoothFrames = 0;
    GOBJ_ACT(self)->enemy->dirSmoothFrames2 = 0;
    s->sofa = *(void **)&s->env.sofaObj;
    while (1) {
        GOBJ_WORK(self)->sofaTimer = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 3;
        GOBJ_WORK(self)->sofaRestTimer = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 10;
        if (GOBJ_ACT(self)->enemy->sofaWake > GOBJ_ACT(self)->enemy->sofaWakeTime) {
            ACTSendMailCorrect(self, 0x73);
        }
        GOBJ_ACT(self)->enemy->sofaWake += 1;
        _ACTWait(1);
    }
}

static void BoxBarSoundOn(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    switch (s->actMode) {
    case 0x31:
        ExecBoxMoveStartReaction(s->box, (int)s->pushDir);
        break;
    case 0x33:
        ExecRotObjectMoveStartReaction(s->env.barObj);
        break;
    }
}

static void BoxBarSoundOff(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    switch (s->actMode) {
    case 0x31:
        ExecBoxMoveEndReaction(s->box);
        break;
    case 0x33:
        ExecRotObjectMoveEndReaction(s->env.barObj);
        break;
    }
}

static void _boxbar_set_sound(GObj *self, int mode)
{
    switch (GOBJ_ACT(self)->enemy->boxBarSound) {
    case 0:
        if (mode == 1) {
            BoxBarSoundOn(self);
            GOBJ_ACT(self)->enemy->boxBarSound = 1;
        }
        break;
    case 1:
        if (mode == 0 || mode == 2) {
            BoxBarSoundOff(self);
            GOBJ_ACT(self)->enemy->boxBarSound = mode;
        } else {
            BoxBarSoundOn(self);
        }
        break;
    case 2:
        if (mode == 0) {
            GOBJ_ACT(self)->enemy->boxBarSound = 0;
        }
        if (mode == 3) {
            BoxBarSoundOn(self);
            GOBJ_ACT(self)->enemy->boxBarSound = 1;
        }
        break;
    }
}

typedef void (*BoxAfterFn)(volatile int);

/* the height is an int */
static inline int boxWallCheck(GObj *self, GObj *box, float dist, int h) /* derived name */
{
    ClipWork w;
    float t[4];
    Act *s = GOBJ_ACT(self);

    GetRootPosition(w.pt[0], box);
    GetRootPosition(w.pt[1], box);
    sceVu0ScaleVector(t, s->env.wallOrient, dist);
    sceVu0AddVector(w.pt[1], w.pt[1], t);
    w.radius = h;
    w.pt[0][1] += 10.0f;
    w.pt[1][1] += 10.0f;
    ClipWall(&w);
    if (w.wall.elem == 0) {
        return 0;
    }
    return 1;
}

static inline void addGirlLevelForBox(GObj *b) /* derived name */
{
    if (girlGObj != 0 && GOBJ_SUB(girlGObj)->parent.obj == b) {
        brainAddLevelGirl(1000.0f);
    }
}

static void actCommonBox_ntsc(GObj *volatile self)
{
    GObj *box;
    Act *s = GOBJ_ACT(self);
    GObj *sub;
    float hold[4];
    int dbg = 0; /* local debug switch, see the test after the hold point below */

    s->after = afterCommonBox;
    box = s->env.holdBoxObj;
    if (stage_no == 16) {
        sub = GOBJ_SUB(box)->parent.obj;
        if (sub != 0) {
            if (sub->kind == 17) {
                box = sub;
            }
        }
    }
    ((Act *)(char *)s)->box = box;
    actMotDirToWall(self);
    while (1) {
        int had = (int)s->pushDir != 0;
        int f2 = 0;
        int miss = 0;
        int flag = 0;
        unsigned char isTruck = IsThisBoxTruck(box);

        addGirlLevelForBox(box);
        GetBoxHoldPoint(hold, box, self);
        if (!isTruck) {
            if (boxWallCheck(self, box, 100.0f, 48)) {
                ACTSendMailCorrect(self, 183);
                miss = 1;
            }
            if (s->pushDir == 0xFFFFFFFF) {
                if (boxWallCheck(self, box, 150.0f, 48)) {
                    miss = 1;
                }
            }
        }
        if (!miss &&
            (isTruck == 0 ? GOBJ_SUB(self)->ctrl.trigger1 : GOBJ_SUB(self)->ctrl.frameFlag1)) {
            f2 = 1;
            if ((int)s->pushDir == 1 && boxWallCheck(self, box, -25.0f, 30)) {
                miss = 1;
            } else {
                float dir[4];
                unsigned char ok;
                if (s->pushDir == 0xFFFFFFFF) {
                    dir[0] = s->env.wallOrient[0];
                    dir[1] = s->env.wallOrient[1];
                    dir[2] = s->env.wallOrient[2];
                } else {
                    sceVu0ScaleVector(dir, s->env.wallOrient, -1.0f);
                }
                if (!isTruck) {
                    AlignBox(box, 100.0f);
                }
                ok = MoveBoxWithHoldPoint(box, hold, self, 22, dir);
                if (ok) {
                    flag = 1;
                } else {
                    miss = 1;
                }
            }
        }
        if (GetMotionFrameFlag2((void *)self)) {
            float pos[4];
            GetBoxGlobalHoldPoint(pos, box, hold);
            SetDirectRootPositionNoFittingWithNodePointXZ(
                (void *)self, 22, pos, GOBJ_SUB(self)->ctrl.frameFlag1 != 0 ? 1.0f : 0.3f);
            /* a local debug switch, off: mark the global hold point. The
               August TRFILE (3132-3136) and the PAL listing (3379-3383) have
               five code-less lines here, this block's length; the text is
               derived. */
            if (dbg) {
                debug_NMarker(pos, 255, 0, 0, 100.0f);
            }
        }
        if (!had) {
            _boxbar_set_sound(self, 0);
            if (!isTruck) {
                AlignBox(box, 100.0f);
            }
        } else if (f2) {
            _boxbar_set_sound(self, 1);
        }
        if (flag) {
            _boxbar_set_sound(self, 3);
        }
        if (miss) {
            _boxbar_set_sound(self, 2);
        }
        if (!isTruck && GetBoxMode(box) == 0) {
            s->flags20.ll |= (1ULL << 23);
            s->flags20.ll |= (1ULL << 24);
        }
        _ACTWait(1);
    }
}

static void actCommonBox_jun26(GObj *volatile self)
{
    GObj *box;
    Act *s = GOBJ_ACT(self);
    float hold[4];
    int dbg = 0; /* local debug switch, see the test after the hold point below */

    s->after = afterCommonBox;
    box = s->env.holdBoxObj;
    ((Act *)(char *)s)->box = box;
    actMotDirToWall(self);
    while (1) {
        int had = (int)s->pushDir != 0;
        int f2 = 0;
        int miss = 0;
        int flag = 0;
        unsigned char isTruck = IsThisBoxTruck(box);

        addGirlLevelForBox(box);
        GetBoxHoldPoint(hold, box, self);
        if (!isTruck) {
            if (boxWallCheck(self, box, 100.0f, 48)) {
                ACTSendMailCorrect(self, 177);
                miss = 1;
            }
            if (s->pushDir == 0xFFFFFFFF) {
                if (boxWallCheck(self, box, 150.0f, 48)) {
                    miss = 1;
                }
            }
        }
        if (!miss &&
            (isTruck == 0 ? GOBJ_SUB(self)->ctrl.trigger1 : GOBJ_SUB(self)->ctrl.frameFlag1)) {
            f2 = 1;
            if ((int)s->pushDir == 1 && boxWallCheck(self, box, -25.0f, 30)) {
                miss = 1;
            } else {
                float dir[4];
                unsigned char ok;
                if (s->pushDir == 0xFFFFFFFF) {
                    dir[0] = s->env.wallOrient[0];
                    dir[1] = s->env.wallOrient[1];
                    dir[2] = s->env.wallOrient[2];
                } else {
                    sceVu0ScaleVector(dir, s->env.wallOrient, -1.0f);
                }
                if (!isTruck) {
                    AlignBox(box, 100.0f);
                }
                ok = MoveBoxWithHoldPoint(box, hold, self, 22, dir);
                if (ok) {
                    flag = 1;
                } else {
                    miss = 1;
                }
            }
        }
        if (GetMotionFrameFlag2((void *)self)) {
            float pos[4];
            GetBoxGlobalHoldPoint(pos, box, hold);
            SetDirectRootPositionNoFittingWithNodePoint(
                (void *)self, 22, pos, GOBJ_SUB(self)->ctrl.frameFlag1 != 0 ? 1.0f : 0.3f);
            /* a local debug switch, off: mark the global hold point. The
               August TRFILE (3132-3136) and the PAL listing (3379-3383) have
               five code-less lines here, this block's length; the text is
               derived. */
            if (dbg) {
                debug_NMarker(pos, 255, 0, 0, 100.0f);
                debug_NMarker(test_CURRENTROOT(self), 0, 0, 255, 100.0f);
            }
        }
        if (!had) {
            _boxbar_set_sound(self, 0);
            if (!isTruck) {
                AlignBox(box, 100.0f);
            }
        } else if (f2) {
            _boxbar_set_sound(self, 1);
        }
        if (flag) {
            _boxbar_set_sound(self, 3);
        }
        if (miss) {
            _boxbar_set_sound(self, 2);
        }
        _ACTWait(1);
    }
}

static void actCommonBox_aug6(GObj *volatile self)
{
    GObj *box;
    Act *s = GOBJ_ACT(self);
    GObj *sub;
    float hold[4];
    int dbg = 0; /* local debug switch, see the test after the hold point below */

    s->after = afterCommonBox;
    box = s->env.holdBoxObj;
    if (stage_no == 16) {
        sub = GOBJ_SUB(box)->parent.obj;
        if (sub != 0) {
            if (sub->kind == 17) {
                box = sub;
            }
        }
    }
    ((Act *)(char *)s)->box = box;
    actMotDirToWall(self);
    while (1) {
        int had = (int)s->pushDir != 0;
        int f2 = 0;
        int miss = 0;
        int flag = 0;
        unsigned char isTruck = IsThisBoxTruck(box);

        addGirlLevelForBox(box);
        GetBoxHoldPoint(hold, box, self);
        if (!isTruck) {
            if (boxWallCheck(self, box, 100.0f, 48)) {
                ACTSendMailCorrect(self, 180);
                miss = 1;
            }
            if (s->pushDir == 0xFFFFFFFF) {
                if (boxWallCheck(self, box, 150.0f, 48)) {
                    miss = 1;
                }
            }
        }
        if (!miss &&
            (isTruck == 0 ? GOBJ_SUB(self)->ctrl.trigger1 : GOBJ_SUB(self)->ctrl.frameFlag1)) {
            f2 = 1;
            if ((int)s->pushDir == 1 && boxWallCheck(self, box, -25.0f, 30)) {
                miss = 1;
            } else {
                float dir[4];
                unsigned char ok;
                if (s->pushDir == 0xFFFFFFFF) {
                    dir[0] = s->env.wallOrient[0];
                    dir[1] = s->env.wallOrient[1];
                    dir[2] = s->env.wallOrient[2];
                } else {
                    sceVu0ScaleVector(dir, s->env.wallOrient, -1.0f);
                }
                if (!isTruck) {
                    AlignBox(box, 100.0f);
                }
                ok = MoveBoxWithHoldPoint(box, hold, self, 22, dir);
                if (ok) {
                    flag = 1;
                } else {
                    miss = 1;
                }
            }
        }
        if (GetMotionFrameFlag2((void *)self)) {
            float pos[4];
            GetBoxGlobalHoldPoint(pos, box, hold);
            SetDirectRootPositionNoFittingWithNodePoint(
                (void *)self, 22, pos, GOBJ_SUB(self)->ctrl.frameFlag1 != 0 ? 1.0f : 0.3f);
            /* a local debug switch, off: mark the global hold point. The
               August TRFILE (3132-3136) and the PAL listing (3379-3383) have
               five code-less lines here, this block's length; the text is
               derived. */
            if (dbg) {
                debug_NMarker(pos, 255, 0, 0, 100.0f);
            }
        }
        if (!had) {
            _boxbar_set_sound(self, 0);
            if (!isTruck) {
                AlignBox(box, 100.0f);
            }
        } else if (f2) {
            _boxbar_set_sound(self, 1);
        }
        if (flag) {
            _boxbar_set_sound(self, 3);
        }
        if (miss) {
            _boxbar_set_sound(self, 2);
        }
        if (!isTruck && GetBoxMode(box) == 0) {
            s->flags20.ll |= (1ULL << 16);
            s->flags20.ll |= (1ULL << 17);
        }
        _ACTWait(1);
    }
}

void actCommonBox(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonBox_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actCommonBox_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actCommonBox_aug6(self);
        return;
    }
    GObj *box;
    Act *s = GOBJ_ACT(self);
    GObj *sub;
    float hold[4];
    int dbg = 0; /* local debug switch, see the test after the hold point below */

    s->after = afterCommonBox;
    box = s->env.holdBoxObj;
    if (stage_no == 16) {
        sub = GOBJ_SUB(box)->parent.obj;
        if (sub != 0) {
            if (sub->kind == 17) {
                box = sub;
            }
        }
    }
    ((Act *)(char *)s)->box = box;
    actMotDirToWall(self);
    if (!ICO_JPNKORCNCHN) {
        sceVu0ScaleVector(GOBJ_WORK(self)->boxDir, s->env.wallOrient, -1.0f);
    }
    while (1) {
        int had = (int)s->pushDir != 0;
        int f2 = 0;
        int miss = 0;
        int flag = 0;
        unsigned char isTruck = IsThisBoxTruck(box);

        addGirlLevelForBox(box);
        GetBoxHoldPoint(hold, box, self);
        if (!isTruck) {
            if (boxWallCheck(self, box, 100.0f, 48)) {
                ACTSendMailCorrect(self, 0xC7);
                miss = 1;
            }
            if (s->pushDir == 0xFFFFFFFF) {
                if (boxWallCheck(self, box, 150.0f, 48)) {
                    miss = 1;
                }
            }
        }
        if (!miss &&
            (isTruck == 0 ? GOBJ_SUB(self)->ctrl.trigger1 : GOBJ_SUB(self)->ctrl.frameFlag1)) {
            f2 = 1;
            if ((int)s->pushDir == 1 && boxWallCheck(self, box, -25.0f, 30)) {
                miss = 1;
            } else {
                float dir[4];
                unsigned char ok;
                if (s->pushDir == 0xFFFFFFFF) {
                    dir[0] = s->env.wallOrient[0];
                    dir[1] = s->env.wallOrient[1];
                    dir[2] = s->env.wallOrient[2];
                } else {
                    sceVu0ScaleVector(dir, s->env.wallOrient, -1.0f);
                }
                if (!isTruck) {
                    debug_StdPrintfDummy("A\n");
                    AlignBox(box, 100.0f);
                }
                ok = MoveBoxWithHoldPoint(box, hold, self, 22, dir);
                if (ok) {
                    flag = 1;
                } else {
                    miss = 1;
                }
            }
        }
        if (GetMotionFrameFlag2((void *)self)) {
            float pos[4];
            GetBoxGlobalHoldPoint(pos, box, hold);
            SetDirectRootPositionNoFittingWithNodePointXZ(
                (void *)self, 22, pos, GOBJ_SUB(self)->ctrl.frameFlag1 != 0 ? 1.0f : 0.3f);
            if (ICO_JPNKORCNCHN) {
                /* a local debug switch, off: mark the global hold point. The
                   ROM's stack slot order needs the block here, and the August
                   TRFILE (3132-3136) and PAL's listing (3379-3383) have five
                   code-less lines in its place; the text is derived. */
                if (dbg) {
                    debug_NMarker(pos, 255, 0, 0, 100.0f);
                }
            }
        }
        if (!had) {
            _boxbar_set_sound(self, 0);
            if (!isTruck) {
                debug_StdPrintfDummy("B\n");
            }
        } else if (f2) {
            _boxbar_set_sound(self, 1);
        }
        if (flag) {
            _boxbar_set_sound(self, 3);
        }
        if (miss) {
            _boxbar_set_sound(self, 2);
        }
        if (!isTruck && GetBoxMode(box) == 0) {
            s->flags20.ll |= (1ULL << 40);
            s->flags20.ll |= (1ULL << 41);
        }
        _ACTWait(1);
    }
}

inline void afterCommonBar(GObj *volatile self)
{
    debug_StdPrintfDummy("reset\n");
    GOBJ_SUB(self)->root.filter = InitialColInfo;
    _boxbar_set_sound(self, 0);
}

typedef struct { /* field names derived */
    char pad0[448];
    int filterObj;
    int filterNode;
    int filterElem;
} BarHold; /* derived name */

void actCommonBar(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    GObj *bar;
    float pos[4];
    float ori[4];
    float hold[4];
    float hold2[4];

    bar = s->env.barObj;
    if (!ICO_JUN26) {
        actMotDirToWall(self);
    }
    pos[0] = *(float *)((char *)test_CURRENTROOT((void *)self) + 0);
    pos[1] = *(float *)((char *)test_CURRENTROOT((void *)self) + 4);
    pos[2] = *(float *)((char *)test_CURRENTROOT((void *)self) + 8);
    ori[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
    ori[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
    ori[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
    GetRotObjectHoldPoint(hold, hold2,
                          PAL_JUN26(&GOBJ_WORK(self)->intrReq.a.wall, &GOBJ_SUB(self)->root.wall),
                          (void *)self);
    s->barObj = (ICO_WORD_PTR(GObj *))bar;
    s->after = (void *)afterCommonBar;
    debug_StdPrintfDummy("set %p\n", bar);
    GOBJ_SUB(self)->root.filter.o.obj = bar;
    GOBJ_SUB(self)->root.filter.o.node = -1;
    GOBJ_SUB(self)->root.filter.elem = 0;
    while (1) {
        int had = (int)s->pushDir != 0;
        int lit = 0;
        int miss = 0;
        int flag = 0;
        if (GetMotionFrameFlag1((void *)self)) {
            float dir[4];
            float up[4];
            int node = GetSkeltonFocusNode((void *)self, 32);
            unsigned char ok;
            lit = 1;
            CopyVector(dir, (char *)GOBJ_SUB(self)->nodeMtx + node * 64 + 0x30);
            if (s->pushDir == 0xFFFFFFFF) {
                sceVu0ScaleVector(up, test_CURRENTORIENT(self), -1.0f);
            } else {
                up[0] = *(float *)((char *)test_CURRENTORIENT(self) + 0);
                up[1] = *(float *)((char *)test_CURRENTORIENT(self) + 4);
                up[2] = *(float *)((char *)test_CURRENTORIENT(self) + 8);
            }
            ok = MoveRotObjectWithHoldPoint(bar, hold, (void *)self, dir, up);
            if (ok) {
                flag = 1;
            } else {
                miss = 1;
            }
        }
        if (GetMotionFrameFlag2((void *)self)) {
            GetRotObjectGlobalHoldGeometry(pos, ori, bar, hold, hold2);
            SetDirectRootPositionNoFittingWithNodePoint((void *)self, 0x20, pos, lit ? 1.0f : 0.3f);
            SetMotionDirection(self, ori);
        }
        if (!had) {
            _boxbar_set_sound(self, 0);
        } else if (lit && !miss) {
            _boxbar_set_sound(self, 1);
        }
        if (flag) {
            _boxbar_set_sound(self, 3);
        }
        if (miss) {
            _boxbar_set_sound(self, 2);
        }
        _ACTWait(1);
    }
}

void funcCommonJumpDircorrect(GObj *self)
{
    SetMotionDirection(self, GOBJ_WORK(self)->padWish);
}

void funcCommonFallDircorrect(GObj *self)
{
    SetMotionDirection(self, GOBJ_WORK(self)->fallDir);
}

static void correctJumpOrientByChain(GObj *self)
{
    float out[4];
    float mtx[16];
    float pos[4];
    float p[4];
    float q[4];
    float dir[4];
    GObj *o;
    float t;
    float best = 3.40282347e+38f; /* FLT_MAX */
    float ang = 0.0f;

    pos[0] = test_CURRENTROOT((void *)self)[0];
    pos[1] = test_CURRENTROOT((void *)self)[1];
    pos[2] = test_CURRENTROOT((void *)self)[2];
    GetMatrixDirectionToZ(mtx, test_CURRENTORIENT(self));

    for (o = isysGObjSearchFromObjKindID_begin(21); o != 0;
         o = isysGObjSearchFromObjKindID_next(o)) {
        if (!ICO_JUN26) {
            if (o->active == 0) {
                continue;
            }
        }
        GetRootPosition(p, o);
        sceVu0SubVector(q, p, pos);
        q[3] = 0.0f;
        sceVu0ApplyMatrix(q, mtx, q);
        if (q[2] < 0.0f || 1000.0f < q[2]) {
            continue;
        }
        if (GetChainHangRange(o) < (q[0] < 0.0f ? -q[0] : q[0])) {
            continue;
        }
        if (pos[1] < p[1]) {
            continue;
        }
        if (p[1] + GetChainLength(o) + 200.0f < pos[1]) {
            continue;
        }
        ang = q[0];
        best = q[2];
        if (ang < 0.0f)
            ang = -ang;
        out[0] = p[0];
        out[1] = p[1];
        out[2] = p[2];
    }
    if (best == 3.40282347e+38f) {
        return;
    }
    _OrientXZGV(dir, out, test_CURRENTROOT((void *)self));
    t = ang * 20.0f / 300.0f;
    if (t < 0.0f) {
        t = 0.0f;
    } else if (20.0f < t) {
        t = 20.0f;
    }
    SetMotionDirectionSmooze(self, dir, t);
}

typedef struct { /* field names derived */
    char pad0[398];
    unsigned short f18E;
} MotRecJ; /* derived name */

static void actCommonJump_jun26(GObj *volatile self)
{
    float dir[4];
    Act *s = GOBJ_ACT(self);
    int chk = 0;
    int n;

    if (s->intrKind == 236) {
        if (self == girlGObj && boyGObj != 0) {
            _OrientXZGV(dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
    }
    n = ((int *)GOBJ_WORK(self)->modeHist)[0];
    if (n < 4) {
        if (0 < n) {
            switch ((unsigned int)s->intrKind) {
            case 172:
            case 173:
                chk = 1;
                break;
            case 171:
                if (0.1f < s->stick.mag) {
                    chk = 1;
                }
                break;
            }
            if (chk != 0) {
                correctJumpOrientByChain(self);
            }
        }
    }
    while (1) {
        ACTSendMailCorrect(self, 171);
        _ACTWait(1);
    }
}

static void actCommonJump_aug6(GObj *volatile self)
{
    float dir[4];
    Act *s = GOBJ_ACT(self);
    int chk = 0;
    int n;

    if (s->intrKind == 242) {
        if (self == girlGObj && boyGObj != 0) {
            _OrientXZGV(dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
    }
    n = ((int *)GOBJ_WORK(self)->modeHist)[0];
    if (n < 4) {
        if (0 < n) {
            switch ((unsigned int)s->intrKind) {
            case 175:
            case 176:
                chk = 1;
                break;
            case 174:
                if (0.1f < s->stick.mag) {
                    chk = 1;
                }
                break;
            }
            if (chk != 0) {
                correctJumpOrientByChain(self);
            }
        }
    }
    while (1) {
        ACTSendMailCorrect(self, 174);
        _ACTWait(1);
    }
}

static void actCommonJump_ntsc(GObj *volatile self)
{
    float dir[4];
    Act *s = GOBJ_ACT(self);
    int chk = 0;
    int n;

    ACT_AFTER_PROC(s) = actAfterJump;
    if (s->intrKind == 245) {
        if (self == girlGObj && boyGObj != 0) {
            _OrientXZGV(dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
    }
    n = ((int *)GOBJ_WORK(self)->modeHist)[0];
    if (n < 4) {
        if (0 < n) {
            switch ((unsigned int)s->intrKind) {
            case 178:
            case 179:
                chk = 1;
                break;
            case 176:
                if (0.1f < s->stick.mag) {
                    chk = 1;
                }
                break;
            }
            if (chk != 0) {
                correctJumpOrientByChain(self);
            }
        }
    }
    while (1) {
        ACTSendMailCorrect(self, 176);
        _ACTWait(1);
    }
}

void actCommonJump(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonJump_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actCommonJump_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actCommonJump_aug6(self);
        return;
    }
    float dir[4];
    Act *s = GOBJ_ACT(self);
    int chk = 0;
    int hit = 0;
    int n;

    s->flags18.ll &= ~(1ULL << 55);
    ACT_AFTER_PROC(s) = actAfterJump;
    if (s->intrKind == 82) {
        GOBJ_WORK(self)->jumpTimer = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 10;
    }
    if (s->intrKind == 261) {
        s->flags18.ll |= (1ULL << 55);
        if (self == girlGObj && boyGObj != 0) {
            _OrientXZGV(dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
    }
    s->flags18.ll &= ~(1ULL << 56);
    if (s->intrKind == 197) {
        SetMotionDirection(self, GOBJ_WORK(self)->boyOrient);
        s->flags18.ll |= (1ULL << 56);
    }
    n = ((int *)GOBJ_WORK(self)->modeHist)[0];
    if (n < 4) {
        if (0 < n) {
            switch ((unsigned int)s->intrKind) {
            case 0xBF:
            case 0xC0:
                chk = 1;
                break;
            case 0xBD:
                if (0.1f < s->stick.mag) {
                    chk = 1;
                }
                break;
            }
            if (chk != 0) {
                correctJumpOrientByChain(self);
            }
        }
    }
    while (1) {
        if (((MotRecJ *)&motionKind[GOBJ_SUB(self)->ctrl.motion])->f18E & 1) {
            hit = 1;
        }
        if (hit != 0 && motionKind[GOBJ_SUB(self)->ctrl.motion].playMode == 1) {
            GOBJ_SUB(self)->root.move[0] = GOBJ_SUB(self)->root.move[2] = 0.0f;
        }
        ACTSendMailCorrect(self, 0xBD);
        _ACTWait(1);
    }
}

/* The 0x15C slot is the engine's sub-object handle, read here as the SubHandle
 * union the way geometryManager.c's SUBOF reads it; the other readers use
 * GOBJ_SUB's int view. */
#define FALL_SUB(o) GOBJ_SUB(o)

/* A static inline that actCommonFall and flyCoreLoop call: whether the
 * actor has been stuck on a step for `need` hits.  flyCoreLoop passes a
 * motion that is not 418 and needs three hits where actCommonFall needs
 * two. */
static inline int IsFallStuckOnStep(GObj *self, int state, int mot, int need,
                                    int time) /* derived name */
{
    Act *s = GOBJ_ACT(self);
    int *q;
    int i, n, d;

    for (i = 0, n = 1, q = (int *)((ActWork *)s->work)->frameHist; i < 10; i++, q++) {
        if (q[-10] == state && (mot == PAL_NTSC_AUG6JUN26(418, 388, 384) || mot == q[10])) {
            if (n >= need) {
                d = s->frame - *q;

                if (d < time * ((60 - systemStatus[0] * 10) / systemStatus[1]) / 60) {
                    return 1;
                }
                break;
            }
            n++;
        }
    }
    /* the not-found path returns the count variable, cleared */
    n = 0;
    return n;
}

static void actCommonFall_ntsc(GObj *volatile self)
{
    float pa[4];
    float pb[4];
    float hit[4];
    float lo[4];
    float hi[4];
    Act *s = GOBJ_ACT(self);
    int noVel;
    int wasHigh;
    unsigned int mot;
    int keep;
    int n;

    wasHigh = 0;
    noVel = 0;
    ACT_AFTER_PROC((char *)s) = actAfterFall;
    if (stageData[stage_no].flag3) {
        keep = FALL_SUB(self)->ctrl.floorAttr & 0xF;
        debug_StdPrintfDummy("0x%8x -> 0x%8x\n", FALL_SUB(self)->ctrl.floorAttr, keep);
        FALL_SUB(self)->ctrl.floorAttr = 0;
        FALL_SUB(self)->ctrl.floorAttr = keep;
    } else {
        FALL_SUB(self)->ctrl.floorAttr = 0;
    }
    mot = (unsigned int)s->intrKind;
    switch (mot) {
    case 154:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        break;
    case 24:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        wasHigh = 1;
        noVel = 1;
        break;
    case 49:
        sceVu0ScaleVector(&FALL_SUB(self)->root.move[0], test_CURRENTORIENT(self), -5.0f);
        FALL_SUB(self)->root.move[1] = 3.0f;
        wasHigh = 1;
        ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 48);
        GOBJ_WORK(self)->fallDamageHeight = 200.0f;
        break;
    case 48:
        GetSkeltonPosition(pa, s->intrArg, 44);
        GetSkeltonPosition(pb, self, 44);
        lo[0] = pb[0];
        lo[1] = pb[1];
        lo[2] = pb[2];
        if (ACTCheckCollis_WAY(40.0f, pa, pb, 0, hit)) {
            lo[0] = pa[0];
            lo[1] = pa[1];
            lo[2] = pa[2];
            SetRootPosition(self, pa);
        }
        hi[0] = lo[0];
        hi[1] = lo[1];
        hi[2] = lo[2];
        lo[1] = lo[1] - 100.0f;
        hi[1] = hi[1] + 100.0f;
        if (ACTCheckCollis_WELL(lo, hi, 0, hit, 0.0f)) {
            hit[1] = hit[1] - 105.0f;
            SetRootPosition(self, hit);
        }
        break;
    case 297:
        wasHigh = 1;
        ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 48);
        if (((int *)GOBJ_WORK(self)->modeHist)[0] == 38) {
            GOBJ_WORK(self)->fallDamageHeight = 500.0f;
        } else {
            GOBJ_WORK(self)->fallDamageHeight = 3.40282347e+38f; /* FLT_MAX */
        }
        break;
    default:
        n = ((int *)GOBJ_WORK(self)->modeHist)[0];
        if (19 <= n) {
            if (22 <= n) {
                if (n < 29) {
                    if (27 <= n) {
                        FALL_SUB(self)->root.move[0] = 0;
                        FALL_SUB(self)->root.move[1] = 0;
                        FALL_SUB(self)->root.move[2] = 0;
                        noVel = 1;
                    }
                }
            } else {
                wasHigh = 1;
            }
        }
        if ((unsigned char)IsFallStuckOnStep(self, 5, 388, 2, 60)) {
            ((Act *)(char *)s)->flags20.ll |= (1ULL << 25);
        }
        break;
    }
    while (1) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 6) {
            if (wasHigh) {
                ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 47);
            }
            if (noVel) {
                FALL_SUB(self)->root.move[0] = FALL_SUB(self)->root.move[2] = 0.0f;
            }
        }
        ACTSendMailCorrect(self, 295);
        _ACTWait(1);
    }
}

static void actCommonFall_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int noVel;
    int wasHigh;
    unsigned int mot;
    int n;

    wasHigh = 0;
    noVel = 0;
    FALL_SUB(self)->ctrl.floorAttr = 0;
    mot = (unsigned int)s->intrKind;
    switch (mot) {
    case 150:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        break;
    case 24:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        wasHigh = 1;
        noVel = 1;
        break;
    case 47:
        sceVu0ScaleVector(&FALL_SUB(self)->root.move[0], test_CURRENTORIENT(self), -5.0f);
        FALL_SUB(self)->root.move[1] = 3.0f;
        wasHigh = 1;
        break;
    default:
        n = ((int *)GOBJ_WORK(self)->modeHist)[0];
        if (n < 29) {
            if (27 <= n) {
                FALL_SUB(self)->root.move[0] = 0;
                FALL_SUB(self)->root.move[1] = 0;
                FALL_SUB(self)->root.move[2] = 0;
                noVel = 1;
            }
        }
        break;
    }
    while (1) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 6) {
            if (wasHigh) {
                ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 46);
            }
            if (noVel) {
                FALL_SUB(self)->root.move[0] = FALL_SUB(self)->root.move[2] = 0.0f;
            }
        }
        ACTSendMailCorrect(self, 283);
        _ACTWait(1);
    }
}

static void actCommonFall_aug6(GObj *volatile self)
{
    float pa[4];
    float pb[4];
    float hit[4];
    float lo[4];
    float hi[4];
    Act *s = GOBJ_ACT(self);
    int noVel;
    int wasHigh;
    unsigned int mot;
    int keep;
    int n;

    wasHigh = 0;
    noVel = 0;
    ACT_AFTER_PROC((char *)s) = actAfterFall;
    if (stageData[stage_no].flag3) {
        keep = FALL_SUB(self)->ctrl.floorAttr & 0xF;
        debug_StdPrintfDummy("0x%8x -> 0x%8x\n", FALL_SUB(self)->ctrl.floorAttr, keep);
        FALL_SUB(self)->ctrl.floorAttr = 0;
        FALL_SUB(self)->ctrl.floorAttr = keep;
    } else {
        FALL_SUB(self)->ctrl.floorAttr = 0;
    }
    mot = (unsigned int)s->intrKind;
    switch (mot) {
    case 152:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        break;
    case 24:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        wasHigh = 1;
        noVel = 1;
        break;
    case 48:
        sceVu0ScaleVector(&FALL_SUB(self)->root.move[0], test_CURRENTORIENT(self), -5.0f);
        FALL_SUB(self)->root.move[1] = 3.0f;
        wasHigh = 1;
        break;
    case 47:
        GetSkeltonPosition(pa, s->intrArg, 44);
        GetSkeltonPosition(pb, self, 44);
        lo[0] = pb[0];
        lo[1] = pb[1];
        lo[2] = pb[2];
        if (ACTCheckCollis_WAY(40.0f, pa, pb, 0, hit)) {
            lo[0] = pa[0];
            lo[1] = pa[1];
            lo[2] = pa[2];
            SetRootPosition(self, pa);
        }
        hi[0] = lo[0];
        hi[1] = lo[1];
        hi[2] = lo[2];
        lo[1] = lo[1] - 100.0f;
        hi[1] = hi[1] + 100.0f;
        if (ACTCheckCollis_WELL(lo, hi, 0, hit, 0.0f)) {
            hit[1] = hit[1] - 105.0f;
            SetRootPosition(self, hit);
        }
        break;
    default:
        n = ((int *)GOBJ_WORK(self)->modeHist)[0];
        if (19 <= n) {
            if (22 <= n) {
                if (n < 29) {
                    if (27 <= n) {
                        FALL_SUB(self)->root.move[0] = 0;
                        FALL_SUB(self)->root.move[1] = 0;
                        FALL_SUB(self)->root.move[2] = 0;
                        noVel = 1;
                    }
                }
            } else {
                wasHigh = 1;
            }
        }
        if ((unsigned char)IsFallStuckOnStep(self, 5, 384, 2, 60)) {
            ((Act *)(char *)s)->flags20.ll |= (1ULL << 18);
        }
        break;
    }
    while (1) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 6) {
            if (wasHigh) {
                ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 47);
            }
            if (noVel) {
                FALL_SUB(self)->root.move[0] = FALL_SUB(self)->root.move[2] = 0.0f;
            }
        }
        ACTSendMailCorrect(self, 292);
        _ACTWait(1);
    }
}

void actCommonFall(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonFall_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actCommonFall_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actCommonFall_aug6(self);
        return;
    }
    float pa[4];
    float pb[4];
    float hit[4];
    float lo[4];
    float hi[4];
    Act *s = GOBJ_ACT(self);
    int noVel;
    int wasHigh;
    int slowed;
    unsigned int mot;
    float d;
    char *p;
    int keep;
    int n;

    wasHigh = 0;
    noVel = 0;
    slowed = 0;
    ACT_AFTER_PROC((char *)s) = actAfterFall;
    if (stageData[stage_no].flag3) {
        keep = FALL_SUB(self)->ctrl.floorAttr & 0xF;
        debug_StdPrintfDummy("0x%8x -> 0x%8x\n", FALL_SUB(self)->ctrl.floorAttr, keep);
        FALL_SUB(self)->ctrl.floorAttr = 0;
        FALL_SUB(self)->ctrl.floorAttr = keep;
    } else {
        FALL_SUB(self)->ctrl.floorAttr = 0;
    }
    mot = (unsigned int)s->intrKind;
    switch (mot) {
    case 226:
        if (((int *)GOBJ_WORK(self)->modeHist)[0] == 34 ||
            ((int *)GOBJ_WORK(self)->modeHist)[0] == 28 ||
            ((int *)GOBJ_WORK(self)->modeHist)[0] == 30) {
            FALL_SUB(self)->root.move[0] = 0;
            noVel = 1;
            FALL_SUB(self)->root.move[1] = 0;
            FALL_SUB(self)->root.move[2] = 0;
        }
        break;
    case 329:
        SetMotionDirection(self, GOBJ_WORK(self)->handrailOrient);
        break;
    case 166:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        break;
    case 24:
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        wasHigh = 1;
        noVel = 1;
        break;
    case 49:
        sceVu0ScaleVector(&FALL_SUB(self)->root.move[0], test_CURRENTORIENT(self), -5.0f);
        FALL_SUB(self)->root.move[1] = 3.0f;
        wasHigh = 1;
        ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 53);
        GOBJ_WORK(self)->fallDamageHeight = 200.0f;
        break;
    case 48:
        GetSkeltonPosition(pa, s->intrArg, 44);
        GetSkeltonPosition(pb, self, 44);
        lo[0] = pb[0];
        lo[1] = pb[1];
        lo[2] = pb[2];
        if (ACTCheckCollis_WAY(40.0f, pa, pb, 0, hit)) {
            lo[0] = pa[0];
            lo[1] = pa[1];
            lo[2] = pa[2];
            ACTSetPositionNoFitting(self, pa);
        }
        hi[0] = lo[0];
        hi[1] = lo[1];
        hi[2] = lo[2];
        lo[1] = lo[1] - 100.0f;
        hi[1] = hi[1] + 100.0f;
        if (ACTCheckCollis_WELL(lo, hi, 0, hit, 0.0f)) {
            hit[1] = hit[1] - 105.0f;
            ACTSetPositionNoFitting(self, hit);
        }
        break;
    case 316:
        d = GetDifferenceFromLowerField(self, 44);
        wasHigh = 1;
        ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 53);
        FALL_SUB(self)->root.move[0] = 0;
        FALL_SUB(self)->root.move[1] = 0;
        FALL_SUB(self)->root.move[2] = 0;
        if (d < 800.0f) {
            GOBJ_WORK(self)->fallDamageHeight = 900.0f;
        } else {
            if (((int *)GOBJ_WORK(self)->modeHist)[0] != 38) {
                p = (char *)GOBJ_ACT(self)->intrData;
                if (p != 0 && 100.0f < *(float *)p && *(float *)p < 500.0f) {
                    GOBJ_WORK(self)->fallDamageHeight = *(float *)p;
                    break;
                }
            }
            GOBJ_WORK(self)->fallDamageHeight = 500.0f;
        }
        break;
    default:
        if (mot == 7 && ((int *)GOBJ_WORK(self)->prevHist)[0] == 259) {
            FALL_SUB(self)->root.move[0] = 0;
            FALL_SUB(self)->root.move[1] = 0;
            FALL_SUB(self)->root.move[2] = 0;
            noVel = 1;
        }
        n = ((int *)GOBJ_WORK(self)->modeHist)[0];
        if (19 <= n) {
            if (22 <= n) {
                if (n < 29) {
                    if (27 <= n) {
                        FALL_SUB(self)->root.move[0] = 0;
                        FALL_SUB(self)->root.move[1] = 0;
                        FALL_SUB(self)->root.move[2] = 0;
                        noVel = 1;
                    }
                }
            } else {
                wasHigh = 1;
            }
        }
        if (self == girlGObj && mot == 7 && ((int *)GOBJ_WORK(self)->modeHist)[0] == 21) {
            slowed = 1;
            FALL_SUB(self)->root.move[1] = 0;
        }
        if ((unsigned char)IsFallStuckOnStep(self, 5, 418, 2, 60)) {
            ((Act *)(char *)s)->flags20.ll |= (1ULL << 42);
        }
        break;
    }
    while (1) {
        if (s->modeFrame < ((60 - systemStatus[0] * 10) / systemStatus[1]) / 6) {
            if (wasHigh) {
                ((ActStatus *)&s->flags18.ll)->ll |= (1ULL << 52);
            }
            if (noVel) {
                FALL_SUB(self)->root.move[0] = FALL_SUB(self)->root.move[2] = 0.0f;
            }
            if (slowed) {
                FALL_SUB(self)->root.move[0] =
                    ico_d2f(ico_dmul(ico_f2d(FALL_SUB(self)->root.move[0]), ICO_D(0.8)));
                FALL_SUB(self)->root.move[2] =
                    ico_d2f(ico_dmul(ico_f2d(FALL_SUB(self)->root.move[2]), ICO_D(0.8)));
            }
        }
        ACTSendMailCorrect(self, 314);
        _ACTWait(1);
    }
}

/* the marker colours (R, G, B, A) debugDispFlyLine draws with, after
   cageUpDown in .data: two objects (the demo forms each address on its own) */
static int flySphereCol[4] = {128, 128, 255, 128}; /* derived name */

static int flyLineCol[4] = {0, 128, 255, 128}; /* derived name */

/* a debug marker: a wire sphere at `to` and a line to it from `from`; no
   caller in this build */
void debugDispFlyLine(float *from, float *to) /* derived name */
{
    gif_StartPacketPri(11);
    _UnitMatrix(MatrixDrive_GetMatrix());
    MatrixDrive_TransMatrixV(to);
    gif_SetAlpha(1, 5, 128);
    gif_SetZTest(1);
    prim_DispWireSphere(100.0f, flySphereCol, 4, 4);
    gif_EndPacket();
    gif_StartPacketPri(11);
    gif_SetAlpha(1, 5, 128);
    gif_SetZTest(1);
    _UnitMatrix(MatrixDrive_GetMatrix());
    DrawLineG(from, flyLineCol, to, flyLineCol, 0);
    gif_EndPacket();
}

/* the sub-object's fly-limit flag at 0x654 */
typedef struct { /* field names derived */
    char pad0[1620];
    int limit;
} FlyLimitSub; /* derived name */

/* raises the flag that ResetFlyLimit clears */
static inline void SetFlyLimit(GObj *self) /* derived name */
{
    GOBJ_SUB(self)->ctrl.noFieldClip = 1; /* FlyLimitSub's 0x654 */
}

/* used by flyCoreLoop and actAfterFly */
static inline void ResetFlyLimit(GObj *self) /* derived name */
{
    GOBJ_SUB(self)->ctrl.noFieldClip = 0; /* FlyLimitSub's 0x654 */
}

/* clamp to -1..1 */
static inline float clampUnit(float x) /* derived name */
{
    if (1.0f < x) {
        x = 1.0f;
    }
    if (x < -1.0f) {
        x = -1.0f;
    }
    return x;
}

/* the vertical pull toward the target height */
static inline float calcVertAccel(float *a, float *b) /* derived name */
{
    return clampUnit((a[1] - b[1]) * 0.005f);
}

/* the vertical pull with a term for the horizontal distance */
static inline float calcFlyAccel(float *a, float *b) /* derived name */
{
    float d[4];
    float h;

    _SubVector(d, a, b);
    h = d[1];
    d[1] = 0.0f;
    h += -VectorLength(d) *
         (stage_no == PAL_JPNKORNTSCAUG6JUN26CNCHN(86, 84) || stage_no == 3 || stage_no == 46
              ? 2.5f
              : 0.5f);
    return clampUnit(h * 0.005f);
}

/* the flight-limit marker colour (R, G, B, A), the first of the four colour
   records at the head of commonact's .data colour run */
static int flyLimitCol[4] = {128, 192, 255, 128}; /* derived name */

typedef union { /* field names derived */
    float f[4];
    long long ll[2];
} FlyPt; /* derived name */

void debugDispFlyLimit(float *pos, float y0, float y1)
{
    MatrixDrive_PushMatrix();
    {
        FlyPt a = {{pos[0], y0, pos[2], 1.0f}};
        FlyPt b = {{pos[0], y1, pos[2], 1.0f}};

        _UnitMatrix(MatrixDrive_GetMatrix());
        gif_StartPacketPri(11);
        DrawLineG(&b, flyLimitCol, &a, flyLimitCol, 0);
        MatrixDrive_PushMatrix();
        MatrixDrive_TransMatrixV(&a);
        prim_DispWireSphere(10.0f, flyLimitCol, 4, 4);
        MatrixDrive_PopMatrix();
        MatrixDrive_PushMatrix();
        MatrixDrive_TransMatrixV(&b);
        prim_DispWireSphere(10.0f, flyLimitCol, 4, 4);
        MatrixDrive_PopMatrix();
        gif_EndPacket();
    }
    MatrixDrive_PopMatrix();
}

static void debugDispSphere(void *pos, void *col, float r)
{
    MatrixDrive_PushMatrix();
    _UnitMatrix(MatrixDrive_GetMatrix());
    gif_StartPacketPri(0xB);
    MatrixDrive_TransMatrixV(pos);
    prim_DispWireSphere(r, col, 4, 4);
    gif_EndPacket();
    MatrixDrive_PopMatrix();
}

/* the fly has run for more than 180 seconds */
static inline unsigned char IsFlyTimeOver(GObj *self) /* derived name */
{
    if ((60 - systemStatus[0] * 10) / systemStatus[1] * 180 < GOBJ_WORK(self)->carryGirlFrames) {
        return 1;
    }
    return 0;
}

static int getLandOffset(float *out, float *pos, short ang, float h)
{
    ClipWork w;

    memset(&w, 0, ICO_MAX_SIZE(ClipWork, 0xC0));
    _UnitMatrix(MatrixDrive_GetMatrix());
    MatrixDrive_TransMatrixV((char *)pos);
    MatrixDrive_RotMatrixY(ang);
    MatrixDrive_TransMatrix(0.0f, 0.0f, h);
    CopyVector(w.pt[1], (char *)MatrixDrive_GetMatrix() + 0x30);
    CopyVector(w.pt[0], pos);
    w.pt[0][3] = w.pt[1][3] = 1.0f;
    w.pt[0][1] -= 50.0f;
    w.pt[1][1] -= 50.0f;
    ClipWall(&w);
    if (w.wall.elem) {
        return 0;
    }
    CopyVector(w.pt[0], w.pt[1]);
    w.pt[1][1] += 100.0f;
    ClipFloor(&w);
    if (w.floor.elem) {
        _SubVectorXYZ(out, w.pt[2], pos);
        return 1;
    }
    return 0;
}

static inline void RequestFlyClip(ClipColReq *req, void (*func)(ClipWork *), float mat[4][4],
                                  float root[4]) /* derived name */
{
    req->func = func;
    req->clip.radius = 50.0f;
    CopyVector(req->clip.pt[0], mat[3]);
    CopyVector(req->clip.pt[1], root);
    req->obj = 0;
    RequestClipCollision(req);
}

static inline void FlyStep(GObj *self, Act *act, int checkStuck, float lenSq, float root[4],
                           float mat[4][4], float dir[4], float vC0[4], int *needInit, float *acc,
                           int *mode, float *fc) /* derived name */
{
    if (*needInit) {
        RequestFlyClip((ClipColReq *)act->flyClip,
                       (checkStuck && !ICO_NTSCAUG6JUN26) ? ClipCollisionWithField : ClipCollision,
                       mat, root);
        *needInit = 0;
    } else if (((ClipColReq *)act->flyClip)->done) {
        if (((ClipColReq *)act->flyClip)->clip.wall.elem ||
            ((ClipColReq *)act->flyClip)->clip.floor.elem) {
            if (10000.0f < VectorLengthSquare(dir)) {
                *acc = -1.0f;
            } else if (0.0f < vC0[1]) {
                *acc = 1.0f;
            } else {
                *acc = -1.0f;
            }
        } else {
            *acc = calcFlyAccel(root, mat[3]);
        }
        RequestFlyClip((ClipColReq *)act->flyClip,
                       (checkStuck && !ICO_NTSCAUG6JUN26) ? ClipCollisionWithField : ClipCollision,
                       mat, root);
    }
    {
        FlyLimitInfo info;

        if (GetFlyLimitHeight(&info, mat[3])) {
            if (debug_fly_limit_test) {
                int save = debug_font_flag;

                debugDispFlyLimit(mat[3], info.limitY, info.floorY);
                debug_font_flag = 1;
                debug_Printf(10, 160, 0xFFFFFF00, "[%s] %4d %4d %4d", "limit", (int)info.floorY,
                             (int)info.limitY, (int)info.limitOfs);
                debug_font_flag = save;
            }
            if (lenSq < 90000.0f && (info.floorY < root[1] || root[1] < info.limitY)) {
                ClipWork w = {{{0.0f}}, {{0.0f}}, 50.0f};

                CopyVector(w.pt[0], mat[3]);
                w.pt[0][1] += 100.0f;
                _ApplyMatrix(w.pt[1], mat, ZUnitVector);
                w.pt[1][1] = 0.0f;
                _NormalizeVector(w.pt[1], w.pt[1]);
                _ScaleVectorXYZ(w.pt[1], w.pt[1], 200.0f);
                _AddVectorXYZ(w.pt[1], w.pt[0], w.pt[1]);
                ClipWall(&w);
                if (w.wall.elem) {
                    MatrixDrive_PushMatrix();
                    CopyMatrix(MatrixDrive_GetMatrix(), mat);
                    if (!ICO_NTSCAUG6JUN26 && (stage_no == 19 || stage_no == 28)) {
                        MatrixDrive_RotMatrixY(-24576);
                    } else {
                        MatrixDrive_RotMatrixY(4096);
                    }
                    _ApplyMatrix(dir, MatrixDrive_GetMatrix(), ZUnitVector);
                    dir[1] = 0.0f;
                    _NormalizeVector(dir, dir);
                    MatrixDrive_PopMatrix();
                    SetMotionDirection(self, dir);
                    *acc = -1.0f;
                } else if (info.floorY < root[1]) {
                    *acc = 1.0f;
                    *mode = 1;
                    *fc = info.floorY;
                } else {
                    *acc = -1.0f;
                    *mode = 2;
                    *fc = info.limitY;
                }
                if (debug_fly_limit_test) {
                    static int col[4] = {0, 255, 128, 128};
                    debugDispSphere(mat[3], col, 100.0f);
                }
            } else {
                _ACTMotDirSmzDirect(self, dir);
            }
            if (info.limitY > mat[3][1]) {
                *acc = clampUnit((info.limitY - mat[3][1]) * 0.05f);
            }
        } else if (*mode == 0) {
            _NormalizeVector(dir, dir);
            _ACTMotDirSmzDirect(self, dir);
        } else {
            *acc = clampUnit((root[1] - mat[3][1]) * 0.005f);
            if (360000.0f < lenSq) {
                *mode = 0;
            }
            if (*mode == 1) {
                *acc = 1.0f;
                if (*fc < mat[3][1]) {
                    *mode = 0;
                }
            } else {
                *acc = -1.0f;
                if (mat[3][1] < *fc) {
                    *mode = 0;
                }
            }
            if (debug_fly_limit_test) {
                static int col[4] = {0, 0, 128, 128};
                debugDispSphere(mat[3], col, 100.0f);
            }
        }
    }
}

static int completeEmergency(GObj *self, float spd, int *cnt104)
{
    if (debug_fly_limit_test) {
        debug_StdPrintfDummy("EMERGENCY COMPLETE CHECK : SPEEDSQ:%f LENSQ:%f\n",
                             VectorLengthSquare((char *)GOBJ_SUB(self)->root.move), spd);
    }
    /* the 2001 builds have no slower emergency end on stages 86, 3 and 46 */
    if (ICO_NTSCAUG6JUN26 ||
        (stage_no != PAL_JPNKORCNCHN(86, 84) && stage_no != 3 && stage_no != 46)) {
        if (VectorLengthSquare((char *)GOBJ_SUB(self)->root.move) < 50.0f && spd < 1000.0f) {
            return 1;
        }
    } else {
        if (VectorLengthSquare((char *)GOBJ_SUB(self)->root.move) < 300.0f && spd < 7000.0f) {
            *cnt104 = 0;
            return 1;
        }
    }
    return 0;
}

static int emergencyCheck(GObj *self, int *wait, float ring[5][4], int *ringidx, int *ringcnt,
                          float mat[4][4], int cnt114, int *flags)
{
    float prev[4];
    float mx;
    float d;
    int i;

    if (*wait == 0) {
        mx = 0.0f;
        CopyVector(prev, ring[*ringidx]);
        CopyVector(ring[*ringidx], mat[3]);
        if (*ringcnt < 5) {
            for (i = 0; i < *ringcnt; i++) {
                d = distance_squared(ring[0], ring[i]);
                if (mx < d) {
                    mx = d;
                }
            }
        } else {
            for (i = 0; i < 5; i++) {
                d = distance_squared(prev, ring[i]);
                if (debug_fly_limit_test) {
                    debug_StdPrintfDummy("%1.1f ", d);
                }
                if (mx < d) {
                    mx = d;
                }
            }
        }
        *ringcnt = *ringcnt + 1;
        *ringidx = *ringidx + 1;
        if (*ringidx == 5) {
            *ringidx = 0;
        }
        if (debug_fly_limit_test) {
            debug_StdPrintfDummy("EMERGENCY CHECK %d(%d): MAX: %f\n", cnt114, *ringcnt, mx);
        }
        if (*ringcnt >= 5 && mx < 10000.0f) {
            debug_StdPrintfDummy("\x1b[36mEMERGENCY WITH NO MOVE\x1b[m\n");
            *flags |= 2;
            return 1;
        }
        if (debug_fly_limit_test == 0 && IsFlyTimeOver(self)) {
            debug_StdPrintfDummy("\x1b[36mEMERGENCY WITH TIME OUT\x1b[m\n");
            *flags |= 4;
            return 1;
        }
    }
    *wait = *wait + 1;
    if (*wait == 30) {
        *wait = 0;
    }
    return 0;
}

static void flyCoreLoop_ntsc(GObj *self, GObj *target, int checkStuck)
{
    int cnt104 = 0; /* PC port: completeEmergency's European counter, unused by these builds */
    Act *act = GOBJ_ACT(self);
    float lenSq;
    float spd;
    unsigned long long stuck =
        checkStuck && IsFallStuckOnStep(self, 6, debug_fly_limit_test ? 29 : 30, 3, 600);
    int flags = 0;
    int ringidx;
    int landCnt = 0;
    short ang = 0;
    int landed = 0;
    float off[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float acc = 0.0f;
    float emgpos[4];
    int needInit = 1;
    int mode = 0;
    float fc = 0.0f;
    float ring[5][4];
    float mat[4][4];
    int wait = 0;
    int dbg = 0; /* local debug switch, see the tests after spd and after the thrust below */
    float root[4];
    int cnt114 = 0;
    float vC0[4];
    float dir[4];
    int ringcnt = 0;
    for (ringidx = 0; ringidx < 5; ringidx++) {
        CopyVector(ring[ringidx], ZeroPoint);
    }
    ringidx = 0;
    if (stuck) {
        debug_StdPrintfDummy("\x1b[36mEMERGENCY WITH DANGER LOOP\x1b[m\n");
        flags |= 1;
        SetFlyLimit(self);
    }
    if (stage_no == 84 || stage_no == 3 || stage_no == 46) {
        emgpos[0] = GOBJ_WORK(self)->emgPosX;
        emgpos[1] = GOBJ_WORK(self)->emgPosY;
        emgpos[2] = GOBJ_WORK(self)->emgPosZ;
    }
    while (1) {
        GetRootMotionMatrix(mat, self);
        if (target) {
            GetRootPosition(root, target);
            if (stage_no == 84 || stage_no == 3 || stage_no == 46) {
                root[0] = emgpos[0];
                root[1] = emgpos[1];
                root[2] = emgpos[2];
            }
            if (stuck) {
                root[1] += -100.0f;
            } else {
                root[1] += GOBJ_SUB(target)->root.projHeight;
                if ((60 - systemStatus[0] * 10) / systemStatus[1] < landCnt++ || !landed) {
                    landed = getLandOffset(off, root, ang, 100.0f);
                    if (!landed) {
                        ang += 4096;
                    }
                    landCnt = 0;
                }
                if (landed) {
                    _AddVectorXYZ(root, root, off);
                }
                root[1] -= 10.0f;
            }
            if (debug_fly_limit_test) {
                static int col[4] = {0, 128, 255, 128};
                debugDispSphere(root, col, 10.0f);
            }
        } else {
            CopyVector(root, ZeroPoint);
        }
        _SubVector(vC0, root, mat[3]);
        CopyVector(dir, vC0);
        dir[1] = 0.0f;
        lenSq = VectorLengthSquare(dir);
        spd = distance_squared(root, mat[3]);
        /* a local debug switch, off: print the distance */
        if (dbg) {
            debug_StdPrintfDummy("%1.1f ", lenSq);
        }
        if (stuck) {
            int y = 30;

            if (flags & 2)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY NOMOVE");
            if (flags & 4)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY TIMEOUT");
            if (flags & 1)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY DANGER LOOP");
            acc = calcVertAccel(root, mat[3]);
            _ACTMotDirSmzDirect(self, dir);
            if (stage_no != 84 && stage_no != 3 && stage_no != 46) {
                SetDarkVolumeEffect(mat[3], 100.0f);
            }
            if (completeEmergency(self, spd, &cnt104)) {
                ResetFlyLimit(self);
                stuck = 0;
            }
        } else {
            FlyStep(self, act, checkStuck, lenSq, root, mat, dir, vC0, &needInit, &acc, &mode, &fc);
            if (checkStuck && ((int)(act->flags20.ll >> 10) & 1) == 0 &&
                emergencyCheck(self, &wait, ring, &ringidx, &ringcnt, mat, cnt114, &flags)) {
                SetFlyLimit(self);
                stuck = 1;
            }
        }
        _ScaleVectorXYZ((char *)GOBJ_SUB(self)->root.move, (char *)GOBJ_SUB(self)->root.move,
                        0.92f);
        if (((int)(act->flags20.ll >> 10) & 1) == 0) {
            FlyPt v = {{0.0f, 0.0f, stage_no == 84 || stage_no == 3 || stage_no == 46 ? 3.0f : 1.0f,
                        0.0f}};
            /* PC port: [gameplay] shadow_speed scales a flying shadow's forward push
               (the top speed is the push over the 0.08 the damping leaves) */
            if (self->kind == 4) {
                v.f[2] *= ico_opt_shadow_speed_factor();
            }

            _ApplyMatrix(&v, mat, &v);
            v.f[1] = 0.0f;
            _AddVectorXYZ((char *)GOBJ_SUB(self)->root.move, (char *)GOBJ_SUB(self)->root.move, &v);
            GOBJ_SUB(self)->root.move[1] += acc * 2.0f;
        }
        /* the local debug switch again, off: mark the goal and the fly. The
           August TRFILE (4077-4080) and the PAL listing (4480-4483) have
           four code-less lines here, this block's length; the text is
           derived. */
        if (dbg) {
            debug_NMarker(root, 255, 0, 0, 100.0f);
            debug_NMarker(mat[3], 0, 255, 0, 100.0f);
        }
        /* modeFrame on the left: this build loads act ahead of the divide's
           zero trap */
        if ((stage_no == 84 || stage_no == 3 || stage_no == 46) &&
            act->modeFrame > (60 - systemStatus[0] * 10) / systemStatus[1] * 10) {
            SetFlyLimit(self);
            stuck = 1;
        }
        _ACTWait(1);
        cnt114++;
    }
}

static void flyCoreLoop_aug6jun26(GObj *self, GObj *target, int checkStuck)
{
    int cnt104 = 0; /* PC port: completeEmergency's European counter, unused by these builds */
    Act *act = GOBJ_ACT(self);
    float lenSq;
    float spd;
    unsigned long long stuck =
        checkStuck && IsFallStuckOnStep(self, 6, debug_fly_limit_test ? 29 : 30, 3, 600);
    int flags = 0;
    int ringidx;
    int landCnt = 0;
    short ang = 0;
    int landed = 0;
    float off[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float acc = 0.0f;
    float emgpos[4];
    int needInit = 1;
    int mode = 0;
    float fc = 0.0f;
    float ring[5][4];
    float mat[4][4];
    int wait = 0;
    int dbg = 0; /* local debug switch, see the tests after spd and after the thrust below */
    float root[4];
    int cnt114 = 0;
    float vC0[4];
    float dir[4];
    int ringcnt = 0;
    for (ringidx = 0; ringidx < 5; ringidx++) {
        CopyVector(ring[ringidx], ZeroPoint);
    }
    ringidx = 0;
    if (stuck) {
        debug_StdPrintfDummy("\x1b[36mEMERGENCY WITH DANGER LOOP\x1b[m\n");
        flags |= 1;
        SetFlyLimit(self);
    }
    if (stage_no == 84 || stage_no == 3 || stage_no == 46) {
        emgpos[0] = GOBJ_WORK(self)->emgPosX;
        emgpos[1] = GOBJ_WORK(self)->emgPosY;
        emgpos[2] = GOBJ_WORK(self)->emgPosZ;
    }
    while (1) {
        GetRootMotionMatrix(mat, self);
        if (target) {
            GetRootPosition(root, target);
            if (stage_no == 84 || stage_no == 3 || stage_no == 46) {
                root[0] = emgpos[0];
                root[1] = emgpos[1];
                root[2] = emgpos[2];
            }
            if (stuck) {
                root[1] += -100.0f;
            } else {
                root[1] += GOBJ_SUB(target)->root.projHeight;
                if ((60 - systemStatus[0] * 10) / systemStatus[1] < landCnt++ || !landed) {
                    landed = getLandOffset(off, root, ang, 100.0f);
                    if (!landed) {
                        ang += 4096;
                    }
                    landCnt = 0;
                }
                _AddVectorXYZ(root, root, off);
            }
            if (debug_fly_limit_test) {
                static int col[4] = {0, 128, 255, 128};
                debugDispSphere(root, col, 10.0f);
            }
        } else {
            CopyVector(root, ZeroPoint);
        }
        _SubVector(vC0, root, mat[3]);
        CopyVector(dir, vC0);
        dir[1] = 0.0f;
        lenSq = VectorLengthSquare(dir);
        spd = distance_squared(root, mat[3]);
        /* a local debug switch, off: print the distance */
        if (dbg) {
            debug_StdPrintfDummy("%1.1f ", lenSq);
        }
        if (stuck) {
            int y = 30;

            if (flags & 2)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY NOMOVE");
            if (flags & 4)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY TIMEOUT");
            if (flags & 1)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY DANGER LOOP");
            acc = calcVertAccel(root, mat[3]);
            _ACTMotDirSmzDirect(self, dir);
            if (stage_no != 84 && stage_no != 3 && stage_no != 46) {
                SetDarkVolumeEffect(mat[3], 100.0f);
            }
            if (completeEmergency(self, spd, &cnt104)) {
                ResetFlyLimit(self);
                stuck = 0;
            }
        } else {
            FlyStep(self, act, checkStuck, lenSq, root, mat, dir, vC0, &needInit, &acc, &mode, &fc);
            if (checkStuck &&
                emergencyCheck(self, &wait, ring, &ringidx, &ringcnt, mat, cnt114, &flags)) {
                SetFlyLimit(self);
                stuck = 1;
            }
        }
        _ScaleVectorXYZ((char *)GOBJ_SUB(self)->root.move, (char *)GOBJ_SUB(self)->root.move,
                        0.92f);
        if (((int)(act->flags20.ll >> 7) & 1) == 0) {
            FlyPt v = {{0.0f, 0.0f, stage_no == 84 || stage_no == 3 || stage_no == 46 ? 3.0f : 1.0f,
                        0.0f}};
            /* PC port: [gameplay] shadow_speed scales a flying shadow's forward push
               (the top speed is the push over the 0.08 the damping leaves) */
            if (self->kind == 4) {
                v.f[2] *= ico_opt_shadow_speed_factor();
            }

            _ApplyMatrix(&v, mat, &v);
            v.f[1] = 0.0f;
            _AddVectorXYZ(GOBJ_SUB(self)->root.move, GOBJ_SUB(self)->root.move, &v);
            GOBJ_SUB(self)->root.move[1] += acc * 2.0f;
        }
        /* the local debug switch again, off: mark the goal and the fly. The
           August TRFILE (4077-4080) and the PAL listing (4480-4483) have
           four code-less lines here, this block's length; the text is
           derived. */
        if (dbg) {
            debug_NMarker(root, 255, 0, 0, 100.0f);
            debug_NMarker(mat[3], 0, 255, 0, 100.0f);
        }
        /* modeFrame on the left: this build loads act ahead of the divide's
           zero trap */
        if ((stage_no == 84 || stage_no == 3 || stage_no == 46) &&
            act->modeFrame > (60 - systemStatus[0] * 10) / systemStatus[1] * 10) {
            SetFlyLimit(self);
            stuck = 1;
        }
        _ACTWait(1);
        cnt114++;
    }
}

static void flyCoreLoop(GObj *self, GObj *target, int checkStuck)
{
    if (ICO_NTSC) {
        flyCoreLoop_ntsc(self, target, checkStuck);
        return;
    }
    if (ICO_AUG6JUN26) {
        flyCoreLoop_aug6jun26(self, target, checkStuck);
        return;
    }
    Act *act = GOBJ_ACT(self);
    float lenSq;
    float spd;
    unsigned long long stuck =
        checkStuck && IsFallStuckOnStep(self, 6, debug_fly_limit_test ? 29 : 30, 3, 600);
    int flags = 0;
    int ringidx;
    int landCnt = 0;
    short ang = 0;
    int landed = 0;
    float off[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float acc = 0.0f;
    float emgpos[4];
    int needInit = 1;
    int mode = 0;
    float fc = 0.0f;
    float ring[5][4];
    float mat[4][4];
    int wait = 0;
    int dbg = 0; /* local debug switch, see the test after spd below */
    int cnt104 = 0;
    float root[4];
    int cnt114 = 0;
    float vC0[4];
    float dir[4];
    int ringcnt = 0;
    for (ringidx = 0; ringidx < 5; ringidx++) {
        CopyVector(ring[ringidx], ZeroPoint);
    }
    ringidx = 0;
    if (stuck) {
        debug_StdPrintfDummy("\x1b[36mEMERGENCY WITH DANGER LOOP\x1b[m\n");
        flags |= 1;
        SetFlyLimit(self);
    }
    if (stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46) {
        emgpos[0] = GOBJ_WORK(self)->emgPosX;
        emgpos[1] = GOBJ_WORK(self)->emgPosY;
        emgpos[2] = GOBJ_WORK(self)->emgPosZ;
    }
    while (1) {
        GOBJ_SUB(self)->root.fieldWall = checkStuck;
        GetRootMotionMatrix(mat, self);
        if (target) {
            GetRootPosition(root, target);
            if (stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46) {
                root[0] = emgpos[0];
                root[1] = emgpos[1];
                root[2] = emgpos[2];
            }
            if (stuck) {
                root[1] += -100.0f;
            } else {
                root[1] += GOBJ_SUB(target)->root.projHeight;
                if ((60 - systemStatus[0] * 10) / systemStatus[1] < landCnt++ || !landed) {
                    landed = getLandOffset(off, root, ang, 100.0f);
                    if (!landed) {
                        ang += 4096;
                    }
                    landCnt = 0;
                }
                if (landed) {
                    _AddVectorXYZ(root, root, off);
                }
                root[1] -= 10.0f;
            }
            if (debug_fly_limit_test) {
                static int col[4] = {0, 128, 255, 128};
                debugDispSphere(root, col, 10.0f);
            }
        } else {
            CopyVector(root, ZeroPoint);
        }
        _SubVector(vC0, root, mat[3]);
        CopyVector(dir, vC0);
        dir[1] = 0.0f;
        lenSq = VectorLengthSquare(dir);
        spd = distance_squared(root, mat[3]);
        /* a local debug switch, off: print the distance */
        if (dbg) {
            debug_StdPrintfDummy("%1.1f ", lenSq);
        }
        if (stuck) {
            int y = 30;

            if (flags & 2)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY NOMOVE");
            if (flags & 4)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY TIMEOUT");
            if (flags & 1)
                debug_PrintfDummy(10, y += 10, 0x80FF0080, "EMERGENCY BY DANGER LOOP");
            acc = calcVertAccel(root, mat[3]);
            _ACTMotDirSmzDirect(self, dir);
            if (stage_no != PAL_JPNKORCNCHN(86, 84) && stage_no != 3 && stage_no != 46) {
                SetDarkVolumeEffect(mat[3], 100.0f);
            }
            if (completeEmergency(self, spd, &cnt104)) {
                ResetFlyLimit(self);
                debug_StdPrintfDummy("%p complete.\n", self);
                stuck = 0;
            }
        } else {
            FlyStep(self, act, checkStuck, lenSq, root, mat, dir, vC0, &needInit, &acc, &mode, &fc);
            if (checkStuck && ((int)(act->flags20.ll >> 21) & 1) == 0 &&
                emergencyCheck(self, &wait, ring, &ringidx, &ringcnt, mat, cnt114, &flags)) {
                SetFlyLimit(self);
                stuck = 1;
            }
        }
        _ScaleVectorXYZ((char *)GOBJ_SUB(self)->root.move, (char *)GOBJ_SUB(self)->root.move,
                        0.92f);
        if (((int)(act->flags20.ll >> 21) & 1) == 0) {
            FlyPt v = {{0.0f, 0.0f,
                        stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46
                            ? 3.0f
                            : (checkStuck ? GetEnemyFlyXZAccel(self) : 1.0f),
                        0.0f}};
            /* PC port: [gameplay] shadow_speed scales a flying shadow's forward push
               (the top speed is the push over the 0.08 the damping leaves) */
            if (self->kind == 4) {
                v.f[2] *= ico_opt_shadow_speed_factor();
            }

            _ApplyMatrix(&v, mat, &v);
            v.f[1] = 0.0f;
            _AddVectorXYZ((char *)GOBJ_SUB(self)->root.move, (char *)GOBJ_SUB(self)->root.move, &v);
            GOBJ_SUB(self)->root.move[1] += acc * 2.0f;
        }
        if ((stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46) &&
            (60 - systemStatus[0] * 10) / systemStatus[1] * 10 < cnt104) {
            SetFlyLimit(self);
            stuck = 1;
        }
        act->flags18.ll = (act->flags18.ll & ~(1ULL << 57)) | (stuck << 57);
        _ACTWait(1);
        cnt114++;
        cnt104++;
    }
}

typedef struct { /* field names derived */
    char pad0[1528];
    int f5F8;
} FlyCtlJ; /* derived name */

/* PC port: sugipon/src/enemy.c's (a float argument) */
void SetEnemyWingRatio(GObj *self, float ratio);

static void actCommonFly_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    float mtx[4][4];
    float tp[4];
    float d[4];
    float dir[4];
    ClipWork cc;
    float v[4];
    GObj *gen;
    GObj *target;
    int cnt = 0;
    float acc = 0.0f;
    float h;
    float wing;

    ACT_AFTER_PROC(s) = actAfterFly;
    gen = 0;
    FALL_SUB(self)->ctrl.floorAttr = 0;
    if (IsEnemyBrainToGenerator(self, &gen)) {
        target = gen;
    } else if (IsEnemyBrainToBoy(self) && boyGObj != 0) {
        target = boyGObj;
    } else if (girlGObj != 0) {
        target = girlGObj;
    } else if (boyGObj != 0) {
        target = boyGObj;
    } else {
        target = 0;
    }

    while (1) {
        GetRootMotionMatrix(mtx, self);
        if (target != 0) {
            GetRootPosition(tp, target);
            tp[1] += GOBJ_SUB(target)->root.projHeight;
        } else {
            CopyVector(tp, ZeroPoint);
        }
        _SubVector(d, tp, mtx[3]);
        CopyVector(dir, d);
        dir[1] = 0.0f;
        if (cnt == 0) {
            memset(&cc, 0, ICO_MAX_SIZE(ClipWork, 0xC0));
            acc = 0.0f;
            CopyVector(cc.pt[0], mtx[3]);
            CopyVector(cc.pt[1], tp);
            ClipCollision(&cc);
            if (cc.wall.elem || cc.floor.elem) {
                if (cc.wall.elem) {
                    acc = -1.0f;
                }
                if (cc.floor.elem && VectorLengthSquare(dir) < 40000.0f && 0.0f < d[1]) {
                    acc = 1.0f;
                }
            } else {
                _SubVector(v, tp, mtx[3]);
                h = v[1];
                v[1] = 0.0f;
                h += -VectorLength(v) * 0.5f;
                acc = h * 0.005f;
                if (1.0f < acc) {
                    acc = 1.0f;
                }
                if (acc < -1.0f) {
                    acc = -1.0f;
                }
            }
        }
        _NormalizeVector(dir, dir);
        _ACTMotDirSmzDirect(self, dir);
        _ScaleVectorXYZ(FALL_SUB(self)->root.move, FALL_SUB(self)->root.move, 0.92f);
        if (!((int)(s->flags20.ll >> 5) & 1)) {
            memset(v, 0, 16);
            v[2] = 1.0f;
            _ApplyMatrix(v, mtx, v);
            v[1] = 0.0f;
            _AddVectorXYZ(FALL_SUB(self)->root.move, FALL_SUB(self)->root.move, v);
            FALL_SUB(self)->root.move[1] += acc + acc;
        }
        wing = GetTableCos(s->modeFrame * 2048);
        if (0.5f < acc) {
            wing = acc * 0.5f;
        } else {
            wing *= -(acc - 0.5f) * 0.6666667f;
        }
        SetEnemyWingRatio(self, wing);
        cnt++;
        if (cnt >= 17) {
            cnt = 0;
        }
        _ACTWait(1);
    }
}

void actCommonFly(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonFly_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    GObj *target;
    GObj *gen = 0;

    if (!ICO_NTSCAUG6JUN26) {
        s->flags18.ll &= ~(1ULL << 57);
    }
    ACT_AFTER_PROC(s) = actAfterFly;

    GOBJ_SUB(self)->ctrl.floorAttr = 0; /* FlyCtlJ's 0x5F8 */

    if (IsEnemyBrainToGenerator(self, &gen)) {
        target = gen;
    } else if (IsEnemyBrainToBoy(self) && boyGObj != 0) {
        target = boyGObj;
    } else if (girlGObj != 0) {
        target = girlGObj;
    } else if (boyGObj != 0) {
        target = boyGObj;
    } else {
        target = 0;
    }

    SetEnemyFootPrintSwitch(self, 0);

    flyCoreLoop(self, target,
                (girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == PAL_NTSCAUG6JUN26(111, 107) &&
                 GOBJ_ACT(girlGObj)->carrier == self) ||
                    debug_fly_limit_test != 0);
}

typedef struct { /* field names derived */
    int upEnd;   /* 1 or 2 when the field above ends by node 22 or 6 (EnemyBattleWork 0x290) */
    int downEnd; /* 1 or 2 when the field below ends by node 52 or 48 (EnemyBattleWork 0x294) */

    union {
        unsigned long long ll;
        int i[2];
    } moveFlags; /* EnemyBattleWork 0x298: word298 and stoneLevel, one doubleword */
} LadderWork;    /* derived name */

/* the view starts at the enemy work's ladderUpStep, 0x290 on the EE */
#define LADW ((LadderWork *)&GOBJ_ACT(self)->enemy->ladderUpStep)
#define LADW ((LadderWork *)&GOBJ_ACT(self)->enemy->ladderUpStep)

static void actCommonLadder_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int mot = s->intrMot;
    float pos[4];
    int uf22;
    int uf6;
    int lf52;
    int lf48;
    int up22;
    int up6;
    int lp52;
    int lp48;
    GObj *o;

    if (s->env.edgePos[3] != 0.0f) {
        pos[0] = test_CURRENTROOT((void *)self)[0];
        pos[1] = test_CURRENTROOT((void *)self)[1];
        pos[2] = test_CURRENTROOT((void *)self)[2];
        pos[0] = s->env.edgePos[0];
        pos[2] = s->env.edgePos[2];
        s->env.edgePos[3] = 0.0f;
    }
    LADW->upEnd = 0;
    LADW->downEnd = 0;
    LADW->moveFlags.ll &= ~1ULL;
    LADW->moveFlags.ll &= ~2ULL;
    LADW->moveFlags.ll &= ~4ULL;
    if (self == boyGObj) {
        GOBJ_ACT(self)->hit = 1;
    }
    if ((mot == 108)) {
        while (1) {
            if (self == boyGObj && GOBJ_SUB(self)->ctrl.animFrame > 40.0f) {
                break;
            }
            if (motionKind[GOBJ_SUB(self)->ctrl.motion].playMode == 1) {
                break;
            }
            _ACTWait(1);
        }
    }
    while (1) {
        uf22 = (int)GetDifferenceFromWallUpperField((void *)self, 22);
        uf6 = (int)GetDifferenceFromWallUpperField((void *)self, 6);
        lf52 = (int)GetDifferenceFromLastField((void *)self, 52);
        lf48 = (int)GetDifferenceFromLastField((void *)self, 48);
        up22 = (int)GetDifferenceFromWallUpperPlane((void *)self, 22);
        up6 = (int)GetDifferenceFromWallUpperPlane((void *)self, 6);
        lp52 = (int)GetDifferenceFromWallLowerPlane((void *)self, 52);
        lp48 = (int)GetDifferenceFromWallLowerPlane((void *)self, 48);
        LADW->upEnd = 0;
        LADW->downEnd = 0;
        LADW->moveFlags.ll &= ~4ULL;
        LADW->moveFlags.ll |= 1ULL;
        LADW->moveFlags.ll |= 2ULL;
        if ((uf22 - up22 < 0 ? up22 - uf22 : uf22 - up22) < 30) {
            if (uf22 < 10) {
                LADW->upEnd = 1;
            }
            if (uf6 < 10) {
                LADW->upEnd = 2;
            }
        } else {
            if (up22 < 40) {
                LADW->moveFlags.ll &= ~1ULL;
            }
            if (up6 < 40) {
                LADW->moveFlags.ll &= ~1ULL;
            }
        }
        if ((lf52 - lp52 < 0 ? lp52 - lf52 : lf52 - lp52) < 30) {
            if (lf52 >= -9) {
                LADW->downEnd = 1;
            }
            if (lf48 >= -9) {
                LADW->downEnd = 2;
            }
        } else {
            if (lp52 >= 31) {
                LADW->moveFlags.ll |= 4ULL;
            }
            if (lp48 >= 31) {
                LADW->moveFlags.ll |= 4ULL;
            }
        }
        if (s->pushDir == 0xFFFFFFFF && ((int)((long long)LADW->moveFlags.ll >> 2) & 1)) {
            ACTSendMailCorrect(self, 129);
        }
        if (self == boyGObj && girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 38) {
            if (_DistSqGV(test_CURRENTROOT((void *)self), test_CURRENTROOT(girlGObj)) < 3600.0f) {
                ACTSendMailCorrect(self, 47);
            }
        }
        if (self == boyGObj || self == girlGObj) {
            pos[0] = test_CURRENTROOT((void *)self)[0];
            pos[1] = test_CURRENTROOT((void *)self)[1];
            pos[2] = test_CURRENTROOT((void *)self)[2];
            for (o = isysGObjSearchFromObjKindID_begin(4); o != 0;
                 o = isysGObjSearchFromObjKindID_next(o)) {
                if (o->active != 0) {
                    if (GOBJ_ACT(o)->actMode == 38 &&
                        _DistSqGV(pos, test_CURRENTROOT(o)) < 6400.0f) {
                        ACTSendMailCorrect(self, 47);
                        break;
                    }
                }
            }
        }
        _ACTWait(1);
    }
}

void actCommonLadder(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonLadder_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    int mot = s->intrMot;
    float pos[4];
    int uf22;
    int uf6;
    int lf52;
    int lf48;
    int up22;
    int up6;
    int lp52;
    int lp48;
    GObj *o;

    if (s->env.edgePos[3] != 0.0f) {
        pos[0] = test_CURRENTROOT((void *)self)[0];
        pos[1] = test_CURRENTROOT((void *)self)[1];
        pos[2] = test_CURRENTROOT((void *)self)[2];
        pos[0] = s->env.edgePos[0];
        pos[2] = s->env.edgePos[2];
        s->env.edgePos[3] = 0.0f;
    }
    LADW->upEnd = 0;
    LADW->downEnd = 0;
    LADW->moveFlags.ll &= ~1ULL;
    LADW->moveFlags.ll &= ~2ULL;
    LADW->moveFlags.ll &= ~4ULL;
    if (self == boyGObj) {
        GOBJ_ACT(self)->hit = 1;
    }
    if (PAL_NTSC_AUG6JUN26(mot == 127 || mot == 128 || mot == 123, mot == 113 || mot == 114,
                           mot == 111 || mot == 112)) {
        while (1) {
            if (self == boyGObj && GOBJ_SUB(self)->ctrl.animFrame > 40.0f) {
                break;
            }
            if (motionKind[GOBJ_SUB(self)->ctrl.motion].playMode == 1) {
                break;
            }
            _ACTWait(1);
        }
    }
    while (1) {
        uf22 = (int)GetDifferenceFromWallUpperField((void *)self, 22);
        uf6 = (int)GetDifferenceFromWallUpperField((void *)self, 6);
        lf52 = (int)GetDifferenceFromLastField((void *)self, 52);
        lf48 = (int)GetDifferenceFromLastField((void *)self, 48);
        up22 = (int)GetDifferenceFromWallUpperPlane((void *)self, 22);
        up6 = (int)GetDifferenceFromWallUpperPlane((void *)self, 6);
        lp52 = (int)GetDifferenceFromWallLowerPlane((void *)self, 52);
        lp48 = (int)GetDifferenceFromWallLowerPlane((void *)self, 48);
        LADW->upEnd = 0;
        LADW->downEnd = 0;
        LADW->moveFlags.ll &= ~4ULL;
        LADW->moveFlags.ll |= 1ULL;
        LADW->moveFlags.ll |= 2ULL;
        if ((uf22 - up22 < 0 ? up22 - uf22 : uf22 - up22) < 30) {
            if (uf22 < 10) {
                LADW->upEnd = 1;
            }
            if (uf6 < 10) {
                LADW->upEnd = 2;
            }
        } else {
            if (up22 < 40) {
                LADW->moveFlags.ll &= ~1ULL;
            }
            if (up6 < 40) {
                LADW->moveFlags.ll &= ~1ULL;
            }
        }
        if ((lf52 - lp52 < 0 ? lp52 - lf52 : lf52 - lp52) < 30) {
            if (lf52 >= -9) {
                LADW->downEnd = 1;
            }
            if (lf48 >= -9) {
                LADW->downEnd = 2;
            }
        } else {
            if (lp52 >= 31) {
                LADW->moveFlags.ll |= 4ULL;
            }
            if (lp48 >= 31) {
                LADW->moveFlags.ll |= 4ULL;
            }
        }
        if (s->pushDir == 0xFFFFFFFF && ((int)((long long)LADW->moveFlags.ll >> 2) & 1)) {
            if (ICO_NTSC) {
                ACTSendMailCorrect(self, 132);
                if (self != boyGObj) {
                    ACTSendMailCorrect(self, 133);
                }
            } else if (ICO_AUG6JUN26) {
                ACTSendMailCorrect(self, 131);
            } else {
                ACTSendMailCorrect(self, 0x8E);
                if (self != boyGObj) {
                    ACTSendMailCorrect(self, 0x8F);
                }
            }
        }
        if (self == boyGObj && girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 38) {
            if (_DistSqGV(test_CURRENTROOT((void *)self), test_CURRENTROOT(girlGObj)) < 3600.0f) {
                ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0x31, 49, 48));
            }
        }
        if (self == boyGObj || self == girlGObj) {
            pos[0] = test_CURRENTROOT((void *)self)[0];
            pos[1] = test_CURRENTROOT((void *)self)[1];
            pos[2] = test_CURRENTROOT((void *)self)[2];
            for (o = isysGObjSearchFromObjKindID_begin(4); o != 0;
                 o = isysGObjSearchFromObjKindID_next(o)) {
                if (o->active != 0) {
                    if (GOBJ_ACT(o)->actMode == 38 &&
                        _DistSqGV(pos, test_CURRENTROOT(o)) < 6400.0f) {
                        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0x31, 49, 48));
                        break;
                    }
                }
            }
        }
        _ACTWait(1);
    }
}

/* inline tail members, defined here: their strings come between the
   flyCoreLoop unit's and funcCommonBeginReady's in .rodata, while their code
   goes to the end of the object */
inline void actCommonCliffdown(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    debug_StdPrintfDummy("enter actCommonCliffdown\n");
    SetMotionDirection(self, s->env.cliffOrient);
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonShoal(GObj *volatile self)
{
    debug_StdPrintfDummy("act main shoal\n");
    _ACTWait(0);
}

inline void actCommonSwim(GObj *volatile self)
{
    debug_StdPrintfDummy("enter actCommonSwim\n");
    for (;;) {
        _ACTWait(1);
    }
}

static inline void actCommonDodge_jun26(GObj *volatile self)
{
    float dir[4];
    ICO_WORD id = 0;
    Act *s = GOBJ_ACT(self);

    debug_StdPrintfDummy("enter actCommonDodge\n");
    if (self->kind == 1) {
        ACTSearchEnemy((void *)self, &id, dir);
    } else {
        _OrientXZGV(s->dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
        SetMotionDirection(self, s->dir);
    }
    while (1) {
        if (id != 0) {
            SetMotionDirectionWithLimit((void *)self, dir, 10.0f, 90.0f);
        }
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

inline void actCommonDodge(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonDodge_jun26(self);
        return;
    }
    float dir[4];
    ICO_WORD id = 0;
    Act *s = GOBJ_ACT(self);

    debug_StdPrintfDummy("enter actCommonDodge\n");
    if (self->kind == 1) {
        ACTSearchEnemy((void *)self, &id, dir);
    } else {
        _OrientXZGV(s->dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
        SetMotionDirection(self, s->dir);
    }
    while (1) {
        if (id != 0) {
            SetMotionDirectionWithLimit((void *)self, dir, 10.0f, 90.0f);
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        _ACTWait(1);
    }
}

static inline void actCommonGuard_jun26(GObj *volatile self)
{
    debug_StdPrintfDummy("enter actCommonGuard\n");
    SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    if (self->kind == 4) {
        EBRAIN_SEND_MES((void *)self, 6);
        ACTGame_LwsEffect_Guard((void *)self);
    }
    iosOmSendMail(boyGObj, 257, self);
    for (;;) {
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

inline void actCommonGuard(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonGuard_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    debug_StdPrintfDummy("enter actCommonGuard\n");
    SetMotionDirection(self, GOBJ_ACT(self)->attackDir);
    if (self->kind == 4) {
        EBRAIN_SEND_MES((void *)self, 6);
        ACTGame_LwsEffect_Guard((void *)self);
    }
    iosOmSendMail(boyGObj, PAL_NTSC_AUG6JUN26(0x11C, 268, 265), self);
    if (s->intrKind == PAL_NTSC_AUG6JUN26(282, 266, 263)) {
        ACTSetPositionWithFitting((void *)self, test_CURRENTROOT((void *)self));
    }
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        _ACTWait(1);
    }
}

#undef LADW

static inline void actCommonEdgeHang_jun26(GObj *volatile self)
{
    while (1) {
        if (CheckWallAttribute(self, 0x1000) == 0) {
            ACTSendMailCorrect(self, 202);
        }
        if (-GOBJ_SUB(self)->ctrl.cliffDepth > 250.0f) {
            ACTSendMailCorrect(self, 24);
        }
        _ACTWait(1);
    }
}

void actCommonEdgeHang(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonEdgeHang_jun26(self);
        return;
    }
    ClipWork work;
    float p1[4];
    float p2[4];

    ACTAdjustPlane(self, &GOBJ_WORK(self)->intrReq.a.wall);
    while (1) {
        if (CheckWallAttributeEdegWall(self) == 0) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xE2, 210, 207));
        }
        if (-GOBJ_SUB(self)->ctrl.cliffDepth > 250.0f) {
            ACTSendMailCorrect(self, PAL_NTSCAUG6JUN26(0x18, 24));
        }
        if (stageData[stage_no].flag2) {
            memset(&work, 0, ICO_MAX_SIZE(ClipWork, 0xC0));
            GetSkeltonPosition(work.pt[0], self, PAL_NTSCAUG6JUN26(0x2C, 44));
            GetSkeltonPosition(p1, self, PAL_NTSCAUG6JUN26(0x33, 51));
            GetSkeltonPosition(p2, self, PAL_NTSCAUG6JUN26(0x2F, 47));
            sceVu0AddVector(work.pt[1], p1, p2);
            sceVu0ScaleVector(work.pt[1], work.pt[1], 0.5f);
            ClipFloor(&work);
            if (work.floor.elem != 0) {
                ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xE2, 210, 207));
            }
        }
        _ACTWait(1);
    }
}

inline void motCommonHangNone(GObj *volatile self)
{
    debug_StdPrintfDummy("enter motCommonHang None\n");
    _ACTWait(0);
}

inline void motCommonHangWall(GObj *volatile self)
{
    debug_StdPrintfDummy("enter motCommonHang Wall\n");
    _ACTWait(0);
}

inline void motCommonHangCliff(GObj *volatile self)
{
    debug_StdPrintfDummy("enter motCommonHang Cliff\n");
    _ACTWait(0);
}

inline void motCommonNull(GObj *volatile self)
{
    debug_StdPrintfDummy("enter motCommonNull\n");
    for (;;) {
        _ACTWait(1);
    }
}

void funcCommonBeginReady(char *self, int mail, char *from)
{
    GOBJ_ACT(self)->readyFlags |= 1;
    debug_StdPrintfDummy("ready begin %s to %s\n", from == (char *)boyGObj ? "boy" : "girl",
                         self == (char *)boyGObj ? "boy" : "girl");
}

void funcCommonEndReady(char *self, int mail, char *from)
{
    GOBJ_ACT(self)->readyFlags |= 2;
    debug_StdPrintfDummy("ready end %s to %s\n", from == (char *)boyGObj ? "boy" : "girl",
                         self == (char *)boyGObj ? "boy" : "girl");
}

void funcCommonEndExec(char *self, int mail, char *from)
{
    GOBJ_ACT(self)->readyFlags |= 8;
    debug_StdPrintfDummy("exec end %s to %s\n", from == (char *)boyGObj ? "boy" : "girl",
                         self == (char *)boyGObj ? "boy" : "girl");
}

void funcCommonError(char *self, int mail, char *from)
{
    GOBJ_ACT(self)->readyFlags |= 0x10;
    debug_StdPrintfDummy("????error %s to %s\n", from == (char *)boyGObj ? "boy" : "girl",
                         self == (char *)boyGObj ? "boy" : "girl");
}

static int SetMotionDirectionSmooze_ntsc(GObj *self, float *dir, float s)
{
    float v[4];
    Act *sub = GOBJ_ACT(self);
    int ret = 0;
    int r;

    if (s < 0.0f) {
        return 0;
    }
    s = s * 60.0f / (float)((60 - systemStatus[0] * 10) / systemStatus[1]);
    if (dir[0] == 0.0f && dir[1] == 0.0f && dir[2] == 0.0f) {}
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 6) & 1 &&
        ((long long *)((ActWork *)sub->work)->modeHist)[0] == 0x1A00000005LL) {
        s = 30.0f;
    }
    if ((int)(sub->flags20.ll >> 20) & 1) {
        s = ((ActWork *)sub->work)->lockedMaxRotate;
    }
    /* PC port: [gameplay] shadow_speed turns a shadow's locomotion as quickly as it moves,
       so its circle stays the original's size (ico_opt_shadow_turn_limit) */
    s = ico_opt_shadow_turn_limit(self->kind, GOBJ_SUB(self)->ctrl.motion, s);
    r = _RotyGV(test_CURRENTORIENT(self), dir);
    if ((float)(r < 0 ? -r : r) < s) {
        ret = 1;
        v[0] = dir[0];
        v[1] = dir[1];
        v[2] = dir[2];
    } else if (r > 0) {
        v[0] = test_CURRENTORIENT(self)[0];
        v[1] = test_CURRENTORIENT(self)[1];
        v[2] = test_CURRENTORIENT(self)[2];
        _ApplyRyGV(v, -s * 3.1415927f / 180.0f);
    } else {
        v[0] = test_CURRENTORIENT(self)[0];
        v[1] = test_CURRENTORIENT(self)[1];
        v[2] = test_CURRENTORIENT(self)[2];
        _ApplyRyGV(v, s * 3.1415927f / 180.0f);
    }
    SetMotionDirection(self, v);
    return ret;
}

static int SetMotionDirectionSmooze_aug6jun26(GObj *self, float *dir, float s)
{
    float v[4];
    int ret = 0;
    int r;

    if (s < 0.0f) {
        return 0;
    }
    s = s * 60.0f / (float)((60 - systemStatus[0] * 10) / systemStatus[1]);
    if (dir[0] == 0.0f && dir[1] == 0.0f && dir[2] == 0.0f) {}
    if (!ICO_JUN26) {
        if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 6) & 1 &&
            ((long long *)((ActWork *)GOBJ_ACT(self)->work)->modeHist)[0] == 0x1A00000005LL) {
            s = 30.0f;
        }
    }
    /* PC port: [gameplay] shadow_speed turns a shadow's locomotion as quickly as it moves,
       so its circle stays the original's size (ico_opt_shadow_turn_limit) */
    s = ico_opt_shadow_turn_limit(self->kind, GOBJ_SUB(self)->ctrl.motion, s);
    r = _RotyGV(test_CURRENTORIENT(self), dir);
    if ((float)(r < 0 ? -r : r) < s) {
        ret = 1;
        v[0] = dir[0];
        v[1] = dir[1];
        v[2] = dir[2];
    } else if (r > 0) {
        v[0] = test_CURRENTORIENT(self)[0];
        v[1] = test_CURRENTORIENT(self)[1];
        v[2] = test_CURRENTORIENT(self)[2];
        _ApplyRyGV(v, -s * 3.1415927f / 180.0f);
    } else {
        v[0] = test_CURRENTORIENT(self)[0];
        v[1] = test_CURRENTORIENT(self)[1];
        v[2] = test_CURRENTORIENT(self)[2];
        _ApplyRyGV(v, s * 3.1415927f / 180.0f);
    }
    SetMotionDirection(self, v);
    return ret;
}

int SetMotionDirectionSmooze(GObj *self, float *dir, float s)
{
    if (ICO_NTSC) {
        return SetMotionDirectionSmooze_ntsc(self, dir, s);
    }
    if (ICO_AUG6JUN26) {
        return SetMotionDirectionSmooze_aug6jun26(self, dir, s);
    }
    float v[4];
    Act *sub = GOBJ_ACT(self);
    int ret = 0;
    int r;

    if (s < 0.0f) {
        return 0;
    }
    s = s * 60.0f / (float)((60 - systemStatus[0] * 10) / systemStatus[1]);
    if (dir[0] == 0.0f && dir[1] == 0.0f && dir[2] == 0.0f) {}
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags.word >> 6) & 1 &&
        ((long long *)((ActWork *)sub->work)->modeHist)[0] == 0x1A00000005LL) {
        s = 30.0f;
    }
    if ((int)(sub->flags20.ll >> 33) & 1) {
        s = ((ActWork *)sub->work)->lockedMaxRotate;
    }
    /* PC port: [gameplay] shadow_speed turns a shadow's locomotion as quickly as it moves,
       so its circle stays the original's size (ico_opt_shadow_turn_limit) */
    s = ico_opt_shadow_turn_limit(self->kind, GOBJ_SUB(self)->ctrl.motion, s);
    r = _RotyGV(test_CURRENTORIENT(self), dir);
    if ((float)(r < 0 ? -r : r) < s) {
        ret = 1;
        v[0] = dir[0];
        v[1] = dir[1];
        v[2] = dir[2];
    } else if (r > 0) {
        v[0] = test_CURRENTORIENT(self)[0];
        v[1] = test_CURRENTORIENT(self)[1];
        v[2] = test_CURRENTORIENT(self)[2];
        _ApplyRyGV(v, -s * 3.1415927f / 180.0f);
    } else {
        v[0] = test_CURRENTORIENT(self)[0];
        v[1] = test_CURRENTORIENT(self)[1];
        v[2] = test_CURRENTORIENT(self)[2];
        _ApplyRyGV(v, s * 3.1415927f / 180.0f);
    }
    SetMotionDirection(self, v);
    return ret;
}

/* motionOrientManager.h declares none of the motion tables */
extern MotOriName motionOriKind[];

static void _ACTDebugPrint_ntscaug6jun26(GObj *self)
{
    Act *sub;
    char *w;

    if (self == 0) {
        return;
    }
    sub = GOBJ_ACT(self);
    if ((char *)sub == 0) {
        return;
    }
    w = (char *)&GOBJ_SUB(self)->ctrl.stream;
    if (w == 0) {
        return;
    }
    if (debug_font_flag & 1) {
        debug_Printf(30, 90, 0xFFFFFFF, " ori  = [%s]\n",
                     motionOriKind[((struct MotCtrl *)w)->orientKind].s);
        if (debug_font_flag & 1) {
            debug_Printf(30, 100, 0xFFFFFFF, " mot  = [%s]\n",
                         (motionKind + GOBJ_SUB(self)->ctrl.motion)->name);
            if (debug_font_flag & 1) {
                debug_Printf(30, 110, 0xFFFFFFF, " mode = [%s]\n", actModeTbl[sub->actMode].name);
                if (debug_font_flag & 1) {
                    debug_Printf(30, 120, 0xFFFFFFF, "frame = [%f]\n",
                                 GOBJ_SUB(self)->ctrl.animFrame);
                    if (debug_font_flag & 1) {
                        debug_Printf(30, 130, 0xFFFFFFF, "maxry = [%d]\n",
                                     (motionKind + GOBJ_SUB(self)->ctrl.motion)->dirFrames);
                        if (debug_font_flag & 1) {
                            /* PC port: the 2001 records' file path is not in the host's European
                               motion record; the debug line prints it empty */
                            debug_Printf(30, 140, 0xFFFFFFF, " file = [%s]\n", "");
                        }
                        if (debug_font_flag & 1) {
                            debug_Printf(30, 150, 0xFFFFFFF, " life = [%d]\n", (int)sub->life);
                            if (debug_font_flag & 1) {
                                debug_Printf(
                                    30, 160, 0xFFFFFFF, "   dw = [%d] [%d]\n",
                                    (int)((struct MotCtrl *)sub->motReq)->wallDist,
                                    (int)-((struct MotCtrl *)sub->motReq)->wallFloorHeight);
                                if (debug_font_flag & 1) {
                                    debug_Printf(30, 170, 0xFFFFFFF, "   dc = [%d] [%d]\n",
                                                 (int)((struct MotCtrl *)sub->motReq)->cliffDist,
                                                 (int)((struct MotCtrl *)sub->motReq)->cliffHeight);
                                    if (debug_font_flag & 1) {
                                        debug_Printf(30, 180, 0xFFFFFFF, "wattr = [%x]\n",
                                                     GOBJ_SUB(self)->ctrl.wallAttr);
                                        if (debug_font_flag & 1) {
                                            debug_Printf(30, 190, 0xFFFFFFF, "bttype= [%d]\n",
                                                         GOBJ_ACT(self)->enemy->battleType);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

void _ACTDebugPrint(GObj *self)
{
    if (ICO_NTSCAUG6JUN26) {
        _ACTDebugPrint_ntscaug6jun26(self);
        return;
    }
    Act *sub;
    char *w;

    if (self == 0) {
        return;
    }
    sub = GOBJ_ACT(self);
    if ((char *)sub == 0) {
        return;
    }
    w = (char *)&GOBJ_SUB(self)->ctrl.stream;
    if (w == 0) {
        return;
    }
    if (debug_font_flag & 1) {
        debug_Printf(30, 90, 0xFFFFFFF, " ori  = [%s]\n",
                     motionOriKind[((struct MotCtrl *)w)->orientKind].s);
        if (debug_font_flag & 1) {
            debug_Printf(30, 100, 0xFFFFFFF, " mot  = [%s]\n",
                         (motionKind + GOBJ_SUB(self)->ctrl.motion)->name);
            if (debug_font_flag & 1) {
                debug_Printf(30, 110, 0xFFFFFFF, " mode = [%s]\n", actModeTbl[sub->actMode].name);
                if (debug_font_flag & 1) {
                    debug_Printf(30, 120, 0xFFFFFFF, "frame = [%f]\n",
                                 GOBJ_SUB(self)->ctrl.animFrame);
                    if (debug_font_flag & 1) {
                        debug_Printf(30, 130, 0xFFFFFFF, "maxry = [%d]\n",
                                     self == girlGObj && girlControlMode != 0
                                         ? (motionKind + GOBJ_SUB(self)->ctrl.motion)->girlDirFrames
                                         : (motionKind + GOBJ_SUB(self)->ctrl.motion)->dirFrames);
                        if (debug_font_flag & 1) {
                            debug_Printf(30, 140, 0xFFFFFFF, " life = [%d]\n", (int)sub->life);
                            if (debug_font_flag & 1) {
                                debug_Printf(
                                    30, 150, 0xFFFFFFF, "   dw = [%d] [%d]\n",
                                    (int)((struct MotCtrl *)sub->motReq)->wallDist,
                                    (int)-((struct MotCtrl *)sub->motReq)->wallFloorHeight);
                                if (debug_font_flag & 1) {
                                    debug_Printf(30, 160, 0xFFFFFFF, "   dc = [%d] [%d]\n",
                                                 (int)((struct MotCtrl *)sub->motReq)->cliffDist,
                                                 (int)((struct MotCtrl *)sub->motReq)->cliffHeight);
                                    if (debug_font_flag & 1) {
                                        debug_Printf(30, 170, 0xFFFFFFF, "wattr = [%x]\n",
                                                     GOBJ_SUB(self)->ctrl.wallAttr);
                                        if (debug_font_flag & 1) {
                                            debug_Printf(30, 180, 0xFFFFFFF, "bttype= [%d]\n",
                                                         GOBJ_ACT(self)->enemy->battleType);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

static void ACTSendMailCorrect_ntsc(GObj *self, int mail)
{
    Act *s = GOBJ_ACT(self);
    if ((mail == 168 || mail == 173) && self->kind == 1) {
        unsigned long long f = s->wish1.ll;
        if (((int)(f >> 61) & 1) && ((int)(s->wish3.ll >> 61) & 1)) {
            mail = 169;
        } else if ((int)(f >> 59) & 1) {
            mail = ((int)(s->wish3.ll >> 59) & 1) ? 170 : mail;
        }
    }
    iosOmSendMail(self, mail, self);
}

static void ACTSendMailCorrect_aug6jun26(GObj *self, int mail)
{
    Act *s = GOBJ_ACT(self);
    if ((mail == PAL_JUN26(166, 163) || mail == PAL_JUN26(171, 168)) && self->kind == 1) {
        unsigned long long f = s->wish1.ll;
        if ((((f & (PAL_JUN26(1ULL << 60, 1ULL << 54))) != 0)) &&
            (((s->wish3.ll & (PAL_JUN26(1ULL << 60, 1ULL << 22))) != 0))) {
            mail = PAL_JUN26(167, 164);
        } else if (((f & (PAL_JUN26(1ULL << 58, 1ULL << 52))) != 0)) {
            mail = (((s->wish3.ll & (PAL_JUN26(1ULL << 58, 1ULL << 20))) != 0))
                       ? PAL_JUN26(168, 165)
                       : mail;
        }
    }
    iosOmSendMail(self, mail, self);
}

void ACTSendMailCorrect(GObj *self, int mail)
{
    if (ICO_NTSC) {
        ACTSendMailCorrect_ntsc(self, mail);
        return;
    }
    if (ICO_AUG6JUN26) {
        ACTSendMailCorrect_aug6jun26(self, mail);
        return;
    }
    Act *s = GOBJ_ACT(self);
    if ((mail == 0xB5 || mail == 0xBA) && self->kind == 1) {
        long long f = (long long)s->wish2.ll;
        if (((int)(f >> 5) & 1) && ((int)((long long)s->wish4.ll >> 5) & 1)) {
            mail = 0xB6;
        } else if ((int)(f >> 3) & 1) {
            mail = ((int)((long long)s->wish4.ll >> 3) & 1) ? 0xB7 : mail;
        }
    }
    iosOmSendMail(self, mail, self);
}

static void _ACTCommonMailTest_ntsc(GObj *self, int stopCnt, int walkCnt, int runCnt)
{
    Act *s;
    int ret = 0;
    unsigned int m;

    s = GOBJ_ACT(self);
    /* PC port: the disc's game always toggles (pad.trg & 8, for every
       caller: the boy and Yorda, subGirlControl_<disc>); the port's Hold type
       ([gameplay] hold_type in optionControlType, the disc's own B by
       default, which reads as before) is read as the European arm reads it:
       A lets go when the boy's R1 is up.  With Players 2 the toggle is the
       boy's alone too, as in the European arm (Yorda's R1, the second
       player's, is her call to the boy: subBoyCollision_<disc>) */
    if (optionControlType == 1 ? (s->pad.trg & 8) != 0 && (self == boyGObj || girlControlMode == 0)
                               : self == boyGObj && (s->pad.now & 8) == 0) {
        handoff_heroin();
    }
    m = (unsigned int)s->actMode;
    switch (m) {
    case 1:
    case 2:
    case 3:
    case 14:
    case 76:
    case 112:
        ret = 1;
        break;
    case 36:
    case 15:
    case 20:
    case 21:
        ret = self == boyGObj;
        break;
    }
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags2.word >> 1) & 1) {
        ret = 1;
    }
    if (ret) {
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle + 45) < 91) {
            ACTSendMailCorrect(self, 310);
        }
        if (0.1f < s->stick.mag && !((unsigned int)(s->stick.angle + 134) < 269) &&
            !(s->actMode == 3 && ((int)(s->flags18.ll >> 39) & 1))) {
            ACTSendMailCorrect(self, 311);
            if (((int)(s->flags20.ll >> 7) & 1) && !((int)(s->flags18.ll >> 39) & 1)) {
                ACTSendMailCorrect(self, 175);
            }
        }
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle - 46) < 89) {
            ACTSendMailCorrect(self, 312);
        }
        if (0.1f < s->stick.mag && !(s->stick.angle < -134) && s->stick.angle < -45) {
            ACTSendMailCorrect(self, 313);
        }
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 168);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 173);
        }
        if (!(0.1f < s->stick.mag) && 0 < stopCnt) {
            ACTSendMailCorrect(self, 183);
        }
    }
    if (s->actMode == 73) {
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 168);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 173);
        }
    }
}

static void _ACTCommonMailTest_jun26(GObj *self, int stopCnt, int walkCnt, int runCnt)
{
    Act *s;
    int ret = 0;
    unsigned int m;

    s = GOBJ_ACT(self);
    /* PC port: the disc's game always toggles (pad.trg & 8, for every
       caller: the boy and Yorda, subGirlControl_<disc>); the port's Hold type
       ([gameplay] hold_type in optionControlType, the disc's own B by
       default, which reads as before) is read as the European arm reads it:
       A lets go when the boy's R1 is up.  With Players 2 the toggle is the
       boy's alone too, as in the European arm (Yorda's R1, the second
       player's, is her call to the boy: subBoyCollision_<disc>) */
    if (optionControlType == 1 ? (s->pad.trg & 8) != 0 && (self == boyGObj || girlControlMode == 0)
                               : self == boyGObj && (s->pad.now & 8) == 0) {
        handoff_heroin();
    }
    m = (unsigned int)s->actMode;
    switch (m) {
    case 1:
    case 2:
    case 3:
    case 14:
    case 75:
    case 111:
        ret = 1;
        break;
    case 36:
    case 15:
    case 20:
    case 21:
        ret = self == boyGObj;
        break;
    }
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags2.word >> 1) & 1) {
        ret = 1;
    }
    if (ret) {
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle + 45) < 91) {
            ACTSendMailCorrect(self, 297);
        }
        if (0.1f < s->stick.mag && !((unsigned int)(s->stick.angle + 134) < 269) &&
            !(s->actMode == 3 && ((int)(s->flags18.ll >> 38) & 1))) {
            ACTSendMailCorrect(self, 298);
            if (((int)(s->flags20.ll >> 2) & 1) && !((int)(s->flags18.ll >> 38) & 1)) {
                ACTSendMailCorrect(self, 170);
            }
        }
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle - 46) < 89) {
            ACTSendMailCorrect(self, 299);
        }
        if (0.1f < s->stick.mag && !(s->stick.angle < -134) && s->stick.angle < -45) {
            ACTSendMailCorrect(self, 300);
        }
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 163);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 168);
        }
        if (!(0.1f < s->stick.mag) && 0 < stopCnt) {
            ACTSendMailCorrect(self, 177);
        }
    }
    if (s->actMode == 72) {
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 163);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 168);
        }
    }
}

static void _ACTCommonMailTest_aug6(GObj *self, int stopCnt, int walkCnt, int runCnt)
{
    Act *s;
    int ret = 0;
    unsigned int m;

    s = GOBJ_ACT(self);
    /* PC port: the disc's game always toggles (pad.trg & 8, for every
       caller: the boy and Yorda, subGirlControl_<disc>); the port's Hold type
       ([gameplay] hold_type in optionControlType, the disc's own B by
       default, which reads as before) is read as the European arm reads it:
       A lets go when the boy's R1 is up.  With Players 2 the toggle is the
       boy's alone too, as in the European arm (Yorda's R1, the second
       player's, is her call to the boy: subBoyCollision_<disc>) */
    if (optionControlType == 1 ? (s->pad.trg & 8) != 0 && (self == boyGObj || girlControlMode == 0)
                               : self == boyGObj && (s->pad.now & 8) == 0) {
        handoff_heroin();
    }
    m = (unsigned int)s->actMode;
    switch (m) {
    case 1:
    case 2:
    case 3:
    case 14:
    case 76:
    case 112:
        ret = 1;
        break;
    case 36:
    case 15:
    case 20:
    case 21:
        ret = self == boyGObj;
        break;
    }
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags2.word >> 1) & 1) {
        ret = 1;
    }
    if (ret) {
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle + 45) < 91) {
            ACTSendMailCorrect(self, 306);
        }
        if (0.1f < s->stick.mag && !((unsigned int)(s->stick.angle + 134) < 269) &&
            !(s->actMode == 3 && ((int)(s->flags18.ll >> 39) & 1))) {
            ACTSendMailCorrect(self, 307);
            if (((int)(s->flags20.ll >> 4) & 1) && !((int)(s->flags18.ll >> 39) & 1)) {
                ACTSendMailCorrect(self, 173);
            }
        }
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle - 46) < 89) {
            ACTSendMailCorrect(self, 308);
        }
        if (0.1f < s->stick.mag && !(s->stick.angle < -134) && s->stick.angle < -45) {
            ACTSendMailCorrect(self, 309);
        }
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 166);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 171);
        }
        if (!(0.1f < s->stick.mag) && 0 < stopCnt) {
            ACTSendMailCorrect(self, 180);
        }
    }
    if (s->actMode == 73) {
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 166);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 171);
        }
    }
}

void _ACTCommonMailTest(GObj *self, int stopCnt, int walkCnt, int runCnt)
{
    if (ICO_JUN26) {
        _ACTCommonMailTest_jun26(self, stopCnt, walkCnt, runCnt);
        return;
    }
    if (ICO_NTSC) {
        _ACTCommonMailTest_ntsc(self, stopCnt, walkCnt, runCnt);
        return;
    }
    if (ICO_AUG6) {
        _ACTCommonMailTest_aug6(self, stopCnt, walkCnt, runCnt);
        return;
    }
    Act *s;
    int ret = 0;
    unsigned int m;

    s = GOBJ_ACT(self);
    if (self == boyGObj) {
        if (optionControlType == 1 ? (s->pad.trg & 8) != 0 : (s->pad.now & 8) == 0) {
            handoff_heroin();
        }
    }
    m = (unsigned int)s->actMode;
    switch (m) {
    case 1:
    case 2:
    case 3:
    case 14:
    case 79:
    case 116:
        ret = 1;
        break;
    case 36:
        if (self == boyGObj || self == girlGObj) {
            ret = 1;
        }
        break;
    case 29:
        ret = self == girlGObj;
        break;
    case 15:
    case 20:
    case 21:
        ret = self == boyGObj;
        break;
    }
    if (((motionKind + GOBJ_SUB(self)->ctrl.motion)->flags2.word >> 1) & 1) {
        ret = 1;
    }
    if (ret) {
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle + 45) < 91) {
            ACTSendMailCorrect(self, 0x14C);
        }
        if (0.1f < s->stick.mag && !((unsigned int)(s->stick.angle + 134) < 269) &&
            !(s->actMode == 3 && ((int)(s->flags18.ll >> 44) & 1))) {
            ACTSendMailCorrect(self, 0x14D);
            if (((int)(s->flags20.ll >> 18) & 1) && !((int)(s->flags18.ll >> 44) & 1)) {
                ACTSendMailCorrect(self, 0xBC);
            }
        }
        if (0.1f < s->stick.mag && (unsigned int)(s->stick.angle - 46) < 89) {
            ACTSendMailCorrect(self, 0x14E);
        }
        if (0.1f < s->stick.mag && !(s->stick.angle < -134) && s->stick.angle < -45) {
            ACTSendMailCorrect(self, 0x14F);
        }
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 0xB5);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 0xBA);
        }
        if (!(0.1f < s->stick.mag) && 0 < stopCnt) {
            ACTSendMailCorrect(self, 0xC7);
        }
    }
    if (s->actMode == 73) {
        if (0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20)) &&
            !(walkCnt < 4)) {
            ACTSendMailCorrect(self, 0xB5);
        }
        /* the negated conjunct is the 0xB5 guard's whole predicate, repeated;
           it emits a real (dead) branch, so it is in the shipped code. */
        if (0.1f < s->stick.mag &&
            !(0.1f < s->stick.mag && (s->stick.mag < 0.99f || (s->pad.now & 0x20))) &&
            !(runCnt < 4)) {
            ACTSendMailCorrect(self, 0xBA);
        }
    }
}

int E3_LeverCheck(GObj *self)
{
    float buf[3];
    buf[0] = *(float *)((char *)test_CURRENTORIENT(GOBJ_SUB(self)->root.wall.o.obj) + 0x0);
    buf[1] = *(float *)((char *)test_CURRENTORIENT(GOBJ_SUB(self)->root.wall.o.obj) + 0x4);
    buf[2] = *(float *)((char *)test_CURRENTORIENT(GOBJ_SUB(self)->root.wall.o.obj) + 0x8);
    _ApplyRyGV(buf, -1.5707964f);
    return _RotyGV(test_CURRENTORIENT(self), buf) < 0 ? -_RotyGV(test_CURRENTORIENT(self), buf) < 45
                                                      : _RotyGV(test_CURRENTORIENT(self), buf) < 45;
}

extern SlowrunRec motionOrient[];

typedef struct { /* field names derived */
    char pad0[396];
    unsigned char f18C;
    char pad18D[7];
} CarryMot; /* derived name */

static __inline__ unsigned char requestBecarryMotion_jun26(GObj *self, int mot,
                                                           int n) /* derived name */
{
    Act *sub = GOBJ_ACT(self);
    const BecPair *tbl = pairMotion;
    const BecPair *end = tbl + 36;
    const BecPair *p;
    int save0;

    for (p = tbl; p != end; p++) {
        if (p->mot == mot) {
            break;
        }
    }
    if (p != end) {
        save0 = motionOrient[n].w[2];
        motionOrient[n].w[2] = p->req;
        SetMotionRequest(self, 223, *(MotOriReq *)&sub->env.motOriReq);
        motionOrient[n].w[2] = save0;
        return 1;
    }
    return 0;
}

static __inline__ unsigned char requestBecarryMotion(GObj *self, int mot, int wait,
                                                     int n) /* derived name */
{
    if (ICO_JUN26) {
        return requestBecarryMotion_jun26(self, mot, n);
    }
    Act *sub = GOBJ_ACT(self);
    const BecPair *tbl = pairMotion;
    const BecPair *end = tbl + PAL_NTSCAUG6JUN26(31, 33);
    const BecPair *p;
    int save0;
    int save1;

    for (p = tbl; p != end; p++) {
        if (p->mot == mot) {
            break;
        }
    }
    if (p != end) {
        save0 = motionOrient[n].w[2];
        save1 = motionOrient[n].w[4];
        motionOrient[n].w[2] = p->req;
        motionOrient[n].w[4] = wait;
        SetMotionRequest(self, PAL_NTSC_AUG6JUN26(268, 236, 234),
                         *(MotOriReq *)&sub->env.motOriReq);
        motionOrient[n].w[2] = save0;
        motionOrient[n].w[4] = save1;
        return 1;
    }
    return 0;
}

static void actCommonBecarry_ntsc(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int cur = -1;
    GObj *g;
    int old;
    unsigned char done;
    int n;
    float p[4];
    float q[4];
    float pos[4];
    float o[4];
    float v[4];
    float r0[4];
    float r1[4];
    float ori[4];
    float put[4];

    g = s->carrier;
    s->flags18.ll &= ~(1ULL << 41);
    n = (int)((50.0f - _DistxzGV(test_CURRENTROOT(g), test_CURRENTROOT((void *)self))) / 5.0f);
    n = n < 0 ? -n : n;
    _ACTWait(1);
    while (1) {
        _ACTCharStatus_Set(self, 9, -1.0f, 0);
        old = cur;
        cur = GOBJ_SUB(g)->ctrl.motion;
        if (old != cur) {
            done = requestBecarryMotion(self, cur, (GOBJ_ACT(g)->actMode == 100) ? 30 : 0, 1816);
            if (!done) {
                s->flags18.ll |= (1ULL << 41);
            }
        }
        if (6 <= s->modeFrame) {
            if (actModeTbl[GOBJ_ACT(g)->actMode].carried ||
                motionKind[GOBJ_SUB(g)->ctrl.motion].flags.bits.carried) {
                afterCommonCarry(g);
                debug_StdPrintfDummy("girl becarry error");
            }
        }
        switch (GOBJ_SUB(self)->ctrl.motion) {
        case 618:
        case 620:
            if (n > 0) {
                n--;
                p[0] = test_CURRENTROOT((void *)self)[0];
                p[1] = test_CURRENTROOT((void *)self)[1];
                p[2] = test_CURRENTROOT((void *)self)[2];
                q[0] = test_CURRENTROOT(g)[0];
                q[1] = test_CURRENTROOT(g)[1];
                q[2] = test_CURRENTROOT(g)[2];
                o[0] = test_CURRENTORIENT(g)[0];
                o[1] = test_CURRENTORIENT(g)[1];
                o[2] = test_CURRENTORIENT(g)[2];
                sceVu0ScaleVector(v, o, 5.0f);
                sceVu0AddVector(pos, p, v);
                SetDirectRootPositionNoFitting((void *)self, pos);
            } else if (GOBJ_SUB(self)->ctrl.animFrame < 20.0f) {
                _OrientXZGV(q, test_CURRENTROOT(girlGObj), test_CURRENTROOT(g));
                SetMotionDirection(g, q);
            }
            if (FloorIsTruck(g)) {
                r0[0] = test_CURRENTROOT((void *)self)[0];
                r0[1] = test_CURRENTROOT((void *)self)[1];
                r0[2] = test_CURRENTROOT((void *)self)[2];
                r1[0] = test_CURRENTROOT(g)[0];
                r1[1] = test_CURRENTROOT(g)[1];
                r1[2] = test_CURRENTROOT(g)[2];
                GetSkeltonOrient(ori, g, 44);
                if (!(_DistSqGV(r0, r1) < 4225.0f)) {
                    sceVu0ScaleVector(ori, ori, -60.0f);
                    sceVu0AddVector(put, r1, ori);
                    put[1] = r0[1];
                    SetRootPosition(self, put);
                }
            }
            break;
        }
        if (actModeTbl[GOBJ_ACT(boyGObj)->actMode].keepHand == 0) {
            ACTGame_DisconnectHand();
        }
        if (debug_font_flag & 1) {
            debug_Printf(100, 150, 0xFFFFFFF, "[%s]\n",
                         (motionKind + GOBJ_SUB(girlGObj)->ctrl.motion)->name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 160, 0xFFFFFFF, "[%s]\n",
                motionKind[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x15C),
                                   0x4A0, GOBJ_SUB(s->carrier)->ctrl.motion)]
                    .name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 170, 0xFFFFFFF, "[%s]\n",
                actModeTbl[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x164),
                                   0x34, GOBJ_ACT(s->carrier)->actMode)]
                    .name);
        }
        _ACTWait(1);
    }
}

static void actCommonBecarry_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    GObj *g = s->carrier;
    int cur = -1;
    int old;
    unsigned char done;
    int n;
    float p[4];
    float q[4];
    float pos[4];
    float o[4];
    float v[4];

    s->flags18.ll &= ~(1ULL << 40);
    n = (int)((50.0f - _DistxzGV(test_CURRENTROOT(g), test_CURRENTROOT((void *)self))) / 5.0f);
    n = n < 0 ? -n : n;
    _ACTWait(1);
    while (1) {
        _ACTCharStatus_Set(self, 7, -1.0f, 0);
        old = cur;
        cur = GOBJ_SUB(g)->ctrl.motion;
        if (old != cur) {
            done = requestBecarryMotion(self, cur, 0, 1768);
            if (!done) {
                s->flags18.ll |= (1ULL << 40);
            }
        }
        switch (GOBJ_SUB(self)->ctrl.motion) {
        case 641:
        case 643:
            if (n > 0) {
                p[0] = test_CURRENTROOT((void *)self)[0];
                p[1] = test_CURRENTROOT((void *)self)[1];
                p[2] = test_CURRENTROOT((void *)self)[2];
                q[0] = test_CURRENTROOT(g)[0];
                q[1] = test_CURRENTROOT(g)[1];
                q[2] = test_CURRENTROOT(g)[2];
                _OrientXZGV(o, p, q);
                sceVu0ScaleVector(v, o, 5.0f);
                sceVu0AddVector(pos, p, v);
                SetMotionDirection(g, o);
                SetDirectRootPosition((void *)self, pos);
                n--;
            }
            break;
        }
        if (debug_font_flag & 1) {
            debug_Printf(100, 150, 0xFFFFFFF, "[%s]\n",
                         (motionKind + GOBJ_SUB(girlGObj)->ctrl.motion)->name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 160, 0xFFFFFFF, "[%s]\n",
                motionKind[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x15C),
                                   0x4A0, GOBJ_SUB(s->carrier)->ctrl.motion)]
                    .name);
        }
        _ACTWait(1);
    }
}

static void actCommonBecarry_aug6(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int cur = -1;
    GObj *g;
    int old;
    unsigned char done;
    int n;
    float p[4];
    float q[4];
    float pos[4];
    float o[4];
    float v[4];

    g = s->carrier;
    s->flags18.ll &= ~(1ULL << 41);
    n = (int)((50.0f - _DistxzGV(test_CURRENTROOT(g), test_CURRENTROOT((void *)self))) / 5.0f);
    n = n < 0 ? -n : n;
    _ACTWait(1);
    while (1) {
        _ACTCharStatus_Set(self, 9, -1.0f, 0);
        old = cur;
        cur = GOBJ_SUB(g)->ctrl.motion;
        if (old != cur) {
            done = requestBecarryMotion(self, cur, (GOBJ_ACT(g)->actMode == 100) ? 30 : 0, 1793);
            if (!done) {
                s->flags18.ll |= (1ULL << 41);
            }
        }
        if (6 <= s->modeFrame) {
            if (actModeTbl[GOBJ_ACT(g)->actMode].carried ||
                motionKind[GOBJ_SUB(g)->ctrl.motion].flags.bits.carried) {
                afterCommonCarry(g);
                debug_StdPrintfDummy("girl becarry error");
            }
        }
        switch (GOBJ_SUB(self)->ctrl.motion) {
        case 620:
        case 622:
            if (n > 0) {
                n--;
                p[0] = test_CURRENTROOT((void *)self)[0];
                p[1] = test_CURRENTROOT((void *)self)[1];
                p[2] = test_CURRENTROOT((void *)self)[2];
                q[0] = test_CURRENTROOT(g)[0];
                q[1] = test_CURRENTROOT(g)[1];
                q[2] = test_CURRENTROOT(g)[2];
                o[0] = test_CURRENTORIENT(g)[0];
                o[1] = test_CURRENTORIENT(g)[1];
                o[2] = test_CURRENTORIENT(g)[2];
                sceVu0ScaleVector(v, o, 5.0f);
                sceVu0AddVector(pos, p, v);
                SetDirectRootPositionNoFitting((void *)self, pos);
            } else if (GOBJ_SUB(self)->ctrl.animFrame < 20.0f) {
                _OrientXZGV(q, test_CURRENTROOT(girlGObj), test_CURRENTROOT(g));
                SetMotionDirection(g, q);
            }
            break;
        }
        if (debug_font_flag & 1) {
            debug_Printf(100, 150, 0xFFFFFFF, "[%s]\n",
                         (motionKind + GOBJ_SUB(girlGObj)->ctrl.motion)->name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 160, 0xFFFFFFF, "[%s]\n",
                motionKind[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x15C),
                                   0x4A0, GOBJ_SUB(s->carrier)->ctrl.motion)]
                    .name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 170, 0xFFFFFFF, "[%s]\n",
                actModeTbl[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x164),
                                   0x34, GOBJ_ACT(s->carrier)->actMode)]
                    .name);
        }
        _ACTWait(1);
    }
}

void actCommonBecarry(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonBecarry_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actCommonBecarry_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actCommonBecarry_aug6(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    int cur = -1;
    GObj *g;
    int old;
    unsigned char done;
    unsigned long long fl;

    g = s->carrier;
    ACTGameCollisionOff((volatile int *)self);
    ACT_AFTER_PROC(s) = afterCommonBecarry;
    s->flags18.ll &= ~(1ULL << 46);
    _ACTWait(1);
    while (1) {
        _ACTCharStatus_Set(self, 9, -1.0f, 0);
        old = cur;
        cur = GOBJ_SUB(g)->ctrl.motion;
        if (old != cur) {
            done = requestBecarryMotion(self, cur, (GOBJ_ACT(g)->actMode == 103) ? 30 : 0, 2118);
            if (!done) {
                s->flags18.ll |= (1ULL << 46);
            }
        }
        if (6 <= s->modeFrame) {
            if (actModeTbl[GOBJ_ACT(g)->actMode].carried ||
                (fl = ((CarryMot *)&motionKind[GOBJ_SUB(g)->ctrl.motion])->f18C, fl >> 7)) {
                afterCommonCarry(g);
                debug_StdPrintfDummy("girl becarry error");
            }
        }
        if (actModeTbl[GOBJ_ACT(boyGObj)->actMode].keepHand == 0) {
            ACTGame_DisconnectHand();
        }
        if (debug_font_flag & 1) {
            debug_Printf(100, 150, 0xFFFFFFF, "[%s]\n",
                         (motionKind + GOBJ_SUB(girlGObj)->ctrl.motion)->name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 160, 0xFFFFFFF, "[%s]\n",
                motionKind[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x15C),
                                   0x4A0, GOBJ_SUB(s->carrier)->ctrl.motion)]
                    .name);
        }
        if (debug_font_flag & 1) {
            debug_Printf(
                100, 170, 0xFFFFFFF, "[%s]\n",
                actModeTbl[ICO_RAW(int, *(char **)(ICO_RAW(char *, s, 0x144, s->carrier) + 0x164),
                                   0x34, GOBJ_ACT(s->carrier)->actMode)]
                    .name);
        }
        _ACTWait(1);
    }
}

static inline void SetIdleMotionRange(int k, int mot, int mot2) /* derived name */
{
    int n1 = actDataTbl[k].orientRow;
    int n2 = actDataTbl[k].orientRow2;
    int n3 = actDataTbl[k].orientFirst;
    int n4 = actDataTbl[k].orientEnd;
    int i;

    if (mot != PAL_NTSC_AUG6_JUN26(1147, 1086, 1088, 1167) &&
        mot2 != PAL_NTSC_AUG6_JUN26(1147, 1086, 1088, 1167)) {
        motionOrient[n1].w[2] = mot;
        motionOrient[n2].w[2] = mot2;
        for (i = n3; i < n4; i++) {
            motionOrient[i].w[0] = mot;
        }
    }
}

static void subCommonIdle_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int k = s->actKind;
    int m0 = actDataTbl[k].idleMotion;
    int timer = 0;
    int base;
    int lim;
    int cur;
    int j;
    int found;
    int nxt;
    int dbg = 0; /* local debug switch, see the test after the idle logic */

    while (1) {
        cur = GOBJ_SUB(self)->ctrl.motion;
        if (s->actMode == 1 || s->actMode == 68) {
            if ((int)(s->flags18.ll >> 51) & 1) {
                timer = 0;
                ACTSendMailCorrect(self, 162);
            } else {
                if (self == boyGObj && ACTGame_FLAG_TETSUNAGI()) {
                    base = 9;
                    lim = 10;
                } else {
                    base = 0;
                    lim = 9;
                }
                if (cur == m0) {
                    timer = timer + 1;
                    if (((60 - systemStatus[0] * 10) / systemStatus[1]) * 3 < timer) {
                        SetIdleMotionRange(k, idlingDef[base].motion[k], idlingDef[base].motion[k]);
                        ACTSendMailCorrect(self, 161);
                    }
                } else {
                    found = -1;
                    timer = 0;
                    for (j = base; j < lim; j++) {
                        if (cur == idlingDef[j].motion[k]) {
                            found = j;
                        }
                    }
                    if (found >= 0) {
                        if (found + 1 < lim) {
                            nxt = idlingDef[found + 1].motion[k];
                        } else {
                            nxt = m0;
                        }
                        if (nxt == 1167) {
                            nxt = m0;
                        }
                        SetIdleMotionRange(k, idlingDef[found].motion[k], nxt);
                        ACTSendMailCorrect(self, 161);
                    }
                }
                /* a local debug switch, off: mark the actor while its idle
                   logic runs. The August TRFILE (5376-5379) and the PAL listing
                   (5847-5850) keep a code-less line here beyond the three
                   closing braces, and the code keeps the found arm's mail
                   apart from the cur == m0 arm's, as a test after it does;
                   the text is derived. */
                if (dbg) {
                    debug_NMarker(test_CURRENTROOT(self), 255, 0, 0, 100.0f);
                }
            }
        } else {
            timer = 0;
        }
        _ACTWait(1);
    }
}

void subCommonIdle(GObj *volatile self)
{
    if (ICO_JUN26) {
        subCommonIdle_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    int k = s->actKind;
    int m0 = actDataTbl[k].idleMotion;
    int timer = 0;
    int same = 0;
    int sameHand = 0;
    int i;
    int j;
    int base;
    int lim;
    int n;
    int cur;
    int idx;
    int found;
    int nxt;

    for (i = 0; i < 9; i++) {
        if (idlingDef[i].motion[k] == m0) {
            same++;
        } else {
            break;
        }
    }
    for (i = 9; i < 10; i++) {
        if (idlingDef[i].motion[k] == m0) {
            sameHand++;
        } else {
            break;
        }
    }
    while (1) {
        cur = GOBJ_SUB(self)->ctrl.motion;
        if ((self == boyGObj && scpBoyControlReadDisable != 0) ||
            GOBJ_WORK(self)->noInterpTimer > 0 ||
            ((int)PAL_NTSC_AUG6JUN26(s->flags20.ll >> 44, s->flags20.ll >> 27,
                                     s->flags20.ll >> 20) &
             1)) {
            timer = 0;
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(180, 167, 165));
        } else if (s->actMode != 1 && s->actMode != 69) {
            timer = 0;
        } else if ((int)PAL_NTSC_AUG6JUN26(s->flags18.ll >> 62, s->flags18.ll >> 53,
                                           s->flags18.ll >> 52) &
                   1) {
            timer = 0;
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(180, 167, 165));
        } else {
            if (self == boyGObj && ACTGame_FLAG_TETSUNAGI()) {
                base = 9;
                lim = 10;
                n = sameHand;
            } else {
                base = 0;
                lim = 9;
                n = same;
            }
            if (cur == m0) {
                if (!(PAL_NTSC_AUG6JUN26((s->flags20.ll >> 45), (int)(s->flags20.ll >> 28),
                                         (int)(s->flags20.ll >> 21)) &
                      1)) {
                    timer = timer + 1;
                }
                if (n > 0) {
                    if (((60 - systemStatus[0] * 10) / systemStatus[1]) * 350 / 60 * (n + 1) <
                        timer) {
                        idx = base + n;
                        if (idx >= lim ||
                            idlingDef[idx].motion[k] == PAL_NTSC_AUG6JUN26(1147, 1086, 1088)) {
                            idx = base;
                        }
                        SetIdleMotionRange(k, idlingDef[idx].motion[k], idlingDef[idx].motion[k]);
                        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(179, 166, 164));
                    }
                } else {
                    if (((60 - systemStatus[0] * 10) / systemStatus[1]) * 3 < timer) {
                        SetIdleMotionRange(k, idlingDef[base].motion[k], idlingDef[base].motion[k]);
                        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(179, 166, 164));
                    }
                }
            } else {
                found = -1;
                timer = 0;
                for (j = base; j < lim; j++) {
                    if (cur == idlingDef[j].motion[k]) {
                        found = j;
                    }
                }
                if (found < 0) {
                    timer = 0;
                } else {
                    if (found + 1 < lim) {
                        nxt = idlingDef[found + 1].motion[k];
                    } else {
                        nxt = m0;
                    }
                    if (nxt == PAL_NTSC_AUG6JUN26(1147, 1086, 1088)) {
                        nxt = m0;
                    }
                    if (!ICO_AUG6JUN26) {
                        if (self == girlGObj && nxt == m0) {
                            nxt = idlingDef[0].motion[k];
                        }
                    }
                    SetIdleMotionRange(k, idlingDef[found].motion[k], nxt);
                    ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(179, 166, 164));
                }
            }
        }
        _ACTWait(1);
    }
}

static void ContinueCorrectPosition_jun26(void *obj)
{
    float v[4];

    (GOBJ_ACT(obj)->enemy->corrCount)++;
    if (GOBJ_ACT(obj)->enemy->corrCount <= GOBJ_ACT(obj)->enemy->corrFrames) {
        if (obj == (char *)girlGObj) {
            if (debug_font_flag & 1) {
                debug_Printf(100, 100, 0xFFFFFFF, "timer=%2d/%2d\n",
                             GOBJ_ACT(obj)->enemy->corrCount, GOBJ_ACT(obj)->enemy->corrFrames);
            }
        }
        _InterGV(v, (void *)&GOBJ_ACT(obj)->enemy->corrPosX,
                 (void *)&GOBJ_ACT(obj)->enemy->corrDstX, (float)GOBJ_ACT(obj)->enemy->corrCount,
                 (float)(GOBJ_ACT(obj)->enemy->corrFrames - GOBJ_ACT(obj)->enemy->corrCount));
        SetDirectRootPosition(obj, v);
        if (GOBJ_ACT(obj)->enemy->corrMode == 1) {
            _InterGV(v, (void *)&GOBJ_ACT(obj)->enemy->corrDirX,
                     (void *)&GOBJ_ACT(obj)->enemy->corrDstDirX,
                     (float)GOBJ_ACT(obj)->enemy->corrCount,
                     (float)(GOBJ_ACT(obj)->enemy->corrFrames - GOBJ_ACT(obj)->enemy->corrCount));
            sceVu0Normalize(v, v);
            SetMotionDirection(obj, v);
        }
    } else {
        *(long long *)&GOBJ_ACT(obj)->enemy->corrMode &= 0xFFFFFFFEFFFFFFFFLL;
    }
}

void ContinueCorrectPosition(void *obj)
{
    if (ICO_JUN26) {
        ContinueCorrectPosition_jun26(obj);
        return;
    }
    float v[4];

    (GOBJ_ACT(obj)->enemy->corrCount)++;
    if (GOBJ_ACT(obj)->enemy->corrCount <= GOBJ_ACT(obj)->enemy->corrFrames) {
        if (obj == (char *)girlGObj) {
            if (debug_font_flag & 1) {
                debug_Printf(100, 100, 0xFFFFFFF, "timer=%2d/%2d\n",
                             GOBJ_ACT(obj)->enemy->corrCount, GOBJ_ACT(obj)->enemy->corrFrames);
            }
        }
        _InterGV(v, (void *)&GOBJ_ACT(obj)->enemy->corrPosX,
                 (void *)&GOBJ_ACT(obj)->enemy->corrDstX, (float)GOBJ_ACT(obj)->enemy->corrCount,
                 (float)(GOBJ_ACT(obj)->enemy->corrFrames - GOBJ_ACT(obj)->enemy->corrCount));
        SetDirectRootPositionNoFitting(obj, v);
        if (GOBJ_ACT(obj)->enemy->corrMode == 1) {
            _InterGV(v, (void *)&GOBJ_ACT(obj)->enemy->corrDirX,
                     (void *)&GOBJ_ACT(obj)->enemy->corrDstDirX,
                     (float)GOBJ_ACT(obj)->enemy->corrCount,
                     (float)(GOBJ_ACT(obj)->enemy->corrFrames - GOBJ_ACT(obj)->enemy->corrCount));
            sceVu0Normalize(v, v);
            SetMotionDirection(obj, v);
        }
    } else {
        *(long long *)&GOBJ_ACT(obj)->enemy->corrMode &= 0xFFFFFFFEFFFFFFFFLL;
    }
}

static inline void actCommonTurn_jun26(GObj *volatile self)
{
    float q[4];
    float o[4];
    Act *s = GOBJ_ACT(self);
    float *t = s->env.turnDir.f;
    int d;

    while (1) {
        GetRootMotionOrient(q, self);
        d = _RotyGV(s->env.turnDir.f, q);
        debug_Arrow(100.0f, test_CURRENTROOT((void *)self), s->env.turnDir.f, 0, 0, 0xFF);
        if (self == girlGObj) {
            GetSkeltonOrient(o, self, 1);
            if (_AbsRotyGV(t, o) < 60) {
                ACTSendMailCorrect(self, 217);
            }
        } else {
            if ((d < 0 ? -d : d) < 15) {
                ACTSendMailCorrect(self, 217);
            }
        }
        _ACTWait(1);
    }
}

void actCommonTurn(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonTurn_jun26(self);
        return;
    }
    float q[4];
    float o[4];
    Act *s = GOBJ_ACT(self);
    float *t = s->env.turnDir.f;
    int d;

    while (1) {
        GetRootMotionOrient(q, self);
        d = _RotyGV(s->env.turnDir.f, q);
        debug_Arrow(100.0f, test_CURRENTROOT((void *)self), s->env.turnDir.f, 0, 0, 0xFF);
        if (self == girlGObj) {
            GetSkeltonOrient(o, self, 1);
            if (_AbsRotyGV(t, o) < 60) {
                if (s->stick.mag != 0.0f) {
                    ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xF0, 224, 221));
                }
                ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xF1, 225, 222));
            }
        } else {
            if ((d < 0 ? -d : d) < 15) {
                ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xF1, 225, 222));
            }
        }
        switch (((unsigned int)s->intrKind) +
                PAL_NTSC_AUG6JUN26(0, 16, 19)) { /* NTSC ids 16 lower, AUG6 ids 19 lower */
        case 0xE7:
        case 0xE9:
            GOBJ_WORK(self)->turnTimer = (60 - systemStatus[0] * 10) / systemStatus[1];
            break;
        case 0xE8:
        case 0xEA:
            GOBJ_WORK(self)->turnTimer2 = (60 - systemStatus[0] * 10) / systemStatus[1];
            break;
        }
        _ACTWait(1);
    }
}

static void actCommonBackhand_ntsc(GObj *volatile self)
{
    float v[4];
    float dir[4];
    float pos[4];
    int frame;

    _OrientXZGV(dir, test_CURRENTROOT((void *)self), test_CURRENTROOT(girlGObj));
    SetMotionDirection(self, dir);
    v[0] = test_CURRENTORIENT(girlGObj)[0];
    v[1] = test_CURRENTORIENT(girlGObj)[1];
    v[2] = test_CURRENTORIENT(girlGObj)[2];
    while (1) {
        sceVu0ScaleVector(pos, v, 50.0f);
        sceVu0AddVector(pos, test_CURRENTROOT(girlGObj), pos);
        SetDirectRootPositionNoFittingWithNodePointXZ((void *)self, 6, pos, 0.2f);
        if (GOBJ_SUB(self)->ctrl.motion == 187) {
            _OrientXZGV(dir, test_CURRENTROOT(girlGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
        /* the frame budget is computed and dropped */
        frame = (60 - systemStatus[0] * 10) / systemStatus[1];
        _ACTWait(1);
    }
}

static void actCommonBackhand_aug6jun26(GObj *volatile self)
{
    float v[4];
    float dir[4];
    float pos[4];
    int frame;

    _OrientXZGV(dir, test_CURRENTROOT((void *)self), test_CURRENTROOT(girlGObj));
    SetMotionDirection(self, dir);
    v[0] = test_CURRENTORIENT(girlGObj)[0];
    v[1] = test_CURRENTORIENT(girlGObj)[1];
    v[2] = test_CURRENTORIENT(girlGObj)[2];
    while (1) {
        sceVu0ScaleVector(pos, v, 50.0f);
        sceVu0AddVector(pos, test_CURRENTROOT(girlGObj), pos);
        SetDirectRootPositionNoFittingWithNodePoint((void *)self, 6, pos, 0.2f);
        if (GOBJ_SUB(self)->ctrl.motion == PAL_JUN26(187, 196)) {
            _OrientXZGV(dir, test_CURRENTROOT(girlGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
        /* the frame budget is computed and dropped */
        frame = (60 - systemStatus[0] * 10) / systemStatus[1];
        _ACTWait(1);
    }
}

void actCommonBackhand(GObj *volatile self)
{
    if (ICO_NTSC) {
        actCommonBackhand_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actCommonBackhand_aug6jun26(self);
        return;
    }
    float v[4];
    float dir[4];
    float pos[4];
    int frame;

    _OrientXZGV(dir, test_CURRENTROOT((void *)self), test_CURRENTROOT(girlGObj));
    SetMotionDirection(self, dir);
    v[0] = test_CURRENTORIENT(girlGObj)[0];
    v[1] = test_CURRENTORIENT(girlGObj)[1];
    v[2] = test_CURRENTORIENT(girlGObj)[2];
    while (1) {
        sceVu0ScaleVector(pos, v, 50.0f);
        sceVu0AddVector(pos, test_CURRENTROOT(girlGObj), pos);
        SetDirectRootPositionNoFittingWithNodePointXZ((void *)self, 6, pos, 0.2f);
        if (GOBJ_SUB(self)->ctrl.motion == 0xBD) {
            _OrientXZGV(dir, test_CURRENTROOT(girlGObj), test_CURRENTROOT((void *)self));
            SetMotionDirection(self, dir);
        }
        /* the frame budget is computed and dropped */
        frame = (60 - systemStatus[0] * 10) / systemStatus[1];
        _ACTWait(1);
    }
}

typedef union { /* field names derived */
    int i;
    float f;
} IntFloatSR; /* derived name */

void actCommonSlowrun(GObj *volatile self)
{
    float p[2][4];

    while (1) {
        int i1;
        int i2;

        i1 = GetSkeltonFocusNode(girlGObj, 22);
        i2 = GetSkeltonFocusNode(boyGObj, 6);
        ((IntFloatSR *)p[0])[0].f = *(float *)((i1 << 6) + GOBJ_SUB(girlGObj)->nodeMtx + 0x30);
        ((IntFloatSR *)p[0])[1].f = *(float *)((i1 << 6) + GOBJ_SUB(girlGObj)->nodeMtx + 0x34);
        ((IntFloatSR *)p[0])[2].f = *(float *)((i1 << 6) + GOBJ_SUB(girlGObj)->nodeMtx + 0x38);
        ((IntFloatSR *)p[1])[0].f = *(float *)((i2 << 6) + GOBJ_SUB(boyGObj)->nodeMtx + 0x30);
        ((IntFloatSR *)p[1])[1].f = *(float *)((i2 << 6) + GOBJ_SUB(boyGObj)->nodeMtx + 0x34);
        ((IntFloatSR *)p[1])[2].f = *(float *)((i2 << 6) + GOBJ_SUB(boyGObj)->nodeMtx + 0x38);
        if (((motionKind + GOBJ_SUB(girlGObj)->ctrl.motion)->flags.word >> 29) & 1) {
            if (ICO_AUG6JUN26) {
                SetDirectRootPositionNoFittingWithNodePoint((void *)self, 6, p[0], 0.2f);
            } else {
                SetDirectRootPositionNoFittingWithNodePointXZ((void *)self, 6, p[0], 0.2f);
            }
        } else {
            if (ICO_AUG6JUN26) {
                SetDirectRootPositionNoFittingWithNodePoint((void *)self, 6, p[0], 0.1f);
            } else {
                SetDirectRootPositionNoFittingWithNodePointXZ((void *)self, 6, p[0], 0.1f);
            }
        }
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    char pad0[20];
    int f14;
} TruckLeverWork; /* derived name */

void actCommonTruckLever(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    GObj *lev = s->env.pullObj;

    s->after = (void *)afterCommonTruckLever;
    actMotDirToWall(self);
    while (1) {
        if (lev != 0) {
            if (GOBJ_SUB(self)->ctrl.frameFlag2 != 0) {
                if (ICO_JUN26) {
                    correctTruckLeverHoldPoint((void *)self, lev);
                } else {
                    correctLeverHoldPoint((void *)self, lev);
                }
            }
            if (GOBJ_SUB(self)->ctrl.frameFlag1 != 0) {
                lever_nego1((void *)self, lev);
            }
        }
        _ACTWait(1);
    }
}

void ACT_LAYOUT_GAMEOVER(void)
{
    if (gameover_layout_flag == 0) {
        gameover_layout_flag = 1;
        ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
        lt_switch_layout(PAL_JPNKORCNCHN_NTSCAUG6JUN26(62, 59, 58));
    }
}

void ACTAdjustPlane(GObj *self, void *wall)
{
    AdjustRootPositionToVerticalSidePlaneOfWall(self, wall, 30.0f);
}

inline void ACTAcceptMail(GObj *self, int mail)
{
    if (mail == 0xB1) {
        GOBJ_WORK(self)->mailB1Timer = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 10;
    }
}

static inline int _ACTMotDirSmzDirect_jun26(GObj *self, float *dir)
{
    Act *s = GOBJ_ACT(self);

    s->dir[0] = dir[0];
    s->dir[1] = dir[1];
    s->dir[2] = dir[2];
    return SetMotionDirectionSmooze(self, dir,
                                    (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
}

inline int _ACTMotDirSmzDirect(GObj *self, float *dir)
{
    if (ICO_JUN26) {
        return _ACTMotDirSmzDirect_jun26(self, dir);
    }
    Act *s = GOBJ_ACT(self);

    s->dir[0] = dir[0];
    s->dir[1] = dir[1];
    s->dir[2] = dir[2];
    return SetMotionDirectionSmooze(
        self, dir,
        (float)PAL_NTSC_AUG6JUN26((self == girlGObj && girlControlMode != 0
                                       ? (motionKind + GOBJ_SUB(self)->ctrl.motion)->girlDirFrames
                                       : (motionKind + GOBJ_SUB(self)->ctrl.motion)->dirFrames),
                                  motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames,
                                  motionKind[FALL_SUB(self)->ctrl.motion].dirFrames));
}

inline void WithMailFunc_Idling(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    int k = s->actKind;
    int mot = GOBJ_SUB(self)->ctrl.motion;

    SetIdleMotionRange(k, mot, mot);
}

inline void WithMailFunc_BossDamaged(GObj *self)
{
    EnemyBattleWork *m = GOBJ_ACT(self)->enemy;
    m->bossLife -= 1;
}

inline void WithMailFunc_FallDead(GObj *self)
{
    float v[4];
    Sub15C *s = GOBJ_SUB(self);
    v[0] = s->root.plane.f[0];
    v[1] = s->root.plane.f[1];
    v[2] = s->root.plane.f[2];
    sceVu0Normalize(v, v);
    if (ico_dcmp(ico_f2d(FSqrt(v[0] * v[0] + v[2] * v[2])), ICO_D(0.3)) > 0) {
        v[1] = 0.0f;
        sceVu0Normalize(v, v);
        SetMotionDirection(self, v);
    }
}

static inline void actCommonReviveAir_jun26(GObj *volatile self)
{
    SetDirectRootPosition((void *)self, &GOBJ_ACT(self)->restartPosX);
    EnemySetfAppearAll((void *)self);
    for (;;) {
        ACTSendMailCorrect(self, 202);
        _ACTWait(1);
    }
}

inline void actCommonReviveAir(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonReviveAir_jun26(self);
        return;
    }
    SetDirectRootPositionNoFitting((void *)self, (char *)&GOBJ_ACT(self)->restartPosX);
    EnemySetfAppearAll((void *)self);
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xE2, 210, 207));
        _ACTWait(1);
    }
}

static inline void actCommonOne_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    GObj *g;

    if (s->intrKind == 366) {
        if (*(int *)&s->soundFlag & 1) {
            s->soundWait = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 5;
        }
    }
    if (stage_no == 83 || debug_use_new_queen_battle != 0) {
        if (s->intrKind == 188) {
            g = isysGObjSearchFromObjKindID_begin(52);
            if (g != 0) {
                iosOmSendMail(g, 13, self);
            }
        }
    }
    for (;;) {
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

inline void actCommonOne(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonOne_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    if (s->intrKind == PAL_NTSC_AUG6JUN26(416, 386, 382)) {
        if (*(int *)&s->soundFlag & 1) {
            s->soundWait = ((60 - systemStatus[0] * 10) / systemStatus[1]) * 5;
        }
    }
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        _ACTWait(1);
    }
}

inline void actCommonDelete(GObj *volatile self)
{
    _ACTWait(0);
}

inline void actCommonCatchFire(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int lit = 0;

    SetMotionDirection(self, s->env.torchOrient);
    for (;;) {
        if (GetMotionFrameFlag1((void *)self) && !lit) {
            LightTorchOnOfWeapon(s->weapon);
            lit = 1;
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonCatchFireBomb(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int lit = 0;

    SetMotionDirection(self, s->env.torchOrient);
    for (;;) {
        if (GetMotionFrameFlag1((void *)self) && !lit) {
            LightTorchOn(s->env.bombObj);
            lit = 1;
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonPutFire(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    int lit = 0;

    SetMotionDirection(self, s->env.torchRevOrient);
    for (;;) {
        if (GetMotionFrameFlag1((void *)self) && !lit) {
            LightTorchOn(s->env.torchRevObj);
            lit = 1;
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonBoxReverbe(GObj *volatile self)
{
    _ACTWait(40);
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonItem(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, 0xC7);
        _ACTWait(1);
    }
}

static inline void actCommonClimb_jun26(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

inline void actCommonClimb(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonClimb_jun26(self);
        return;
    }
    ACTAdjustPlane(self, &GOBJ_WORK(self)->intrReq.a.wall);
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    float x, y, z;
} Vec3f; /* derived name */

inline void actCommonLadderBellow(GObj *volatile self)
{
    WallCfg hit;
    float p[4];
    float q[4];
    float dir[4];
    int attr[4];

    while (1) {
        GetSkeltonPosition(p, self, PAL_NTSCAUG6JUN26(0x2C, 44));
        sceVu0ScaleVector(dir, test_CURRENTORIENT(self), 50.0f);
        sceVu0AddVector(q, p, dir);
        if (ACTCheckCollis_CI(p, q, attr, &hit) != 0) {
            if (CompareAttribute(attr[0], 0x3000) != 0) {
                ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x91, 135, 133, 131));
                GOBJ_WORK(self)->bellowWall3000.wall = hit;
            }
            if (CompareAttribute(attr[0], 0x400) != 0) {
                ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x90, 134, 132, 130));
                GOBJ_WORK(self)->bellowWall400.wall = hit;
            }
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xE2, 210, 207, 202));
        _ACTWait(1);
    }
}

inline void actCommonLadderBellowHang(GObj *volatile self)
{
    for (;;) {
        if (!CheckWallAttribute((void *)self, 0x3000) && !CheckWallAttribute((void *)self, 0x400)) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xE2, 210, 207, 202));
        }
        _ACTWait(1);
    }
}

inline void actCommonEdge(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x150, 314, 310, 301));
        if (-GOBJ_SUB(self)->ctrl.cliffDepth > 250.0f) {
            ACTSendMailCorrect(self, PAL_NTSCAUG6JUN26(0x18, 24));
        }
        _ACTWait(1);
    }
}

inline void actCommonDodgeJump(GObj *volatile self)
{
    float buf[4];
    ICO_WORD id = 0;
    Act *s = GOBJ_ACT(self);

    if (self->kind == 1) {
        ACTSearchEnemy((void *)self, &id, buf);
    } else {
        _OrientXZGV(s->dir, test_CURRENTROOT(boyGObj), test_CURRENTROOT((void *)self));
        SetMotionDirection(self, s->dir);
    }
    for (;;) {
        _ACTWait(1);
    }
}

static inline void actCommonFallDamage_jun26(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, 177);
        _ACTWait(1);
    }
}

inline void actCommonFallDamage(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonFallDamage_jun26(self);
        return;
    }
    if (self == boyGObj) {
        brainAddLevelGirl(1000.0f);
    }
    for (;;) {
        if (self == boyGObj && girlGObj != 0) {
            brainSetSpMode();
            iosOmSendMail(girlGObj, PAL_NTSC_AUG6JUN26(0x3D, 58, 57), self);
        }
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        _ACTWait(1);
    }
}

inline void actCommonLever2(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    GObj *lev = s->env.pullObj;

    SetDirectRootPositionXZ((void *)self, s->env.pullPos);
    actMotDirToWall(self);
    while (1) {
        if (lev != 0) {
            /* an empty guard: the frame flag is re-read and nothing is done */
            if (GOBJ_SUB(self)->ctrl.frameFlag2 != 0) {}
            if (GOBJ_SUB(self)->ctrl.frameFlag1 != 0) {
                lever_nego1((void *)self, lev);
            }
        }
        _ACTWait(1);
    }
}

inline void actCommonRopeTouchWall(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    while (1) {
        if (((60 - systemStatus[0] * 10) / systemStatus[1]) / 2 < s->modeFrame) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xAA, 158, 156, 153));
        }
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    char pad0[24];
    int f18;
} RopeSwingWork; /* derived name */

inline void actCommonRopeSwing(GObj *volatile self)
{
    float q[4];
    Act *s = GOBJ_ACT(self);

    LockChainGeo(s->chain);
    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterForceRopeSwing;
    GetCorrectOrientOfChain(q, (void *)self);
    s->ropeSwingX = q[0];
    s->ropeSwingY = q[1];
    s->ropeSwingZ = q[2];
    PlumbOrientUpdateChain(s->chain, q);
    _ACTWait(1);
    while (1) {
        switch (CollisCheckInRope((void *)self, s->chain)) {
        case 1:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xA8, 156, 154, 152));
            break;
        case 2:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xA7, 155, 153, 151));
            break;
        }
        UnLockChainGeo(s->chain);
        ChainGeo(s->chain);
        LockChainGeo(s->chain);
        SetMotionDirection(self, q);
        _ACTWait(1);
    }
}

inline void actCommonRopeTurn(GObj *volatile self)
{
    for (;;) {
        _ACTWait(1);
    }
}

static inline int isRopeDownEndOnFloor_ntsc(GObj *self) /* derived name */
{
    ClipWork work;
    MotionDef *rec = &motionKind[GOBJ_SUB(self)->ctrl.motion];

    /* PC port: this disc's flags bit 0 (its own read) is host flags bit 4
       (config/motion_bits.ntsc.txt), as the European arm reads */
    if ((rec->flags.word >> 4) & 1) {
        GetSkeltonPosition(work.pt[0], self, 44);
        GetSkeltonPosition(work.pt[1], self, 51);
        work.pt[1][1] = work.pt[1][1] - 5.0f;
        ClipFloor(&work);
        if (work.floor.elem != 0) {
            return 1;
        }
    }
    return 0;
}

static inline int isRopeDownEndOnFloor_aug6jun26(GObj *self) /* derived name */
{
    ClipWork work;
    MotionDef *rec = &motionKind[GOBJ_SUB(self)->ctrl.motion];

    /* PC port: this disc's flags bit 0 (its own read) is host flags bit 4
       (config/motion_bits.aug6.txt), as the European arm reads */
    if ((rec->flags.word >> 4) & 1) {
        GetSkeltonPosition(work.pt[0], self, 0x2C);
        GetSkeltonPosition(work.pt[1], self, 0x33);
        work.pt[1][1] = work.pt[1][1] - 5.0f;
        ClipFloor(&work);
        if (work.floor.elem != 0) {
            return 1;
        }
    }
    return 0;
}

static inline int isRopeDownEndOnFloor(GObj *self) /* derived name */
{
    if (ICO_NTSC) {
        return isRopeDownEndOnFloor_ntsc(self);
    }
    if (ICO_AUG6JUN26) {
        return isRopeDownEndOnFloor_aug6jun26(self);
    }
    ClipWork work;
    MotionDef *rec = &motionKind[GOBJ_SUB(self)->ctrl.motion];

    if ((rec->flags.word >> 4) & 1) {
        GetSkeltonPosition(work.pt[0], self, 0x2C);
        GetSkeltonPosition(work.pt[1], self, 0x33);
        work.pt[1][1] = work.pt[1][1] - 5.0f;
        ClipFloor(&work);
        if (work.floor.elem != 0) {
            return 1;
        }
    }
    return 0;
}

static inline void actCommonRopeDownEnd_jun26(GObj *volatile self)
{
    for (;;) {
        _ACTWait(1);
    }
}

inline void actCommonRopeDownEnd(GObj *volatile self)
{
    if (ICO_JUN26) {
        actCommonRopeDownEnd_jun26(self);
        return;
    }
    while (1) {
        if (isRopeDownEndOnFloor(self)) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xA9, 157, 155));
        }
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    char pad0[304];
    int f130;
    int f134;
    int f138;
} RopeJumpWork; /* derived name */

static inline void actCommonRopeJump_ntsc(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterRopeJump;
    if (s->intrKind == 155) {
        GOBJ_SUB(self)->root.move[0] = 0;
        GOBJ_SUB(self)->root.move[1] = 0;
        GOBJ_SUB(self)->root.move[2] = 0;
    }
    for (;;) {
        ACTSendMailCorrect(self, 176);
        _ACTWait(1);
    }
}

static inline void actCommonRopeJump_aug6jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    if (s->intrKind == PAL_JUN26(153, 151)) {
        GOBJ_SUB(self)->root.move[0] = 0;
        GOBJ_SUB(self)->root.move[1] = 0;
        GOBJ_SUB(self)->root.move[2] = 0;
    }
    _ACTWait(0);
}

inline void actCommonRopeJump(GObj *volatile self)
{
    if (ICO_NTSC) {
        actCommonRopeJump_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actCommonRopeJump_aug6jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterRopeJump;
    if (s->intrKind == 167) {
        GOBJ_SUB(self)->root.move[0] = 0;
        GOBJ_SUB(self)->root.move[1] = 0;
        GOBJ_SUB(self)->root.move[2] = 0;
    }
    for (;;) {
        ACTSendMailCorrect(self, 0xBD);
        _ACTWait(1);
    }
}

inline void actCommonRopeJumpBefore(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xBD, 176, 174, 171));
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    char pad0[24];
    int f18;
} RopeTurnSpWork; /* derived name */

static inline void actCommonRopeTurnSpecial_ntscaug6jun26(GObj *volatile self)
{
    _ACTWait(0);
}

inline void actCommonRopeTurnSpecial(GObj *volatile self)
{
    if (ICO_NTSCAUG6JUN26) {
        actCommonRopeTurnSpecial_ntscaug6jun26(self);
        return;
    }
    Vec4u base;
    float p0[4];
    float p1[4];
    float out[4];

    ACT_AFTER_PROC(GOBJ_ACT(self)) = (void (*)(GObj *))afterCommonRopeTurnSpecial;
    base.f[0] = GOBJ_SUB(self)->root.holdPoint[0];
    base.f[1] = GOBJ_SUB(self)->root.holdPoint[1];
    base.f[2] = GOBJ_SUB(self)->root.holdPoint[2];
    while (1) {
        GetCageChainPoint(p0, p1, GOBJ_WORK(self)->ropeCage);
        _InterGV(out, p0, p1, base.f[1] - p0[1], p1[1] - base.f[1]);
        out[1] = base.f[1];
        SetChainRootUpdateMode(self, 3, out);
        _ACTWait(1);
    }
}

inline void actCommonRopeClimbEnd2(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonCornered(GObj *volatile self)
{
    float v[4];

    sceVu0ScaleVector(v, test_CURRENTORIENT(self), -1.0f);
    SetMotionDirection(self, v);
    for (;;) {
        _ACTCharStatus_Set(self, PAL_JUN26(3, 1), -1.0f, 0);
        _ACTWait(1);
    }
}

inline void actCommonLookaround(GObj *volatile self)
{
    for (;;) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actCommonTurnWarn(GObj *volatile self)
{
    float q[4];
    Act *s = GOBJ_ACT(self);
    int prev = s->curMot;

    while (1) {
        int d;

        if (s->curMot != PAL_NTSC_AUG6_JUN26(0x10D, 237, 235, 224)) {
            prev = s->curMot;
        } else {
            s->motReq = SetMotionRequest((void *)self, prev, s->env.motOriReq);
        }
        GetRootMotionOrient(q, self);
        d = _RotyGV(&GOBJ_WORK(self)->hideDirX, q);
        if ((d < 0 ? -d : d) < PAL_JUN26(0xF, 15)) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xF5, 229, 226, 221));
        }
        _ACTWait(1);
    }
}

inline void actCommonTurnStrict(GObj *volatile self)
{
    float q[4];
    float *t = GOBJ_ACT(self)->env.turnDir.f;

    for (;;) {
        int d;

        GetRootMotionOrient(q, self);
        d = _RotyGV(t, q);
        if ((d < 0 ? -d : d) < PAL_JUN26(0xF, 15)) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xF4, 228, 225, 220));
        }
        _ACTWait(1);
    }
}

inline void actCommonPPipe(GObj *volatile self)
{
    _ACTWait(0);
}

static inline void actCommonHandrail_ntscaug6jun26(GObj *volatile self)
{
    for (;;) {
        _ACTWait(1);
    }
}

inline void actCommonHandrail(GObj *volatile self)
{
    if (ICO_NTSCAUG6JUN26) {
        actCommonHandrail_ntscaug6jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    GOBJ_WORK(self)->handrailOrient[0] = s->env.wallOrient[0];
    GOBJ_WORK(self)->handrailOrient[1] = s->env.wallOrient[1];
    GOBJ_WORK(self)->handrailOrient[2] = s->env.wallOrient[2];
    for (;;) {
        _ACTWait(1);
    }
}

inline void actCommonOneWall(GObj *volatile self)
{
    GOBJ_ACT(self)->after = (void *)afterCommonOneWall;
    _ACTWait(0);
}

inline void motCommonBoxPush(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    s->pushDir = 1;
    while (1) {
        if (ICO_JPNKORNTSCAUG6JUN26CNCHN) {
            actMotDirToWall(self);
        } else {
            if (IsThisBoxTruck(s->box) == 0) {
                SetMotionDirection(self, GOBJ_WORK(self)->boxDir);
            } else {
                actMotDirToWall(self);
            }
        }
        _ACTWait(1);
    }
}

inline void motCommonBoxPull(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    s->pushDir = -1;
    while (1) {
        if (ICO_JPNKORNTSCAUG6JUN26CNCHN) {
            actMotDirToWall(self);
        } else {
            if (IsThisBoxTruck(s->box) == 0) {
                SetMotionDirection(self, GOBJ_WORK(self)->boxDir);
            } else {
                actMotDirToWall(self);
            }
        }
        _ACTWait(1);
    }
}

inline void motCommonBarPush(GObj *volatile self)
{
    GOBJ_ACT(self)->pushDir = 1;
    _ACTWait(0);
}

inline void motCommonBarPull(GObj *volatile self)
{
    char *g = (char *)self;
    GOBJ_ACT(g)->pushDir = 0xFFFFFFFFu;
    _ACTWait(0);
}

typedef struct { /* field names derived */
    char pad0[56];
    int f38;
} LadderMotWork; /* derived name */

inline void motCommonLadderUp(GObj *volatile self)
{
    LadderMotWork *s = (LadderMotWork *)(char *)GOBJ_ACT(self);

    while (1) {
        GOBJ_ACT(self)->pushDir = 1; /* LadderMotWork's 0x38 */
        switch (GOBJ_ACT(self)->enemy->ladderUpStep) {
        case 1:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x89, 129, 128, 126));
        case 2:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x8A, 130, 129, 127));
            break;
        }
        _ACTWait(1);
    }
}

typedef struct { /* field names derived */
    char pad0[56];
    unsigned int f38;
} LadderDownMotWork; /* derived name */

inline void motCommonLadderDown(GObj *volatile self)
{
    LadderDownMotWork *s = (LadderDownMotWork *)(char *)GOBJ_ACT(self);

    while (1) {
        GOBJ_ACT(self)->pushDir = -1; /* LadderMotWork's 0x38 */
        switch (GOBJ_ACT(self)->enemy->ladderDownStep) {
        case 1:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x89, 129, 128, 126));
        case 2:
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x8A, 130, 129, 127));
            break;
        }
        _ACTWait(1);
    }
}

static inline void motCommonSlip_jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    while (1) {
        long long f = (long long)s->wish1.ll;

        if (!((((int)((f >> 6)) & 1) && ((int)((s->wish2.ll >> 38)) & 1)) ||
              (((int)((f >> 7)) & 1) && ((int)((s->wish2.ll >> 39)) & 1)))) {
            ACTSendMailCorrect(self, 177);
        }
        _ACTWait(1);
    }
}

inline void motCommonSlip(GObj *volatile self)
{
    if (ICO_JUN26) {
        motCommonSlip_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);

    while (1) {
        long long f = (long long)s->wish1.ll;

        if (!((((int)(PAL_NTSCAUG6JUN26(f >> 16, f >> 9)) & 1) &&
               ((int)(PAL_NTSCAUG6JUN26((long long)s->wish3.ll >> 16,
                                        (long long)s->wish3.ll >> 9)) &
                1)) ||
              (((int)(PAL_NTSCAUG6JUN26(f >> 17, f >> 10)) & 1) &&
               ((int)(PAL_NTSCAUG6JUN26((long long)s->wish3.ll >> 17,
                                        (long long)s->wish3.ll >> 10)) &
                1)))) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        }
        _ACTWait(1);
    }
}

static inline void motCommonRopejumpDircorrect_ntsc(GObj *volatile self)
{
    float v[4];
    Act *s = GOBJ_ACT(self);

    v[0] = s->ropeSwingX;
    v[1] = s->ropeSwingY;
    v[2] = s->ropeSwingZ;
    if (s->intrKind == 177) {
        sceVu0ScaleVector(v, v, -1.0f);
    }
    for (;;) {
        SetMotionDirection(self, v);
        _ACTWait(1);
    }
}

static inline void motCommonRopejumpDircorrect_aug6jun26(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);

    for (;;) {
        SetMotionDirection(self, &s->ropeSwingX);
        _ACTWait(1);
    }
}

inline void motCommonRopejumpDircorrect(GObj *volatile self)
{
    if (ICO_NTSC) {
        motCommonRopejumpDircorrect_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        motCommonRopejumpDircorrect_aug6jun26(self);
        return;
    }
    float v[4];
    Act *s = GOBJ_ACT(self);

    v[0] = s->ropeSwingX;
    v[1] = s->ropeSwingY;
    v[2] = s->ropeSwingZ;
    if (s->intrKind == 190) {
        sceVu0ScaleVector(v, v, -1.0f);
    }
    for (;;) {
        SetMotionDirection(self, v);
        _ACTWait(1);
    }
}

static inline void motCommonRopeTurnSpecialR_ntsc(GObj *volatile self)
{
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base + deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        if (++i % wait == 0 && !(0.1f < s->stick.mag)) {
            ACTSendMailCorrect(self, 314);
        }
        deg += 5;
        _ACTWait(1);
    }
}

static inline void motCommonRopeTurnSpecialR_aug6jun26(GObj *volatile self)
{
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base + deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        if (++i % wait == 0 && !(0.1f < s->stick.mag)) {
            ACTSendMailCorrect(self, 310);
        }
        deg += 5;
        _ACTWait(1);
    }
}

inline void motCommonRopeTurnSpecialR(GObj *volatile self)
{
    if (ICO_NTSC) {
        motCommonRopeTurnSpecialR_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        motCommonRopeTurnSpecialR_aug6jun26(self);
        return;
    }
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base + deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        if (i++ % wait == 0 && !(0.1f < s->stick.mag)) {
            ACTSendMailCorrect(self, 0xAC);
        }
        deg += 5;
        _ACTWait(1);
    }
}

static inline void motCommonRopeTurnSpecialL_ntsc(GObj *volatile self)
{
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base - deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        if (++i % wait == 0 && !(0.1f < s->stick.mag)) {
            ACTSendMailCorrect(self, 314);
        }
        deg += 5;
        _ACTWait(1);
    }
}

static inline void motCommonRopeTurnSpecialL_aug6jun26(GObj *volatile self)
{
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base - deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        if (++i % wait == 0 && !(0.1f < s->stick.mag)) {
            ACTSendMailCorrect(self, 310);
        }
        deg += 5;
        _ACTWait(1);
    }
}

inline void motCommonRopeTurnSpecialL(GObj *volatile self)
{
    if (ICO_NTSC) {
        motCommonRopeTurnSpecialL_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        motCommonRopeTurnSpecialL_aug6jun26(self);
        return;
    }
    int i = 0;
    int base = (int)(_GetDirection(test_CURRENTORIENT(self)) / 3.1415927f * 180.0f);
    Act *s = GOBJ_ACT(self);
    float dir[4];
    int wait = 18, deg = 0;

    while (1) {
        memset(dir, 0, 16);
        dir[2] = 1.0f;
        _ApplyRyGV(dir, (float)RoundDegGV(base - deg) * 3.1415927f / 180.0f);
        debug_Arrow(200.0f, test_CURRENTROOT((void *)self), dir, 0xFF, 0, 0xFF);
        SetMotionDirection(self, dir);
        if (i++ % wait == 0 && !(0.1f < s->stick.mag)) {
            ACTSendMailCorrect(self, 0xAC);
        }
        deg += 5;
        _ACTWait(1);
    }
}

inline void motCommonTruckLeverLoop(GObj *volatile self)
{
    GObj *sw = GOBJ_ACT(self)->env.pullObj;

    _ACTWait(6);
    SetSwitchState(sw, 0);
    debug_StdPrintfDummy("loop");
    _ACTWait(0);
}

inline void motCommonTruckLeverPull(GObj *volatile self)
{
    GObj *sw = GOBJ_ACT(self)->env.pullObj;
    _ACTWait(30);
    SetSwitchState(sw, -1);
    debug_StdPrintfDummy("pull");
    _ACTWait(0);
}

inline void motCommonTruckLeverPush(GObj *volatile self)
{
    GObj *sw = GOBJ_ACT(self)->env.pullObj;
    _ACTWait(30);
    SetSwitchState(sw, 1);
    debug_StdPrintfDummy("push");
    _ACTWait(0);
}

inline void funcCommonRopeBefore(GObj *self, int mail, GObj *chain)
{
    GOBJ_ACT(self)->chain = chain;
}

inline void extraCommonNull(GObj *volatile self)
{
    for (;;) {
        _ACTWait(1);
    }
}

inline void extraCommonCall(GObj *volatile self)
{
    if (girlGObj) {
        iosOmSendMail(girlGObj, PAL_NTSC_AUG6_JUN26(0x44, 64, 63, 62), isysCurrentGObj);
    }
    for (;;) {
        _ACTWait(1);
    }
}

inline void funcCommonWayOn(GObj *self)
{
    if (self == girlGObj) {
        girlcalled = 1;
    }
}

inline void funcCommonSofaWakeup(GObj *self)
{
    GOBJ_ACT(self)->enemy->sofaWake = 0;
}

inline int _ACTMotReqResult(GObj *self, int mot)
{
    Act *s = GOBJ_ACT(self);
    char *r = SetMotionRequest(self, mot, s->env.motOriReq);
    s->motReq = r;
    return ((struct MotCtrl *)r)->shifted != 0;
}

/* StartCorrectPosition and IsCorrectPosition precede test_CURRENTORIENT and
   test_CURRENTROOT, so their calls to the two accessors stay calls. */
typedef union { /* field names derived */
    unsigned long long ll;
    int i;
} CorrFlag; /* derived name */

inline void StartCorrectPosition(GObj *self, float *pos, float *dir, int mode, float t)
{
    GOBJ_ACT(self)->enemy->corrPosX = test_CURRENTROOT(self)[0];
    GOBJ_ACT(self)->enemy->corrPosY = test_CURRENTROOT(self)[1];
    GOBJ_ACT(self)->enemy->corrPosZ = test_CURRENTROOT(self)[2];
    GOBJ_ACT(self)->enemy->corrDirX = test_CURRENTORIENT(self)[0];
    GOBJ_ACT(self)->enemy->corrDirY = test_CURRENTORIENT(self)[1];
    GOBJ_ACT(self)->enemy->corrDirZ = test_CURRENTORIENT(self)[2];
    GOBJ_ACT(self)->enemy->corrDstX = pos[0];
    GOBJ_ACT(self)->enemy->corrDstY = pos[1];
    GOBJ_ACT(self)->enemy->corrDstZ = pos[2];
    if (dir != 0) {
        GOBJ_ACT(self)->enemy->corrDstDirX = dir[0];
        GOBJ_ACT(self)->enemy->corrDstDirY = dir[1];
        GOBJ_ACT(self)->enemy->corrDstDirZ = dir[2];
    }
    GOBJ_ACT(self)->enemy->corrFrames = (int)t;
    GOBJ_ACT(self)->enemy->corrCount = 0;
    ((CorrFlag *)&GOBJ_ACT(self)->enemy->corrMode)->i = mode;
    ((CorrFlag *)&GOBJ_ACT(self)->enemy->corrMode)->ll |= (1ULL << 32);
}

inline int IsCorrectPosition(GObj *self)
{
    unsigned long long v = GOBJ_ACT(self)->enemy->corrFlags;
    return (int)v & 1;
}

/* the orient and the position these two accessors hand back */
static float commonOrient_pal[4]; /* derived name */

static sceVu0FVECTOR commonOrient_ntscaug6jun26; /* derived name */

#define commonOrient PAL_NTSCAUG6JUN26(commonOrient_pal, commonOrient_ntscaug6jun26)

static float commonPos_pal[4]; /* derived name */

static sceVu0FVECTOR commonPos_ntscaug6jun26; /* derived name */

#define commonPos PAL_NTSCAUG6JUN26(commonPos_pal, commonPos_ntscaug6jun26)

inline float *test_CURRENTORIENT(GObj *self)
{
    if (self != boyGObj && self != girlGObj && self->kind != 4) {
        GetRootOrient(commonOrient, self);
        return commonOrient;
    }
    {
        float *p = GOBJ_ACT(self)->jump;
        _GetMotionDirection(p, self);
        return p;
    }
}

static inline float *test_CURRENTROOT_ntsc(GObj *self)
{
    float buf[4];
    float *p;
    float v;

    switch (self->kind) {
    case 1:
    case 2:
    case 4:
        p = (float *)(char *)GOBJ_ACT(self);
        /* PC port: the EE spelling is Act + 0x100 through GObj's mail box
           offset (0x54 + 172); on a 64-bit host neither offset holds. */
        p = GOBJ_ACT(self)->curRoot;
        GetRootPosition(p, self);
        return p;
    case 43:
        if (GetCageChainPoint(commonPos, buf, self) == 0) {
            v = 3.40282347e+38f; /* FLT_MAX */
            commonPos[0] = v;
            commonPos[1] = v;
            commonPos[2] = v;
        }
        return commonPos;
    default:
        GetRootPosition(commonPos, self);
        return commonPos;
    }
}

static inline float *test_CURRENTROOT_jun26(GObj *self)
{
    float buf[4];
    float *p;

    switch (self->kind) {
    case 1:
    case 2:
    case 4:
        p = (float *)(char *)GOBJ_ACT(self);
        /* PC port: the EE spelling is Act + 0x100 through GObj's mail box
           offset (0x54 + 172); on a 64-bit host neither offset holds. */
        p = GOBJ_ACT(self)->curRoot;
        GetRootPosition(p, self);
        return p;
    case 42:
        GetCageChainPoint(commonPos, buf, self);
        return commonPos;
    default:
        GetRootPosition(commonPos, self);
        return commonPos;
    }
}

static inline float *test_CURRENTROOT_aug6(GObj *self)
{
    float buf[4];
    float *p;

    switch (self->kind) {
    case 1:
    case 2:
    case 4:
        p = (float *)(char *)GOBJ_ACT(self);
        /* PC port: the EE spelling is Act + 0x100 through GObj's mail box
           offset (0x54 + 172); on a 64-bit host neither offset holds. */
        p = GOBJ_ACT(self)->curRoot;
        GetRootPosition(p, self);
        return p;
    case 43:
        GetCageChainPoint(commonPos, buf, self);
        return commonPos;
    default:
        GetRootPosition(commonPos, self);
        return commonPos;
    }
}

inline float *test_CURRENTROOT(GObj *self)
{
    if (ICO_JUN26) {
        return test_CURRENTROOT_jun26(self);
    }
    if (ICO_NTSC) {
        return test_CURRENTROOT_ntsc(self);
    }
    if (ICO_AUG6) {
        return test_CURRENTROOT_aug6(self);
    }
    float buf[4];
    float *p;
    float v;

    switch (self->kind) {
    case 1:
    case 2:
    case 4:
        p = (float *)(char *)GOBJ_ACT(self);
        /* PC port: the EE spelling is Act + 0x100 through GObj's mail box
           offset (0x54 + 172); on a 64-bit host neither offset holds. */
        p = GOBJ_ACT(self)->curRoot;
        GetRootPosition(p, self);
        return p;
    case 0x2C:
        if (GetCageChainPoint(commonPos, buf, self) == 0) {
            v = 3.40282347e+38f; /* FLT_MAX */
            commonPos[0] = v;
            commonPos[1] = v;
            commonPos[2] = v;
        }
        return commonPos;
    default:
        GetRootPosition(commonPos, self);
        return commonPos;
    }
}

inline void ControlMotionOrient(int id, int mot)
{
    motionOrient[id].w[2] = mot;
}

inline int FloorIsTruck(GObj *self)
{
    GObj *p = GOBJ_SUB(self)->parent.obj;
    if (p != 0) {
        if (p->kind == 17) {
            if (IsThisBoxTruck(p) == 7) {
                return 1;
            }
        }
    }
    return 0;
}

inline void _ACTMotDir_V(void *self, void *dir)
{
    float local[4];
    sceVu0ScaleVector(local, dir, -1.0f);
    SetMotionDirection(self, local);
}

inline void ACTMotDirToWall(GObj *self)
{
    actMotDirToWall(self);
}

inline void SetCorrectOrientOfChain(void *self)
{
    setCorrectOrientOfChain(self);
}

inline void actAfterForceRopeSwing(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    if (s->chain == 0) {
        debug_assert("src/commonact.c", PAL_NTSC_AUG6_JUN26(1653, 1577, 1549, 1386));
        __assert("src/commonact.c", PAL_NTSC_AUG6_JUN26(1653, 1577, 1549, 1386), "ROPE_GOBJ!=NULL");
    }
    UnLockChainGeo(s->chain);
}

static inline void actAfterRopeJump(GObj *volatile self)
{
    char *g = (char *)self;
    GOBJ_ACT(g)->flags20.ll |= (PAL_NTSC(1ULL << 31, 1ULL << 18));
}

static inline void afterCommonRopeCliff(GObj *self)
{
    char *volatile local = (char *)self;
    char *g = ICO_RAW(char *, boyGObj, 0x15C, ((struct GObj *)boyGObj)->dobj);
    ((struct Sub15C *)g)->root.ropeState = 0;
}

static inline void afterCommonRopeTurnSpecial(GObj *volatile self)
{
    char *g = (char *)self;
    GOBJ_SUB(g)->root.ropeState = 0;
}

inline void actAfterDown(GObj *volatile self)
{
    GOBJ_WORK(self)->downTimer = ((60 - systemStatus[0] * 10) / systemStatus[1]) *
                                 PAL_JUN26(0x82, 130) / PAL_JUN26(0x3C, 60);
    /* PC port: the knock-down limit: a mail took Ico out of the down act
       while the limit's game over was due (actDownGameOver): it comes now */
    if (self == boyGObj) {
        actDownGameOverNow(ICO_GS_KNOCK_LEFT_DOWN);
    }
}

inline void afterCommonCling(ICO_WORD_PTR(GObj *) volatile self)
{
    ACTGameCollisionOn((volatile int *)self);
}

inline void actAfterSlip(int x)
{
    volatile int local = x;
}

inline void afterCommonRevive(ICO_WORD_PTR(GObj *) volatile self)
{
    ACTGameCollisionOn((volatile int *)self);
}

inline void afterCommonStone(GObj *volatile self)
{
    GObj *g1 = self;
    GObj *g2 = self;
    GOBJ_ACT(g1)->enemy->stonePair = -1;
    GOBJ_ACT(g2)->enemy->word2A4 = 0;
}

inline void afterCommonBox(GObj *volatile self)
{
    _boxbar_set_sound(self, 0);
}

static inline void actAfterJump(GObj *volatile self)
{
    char *g = (char *)self;
    GOBJ_ACT(g)->flags20.ll |= (PAL_NTSC(1ULL << 31, 1ULL << 18));
}

static inline void actAfterFall_aug6jun26(GObj *volatile self)
{
    GOBJ_ACT(self)->flags20.ll &= ~(1ULL << 18);
}

static inline void actAfterFall_ntsc(GObj *volatile self)
{
    Act *s = GOBJ_ACT(self);
    unsigned long long st = s->flags20.ll & ~(1ULL << 25);
    unsigned long long fl = s->flags18.ll & ~(1ULL << 48);
    s->flags18.ll = fl;
    s->flags20.ll = st | (1ULL << 18);
}

inline void actAfterFall(GObj *volatile self)
{
    if (ICO_NTSC) {
        actAfterFall_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actAfterFall_aug6jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    unsigned long long st = s->flags20.ll & ~(1ULL << 42);
    unsigned long long fl = s->flags18.ll & ~(1ULL << 53);
    s->flags18.ll = fl;
    s->flags20.ll = st | (1ULL << 31);
}

typedef struct { /* field names derived */
    char pad0[32];
    unsigned long long status;
} FlySub; /* derived name */

static inline void actAfterFly_jun26(GObj *volatile self)
{
    char *g = (char *)self;
    GOBJ_ACT(g)->flags18.ll |= (1ULL << 61);
}

static inline void actAfterFly_aug6(GObj *volatile self)
{
    GOBJ_ACT(self)->flags18.ll |= (1ULL << 63);
    SetEnemyFootPrintSwitch(self, 1);
    ResetFlyLimit(self);
}

inline void actAfterFly(GObj *volatile self)
{
    if (ICO_JUN26) {
        actAfterFly_jun26(self);
        return;
    }
    if (ICO_AUG6) {
        actAfterFly_aug6(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    /* PC port: the US disc's brain restarts on bit 0 (subEnemyBrainMain_ntsc), the
       European one on bit 9 */
    s->flags20.ll |= PAL_NTSC(0x200, 1);
    SetEnemyFootPrintSwitch(self, 1);
    ResetFlyLimit(self);
}

static inline void ClipCollisionWithField(ClipWork *work)
{
    int tmp[4];
    sceVu0CopyVector(tmp, work->pt[1]);
    ClipWallField(work);
    sceVu0CopyVector(work->pt[1], work->pt[2]);
    ClipFloor(work);
    sceVu0CopyVector(work->pt[1], tmp);
}

inline void afterCommonOneWall(int x)
{
    volatile int local = x;
}

inline int ACTCheckFlagAttack(GObj *self)
{
    return GOBJ_ACT(self)->actMode == 15;
}

typedef struct { /* field names derived */
    char pad0[116];
    int coll;
} BecSub; /* derived name */

static inline void afterCommonBecarry(GObj *volatile self)
{
    SetKidnapInfo(-1, -1);
    GOBJ_SUB(self)->disp = 1;
    ACTGameCollisionOn((volatile int *)self);
    gflagOff(393);
}

inline void afterCommonTruckLever(GObj *volatile self)
{
    char *g = (char *)self;
    SetSwitchState(GOBJ_ACT(g)->env.pullObj, 0);
}
