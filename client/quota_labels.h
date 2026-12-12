/* Native quota formatter; translated fragments preserve server values. */
static const char *quota_label(const char *text)
{
    static char translated[1500];
    static const char *pairs[][2]={
        {"Quota du compte Codex (partage) - releve ","Codex account quota (shared) - measured "},
        {" (heure Windows 11)"," (Windows 11 time)"},
        {"Fenetre courte","Short window"},{"Fenetre longue","Long window"},
        {" jours"," days"},{"Hebdomadaire","Weekly"},{"restants","remaining"},
        {"indisponible","unavailable"},{"renouvellement","resets"},{"inconnu","unknown"}
    };
    unsigned int i;
    size_t used,n;
    int matched;
    if(!text) return text;
    used=0;
    while(*text && used<sizeof(translated)-100) {
        matched=0;
        for(i=0;i<sizeof(pairs)/sizeof(pairs[0]);i++) {
            n=strlen(pairs[i][0]);
            if(!strncmp(text,pairs[i][0],n)) {
                const char *word=(!ui_language && !strcmp(pairs[i][1]," days")) ? " jours" : tr(pairs[i][1]);
                text+=n; n=strlen(word); memcpy(translated+used,word,n); used+=n;
                matched=1; break;
            }
        }
        if(!matched) translated[used++]=*text++;
    }
    translated[used]=0; return translated;
}
