/* critshape.h: a part of critters.c. The bodies of the small animals.
 *
 * Each is described by a few dozen rounded pieces (a thigh, a cheek, an ear) that flow into
 * one another where they meet; from that a closed skin is worked out once, when the first of its
 * kind is seen. Every corner of the skin remembers which bones carry it, its colour and how long
 * its fur is. x forward, y up, z to a side; 1 is about the length of the animal. */
enum { RABBIT, SQUIRREL, FROG, DRAGONFLY, HEDGEHOG, CRAB, DUCK, CAT, SPECIES };
enum { M_SKIN, M_SPINE, M_BEAD, M_WING };        /* what a corner belongs to */
#define BONES 18

typedef struct { float a[3], b[3], ra, rb; int flat; float s; u32 rgb; float fur, gloss, tag; int bone, both; } piece_t;     /* flat: 1 x, 2 y, 3 z is squeezed to s; both: 1 the same on the other side, 2 with the next bone */
typedef struct { signed char up; float at[3]; } bone_t;          /* what it hangs on, and where it turns */
typedef struct { float p[3], n[3]; u8 col[4], extra[4], bone[4], much[4]; } skin_t;      /* col: r g b, fur; extra: gloss, tag, what, - */
typedef struct { const piece_t *piece; int npiece; const bone_t *bone; int nbone; float cell, soft, size; } kind_t;

/* ---- rabbit */
#define R_FUR 0x9A7B5A
#define R_PALE 0xE9DDCB
static const bone_t rabbit_bone[] = { { -1, { -.22f, .08f, 0 } }, { 0, { -.08f, .22f, 0 } }, { 1, { .22f, .38f, 0 } }, { 2, { .27f, .52f, .045f } }, { 2, { .27f, .52f, -.045f } }, { 1, { .13f, .19f, .07f } }, { 1, { .13f, .19f, -.07f } },
    { 0, { -.20f, .22f, .12f } }, { 0, { -.20f, .22f, -.12f } }, { 7, { -.24f, .06f, .14f } }, { 8, { -.24f, .06f, -.14f } }, { 0, { -.40f, .28f, 0 } } };
static const piece_t rabbit_piece[] = {
    { { -.24f, .25f, 0 }, { -.10f, .255f, 0 }, .195f, .180f, 3, .92f, R_FUR, .040f, 0, 0, 0, 0 },
    { { -.05f, .235f, 0 }, { .13f, .245f, 0 }, .160f, .130f, 3, .92f, R_FUR, .038f, 0, 0, 1, 0 },
    { { -.18f, .13f, 0 }, { .06f, .15f, 0 }, .110f, .100f, 0, 1, R_PALE, .036f, 0, 0, 0, 0 },
    { { .17f, .20f, 0 }, { .21f, .27f, 0 }, .088f, .080f, 0, 1, 0xC9B094, .045f, 0, 0, 1, 0 },
    { { .15f, .29f, 0 }, { .26f, .39f, 0 }, .108f, .090f, 0, 1, R_FUR, .036f, 0, 0, 1, 0 },
    { { .29f, .455f, 0 }, { .395f, .425f, 0 }, .106f, .078f, 3, .88f, R_FUR, .020f, 0, 0, 2, 0 },
    { { .435f, .395f, 0 }, { .458f, .388f, 0 }, .052f, .042f, 0, 1, R_PALE, .010f, 0, 0, 2, 0 },
    { { .350f, .395f, .038f }, { .39f, .390f, .034f }, .060f, .050f, 0, 1, 0xBFA68A, .018f, 0, 0, 2, 1 },
    { { .268f, .53f, .045f }, { .222f, .66f, .062f }, .034f, .043f, 1, .40f, R_FUR, .008f, 0, 1, 3, 2 },
    { { .222f, .66f, .062f }, { .170f, .80f, .076f }, .043f, .020f, 1, .40f, R_FUR, .008f, 0, 1, 3, 2 },
    { { .140f, .19f, .065f }, { .180f, .06f, .066f }, .050f, .031f, 0, 1, R_FUR, .014f, 0, 0, 5, 2 },
    { { .185f, .032f, .066f }, { .235f, .026f, .067f }, .029f, .025f, 0, 1, R_PALE, .010f, 0, 0, 5, 2 },
    { { -.22f, .20f, .110f }, { -.11f, .14f, .135f }, .135f, .085f, 3, .62f, R_FUR, .030f, 0, 0, 7, 2 },
    { { -.24f, .037f, .135f }, { -.03f, .029f, .147f }, .037f, .030f, 0, 1, 0xC7AF92, .012f, 0, 0, 9, 2 },
    { { -.435f, .295f, 0 }, { -.455f, .325f, 0 }, .055f, .045f, 0, 1, 0xFFFFFF, .055f, 0, 0, 11, 0 } };

/* ---- squirrel */
#define S_FUR 0xB35A25
static const bone_t squirrel_bone[] = { { -1, { -.18f, .06f, 0 } }, { 0, { -.08f, .17f, 0 } }, { 1, { .20f, .28f, 0 } }, { 1, { .14f, .15f, .055f } }, { 1, { .14f, .15f, -.055f } }, { 0, { -.17f, .14f, .08f } }, { 0, { -.17f, .14f, -.08f } }, { 5, { -.18f, .04f, .09f } }, { 6, { -.18f, .04f, -.09f } },
    { 0, { -.29f, .15f, 0 } }, { 9, { -.47f, .24f, 0 } }, { 10, { -.56f, .46f, 0 } }, { 11, { -.53f, .68f, 0 } } };
