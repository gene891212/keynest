#pragma once
#include "panel.h"
#include "usage_data.h"
#include "usage_glyphs.h"

// The AI usage page: one row for each account, with the 5 hours and the week side by side.
// The computer sends the numbers, see r4/tools/usage-feed.py. web-console/usage-screen.js draws
// the same page; r4/tools/test-screen.py compares both.
typedef struct {
    const usage_t *data; // NULL until the computer has sent something.
    uint32_t age;        // Seconds since it arrived.
    unsigned dim, theme, hint, volume, brightness, mic_gain; // hint as in panel_view_t.
} usage_view_t;
// What is on the screen now, so that only changed areas are sent. Clear it for a full repaint.
enum { USAGE_FRAME, USAGE_STATUS, USAGE_ROW, USAGE_SLOTS=USAGE_ROW+USAGE_CARDS*(1+USAGE_KINDS) };
typedef struct { uint32_t slot[USAGE_SLOTS]; } usage_drawn_t;

// Light colours. The fills are pale, so that dark letters stay readable on both parts of a bar.
enum { USAGE_BACK=0xf7be, USAGE_INK=0x18e3, USAGE_MUTED=0x4a4a, USAGE_TRACK=0xe73d, USAGE_WARN=0xfe2d, USAGE_DANGER=0xfcf2,
    USAGE_ALERT=0xc985, USAGE_OLD=0xce7a };
enum { USAGE_LEFT=20, USAGE_COLUMN=138, USAGE_STEP=166, USAGE_CELL=156, USAGE_BAR=46, USAGE_PAD=10 };

