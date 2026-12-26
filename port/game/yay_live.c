/*
 * port/game/yay_live.c
 *
 * The YAY scene's engine (ico_yay.h): the game's side, in the program only.
 *
 * The start follows Extras > Unused content's test rooms (unused_live.c
 * beginRoom): the game's state is kept (game_state_keep.c), the title
 * theme fades, and debug.c enters the stage the way its Stage Select does
 * (ico_host_enter_test_stage), with no walk in.  The beach's stageData row
 * asks for the boy (attrTop) but not the girl (flag0), so both records are
 * given the beach and their start here, as ACTGame_SetActors_Debug's rows
 * are given a stage (gamesysObjInfoPosNewStageSet takes world positions and
 * radians; +y is down in the world).  The ending's cutscene rows are left
 * out of the stage (ico_yay_skip_scene_row).
 *
 * The world's unit is the centimetre.  The beach's floor (st27a_p1..p3
 * collision) runs along x from -13464 to 18073, the waterline on the -z
 * side (about -1800 at the narrow west end, -6600 in the wide east part),
 * the land and cliffs on the +z side (about +1400), floor y -244..107.
 *
 * The beats (the poll, once per vsync):
 *   EAT     the opening: the pair eat their watermelon as the secret ending
 *           has them (the ending's own motions, camera and melons, at the
 *           beach's west end); at the take's end they get up where they sat
 *   INTRO   (no longer started) the camera flies in from over the sea to Ico
 *   WALK    the take's last view held as they rise, then eased over to a
 *           plain follow camera behind Ico on the land side
 *           (keys during EAT: "?" a view from the front, N and M cuts to close
 *           shots of Ico and of Yorda; "," at any time the scripted run: Ico
 *           takes her hand once they are up and runs with her along the beach)
 *   PULL    from the moment they hold hands (ACTGame_FLAG_TETSUNAGI) the
 *           camera pulls out over 2.5 s to the side, framing the pair's
 *           midpoint, and stays there (RUN and after)
 * The camera is computed on the game's own camera tick (SetCameraMatrix,
 * camera-root.c, through ico_yay_camera).
 *
 * Switches: YAY_FOREST (0) joins the opening forest on at the west end, with
 * its trail, lane assist and scene editor; YAY_AUTOSTART (1) starts the
 * scene from boot, the opening and title passed by (ICO_FORCE_SKIP_OPENING
 * in options.c skips the opening for the whole game).
 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h> /* mkdir: the layout's folder */

#include "ico_yay.h"
#include "../core/region.h" /* ico_region_cur, ico_region_stage */
#include "../input/input.h" /* ico_input_set_scene_pad: the scripted run */
#include "../render/modelpack.h" /* modelpack_set_stage: the slice, bitten */

#include "df_pack.h" /* port/data: the members the scene adds */
#include "game_state_keep.h"
#include "vfs.h"
#include "settings.h" /* the YAY handler, the title's state */
#include "photo_ui.h" /* the scene editor runs on photo mode's screen */
#include "host_config.h" /* ico_host_pref_dir */

#include "adpcm_init.h"
#include "charFileManager.h" /* ico_char_file_image, ico_char_coll_image */
#include <libvu0.h>
#include "fieldCollision.h" /* ClipWall: the bench's seat wall */
#include "gamesys.h"
#include "enemy_act.h" /* EnemyBattleWork: the couch wake counters */
#include "gobj.h"
#include "mail-add-data.h"
#include "matrixDrive.h"
#include "layout_texture.h"
#include "main.h" /* pad: the presses */
#include "s_init.h" /* SqEntry: the title theme's stream */
#include "typedef.h"
#include "DisplayP2O.h" /* PObjMorph: her smile */

/* the game's side, declared here as the callers in the game do */
extern int stage_no;
extern int systemStatus[];
extern struct SqEntry *titleAdpcm; /* op.c */
extern unsigned int ico_host_main_ticks(void);
extern int RequestStageChangeSimple(int no, float speed, float wait, unsigned char r,
                                    unsigned char gr, unsigned char b);
extern GObj *boyGObj;                              /* main.c */
extern GObj *girlGObj;                             /* main.c */
extern void GetRootPosition(void *pos, GObj *obj); /* geometryManager.c */
extern int GetSkeltonFocusNode(GObj *self, int focus); /* motionManager2.c */
extern void SetDirectRootPosition(GObj *self, void *v); /* geometryManager.c */
extern void SetMotionDirection(GObj *self, float *dir); /* motionManager2.c */
extern void ico_host_enter_test_stage(int stage);  /* debug.c */
extern void ico_host_skip_entry_walk(void);        /* debug.c */
extern int iosOmSendMail(GObj *g, int type, void *arg); /* obj_manager.c */
extern unsigned char ACTGame_FLAG_TETSUNAGI(void);      /* act-game.c */
extern void scpPlayStart(GObj *self);                   /* script.c */
extern void scpPlayEnd(GObj *self);                     /* script.c */
extern void scpPlayMot(GObj *self, int mot);            /* script.c */
extern int scpBoyControlReadDisable;                    /* script.c */
extern void stage_SetAnimation(int key, int mode, int frame);        /* StageAnimation.c */
extern int stage_CheckAnimationFrame(int key, int frame, int reset); /* StageAnimation.c */
extern void scpFadeOut(float speed, int r, int g, int b); /* script.c */
extern void scpFadeIn(float speed);                       /* script.c */
extern int scpFadeChk(void);                              /* script.c */
extern int bga_GetCameraMatrix(void *p);                  /* BgAnimation.c: the take's view */
extern float bga_GetZoom(void);                           /* BgAnimation.c */
extern void scpAdpcmPlayRequestFunc(int kind, struct SqEntry **id, int ch, int loopNum,
                                    int play); /* script.c */

#define TITLE_STAGE (ico_region_cur()->stage_title)
#define LAYOUT_NONE (ico_region_cur()->layout_scene)
/* the boy's and the girl's object records (unused_live.c) */
#define BOY_LABEL (ico_region_cur()->credits_boy_label)
#define BOY_KIND 1
#define GIRL_LABEL (ico_region_cur()->girl_label)
#define GIRL_KIND 2

/* Switches (hard-coded):
   YAY_FOREST     1 joins the opening's forest on at the beach's west end
                  (its trail, collision, placed scenery and the scene editor,
                  the trees' camera); 0 leaves the scene on the beach alone
   YAY_AUTOSTART  1 starts the scene by itself as soon as the title is up
                  (every run: the program is a YAY player); 0 only with
                  ICO_YAY_AUTOSTART=1 */
#define YAY_FOREST 0
#define YAY_AUTOSTART 1

/* the European disc's beach (st27a (BEACH)) */
#define PAL_BEACH_STAGE 39

/* Main ticks the stage change may take before it counts as failed
   (unused_live.c's bounds) */
#define REACH_TICKS 1500
#define REACH_LIMIT 4500
#define RETURN_TICKS 1500
/* the positions logged every LOG_STEP Main ticks */
#define LOG_STEP 25u

/* the scene's one sound: the title's calm theme (PAL stream 56), looped
   (loopNum 0) from the scene's start; the beach's sea (88) and every sound
   effect stay quiet (ico_yay_mute_se) */
#define STREAM_MUSIC 56

/* the girl's sitting on the sand: the European disc's motions GIRL
   SIT3LOOP (596) and GIRL SIT3END (598), static motions every stage has,
   played as the scripts play hers (scpPlayStart, scpPlayMot, scpPlayEnd) */
#define GIRL_MOT_SITLOOP 596
#define GIRL_MOT_SITEND 598

/* The secret ending's watermelon (end.c actSt27aEndDemo, the European
   disc's second part, the one after Ico brings Yorda a watermelon): the
   beach's d15_c17melon_cam camera (stage animation 869, row 2278) and
   eat_watermelon's melon halves (198, row 2264) played with Ico's motion
   473 and Yorda's 833; the ending fades out at the camera's frame 390 */
#define EAT_CAM_ANIM 869
#define EAT_MELON_ANIM 198
#define EAT_ROW_MELON 2264
#define EAT_ROW_CAM 2278
#define BOY_MOT_EAT 473
#define GIRL_MOT_EAT 833
#define EAT_END_FRAME 390
#define EAT_TIMEOUT 40.0

/* she gets up when Ico comes this near (cm) */
#define GIRL_STAND_DIST 300.0f

enum { PH_IDLE, PH_SWITCHING, PH_PLAYING, PH_RETURNING };
enum { B_INTRO, B_WALK, B_PULL, B_OUTRO, B_EAT };
static const char *const kBeatName[] = {"intro", "walk", "pull out", "outro", "eat"};

static int s_phase = PH_IDLE;
static int s_stage = -1;
static IcoGameKeep s_kept;
static unsigned int s_startTick;
static unsigned int s_upTick;
static unsigned int s_returnTick;
static unsigned int s_nextLog;

static int s_beat = B_INTRO;
static double s_beatStart; /* seconds since the beach came up */
/* her sit: 0 not yet, 1 sitting (scripted), 2 getting up, 3 hers again */
static int s_girlSat;
/* the watermelon: 0 not yet, 1 eating, 2 getting up, 3 over */
static int s_eat;
static int s_handoff; /* 1 while the walk camera takes over from the take */
/* the "?" close-up: 0 off, 1 easing in (or held), 2 easing back out */
static int s_close;
static volatile int s_closePresses; /* the window's presses, taken on the camera tick */
/* the N and M shots (kShots below; 0 none), and the one the window asked for
   (-1 none) */
static int s_shot;
static volatile int s_shotAsked = -1;
/* the scripted run (","): 0 off, 1 on (waiting for them to be up, then on) */
static volatile int s_run;
static double s_runTookAt; /* since when he has her hand (< 0: he has not) */
static double s_runGrabAt; /* since when he has been reaching for it (< 0) */
static double s_closeAt;
static float s_closeEye[3], s_closeTgt[3], s_closeFov; /* where its ease starts */
static float s_lastEye[3], s_lastTgt[3], s_lastFov = 50.0f; /* the camera last on screen */
#define HANDOFF_HOLD 1.2f  /* s the take's last view is held as they rise */
#define HANDOFF_BLEND 2.6f /* s it then eases over to the follow camera */
static float s_cutEye[3], s_cutTgt[3], s_cutFov = 50.0f;
/* not before this scene time does she get up (the watermelon's fade-in) */
static double s_girlStandAfter;
static double s_girlStandAt;
static struct SqEntry *s_music;
static int s_bars;           /* the cinematic bars (Circle) */
static int s_outroFaded;     /* the fade to white asked */
static unsigned s_lastPadTick; /* the Main tick whose presses were read */
static int s_benchDone;
static int s_musicAsked;

/* the camera's own state (game thread) */
static int s_camLive;
static float s_eye[3], s_tgt[3];
static float s_pullEye[3], s_pullTgt[3]; /* where the pull-out started */
static float s_anchor[3];                /* the dolly track's point on the pair */
static float s_runCam;                   /* how far down at the run's framing, 0 .. 1 */
static float s_fovNow = 50.0f;            /* the lens of the last shot */

/* --- the beach's places (world space, cm) -------------------------------- */

/* the boy in the open middle of the beach; the girl about 17 m west by the
   water.  They run west from her (screen left to right with the camera on
   the land side).  y a little above the floor (more negative is up). */
static const float kBoyPos[3] = {1600.0f, -120.0f, -1200.0f};
static const float kGirlPos[3] = {0.0f, -110.0f, -1300.0f};
/* yaw in degrees (the setter takes radians) */
static const float kBoyYaw = 90.0f;
static const float kGirlYaw = 0.0f;

/* the camera's framings, offsets from what it looks at (cm; -y is up) */
/* the intro orbits Ico: from high over the sea behind him round to a close
   shot from the land side (yaw from +z toward +x, pitch above the level,
   distance in cm), the look-at on him all the way */
#define INTRO_SECONDS 4.5f
#define INTRO_YAW_FAR 150.0f
#define INTRO_YAW_NEAR 30.0f
#define INTRO_PITCH_FAR 28.0f
#define INTRO_PITCH_NEAR 14.0f
#define INTRO_DIST_FAR 3400.0f
#define INTRO_DIST_NEAR 430.0f
static const float kWalkEye[3] = {550.0f, -260.0f, 450.0f};
static const float kLookHeight = -95.0f;   /* chest height above the root */
#define PULL_SECONDS 2.5f
/* the pull-out's framing on the beach, 11 m off: further out the eye would
   sit inside the beach's cliff, which runs along z 200..300 */
static const float kPullEye[3] = {0.0f, -420.0f, 1100.0f};
/* the scripted run's: it goes along with them the same way, but down at their
   own height, level and side-on, and closer in, the sea's edge behind them */
static const float kRunEye[3] = {0.0f, 0.0f, 520.0f};
static const float kRunLook[3] = {0.0f, 14.0f, 0.0f}; /* what it looks at, from between them */
#define RUN_FOV 58.0f
#define RUN_LEAD 65.0f    /* cm of room ahead of them */
#define RUN_FOLLOW 9.0f   /* 1/s: closer in, it has to keep up better */
#define RUN_EASE 2.6f     /* s down to it as they set off, and back after */
/* into the trees the camera comes down and in, a low side-on chase: 2.3 m
   above the pair's chests and 9.6 m off, eased from the beach's framing as they
   cross FOREST_BLEND_X0..X1.  The shot (eye and look-at together, so it never
   turns) leads them by FOREST_LEAD, the pair left of centre running into
   the forest.  The pieces of the forest that stand between this camera and
   the pair are left out (kHiddenForest) */
static const float kForestEye[3] = {0.0f, -230.0f, 960.0f};
#define FOREST_LEAD 150.0f
#define FOREST_BLEND_X0 -300.0f
#define FOREST_BLEND_X1 -1300.0f
#define CAM_FOV 50.0f
/* the chase's a little narrower lens */
#define FOREST_FOV 48.0f
/* the outro (Triangle): the look-at rises to the sky over OUTRO_SECONDS
   while the eye lifts a little; the fade to white starts OUTRO_FADE_AT in */
#define OUTRO_SECONDS 3.5f
#define OUTRO_FADE_AT 1.2f
static const float kOutroLift[3] = {0.0f, -2600.0f, -1800.0f};
static const float kOutroEyeLift[3] = {0.0f, -250.0f, 150.0f};

/* the pad's buttons (port/input/pad_script.h ICO_PAD_*) */
#define PAD_TRIANGLE 0x0010
#define PAD_CIRCLE 0x0020

int ico_yay_active(void)
{
    return s_phase != PH_IDLE;
}

int ico_yay_mute_se(void)
{
    /* the music alone: no sound effect plays while the scene is on the beach */
    return s_phase != PH_IDLE && stage_no == PAL_BEACH_STAGE;
}

/* --- the layout rows left out -------------------------------------------- */

/* The beach's layout rows the scene leaves out (the European disc's labels,
   stageData[39] labelTop 2249 .. labelEnd 2302): the watermelons (2256 to
   2263) and the ending's demo rows: eat_watermelon and the two melon breaks
   (2264 to 2266), the d15_c7 .. d15_c17 cutscene cameras with actEndDemo14
   and actSt27aEnd (2267 to 2278), which move the boy to the boat, the
   boat's d15_c11a animation (2280) and st27a_light (2300), the ending's
   light, which fades the beach to white.  Kept: the map pieces and their
   water collision, the sun glow, trees01, the four st27_tube waves
   (actSt27aWave), the sky, the sea backdrop and the splashes.

   The first of the left-out rows carry the scene's own objects instead
   (kObjs: the bench and the trees), written over the table's rows as the
   scene starts and put back as it ends; the stage builds them as it builds
   its map pieces (kind 7, from the map piece row 2250's other words). */
#define SKIP_FIRST 2256
#define SKIP_LAST 2280
#define KEEP_IN_SKIP 2279
#define SKIP_LIGHT 2300
#define TEMPLATE_ROW 2250

/* the models the scene adds (model ids are the game's own: modelData) */
#define MDL_BENCH 160 /* obj_com05 isisofa.p2o, the stone save couch */
/* the sluice garden's trees (st06a): no collision is read for them, so
   they never stand in the run's way */
#define MDL_TREE 1602  /* tree/tree3.p2o */
#define MDL_TREE2 1600 /* tree/tree2_6a.p2o */
#define MDL_LEAFS 1601 /* tree/leafs_6a.p2o */

typedef struct YayObj {
    int mdl;
    float pos[3]; /* world, cm (+y down) */
    float yaw;    /* degrees */
    float scale;
    float scaleY; /* the height's own scale (0: scale) */
} YayObj;

