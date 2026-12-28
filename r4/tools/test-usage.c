#include "../firmware/keyboard/main/panel_usage.h"
#include "../firmware/keyboard/main/usage_json.h"
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
enum { MOST=12000 };
static char output[MOST][64];
static int count;
static void capture(const char *fmt,...) {
    char line[112];
    va_list a;
    va_start(a,fmt);
    const int n=vsnprintf(line,sizeof line,fmt,a);
    va_end(a);
    assert(count<MOST && n>0 && n<64);
    unsigned x,y,w,h;
    if (sscanf(line,"fill %u,%u,%u,%u",&x,&y,&w,&h)==4 && !(w && h && x+w<=480 && y+h<=272)) { puts(line); abort(); }
    strcpy(output[count++],line);
}
static usage_drawn_t drawn;
static int again(const usage_view_t *v) { count=0; usage_draw(capture,v,&drawn); return count; }
static int fresh(const usage_view_t *v) { memset(&drawn,0,sizeof drawn); return again(v); }

static void make(usage_t *u, unsigned n) {
    static const uint32_t left[]={0,30,59,60,3599,3600,4560,86399,86400,579600,31*86400};
    static const char *const names[]={"Claude 1","Codex","A","WWWWWWWWWWWW"};
    memset(u,0,sizeof *u);
    snprintf(u->at,sizeof u->at,"%02u:%02u",n%24,n*7%60);
    u->cards=1+n%3;
    for (unsigned c=0;c<u->cards;++c) {
        usage_card_t *k=&u->card[c];
        strcpy(k->name,names[(n/3+c)%4]);
        k->ok=(n+c)%7!=0;
        for (unsigned i=0;i<2;++i)
            if ((n+c+i)%4) k->window[i]=(usage_window_t){.on=true,.timed=(n+i)%6!=0,.used=(n*13+i*37+c*50)%101,.left=(n+i)%6?left[(n+i*3+c)%11]:0};
    }
}
static void dump(void) {
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    static usage_t u;
    for (unsigned n=0;n<200;++n) {
        make(&u,n);
        const usage_view_t v={.data=n%50==49?NULL:&u,.age=n%4==3?900:n*4,.dim=10+n%91,.theme=n%5};
        fresh(&v);
        printf("{\"usage\":{\"age\":%u,\"dim\":%u,\"theme\":%u,\"data\":",v.age,v.dim,v.theme);
        if (!v.data) printf("null");
        else {
            printf("{\"at\":\"%s\",\"cards\":[",u.at);
            for (unsigned c=0;c<u.cards;++c) {
                const usage_card_t *k=&u.card[c];
                printf("%s{\"name\":\"%s\",\"ok\":%s,\"windows\":[",c?",":"",k->name,k->ok?"true":"false");
                for (unsigned i=0,some=0;i<2;++i) if (k->window[i].on) {
                    printf("%s{\"kind\":%u,\"used\":%u,\"left\":",some++?",":"",i,k->window[i].used);
                    if (k->window[i].timed) printf("%u}",k->window[i].left); else printf("null}");
                }
                printf("]}");
            }
            printf("]}");
        }
        printf("},\"commands\":[");
        for (int i=0;i<count;++i) printf("%s\"%s\"",i?",":"",output[i]);
        puts("]}");
    }
}
static bool parse(const char *text, usage_t *u) {
    cJSON *json=cJSON_Parse(text);
    const bool ok=usage_parse(json,u);
    cJSON_Delete(json);
    return ok;
}
// Reads one body from a file, as r4/tools/test-usage-feed.py wrote it.
static int check(const char *path) {
    static char text[4096];
    static usage_t u;
    FILE *f=fopen(path,"rb");
    if (!f) return 2;
    text[fread(text,1,sizeof text-1,f)]=0;
    fclose(f);
    if (!parse(text,&u)) return 1;
    const usage_view_t v={.data=&u,.dim=100};
    return fresh(&v)>200?0:3;
}
#define CARD(windows) "{\"name\":\"Claude\",\"ok\":true,\"windows\":[" windows "]}"
#define WINDOW(kind,used,left) "{\"kind\":" kind ",\"used\":" used ",\"left\":" left "}"
#define BODY(cards) "{\"at\":\"16:52\",\"cards\":[" cards "]}"
int main(int argc, char **argv) {
    if (argc>1 && !strcmp(argv[1],"--dump")) { dump(); return 0; }
    if (argc>2) return check(argv[2]);
    static usage_t u;
    // Only what has changed is sent.
    make(&u,2);
    for (unsigned c=0;c<3;++c) u.card[c]=(usage_card_t){.name="Claude 1",.ok=true,.window={{true,true,54,4560},{true,true,56,183600}}};
    usage_view_t v={.data=&u,.dim=100,.volume=60,.brightness=179,.mic_gain=2};
    const int all=fresh(&v);
    assert(all>600 && !strcmp(output[0],"dim=100") && !again(&v));
    v.age=30; const int minute=again(&v); assert(minute>20 && minute<all); v.age=59; assert(!again(&v)); // Still the same minute.
    v.hint=1; assert(again(&v)>10 && count<400);
    v.volume=70; assert(again(&v)>10); v.hint=0; assert(again(&v)==1 && !again(&v));
    v.age=USAGE_STALE; assert(again(&v)>100 && !again(&v)); // Grey numbers and a note.
    v.age=0; again(&v); u.card[1].window[1].used=86; assert(again(&v)>20 && count<400 && again(&v)==0);
    v.dim=50; assert(again(&v)>600 && !strcmp(output[0],"dim=50")); v.theme=1; assert(again(&v)>600);
    v.data=NULL; assert(again(&v)>100 && !again(&v)); v.data=&u; assert(again(&v)>600);
    // The number and the longest times never touch.
    static const char *const waits[]={"4小時59分","1天23小時","31天","已重置"};
    for (unsigned i=0;i<4;++i) assert(usage_width(&usage_big,"100")+2+usage_width(&usage_small,"%")+4+usage_width(&usage_small,waits[i])<=USAGE_CELL-2*USAGE_PAD);
    // Every text on the page has all its letters.
    static const char *const texts[]={"5小時","每週","讀不到用量","1天1小時","1分","已重置","等待電腦傳送用量資料","請在電腦執行 usage-feed","已過期","麥克風增益 1","音量 1%","燈光 1%"};
    for (unsigned i=0;i<sizeof texts/sizeof *texts;++i) for (const char *t=texts[i];*t;) assert(usage_glyph(&usage_small,&t));
    char left[40]; usage_left(left,4560); assert(!strcmp(left,"1小時16分"));
    usage_left(left,5); assert(!strcmp(left,"1分")); usage_left(left,0); assert(!strcmp(left,"已重置"));

    assert(parse(BODY(CARD(WINDOW("1","54","4560") "," WINDOW("0","3","null"))),&u) && u.cards==1 && !strcmp(u.at,"16:52"));
    assert(u.card[0].ok && u.card[0].window[1].left==4560 && u.card[0].window[1].timed && u.card[0].window[0].on && !u.card[0].window[0].timed);
    static const char *const bad[]={"[]","{}","null",BODY(""),BODY(CARD("") "," CARD("") "," CARD("") "," CARD("")),BODY("{\"name\":\"Claude\"}"),
        BODY("{\"name\":\"1234567890123\",\"ok\":true,\"windows\":[]}"),BODY("{\"name\":\"\\u4e2d\",\"ok\":true,\"windows\":[]}"),
        BODY("{\"name\":\"A\",\"ok\":1,\"windows\":[]}"),BODY(CARD(WINDOW("2","5","1"))),BODY(CARD(WINDOW("0","101","1"))),
        BODY(CARD(WINDOW("0","5.5","1"))),BODY(CARD(WINDOW("0","5","-1"))),BODY(CARD(WINDOW("0","5","\"1\""))),
        BODY(CARD(WINDOW("0","5","1") "," WINDOW("0","5","1"))),"{\"at\":\"123456\",\"cards\":[" CARD("") "]}"};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;++i) if (parse(bad[i],&u)) { printf("accepted: %s\n",bad[i]); return 1; }
    printf("PASS: usage page, partial updates (%d commands in full, %d for one minute) and strict data checks\n",all,minute);
    return 0;
}