static const piece_t squirrel_piece[] = {
    { { -.20f, .165f, 0 }, { .0f, .175f, 0 }, .122f, .110f, 3, .92f, S_FUR, .026f, 0, 0, 0, 0 },
    { { .02f, .175f, 0 }, { .15f, .195f, 0 }, .102f, .084f, 3, .92f, S_FUR, .024f, 0, 0, 1, 0 },
    { { -.12f, .10f, 0 }, { .14f, .135f, 0 }, .084f, .076f, 0, 1, 0xF6E9D6, .020f, 0, 0, 1, 0 },
    { { .15f, .22f, 0 }, { .22f, .285f, 0 }, .072f, .062f, 0, 1, S_FUR, .020f, 0, 0, 1, 0 },
    { { .195f, .195f, 0 }, { .235f, .24f, 0 }, .048f, .044f, 0, 1, 0xF6E9D6, .016f, 0, 0, 1, 0 },
    { { .245f, .315f, 0 }, { .32f, .300f, 0 }, .078f, .054f, 3, .9f, S_FUR, .012f, 0, 0, 2, 0 },
    { { .345f, .280f, 0 }, { .372f, .280f, 0 }, .036f, .027f, 0, 1, 0xEBCFAE, .007f, 0, 0, 2, 0 },
    { { .215f, .375f, .040f }, { .195f, .440f, .052f }, .024f, .017f, 1, .5f, S_FUR, .010f, 0, 1, 2, 1 },
    { { .195f, .440f, .052f }, { .182f, .500f, .058f }, .012f, .004f, 0, 1, 0x7C3A18, .022f, 0, 0, 2, 1 },
    { { .140f, .150f, .055f }, { .170f, .045f, .056f }, .034f, .021f, 0, 1, S_FUR, .010f, 0, 0, 3, 2 },
    { { .175f, .022f, .056f }, { .215f, .020f, .058f }, .020f, .015f, 0, 1, 0x8E4A22, .005f, 0, 0, 3, 2 },
    { { -.18f, .135f, .070f }, { -.08f, .095f, .085f }, .086f, .050f, 3, .65f, S_FUR, .020f, 0, 0, 5, 2 },
    { { -.18f, .026f, .085f }, { -.04f, .021f, .092f }, .026f, .020f, 0, 1, 0x9C5226, .007f, 0, 0, 7, 2 },
    { { -.30f, .150f, 0 }, { -.47f, .24f, 0 }, .040f, .055f, 0, 1, 0xA9501F, .060f, 0, 2, 9, 0 },
    { { -.47f, .24f, 0 }, { -.56f, .46f, 0 }, .055f, .074f, 0, 1, 0xAE5622, .085f, 0, 2, 10, 0 },
    { { -.56f, .46f, 0 }, { -.53f, .68f, 0 }, .074f, .070f, 0, 1, 0xB65E27, .095f, 0, 2, 11, 0 },
    { { -.53f, .68f, 0 }, { -.62f, .79f, 0 }, .070f, .036f, 0, 1, 0xC97436, .090f, 0, 2, 12, 0 } };

/* ---- frog */
#define F_SKIN 0x5E9E34
#define F_PALE 0xE6E8B4
static const bone_t frog_bone[] = { { -1, { 0, .16f, 0 } }, { 0, { .10f, .20f, 0 } }, { 1, { .20f, .13f, 0 } }, { 0, { .15f, .15f, .16f } }, { 0, { .15f, .15f, -.16f } }, { 0, { -.24f, .15f, .10f } }, { 0, { -.24f, .15f, -.10f } },
    { 5, { .05f, .13f, .285f } }, { 6, { .05f, .13f, -.285f } }, { 7, { -.24f, .045f, .285f } }, { 8, { -.24f, .045f, -.285f } } };
static const piece_t frog_piece[] = {
    { { -.23f, .165f, 0 }, { .04f, .20f, 0 }, .140f, .185f, 2, .78f, F_SKIN, 0, .7f, 0, 0, 0 },
    { { .09f, .215f, 0 }, { .26f, .205f, 0 }, .180f, .128f, 2, .72f, F_SKIN, 0, .7f, 0, 1, 0 },
    { { .32f, .188f, .035f }, { .345f, .185f, 0 }, .085f, .080f, 2, .75f, F_SKIN, 0, .7f, 0, 1, 1 },
    { { -.16f, .095f, 0 }, { .14f, .110f, 0 }, .120f, .130f, 2, .55f, F_PALE, 0, .4f, 0, 0, 0 },
    { { .20f, .125f, 0 }, { .29f, .135f, 0 }, .110f, .080f, 2, .60f, F_PALE, 0, .5f, 0, 2, 0 },
    { { .185f, .300f, .105f }, { .215f, .305f, .115f }, .060f, .056f, 0, 1, F_SKIN, 0, .8f, 0, 1, 1 },
    { { .150f, .145f, .165f }, { .170f, .050f, .245f }, .047f, .029f, 0, 1, F_SKIN, 0, .6f, 0, 3, 2 },
    { { .170f, .024f, .250f }, { .245f, .014f, .275f }, .027f, .013f, 0, 1, 0x86B84E, 0, .5f, 0, 3, 2 },
    { { .175f, .022f, .250f }, { .215f, .013f, .325f }, .020f, .012f, 0, 1, 0x86B84E, 0, .5f, 0, 3, 2 },
    { { -.235f, .150f, .110f }, { .035f, .135f, .270f }, .078f, .060f, 0, 1, F_SKIN, 0, .7f, 0, 5, 2 },
    { { .045f, .115f, .290f }, { -.235f, .050f, .285f }, .051f, .030f, 0, 1, F_SKIN, 0, .7f, 0, 7, 2 },
    { { -.240f, .028f, .285f }, { -.03f, .018f, .345f }, .026f, .020f, 0, 1, 0x86B84E, 0, .5f, 0, 9, 2 },
    { { -.03f, .017f, .345f }, { .085f, .011f, .395f }, .020f, .010f, 0, 1, 0x86B84E, 0, .5f, 0, 9, 2 },
    { { -.03f, .017f, .345f }, { .115f, .011f, .335f }, .020f, .010f, 0, 1, 0x86B84E, 0, .5f, 0, 9, 2 } };