/* the bench near the west end of the run (no longer placed) */
#define BENCH_X -2800.0f
#define BENCH_Y 85.0f
#define BENCH_Z -2650.0f
static const int s_benchInScene = 0;
/* the opening's forest patch (st26a_near, the riders' trail), turned so its
   trail runs on from the beach run (west, the screen's right), its south
   clearing on the sand at the run's line, its ground lifted 25 cm so it lies
   over the sand everywhere they overlap (the sand rises at most 20 cm over
   the forest's ground there; the forest climbs 4 m to its north end).  pos is
   where the model's origin goes (world), yaw its turn */
#define MDL_FOREST 1001
#define FOREST_YAW 90.0f
static const YayObj kTrail = {MDL_FOREST, {-29650.0f, -45.0f, -750.0f}, FOREST_YAW, 1.0f, 0.0f};

/* The scenery the scene starts with when the player has saved none of their
   own (yay/layout.txt, the scene editor's file):
   the backdrop, so from the chase camera trees stand behind the trail where
   the sea was: the same forest again 11 m and 18 m toward the sea (their
   grounds meet the trail's, a little under it, their pieces on the camera's
   side left out) and 30 m (its tall misty trees whole), and all three once
   more 39 m on past the trail's end; then the carpets: the forest's north
   ground (CARPET_PIECE) pressed flat, laid over the sand that still showed
   through, each between the forest's ground around it and the sand (flat.py) */
static const YayObj kDefaultObjs[] = {
    {MDL_FOREST, {-29650.0f, -40.0f, -1900.0f}, FOREST_YAW, 1.0f, 0.0f},
    {MDL_FOREST, {-29650.0f, -35.0f, -2600.0f}, FOREST_YAW, 1.0f, 0.0f},
    {MDL_FOREST, {-29650.0f, -45.0f, -3750.0f}, FOREST_YAW, 1.0f, 0.0f},
    {MDL_FOREST, {-33550.0f, -40.0f, -1900.0f}, FOREST_YAW, 1.0f, 0.0f},
    {MDL_FOREST, {-33550.0f, -35.0f, -2600.0f}, FOREST_YAW, 1.0f, 0.0f},
    {MDL_FOREST, {-33550.0f, -45.0f, -3750.0f}, FOREST_YAW, 1.0f, 0.0f},
    {MDL_FOREST, {-28530.0f, -39.0f, -1257.0f}, FOREST_YAW, 1.0f, 0.05f},
    {MDL_FOREST, {-30630.0f, -61.0f, -1257.0f}, FOREST_YAW, 1.0f, 0.05f},
    {MDL_FOREST, {-30630.0f, -119.0f, -3057.0f}, FOREST_YAW, 1.0f, 0.05f},
    {MDL_FOREST, {-12752.0f, -120.0f, -183.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-13592.0f, -131.0f, -183.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-14432.0f, -178.0f, -183.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-15272.0f, -205.0f, -183.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-16112.0f, -248.0f, -183.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-13172.0f, -119.0f, -183.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-14012.0f, -124.0f, -253.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-14852.0f, -183.0f, -253.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-15692.0f, -228.0f, -253.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-16532.0f, -262.0f, -253.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-12902.0f, -45.0f, -803.0f}, FOREST_YAW, 0.4f, 0.05f},
    {MDL_FOREST, {-32430.0f, -85.0f, -457.0f}, FOREST_YAW, 1.0f, 0.05f},
};
/* what each default object is, as the palette names it */
enum { PAL_FOREST = 0, PAL_BACKDROP = 1, PAL_FLATGRASS = 2 };
static const int kDefaultPal[] = {PAL_BACKDROP,  PAL_BACKDROP,  PAL_FOREST,    PAL_BACKDROP,
                                  PAL_BACKDROP,  PAL_FOREST,    PAL_FLATGRASS, PAL_FLATGRASS,
                                  PAL_FLATGRASS, PAL_FLATGRASS, PAL_FLATGRASS, PAL_FLATGRASS,
                                  PAL_FLATGRASS, PAL_FLATGRASS, PAL_FLATGRASS, PAL_FLATGRASS,
                                  PAL_FLATGRASS, PAL_FLATGRASS, PAL_FLATGRASS, PAL_FLATGRASS,
                                  PAL_FLATGRASS};
#define N_DEFAULT ((int)(sizeof(kDefaultObjs) / sizeof(kDefaultObjs[0])))
_Static_assert(sizeof(kDefaultPal) / sizeof(kDefaultPal[0]) == (size_t)N_DEFAULT,
               "a palette entry per default object");
/* the flat grass's piece: the forest's north ground */
#define CARPET_PIECE 0x5c0c8644f77da219ULL

/* --- the scene editor's palette and objects ------------------------------ */

/* What an object can be: the whole forest, the forest as a backdrop (its
   pieces on the chase camera's side left out), the flat grass (the north
   ground pressed flat), or any one piece of the forest.  hash 0 and 1 name
   the first two; base is the point the object is placed by (model space);
   defScaleY the height scale a new one gets (0: its size). */
typedef struct PalEntry {
    const char *name;
    unsigned long long hash;
    float base[3];
    float defScaleY;
} PalEntry;
#define PAL_HASH_FOREST 0ULL
#define PAL_HASH_BACKDROP 1ULL
static const PalEntry kPalette[] = {
    {"Whole forest", PAL_HASH_FOREST, {0.0f, 0.0f, 0.0f}, 0.0f},
    {"Forest backdrop (no near side)", PAL_HASH_BACKDROP, {0.0f, 0.0f, 0.0f}, 0.0f},
    {"Flat grass ground", CARPET_PIECE, {646.5f, -23.0f, 25078.5f}, 0.05f},
#include "yay_palette.inc"
};
#define N_PALETTE ((int)(sizeof(kPalette) / sizeof(kPalette[0])))

/* The scene's objects: 0 the trail (fixed: walked on), then the pool the
   editor fills, POOL objects in all, each a copy of the forest model showing
   what its palette entry names (pal -1: an empty slot, nothing shown) at p
   (where its base point stands, world), turned yaw degrees, sized s (and its
   height sy) */
#define POOL 48
typedef struct EdObj {
    int pal;
    float p[3];
    float yaw, s, sy;
} EdObj;
static EdObj s_ed[POOL];

/* an object's world matrix (the rows a model's node matrices hold: x, y, z
   axes and the translation, row-vector convention, as the forest's own at
   yaw 90: x -> (0, 0, -1), z -> (1, 0, 0)) */
static void edMatrix(const EdObj *o, float m[16])
{
    const float a = o->yaw * 0.017453292f, c = cosf(a), sn = sinf(a);
    const float s = o->s, sy = o->sy != 0.0f ? o->sy : o->s;
    const float *b = o->pal >= 0 ? kPalette[o->pal].base : kPalette[0].base;
    memset(m, 0, 16 * sizeof(float));
    m[0] = s * c;
    m[2] = -s * sn;
    m[5] = sy;
    m[8] = s * sn;
    m[10] = s * c;
    m[15] = 1.0f;
    /* the base point lands on p */
    m[12] = o->p[0] - (b[0] * m[0] + b[1] * m[4] + b[2] * m[8]);
    m[13] = o->p[1] - (b[0] * m[1] + b[1] * m[5] + b[2] * m[9]);
    m[14] = o->p[2] - (b[0] * m[2] + b[1] * m[6] + b[2] * m[10]);
}

/* the default scenery into the pool (slot 0 the trail; the rest empty) */
static void edDefaults(void)
{
    memset(s_ed, 0, sizeof(s_ed));
    for (int n = 0; n < POOL; n++) {
        s_ed[n].pal = -1;
        s_ed[n].s = s_ed[n].sy = 1.0f;
        s_ed[n].yaw = FOREST_YAW;
    }
    for (int k = 0; k < N_DEFAULT && k + 1 < POOL; k++) {
        EdObj *o = &s_ed[k + 1];
        const YayObj *d = &kDefaultObjs[k];
        o->pal = kDefaultPal[k];
        o->yaw = d->yaw;
        o->s = d->scale;
        o->sy = d->scaleY != 0.0f ? d->scaleY : d->scale;
        /* the default's pos is the model's origin: the base point's place */
        const float *b = kPalette[o->pal].base;
        EdObj t = *o;
        memset(t.p, 0, sizeof(t.p));
        float m[16];
        edMatrix(&t, m);
        /* m maps the base to 0: the origin lands at -(R b); so p = pos + R b */
        o->p[0] = d->pos[0] - m[12];
        o->p[1] = d->pos[1] - m[13];
        o->p[2] = d->pos[2] - m[14];
        (void)b;
    }
}

/* --- the layout file (yay/layout.txt in the user folder) ----------------- */

static void layoutPath(char *buf, size_t size)
{
    char dir[400];
    if (ico_host_pref_dir(dir, sizeof(dir)) != 0) {
        dir[0] = '.';
        dir[1] = 0;
    }
    snprintf(buf, size, "%s/yay/layout.txt", dir);
}

static int palByKey(const char *key)
{
    if (strcmp(key, "forest") == 0) {
        return PAL_FOREST;
    }
    if (strcmp(key, "backdrop") == 0) {
        return PAL_BACKDROP;
    }
    if (strcmp(key, "flatgrass") == 0) {
        return PAL_FLATGRASS;
    }
    if (strncmp(key, "piece:", 6) == 0) {
        const unsigned long long h = strtoull(key + 6, NULL, 16);
        for (int i = PAL_FLATGRASS + 1; i < N_PALETTE; i++) {
            if (kPalette[i].hash == h) {
                return i;
            }
        }
    }
    return -1;
}

static void palKey(int pal, char *buf, size_t size)
{
    if (pal == PAL_FOREST) {
        snprintf(buf, size, "forest");
    } else if (pal == PAL_BACKDROP) {
        snprintf(buf, size, "backdrop");
    } else if (pal == PAL_FLATGRASS) {
        snprintf(buf, size, "flatgrass");
    } else {
        snprintf(buf, size, "piece:%016llx", kPalette[pal].hash);
    }
}

/* the player's layout over the pool, or the defaults when there is none:
   1 when the file was read */
static int edLoad(void)
{
    edDefaults();
    char path[512];
    layoutPath(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "yay: no layout of the player's (%s): the scene's own\n", path);
        return 0;
    }
    for (int n = 1; n < POOL; n++) {
        s_ed[n].pal = -1;
    }
    char line[256];
    int n = 1, bad = 0;
    while (fgets(line, sizeof(line), f) != NULL && n < POOL) {
        char key[64];
        EdObj o;
        if (line[0] == '#' || line[0] == '\n') {
            continue;
        }
        if (sscanf(line, "%63s %f %f %f %f %f %f", key, &o.p[0], &o.p[1], &o.p[2], &o.yaw, &o.s,
                   &o.sy) != 7 ||
            (o.pal = palByKey(key)) < 0) {
            bad++;
            continue;
        }
        s_ed[n++] = o;
    }
    fclose(f);
    fprintf(stderr, "yay: the player's layout read: %d objects (%d lines not understood)\n", n - 1,
            bad);
    return 1;
}

static int edSave(void)
{
    char path[512], dir[512];
    layoutPath(path, sizeof(path));
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = 0;
    }
    mkdir(dir, 0755);
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        fprintf(stderr, "yay: the layout could not be written (%s)\n", path);
        return 0;
    }
    fprintf(f, "# YAY scene layout (the scene editor's: Start > Edit scene in the scene)\n"
               "# what  x  y  z (cm, +y down)  turn (degrees)  size  height\n"
               "# what: forest, backdrop, flatgrass or piece:<hash>\n");
    int count = 0;
    for (int n = 1; n < POOL; n++) {
        const EdObj *o = &s_ed[n];
        if (o->pal < 0) {
            continue;
        }
        char key[48];
        palKey(o->pal, key, sizeof(key));
        fprintf(f, "%s %.1f %.1f %.1f %.1f %.3f %.3f   # %s\n", key, o->p[0], o->p[1], o->p[2],
                o->yaw, o->s, o->sy, kPalette[o->pal].name);
        count++;
    }
    fclose(f);
    fprintf(stderr, "yay: the layout saved: %d objects (%s)\n", count, path);
    return 1;
}

/* the members read from other packs as the beach loads (textures first) */
static const char *const kMembers[] = {
    "object/sdf/st26a/model/st26a_near.p2o",
};
/* and every texture of the forest's folder (object/sdf/st26a/...tm2), found
   in DATA.DF's member index; the forest's walkable ground is a collision file
   made from the forest's own floor (yay/forest.cl in the user folder, the
   player's disc's geometry, so never in the program) */
#define FOREST_TEX_PREFIX "object/sdf/st26a/"
#define FOREST_COLL_NAME "yay/forest.cl"
static char s_savedCollPath[64];

/* the objects past the eighth, in rows of two development stages the scene
   never reaches (03t4demo's 2585 to 2590, 2599 and 2607 to 2624, itou_st03t's
   3578 to 3581 and 3584 to 3594: no stage animation; sceneManager.c takes at
   most 64), built after the stage's own rows (sceneManager.c,
   ico_yay_extra_scene_rows) and put back as the scene ends */
static const int kExtraRows[] = {2585, 2586, 2587, 2588, 2589, 2590, 2599, 2607, 2608, 2609,
                                 2610, 2611, 2612, 2613, 2614, 2615, 2616, 2617, 2618, 2619,
                                 2620, 2621, 2622, 2623, 2624, 3578, 3579, 3580, 3581, 3584,
                                 3585, 3586, 3587, 3588, 3589, 3590, 3591, 3592, 3593, 3594};
#define N_EXTRA ((int)(sizeof(kExtraRows) / sizeof(kExtraRows[0])))
_Static_assert(POOL <= 8 + N_EXTRA, "the pool takes the watermelons' eight rows and kExtraRows");

static GenGeo s_savedRows[POOL];
static int s_rowsWritten;

static int europeanDisc(void)
{
    const char *id = ico_region_cur()->disc_id;
    return id != NULL && strcmp(id, "SCES-50760") == 0;
}

/* the rows the scene's objects take: the eight watermelons' (2256 to 2263),
   which name no stage animation.  The demo rows after them must stay as the
   table has them: the pack loader registers each stage animation file the
   pack holds against the rows that name it (StageAnimation.c
   stage_ApplyData asserts on a file no row names) */
#define SLOT_ROWS 8
static int slotRow(int n)
{
    return n >= 0 && n < SLOT_ROWS ? SKIP_FIRST + n
           : n >= SLOT_ROWS && n < SLOT_ROWS + N_EXTRA ? kExtraRows[n - SLOT_ROWS]
                                                       : -1;
}

static void writeRows(void)
{
    if (!YAY_FOREST || s_rowsWritten) {
        return;
    }
    for (int n = 0; n < POOL; n++) {
        const int row = slotRow(n);
        GenGeo *g = &objLayout[row];
        s_savedRows[n] = *g;
        *g = objLayout[TEMPLATE_ROW];
        g->mdl = MDL_FOREST;
        /* where the object starts: the trail's place, or the pool object's
           (its matrix is written again every tick: ico_yay_host_poll) */
        float pos[3] = {kTrail.pos[0], kTrail.pos[1], kTrail.pos[2]};
        float yaw = kTrail.yaw, sc = 1.0f, scy = 1.0f;
        if (n > 0 && s_ed[n].pal >= 0) {
            float m[16];
            edMatrix(&s_ed[n], m);
            pos[0] = m[12];
            pos[1] = m[13];
            pos[2] = m[14];
            yaw = s_ed[n].yaw;
            sc = s_ed[n].s;
            scy = s_ed[n].sy;
        }
        for (int k = 0; k < 3; k++) {
            g->scale[k] = sc;
            g->pos[k] = 0.0f - pos[k]; /* the table stores positions negated */
        }
        g->scale[1] = scy;
        g->rot[0] = g->rot[2] = 0.0f;
        g->rot[1] = yaw;
        g->proc = 0;
        g->outGObj = 0;
        g->action = 0;
        g->parent = 0;
        g->kind = 7; /* a map piece (SOBJ) */
    }
    /* the forest's model names the generated collision while the scene runs */
    memcpy(s_savedCollPath, modelData[MDL_FOREST].collPath, sizeof(s_savedCollPath));
    snprintf(modelData[MDL_FOREST].collPath, sizeof(modelData[MDL_FOREST].collPath), "%s",
             FOREST_COLL_NAME);
    s_rowsWritten = 1;
}

static void restoreRows(void)
{
    if (!s_rowsWritten) {
        return;
    }
    for (int n = 0; n < POOL; n++) {
        objLayout[slotRow(n)] = s_savedRows[n];
    }
    memcpy(modelData[MDL_FOREST].collPath, s_savedCollPath, sizeof(s_savedCollPath));
    s_rowsWritten = 0;
}

