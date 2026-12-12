/* Bounded, endian-independent draft codec. Header: RGD8, three lengths, checksum. */
static unsigned long draft_checksum(const unsigned char *p,unsigned long n)
{
    unsigned long h=2166136261UL,i;
    for(i=0;i<n;i++) h=((h^p[i])*16777619UL)&0xffffffffUL;
    return h;
}
static void draft_u32(unsigned char *out,unsigned long n)
{
    out[0]=(unsigned char)(n>>24); out[1]=(unsigned char)(n>>16); out[2]=(unsigned char)(n>>8); out[3]=(unsigned char)n;
}
static unsigned long draft_encode(unsigned char *out,unsigned long cap,const char *text,const char *name,const char *cache)
{
    unsigned long a,b,c,n;
    a=(unsigned long)strlen(text); b=(unsigned long)strlen(name); c=(unsigned long)strlen(cache); n=a+b+c;
    if(a>4095 || b>259 || c>100 || n+20>cap) return 0;
    memcpy(out,"RGD8",4); draft_u32(out+4,a); draft_u32(out+8,b); draft_u32(out+12,c);
    memcpy(out+20,text,(size_t)a); memcpy(out+20+a,name,(size_t)b); memcpy(out+20+a+b,cache,(size_t)c);
    draft_u32(out+16,draft_checksum(out+20,n)); return n+20;
}
static int draft_decode(const unsigned char *data,unsigned long n,char *text,char *name,char *cache)
{
    unsigned long a,b,c,i;
    if(n<20 || n>4800 || memcmp(data,"RGD8",4)) return 0;
    a=read_u32(data+4); b=read_u32(data+8); c=read_u32(data+12);
    if(a>4095 || b>259 || c>100 || n!=20+a+b+c || read_u32(data+16)!=draft_checksum(data+20,n-20) || memchr(data+20,0,(size_t)(n-20))) return 0;
    memcpy(text,data+20,(size_t)a); text[a]=0; memcpy(name,data+20+a,(size_t)b); name[b]=0;
    memcpy(cache,data+20+a+b,(size_t)c); cache[c]=0;
    for(i=0;i<c;i++) if(!((cache[i]>='0' && cache[i]<='9') || (cache[i]>='a' && cache[i]<='z') || cache[i]=='_' || cache[i]=='.')) return 0;
    if(strstr(cache,"..")) return 0;
    return 1;
}