/* ---- dragonfly; its wings are made by hand */
static const bone_t fly_bone[] = { { -1, { 0, 0, 0 } }, { 0, { .25f, .01f, 0 } }, { 0, { .08f, 0, 0 } }, { 0, { .20f, .045f, .03f } }, { 0, { .20f, .045f, -.03f } }, { 0, { .11f, .04f, .03f } }, { 0, { .11f, .04f, -.03f } } };
static const piece_t fly_piece[] = {
    { { .10f, .0f, 0 }, { .22f, .015f, 0 }, .056f, .052f, 3, .85f, 0x2E86C8, 0, .6f, 1, 0, 0 },
    { { .300f, .012f, 0 }, { .312f, .010f, 0 }, .036f, .034f, 0, 1, 0x2A6E9C, 0, .6f, 1, 1, 0 },
    { { .070f, .0f, 0 }, { -.18f, -.004f, 0 }, .034f, .021f, 0, 1, 0x3C9CDE, 0, .6f, 1, 2, 0 },
    { { -.18f, -.004f, 0 }, { -.52f, -.012f, 0 }, .021f, .021f, 0, 1, 0x3C9CDE, 0, .6f, 1, 2, 0 },
    { { -.53f, -.012f, 0 }, { -.58f, -.014f, 0 }, .024f, .014f, 0, 1, 0x3C9CDE, 0, .6f, 1, 2, 0 } };

/* ---- hedgehog; its spines are set on the skin afterwards */
static const bone_t hog_bone[] = { { -1, { 0, .18f, 0 } }, { 0, { .20f, .16f, 0 } }, { 0, { .14f, .11f, .09f } }, { 0, { .14f, .11f, -.09f } }, { 0, { -.18f, .11f, .10f } }, { 0, { -.18f, .11f, -.10f } } };
static const piece_t hog_piece[] = {
    { { -.16f, .205f, 0 }, { .11f, .200f, 0 }, .200f, .180f, 0, 1, 0x5C4632, 0, 0, 0, 0, 0 },
    { { -.18f, .115f, 0 }, { .14f, .110f, 0 }, .125f, .115f, 0, 1, 0xA98B68, .040f, 0, 0, 0, 0 },
    { { .20f, .160f, 0 }, { .32f, .140f, 0 }, .130f, .088f, 0, 1, 0xB99A74, .022f, 0, 0, 1, 0 },
    { { .35f, .122f, 0 }, { .470f, .108f, 0 }, .062f, .022f, 0, 1, 0x927150, .010f, 0, 0, 1, 0 },
    { { .262f, .240f, .078f }, { .255f, .262f, .088f }, .032f, .028f, 1, .5f, 0x8A6A4C, .006f, 0, 1, 1, 1 },
    { { .140f, .080f, .085f }, { .150f, .028f, .090f }, .034f, .027f, 0, 1, 0x6E523A, .008f, 0, 0, 2, 2 },
    { { .150f, .020f, .090f }, { .195f, .016f, .092f }, .021f, .016f, 0, 1, 0x5F4632, 0, 0, 0, 2, 2 },
    { { -.180f, .080f, .100f }, { -.175f, .028f, .105f }, .038f, .028f, 0, 1, 0x6E523A, .008f, 0, 0, 4, 2 },
    { { -.175f, .020f, .105f }, { -.115f, .016f, .108f }, .022f, .017f, 0, 1, 0x5F4632, 0, 0, 0, 4, 2 } };

/* ---- crab */
#define C_SHELL 0xD8502A
static const bone_t crab_bone[] = { { -1, { 0, .2f, 0 } }, { 0, { .12f, .18f, .24f } }, { 0, { .12f, .18f, -.24f } }, { 1, { .29f, .185f, .355f } }, { 2, { .29f, .185f, -.355f } },
    { 0, { .09f, .18f, .24f } }, { 0, { .09f, .18f, -.24f } }, { 0, { .01f, .18f, .26f } }, { 0, { .01f, .18f, -.26f } }, { 0, { -.07f, .18f, .25f } }, { 0, { -.07f, .18f, -.25f } }, { 0, { -.14f, .18f, .22f } }, { 0, { -.14f, .18f, -.22f } } };
