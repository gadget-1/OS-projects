#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Print every line of 'fp' that contains 'term' (case sensitive) */
static void grep_stream(const char *term, FILE *fp) {
    char *line = NULL;
    size_t cap = 0;

    /* getline() grows the buffer when needed, so there is no limit
     * for the line length */
    while (getline(&line, &cap, fp) != -1) {
        /* empty search term matches every line (strstr returns line) */
        if (strstr(line, term) != NULL)
            printf("%s", line);
    }
    free(line);
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("my-grep: searchterm [file ...]\n");
        exit(1);
    }

    const char *term = argv[1];

    /* only the search term -> read from stdin */
    if (argc == 2) {
        grep_stream(term, stdin);
        return 0;
    }

    for (int i = 2; i < argc; i++) {
        FILE *fp = fopen(argv[i], "r");
        if (fp == NULL) {
            printf("my-grep: cannot open file\n");
            exit(1);
        }
        grep_stream(term, fp);
        fclose(fp);
    }
    return 0;
}
