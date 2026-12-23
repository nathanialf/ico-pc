/*
 * port/game/stage_tool_keep.h
 *
 * Keep stage settings between areas ([developer] keep_stage_settings,
 * options.h; Options > Developer; GAME_FEATURES.md "Keep stage settings").
 *
 * The Debug menu's Stage Setting tools (Light Tool, Shadow Tool, Fog Tool,
 * Film Noise 1 to 4, Other Settings, and Load Settings) edit one record,
 * GlobalStageSetting (ico2/common/src/main.c), which every area load writes
 * again: InitStageLight (sceneManager.c), then the .ssb in the area's pack
 * (charFileManager.c ReadStageSettingFile).  With the option and developer
 * mode on, the values the player changed there are kept here and written
 * over the next area's own.
 *
 * Only the tools' own writes are kept.  debug_Menu runs a tool between
 * ico_debug_tool_gate (debug_menu_gate.c: ico_stage_tool_before, a copy of
 * the record) and the same pass's ico_mv_tick (model_viewer.c:
 * ico_stage_tool_after, the comparison); no script, object or thread of the
 * game runs between the two, so a room that sets its own post effect
 * (staticBlur.c SetStaticBlur) while a tool is open is not mistaken for the
 * player.  What the game writes outside that stretch becomes the area's own
 * value.  A kept value the game writes over in an area gives way there and
 * is back in the next one.
 *
 * A value put back to the area's own is no longer kept (a colour or a
 * direction within 1/1024 of it counts as put back: the tools add and
 * multiply floats, which do not come back to the bit).  A light's direction
 * is kept as one value, its three numbers together; every other number is
 * kept on its own.
 *
 * The title screen and the Extras model viewer keep their own record (the
 * viewer lights its models itself): the kept values go on from the next area.
 * The title's opening movie, which starts when the title is left alone, is a
 * film, not play recorded from a pad: no area is built for it, so nothing of
 * it reads the record.
 *
 * The words are the port's, in no save state (a new game global would change
 * the game data's layout).  After a state's exact load the area shows the
 * state's record and the kept values go on from the next area; a state that
 * loads its checkpoint loads the area as a door does.  Turning the option or
 * developer mode off forgets the kept values, as the end of the program does;
 * the area on the screen keeps its look until the next one loads.
 */
#ifndef ICO_PORT_GAME_STAGE_TOOL_KEEP_H
#define ICO_PORT_GAME_STAGE_TOOL_KEEP_H

/* The area's own settings are in the record (InitIcoMisc, after the area's
   pack and before fog_MakeFogClut): they are noted, then the kept values are
   written over them and the lights and the textures' filter word made again,
   as ReadStageSettingFile does after its write.  Everything else reads the
   record later in the load (the fog table, InitCamera's hand camera limits)
   or at each picture.  Logs what it wrote, or why it wrote nothing (the title,
   the model viewer, a film). */
void ico_stage_tool_stage_loaded(int stage);
/* A Stage Setting tool (or its list) runs next in this pass. */
void ico_stage_tool_before(void);
/* After debug_Menu, at every pass: the tool's changes are kept; with the
   option or developer mode off, the kept values are forgotten.  Logs a value
   when it becomes kept and when it is let go, not at each step. */
void ico_stage_tool_after(void);
/* A save state was restored (state_host.c settings_loaded): the record as it
   is becomes the area's own. */
void ico_stage_tool_state_loaded(void);

/* How many values are kept now (for the log and the tests). */
int ico_stage_tool_kept(void);
/* Field i of the record the tools edit: its member's name, offset and size in
   bytes; 0 past the last. */
int ico_stage_tool_field(int i, const char **name, int *offset, int *size);

#endif /* ICO_PORT_GAME_STAGE_TOOL_KEEP_H */
