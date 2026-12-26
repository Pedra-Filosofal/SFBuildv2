/* Backlog regressions SF-001, SF-003, SF-005 (SF-002 lives in reported_fixes;
   SF-004/006 shared indexing is exercised by checkpoint reuse and benchmark). */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put(const char *path, const char *text) {
    FILE *f=fopen(path,"wb"); assert(f); assert(fputs(text,f)>=0); assert(!fclose(f));
}
static int run_program(const char *path) {
    char cmd[384]; snprintf(cmd,sizeof cmd,"./%s",path);
    char *argv[]={(char *)cmd,NULL};
    SF_Process proc={0}; int code=-1;
    assert(sf_process_start(&(SF_Command){.argv=argv},&proc));
    assert(sf_process_wait(&proc,&code));
    return code;
}
static SF_Result shadow_build(SF_Project p, int use_cache) {
    if (!use_cache) return sf_project_build(p,(SF_Options){0});
    char *args[]={(char *)"sf-regression","build","--cache-objects",NULL};
    return sf_project_main(3,args,p)==0 ? SF_EXECUTED : SF_ERROR;
}
static void shadow_case(const char *tag, const char *inc, const char *cc, int use_cache) {
    char src[64],fb[64],obj[64],state[64],app[64],cache[64],mainfile[96],fallback[96],shadow[96];
    snprintf(src,sizeof src,"%ssrc",tag); snprintf(fb,sizeof fb,"%sfb",tag);
    snprintf(obj,sizeof obj,"%sobj",tag); snprintf(state,sizeof state,"%s.state",tag);
    snprintf(app,sizeof app,"%sapp.exe",tag); snprintf(cache,sizeof cache,"%scache",tag);
    snprintf(mainfile,sizeof mainfile,"%s/main.c",src);
    snprintf(fallback,sizeof fallback,"%s/%s",fb,inc);
    snprintf(shadow,sizeof shadow,"%s/%s",src,inc);
    assert(sf_mkdirs(src)); assert(sf_mkdirs(fb));
    (void)cache;
    char code[512];
    snprintf(code,sizeof code,"#include \"%s\"\nint main(void){return VALUE;}\n",inc);
    put(mainfile,code); put(fallback,"#define VALUE 1\n");
    char flag[96]; snprintf(flag,sizeof flag,"-I%s",fb);
    const char *flags[]={"-O0",flag,NULL};
    SF_Project p={.sources=src,.output=app,.objects=obj,.state=state,.cc=cc,
                  .workers=2,.flags=flags};
    assert(shadow_build(p,use_cache)==SF_EXECUTED);
    assert(run_program(app)==1);
    put(shadow,"#define VALUE 2\n");
    assert(shadow_build(p,use_cache)==SF_EXECUTED); /* same basename shadow */
    assert(run_program(app)==2);
    assert(shadow_build(p,use_cache)!=SF_ERROR);
}
static void arbitrary_includes(void) {
    char *cc=sf_find_cc(); assert(cc);
    shadow_case("bkda","data",cc,1);
    shadow_case("bkdt","data.txt",cc,0);
    shadow_case("bkdc","data.cfg",cc,0);
    free(cc);
}
static void has_include_negative_case(const char *tag, const char *cc, int use_cache) {
    char src[64],obj[64],state[64],app[64],mainfile[96],optional[96];
    snprintf(src,sizeof src,"%ssrc",tag); snprintf(obj,sizeof obj,"%sobj",tag);
    snprintf(state,sizeof state,"%s.state",tag); snprintf(app,sizeof app,"%sapp.exe",tag);
    snprintf(mainfile,sizeof mainfile,"%s/main.c",src);
    snprintf(optional,sizeof optional,"%s/optional.h",src);
    assert(sf_mkdirs(src));
    put(mainfile,
        "#if __has_include(\"optional.h\")\n"
        "#include \"optional.h\"\n"
        "#define VALUE 2\n"
        "#else\n#define VALUE 1\n#endif\n"
        "int main(void){return VALUE;}\n");
    SF_Project p={.sources=src,.output=app,.objects=obj,.state=state,.cc=cc,
                  .workers=2,.flags=SF_ARGS("-O0")};
    assert(shadow_build(p,use_cache)==SF_EXECUTED);
    assert(run_program(app)==1);
    put(optional,"/* present */\n");
    assert(shadow_build(p,use_cache)==SF_EXECUTED);
    assert(run_program(app)==2);
    assert(shadow_build(p,use_cache)!=SF_ERROR);
}
static void negative_has_include(void) {
    char *cc=sf_find_cc(); assert(cc);
    has_include_negative_case("bkh0",cc,0);
    has_include_negative_case("bkh1",cc,1);
    free(cc);
}
typedef struct { size_t starts,reuses; } Count;
static void count_event(void *u, const SF_Event *e) {
    Count *c=u;
    if(e->kind==SF_EVENT_START) c->starts++;
    else if(e->kind==SF_EVENT_REUSE) c->reuses++;
}
static void project_environment(void) {
    char *cc=sf_find_cc(); assert(cc);
    assert(sf_mkdirs("bke-src")); put("bke-src/main.c","int main(void){return 0;}\n");
    assert(sf_env_set("BK_ENV_RELEVANT","one"));
    assert(sf_env_set("BK_ENV_UNRELATED","one"));
    SF_Project p={.sources="bke-src",.output="bke-app.exe",.objects="bke-obj",
                  .state="bke.state",.cc=cc,.workers=2,.flags=SF_ARGS("-O0"),
                  .environment=SF_ARGS("BK_ENV_RELEVANT")};
    Count c={0}; SF_Observer old=sf_set_observer((SF_Observer){.user=&c,.event=count_event});
    assert(sf_project_build(p,(SF_Options){0})==SF_EXECUTED);
    c=(Count){0}; assert(sf_project_build(p,(SF_Options){0})==SF_REUSED && c.starts==0);
    /* Explicitly omitted variable does not invalidate any task. */
    assert(sf_env_set("BK_ENV_UNRELATED","two"));
    c=(Count){0}; assert(sf_project_build(p,(SF_Options){0})==SF_REUSED && c.starts==0);
    /* Selected variable does invalidate consumers. */
    assert(sf_env_set("BK_ENV_RELEVANT","two"));
    c=(Count){0}; assert(sf_project_build(p,(SF_Options){0})==SF_EXECUTED && c.starts>=2);
    sf_set_observer(old);
    /* Conservative default remains: any inherited variable change revalidates. */
    SF_Project d={.sources="bke-src",.output="bked-app.exe",.objects="bked-obj",
                  .state="bked.state",.cc=cc,.workers=2,.flags=SF_ARGS("-O0")};
    assert(sf_project_build(d,(SF_Options){0})==SF_EXECUTED);
    assert(sf_env_set("BK_ENV_UNRELATED","three"));
    assert(sf_project_build(d,(SF_Options){0})==SF_EXECUTED);
    sf_env_set("BK_ENV_RELEVANT",NULL); sf_env_set("BK_ENV_UNRELATED",NULL);
    free(cc);
}
static void depgen(const char *out,const char *dep,const char *input,int argc,char **argv) {
    put(out,"x");
    FILE *f=fopen(dep,"wb"); assert(f);
    fprintf(f,"sf: %s",input);
    for(int i=5;i<argc;i++) fprintf(f," %s",argv[i]);
    assert(fputs("\n",f)>=0); assert(!fclose(f));
}
static void similar_groups_checkpoint(char **argv) {
    enum { ND=1024, NC=1023, NT=32 };
    assert(sf_mkdirs("bkcsrc")); assert(sf_mkdirs("bkcobj"));
    put("bkcsrc/in","i");
    char common[NC][28]; for(int j=0;j<NC;j++){snprintf(common[j],sizeof common[j],"bkcsrc/c%04d",j);put(common[j],"c");}
    char extra[NT][28]; for(int i=0;i<NT;i++){snprintf(extra[i],sizeof extra[i],"bkcsrc/x%04d",i);put(extra[i],"x");}
    SF_Step steps[NT]; char **argvs[NT]; const char *outs[NT]; char outsb[NT][32],depsb[NT][32];
    const char *ins[]={"bkcsrc/in"};
    for(int i=0;i<NT;i++){
        snprintf(outsb[i],sizeof outsb[i],"bkcobj/o%04d",i);
        snprintf(depsb[i],sizeof depsb[i],"bkcobj/o%04d.d",i);
        char **a=argvs[i]=sf_priv_zero(6+ND,sizeof*a);
        a[0]=argv[0];a[1]="depgen";a[2]=outsb[i];a[3]=depsb[i];a[4]="bkcsrc/in";
        for(int j=0;j<NC;j++) a[5+j]=common[j];
        a[5+NC]=extra[i];
        outs[i]=outsb[i];
        steps[i]=(SF_Step){a,ins,1,&outs[i],1,depsb[i]};
    }
    SF_Profile p={"bkcsrc","bkc.state",steps,NT,8};
    assert(sf_build(&p,(SF_Options){0})==SF_EXECUTED);
    FILE *f=fopen(p.state,"rb"); assert(f); assert(!fseek(f,0,SEEK_END)); long n=ftell(f); assert(!fclose(f));
    /* Similar groups share interned component records; far below old 32*1024*44 bytes. */
    assert(n>0 && n<1000000);
    assert(sf_build(&p,(SF_Options){0})==SF_REUSED);
    assert(sf_build(&p,(SF_Options){0})==SF_REUSED);
    for(int i=0;i<NT;i++) free(argvs[i]);
}
static void cache_and_budget_contract(void) {
    assert(sf_env_set("BK_CACHE_A","one")); assert(sf_env_set("BK_CACHE_B","two"));
    const char *row[]={"BK_CACHE_A","BK_CACHE_B",NULL};
    sfz_Build b={0}; sfz_Digest first, again;
    assert(sfz_env_digest(&b,row,first));
    for(int i=0;i<64;i++) assert(sfz_env_digest(&b,row,again) && !memcmp(first,again,32));
    assert(b.env_cache_n==1 && b.env_cache[0].row==row);
    const char *other[]={"BK_CACHE_A","BK_CACHE_B",NULL};
    assert(sfz_env_digest(&b,other,again) && !memcmp(first,again,32) && b.env_cache_n==1);
    const char *empty1[]={NULL}, *empty2[]={NULL}; sfz_Digest e1,e2;
    assert(sfz_env_digest(&b,empty1,e1)); size_t n=b.env_cache_n;
    assert(sfz_env_digest(&b,empty2,e2) && !memcmp(e1,e2,32) && b.env_cache_n==n);
    free(b.env_cache); b.env_cache=NULL;
    assert(sf_env_set("BK_CACHE_A",NULL)); assert(sf_env_set("BK_CACHE_B",NULL));
    /* Effective diagnostic budget subtracts namespace and the omitted marker. */
    size_t top_room=SFZ_CHECKPOINT_LIMIT-32-4;
    if(top_room>SFZ_DIAGNOSTIC_BUDGET) top_room=SFZ_DIAGNOSTIC_BUDGET;
    assert(sfz_diagnostic_room(0,0)==top_room);
    size_t written_near=SFZ_CHECKPOINT_LIMIT-32-1000;
    assert(sfz_diagnostic_room(written_near,100)==896);
    assert(sfz_diagnostic_room(written_near,996)==0);
    assert(sfz_diagnostic_room(SFZ_CHECKPOINT_LIMIT,0)==0);
}
int main(int argc, char **argv) {
    if(argc>=5 && !strcmp(argv[1],"depgen")){depgen(argv[2],argv[3],argv[4],argc,argv);return 0;}
    assert(argc>=1 && argv[0] && argv[0][0]);
    sf_set_log(SF_LOG_QUIET);
    arbitrary_includes();
    negative_has_include();
    project_environment();
    similar_groups_checkpoint(argv);
    cache_and_budget_contract();
    puts("BACKLOG FIXES OK");
    return 0;
}