int ico_yay_skip_scene_row(int stage, int label)
{
    if (s_phase == PH_IDLE || stage != s_stage || !europeanDisc()) {
        return 0;
    }
    if (label == SKIP_LIGHT) {
        return 1;
    }
    if (label < SKIP_FIRST || label > SKIP_LAST || label == KEEP_IN_SKIP ||
        label == EAT_ROW_MELON || label == EAT_ROW_CAM) {
        return 0;
    }
    for (int n = 0; s_rowsWritten && n < POOL; n++) {
        if (slotRow(n) == label) {
            return 0; /* one of the scene's objects */
        }
    }
    return 1;
}

int ico_yay_extra_scene_rows(int stage, int *rows, int max)
{
    if (s_phase == PH_IDLE || stage != s_stage || !europeanDisc() || !s_rowsWritten) {
        return 0;
    }
    int n = 0;
    for (int k = SLOT_ROWS; k < POOL && n < max; k++) {
        rows[n++] = slotRow(k);
    }
    return n;
}

/* InitIcoMisc, right after the stage's pack: the bench's and the trees'
   members read from the packs that hold them (port/data/df_pack.h, as the
   model viewer reads the early title art) and registered as the pack
   loader registers its own (segment 1, the stage's: the next stage change
   clears them) */
void ico_yay_stage_loaded(int stage)
{
    if (!YAY_FOREST || s_phase == PH_IDLE || stage != s_stage) {
        return;
    }
    IcoVfs *vfs = ico_vfs_disc();
    /* the forest model read first (the look-up also builds the member index);
       then only the textures it names go in (the game's texture list holds
       200, the beach's own take most of them), then the model itself, which
       looks its textures up as it is registered */
    IcoDfMember mm;
    unsigned char *model = NULL;
    if (vfs != NULL && ico_df_find_member(vfs, kMembers[0], &mm) == 0) {
        model = malloc(mm.size);
        if (model != NULL && ico_df_read_member(vfs, &mm, model) != 0) {
            free(model);
            model = NULL;
        }
    }
    int tex = 0, ok = 0, bad = 0;
    const int nm = model != NULL ? ico_df_index_members() : 0;
    static const char *seen[256];
    int nseen = 0;
    for (int i = 0; i < nm; i++) {
        const char *name = ico_df_member_name(i);
        const size_t len = name != NULL ? strlen(name) : 0;
        if (len < 5 || strncmp(name, FOREST_TEX_PREFIX, strlen(FOREST_TEX_PREFIX)) != 0 ||
            strcmp(name + len - 4, ".tm2") != 0) {
            continue;
        }
        /* the texture's name without its folder and .tm2, as the model holds it */
        const char *base = strrchr(name, '/');
        base = base != NULL ? base + 1 : name;
        const size_t blen = strlen(base) - 4;
        int used = 0;
        for (size_t k = 0; !used && k + blen <= mm.size; k++) {
            used = memcmp(model + k, base, blen) == 0 &&
                   (k + blen == mm.size || model[k + blen] == '\0' || model[k + blen] == '.');
        }
        int dup = 0;
        for (int k = 0; k < nseen && !dup; k++) {
            dup = strcmp(seen[k], name) == 0;
        }
        if (!used || dup || nseen >= 256) {
            continue;
        }
        seen[nseen++] = name;
        IcoDfMember m;
        if (ico_df_member(i, &m) != 0) {
            continue;
        }
        void *buf = malloc(m.size);
        if (buf != NULL && ico_df_read_member(vfs, &m, buf) == 0 &&
            ico_char_file_image((char *)name, buf, (int)m.size, m.id, m.kind, 0, 1) >= 0) {
            tex++;
        }
        free(buf);
    }
    if (model != NULL) {
        if (ico_char_file_image((char *)kMembers[0], model, (int)mm.size, mm.id, mm.kind, 0, 1) >= 0) {
            ok++;
        } else {
            bad++;
        }
        free(model);
    } else {
        fprintf(stderr, "yay: member %s not read\n", kMembers[0]);
        bad++;
    }
    /* the forest's ground */
    char path[1200], dir[1024];
    int coll = -9;
    if (ico_host_pref_dir(dir, sizeof(dir)) == 0) {
        snprintf(path, sizeof(path), "%s/%s", dir, FOREST_COLL_NAME);
        FILE *f = fopen(path, "rb");
        if (f != NULL) {
            fseek(f, 0, SEEK_END);
            const long size = ftell(f);
            fseek(f, 0, SEEK_SET);
            void *buf = size > 0 ? malloc((size_t)size) : NULL;
            if (buf != NULL && fread(buf, 1, (size_t)size, f) == (size_t)size) {
                coll = ico_char_coll_image(modelData[MDL_FOREST].collPath, buf, (int)size, 1);
            }
            free(buf);
            fclose(f);
        }
    }
    fprintf(stderr, "yay: %d members and %d forest textures added to the beach (%d not); the "
                    "forest's ground: %s\n",
            ok, tex, bad, coll == 0 ? "loaded" : (coll == -9 ? "no file" : "refused"));
}

/* --- time ---------------------------------------------------------------- */

/* the seconds a Main tick lasts (unused_live.c secondsSinceStart's rule) */
static double tickSeconds(void)
{
    const int fields = systemStatus[1] > 0 ? systemStatus[1] : 2;
    return fields * (systemStatus[0] ? 20.0 : 1001.0 / 60.0) / 1000.0;
}

static double sceneSeconds(void)
{
    return (ico_host_main_ticks() - s_upTick) * tickSeconds();
}

static void setBeat(int beat)
{
    s_beat = beat;
    s_beatStart = sceneSeconds();
    fprintf(stderr, "yay: beat %s at %.1f s\n", kBeatName[beat], s_beatStart);
}

/* --- the camera ---------------------------------------------------------- */

