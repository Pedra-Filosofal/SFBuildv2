/* Test command for dependency-parser fuzz targets: copies the current payload
   to both the declared output and the transient depfile. usage: helper gcc|msvc payload */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    const char *dep = !strcmp(argv[1], "msvc") ? "deps.sf-tmp.msvc.json" : "deps.sf-tmp.d";
    FILE *in = fopen(argv[2], "rb"); if (!in) return 3;
    FILE *d = fopen(dep, "wb"); FILE *o = fopen("out/p", "wb");
    if (!d || !o) return 4;
    int c; while ((c = fgetc(in)) != EOF) {
        if (fputc(c, d) == EOF || fputc(c, o) == EOF) return 5;
    }
    if (fclose(in) || fclose(d) || fclose(o)) return 6;
    return 0;
}