#define LEG(b, x0, z0, x1, z1, x2, z2) { { x0, .185f, z0 }, { x1, .30f, z1 }, .037f, .029f, 0, 1, 0xDD6238, 0, .5f, 0, b, 2 }, { { x1, .30f, z1 }, { x2, .010f, z2 }, .028f, .009f, 0, 1, 0xE88A58, 0, .5f, 0, b, 2 }
static const piece_t crab_piece[] = {
    { { -.01f, .225f, -.150f }, { -.01f, .225f, .150f }, .205f, .205f, 2, .52f, C_SHELL, 0, .8f, 1, 0, 0 },
    { { .10f, .220f, -.110f }, { .10f, .220f, .110f }, .130f, .130f, 2, .52f, C_SHELL, 0, .8f, 1, 0, 0 },
    { { .0f, .165f, -.12f }, { .0f, .165f, .12f }, .170f, .170f, 2, .45f, 0xF3D9B4, 0, .4f, 0, 0, 0 },
    { { .12f, .180f, .240f }, { .28f, .185f, .350f }, .045f, .042f, 0, 1, C_SHELL, 0, .7f, 0, 1, 2 },
    { { .31f, .190f, .345f }, { .420f, .195f, .275f }, .072f, .064f, 2, .72f, 0xE0572E, 0, .8f, 0, 3, 2 },
    { { .440f, .215f, .265f }, { .555f, .205f, .165f }, .037f, .009f, 0, 1, 0xF6D3B0, 0, .8f, 0, 3, 2 },
    { { .430f, .165f, .230f }, { .515f, .175f, .130f }, .029f, .008f, 0, 1, 0xF6D3B0, 0, .8f, 0, 3, 2 },
    { { .205f, .250f, .065f }, { .235f, .345f, .078f }, .019f, .018f, 0, 1, 0xE88A58, 0, .5f, 0, 0, 1 },
    LEG(5, .09f, .24f, .20f, .46f, .27f, .62f), LEG(7, .01f, .26f, .04f, .52f, .06f, .72f), LEG(9, -.07f, .25f, -.13f, .50f, -.17f, .69f), LEG(11, -.14f, .22f, -.28f, .41f, -.36f, .57f) };

/* ---- duck; y 0 is the surface of the water */
static const bone_t duck_bone[] = { { -1, { 0, .05f, 0 } }, { 0, { .20f, .12f, 0 } }, { 1, { .32f, .35f, 0 } }, { 0, { -.36f, .10f, 0 } }, { 0, { .06f, .16f, .12f } }, { 0, { .06f, .16f, -.12f } } };
static const piece_t duck_piece[] = {
    { { -.20f, .055f, 0 }, { .10f, .055f, 0 }, .165f, .160f, 0, 1, 0xFFFFFF, 0, .1f, 0, 0, 0 },
    { { .14f, .070f, 0 }, { .21f, .095f, 0 }, .140f, .115f, 0, 1, 0xFFFFFF, 0, .1f, 0, 0, 0 },
    { { -.34f, .105f, 0 }, { -.47f, .165f, 0 }, .095f, .035f, 2, .8f, 0xFFFFFF, 0, .1f, 0, 3, 0 },
    { { -.45f, .160f, 0 }, { -.575f, .190f, 0 }, .040f, .014f, 2, .5f, 0xFFFFFF, 0, .1f, 0, 3, 0 },
    { { .235f, .125f, 0 }, { .305f, .325f, 0 }, .078f, .056f, 0, 1, 0xFFFFFF, 0, .3f, 0, 1, 0 },
    { { .320f, .385f, 0 }, { .372f, .383f, 0 }, .077f, .066f, 0, 1, 0xFFFFFF, 0, .3f, 0, 2, 0 },
    { { .430f, .368f, 0 }, { .545f, .345f, 0 }, .038f, .038f, 2, .36f, 0xE9B23A, 0, .6f, 1, 2, 0 },
    { { .010f, .150f, .118f }, { -.18f, .165f, .110f }, .092f, .080f, 3, .42f, 0xFFFFFF, 0, .1f, .5f, 4, 2 },
    { { -.18f, .165f, .110f }, { -.40f, .180f, .045f }, .080f, .022f, 3, .42f, 0xFFFFFF, 0, .1f, .5f, 4, 2 } };

/* ---- cat: its colours are masks here (red: white fur, green: pink skin), the coat itself is painted in critters.c */
#define C_FUR 0x000000
#define C_WHITE 0xFF0000
static const bone_t cat_bone[] = { { -1, { -.10f, .34f, 0 } }, { 0, { -.05f, .35f, 0 } }, { 1, { .235f, .44f, 0 } }, { 1, { .145f, .355f, .062f } }, { 1, { .145f, .355f, -.062f } }, { 3, { .085f, .205f, .064f } }, { 4, { .085f, .205f, -.064f } },
    { 0, { -.245f, .325f, .070f } }, { 0, { -.245f, .325f, -.070f } }, { 7, { -.180f, .200f, .078f } }, { 8, { -.180f, .200f, -.078f } }, { 9, { -.275f, .100f, .072f } }, { 10, { -.275f, .100f, -.072f } },
    { 0, { -.345f, .375f, 0 } }, { 13, { -.450f, .430f, 0 } }, { 14, { -.520f, .545f, 0 } }, { 5, { .160f, .055f, .062f } }, { 6, { .160f, .055f, -.062f } } };