static float smooth01(float t)
{
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

static void lerp3(float *o, const float *a, const float *b, float t)
{
    for (int k = 0; k < 3; k++) {
        o[k] = a[k] + (b[k] - a[k]) * t;
    }
}

static void add3(float *o, const float *a, const float *b)
{
    for (int k = 0; k < 3; k++) {
        o[k] = a[k] + b[k];
    }
}

/* moves cur toward want by a frame of an exponential follow at rate per
   second (frame-rate independent) */
static void follow3(float *cur, const float *want, float rate, float dt)
{
    const float a = 1.0f - expf(-rate * dt);
    for (int k = 0; k < 3; k++) {
        cur[k] += (want[k] - cur[k]) * a;
    }
}

static void rootOf(GObj *g, float *out)
{
    float p[4] = {0};
    GetRootPosition(p, g);
    out[0] = p[0];
    out[1] = p[1];
    out[2] = p[2];
}

/* The "?" close-up of the watermelon: from the side the pair face (the
   sea, -z), low and near, their heads framed; it eases in from the camera on
   screen and, on the next press, back out to the take's (followed as it
   moves) before the take has the camera again */
#define CLOSE_EASE 1.8f    /* s in, and s out */
#define CLOSE_DIST 800.0f  /* cm from the pair's heads */
#define CLOSE_RISE 140.0f  /* cm the eye sits above them */
#define CLOSE_HEAD -30.0f  /* the heads, above the roots (hunched over the melon) */
#define CLOSE_FOV 42.0f
static const float kCloseFront[3] = {0.0f, 0.0f, -1.0f}; /* the way they face */

/* The cutaways: a cut to a close shot held on one of the pair's heads, and a
   cut back.  The eye and the look-at are offsets from the head (world, cm,
   +y down): they face the sea (-z), Ico on the +x side of Yorda */
#define HEAD_FOCUS 35 /* GetSkeltonFocusNode's head */
#define SHOT_FOLLOW 3.0f /* 1/s: how closely the shot follows the head */
typedef struct {
    const char *name;
    int girl;
    float eye[3], tgt[3], fov;
} YayShot;
static const YayShot kShots[] = {
    {"none", 0, {0}, {0}, 0.0f},
    {"Ico eating", 0, {-90.0f, 12.0f, -180.0f}, {0.0f, 9.0f, 0.0f}, 27.0f},
    {"Yorda watching", 1, {80.0f, -10.0f, -220.0f}, {0.0f, 12.0f, 0.0f}, 35.0f},
};
static float s_shotHead[3]; /* the head as the shot follows it */

static int keysLive(void)
{
    return s_phase == PH_PLAYING && stage_no == s_stage && systemStatus[6] == 0;
}

int ico_yay_key(int key)
{
    if (!keysLive()) {
        return 0;
    }
    const int eating = s_beat == B_EAT && s_eat == 1;
    switch (key) {
    case '?':
        if (eating) {
            s_closePresses++;
        }
        return eating;
    case 'n':
    case 'm':
        if (eating) {
            s_shotAsked = key == 'n' ? 1 : 2;
        }
        return eating;
    case ',':
        if (s_beat == B_OUTRO) {
            return 0;
        }
        s_run = !s_run;
        s_runTookAt = s_runGrabAt = -1.0;
        fprintf(stderr, "yay: the scripted run %s\n", s_run ? "asked" : "off");
        return 1;
    default:
        return 0;
    }
}

/* a test's presses: ICO_YAY_KEYS="3?,9n,12m,14c" (s into the scene, and the
   key; c the comma) */
static void keysPoll(double t)
{
    static int next;
    const char *q = getenv("ICO_YAY_KEYS");
    for (int i = 0; i < next && q != 0; i++) {
        q = strchr(q, ',');
        q = q != 0 ? q + 1 : 0;
    }
    if (q == 0 || *q == 0) {
        return;
    }
    char *key;
    if (t >= strtod(q, &key)) {
        ico_yay_key(*key == 'c' ? ',' : *key);
        next++;
    }
}

static void headOf(GObj *g, float *out)
{
    const float *m =
        (const float *)((GetSkeltonFocusNode(g, HEAD_FOCUS) << 6) + GOBJ_SUB(g)->nodeMtx);
    out[0] = m[12];
    out[1] = m[13];
    out[2] = m[14];
}

/* an eye eased from a to b around the point c (yaw the short way round,
   height and distance eased), so a swing to the other side goes round the
   pair, not through them */
static void orbitEye(float *o, const float *a, const float *b, const float *c, float k)
{
    const float ax = a[0] - c[0], az = a[2] - c[2], bx = b[0] - c[0], bz = b[2] - c[2];
    const float ra = sqrtf(ax * ax + az * az), rb = sqrtf(bx * bx + bz * bz);
    const float ya = atan2f(ax, az);
    float dy = atan2f(bx, bz) - ya;
    while (dy > 3.14159265f) {
        dy -= 6.2831853f;
    }
    while (dy < -3.14159265f) {
        dy += 6.2831853f;
    }
    const float y = ya + dy * k, r = ra + (rb - ra) * k;
    o[0] = c[0] + sinf(y) * r;
    o[1] = a[1] + (b[1] - a[1]) * k;
    o[2] = c[2] + cosf(y) * r;
}

static void cameraOut(float *in, const float *eye, const float *tgt, float fov)
{
    for (int k = 0; k < 3; k++) {
        in[k] = s_lastEye[k] = eye[k];
        in[4 + k] = s_lastTgt[k] = tgt[k];
    }
    in[3] = in[7] = 0.0f;
    in[8] = s_lastFov = fov;
}

static int closeUpCamera(float *in)
{
    const double now = sceneSeconds();
    const int asked = s_shotAsked;
    if (asked >= 0) {
        /* a cut: the same key again goes back to the take, the other key to
           its own shot */
        s_shotAsked = -1;
        s_shot = asked == s_shot ? 0 : asked;
        s_close = 0;
        if (s_shot != 0) {
            headOf(kShots[s_shot].girl ? girlGObj : boyGObj, s_shotHead);
        }
        fprintf(stderr, "yay: cut to %s at %.1f s\n", s_shot ? kShots[s_shot].name : "the take",
                now - s_beatStart);
    }
    if (s_closePresses != 0) {
        s_shot = 0;
        s_closePresses = 0;
        /* each ease starts from the camera on screen, so a press mid-ease
           turns it round where it is */
        if (s_close == 1) {
            s_close = 2;
        } else {
            s_close = 1;
        }
        memcpy(s_closeEye, s_lastEye, sizeof(s_closeEye));
        memcpy(s_closeTgt, s_lastTgt, sizeof(s_closeTgt));
        s_closeFov = s_lastFov;
        s_closeAt = now;
        fprintf(stderr, "yay: the close-up %s at %.1f s\n", s_close == 1 ? "in" : "out",
                now - s_beatStart);
    }
    if (s_shot != 0) {
        const YayShot *sh = &kShots[s_shot];
        float h[3], eye[3], tgt[3];
        headOf(sh->girl ? girlGObj : boyGObj, h);
        follow3(s_shotHead, h, SHOT_FOLLOW, (float)tickSeconds());
        add3(eye, s_shotHead, sh->eye);
        add3(tgt, s_shotHead, sh->tgt);
        cameraOut(in, eye, tgt, sh->fov);
        return 1;
    }
    if (s_close == 0) {
        /* the take's: noted as the camera on screen */
        memcpy(s_lastEye, s_cutEye, sizeof(s_lastEye));
        memcpy(s_lastTgt, s_cutTgt, sizeof(s_lastTgt));
        s_lastFov = s_cutFov;
        return 0;
    }
    float b[3], g[3], head[3], ceye[3];
    rootOf(boyGObj, b);
    if (girlGObj != 0) {
        rootOf(girlGObj, g);
    } else {
        memcpy(g, b, sizeof(g));
    }
    for (int k = 0; k < 3; k++) {
        head[k] = (b[k] + g[k]) * 0.5f;
    }
    head[1] += CLOSE_HEAD;
    for (int k = 0; k < 3; k++) {
        ceye[k] = head[k] + kCloseFront[k] * CLOSE_DIST;
    }
    ceye[1] -= CLOSE_RISE;
    const float k = smooth01((float)(now - s_closeAt) / CLOSE_EASE);
    float eye[3], tgt[3];
    if (s_close == 1) {
        orbitEye(eye, s_closeEye, ceye, head, k);
        lerp3(tgt, s_closeTgt, head, k);
        cameraOut(in, eye, tgt, s_closeFov + (CLOSE_FOV - s_closeFov) * k);
        return 1;
    }
    /* back out, to the take as it is now */
    orbitEye(eye, s_closeEye, s_cutEye, head, k);
    lerp3(tgt, s_closeTgt, s_cutTgt, k);
    cameraOut(in, eye, tgt, s_closeFov + (s_cutFov - s_closeFov) * k);
    if (k >= 1.0f) {
        s_close = 0;
    }
    return 1;
}

int ico_yay_camera(float *in)
{
    if (s_phase != PH_PLAYING || stage_no != s_stage || systemStatus[6] != 0 || boyGObj == 0) {
        s_camLive = 0;
        return 0;
    }
    if (s_beat == B_EAT) {
        s_camLive = 0;
        return closeUpCamera(in); /* the ending's own camera take, or the close-up */
    }
    const float dt = (float)tickSeconds();
    const float bt = (float)(sceneSeconds() - s_beatStart);
    float boy[3], look[3], eye[3], tgt[3];
    float fov = CAM_FOV;
    rootOf(boyGObj, boy);
    look[0] = boy[0];
    look[1] = boy[1] + kLookHeight;
    look[2] = boy[2];

    switch (s_beat) {
    case B_INTRO: {
        const float t = smooth01(bt / INTRO_SECONDS);
        const float d2r = 0.017453292f;
        const float yaw = (INTRO_YAW_FAR + (INTRO_YAW_NEAR - INTRO_YAW_FAR) * t) * d2r;
        const float pitch = (INTRO_PITCH_FAR + (INTRO_PITCH_NEAR - INTRO_PITCH_FAR) * t) * d2r;
        /* the distance eases in faster than the angle turns, so the shot
           closes in as it comes round */
        const float dt2 = smooth01(t * 1.15f);
        const float dist = INTRO_DIST_FAR + (INTRO_DIST_NEAR - INTRO_DIST_FAR) * dt2;
        eye[0] = look[0] + sinf(yaw) * cosf(pitch) * dist;
        eye[1] = look[1] - sinf(pitch) * dist;
        eye[2] = look[2] + cosf(yaw) * cosf(pitch) * dist;
        memcpy(tgt, look, sizeof(tgt));
        memcpy(s_eye, eye, sizeof(eye));
        memcpy(s_tgt, tgt, sizeof(tgt));
        s_camLive = 1;
        break;
    }
    case B_WALK: {
        float want[3];
        add3(want, look, kWalkEye);
        if (s_handoff) {
            /* from the watermelon take: its last view held while they rise,
               then eased over to the follow camera */
            const float k = smooth01((bt - HANDOFF_HOLD) / HANDOFF_BLEND);
            lerp3(s_eye, s_cutEye, want, k);
            lerp3(s_tgt, s_cutTgt, look, k);
            fov = s_cutFov + (CAM_FOV - s_cutFov) * k;
            s_fovNow = fov;
            s_camLive = 1;
            if (bt >= HANDOFF_HOLD + HANDOFF_BLEND) {
                s_handoff = 0;
            }
            break;
        }
        if (!s_camLive) {
            memcpy(s_eye, want, sizeof(want));
            memcpy(s_tgt, look, sizeof(look));
            s_camLive = 1;
        }
        follow3(s_eye, want, 1.6f, dt);
        follow3(s_tgt, look, 4.0f, dt);
        break;
    }
    case B_OUTRO: {
        /* from where the camera was as Triangle went, the look-at rises to
           the sky */
        const float t = smooth01(bt / OUTRO_SECONDS);
        float lift[3], elift[3], g[3], e[3];
        for (int k = 0; k < 3; k++) {
            lift[k] = kOutroLift[k] * t;
            elift[k] = kOutroEyeLift[k] * t;
        }
        add3(g, s_pullTgt, lift);
        add3(e, s_pullEye, elift);
        memcpy(s_eye, e, sizeof(e));
        memcpy(s_tgt, g, sizeof(g));
        s_camLive = 1;
        break;
    }
    case B_PULL:
    default: {
        float mid[3], want[3], off[3], aim[3], follow;
        if (girlGObj != 0) {
            float girl[3];
            rootOf(girlGObj, girl);
            for (int k = 0; k < 3; k++) {
                mid[k] = (boy[k] + girl[k]) * 0.5f;
            }
            mid[1] += kLookHeight;
        } else {
            memcpy(mid, look, sizeof(mid));
        }
        {
            /* the beach's framing, or the forest's, by how far into the trees */
            float f = (mid[0] - FOREST_BLEND_X0) / (FOREST_BLEND_X1 - FOREST_BLEND_X0);
            f = YAY_FOREST ? smooth01(f) : 0.0f;
            lerp3(off, kPullEye, kForestEye, f);
            fov = CAM_FOV + (FOREST_FOV - CAM_FOV) * f;
            mid[0] -= FOREST_LEAD * f; /* the lead: toward the trees (-x) */
            /* and down alongside them for the scripted run */
            s_runCam += (s_run && s_runTookAt >= 0.0 ? dt : -dt) / RUN_EASE;
            s_runCam = s_runCam < 0.0f ? 0.0f : (s_runCam > 1.0f ? 1.0f : s_runCam);
            const float low = smooth01(s_runCam);
            lerp3(off, off, kRunEye, low);
            fov += (RUN_FOV - fov) * low;
            follow = 3.5f + (RUN_FOLLOW - 3.5f) * low;
            mid[0] += RUN_LEAD * low;
            for (int k = 0; k < 3; k++) {
                aim[k] = kRunLook[k] * low;
            }
            add3(want, mid, off);
        }
        if (!s_camLive) {
            memcpy(s_eye, want, sizeof(want));
            memcpy(s_tgt, mid, sizeof(mid));
            memcpy(s_pullEye, want, sizeof(want));
            memcpy(s_pullTgt, mid, sizeof(mid));
            memcpy(s_anchor, mid, sizeof(mid));
            s_camLive = 1;
        }
        /* the pull-out: from where the walk camera was to the side framing,
           eased; then a dolly track: one smoothed anchor on the pair, the eye
           a fixed offset from it, so the shot never turns (the stick is read
           against the camera, so a turning shot would bend the pair's run) */
        const float t = smooth01(bt / PULL_SECONDS);
        if (t < 1.0f) {
            float e[3], g[3];
            lerp3(e, s_pullEye, want, t);
            lerp3(g, s_pullTgt, mid, t);
            memcpy(s_eye, e, sizeof(e));
            memcpy(s_tgt, g, sizeof(g));
            memcpy(s_anchor, g, sizeof(g));
        } else {
            follow3(s_anchor, mid, follow, dt);
            add3(s_tgt, s_anchor, aim);
            add3(s_eye, s_anchor, off);
        }
        break;
    }
    }
    in[0] = s_eye[0];
    in[1] = s_eye[1];
    in[2] = s_eye[2];
    in[3] = 0.0f;
    in[4] = s_tgt[0];
    in[5] = s_tgt[1];
    in[6] = s_tgt[2];
    in[7] = 0.0f;
    /* the outro keeps the lens it started with */
    if (s_beat == B_OUTRO) {
        fov = s_fovNow;
    } else {
        /* eased (from the watermelon take's lens, as the walk takes over) */
        s_fovNow += (fov - s_fovNow) * (1.0f - expf(-1.5f * dt));
        fov = s_fovNow;
    }
    in[8] = fov;
    memcpy(s_lastEye, s_eye, sizeof(s_lastEye));
    memcpy(s_lastTgt, s_tgt, sizeof(s_lastTgt));
    s_lastFov = fov;
    in[9] = in[10] = in[11] = 0.0f;
    return 1;
}

/* --- the start ----------------------------------------------------------- */

static void place(int label, int kind, int stage, const float *p, float yawDeg)
{
    float pos[4] = {p[0], p[1], p[2], 0.0f};
    float rot[4] = {0.0f, yawDeg * 0.017453292f, 0.0f, 0.0f};
    gamesysObjInfoPosNewStageSet(label, kind, stage, pos, rot);
}

int ico_yay_start(void)
{
    const int stage = ico_region_stage(PAL_BEACH_STAGE);

    if (stage < 0 || !europeanDisc()) {
        fprintf(stderr, "yay: failed: YAY is made for the European disc's beach\n");
        return -1;
    }
    if (s_phase != PH_IDLE || stage_no != TITLE_STAGE || systemStatus[6] != 0) {
        fprintf(stderr, "yay: failed: not on the title (stage %d, stage change %d)\n", stage_no,
                systemStatus[6]);
        return -1;
    }
    ico_game_keep_take(&s_kept);
    s_phase = PH_SWITCHING;
    s_stage = stage;
    s_startTick = ico_host_main_ticks();
    s_camLive = 0;
    /* the title theme, as la_load_processing leaves the title for a save's
       stage (unused_live.c beginRoom) */
    if (titleAdpcm != 0) {
        titleAdpcm->stream->fadeStep = 0x40;
    }
    titleAdpcm = 0;
    edLoad();
    writeRows();
    ico_host_enter_test_stage(stage);
    ico_host_skip_entry_walk();
    place(BOY_LABEL, BOY_KIND, stage, kBoyPos, kBoyYaw);
    place(GIRL_LABEL, GIRL_KIND, stage, kGirlPos, kGirlYaw);
    fprintf(stderr, "yay: the beach (stage %d) started from the title at Main tick %u\n", stage,
            s_startTick);
    return LAYOUT_NONE;
}

/* --- the poll ------------------------------------------------------------ */

static void logActors(void)
{
    float b[3] = {0}, g[3] = {0};
    if (boyGObj != 0) {
        rootOf(boyGObj, b);
    }
    if (girlGObj != 0) {
        rootOf(girlGObj, g);
    }
    fprintf(stderr,
            "yay: %.1f s %s: boy (%.0f, %.0f, %.0f) mode %d, girl %s (%.0f, %.0f, %.0f) mode %d, "
            "hands %d, camera (%.0f, %.0f, %.0f) -> (%.0f, %.0f, %.0f)\n",
            sceneSeconds(), kBeatName[s_beat], b[0], b[1], b[2],
            boyGObj ? GOBJ_ACT(boyGObj)->actMode : -1, girlGObj ? "up" : "missing", g[0], g[1], g[2],
            girlGObj ? GOBJ_ACT(girlGObj)->actMode : -1, girlGObj ? ACTGame_FLAG_TETSUNAGI() : 0,
            s_eye[0], s_eye[1], s_eye[2], s_tgt[0], s_tgt[1], s_tgt[2]);
}

/* Yorda sits on the sand from the start (her AI held by the script play
   mode) and gets up as Ico comes near, then is hers again so he can take
   her hand */
static void girlSitPoll(double t)
{
    if (girlGObj == 0 || boyGObj == 0) {
        return;
    }
    switch (s_girlSat) {
    case 0:
        if (s_beat != B_EAT && s_eat == 0 && t > 0.3) {
            scpPlayStart(girlGObj);
            scpPlayMot(girlGObj, GIRL_MOT_SITLOOP);
            s_girlSat = 1;
            fprintf(stderr, "yay: Yorda sits (motion %d) at %.1f s\n", GIRL_MOT_SITLOOP, t);
        }
        break;
    case 1: {
        float b[3], g[3];
        rootOf(boyGObj, b);
        rootOf(girlGObj, g);
        const float dx = b[0] - g[0], dz = b[2] - g[2];
        if (s_beat == B_WALK && t >= s_girlStandAfter &&
            dx * dx + dz * dz < GIRL_STAND_DIST * GIRL_STAND_DIST) {
            scpPlayMot(girlGObj, GIRL_MOT_SITEND);
            s_girlSat = 2;
            s_girlStandAt = t;
            fprintf(stderr, "yay: Yorda gets up (motion %d) at %.1f s\n", GIRL_MOT_SITEND, t);
        }
        break;
    }
    case 2: {
        const Act *ga = GOBJ_ACT(girlGObj);
        const int ended = ga->motReq != 0 && (((struct MotCtrl *)ga->motReq)->frameEnd & 1);
        if (ended || t - s_girlStandAt > 4.0) {
            scpPlayEnd(girlGObj);
            s_girlSat = 3;
            fprintf(stderr, "yay: Yorda is up and hers again at %.1f s\n", t);
        }
        break;
    }
    default:
        break;
    }
}

/* The bench is the game's own couch (kind 16): walking up against its seat
   sits Ico, and Yorda with him when he has her hand (act-env.c: the seat
   found within reach of an object of kind 16, GetSofaPosition), and the
   stick gets them up again.  The save menu the couch opens once both have
   sat a moment is held off while the scene runs (boyact.c, ico_yay_no_save).
   The poll only notes it in the log. */
#define ACT_MODE_SOFA 45
static double s_benchSatAt;
static int s_benchWoke;

/* Ico's seat on the bench in world space (act-env.c GetSofaPosition: the
   seat offset (-30, 0, -50) for him through the couch's matrix); 0 when
   there is no bench */
static int benchSeat(float *out)
{
    GObj *bench = (GObj *)isysGObjSearchFromObjLayoutID(slotRow(0));
    if (bench == 0 || GOBJ_SUB(bench) == 0) {
        return 0;
    }
    float v[4] = {-30.0f, 0.0f, -50.0f, 1.0f};
    float w[4];
    sceVu0ApplyMatrix(w, (void *)GOBJ_SUB(bench)->nodeMtx, v);
    out[0] = w[0];
    out[1] = w[1];
    out[2] = w[2];
    return 1;
}

/* the snap: walking into the bench within this of his seat puts him on it */
#define SEAT_SNAP_CM 150.0f
/* they may get up this long after sitting (the couch's own wait is longer) */
#define BENCH_WAKE_SECONDS 4.0

static int padActive(void)
{
    for (int k = 0; k < 4; k++) {
        const int v = pad[0].ana[k] - 128;
        if (v > 60 || v < -60) {
            return 1;
        }
    }
    return 0;
}

static void benchPoll(double t)
{
    if (boyGObj == 0 || !s_benchInScene) {
        return;
    }
    const int sat = GOBJ_ACT(boyGObj)->actMode == ACT_MODE_SOFA;
    if (sat && s_benchDone == 1 && t - s_benchSatAt > BENCH_WAKE_SECONDS && !s_benchWoke) {
        /* the couch lets them up once sofaWake passes sofaWakeTime
           (commonact.c actCommonSofa): brought forward for both */
        GOBJ_ACT(boyGObj)->enemy->sofaWake = GOBJ_ACT(boyGObj)->enemy->sofaWakeTime + 1;
        if (girlGObj != 0) {
            GOBJ_ACT(girlGObj)->enemy->sofaWake = GOBJ_ACT(girlGObj)->enemy->sofaWakeTime + 1;
        }
        s_benchWoke = 1;
    }
    if (sat && s_benchDone != 1) {
        s_benchDone = 1;
        s_benchSatAt = t;
        s_benchWoke = 0;
        fprintf(stderr, "yay: the bench at %.1f s: Ico sits%s\n", t,
                girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == ACT_MODE_SOFA ? " with Yorda" : "");
        return;
    }
    if (!sat && s_benchDone == 1) {
        s_benchDone = 2;
        fprintf(stderr, "yay: up from the bench at %.1f s\n", t);
    }
    if (sat || s_benchDone != 0 || s_beat != B_PULL || !padActive()) {
        return;
    }
    float seat[3], b[3];
    if (!benchSeat(seat)) {
        return;
    }
    rootOf(boyGObj, b);
    const float dx = b[0] - seat[0], dz = b[2] - seat[2];
    const float d2 = dx * dx + dz * dz;
    if (d2 > SEAT_SNAP_CM * SEAT_SNAP_CM || d2 < 20.0f * 20.0f) {
        return;
    }
    float p[4] = {seat[0], b[1], seat[2], 0.0f};
    SetDirectRootPosition(boyGObj, p);
}

int ico_yay_no_save(void)
{
    return s_phase != PH_IDLE;
}

/* Circle toggles the bars; Triangle (once Ico can move) starts the outro.
   pad[0].flags holds the presses of the Main tick that read it, so each
   tick's presses are read once */
static void padPoll(void)
{
    const unsigned tick = ico_host_main_ticks();
    if (tick == s_lastPadTick) {
        return;
    }
    s_lastPadTick = tick;
    const int presses = pad[0].flags;
    if (presses & PAD_CIRCLE) {
        s_bars = !s_bars;
        fprintf(stderr, "yay: cinematic bars %s\n", s_bars ? "on" : "off");
    }
    if ((presses & PAD_TRIANGLE) && s_beat != B_INTRO && s_beat != B_OUTRO && s_beat != B_EAT) {
        memcpy(s_pullEye, s_eye, sizeof(s_eye));
        memcpy(s_pullTgt, s_tgt, sizeof(s_tgt));
        setBeat(B_OUTRO);
    }
}

int ico_yay_bars_want(void)
{
    if (s_phase != PH_PLAYING || stage_no != s_stage) {
        return -1;
    }
    return s_bars;
}

/* The opening: the pair eat their watermelon as the secret ending has
   them, with its own motions, camera and melons, at the beach's west end
   (x -7000).  At the take's end (where the ending fades out) it runs on
   unbroken: Ico gets up (BOY SLIP(BACK)_END, his rise from the sand after a
   fall on his back, blended from his seat; the couch's own rise, SOFA_END,
   steps against the couch's wall and faults on open sand), Yorda gets up (GIRL SIT3END), the camera eases
   from the take's last view to the follow camera, and Ico is the player's
   once he stands; Yorda is hers again once she does */
#define BOY_MOT_GETUP 258 /* BOY SLIP(BACK)_END: root mode 2, no wall wanted */
static int boyGetupMot(void)
{
    const char *e = getenv("ICO_YAY_GETUP"); /* a test's other choice */
    return e != 0 ? atoi(e) : BOY_MOT_GETUP;
}
#define BOY_GETUP_MAX 4.0 /* s: the rise's end is waited for no longer */
static double s_eatAt, s_eatEndAt;
/* the take's camera, as last seen (world, +y down), and its field of view */
static int s_cutSeen;


/* the take's eye (the camera set camera-root.c works out from the take's
   view, cameraMode 4) and its look-at: along the view's forward axis, the
   axis (of the matrix's third row or column, either sign) that points
   most at the pair, as far out as they are */
static void cutCameraNote(void)
{
    float m[16];
    if (!bga_GetCameraMatrix(m) || boyGObj == 0) {
        return;
    }
    /* the eye as camera-root.c works it out (cameraMode 4), from the
       matrix, so it holds while the scene's own camera is on screen */
    float mt[16], ofs[4] = {m[12], m[13], m[14], 0.0f}, e4[4];
    sceVu0TransposeMatrix(mt, m);
    sceVu0ApplyMatrix(e4, mt, ofs);
    float eye[3] = {-e4[0], -e4[1], -e4[2]};
    float b[3], g[3] = {0}, mid[3], d[3];
    rootOf(boyGObj, b);
    if (girlGObj != 0) {
        rootOf(girlGObj, g);
    } else {
        memcpy(g, b, sizeof(g));
    }
    for (int k = 0; k < 3; k++) {
        mid[k] = (b[k] + g[k]) * 0.5f;
        d[k] = mid[k] - eye[k];
    }
    d[1] += kLookHeight;
    const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dist < 1.0f) {
        return;
    }
    const float cand[2][3] = {{m[8], m[9], m[10]}, {m[2], m[6], m[10]}};
    float best = -2.0f, fwd[3] = {d[0] / dist, d[1] / dist, d[2] / dist};
    for (int c = 0; c < 2; c++) {
        const float n = sqrtf(cand[c][0] * cand[c][0] + cand[c][1] * cand[c][1] + cand[c][2] * cand[c][2]);
        if (n < 1e-4f) {
            continue;
        }
        for (int sg = -1; sg <= 1; sg += 2) {
            const float v[3] = {sg * cand[c][0] / n, sg * cand[c][1] / n, sg * cand[c][2] / n};
            const float dot = (v[0] * d[0] + v[1] * d[1] + v[2] * d[2]) / dist;
            if (dot > best) {
                best = dot;
                memcpy(fwd, v, sizeof(fwd));
            }
        }
    }
    for (int k = 0; k < 3; k++) {
        s_cutEye[k] = eye[k];
        s_cutTgt[k] = eye[k] + fwd[k] * dist;
    }
    const float zoom = bga_GetZoom();
    if (zoom > 1.0f) {
        s_cutFov = atan2f(1024.0f / zoom, 1.0f) * 180.0f / 3.14159265f;
    }
    s_cutSeen = 1;
}

