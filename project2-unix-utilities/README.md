Project 2: Unix utilities

Simple versions of cat, grep and a run-length encoding zip/unzip.

    gcc -o my-cat my-cat.c -Wall -Werror
    gcc -o my-grep my-grep.c -Wall -Werror
    gcc -o my-zip my-zip.c -Wall -Werror
    gcc -o my-unzip my-unzip.c -Wall -Werror

my-cat

    ./my-cat file1 [file2 ...]

Prints the files in order with fopen(), fgets() and fclose(). No files -> exits with 0. If a file cannot be opened it prints "my-cat: cannot open file" and exits with 1 (files before it are already printed).

my-grep

    ./my-grep searchterm [file ...]

Prints the lines that contain the search term (case sensitive, strstr()). Lines are read with getline() so they can be any length. Without files it reads stdin. No arguments -> "my-grep: searchterm [file ...]", file cannot be opened -> "my-grep: cannot open file", both exit with 1. An empty search term matches all lines.

my-zip and my-unzip

    ./my-zip file1 [file2 ...] > file.z
    ./my-unzip file1.z [file2.z ...]

RLE compression. One run is written as a 4-byte int (fwrite) and the character, so every entry is 5 bytes. If several files are given to my-zip they are compressed as one stream, so a run can continue from one file to the next. my-unzip reads the entries with fread() and prints count times the char. No files -> "my-zip: file1 [file2 ...]" / "my-unzip: file1 [file2 ...]" and exit 1.

Test files: test.txt, bar.txt

Sources: https://github.com/remzi-arpacidusseau/ostep-projects/tree/master/initial-utilities, man pages of fopen, fgets, getline, fread, fwrite
