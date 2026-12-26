/* Run sf_build without diagnostic stderr noise from expected-invalid mutations.
   POSIX only redirects during the call; libFuzzer's own stderr stays intact. */
#ifndef SF_FUZZ_BUILD_SILENT_H
#define SF_FUZZ_BUILD_SILENT_H
static SF_Result fuzz_build_silent(const SF_Profile *p, SF_Options o) {
#ifndef _WIN32
    fflush(stderr);
    int saved = dup(STDERR_FILENO);
    int nullfd = open("/dev/null", O_WRONLY);
    if (saved >= 0 && nullfd >= 0) dup2(nullfd, STDERR_FILENO);
    SF_Result r = sf_build(p, o);
    fflush(stderr);
    if (saved >= 0) { dup2(saved, STDERR_FILENO); close(saved); }
    if (nullfd >= 0) close(nullfd);
    return r;
#else
    return sf_build(p, o);
#endif
}
#endif
