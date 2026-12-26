/* libFuzzer target: CLI option/argument parser. Input is split on ASCII
   whitespace/NUL into bounded argv tokens; "help" is fixed as the command so
   parsing/validation is exercised without starting builds or watch loops.
   stdout/stderr are silenced only during the call. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#endif
#define MAX_INPUT 8192u
#define MAX_ARGS 64
static int quiet_call(int argc, char **argv) {
#ifdef _WIN32
    fflush(stdout); fflush(stderr);
    int so=_dup(_fileno(stdout)), se=_dup(_fileno(stderr));
    int no=_open("NUL", _O_WRONLY);
    if(no>=0){ if(so>=0)_dup2(no,_fileno(stdout)); if(se>=0)_dup2(no,_fileno(stderr)); }
    int r=sf_project_main(argc,argv,(SF_Project){0});
    fflush(stdout); fflush(stderr);
    if(so>=0){_dup2(so,_fileno(stdout)); _close(so);} if(se>=0){_dup2(se,_fileno(stderr)); _close(se);} if(no>=0)_close(no);
    return r;
#else
    fflush(stdout); fflush(stderr);
    int so=dup(STDOUT_FILENO), se=dup(STDERR_FILENO);
    int no=open("/dev/null", O_WRONLY);
    if(no>=0){ if(so>=0)dup2(no,STDOUT_FILENO); if(se>=0)dup2(no,STDERR_FILENO); }
    int r=sf_project_main(argc,argv,(SF_Project){0});
    fflush(stdout); fflush(stderr);
    if(so>=0){dup2(so,STDOUT_FILENO); close(so);} if(se>=0){dup2(se,STDERR_FILENO); close(se);} if(no>=0)close(no);
    return r;
#endif
}
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > MAX_INPUT) size = MAX_INPUT;
    char *buf = malloc(size + 1); assert(buf);
    memcpy(buf, data, size); buf[size] = 0;
    /* argc can reach MAX_ARGS + 3 filled tokens; keep room for argv[argc] = NULL
       (the previous +3 array wrote one past the end at exactly 64 tokens). */
    char *args[MAX_ARGS + 4]; args[0] = "sf-fuzz"; args[1] = "help"; args[2] = "--quiet";
    int argc = 3;
    size_t i = 0;
    while (i < size && argc < MAX_ARGS + 3) {
        while (i < size && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\n' || buf[i] == '\r' || buf[i] == 0)) i++;
        if (i >= size) break;
        size_t start = i;
        while (i < size && buf[i] != ' ' && buf[i] != '\t' && buf[i] != '\n' && buf[i] != '\r' && buf[i] != 0) i++;
        if (i < size) buf[i++] = 0;
        args[argc++] = buf + start;
    }
    args[argc] = NULL;
    (void)quiet_call(argc, args);
    free(buf);
    return 0;
}
#ifdef SF_FUZZ_STANDALONE
#include "standalone_driver.h"
#endif
