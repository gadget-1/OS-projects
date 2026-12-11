#include <stdio.h>
#include <stdlib.h>

#define BUF_SIZE 4096

/* Print one already opened file to stdout */
static void print_file(FILE *fp) {
    char buf[BUF_SIZE];

    /* fgets() reads at most BUF_SIZE-1 chars, so a long line just comes
     * in several pieces. That is fine because we print them as they are */
    while (fgets(buf, sizeof(buf), fp) != NULL)
        printf("%s", buf);
}

int main(int argc, char *argv[]) {
    /* No files given -> nothing to do, exit 0 (real cat would read stdin) */
    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "r");
        if (fp == NULL) {
            printf("my-cat: cannot open file\n");
            exit(1);
        }
        print_file(fp);
        fclose(fp);
    }
    return 0;
}
