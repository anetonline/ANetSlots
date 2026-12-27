/* ANetSlots -- pictures and what moves on them, in units of 1/8 column and
 * 1/16 row, as HD pictures or as half blocks. */
#ifndef AS_STAGE_H
#define AS_STAGE_H
#include "term.h"
#include "hd.h"
void  st_picture(int picture);               /* the screen cleared, and the picture at its top */
void  st_blank(void);                        /* the screen cleared, no picture */
int   st_hd(void);                           /* drawing real pictures */
void  st_put(int id, int x, int y);          /* HD_*, with its see-through parts */
void  st_tile(int id, int x, int y, int top, int bottom);     /* only what's between those two lines; no see-through parts */
void  st_fill(int x, int y, int w, int h, Color c);      /* one color; only without HD */
void  st_back(int x, int y, int w, int h);   /* the picture again, as it was without anything on it */
void  st_clear(int x, int y, int w, int h);  /* the same, in whole cells, and any text there gone */
void  st_hole(int x, int y, int w, int h);   /* these whole cells will hold a picture: call it before st_put() on an st_blank() page */
void  st_show(void);                         /* what was put since the last time goes out with the next scr_flush() */
void  st_text(int x, int y, const char *s, uint8_t attr);     /* after st_show(): cells of text over a picture that keeps changing */
Color st_shade(Color c);                     /* as this terminal shows it: in 256 colors, keeping the hue */
#endif
