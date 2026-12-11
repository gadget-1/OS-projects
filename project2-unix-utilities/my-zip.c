#include <stdio.h>
#include <stdlib.h>

/*
 * Write one run: 4-byte binary integer + the character in ASCII.
 * int is 4 bytes on the x86-64 Linux machines we use.
 */
static void write_run(int count, char c) {
    fwrite(&count, sizeof(int), 1, stdout);
    fwrite(&c, sizeof(char), 1, stdout);
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("my-zip: file1 [file2 ...]\n");
        exit(1);
    }

    /* The current run is kept over file borders, so several files are
     * compressed as if they were one long file (like in the spec) */
    int count = 0;
    int prev = EOF;

    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "r");
        if (fp == NULL) {
            printf("my-zip: cannot open file\n");
            exit(1);
        }

        int c;
        while ((c = fgetc(fp)) != EOF) {
            if (c == prev) {
                count++;
            } else {
                if (count > 0)
                    write_run(count, (char)prev);
                prev = c;
                count = 1;
            }
        }
        fclose(fp);
    }

    /* last run is still waiting */
    if (count > 0)
        write_run(count, (char)prev);
    return 0;
}