static const piece_t cat_piece[] = {
    { { -.255f, .345f, 0 }, { -.09f, .350f, 0 }, .112f, .108f, 3, .90f, C_FUR, .020f, 0, 0, 0, 0 },
    { { -.05f, .350f, 0 }, { .155f, .360f, 0 }, .108f, .113f, 3, .90f, C_FUR, .020f, 0, 0, 1, 0 },
    { { -.15f, .310f, 0 }, { .08f, .315f, 0 }, .094f, .096f, 3, .92f, C_FUR, .020f, 0, 0, 0, 0 },
    { { .185f, .325f, 0 }, { .235f, .390f, 0 }, .082f, .074f, 0, 1, C_WHITE, .028f, 0, 0, 1, 0 },
    { { .160f, .390f, 0 }, { .255f, .465f, 0 }, .096f, .088f, 0, 1, C_FUR, .020f, 0, 0, 1, 0 },
    { { .295f, .537f, 0 }, { .345f, .530f, 0 }, .124f, .120f, 2, .94f, C_FUR, .012f, 0, 0, 2, 0 },
    { { .350f, .497f, .052f }, { .385f, .490f, .044f }, .068f, .056f, 0, 1, C_FUR, .012f, 0, 0, 2, 1 },
    { { .425f, .487f, .021f }, { .443f, .484f, .021f }, .038f, .033f, 0, 1, C_WHITE, .006f, 0, 0, 2, 1 },
    { { .405f, .462f, 0 }, { .425f, .462f, 0 }, .036f, .029f, 0, 1, C_WHITE, .008f, 0, 0, 2, 0 },
    { { .390f, .535f, 0 }, { .440f, .507f, 0 }, .046f, .028f, 0, 1, C_FUR, .004f, 0, 0, 2, 0 },
    { { .300f, .620f, .066f }, { .288f, .712f, .092f }, .056f, .012f, 1, .42f, C_FUR, .008f, 0, 1, 2, 1 },
    { { .140f, .345f, .060f }, { .088f, .210f, .064f }, .062f, .037f, 3, .80f, C_FUR, .012f, 0, 0, 3, 2 },
    { { .088f, .208f, .064f }, { .155f, .070f, .062f }, .036f, .028f, 0, 1, C_FUR, .009f, 0, 0, 5, 2 },
    { { .160f, .050f, .062f }, { .163f, .034f, .062f }, .029f, .030f, 0, 1, C_WHITE, .008f, 0, 0, 16, 2 },
    { { .170f, .027f, .062f }, { .200f, .025f, .063f }, .034f, .032f, 2, .85f, C_WHITE, .008f, 0, 0, 16, 2 },
    { { -.245f, .325f, .062f }, { -.180f, .210f, .080f }, .098f, .055f, 3, .60f, C_FUR, .016f, 0, 0, 7, 2 },
    { { -.182f, .195f, .078f }, { -.272f, .108f, .072f }, .044f, .029f, 0, 1, C_FUR, .010f, 0, 0, 9, 2 },
    { { -.274f, .098f, .072f }, { -.254f, .045f, .072f }, .028f, .027f, 0, 1, C_FUR, .008f, 0, 0, 11, 2 },
    { { -.248f, .027f, .072f }, { -.215f, .025f, .073f }, .034f, .032f, 2, .85f, C_WHITE, .008f, 0, 0, 11, 2 },
    { { -.335f, .370f, 0 }, { -.450f, .430f, 0 }, .040f, .036f, 0, 1, C_FUR, .018f, 0, 0, 13, 0 },
    { { -.450f, .430f, 0 }, { -.520f, .545f, 0 }, .036f, .036f, 0, 1, C_FUR, .020f, 0, 0, 14, 0 },
    { { -.520f, .545f, 0 }, { -.515f, .670f, 0 }, .036f, .033f, 0, 1, C_FUR, .020f, 0, 0, 15, 0 },
    { { -.513f, .690f, 0 }, { -.500f, .725f, 0 }, .032f, .022f, 0, 1, C_WHITE, .020f, 0, 0, 15, 0 } };

#define KIND(n, cell, soft, size) { n##_piece, sizeof n##_piece / sizeof(piece_t), n##_bone, sizeof n##_bone / sizeof(bone_t), cell, soft, size }
static const kind_t kinds[SPECIES] = { KIND(rabbit, .0135f, 62, 200), KIND(squirrel, .0120f, 70, 178), KIND(frog, .0115f, 75, 124), KIND(fly, .0095f, 110, 215), KIND(hog, .0135f, 60, 178), KIND(crab, .0110f, 90, 104), KIND(duck, .0135f, 62, 262), KIND(cat, .0110f, 78, 262) };

/* ------------------------------------------------------------ the skin */
static skin_t *skin; static int nskin, skincap; static u16 *six; static int nsix, sixcap;
static int corner(const float *p, const float *n, u32 rgb, float fur, float gloss, float tag, int what, int bone) {
    skin_t *s; if (nskin == skincap) { skincap = skincap ? skincap * 2 : 16384; skin = realloc(skin, sizeof *skin * skincap); }
    s = &skin[nskin]; memset(s, 0, sizeof *s); memcpy(s->p, p, 12); memcpy(s->n, n, 12); s->col[0] = (u8)(rgb >> 16); s->col[1] = (u8)(rgb >> 8); s->col[2] = (u8)rgb; s->col[3] = (u8)(fur * 2000 > 255 ? 255 : fur * 2000);
    s->extra[0] = (u8)(gloss * 255); s->extra[1] = (u8)(tag * 100); s->extra[2] = (u8)(what * 40); s->bone[0] = (u8)bone; s->much[0] = 255; return nskin++;
}
static void tri(int a, int b, int c) { if (nsix + 3 > sixcap) { sixcap = sixcap ? sixcap * 2 : 65536; six = realloc(six, sizeof *six * sixcap); } six[nsix++] = (u16)a; six[nsix++] = (u16)b; six[nsix++] = (u16)c; }

