/*
 * port/include/ico_yay.h
 *
 * YAY: a short opening scene on the ending's beach (stage 39, st27a),
 * started from the title's YAY row (above New Game), or straight from boot
 * (YAY_AUTOSTART in yay_live.c, or ICO_YAY_AUTOSTART=1).  It opens on the
 * pair eating a watermelon together on the sand, as the PAL secret ending
 * has them, and runs on unbroken: they get up, the camera eases from the
 * take's last view to the follow camera, and Ico is the player's.  Once he
 * takes her hand the camera pulls out, calm music plays, and the pair run
 * hand in hand along the beach.  (The opening forest, st26a_near, joined on
 * at the west end with its trail and scene editor, is stashed behind
 * YAY_FOREST in yay_live.c.)  Circle toggles cinematic bars; Triangle at
 * any time tilts the camera to the sky and fades to white.
 * Start > End Game goes back to the title, the game's state put back as
 * Extras > Credits and Unused content put it back.
 *
 * The engine is the program's (port/game/yay_live.c); Settings reaches it
 * through ui_settings_set_yay_handler (port/ui/settings.h).
 */
#ifndef ICO_YAY_H
#define ICO_YAY_H

#ifdef __cplusplus
extern "C" {
#endif

/* the title's YAY press: the layout to switch to once the scene has
   started, or -1 (logged "yay: failed ...") */
int ico_yay_start(void);
/* the scene is running (from its start until the title is entered again) */
int ico_yay_active(void);

/* host_loop.c, before the game boots: Settings' handler */
void ico_yay_engine_install(void);
/* host_loop.c, once per vsync after the game's threads */
void ico_yay_host_poll(void);
/* StageManager.c's start_stage_Load_thread, as stage_no becomes `stage`:
   back at the title the game's state is put back */
void ico_yay_stage_enter(int stage);
/* icoMisc.c InitIcoMisc, right after the stage's pack: the bench's and the
   trees' members read from other packs into the beach */
void ico_yay_stage_loaded(int stage);
/* sceneManager.c's initSceneGObjRange: 1 when the YAY scene leaves the
   layout row out of the stage (the ending's cutscene cameras, scripts and
   watermelons on the beach), 0 otherwise */
int ico_yay_skip_scene_row(int stage, int label);
/* sceneManager.c InitSceneObjects, after the stage's own rows: rows outside
   the stage's range the YAY scene builds too (the trees' leaves); the count
   written to rows (at most max) */
int ico_yay_extra_scene_rows(int stage, int *rows, int max);
/* camera-root.c's SetCameraMatrix, on the game's camera tick: 1 when the
   YAY scene drives the camera, with in[0..2] the eye, in[4..6] the look-at
   (world space, +y down) and in[8] the field of view in degrees, as
   SetWSMatrix takes them; 0 leaves the game's camera alone */
int ico_yay_camera(float *in);
/* GsBase.c gsb_scissorOnDemo, each frame: the cinematic bars the YAY scene
   wants (Circle toggles them): 1 shown, 0 hidden, -1 when the scene is not
   running (the game's own rule) */
int ico_yay_bars_want(void);

/* motionOrientManager.c ExecMotionOrient, after each actor's motion, once a
   tick: Yorda's blink, over the face her motion has set */
void ico_yay_face(void *self);

/* clothAnimation.c getCloth4D_preProcess, for each cloth of an actor, once a
   tick: Yorda's hair.  rest is nx vectors of four, the way each column of the
   cloth is pulled, in the world; node the skeleton node it hangs from, tight
   nonzero for the hair over her forehead.  Returned: how much of the stage's
   wind the cloth takes, 1 all of it */
float ico_yay_hair(void *gobj, int node, int tight, float *rest, int nx);

/* the window's keys for the scene's shots, 1 when the scene took the press:
     '?'  (slash, shifted or not) during the watermelon: a view of the pair
          from the front eases in, and out again on the next press
     'n'  during the watermelon: cut to a close shot of Ico eating, and back
          on the next press
     'm'  the same, of Yorda watching him
     ','  the scripted run: once both are up Ico takes her hand and runs
          with her to the left of the picture by himself; pressed during the
          watermelon it waits for them to get up.  The next press, or the
          player's stick, stops it */
int ico_yay_key(int key);

/* s_init.c _soundSeDefPlay: 1 while the scene keeps every sound effect
   quiet (the beach's wind loops, footsteps, the cutscene's): its music is
   the only sound */
int ico_yay_mute_se(void);
/* boyact.c: 1 while the YAY scene runs, so sitting on its bench opens no
   save menu */
int ico_yay_no_save(void);
/* RegistPacket.c regHostMesh, per piece drawn: 1 when the YAY scene leaves
   this piece (mesh hash) of this display object out (the trail's forest's
   pieces between its camera and the pair), 0 otherwise */
int ico_yay_hide_mesh(const void *obj, unsigned long long hash);

/* The scene editor (opened from the pause menu while the scene runs: the
   Photo mode row reads "Edit scene" then; port/ui/photo_ui.c drives it with
   photo mode's free camera).  The scene's scenery is a pool of objects, each
   a copy of the opening forest's model showing all of it, all but its near
   side, its north ground pressed flat, or any one piece (a tree, a bush ...);
   the player places, turns, sizes, copies and deletes them, and the layout
   is saved to yay/layout.txt in the user folder, which the scene reads as it
   starts. */
int ico_yay_edit_available(void);
void ico_yay_edit_enter(void);
/* saves the layout */
void ico_yay_edit_exit(void);
/* 1 while a shoulder (L1, R1) is held: the sticks edit the object, so the
   camera stays */
int ico_yay_edit_grabbing(unsigned int held);
/* once a Main tick: the pad (photo_mode.h's bits, Left 0x8000), the camera's
   eye and its forward and right axes (world), the tick's seconds and the
   free camera's speed factor; 1 when Start asks to leave */
int ico_yay_edit_update(unsigned int held, unsigned int pressed, const unsigned char ana[4],
                        const float eye[3], const float fwd[3], const float right[3], float dt,
                        float speed);
/* the help panel's lines into lines (max of them, size bytes each): the
   count written */
int ico_yay_edit_hud(char *lines, int max, int size);

#ifdef __cplusplus
}
#endif

#endif /* ICO_YAY_H */
