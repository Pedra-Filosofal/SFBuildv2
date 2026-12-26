/* Real OpenSSH integration: coordinator and worker are separate sshd sessions on
   loopback inside the Linux VM. First case: shared workspace. Second: mapped
   workspace (local /work/map-local mirrored by bind mount at /work/map-shared). */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(const char *p, int c) { FILE *f = fopen(p, "wb"); assert(f); assert(fputc(c, f) != EOF); assert(!fclose(f)); }
static int get(const char *p) { FILE *f = fopen(p, "rb"); assert(f); int c = fgetc(f); assert(!fclose(f)); return c; }
static void case_run(bool mapped) {
    assert(sf_mkdirs(mapped ? "map-local" : "shared-local"));
    assert(sf_chdir(mapped ? "map-local" : "shared-local"));
    assert(sf_mkdirs("src")); put("src/in", 'a');
    /* Mapped workspaces require relative command names; the worker's PATH
       resolves sh. Shared workspaces may use an absolute program path. */
    char *argv[] = {mapped ? "sh" : "/bin/sh", "-c", "cat src/in > out/product", NULL};
    const char *in[] = {"src/in"}; const char *out[] = {"out/product"};
    SF_Step step = {argv, in, 1, out, 1, NULL};
    SF_Profile p = {"src", "state", &step, 1, 1};
    SF_Worker worker = {"sfworker", 1};
    SF_Distributed d = {.workers=&worker, .n=1, .identity="qemu-real-openssh-v1", .ssh="/usr/bin/ssh", .ssh_config="/root/.ssh/sf_config"};
    if (mapped) d.workspace = "/work/map-shared";
    SF_Options o = {.distributed=&d};
    SF_Result r = sf_build(&p, o);
    printf("SSH_CASE %s first=%d product=%d\n", mapped ? "mapped" : "shared", (int)r, get(out[0]));
    assert(r == SF_EXECUTED && get(out[0]) == 'a');
    r = sf_build(&p, o); assert(r == SF_REUSED && get(out[0]) == 'a');
    put("src/in", 'b'); r = sf_build(&p, o);
    printf("SSH_CASE %s edit=%d product=%d\n", mapped ? "mapped" : "shared", (int)r, get(out[0]));
    assert(r == SF_EXECUTED && get(out[0]) == 'b');
    assert(sf_verify(&p, o) != SF_ERROR);
    /* Remote non-zero exit is propagated as build error and does not leave a stale success. */
    put("src/in", 'c'); argv[2] = "exit 3"; r = sf_build(&p, o);
    printf("SSH_CASE %s fail=%d\n", mapped ? "mapped" : "shared", (int)r);
    assert(r == SF_ERROR);
    argv[2] = "cat src/in > out/product"; r = sf_build(&p, o);
    assert(r == SF_EXECUTED && get(out[0]) == 'c');
    printf("SSH_CASE %s PASS\n", mapped ? "mapped" : "shared");
    assert(sf_chdir(".."));
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    sf_set_log(SF_LOG_QUIET);
    assert(sf_chdir("/work"));
    case_run(false);
    case_run(true);
    puts("SSH_DISTRIBUTED_OK");
    return 0;
}