static piece_t all[48]; static int nall;
static float near_piece(const piece_t *q, const float *p) {      /* how far it is from it */
    float w[3], d[3], l = 0, t = 0, r; int k;
    for (k = 0; k < 3; k++) { float m = (q->a[k] + q->b[k]) / 2; w[k] = q->flat == k + 1 ? m + (p[k] - m) / q->s : p[k]; d[k] = q->b[k] - q->a[k]; l += d[k] * d[k]; t += (w[k] - q->a[k]) * d[k]; }
    t = l > 0 ? clampf(t / l, 0, 1) : 0; for (r = 0, k = 0; k < 3; k++) { float e = w[k] - q->a[k] - d[k] * t; r += e * e; }
    return (sqrtf(r) - q->ra - (q->rb - q->ra) * t) * (q->flat ? q->s : 1);
}
static float shape(const kind_t *k, const float *p) { float s = 0, least = 1e9f, d[48]; int i; for (i = 0; i < nall; i++) { d[i] = near_piece(&all[i], p); if (d[i] < least) least = d[i]; } for (i = 0; i < nall; i++) { float e = (d[i] - least) * k->soft; if (e < 12) s += expf(-e); } return least - logf(s) / k->soft; }
static void slope(const kind_t *k, const float *p, float *n) { float l = 0; int i; for (i = 0; i < 3; i++) { float a[3], b[3]; memcpy(a, p, 12); memcpy(b, p, 12); a[i] += .003f; b[i] -= .003f; n[i] = shape(k, a) - shape(k, b); l += n[i] * n[i]; } l = sqrtf(l) + 1e-9f; for (i = 0; i < 3; i++) n[i] /= l; }
static void dress(const kind_t *k, int c) {        /* whose colour it has, and which bones carry it */
    skin_t *s = &skin[c]; float d[48], least = 1e9f, bone[BONES] = { 0 }, col[3] = { 0 }, fur = 0, gloss = 0, tag = 0, sum = 0, all_ = 0; int i, j;
    for (i = 0; i < nall; i++) { d[i] = near_piece(&all[i], s->p); if (d[i] < least) least = d[i]; }
    for (i = 0; i < nall; i++) { const piece_t *q = &all[i]; float w = expf(-(d[i] - least) * k->soft * 1.15f), v = w * w; bone[q->bone] += w; col[0] += v * (q->rgb >> 16); col[1] += v * (q->rgb >> 8 & 255); col[2] += v * (q->rgb & 255); fur += v * q->fur; gloss += v * q->gloss; tag += v * q->tag; sum += v; }
    for (j = 0; j < 3; j++) s->col[j] = (u8)(col[j] / sum); s->col[3] = (u8)clampf(fur / sum * 2000, 0, 255); s->extra[0] = (u8)(gloss / sum * 255); s->extra[1] = (u8)(tag / sum * 100); s->extra[2] = M_SKIN;
    for (j = 0; j < 4; j++) { int best = 0; for (i = 1; i < BONES; i++) if (bone[i] > bone[best]) best = i; s->bone[j] = (u8)best; d[j] = bone[best]; all_ += d[j]; bone[best] = -1; if (d[j] < 0) { all_ -= d[j]; d[j] = 0; s->bone[j] = 0; } }
    for (i = 255, j = 3; j >= 0; j--) { s->much[j] = j ? (u8)(d[j] / all_ * 255 + .5f) : (u8)i; i -= s->much[j]; }
}
static void wrap(const kind_t *k) {        /* the skin: a net over the cells the surface runs through */
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, c = k->cell, *f; int n[3], i, j, l, a, *id, x, y, z;
    for (nall = i = 0; i < k->npiece; i++) { all[nall++] = k->piece[i]; if (k->piece[i].both) { piece_t *q = &all[nall++]; *q = k->piece[i]; q->a[2] = -q->a[2]; q->b[2] = -q->b[2]; if (q->both == 2) q->bone++; } }
    for (i = 0; i < nall; i++) for (j = 0; j < 3; j++) { float r = fmaxf(all[i].ra, all[i].rb); lo[j] = fminf(lo[j], fminf(all[i].a[j], all[i].b[j]) - r); hi[j] = fmaxf(hi[j], fmaxf(all[i].a[j], all[i].b[j]) + r); }
    for (j = 0; j < 3; j++) { lo[j] -= c * 3.2f; n[j] = (int)((hi[j] - lo[j]) / c) + 5; }
#define AT(x, y, z) (((z) * n[1] + (y)) * n[0] + (x))
    f = malloc(sizeof *f * n[0] * n[1] * n[2]); id = malloc(sizeof *id * n[0] * n[1] * n[2]);
    for (z = 0; z < n[2]; z += 4) for (y = 0; y < n[1]; y += 4) for (x = 0; x < n[0]; x += 4) {
        float m[3] = { lo[0] + (x + 1.5f) * c, lo[1] + (y + 1.5f) * c, lo[2] + (z + 1.5f) * c }, d = shape(k, m); int away = fabsf(d) > c * 4.5f;
        for (l = z; l < z + 4 && l < n[2]; l++) for (j = y; j < y + 4 && j < n[1]; j++) for (i = x; i < x + 4 && i < n[0]; i++) { float p[3] = { lo[0] + i * c, lo[1] + j * c, lo[2] + l * c }; f[AT(i, j, l)] = away ? d : shape(k, p); }
    }
    for (z = 0; z < n[2] - 1; z++) for (y = 0; y < n[1] - 1; y++) for (x = 0; x < n[0] - 1; x++) {
        float p[3] = { 0, 0, 0 }, nn[3]; int in = 0, cuts = 0; id[AT(x, y, z)] = -1;
        for (i = 0; i < 8; i++) in += f[AT(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2))] < 0; if (!in || in == 8) continue;
        for (a = 0; a < 3; a++) for (i = 0; i < 4; i++) {
            int o[3], q[3]; float u, v, t; o[a] = 0; o[(a + 1) % 3] = i & 1; o[(a + 2) % 3] = i >> 1; memcpy(q, o, sizeof o); q[a] = 1;
            u = f[AT(x + o[0], y + o[1], z + o[2])]; v = f[AT(x + q[0], y + q[1], z + q[2])]; if ((u < 0) == (v < 0)) continue;
            t = u / (u - v); for (j = 0; j < 3; j++) p[j] += o[j] + (q[j] - o[j]) * t; cuts++;
        }
        p[0] = lo[0] + (x + p[0] / cuts) * c; p[1] = lo[1] + (y + p[1] / cuts) * c; p[2] = lo[2] + (z + p[2] / cuts) * c;
        slope(k, p, nn); { float d = clampf(shape(k, p), -c, c); for (j = 0; j < 3; j++) p[j] -= nn[j] * d; }
        slope(k, p, nn); id[AT(x, y, z)] = corner(p, nn, 0, 0, 0, 0, 0, 0); dress(k, nskin - 1);
    }
    for (z = 1; z < n[2] - 1; z++) for (y = 1; y < n[1] - 1; y++) for (x = 1; x < n[0] - 1; x++) for (a = 0; a < 3; a++) {
        int d[3] = { a == 0, a == 1, a == 2 }, e[3] = { a == 1, a == 2, a == 0 }, g[3] = { a == 2, a == 0, a == 1 }, q[4]; int u = f[AT(x, y, z)] < 0, v = f[AT(x + d[0], y + d[1], z + d[2])] < 0; if (u == v) continue;
        q[0] = id[AT(x, y, z)]; q[1] = id[AT(x - e[0], y - e[1], z - e[2])]; q[2] = id[AT(x - e[0] - g[0], y - e[1] - g[1], z - e[2] - g[2])]; q[3] = id[AT(x - g[0], y - g[1], z - g[2])];
        if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        if (u) { tri(q[0], q[1], q[2]); tri(q[0], q[2], q[3]); } else { tri(q[0], q[2], q[1]); tri(q[0], q[3], q[2]); }
    }