static void eatPoll(double t)
{
    if (boyGObj == 0 || girlGObj == 0) {
        return;
    }
    switch (s_eat) {
    case 0:
        if (t > 0.3) {
            scpBoyControlReadDisable = 1;
            scpPlayStart(boyGObj);
            scpPlayStart(girlGObj);
            stage_SetAnimation(EAT_CAM_ANIM, 1, 0);
            stage_SetAnimation(EAT_MELON_ANIM, 1, 0);
            scpPlayMot(boyGObj, BOY_MOT_EAT);
            scpPlayMot(girlGObj, GIRL_MOT_EAT);
            s_eat = 1;
            s_eatAt = t;
            s_cutSeen = 0;
            fprintf(stderr, "yay: the watermelon starts at %.1f s\n", t);
        }
        break;
    case 1:
        cutCameraNote();
        if (stage_CheckAnimationFrame(EAT_CAM_ANIM, EAT_END_FRAME, 0) != 0 || t > EAT_TIMEOUT) {
            /* they get up; the camera is the scene's from here, from the
               take's last view */
            scpPlayMot(boyGObj, boyGetupMot());
            scpPlayMot(girlGObj, GIRL_MOT_SITEND);
            s_girlSat = 2;
            s_girlStandAt = t;
            s_eat = 2;
            s_eatEndAt = t;
            fprintf(stderr, "yay: the watermelon is eaten at %.1f s%s; they get up (camera %s)\n", t,
                    t > EAT_TIMEOUT ? " (timed out)" : "", s_cutSeen ? "from the take" : "not seen");
            if (s_close != 0) {
                /* the hand-off starts from the close-up, as it is on screen */
                memcpy(s_cutEye, s_lastEye, sizeof(s_cutEye));
                memcpy(s_cutTgt, s_lastTgt, sizeof(s_cutTgt));
                s_cutFov = s_lastFov;
                s_close = 0;
            }
            s_shot = 0; /* a cutaway: cut back to the take's view as they rise */
            if (s_cutSeen) {
                memcpy(s_eye, s_cutEye, sizeof(s_eye));
                memcpy(s_tgt, s_cutTgt, sizeof(s_tgt));
                s_fovNow = s_cutFov;
            }
            setBeat(B_WALK);
            s_handoff = s_cutSeen; /* the walk camera takes over from the take's view */
            s_camLive = s_cutSeen;
        }
        break;
    case 2: {
        const Act *ba = GOBJ_ACT(boyGObj);
        const int ended = ba->motReq != 0 && (((struct MotCtrl *)ba->motReq)->frameEnd & 1);
        if (ended || t - s_eatEndAt > BOY_GETUP_MAX) {
            scpPlayMot(boyGObj, 0);
            scpPlayEnd(boyGObj);
            scpBoyControlReadDisable = 0;
            s_eat = 3;
            fprintf(stderr, "yay: Ico is up and the player's at %.1f s%s\n", t,
                    ended ? "" : " (waited no longer)");
        }
        break;
    }
    default:
        break;
    }
}

extern bool rd_capture_presented(const char *png); /* rd.h */

/* a test's pictures: ICO_YAY_SHOTS="4,6.5" (s into the scene) are written
   as yay-<s>.png to ICO_YAY_SHOT_DIR (the presented frame, whatever the
   window's state) */
static void shotsPoll(double t)
{
    static int next;
    const char *e = getenv("ICO_YAY_SHOTS"), *dir = getenv("ICO_YAY_SHOT_DIR");
    if (e == 0 || dir == 0) {
        return;
    }
    const char *q = e;
    for (int i = 0; i < next && q != 0; i++) {
        q = strchr(q, ',');
        q = q != 0 ? q + 1 : 0;
    }
    if (q == 0 || *q == 0 || t < atof(q)) {
        return;
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/yay-%04.1f.png", dir, atof(q));
    rd_capture_presented(path);
    next++;
}

static void beatsPoll(void)
{
    const double t = sceneSeconds();
    const double bt = t - s_beatStart;

    shotsPoll(t);
    keysPoll(t);

    if (s_beat == B_EAT || s_eat == 2) {
        eatPoll(t);
    }
    girlSitPoll(t);
    benchPoll(t);
    if (!s_musicAsked && t > 0.8) {
        scpAdpcmPlayRequestFunc(STREAM_MUSIC, &s_music, 0, 0, 1);
        s_musicAsked = 1;
        fprintf(stderr, "yay: the music (stream %d) asked at %.1f s\n", STREAM_MUSIC, t);
    }
    padPoll();
    switch (s_beat) {
    case B_INTRO:
        if (bt >= INTRO_SECONDS) {
            setBeat(B_WALK);
        }
        break;
    case B_OUTRO:
        if (!s_outroFaded && bt >= OUTRO_FADE_AT) {
            s_outroFaded = 1;
            /* the game's own stage change, faded to white, back to the title
               (ico_yay_stage_enter puts the game's state back there) */
            RequestStageChangeSimple(TITLE_STAGE, 3.0f, 30.0f, 255, 255, 255);
            fprintf(stderr, "yay: the outro fades to white at %.1f s\n", t);
        }
        break;
    case B_WALK:
        if (girlGObj != 0 && ACTGame_FLAG_TETSUNAGI()) {
            s_camLive = 0; /* the pull-out starts from the camera as it is */
            memcpy(s_pullEye, s_eye, sizeof(s_eye));
            memcpy(s_pullTgt, s_tgt, sizeof(s_tgt));
            s_camLive = 1;
            setBeat(B_PULL);
        }
        break;
    default:
        break;
    }
}

static void girlShadowRestore(void);

static void finish(const char *why)
{
    girlShadowRestore();
    const int n = ico_game_keep_put_back(&s_kept);
    fprintf(stderr,
            "yay: back at the title (%s): the game's state put back (%d game flag%s differed)\n",
            why, n, n == 1 ? "" : "s");
    restoreRows();
    s_phase = PH_IDLE;
    s_stage = -1;
    s_camLive = 0;
}

void ico_yay_stage_enter(int stage)
{
    if (stage != TITLE_STAGE) {
        return;
    }
    if (s_phase == PH_PLAYING) {
        finish("End Game");
    } else if (s_phase == PH_RETURNING) {
        finish("fail-start");
    }
}

/* ICO_YAY_PAD_SCRIPT=FILE (development runs): a pad script
   (port/input/pad_script.h) whose ticks count from the beach's first tick,
   loaded as the beach comes up */
extern int ico_pad_script_parse(const char *text, const char *name);

static void loadRelativeScript(unsigned int base)
{
    const char *path = getenv("ICO_YAY_PAD_SCRIPT");
    if (path == NULL || path[0] == '\0') {
        return;
    }
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "yay: pad script %s: cannot open\n", path);
        return;
    }
    static char out[65536];
    size_t used = 0;
    char line[256];
    while (fgets(line, sizeof(line), f) != NULL && used + 300 < sizeof(out)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p < '0' || *p > '9') {
            continue; /* comments and blank lines */
        }
        char *rest;
        unsigned long t = strtoul(p, &rest, 10);
        int n = snprintf(out + used, sizeof(out) - used, "%lu%s", t + base, rest);
        used += n > 0 ? (size_t)n : 0;
        if (used > 0 && out[used - 1] != '\n') {
            out[used++] = '\n';
        }
    }
    out[used] = '\0';
    fclose(f);
    fprintf(stderr, "yay: pad script %s from Main tick %u: %s\n", path, base,
            ico_pad_script_parse(out, path) == 0 ? "loaded" : "refused");
}

/* ICO_YAY_AUTOSTART=1 (development runs): the scene starts by itself once
   the title's menu is up, once per run */
static void autostartPoll(void)
{
    static int s_checked, s_wanted, s_done;
    if (!s_checked) {
        const char *v = getenv("ICO_YAY_AUTOSTART");
        s_wanted = YAY_AUTOSTART || (v != NULL && v[0] == '1');
        s_checked = 1;
    }
    if (!s_wanted || s_done || s_phase != PH_IDLE) {
        return;
    }
    const IcoRegionInfo *ri = ico_region_cur();
    if (stage_no == TITLE_STAGE && systemStatus[6] == 0 && lt_fade_status() == 2 &&
        ui_settings_title_decided() &&
        (current_layout_id == ri->layout_title_continue ||
         current_layout_id == ri->layout_title_new)) {
        s_done = 1;
        fprintf(stderr, "yay: autostart from the title (ICO_YAY_AUTOSTART)\n");
        const int to = ico_yay_start();
        if (to >= 0) {
            lt_switch_layout(to);
        }
    }
}

/* ICO_YAY_LOG_CAMERA=1 (development runs): the game camera's place twice a
   second whatever runs (camera-root.c's camera set: its position and yaw) */
extern int *GetCurrentCameraSet2(void); /* camera-root.c */

static void cameraLogPoll(void)
{
    static int s_checked, s_on;
    static unsigned s_next;
    if (!s_checked) {
        const char *v = getenv("ICO_YAY_LOG_CAMERA");
        s_on = v != NULL && v[0] == '1';
        s_checked = 1;
    }
    if (!s_on) {
        return;
    }
    const unsigned now = ico_host_main_ticks();
    if (now < s_next) {
        return;
    }
    s_next = now + 15;
    const char *c = (const char *)GetCurrentCameraSet2();
    float pos[3];
    short rotX, rotY;
    memcpy(pos, c, sizeof(pos));
    memcpy(&rotX, c + 0x10, sizeof(rotX));
    memcpy(&rotY, c + 0x12, sizeof(rotY));
    fprintf(stderr, "yay-cam: tick %u stage %d pos (%.0f, %.0f, %.0f) rotX %d rotY %d\n", now,
            stage_no, pos[0], pos[1], pos[2], rotX, rotY);
}

/* the pieces of the forest (mesh hashes, as the model dump names them) that
   stand between the chase camera and the pair somewhere along the trail: the
   sight-line test over the forest's geometry (the pair's chests and heads
   from the camera's path, a piece kept when it blocks only a moment); left
   out of the trail's forest only, never of the backdrop */
static const unsigned long long kHiddenForest[] = {
    0x0e68caa3e04363caULL,
    0x15d24996f4e0a660ULL,
    0x1f0269dc17403d73ULL,
    0x20f060ca5abd7c49ULL,
    0x2dcae951cf0327b1ULL,
    0x2e4288a3db3ed414ULL,
    0x423f14dbc0ab9cbfULL,
    0x64094312d3802822ULL,
    0x66bb2a8039b37af1ULL,
    0x6755ae13e7a75cbfULL,
    0x77771c4244a46cd5ULL,
    0x9648abd6ef5ad106ULL,
    0xbd67dfa098c4a5f4ULL,
    0xc12cc94c32791fc4ULL,
    0xc32da8dd0b7f2e60ULL,
    0xd389da44c23c48a5ULL,
    0xdce5846314964e9eULL,
    0xe21a8667c0f9ac80ULL,
    0xe2f880d516e6b426ULL,
    0x281554efd24a1e2cULL,
    0x53d6a76dd5a33f72ULL,
    0xe53d9a6259b4cdbfULL,
    0x74e9844d4d75f4eaULL,
};
#define N_HIDDEN ((int)(sizeof(kHiddenForest) / sizeof(kHiddenForest[0])))
/* a near backdrop's pieces that reach toward the camera (the model's x below
   -1000: the tall cards and the treeline on the trail's beach side), which
   would stand on the trail */
static const unsigned long long kHiddenNear[] = {
    0x1c276b22901009b2ULL, 0x2e4288a3db3ed414ULL, 0x31828480ec358971ULL,
    0xe21a8667c0f9ac80ULL, 0xa36317adf2ab1138ULL, 0x0ac00b11e4ea41a7ULL,
    0x2dcae951cf0327b1ULL, 0xbee11372a4cdd1ceULL, 0x6755ae13e7a75cbfULL,
    0xc32da8dd0b7f2e60ULL,
};
#define N_HIDDEN_NEAR ((int)(sizeof(kHiddenNear) / sizeof(kHiddenNear[0])))
static const void *s_objSub[POOL]; /* each object's display object, once up */

static int hashIn(const unsigned long long *list, int n, unsigned long long hash)
{
    for (int i = 0; i < n; i++) {
        if (list[i] == hash) {
            return 1;
        }
    }
    return 0;
}

/* the beach's rocks (st27a_p1 part 18, its 0th, 14th and 17th pieces) that rise
   through the forest by x -3200..-4000 around the chase camera's path and
   between it and the pair, and its sand dunes (7th, 8th and 9th) by x
   -3700..-5800 under the camera, white below the trail: left out while the
   pair are in the trees (BEACH_ROCK_X on), when the camera looks away from
   where they stand */
static const unsigned long long kHiddenBeach[] = {0x3df36ab6a559d71eULL, 0x31116d1693dafd9fULL,
                                                   0x5483f7862b647329ULL, 0x6c7fc495b7e22a7dULL,
                                                   0x682742d54054a2bbULL, 0xdf634730f291ab4eULL};
#define BEACH_ROCK_X -2000.0f
static int s_inTrees;
/* the trail's forest's bushes and cards within 5 m of the chase camera's
   path (not on the way to the pair, but wrapped round the camera they turn
   into the game's faded near sheets) */
static const unsigned long long kHiddenCam[] = {
    0xff28e1b49d8c9c5aULL, 0x9d1235462e8a76a8ULL, 0xd395af97b3d8d3a6ULL,
    0xc5a75b95284d9f25ULL, 0xf17bc5a3b8ef2912ULL, 0xd37d145d1d75cae5ULL,
    0x62f1af4554b44d71ULL, 0x1ab18726f3417c6aULL, 0x908f3cef33fc8e51ULL,
    0xcb164555cf44f37dULL, 0x8a52f4d8ea11ff48ULL, 0x6e47104a39222b73ULL,
    0x5dec33dfd5415635ULL, 0xb64cacbbf342f030ULL, 0x035c39802302f78cULL,
    0x131cc84ea08b9736ULL, 0xf2cbec631bc5bac0ULL,
};
#define N_HIDDEN_CAM ((int)(sizeof(kHiddenCam) / sizeof(kHiddenCam[0])))

/* --- the scene editor (Start > Edit scene while the scene runs) ----------- */

/* the editor's state: open, the object picked, the palette entry the next
   added object takes, the help shown, a message and its end */
static int s_edOpen, s_edSel = 1, s_edPal = PAL_FLATGRASS + 1, s_edHelp = 1;
static unsigned int s_edTicks;
static char s_edMsg[96];
static unsigned int s_edMsgUntil;

/* the picked object blinks while the editor is open (hidden a quarter of
   each 0.8 s) */
static int edBlinkOff(int n)
{
    return s_edOpen && n == s_edSel && (s_edTicks % 24u) < 6u;
}

static void edSay(const char *msg)
{
    snprintf(s_edMsg, sizeof(s_edMsg), "%s", msg);
    s_edMsgUntil = s_edTicks + 75u;
    fprintf(stderr, "yay: editor: %s\n", msg);
}

/* His slice once he lets go of it: the ending's motion stops with it in the
   air where his hands were, so it drops from there and stands in the sand on
   its rind.  Its object is the one that drew SLICE_HASH (hashes: below). */
#define SLICE_HASH 0xe2250cc200305624ull /* watermelon_br01's flesh */
#define SLICE_ROUND 23.7f                /* cm, the rind's radius ... */
#define SLICE_MID 1.7f                   /* ... about this height of the piece */
#define SLICE_LET_GO 0.12f               /* s after the last bite */
#define SLICE_GRAVITY 760.0f             /* cm/s2 */
#define SLICE_SINK 2.5f                  /* cm it stands in the sand */

