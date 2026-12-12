#ifndef RETROPROMPT_PROTOCOL_H
#define RETROPROMPT_PROTOCOL_H
#include <string.h>
#define MAX_CHATS 200
#define WIRE_CAP 310000

typedef struct { char id[33]; char title[81]; int pinned; } ChatEntry;
typedef struct {
    char quota[1001], id[33], text[160001], last[28001];
    unsigned long page, pages, revision, blocked, count;
    char model[128], context[16001], status[2001], catalog[13001], catalog_labels[32768];
    unsigned long pending, running, vision;
    char efforts[256], effort[32];
    char language[3], default_model[128], default_language[3];
    ChatEntry chats[MAX_CHATS];
} Snapshot;

static int has_text(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    while (*p) { if (*p > 32 && *p != 160) return 1; p++; }
    return 0;
}
static unsigned long read_u32(const unsigned char *p)
{
    return ((unsigned long)p[0]<<24) | ((unsigned long)p[1]<<16) |
           ((unsigned long)p[2]<<8) | (unsigned long)p[3];
}
static int valid_id(const unsigned char *p)
{
    int i;
    for (i=0;i<32;i++)
        if (!((p[i]>='0' && p[i]<='9') || (p[i]>='a' && p[i]<='f'))) return 0;
    return 1;
}
static int get_field(const unsigned char *wire, unsigned long size,
                     unsigned long *pos, char *out, unsigned long cap)
{
    unsigned long n;
    if (*pos>size || size-*pos<4) return 0;
    n=read_u32(wire+*pos); *pos+=4;
    if (n>=cap || n>size-*pos || memchr(wire+*pos,0,(size_t)n)) return 0;
    memcpy(out,wire+*pos,(size_t)n); out[n]=0; *pos+=n;
    return 1;
}
static int unpack_snapshot(const unsigned char *w, unsigned long size, Snapshot *s)
{
    unsigned long p,i,j;
    int found;
    p=0; found=0;
    if (!get_field(w,size,&p,s->quota,sizeof(s->quota)) || size-p<52) return 0;
    if (!valid_id(w+p)) {
        for (i=0;i<32;i++) if (w[p+i]) return 0;
    }
    memcpy(s->id,w+p,32); s->id[32]=0; p+=32;
    s->page=read_u32(w+p); s->pages=read_u32(w+p+4);
    s->revision=read_u32(w+p+8); s->blocked=read_u32(w+p+12);
    s->count=read_u32(w+p+16); p+=20;
    if (s->count>MAX_CHATS || s->blocked>1 ||
        (s->pages && s->page>=s->pages) || (!s->pages && s->page)) return 0;
    for (i=0;i<s->count;i++) {
        if (size-p<32) return 0;
        memcpy(s->chats[i].id,w+p,32); s->chats[i].id[32]=0;
        s->chats[i].pinned=(w[p]&128)!=0;
        s->chats[i].id[0]=(char)(w[p]&127);
        if(!valid_id((unsigned char *)s->chats[i].id)) return 0;
        p+=32;
        if (!get_field(w,size,&p,s->chats[i].title,sizeof(s->chats[i].title)) || !has_text(s->chats[i].title)) return 0;
        for (j=0;j<i;j++) if (!strcmp(s->chats[j].id,s->chats[i].id)) return 0;
        if (!strcmp(s->id,s->chats[i].id)) found=1;
    }
    if (!get_field(w,size,&p,s->text,sizeof(s->text)) ||
        !get_field(w,size,&p,s->last,sizeof(s->last))) return 0;
    if (s->id[0] && (!found || !s->pages)) return 0;
    if (!s->id[0] && (s->pages || s->blocked || s->last[0])) return 0;
    if (!get_field(w,size,&p,s->model,sizeof(s->model)) ||
        !get_field(w,size,&p,s->context,sizeof(s->context)) || size-p<8) return 0;
    s->pending=read_u32(w+p); s->running=read_u32(w+p+4); p+=8;
    if (s->pending>1 || s->running>1 ||
        !get_field(w,size,&p,s->status,sizeof(s->status)) ||
        !get_field(w,size,&p,s->catalog,sizeof(s->catalog))) return 0;
    if (!get_field(w,size,&p,s->language,sizeof(s->language)) || size-p<4) return 0;
    s->vision=read_u32(w+p); p+=4;
    if(s->vision>1 || (strcmp(s->language,"fr") && strcmp(s->language,"en") && strcmp(s->language,"de") && strcmp(s->language,"es") && strcmp(s->language,"it") && strcmp(s->language,"pt"))) return 0;
    if (!get_field(w,size,&p,s->default_model,sizeof(s->default_model)) ||
        !get_field(w,size,&p,s->default_language,sizeof(s->default_language))) return 0;
    if (strcmp(s->default_language,"fr") && strcmp(s->default_language,"en") && strcmp(s->default_language,"de") && strcmp(s->default_language,"es") && strcmp(s->default_language,"it") && strcmp(s->default_language,"pt")) return 0;
    return get_field(w,size,&p,s->efforts,sizeof(s->efforts)) &&
           get_field(w,size,&p,s->effort,sizeof(s->effort)) &&
           get_field(w,size,&p,s->catalog_labels,sizeof(s->catalog_labels)) && p==size;
}
#endif