#undef AT
    free(f); free(id);
}
static void bead(float x, float y, float z, float r, u32 rgb, float gloss, int bone) {       /* an eye, a nose */
    int i, j, at = nskin; for (i = 0; i <= 8; i++) for (j = 0; j < 12; j++) { float a = PI * i / 8, b = 2 * PI * j / 12, n[3] = { sinf(a) * cosf(b), cosf(a), sinf(a) * sinf(b) }, p[3] = { x + r * n[0], y + r * n[1], z + r * n[2] }; corner(p, n, rgb, 0, gloss, 0, M_BEAD, bone); }
    for (i = 0; i < 8; i++) for (j = 0; j < 12; j++) { int a = at + i * 12 + j, b = at + i * 12 + (j + 1) % 12; tri(a, b, a + 12); tri(b, b + 12, a + 12); }
}
static void beads(float x, float y, float z, float r, u32 rgb, float gloss, int bone) { bead(x, y, z, r, rgb, gloss, bone); bead(x, y, -z, r, rgb, gloss, bone); }
static u32 throw_ = 0x51F15E;
static float dice(void) { throw_ ^= throw_ << 13; throw_ ^= throw_ >> 17; throw_ ^= throw_ << 5; return (throw_ >> 8) / 16777216.0f; }
static float mix_(float a, float b) { return a + (b - a) * dice(); }
static void spines(void) {
    int i, j, n = nskin, made = 0; static struct { float x, y, z; } was[700]; 
    for (i = 0; i < 30000 && made < 560; i++) {
        int c = (int)(dice() * n) % n; const skin_t *s = &skin[c]; float p[3], m[3], d[3], u[3], v[3], l, len, base[3] = { 0, 0, 0 }; int at;
        memcpy(p, s->p, 12); memcpy(m, s->n, 12); if (s->bone[0] != 0 || p[0] > .205f + .10f * (p[1] - .2f) || p[1] < .150f || m[1] < -.12f) continue;
        for (j = 0; j < made; j++) if (fabsf(was[j].x - p[0]) + fabsf(was[j].y - p[1]) + fabsf(was[j].z - p[2]) < .021f) break; if (j < made) continue;
        was[made].x = p[0]; was[made].y = p[1]; was[made++].z = p[2];
        d[0] = m[0] * .75f - .62f + mix_(-.22f, .22f); d[1] = m[1] * .75f + .12f + mix_(-.22f, .22f); d[2] = m[2] * .75f + mix_(-.22f, .22f); l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); for (j = 0; j < 3; j++) d[j] /= l;
        u[0] = d[1]; u[1] = -d[0]; u[2] = 0; l = hypotf(u[0], u[1]) + 1e-6f; for (j = 0; j < 3; j++) u[j] /= l; v[0] = d[1] * u[2] - d[2] * u[1]; v[1] = d[2] * u[0] - d[0] * u[2]; v[2] = d[0] * u[1] - d[1] * u[0];
        len = mix_(.085f, .118f); at = nskin; (void)base;
        for (j = 0; j < 4; j++) { float a = 2 * PI * j / 4, q[3], o[3]; int k; for (k = 0; k < 3; k++) { o[k] = u[k] * cosf(a) + v[k] * sinf(a); q[k] = p[k] - m[k] * .01f + o[k] * .0082f; o[k] = o[k] * .6f + m[k] * .8f; } corner(q, o, 0x4A3522, 0, .2f, 0, M_SPINE, 0); }
        for (j = 0; j < 4; j++) { float a = 2 * PI * j / 4, q[3], o[3]; int k; for (k = 0; k < 3; k++) { o[k] = u[k] * cosf(a) + v[k] * sinf(a); q[k] = p[k] + d[k] * len * .6f + o[k] * .0062f; o[k] = o[k] * .6f + m[k] * .8f; } corner(q, o, 0xE8D6B0, 0, .2f, .6f, M_SPINE, 0); }
        { float q[3]; int k; for (k = 0; k < 3; k++) q[k] = p[k] + d[k] * len; j = corner(q, m, 0x3A281A, 0, .2f, 1, M_SPINE, 0); }
        { int k; for (k = 0; k < 4; k++) { int a = at + k, b = at + (k + 1) % 4; tri(a, b, a + 4); tri(b, b + 4, a + 4); tri(a + 4, b + 4, j); } }
    }
}
static void fly_wings(void) {
    static const float edge[2][9][3] = { { { 0, .010f, -.020f }, { .06f, .022f, -.034f }, { .14f, .030f, -.052f }, { .24f, .034f, -.068f }, { .34f, .034f, -.078f }, { .42f, .030f, -.076f }, { .48f, .020f, -.062f }, { .52f, .004f, -.040f }, { .535f, -.016f, -.020f } },
        { { 0, .010f, -.030f }, { .05f, .018f, -.074f }, { .12f, .020f, -.104f }, { .20f, .018f, -.106f }, { .30f, .014f, -.092f }, { .38f, .008f, -.076f }, { .44f, -.002f, -.058f }, { .48f, -.014f, -.040f }, { .495f, -.026f, -.030f } } };
    int w, s, i; for (w = 0; w < 2; w++) for (s = 0; s < 2; s++) {
        float side = s ? -1.0f : 1.0f, x0 = w ? .11f : .20f, lean = w ? -.10f : .04f; int at = nskin; const float up[3] = { 0, 1, 0 };
        for (i = 0; i < 9; i++) { const float *e = edge[w][i]; float a[3] = { x0 + e[1] + lean * e[0], .048f + .02f * e[0], side * (.028f + e[0]) }, b[3] = { x0 + e[2] + lean * e[0], .048f + .02f * e[0], side * (.028f + e[0]) }; corner(a, up, (u32)(e[0] / .55f * 255) << 16 | 0x0000FF, 0, .9f, 0, M_WING, 3 + w * 2 + s); corner(b, up, (u32)(e[0] / .55f * 255) << 16 | 0x00FFFF, 0, .9f, 0, M_WING, 3 + w * 2 + s); }
        for (i = 0; i < 8; i++) { tri(at + i * 2, at + i * 2 + 1, at + i * 2 + 2); tri(at + i * 2 + 1, at + i * 2 + 3, at + i * 2 + 2); }
    }
}
static int wing_from;        /* the dragonfly's first index that is a wing */
static void make(int s) {
    nskin = nsix = 0; wrap(&kinds[s]);
    if (s == RABBIT) { beads(.372f, .464f, .0790f, .0245f, 0x1C120C, 1, 2); bead(.505f, .404f, 0, .0135f, 0xD98C86, .3f, 2); }
    if (s == SQUIRREL) { beads(.300f, .336f, .0545f, .0195f, 0x140D0A, 1, 2); bead(.400f, .287f, 0, .0095f, 0x3A2018, .4f, 2); }
    if (s == FROG) { beads(.215f, .318f, .1340f, .0470f, 0xE2B23C, 1, 1); beads(.229f, .321f, .1520f, .0330f, 0x120E08, 1, 1); }
    if (s == DRAGONFLY) { beads(.318f, .024f, .0330f, .0300f, 0x7A2F1C, 1, 1); wing_from = nsix; fly_wings(); }
    if (s == HEDGEHOG) { spines(); beads(.385f, .160f, .0480f, .0170f, 0x120C08, 1, 1); bead(.497f, .110f, 0, .0190f, 0x1A1210, .8f, 1); }
    if (s == CRAB) beads(.243f, .368f, .0800f, .0290f, 0x14100E, 1, 0);
    if (s == CAT) { bead(.4745f, .5060f, 0, .0135f, 0xD9857E, .4f, 2); }
    if (s == DUCK) beads(.378f, .405f, .0560f, .0120f, 0x140E0A, 1, 2);
}
/* All of them are made once, beside the game, when the first place comes up where one of them lives. */
static struct { skin_t *skin; u16 *ix; int nskin, nix, ms; SDL_atomic_t ready; } made_[SPECIES];
static int make_all(void *unused) {
    int s; (void)unused; SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (s = 0; s < SPECIES; s++) { Uint32 t = SDL_GetTicks(); make(s); made_[s].skin = malloc(sizeof *skin * nskin); made_[s].ix = malloc(sizeof *six * nsix); if (!made_[s].skin || !made_[s].ix) return 0; memcpy(made_[s].skin, skin, sizeof *skin * nskin); memcpy(made_[s].ix, six, sizeof *six * nsix); made_[s].nskin = nskin; made_[s].nix = nsix; made_[s].ms = (int)(SDL_GetTicks() - t); SDL_MemoryBarrierRelease(); SDL_AtomicSet(&made_[s].ready, 1); }
    free(skin); free(six); skin = 0; six = 0; return 0;
}