extern void GetLowerPlaneCollision(ClipWork *w, float *pos); /* motionManager2.c */

static Sub15C *s_slice;

static void sliceFall(double t)
{
    static float s_from, s_set, s_drop;
    static int s_falling;
    if (s_eat < 2 || s_slice == 0 || s_slice->nodeMtx == 0) {
        s_falling = 0;
        return;
    }
    float *m = (float *)(ICO_WORD)s_slice->nodeMtx;
    if (!s_falling || m[13] != s_set) { /* where the motion has it */
        s_from = m[13];
    }
    if (!s_falling) {
        ClipWork w;
        memset(&w, 0, sizeof(w));
        float p[4] = {m[12], m[13] - 100.0f, m[14], 1.0f};
        GetLowerPlaneCollision(&w, p);
        float low = -1e9f; /* the lowest of the rind's edge (+y is down) */
        for (int i = 0; i <= 24; i++) {
            const float a = 3.14159265f * ((float)i / 24.0f - 0.5f);
            const float y = m[1] * SLICE_ROUND * cosf(a) +
                            m[5] * (SLICE_MID + SLICE_ROUND * sinf(a)) + m[13];
            low = y > low ? y : low;
        }
        s_drop = w.floor.elem != 0 ? w.pt[2][1] + SLICE_SINK - low : 0.0f;
        s_drop = s_drop > 0.0f ? s_drop : 0.0f;
        s_falling = 1;
        fprintf(stderr, "yay: the slice drops %.0f cm to the sand\n", s_drop);
    }
    const float on = (float)(t - s_eatEndAt) - SLICE_LET_GO;
    const float fell = on > 0.0f ? 0.5f * SLICE_GRAVITY * on * on : 0.0f;
    m[13] = s_from + (fell < s_drop ? fell : s_drop);
    s_set = m[13];
}

int ico_yay_hide_mesh(const void *obj, unsigned long long hash)
{
    if (obj == 0 || s_phase != PH_PLAYING) {
        return 0;
    }
    if (hash == SLICE_HASH) {
        s_slice = (Sub15C *)(ICO_WORD)obj;
    }
    if (hashIn(kHiddenBeach, (int)(sizeof(kHiddenBeach) / sizeof(kHiddenBeach[0])), hash)) {
        return s_inTrees;
    }
    for (int n = 0; n < POOL; n++) {
        if (s_objSub[n] != obj) {
            continue;
        }
        if (n == 0) {
            /* the trail's forest loses its camera-side cards too: beside the
               camera they turn into the game's faded near sheets */
            return hashIn(kHiddenForest, N_HIDDEN, hash) || hashIn(kHiddenNear, N_HIDDEN_NEAR, hash) ||
                   hashIn(kHiddenCam, N_HIDDEN_CAM, hash);
        }
        const EdObj *o = &s_ed[n];
        if (o->pal < 0 || edBlinkOff(n)) {
            return 1;
        }
        const unsigned long long want = kPalette[o->pal].hash;
        if (want == PAL_HASH_FOREST) {
            return 0;
        }
        if (want == PAL_HASH_BACKDROP) {
            return hashIn(kHiddenNear, N_HIDDEN_NEAR, hash);
        }
        return hash != want;
    }
    return 0;
}

/* at the beach's start: each object's display object noted, and the
   backdrops' collision taken off (fieldCollision.c tests every object whose
   display object carries one), so only the trail's ground is walked on */
static void noteObjects(void)
{
    int up = 0;
    for (int n = 0; n < POOL; n++) {
        GObj *o = (GObj *)isysGObjSearchFromObjLayoutID(slotRow(n));
        s_objSub[n] = o != 0 ? (const void *)GOBJ_SUB(o) : 0;
        if (o == 0 || GOBJ_SUB(o) == 0) {
            fprintf(stderr, "yay: object %d (row %d) is not up\n", n, slotRow(n));
            continue;
        }
        up++;
        if (n > 0) {
            GOBJ_SUB(o)->colData = 0;
        }
    }
    fprintf(stderr, "yay: %d of the scene's %d objects up\n", up, POOL);
}

/* every pool object's world matrix from its place, turn and size, into each
   of its nodes (the forest's ten parts share one) */
static void edApply(void)
{
    for (int n = 1; n < POOL; n++) {
        Sub15C *d = (Sub15C *)s_objSub[n];
        if (d == 0 || s_ed[n].pal < 0) {
            continue;
        }
        float m[16];
        edMatrix(&s_ed[n], m);
        for (int k = 0; k < d->nodeNum; k++) {
            memcpy((char *)d->nodeMtx + k * 64, m, sizeof(m));
        }
    }
}


/* the pad bits the editor reads (photo_mode.h's, Left beside them) */
#define ED_L2 0x0001u
#define ED_R2 0x0002u
#define ED_L1 0x0004u
#define ED_R1 0x0008u
#define ED_TRIANGLE 0x0010u
#define ED_CIRCLE 0x0020u
#define ED_CROSS 0x0040u
#define ED_SQUARE 0x0080u
#define ED_SELECT 0x0100u
#define ED_L3 0x0200u
#define ED_START 0x0800u
#define ED_UP 0x1000u
#define ED_RIGHT 0x2000u
#define ED_DOWN 0x4000u
#define ED_LEFT 0x8000u

static float edAxis(unsigned char b)
{
    float v = ((float)b - 128.0f) / 127.0f;
    v = v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v);
    return fabsf(v) < 0.18f ? 0.0f : v;
}

int ico_yay_edit_available(void)
{
    return s_phase == PH_PLAYING && stage_no == s_stage && s_objSub[0] != 0;
}

void ico_yay_edit_enter(void)
{
    s_edOpen = 1;
    if (s_edSel < 1 || s_edSel >= POOL || s_ed[s_edSel].pal < 0) {
        s_edSel = 1;
        for (int n = 1; n < POOL; n++) {
            if (s_ed[n].pal >= 0) {
                s_edSel = n;
                break;
            }
        }
    }
    fprintf(stderr, "yay: editor open\n");
}

void ico_yay_edit_exit(void)
{
    if (!s_edOpen) {
        return;
    }
    s_edOpen = 0;
    edSave();
    edApply();
    fprintf(stderr, "yay: editor closed\n");
}

int ico_yay_edit_grabbing(unsigned int held)
{
    return (held & (ED_L1 | ED_R1)) != 0;
}

/* the next used object from n in direction d (n itself when none) */
static int edStep(int n, int d)
{
    for (int k = 1; k < POOL; k++) {
        int m = n + d * k;
        m = ((m - 1) % (POOL - 1) + (POOL - 1)) % (POOL - 1) + 1;
        if (s_ed[m].pal >= 0) {
            return m;
        }
    }
    return n;
}

static int edFree(void)
{
    for (int n = 1; n < POOL; n++) {
        if (s_ed[n].pal < 0) {
            return n;
        }
    }
    return -1;
}

/* where the camera looks: its view down to the ground the pair stand on (a
   level plane at their feet), else 8 m ahead */
static void edLookSpot(const float eye[3], const float fwd[3], float out[3])
{
    float ground = -45.0f;
    if (boyGObj != 0) {
        float b[3];
        rootOf(boyGObj, b);
        ground = b[1] + 76.0f;
    }
    float t = 800.0f;
    if (fwd[1] > 0.03f) {
        const float u = (ground - eye[1]) / fwd[1];
        if (u > 50.0f && u < 6000.0f) {
            t = u;
        }
    }
    for (int k = 0; k < 3; k++) {
        out[k] = eye[k] + fwd[k] * t;
    }
    if (t == 800.0f) {
        out[1] = ground;
    }
}

int ico_yay_edit_update(unsigned int held, unsigned int pressed, const unsigned char ana[4],
                        const float eye[3], const float fwd[3], const float right[3], float dt,
                        float speed)
{
    s_edTicks++;
    if (!s_edOpen) {
        ico_yay_edit_enter();
    }
    EdObj *o = s_edSel >= 1 && s_edSel < POOL && s_ed[s_edSel].pal >= 0 ? &s_ed[s_edSel] : NULL;
    const float rx = edAxis(ana[0]), ry = edAxis(ana[1]);
    const float lx = edAxis(ana[2]), ly = edAxis(ana[3]);
    /* the camera's level axes */
    float fh[2] = {fwd[0], fwd[2]}, rh[2] = {right[0], right[2]};
    float lf = sqrtf(fh[0] * fh[0] + fh[1] * fh[1]), lr = sqrtf(rh[0] * rh[0] + rh[1] * rh[1]);
    if (lf > 1e-4f) {
        fh[0] /= lf;
        fh[1] /= lf;
    }
    if (lr > 1e-4f) {
        rh[0] /= lr;
        rh[1] /= lr;
    }
    if (o != NULL && (held & ED_R1)) {
        /* R1: the left stick moves it over the ground, the right turns and
           raises it, Up and Down size it */
        const float v = 400.0f * speed * dt;
        o->p[0] += (lx * rh[0] - ly * fh[0]) * v;
        o->p[2] += (lx * rh[1] - ly * fh[1]) * v;
        o->yaw += rx * 90.0f * dt;
        o->p[1] += ry * 250.0f * speed * dt;
    }
    if (o != NULL && (held & ED_L1)) {
        /* L1: the right stick makes it taller or flatter, the left stick
           turns it slowly (fine) */
        o->sy *= expf(-ry * 0.9f * dt);
        o->sy = o->sy < 0.01f ? 0.01f : (o->sy > 20.0f ? 20.0f : o->sy);
        o->yaw += lx * 15.0f * dt;
    }
    if (o != NULL && (held & (ED_L1 | ED_R1)) && (held & (ED_UP | ED_DOWN))) {
        const float k = expf(((held & ED_UP) ? 0.7f : -0.7f) * dt);
        const float ratio = o->s > 0.0f ? o->sy / o->s : 1.0f;
        o->s *= k;
        o->s = o->s < 0.05f ? 0.05f : (o->s > 20.0f ? 20.0f : o->s);
        o->sy = o->s * ratio;
    }
    if (o != NULL) {
        o->yaw = fmodf(o->yaw + 360.0f, 360.0f);
    }
    /* the presses */
    if (pressed & ED_R2) {
        s_edSel = edStep(s_edSel, 1);
    }
    if (pressed & ED_L2) {
        s_edSel = edStep(s_edSel, -1);
    }
    if ((pressed & (ED_LEFT | ED_RIGHT)) && o != NULL) {
        const int d = (pressed & ED_RIGHT) ? 1 : -1;
        o->pal = ((o->pal + d) % N_PALETTE + N_PALETTE) % N_PALETTE;
        if (kPalette[o->pal].defScaleY != 0.0f) {
            o->sy = o->s * kPalette[o->pal].defScaleY;
        } else if (o->sy < o->s * 0.2f) {
            o->sy = o->s; /* off the flat grass: its own height again */
        }
        s_edPal = o->pal;
    }
    if (pressed & ED_SQUARE) {
        const int n = edFree();
        if (n < 0) {
            edSay("No room: the scene holds 47 objects (delete one with Triangle)");
        } else {
            EdObj *a = &s_ed[n];
            a->pal = s_edPal;
            edLookSpot(eye, fwd, a->p);
            a->yaw = FOREST_YAW;
            a->s = 1.0f;
            a->sy = kPalette[a->pal].defScaleY != 0.0f ? kPalette[a->pal].defScaleY : 1.0f;
            s_edSel = n;
            edSay("Added");
        }
    }
    if ((pressed & ED_CIRCLE) && o != NULL) {
        const int n = edFree();
        if (n < 0) {
            edSay("No room: the scene holds 47 objects (delete one with Triangle)");
        } else {
            s_ed[n] = *o;
            s_ed[n].p[0] += rh[0] * 200.0f;
            s_ed[n].p[2] += rh[1] * 200.0f;
            s_edSel = n;
            edSay("Copied");
        }
    }
    if ((pressed & ED_TRIANGLE) && o != NULL) {
        o->pal = -1;
        s_edSel = edStep(s_edSel, 1);
        edSay("Deleted");
    }
    if ((pressed & ED_CROSS) && o != NULL) {
        edLookSpot(eye, fwd, o->p);
        edSay("Moved to where you look");
    }
    if (pressed & ED_SELECT) {
        edSay(edSave() ? "Saved" : "Could not save");
    }
    if (pressed & ED_L3) {
        s_edHelp = !s_edHelp;
    }
    edApply();
    return (pressed & ED_START) != 0;
}

/* the help panel's lines (max of them, size chars each): the count written */
int ico_yay_edit_hud(char *lines, int max, int size)
{
    int n = 0;
    int used = 0;
    for (int k = 1; k < POOL; k++) {
        used += s_ed[k].pal >= 0;
    }
#define LINE(...) (n < max ? snprintf(lines + (n++) * size, (size_t)size, __VA_ARGS__) : 0)
    const EdObj *o = s_edSel >= 1 && s_edSel < POOL && s_ed[s_edSel].pal >= 0 ? &s_ed[s_edSel] : NULL;
    if (o != NULL) {
        LINE("Scene editor  -  object %d of %d: %s", s_edSel, used, kPalette[o->pal].name);
        LINE("at %.0f %.0f %.0f   turn %.0f   size %.2f   height %.2f", o->p[0], -o->p[1], o->p[2],
             o->yaw, o->s, o->s > 0.0f ? o->sy / o->s : 1.0f);
    } else {
        LINE("Scene editor  -  %d objects, none picked", used);
        LINE("Square adds: %s", kPalette[s_edPal].name);
    }
    if (s_edMsgUntil > s_edTicks && s_edMsg[0]) {
        LINE(">> %s", s_edMsg);
    }
    if (s_edHelp) {
        LINE("Camera: left stick move, right stick look, Up/Down rise/sink, R3 speed");
        LINE("Hold R1: left stick move it, right stick turn & raise, Up/Down size");
        LINE("Hold L1: right stick taller/flatter, left stick fine turn, Up/Down size");
        LINE("L2/R2 pick object   Left/Right change what it is   Square add   Circle copy");
        LINE("Triangle delete   Cross bring to where you look   Select save   Start back   L3 help");
    }
#undef LINE
    return n;
}

/* --- the trail's lane ---------------------------------------------------- */

/* the forest's trail runs straight along world z LANE_Z: there every trunk is
   at least 70 cm away (lane.py over the forest's collision).  While the pair
   run in from LANE_X0, Ico is eased back onto it at up to LANE_CM_S, so a
   player holding the stick to the right runs the pair up the trail without
   clipping a trunk (which lets go of Yorda's hand); a player steering on
   purpose still can, the ease is gentle */
#define LANE_Z -960.0f
#define LANE_X0 200.0f
#define LANE_X1 -6400.0f
#define LANE_CM_S 45.0f
/* on the sand, before the trees, the ease is firmer: after the watermelon
   the pair start nearer the water and must reach the trail's lane by its
   way in */
#define LANE_SAND_CM_S 110.0f
#define LANE_REACH 700.0f
static float s_laneLastX;

/* Yorda's shadow volume, kept off while the scene plays: her upper body's
   shadow fell on her own dress and legs, which drew them half grey, a ghost
   over the bright sand (and in the forest); put back as the scene ends */
static GObj *s_shadowGirl;
static void *s_girlShadow;

static int girlShadowOff(void)
{
    const char *e = getenv("ICO_YAY_GIRL_SHADOW_OFF");
    return e != 0 && *e == '1';
}

static void girlShadowPoll(void)
{
    if (!girlShadowOff() || girlGObj == 0 || GOBJ_SUB(girlGObj) == 0) {
        return;
    }
    if (s_shadowGirl != girlGObj) {
        s_shadowGirl = girlGObj;
        s_girlShadow = (void *)GOBJ_SUB(girlGObj)->shadow;
    }
    GOBJ_SUB(girlGObj)->shadow = 0;
}

static void girlShadowRestore(void)
{
    if (s_shadowGirl != 0 && s_shadowGirl == girlGObj && GOBJ_SUB(girlGObj) != 0 &&
        s_girlShadow != 0) {
        GOBJ_SUB(girlGObj)->shadow = s_girlShadow;
    }
    s_shadowGirl = 0;
    s_girlShadow = 0;
}

