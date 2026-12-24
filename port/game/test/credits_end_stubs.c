/*
 * port/game/test/credits_end_stubs.c
 *
 * credits_test links ico2/script/src/end.c whole for the staff roll's end
 * and the ending's save step; these are the symbols that file names from the
 * rest of the game and the test does not stub itself, as bare link-time
 * stand-ins: they do nothing and their values are never used.  No game header
 * is included, so the types here are placeholders only.  A new call or
 * variable in end.c that is defined elsewhere in the game needs a line here
 * (the link of credits_test says which).
 */

#define STUB_FN(n)                                                                                 \
    void n(void);                                                                                  \
    void n(void) {}
#define STUB_DATA(n) long long n[64];

/* data */
STUB_DATA(IosMcPreviewInfo)
STUB_DATA(NonLinearCameraMove)
STUB_DATA(boyGObj)
STUB_DATA(enable_game_pause)
STUB_DATA(fbKeep)
STUB_DATA(girlGObj)
STUB_DATA(jimakuOn)
STUB_DATA(jimaku_msg)
STUB_DATA(optionScreenMode)
STUB_DATA(scpBoyControlReadDisable)

/* functions */
STUB_FN(ACTSendMailCorrect)
STUB_FN(AdpcmPlay)
STUB_FN(DeleteBoyWeapon)
STUB_FN(GetCharHeldItem)
STUB_FN(RequestStageChangeWithColor)
STUB_FN(ResetHandCameraLimitInDemo)
STUB_FN(ResetZoomMaxValInDemo)
STUB_FN(ScpCallCameraSetTarget)
STUB_FN(SelectBoyCrown)
STUB_FN(SetGirlClothDispSwitch)
STUB_FN(SetHandCameraLimitInDemo)
STUB_FN(SetStaticBlur)
STUB_FN(SetZoomMaxValInDemo)
STUB_FN(actCreateSubThread)
STUB_FN(gflagInit)
STUB_FN(jimakuBegin)
STUB_FN(jimakuJump)
STUB_FN(preload)
STUB_FN(reg_SetScissorSw)
STUB_FN(sceVu0SubVector)
STUB_FN(scpAdpcmFadeClose)
STUB_FN(scpAdpcmFadeCloseFunc)
STUB_FN(scpAdpcmPlayRequestFunc)
STUB_FN(scpDisActivateAllWithKind)
STUB_FN(scpFadeIn)
STUB_FN(scpFadeOut)
STUB_FN(scpLinkBGAtoKindTargetSkeltonWithLocalRotationFlag)
STUB_FN(scpLinkBGAtoLayoutedTargetSkeltonWithLocalRotationFlag)
STUB_FN(scpPlayEnd)
STUB_FN(scpPlayMot)
STUB_FN(scpPlayMotDir)
STUB_FN(scpPlayMotNode)
STUB_FN(scpPlayPosSet)
STUB_FN(scpPlayStart)
STUB_FN(scpSeEnvMasterVolRate)
STUB_FN(scpSearchGobj)
STUB_FN(scpSetBoyWeaponGObj)
STUB_FN(scpTriggerFloorAttr)
STUB_FN(stage_CheckAnimationFinish)
STUB_FN(stage_CheckAnimationFrame)
STUB_FN(stage_ContinueAnimation)
STUB_FN(stage_SetAnimation)
STUB_FN(stage_SetLoopFlag)
STUB_FN(test_CURRENTROOT)
