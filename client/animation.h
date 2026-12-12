/* Pure C89 positions, measured in characters from the same RichEdit control. */
static int animation_position(const char *previous,int previous_size,const char *next,int next_size,int shown,int enabled)
{
    int common;
    if(!enabled) return next_size;
    common=0;
    while(common<previous_size && common<next_size && previous[common]==next[common]) common++;
    if(shown>common) shown=common;
    if(shown<0) shown=0;
    return shown;
}
static int animation_advance(int shown,int target,int speed,int immediate)
{
    int next;
    next=immediate || !speed ? target:shown+speed/20;
    return next>target ? target:next;
}