static void laneAssistPoll(void)
{
    if (!YAY_FOREST || boyGObj == 0 || s_beat != B_PULL) {
        return;
    }
    float b[3];
    rootOf(boyGObj, b);
    s_inTrees = b[0] < BEACH_ROCK_X;
    const float moved = s_laneLastX - b[0]; /* toward the trees */
    s_laneLastX = b[0];
    if (b[0] > LANE_X0 || b[0] < LANE_X1 || moved < 0.5f || moved > 60.0f) {
        return;
    }
    const float dz = LANE_Z - b[2];
    if (fabsf(dz) < 4.0f || fabsf(dz) > LANE_REACH) {
        return;
    }
    float step = (b[0] > BEACH_ROCK_X ? LANE_SAND_CM_S : LANE_CM_S) * (float)tickSeconds();
    if (step > fabsf(dz)) {
        step = fabsf(dz);
    }
    float p[4] = {b[0], b[1], b[2] + (dz > 0.0f ? step : -step), 0.0f};
    SetDirectRootPosition(boyGObj, p);
}

/* --- the scripted run (",") ---------------------------------------------- */

/* The pad's part played for the player: once both are up, R1 is held till
   Ico has her hand (pressed anew while he has not: she is called over), and
   then the stick is pushed to the picture's left, along the water's edge
   toward the open beach (+x), with R1 held on.  The game reads the stick against the camera, so it is worked
   out from the camera on screen and the run keeps its line while the shot
   changes. */
#define RUN_GRAB_HOLD 1.6  /* s R1 is held before it is pressed anew */
#define RUN_GRAB_GAP 0.2   /* s let go between */
#define RUN_START 0.35     /* s hand in hand before they set off */
#define RUN_RAMP 0.8f      /* s from a walk to the run */
#define RUN_WALK 0.55f     /* the stick's push as they set off */
#define RUN_STICK_TAKES 48 /* the player's stick past this stops the run */

/* The run follows the water's edge, which goes away from the open beach at an
   angle: where the sand is SHORE_Y high (+y is down), looked up along the
   beach once, as the run is asked, and rounded off. */
#define SHORE_Y 112.0f
#define SHORE_X0 -9000.0f
#define SHORE_STEP 500.0f
#define SHORE_N 54            /* to x 17500, where the cliffs come down to the sea */
#define SHORE_LAND_Z -1000.0f /* searched from the sand ... */
#define SHORE_SEA_Z -9000.0f  /* ... out to the sea */
#define SHORE_SEEK 100.0f
#define SHORE_ROUND 3         /* times it is averaged with its neighbours */
#define SHORE_AHEAD 900.0f    /* cm ahead they make for */
static float s_shoreZ[SHORE_N];

static void shoreFind(void)
{
    float last = -2200.0f;
    for (int i = 0; i < SHORE_N; i++) {
        float was = 0.0f;
        int have = 0;
        for (float z = SHORE_LAND_Z; z > SHORE_SEA_Z; z -= SHORE_SEEK) {
            ClipWork w;
            memset(&w, 0, sizeof(w));
            float p[4] = {SHORE_X0 + SHORE_STEP * (float)i, -1500.0f, z, 1.0f};
            GetLowerPlaneCollision(&w, p);
            if (w.floor.elem == 0) {
                have = 0;
                continue;
            }
            const float y = w.pt[2][1];
            if (y >= SHORE_Y) {
                last = have ? z + SHORE_SEEK * (y - SHORE_Y) / (y - was) : z;
                break;
            }
            was = y;
            have = 1;
        }
        s_shoreZ[i] = last;
    }
    for (int n = 0; n < SHORE_ROUND; n++) {
        float before = s_shoreZ[0];
        for (int i = 1; i < SHORE_N - 1; i++) {
            const float here = s_shoreZ[i];
            s_shoreZ[i] = 0.25f * before + 0.5f * here + 0.25f * s_shoreZ[i + 1];
            before = here;
        }
    }
}

static float shoreAt(float x)
{
    float k = (x - SHORE_X0) / SHORE_STEP;
    k = k < 0.0f ? 0.0f : k > (float)(SHORE_N - 1) - 0.001f ? (float)(SHORE_N - 1) - 0.001f : k;
    const int i = (int)k;
    return s_shoreZ[i] + (s_shoreZ[i + 1] - s_shoreZ[i]) * (k - (float)i);
}

static void runPad(IcoPadFrame *f)
{
    if (!s_run || !keysLive() || systemStatus[5] != 0 || s_beat == B_OUTRO || girlGObj == 0 ||
        s_eat != 3 || s_girlSat != 3) {
        return; /* off, paused, or they are not up yet */
    }
    if (abs((int)f->lx - ICO_PAD_STICK_CENTRE) > RUN_STICK_TAKES ||
        abs((int)f->ly - ICO_PAD_STICK_CENTRE) > RUN_STICK_TAKES) {
        s_run = 0;
        fprintf(stderr, "yay: the scripted run off (the player's stick)\n");
        return;
    }
    const double t = sceneSeconds();
    if (!ACTGame_FLAG_TETSUNAGI()) {
        s_runTookAt = -1.0;
        if (s_runGrabAt < 0.0) {
            s_runGrabAt = t;
        }
        if (fmod(t - s_runGrabAt, RUN_GRAB_HOLD + RUN_GRAB_GAP) < RUN_GRAB_HOLD) {
            f->buttons |= ICO_PAD_R1;
        }
        return;
    }
    f->buttons |= ICO_PAD_R1;
    s_runGrabAt = -1.0;
    if (s_runTookAt < 0.0) {
        s_runTookAt = t;
        shoreFind();
        fprintf(stderr, "yay: the scripted run: hand in hand at %.1f s\n", t);
    }
    float at[3];
    rootOf(boyGObj, at);
    if (at[0] > SHORE_X0 + SHORE_STEP * (float)(SHORE_N - 1) - SHORE_AHEAD) {
        s_run = 0;
        fprintf(stderr, "yay: the scripted run off (the beach's end)\n");
        return;
    }
    float dx = SHORE_AHEAD, dz = shoreAt(at[0] + SHORE_AHEAD) - at[2];
    const float d = sqrtf(dx * dx + dz * dz);
    dx /= d;
    dz /= d;
    const float on = (float)(t - s_runTookAt - RUN_START);
    float fx = s_lastTgt[0] - s_lastEye[0], fz = s_lastTgt[2] - s_lastEye[2];
    const float n = sqrtf(fx * fx + fz * fz);
    if (on < 0.0f || n < 1.0f) {
        return;
    }
    fx /= n;
    fz /= n;
    /* the camera's forward is (fx, fz) on the ground, its right (fz, -fx) */
    const float right = dx * fz - dz * fx;
    const float up = dx * fx + dz * fz;
    /* to the stick's square edge, not a circle's: at an angle a push of 127
       rounds to just under what the game takes for a run */
    const float most = fabsf(right) > fabsf(up) ? fabsf(right) : fabsf(up);
    const float full = 127.0f / (most > 0.7072f ? most : 0.7072f);
    const float push = (RUN_WALK + (1.0f - RUN_WALK) * smooth01(on / RUN_RAMP)) * full;
    f->lx = (unsigned char)(ICO_PAD_STICK_CENTRE + (int)lroundf(right * push));
    f->ly = (unsigned char)(ICO_PAD_STICK_CENTRE - (int)lroundf(up * push));
}

void ico_yay_host_poll(void)
{
    cameraLogPoll();
    autostartPoll();
    if (s_phase == PH_IDLE) {
        return;
    }
    const unsigned int now = ico_host_main_ticks();
    if (s_phase == PH_SWITCHING) {
        if (stage_no == s_stage && systemStatus[6] == 0) {
            s_phase = PH_PLAYING;
            s_upTick = now;
            s_nextLog = 0;
            s_girlSat = 0;
            s_camLive = 0;
            s_music = 0;
            s_musicAsked = 0;
            s_benchDone = 0;
            s_inTrees = 0;

            s_bars = 0;
            s_outroFaded = 0;
            s_lastPadTick = 0;
            s_eat = 0;
            s_slice = 0;
            s_handoff = 0;
            s_close = 0;
            s_closePresses = 0;
            s_shot = 0;
            s_shotAsked = -1;
            s_run = 0;
            s_runTookAt = s_runGrabAt = -1.0;
            s_runCam = 0.0f;
            s_girlStandAfter = 0.0;
            s_fovNow = CAM_FOV;
            setBeat(B_EAT);
            fprintf(stderr, "yay: the beach is up at Main tick %u\n", now);
            {
                GObj *fo = (GObj *)isysGObjSearchFromObjLayoutID(slotRow(0));
                if (YAY_FOREST) {
                    noteObjects();
                }
                if (fo != 0 && GOBJ_SUB(fo) != 0) {
                    const float *m = (const float *)GOBJ_SUB(fo)->nodeMtx;
                    fprintf(stderr,
                            "yay: the forest's matrix: %.3f %.3f %.3f %.3f / %.3f %.3f %.3f %.3f / "
                            "%.3f %.3f %.3f %.3f / %.1f %.1f %.1f %.1f\n",
                            m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10],
                            m[11], m[12], m[13], m[14], m[15]);
                } else {
                    fprintf(stderr, "yay: the forest is not up\n");
                }
            }
            loadRelativeScript(now);
        } else {
            const unsigned int t = now - s_startTick;
            if ((t > REACH_TICKS && systemStatus[6] == 0) || t > REACH_LIMIT) {
                fprintf(stderr, "yay: failed: the beach was not reached (stage %d)\n", stage_no);
                s_phase = PH_RETURNING;
                s_returnTick = now;
                RequestStageChangeSimple(TITLE_STAGE, 16.0f, 8.0f, 0, 0, 0);
            }
        }
        return;
    }
    if (s_phase == PH_PLAYING) {
        if (stage_no != s_stage || systemStatus[6] != 0) {
            return; /* End Game's change is under way */
        }
        laneAssistPoll();
        edApply();
        girlShadowPoll();
        sliceFall(sceneSeconds());
        beatsPoll();
        const unsigned int t = now - s_upTick;
        if (t >= s_nextLog) {
            logActors();
            s_nextLog = t + LOG_STEP;
        }
        return;
    }
    if (s_phase == PH_RETURNING && now - s_returnTick > RETURN_TICKS) {
        finish("fail-start, the title did not come back");
    }
}

/* --- the faces: blinks, and Ico's eating ---------------------------------- */

/* Both faces' first two morph targets are the eyelids (1 shut).  The game
   never blinks them here, so while the scene plays they are shut for a
   moment every few seconds, over whatever the motion has them at. */
#define LID_MORPHS 2
#define BLINK_SHUT 0.10f  /* s to close */
#define BLINK_HOLD 0.04f  /* s closed */
#define BLINK_OPEN 0.20f  /* s to open again */
#define BLINK_MIN 1.8f    /* s from one blink to the next, at least ... */
#define BLINK_VARY 3.0f   /* ... and up to this much more */
#define BLINK_TWICE 0.18f /* how often one is followed right away by another */
#define BLINK_AGAIN 0.42f /* s from the first to it */
/* the eyeballs' joints follow the head's; shut, the lids are a little inside
   the balls, which showed through: they are drawn back meanwhile */
#define EYE_AFTER_HEAD 1
#define EYES 2
#define EYE_BACK 0.4f /* cm, behind the lids */
typedef struct {
    double blinkAt;
    unsigned seed;
    float lidBase[LID_MORPHS], lidSet[LID_MORPHS];
} YayFace;
static YayFace s_girlFace = {.seed = 20011206u}, s_boyFace = {.blinkAt = 1.1, .seed = 20020220u};

/* Ico's mouth and eyes over the watermelon.  Its motion moves neither: the
   mouth stays shut, and the eyes are rolled down past the lids.  He bites
   every 90 of its frames; the times are seconds into one bite. */
#define MOUTH_OPEN 5    /* morph target: the mouth wide open */
#define MOUTH_PURSE 11  /* morph target: the lips drawn together */
#define EAT_BITE 3.0f   /* s from one bite to the next */
#define BITE_FROM 0.18f /* he opens up ... */
#define BITE_WIDE 0.42f /* ... wide, as he goes in ... */
#define BITE_SHUT 0.66f /* ... and bites */
#define BITE_AMOUNT 0.85f
#define CHEW_HZ 2.3f
#define CHEW_AMOUNT 0.34f
#define CHEW_PURSE 0.45f
#define CHEW_AFTER 1.6f   /* s he chews on once he gets up */
#define EAT_LIDS 0.10f    /* the lids lowered, looking at the melon */
#define EAT_GAZE 0.21f    /* rad the eyes look down from straight ahead */
#define EAT_GAZE_EASE 0.4f /* s into it, and out */

/* 0 .. 1, a sequence of its own: the game's rand() is left as it is */
static float blinkRandom(YayFace *f)
{
    f->seed = f->seed * 1664525u + 1013904223u;
    return (float)(f->seed >> 16) / 65535.0f;
}

/* how far the lids are shut by the blink, 0 .. 1 */
static float blinkNow(YayFace *f, double t)
{
    if (t < f->blinkAt - BLINK_MIN - BLINK_VARY) {
        f->blinkAt = 0.0; /* the scene started anew */
    }
    const float b = (float)(t - f->blinkAt);
    if (b >= BLINK_SHUT + BLINK_HOLD + BLINK_OPEN) {
        f->blinkAt = t + (blinkRandom(f) < BLINK_TWICE
                              ? BLINK_AGAIN - (BLINK_SHUT + BLINK_HOLD + BLINK_OPEN)
                              : BLINK_MIN + BLINK_VARY * blinkRandom(f));
        return 0.0f;
    }
    if (b < 0.0f) {
        return 0.0f;
    }
    return b < BLINK_SHUT + BLINK_HOLD
               ? smooth01(b / BLINK_SHUT)
               : 1.0f - smooth01((b - BLINK_SHUT - BLINK_HOLD) / BLINK_OPEN);
}

/* how far this is his eating face, 0 .. 1 */
static float eatingFace(double t)
{
    if (s_eat == 1) {
        return smooth01((float)(t - s_eatAt) / EAT_GAZE_EASE);
    }
    return s_eat == 2 ? 1.0f - smooth01((float)(t - s_eatEndAt) / EAT_GAZE_EASE) : 0.0f;
}

/* the eyeballs turned to look EAT_GAZE down from where the head faces, `on`
   of the way from where the motion has them */
static void eatingGaze(float *joints, int head, float on)
{
    const float *h = joints + head * 16;
    const float c = cosf(EAT_GAZE), n = sinf(EAT_GAZE);
    float want[3][3];
    for (int k = 0; k < 3; k++) { /* about the head's third axis, ear to ear */
        want[0][k] = h[k] * c + h[4 + k] * n;
        want[1][k] = h[4 + k] * c - h[k] * n;
        want[2][k] = h[8 + k];
    }
    for (int i = 0; i < EYES; i++) {
        float *e = joints + (head + EYE_AFTER_HEAD + i) * 16;
        for (int r = 0; r < 3; r++) {
            float v[3], len = 0.0f, was = 0.0f;
            for (int k = 0; k < 3; k++) {
                v[k] = e[r * 4 + k] + (want[r][k] - e[r * 4 + k]) * on;
                len += v[k] * v[k];
                was += e[r * 4 + k] * e[r * 4 + k];
            }
            const float to = len > 0.0f ? sqrtf(was / len) : 0.0f;
            for (int k = 0; k < 3; k++) {
                e[r * 4 + k] = v[k] * to;
            }
        }
    }
}

/* the mouth: wide as he goes in for a bite, chewing the rest of the time */
static void eatingMouth(Sub15C *d, double t)
{
    static int s_moved;
    float open = 0.0f, purse = 0.0f;
    float chew = s_eat == 1 ? 1.0f : 0.0f;
    if (s_eat >= 2) {
        const float since = (float)(t - s_eatEndAt);
        chew = since < CHEW_AFTER ? 1.0f - smooth01(since / CHEW_AFTER) : 0.0f;
    }
    if (chew <= 0.0f && !s_moved) {
        return;
    }
    const float at = fmodf((float)(t - s_eatAt), EAT_BITE);
    if (s_eat == 1 && at > BITE_FROM && at < BITE_SHUT) {
        open = BITE_AMOUNT * (at < BITE_WIDE
                                  ? smooth01((at - BITE_FROM) / (BITE_WIDE - BITE_FROM))
                                  : 1.0f - smooth01((at - BITE_WIDE) / (BITE_SHUT - BITE_WIDE)));
    } else if (chew > 0.0f) {
        const float w = 0.5f - 0.5f * cosf((at - BITE_SHUT) * CHEW_HZ * 6.2831853f);
        open = CHEW_AMOUNT * w * chew;
        purse = CHEW_PURSE * (1.0f - w) * chew;
        if (s_eat == 1 && at <= BITE_FROM) { /* swallowed: still before the bite */
            open *= 1.0f - smooth01(at / BITE_FROM);
            purse *= 1.0f - smooth01(at / BITE_FROM);
        }
    }
    d->morphWeight[MOUTH_OPEN] = open;
    d->morphWeight[MOUTH_PURSE] = purse;
    s_moved = chew > 0.0f;
}

