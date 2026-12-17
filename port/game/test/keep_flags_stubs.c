/*
 * port/game/test/keep_flags_stubs.c
 *
 * keep_flags_test links ico2/common/src/layout_action.c whole for its
 * la_host_keep_words; these are the symbols that file names from the rest
 * of the game, as bare link-time stand-ins: the test calls none of them and
 * reads none of the data (la_host_keep_words reads only layout_action.c's
 * own tables and ico_region).  No game header is included, so the types
 * here are placeholders only.  A new call or variable in layout_action.c
 * that is defined elsewhere in the game needs a line here (the link of
 * keep_flags_test says which).
 */

#define STUB_FN(n)                                                                                 \
    void n(void);                                                                                  \
    void n(void) {}
#define STUB_DATA(n) long long n[64];

/* data */
STUB_DATA(IosMcPreviewInfo)
STUB_DATA(IosMcProductFile)
STUB_DATA(fadeStatus)
STUB_DATA(fbKeep)
STUB_DATA(gFlagGameClear)
STUB_DATA(gFlagSaveStage)
STUB_DATA(gameSysMainSaveBuff)
STUB_DATA(gameSysMemoryFuncList)
STUB_DATA(girlControlMode)
STUB_DATA(iosPadActRequestEnable)
STUB_DATA(iosPadConfCustom)
STUB_DATA(kanbanBootEnd)
STUB_DATA(lt_continue_selected)
STUB_DATA(lt_item_select_disable)
STUB_DATA(opTitleLogoMode)
STUB_DATA(optionControlType)
STUB_DATA(optionScreenMode)
STUB_DATA(pad)
STUB_DATA(scpBoyControlReadDisable)
STUB_DATA(seEnvForceClose)
STUB_DATA(stage_no)
STUB_DATA(systemStatus)
STUB_DATA(texLayout)
STUB_DATA(titleAdpcm)

/* functions */
STUB_FN(ACTGame_SetActors_Debug)
STUB_FN(AdpcmFadeCloseAll)
STUB_FN(AdpcmFreeAreaGet)
STUB_FN(AdpcmNotUseIopAreaFree)
STUB_FN(AdpcmPlay)
STUB_FN(CheckPoint)
STUB_FN(CopyIVector)
STUB_FN(ExecuteSEPackage)
STUB_FN(GetSaveSofaLayoutID)
STUB_FN(adpcmPauseRequest)
STUB_FN(debug_StdPrintfDummy)
STUB_FN(fightSoundClose)
STUB_FN(fightSoundPlayChk)
STUB_FN(fightSoundProcessRequestPause)
STUB_FN(fightSoundProcessRequestStart)
STUB_FN(fightSoundProcessRequestStatus)
STUB_FN(gamesysMemoryLoad)
STUB_FN(gflagChk)
STUB_FN(gflagInit)
STUB_FN(gflagOff)
STUB_FN(gflagOn)
STUB_FN(gif_EndPacket)
STUB_FN(gif_Line)
STUB_FN(gif_SetAlpha)
STUB_FN(gif_SetZTest)
STUB_FN(gif_SetZWrite)
STUB_FN(gif_Sprite)
STUB_FN(gif_StartPacketPri)
STUB_FN(ico_ach_slot_loaded)
STUB_FN(ico_ach_slot_saved)
STUB_FN(ico_diag_milestone)
/* port/game/difficulty.h: the sidecar's slot calls and the Continue twins'
   rule, for the hooks layout_action.c takes in v0.11.3 */
STUB_FN(ico_difficulty_finished)
STUB_FN(ico_difficulty_slot_finished)
STUB_FN(ico_difficulty_slot_loaded)
STUB_FN(ico_difficulty_slot_saved)
STUB_FN(ico_difficulty_sum_finished)
STUB_FN(ico_mirror_slot_loaded)
STUB_FN(ico_mirror_slot_saved)
STUB_FN(ico_new_game_plus_slot_loaded)
STUB_FN(ico_new_game_plus_slot_saved)
STUB_FN(ico_opt_hold_type_toggled)
STUB_FN(ico_opt_mirror_reset)
STUB_FN(ico_opt_output_toggled)
STUB_FN(ico_players_slot_loaded)
STUB_FN(ico_players_slot_saved)
STUB_FN(ico_rand)
STUB_FN(ico_unused_game_over)
/* port/game/unused_content.c's flag: no test room runs here */
int ico_unused_active(void);

int ico_unused_active(void)
{
    return 0;
}
STUB_FN(iosMcDelete)
STUB_FN(iosMcFormat)
STUB_FN(iosMcGetBlockSaveInfo)
STUB_FN(iosMcGetInfo)
STUB_FN(iosMcLoadGameBlock)
STUB_FN(iosMcLoadProductBlock)
STUB_FN(iosMcSaveGameBlock)
STUB_FN(iosMcSaveIconBlock)
STUB_FN(iosMcSaveProductBlock)
STUB_FN(iosMcSync)
STUB_FN(iosPadActStopAll)
STUB_FN(iosPadDisable)
STUB_FN(iosPadEnable)
STUB_FN(isysGObjActiveLink)
STUB_FN(lt_analog2Pad)
STUB_FN(lt_current_property_item)
STUB_FN(lt_default_mask_property)
STUB_FN(lt_ext_back_buttons)
STUB_FN(lt_fade_status)
STUB_FN(lt_link_layout)
STUB_FN(lt_mask_property)
STUB_FN(lt_set_item_select_func)
STUB_FN(sampleModeDemoEndTimeOut)
STUB_FN(sceCdReadClock)
STUB_FN(scpFadeIn)
STUB_FN(soundDataOpen)
STUB_FN(soundDataOpenSync)
STUB_FN(soundDataSegAllClose)
STUB_FN(soundOutputModeGet)
STUB_FN(soundOutputModeSet)
STUB_FN(soundSeDefPlay)
STUB_FN(soundSePlayModeStop)
STUB_FN(stage_SetAnimation)
STUB_FN(stage_SetLoopFlag)
STUB_FN(stgmgrForceSwitchWithFade)
STUB_FN(stgmgrNextStagePreLoadForceStageSet)
STUB_FN(ui_new_game_screen_enter)
STUB_FN(ui_new_game_screen_layout)
STUB_FN(ui_settings_entry_item)
STUB_FN(ui_settings_key_config_back)
STUB_FN(ui_settings_title_mask)