static inline unsigned usage_mix(unsigned ink, unsigned back, unsigned shade) {
    const unsigned r=((ink>>11)*shade+(back>>11)*(3-shade)+1)/3, g=((ink>>5&63)*shade+(back>>5&63)*(3-shade)+1)/3;
    return r<<11|g<<5|((ink&31)*shade+(back&31)*(3-shade)+1)/3;
}
static inline const usage_glyph_t *usage_glyph(const usage_font_t *f, const char **text) {
    const uint8_t *s=(const uint8_t *)*text;
    unsigned code=*s++;
    // The texts are ASCII or come from this file, where every other letter has three bytes.
    if (code>=0xe0) { code=(code&15)<<12|(s[0]&63)<<6|(s[1]&63); s+=2; }
    *text=(const char *)s;
    unsigned low=0, high=f->count;
    while (low<high) {
        const unsigned mid=(low+high)/2;
        if (f->glyph[mid].code<code) low=mid+1; else high=mid;
    }
    return low<f->count && f->glyph[low].code==code ? &f->glyph[low] : NULL;
}
static inline unsigned usage_width(const usage_font_t *f, const char *text) {
    unsigned width=0;
    while (*text) { const usage_glyph_t *g=usage_glyph(f,&text); if (g) width+=g->width; }
    return width;
}
// The background is "from" up to the column "edge" and "back" after it, because a text may cross the end of a fill.
static inline unsigned usage_text(panel_send_t send, const usage_font_t *f, unsigned x, unsigned y, unsigned ink, unsigned from, unsigned edge, unsigned back, const char *text) {
    while (*text) {
        const usage_glyph_t *g=usage_glyph(f,&text);
        if (!g) continue;
        for (unsigned i=0;i<g->count;++i) {
            const uint8_t *r=f->rect[g->first+i];
            const unsigned left=x+(r[0]&63), right=left+r[2], cut=edge<left?left:edge>right?right:edge;
            if (cut>left) send("fill %u,%u,%u,%u,%u",left,y+r[1],cut-left,r[3],usage_mix(ink,from,r[0]>>6));
            if (right>cut) send("fill %u,%u,%u,%u,%u",cut,y+r[1],right-cut,r[3],usage_mix(ink,back,r[0]>>6));
        }
        x+=g->width;
    }
    return x;
}
static inline unsigned usage_plain(panel_send_t send, const usage_font_t *f, unsigned x, unsigned y, unsigned ink, const char *text) {
    return usage_text(send,f,x,y,ink,USAGE_BACK,0,USAGE_BACK,text);
}
static inline uint32_t usage_hash(uint32_t h, const void *data, size_t n) {
    for (const uint8_t *b=data;n--;) h=(h^*b++)*16777619u;
    return h;
}
// True when the area must be drawn again.
static inline bool usage_changed(usage_drawn_t *d, unsigned slot, uint32_t h) {
    h|=1; // 0 means nothing has been drawn.
    if (d->slot[slot]==h) return false;
    d->slot[slot]=h;
    return true;
}
static inline void usage_left(char out[40], uint32_t s) {
    const unsigned d=s/86400, h=s/3600%24, m=s/60%60;
    if (d>1) snprintf(out,40,"%u天",d);
    else if (d) snprintf(out,40,"1天%u小時",h);
    else if (h) snprintf(out,40,"%u小時%u分",h,m);
    else if (s) snprintf(out,40,"%u分",m?m:1);
    else snprintf(out,40,"已重置");
}
// A thick bar with round corners. Nothing is drawn twice, so it does not flicker.
static inline void usage_bar(panel_send_t send, unsigned x, unsigned y, unsigned filled, unsigned color) {
    static const uint8_t bands[][3]={{0,1,7},{1,1,5},{2,1,3},{3,2,2},{5,2,1},{7,32,0},{39,2,1},{41,2,2},{43,1,3},{44,1,5},{45,1,7}}; // Row, rows, inset.
    for (unsigned i=0;i<sizeof(bands)/sizeof(*bands);++i) {
        const unsigned left=x+bands[i][2], right=x+USAGE_CELL-bands[i][2], edge=x+filled<left?left:x+filled>right?right:x+filled;
        if (edge>left) send("fill %u,%u,%u,%u,%u",left,y+bands[i][0],edge-left,bands[i][1],color);
        if (right>edge) send("fill %u,%u,%u,%u,%u",edge,y+bands[i][0],right-edge,bands[i][1],USAGE_TRACK);
    }
}
static inline void usage_cell(panel_send_t send, usage_drawn_t *d, const usage_view_t *v, unsigned slot, const usage_window_t *u, unsigned x, unsigned y) {
    static const uint16_t accents[PANEL_THEMES]={0x8f18,0x9e5f,0xfe91,0xfd99,USAGE_OLD};
    const bool old=v->age>=USAGE_STALE;
    const unsigned used=u->used>100?100:u->used, wide=USAGE_CELL*used/100, filled=used && wide<6?6:wide; // 1 % must be visible.
    const unsigned color=old?USAGE_OLD:used>=85?USAGE_DANGER:used>=60?USAGE_WARN:accents[v->theme<PANEL_THEMES?v->theme:0];
    char number[4]="", wait[40]="";
    if (u->on) snprintf(number,sizeof(number),"%u",used);
    if (u->on && u->timed) usage_left(wait,u->left>v->age?u->left-v->age:0);
    const uint32_t h=usage_hash(color,number,strlen(number));
    if (!usage_changed(d,slot,usage_hash(h*31,wait,strlen(wait)))) return;
    if (!u->on) { send("fill %u,%u,%u,%u,%u",x,y,USAGE_CELL,USAGE_BAR,USAGE_BACK); return; }
    usage_bar(send,x,y,filled,color);
    const unsigned end=usage_text(send,&usage_big,x+USAGE_PAD,y+13,old?USAGE_MUTED:USAGE_INK,color,x+filled,USAGE_TRACK,number);
    usage_text(send,&usage_small,end+2,y+20,USAGE_MUTED,color,x+filled,USAGE_TRACK,"%");
    usage_text(send,&usage_small,x+USAGE_CELL-USAGE_PAD-usage_width(&usage_small,wait),y+20,USAGE_MUTED,color,x+filled,USAGE_TRACK,wait);
}
// Empty, unless a key has changed something or the numbers are old.
static inline void usage_status(panel_send_t send, usage_drawn_t *d, const usage_view_t *v) {
    char text[40]="";
    if (v->hint==3) snprintf(text,sizeof(text),"麥克風增益 %u",v->mic_gain);
    else if (v->hint) snprintf(text,sizeof(text),v->hint==1?"音量 %u%%":"燈光 %u%%",v->hint==1?v->volume:(v->brightness*100+127)/255);
    else if (v->age>=USAGE_STALE) snprintf(text,sizeof(text),"已過期 %s",v->data->at);
    if (!usage_changed(d,USAGE_STATUS,usage_hash(v->hint?1:2,text,strlen(text)))) return;
    send("fill %u,14,112,17,%u",USAGE_LEFT,USAGE_BACK);
    usage_plain(send,&usage_small,USAGE_LEFT,14,v->hint?USAGE_INK:USAGE_ALERT,text);
}
static inline void usage_draw(panel_send_t send, const usage_view_t *v, usage_drawn_t *d) {
    const usage_t *u=v->data;
    const uint32_t frame=(v->dim*8+v->theme)*8+(u?u->cards:0);
    const unsigned height=u?222/(u->cards>1?u->cards:2):0;
    if (usage_changed(d,USAGE_FRAME,frame*2)) {
        memset(d,0,sizeof(*d));
        usage_changed(d,USAGE_FRAME,frame*2);
        send("dim=%u",v->dim);
        send("cls %u",USAGE_BACK);
        if (!u) {
            static const char *const wait[]={"等待電腦傳送用量資料","請在電腦執行 usage-feed"};
            for (unsigned i=0;i<2;++i)
                usage_plain(send,&usage_small,240-usage_width(&usage_small,wait[i])/2,114+24*i,i?USAGE_MUTED:USAGE_INK,wait[i]);
        } else for (unsigned k=0;k<USAGE_KINDS;++k)
            usage_plain(send,&usage_small,USAGE_COLUMN+USAGE_PAD+USAGE_STEP*k,14,USAGE_MUTED,k==USAGE_5H?"5小時":"每週");
    }
    if (!u) return;
    usage_status(send,d,v);
    for (unsigned i=0;i<u->cards;++i) {
        const usage_card_t *c=&u->card[i];
        const unsigned slot=USAGE_ROW+(1+USAGE_KINDS)*i, y=36+height*i+(height-USAGE_BAR)/2;
        char name[13];
        strcpy(name,c->name);
        for (size_t n=strlen(name);n && usage_width(&usage_name,name)>112;) name[--n]=0; // A long name is cut.
        if (usage_changed(d,slot,usage_hash(5+c->ok,name,strlen(name)))) {
            send("fill %u,%u,112,%u,%u",USAGE_LEFT,y,USAGE_BAR,USAGE_BACK);
            usage_plain(send,&usage_name,USAGE_LEFT,c->ok?y+11:y+2,USAGE_INK,name);
            if (!c->ok) usage_plain(send,&usage_small,USAGE_LEFT,y+27,USAGE_ALERT,"讀不到用量");
        }
        for (unsigned k=0;k<USAGE_KINDS;++k) usage_cell(send,d,v,slot+1+k,&c->window[k],USAGE_COLUMN+USAGE_STEP*k,y);
    }
}