/* His slice of the melon (watermelon_br01's flesh), a bite smaller each time
   his mouth shuts.  The stages are files of the player's own model pack, named
   by the part's hash plus the bites gone; without them (the folder "YAY
   watermelon" taken out) the slice is the game's own and stays whole. */
#define SLICE_BITES 5

static void eatSlice(double t)
{
    int gone = s_eat >= 2 ? SLICE_BITES : 0;
    if (s_eat == 1 && t - s_eatAt >= BITE_SHUT) {
        gone = 1 + (int)((t - s_eatAt - BITE_SHUT) / EAT_BITE);
        gone = gone > SLICE_BITES ? SLICE_BITES : gone;
    }
    modelpack_set_stage(SLICE_HASH, SLICE_HASH + (unsigned)gone);
}

/* --- Yorda, watching him eat --------------------------------------------- */

/* The ending's motion only holds her there.  Over it, while he eats, she
   breathes, and her head sways and goes a little with his.  Her eyes are open
   at first; later she shuts them, shy, and smiles, until they get up.  Her
   hands and the rest stay the motion's. */
#define GIRL_NODES 49 /* her skeleton, whose nodes these are: */
#define G_CHEST 1
#define G_NECK 34
#define G_HEAD 35
#define WATCH_IN 1.4f     /* s into it, and out as they get up */
#define WATCH_TILT 5.0f   /* degrees her head comes to tilt ... */
#define TILT_SLOW 9.0f    /* ... over so many s */
#define WATCH_WITH 0.55f  /* degrees her head goes for a cm of his */
#define WATCH_LAG 1.6f    /* 1/s: how soon it does */
#define G_SMILE 5         /* a morph target her face leaves empty: the scene's own */
#define G_FACE_PART 4     /* the model's part with the face */
#define G_FACE_MAX 397    /* its points, and its normals */
#define OPEN_LIDS 0.45f   /* of the motion's half-shut lids, opened at first */
#define SHY_AT 6.2f       /* s into the eating that the smile starts to come ... */
#define SHY_SMILE 2.2f    /* ... and how long it takes */
#define SHY_EYES_AT 6.9f  /* her eyes shut ... */
#define SHY_EYES 0.9f     /* ... softly, over so long */
#define SHY_LIDS 0.97f
#define SHY_SMILES 1.35f  /* how much of it */
#define SHY_UP 4.5f       /* degrees her chin comes up with it ... */
#define SHY_TILT 3.0f     /* ... and to the side */

static float dot3(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void cross3(float *o, const float *a, const float *b)
{
    const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
    o[0] = x;
    o[1] = y;
}

static float unit3(float *o, const float *v)
{
    const float n = sqrtf(dot3(v, v));
    for (int k = 0; k < 3; k++) {
        o[k] = n > 1e-6f ? v[k] / n : 0.0f;
    }
    return n;
}

/* a node and all that hangs from it turned about the node, by degrees about
   an axis of the world */
static void turnBy(Sub15C *d, int node, const float *about, float degrees)
{
    float *joints = (float *)(ICO_WORD)d->nodeMtx;
    unsigned char in[GIRL_NODES] = {0};
    const float at[3] = {joints[node * 16 + 12], joints[node * 16 + 13], joints[node * 16 + 14]};
    const float c = cosf(degrees * 0.017453292f), s = sinf(degrees * 0.017453292f);
    float axis[3];
    unit3(axis, about);
    for (int i = node; i < GIRL_NODES; i++) {
        const int up = d->skel[i].parent;
        in[i] = i == node || (up >= node && up < i && in[up]);
        if (!in[i]) {
            continue;
        }
        for (int r = 0; r < 4; r++) {
            float *m = joints + i * 16 + r * 4, v[3], x[3];
            for (int k = 0; k < 3; k++) {
                v[k] = r == 3 ? m[k] - at[k] : m[k];
            }
            cross3(x, axis, v);
            const float a = dot3(axis, v) * (1.0f - c);
            for (int k = 0; k < 3; k++) {
                m[k] = v[k] * c + x[k] * s + axis[k] * a + (r == 3 ? at[k] : 0.0f);
            }
        }
    }
}

/* Her smile, lips together, a morph target of the scene's own: the corners of
   the mouth go out, up and a little back, the lips draw thinner between them,
   and the cheeks and the lids under the eyes come up.  It is worked out from
   where the points of her face are at rest (cm, the model's: +y up, +z out of
   the face), and the normals turn with it, or the light would still fall on
   the old mouth. */
#define LIPS_Y 147.05f
#define LIPS_X 2.2f /* the corner */
static PObjMorph s_smile[G_FACE_MAX * 2 + 1] __attribute__((aligned(16)));

static float bell(float dx, float dy, float size)
{
    return expf(-(dx * dx + dy * dy) / (size * size));
}

static void smileAt(const float *v, float *o)
{
    const float x = fabsf(v[0]), side = v[0] < 0.0f ? -1.0f : 1.0f, y = v[1] - LIPS_Y;
    const float s = x < LIPS_X ? x / LIPS_X : 1.0f;
    const float lip = bell(x < LIPS_X ? 0.0f : x - LIPS_X, y, 1.5f);
    const float cheek = bell(x - 3.7f, v[1] - 149.6f, 1.7f);
    const float lid = bell(x - 3.5f, v[1] - 151.6f, 0.9f);
    const float face = smooth01((v[2] + 5.0f) / 2.0f); /* not the back of the head */
    /* the under lip up to the upper one, which it does not quite meet */
    const float meet = bell(x, 0.0f, 1.3f) * bell(0.0f, y + 0.2f, 0.35f);
    o[0] = side * (0.34f * s * lip + 0.08f * cheek) * face;
    o[1] = ((0.44f * s * s - 0.05f) * lip - 0.14f * y * lip + 0.30f * cheek + 0.14f * lid +
            0.13f * meet) * face;
    o[2] = (-0.26f * s * s * lip + 0.26f * cheek) * face;
}

static int smileReady(Sub15C *d)
{
    struct PObjModel *mo = d->model;
    if (d->morphNum <= G_SMILE || mo == 0 || mo->partCount <= G_FACE_PART) {
        return 0;
    }
    PObjPart *p = &mo->parts[G_FACE_PART];
    if (p->morphs == 0 || p->morphCount <= G_SMILE || p->vtxSave == 0 || p->nrmSave == 0 ||
        p->vtxCount > G_FACE_MAX || p->nrmCount != p->vtxCount) {
        return 0;
    }
    if (p->morphs[G_SMILE] == s_smile) {
        return 1;
    }
    if (p->morphs[G_SMILE] != 0 && p->morphs[G_SMILE]->index != -1) {
        return 0; /* not empty after all */
    }
    int n = 0;
    for (int i = 0; i < (int)p->vtxCount; i++) {
        const float *v = (const float *)(p->vtxSave + i * 16);
        const float *was = (const float *)(p->nrmSave + i * 16);
        float to[3], turn[3];
        smileAt(v, to);
        /* a surface moved by u(p) has its normal turned by -(du/dp)^T n */
        for (int k = 0; k < 3; k++) {
            float a[3] = {v[0], v[1], v[2]}, b[3] = {v[0], v[1], v[2]}, ua[3], ub[3];
            a[k] -= 0.05f;
            b[k] += 0.05f;
            smileAt(a, ua);
            smileAt(b, ub);
            turn[k] = was[k];
            for (int j = 0; j < 3; j++) {
                turn[k] -= (ub[j] - ua[j]) / 0.1f * was[j];
            }
        }
        const float len = sqrtf(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2]);
        for (int k = 0; k < 3; k++) {
            turn[k] = len > 0.001f ? turn[k] / len - was[k] : 0.0f;
        }
        const float *const moves[2] = {turn, to};
        for (int k = 0; k < 2; k++) {
            if (fabsf(moves[k][0]) + fabsf(moves[k][1]) + fabsf(moves[k][2]) < 0.005f) {
                continue;
            }
            memcpy(s_smile[n].delta, moves[k], sizeof(s_smile[n].delta));
            s_smile[n].isVertex = (float)k;
            s_smile[n].index = i;
            n++;
        }
    }
    s_smile[n].index = -1;
    p->morphs[G_SMILE] = s_smile;
    return 1;
}

/* how far she is into watching him, 0 .. 1 */
static float watching(double t)
{
    if (s_eat == 1) {
        return smooth01((float)(t - s_eatAt) / WATCH_IN);
    }
    return s_eat == 2 || s_eat == 3 ? 1.0f - smooth01((float)(t - s_eatEndAt) / WATCH_IN) : 0.0f;
}

static void watchHim(Sub15C *d, double when, float on)
{
    static float s_him, s_himWas; /* the height of his head: as she follows it, and at first */
    static double s_since = -1.0;
    const float t = (float)when, into = (float)(when - s_eatAt);
    if (on <= 0.0f || boyGObj == 0) {
        return;
    }
    float him[3], ear[3], up[3], out[3];
    headOf(boyGObj, him);
    const float shy = smooth01((into - SHY_AT) / SHY_SMILE);
    if (smileReady(d)) {
        d->morphWeight[G_SMILE] = SHY_SMILES * shy * on;
    }
    if (s_since != s_eatAt) {
        s_since = s_eatAt;
        s_him = s_himWas = him[1];
    }
    const float k = WATCH_LAG * (float)tickSeconds();
    s_him += (him[1] - s_him) * (k < 1.0f ? k : 1.0f);
    /* slow, and never the same twice: periods that do not meet */
    const float nod = WATCH_WITH * (s_him - s_himWas) + 0.7f * sinf(t * 0.83f + 2.0f) +
                      0.3f * sinf(t * 1.9f) - SHY_UP * shy;
    const float turn = 1.1f * sinf(t * 0.47f + 0.5f);
    const float tilt = -WATCH_TILT * smooth01(into / TILT_SLOW) - SHY_TILT * shy + 1.0f * sinf(t * 0.59f) + 0.3f * sinf(t * 1.43f + 1.0f);
    const float *head = (const float *)(ICO_WORD)d->nodeMtx + G_HEAD * 16;
    turnBy(d, G_CHEST, head + 8, 0.7f * sinf(t * 1.5f) * on); /* a breath */
    for (int i = 0; i < 2; i++) { /* the neck takes some of it, the head the rest */
        const int node = i == 0 ? G_NECK : G_HEAD;
        const float share = (i == 0 ? 0.45f : 0.55f) * on;
        memcpy(up, head, sizeof(up));
        memcpy(out, head + 4, sizeof(out));
        memcpy(ear, head + 8, sizeof(ear));
        turnBy(d, node, up, turn * share);
        turnBy(d, node, ear, nod * share);
        turnBy(d, node, out, tilt * share);
    }
}

/* motionOrientManager.c ExecMotionOrient, after an actor's motion has set
   its face, once a tick */
void ico_yay_face(void *self)
{
    if (self == 0 || !keysLive() || (self != (void *)girlGObj && self != (void *)boyGObj)) {
        return;
    }
    const int boy = self == (void *)boyGObj;
    YayFace *f = boy ? &s_boyFace : &s_girlFace;
    Sub15C *d = GOBJ_SUB((GObj *)self);
    if (d->morphNum <= (boy ? MOUTH_PURSE : LID_MORPHS) || d->morphWeight == 0) {
        return;
    }
    const double t = sceneSeconds();
    float shut = blinkNow(f, t);
    const float eating = boy ? eatingFace(t) : 0.0f;
    const float watch = !boy && d->skelNodeNum == GIRL_NODES ? watching(t) : 0.0f;
    const float shy = SHY_LIDS * watch * smooth01((float)(t - s_eatAt - SHY_EYES_AT) / SHY_EYES);
    if (watch > 0.0f && shut < shy) {
        shut = shy;
    }
    for (int i = 0; i < LID_MORPHS; i++) {
        /* a motion without face data leaves the weight as it was: then the
           lid's own place is the one kept from before */
        if (d->morphWeight[i] != f->lidSet[i]) {
            f->lidBase[i] = d->morphWeight[i];
        }
        float lid = f->lidBase[i];
        if (lid < EAT_LIDS * eating) {
            lid = EAT_LIDS * eating;
        }
        lid *= 1.0f - OPEN_LIDS * watch;
        f->lidSet[i] = lid + (1.0f - lid) * shut;
        d->morphWeight[i] = f->lidSet[i];
    }
    if (boy) {
        eatingMouth(d, t);
        eatSlice(t);
    }
    const int head = GetSkeltonFocusNode((GObj *)self, HEAD_FOCUS);
    if (head + EYE_AFTER_HEAD + EYES > d->nodeNum) {
        return;
    }
    /* the joints are worked out anew each tick */
    float *joints = (float *)(ICO_WORD)d->nodeMtx;
    if (eating > 0.0f) {
        eatingGaze(joints, head, eating);
    }
    if (!boy && d->skelNodeNum == GIRL_NODES) {
        watchHim(d, t, watch);
    }
    if (shut > 0.0f) {
        const float *out = joints + head * 16 + 4; /* out of the face */
        const float back = EYE_BACK * (shut < 0.5f ? shut * 2.0f : 1.0f);
        for (int i = 0; i < EYES; i++) {
            float *at = joints + (head + EYE_AFTER_HEAD + i) * 16 + 12;
            for (int k = 0; k < 3; k++) {
                at[k] -= out[k] * back;
            }
        }
    }
}

/* --- Yorda's hair -------------------------------------------------------- */

/* Her hair is cloth.  The beach's wind blows hard across the picture all the
   time, which suits the run; but sitting, looking down, it held the hair at
   her nape straight out.  So while she sits the wind is turned down to a
   breeze that comes and goes, and each column is pulled down as well as the
   way it lies on her head, with a slow swing of its own, a little after the
   column before it.  As they get up it all goes back to the game's. */
#define HAIR_HANG 0.60f    /* of the way from the head's pull to straight down */
#define HAIR_WIND 0.07f    /* what is left of the wind ... */
#define HAIR_GUST 0.24f    /* ... and what its gusts add */
#define HAIR_GUST_HZ 0.19f
#define HAIR_SWING 0.13f   /* against a pull of 1 */
#define HAIR_SWING_HZ 0.42f
#define HAIR_FRINGE 0.35f  /* how much of the swing the fringe takes: it keeps its shape */
#define HAIR_UP 2.5f       /* s back to the game's own as they get up */
static const float kSwing[3] = {-0.85f, 0.0f, 0.53f};

float ico_yay_hair(void *gobj, int node, int tight, float *rest, int nx)
{
    if (gobj == 0 || gobj != (void *)girlGObj || !keysLive() ||
        node != GetSkeltonFocusNode(girlGObj, HEAD_FOCUS)) {
        return 1.0f;
    }
    const float t = (float)sceneSeconds(), turn = 6.2831853f;
    const float calm =
        s_eat <= 1 ? 1.0f : 1.0f - smooth01((float)(sceneSeconds() - s_eatEndAt) / HAIR_UP);
    if (calm <= 0.0f) {
        return 1.0f;
    }
    const float gust = (0.5f + 0.5f * sinf(turn * HAIR_GUST_HZ * t)) *
                 (0.65f + 0.35f * sinf(turn * HAIR_GUST_HZ * 2.7f * t + 1.0f));
    const float hang = tight ? 0.0f : HAIR_HANG * calm;
    const float swing = (tight ? HAIR_FRINGE : 1.0f) * HAIR_SWING * calm;
    for (int i = 0; i < nx; i++) {
        float *v = rest + i * 4;
        const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (len < 0.001f) {
            continue;
        }
        const float at = swing * (sinf(turn * HAIR_SWING_HZ * t - 0.45f * (float)i) +
                                  0.4f * sinf(turn * HAIR_SWING_HZ * 2.1f * t - 0.8f * (float)i));
        float to[3], n = 0.0f;
        for (int k = 0; k < 3; k++) {
            to[k] = v[k] / len * (1.0f - hang) + (k == 1 ? hang : 0.0f) + kSwing[k] * at;
            n += to[k] * to[k];
        }
        n = sqrtf(n);
        for (int k = 0; k < 3 && n > 0.001f; k++) {
            v[k] = to[k] / n * len;
        }
    }
    return 1.0f + (HAIR_WIND + HAIR_GUST * gust - 1.0f) * calm;
}

/* --- the host ------------------------------------------------------------ */

static const UiPhotoEditor kEditor = {
    ico_yay_edit_available, ico_yay_edit_enter,  ico_yay_edit_exit,
    ico_yay_edit_grabbing,  ico_yay_edit_update, ico_yay_edit_hud,
};

void ico_yay_engine_install(void)
{
    ui_settings_set_yay_handler(ico_yay_start);
    ui_photo_set_editor(&kEditor);
    ico_input_set_scene_pad(runPad);
}
